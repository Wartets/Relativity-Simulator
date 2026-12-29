#pragma once

#include "relativistic/observer/direction_projection.hpp"
#include "relativistic/optics/textures/earth_texture_image.hpp"
#include "relativistic/render/bodies/atmosphere_physics.hpp"
#include "relativistic/render/bodies/body_lighting.hpp"
#include "relativistic/render/bodies/body_orientation.hpp"
#include "relativistic/render/bodies/body_surface_shading.hpp"
#include "relativistic/render/bodies/complex_body_raytracer.hpp"
#include "relativistic/render/bodies/earth_surface_shading.hpp"
#include "relativistic/render/bodies/earth_terminator.hpp"
#include "relativistic/render/gpu_types.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

namespace Relativistic::Render {

struct FastNoise3D {
	static inline float hash(int32_t x, int32_t y, int32_t z) noexcept {
		int32_t n = x + y * 57 + z * 113;
		n = (n << 13) ^ n;
		return (1.0f - static_cast<float>((n * (n * n * 15731 + 789221) + 1376312589) & 0x7fffffff) / 1073741824.0f);
	}

	static inline float noise(float x, float y, float z) noexcept {
		const int32_t xi = static_cast<int32_t>(std::floor(x));
		const int32_t yi = static_cast<int32_t>(std::floor(y));
		const int32_t zi = static_cast<int32_t>(std::floor(z));

		const float fx = x - static_cast<float>(xi);
		const float fy = y - static_cast<float>(yi);
		const float fz = z - static_cast<float>(zi);

		const float u = fx * fx * (3.0f - 2.0f * fx);
		const float v = fy * fy * (3.0f - 2.0f * fy);
		const float w = fz * fz * (3.0f - 2.0f * fz);

		const float c000 = hash(xi, yi, zi);
		const float c100 = hash(xi + 1, yi, zi);
		const float c010 = hash(xi, yi + 1, zi);
		const float c110 = hash(xi + 1, yi + 1, zi);
		const float c001 = hash(xi, yi, zi + 1);
		const float c101 = hash(xi + 1, yi, zi + 1);
		const float c011 = hash(xi, yi + 1, zi + 1);
		const float c111 = hash(xi + 1, yi + 1, zi + 1);

		const float c00 = c000 * (1.0f - u) + c100 * u;
		const float c10 = c010 * (1.0f - u) + c110 * u;
		const float c01 = c001 * (1.0f - u) + c101 * u;
		const float c11 = c011 * (1.0f - u) + c111 * u;

		const float c0 = c00 * (1.0f - v) + c10 * v;
		const float c1 = c01 * (1.0f - v) + c11 * v;

		return c0 * (1.0f - w) + c1 * w;
	}

	static inline float fbm(float x, float y, float z, int octaves = 4, float roughness = 0.5f) noexcept {
		float total = 0.0f;
		float amplitude = 1.0f;
		float frequency = 1.0f;
		float max_val = 0.0f;
		for (int i = 0; i < octaves; ++i) {
			total += noise(x * frequency, y * frequency, z * frequency) * amplitude;
			max_val += amplitude;
			amplitude *= roughness;
			frequency *= 2.0f;
		}
		return total / std::max(max_val, 1e-5f);
	}
};

struct BodyHitResult {
	bool hit{false};
	double t_hit{1e30};
	GpuPixelOutput color{};
	uint32_t body_id{0};
	std::array<float, 4> atmosphere_limb{0.0f, 0.0f, 0.0f, 1.0f};
	std::array<double, 3> refracted_dir{0.0, 0.0, 0.0};
	bool dir_refracted{false};
};

struct BodyTileCullResult {
	std::vector<uint8_t> tile_mask{};
	std::vector<uint32_t> tile_offsets{};
	std::vector<uint32_t> tile_counts{};
	std::vector<uint32_t> candidate_pool{};
	size_t marked_tile_count{0};
	size_t total_tile_count{0};
};

class BodyRaytracer {
public:
	static constexpr uint32_t kBvhLeafFlag = 0x80000000U;

	struct BodyBvh {
		std::vector<GpuBodyBvhNode> nodes{};
		double radial_min{0.0};
		double radial_max{0.0};
	};

	[[nodiscard]] static std::array<double, 3> safe_inverse_direction(const std::array<double, 3>& d) noexcept {
		return {
			(std::abs(d[0]) > 1.0e-20) ? (1.0 / d[0]) : ((d[0] >= 0.0) ? 1.0e20 : -1.0e20),
			(std::abs(d[1]) > 1.0e-20) ? (1.0 / d[1]) : ((d[1] >= 0.0) ? 1.0e20 : -1.0e20),
			(std::abs(d[2]) > 1.0e-20) ? (1.0 / d[2]) : ((d[2] >= 0.0) ? 1.0e20 : -1.0e20)
		};
	}

	[[nodiscard]] static bool ray_aabb_hit(
		const std::array<double, 3>& orig,
		const std::array<double, 3>& inv_dir,
		double t_max,
		const GpuBodyBvhNode& node
	) noexcept {
		const double tx0 = (static_cast<double>(node.min_x) - orig[0]) * inv_dir[0];
		const double tx1 = (static_cast<double>(node.max_x) - orig[0]) * inv_dir[0];
		const double ty0 = (static_cast<double>(node.min_y) - orig[1]) * inv_dir[1];
		const double ty1 = (static_cast<double>(node.max_y) - orig[1]) * inv_dir[1];
		const double tz0 = (static_cast<double>(node.min_z) - orig[2]) * inv_dir[2];
		const double tz1 = (static_cast<double>(node.max_z) - orig[2]) * inv_dir[2];
		const double t_enter = std::max({std::min(tx0, tx1), std::min(ty0, ty1), std::min(tz0, tz1), 0.0});
		const double t_exit = std::min({std::max(tx0, tx1), std::max(ty0, ty1), std::max(tz0, tz1), t_max});
		return t_exit >= t_enter;
	}

	[[nodiscard]] static BodyBvh build_bvh(std::span<const GpuBodyData> bodies, const ComplexSceneGpuData* complex_scene = nullptr) {
		BodyBvh result;
		if (bodies.empty()) {
			return result;
		}
		struct BuildItem {
			uint32_t body_index{0};
			std::array<float, 3> bmin{};
			std::array<float, 3> bmax{};
			std::array<float, 3> centroid{};
		};
		std::vector<BuildItem> items;
		items.reserve(bodies.size());
		double r_min = 1.0e30;
		double r_max = 0.0;
		for (size_t i = 0; i < bodies.size(); ++i) {
			const auto& b = bodies[i];
			if (!std::isfinite(b.position[0]) || !std::isfinite(b.position[1]) || !std::isfinite(b.position[2]) || !std::isfinite(b.radius)) {
				continue;
			}
			const double radius = std::max(b.radius, 1.0e-6);
			const double oblateness = std::clamp(b.oblateness_ratio, 0.1, 5.0);
			double scale_a = radius, scale_b = radius, scale_c = radius;
			if (b.geometry_model == 0U) {
				scale_c = radius * oblateness;
			} else if (b.geometry_model == 2U) {
				scale_c = radius / std::max(oblateness, 0.1);
			} else if (b.geometry_model == 3U) {
				scale_b = radius * 0.85;
				scale_c = radius * oblateness;
			}if (complex_scene != nullptr && !complex_scene->empty() && b.complex_shape_index < complex_scene->shapes.size()) {
				const auto& cs = complex_scene->shapes[b.complex_shape_index];
				const double br = static_cast<double>(std::max(cs.bound_radius, 0.2f));
				scale_a *= static_cast<double>(cs.axis_scale_x) * br;
				scale_b *= static_cast<double>(cs.axis_scale_y) * br;
				scale_c *= static_cast<double>(cs.axis_scale_z) * br;
			}
			const bool has_atmo = (b.atmosphere_mode != 2U) && (b.atmosphere_detail_level > 0U) && (b.atmosphere_thickness > 0.0);
			const double atmo_mult = has_atmo ? (1.0 + AtmospherePhysicsEvaluator::shell_fraction(b)) : 1.0;
			const double extent = std::max({scale_a, scale_b, scale_c}) * atmo_mult;
			const double dist = std::sqrt(b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2]);
			r_min = std::min(r_min, std::max(0.0, dist - extent));
			r_max = std::max(r_max, dist + extent);

			BuildItem item;
			item.body_index = static_cast<uint32_t>(i);
			for (size_t c = 0; c < 3; ++c) {
				const double lo = b.position[c] - extent;
				const double hi = b.position[c] + extent;
				const float pad = 1.0e-4f + 1.0e-5f * static_cast<float>(std::max(std::abs(lo), std::abs(hi)));
				item.bmin[c] = static_cast<float>(lo) - pad;
				item.bmax[c] = static_cast<float>(hi) + pad;
				item.centroid[c] = static_cast<float>(b.position[c]);
			}
			items.push_back(item);
		}
		if (items.empty()) {
			return result;
		}
		result.radial_min = r_min;
		result.radial_max = r_max;
		result.nodes.resize(items.size() * 2U - 1U);

		struct StackFrame {
			size_t begin;
			size_t end;
			uint32_t node_idx;
		};
		std::array<StackFrame, 64> stack{};
		size_t sp = 0;
		uint32_t next_node = 1U;
		stack[sp++] = StackFrame{0, items.size(), 0U};

		while (sp > 0) {
			const StackFrame frame = stack[--sp];
			GpuBodyBvhNode& node = result.nodes[frame.node_idx];
			std::array<float, 3> bmin = items[frame.begin].bmin;
			std::array<float, 3> bmax = items[frame.begin].bmax;
			std::array<float, 3> cmin = items[frame.begin].centroid;
			std::array<float, 3> cmax = items[frame.begin].centroid;
			for (size_t k = frame.begin + 1; k < frame.end; ++k) {
				for (size_t c = 0; c < 3; ++c) {
					bmin[c] = std::min(bmin[c], items[k].bmin[c]);
					bmax[c] = std::max(bmax[c], items[k].bmax[c]);
					cmin[c] = std::min(cmin[c], items[k].centroid[c]);
					cmax[c] = std::max(cmax[c], items[k].centroid[c]);
				}
			}
			node.min_x = bmin[0];
			node.min_y = bmin[1];
			node.min_z = bmin[2];
			node.max_x = bmax[0];
			node.max_y = bmax[1];
			node.max_z = bmax[2];

			const size_t count = frame.end - frame.begin;
			if (count == 1) {
				node.left_or_first = items[frame.begin].body_index;
				node.count_or_right = kBvhLeafFlag | 1U;
				continue;
			}

			size_t axis = 0;
			float span = cmax[0] - cmin[0];
			if ((cmax[1] - cmin[1]) > span) {
				axis = 1;
				span = cmax[1] - cmin[1];
			}
			if ((cmax[2] - cmin[2]) > span) {
				axis = 2;
			}
			const size_t mid = frame.begin + count / 2;
			std::nth_element(items.begin() + static_cast<std::ptrdiff_t>(frame.begin), items.begin() + static_cast<std::ptrdiff_t>(mid), items.begin() + static_cast<std::ptrdiff_t>(frame.end), [axis](const BuildItem& a, const BuildItem& b) noexcept {
				return a.centroid[axis] < b.centroid[axis];
			});

			const uint32_t left_idx = next_node++;
			const uint32_t right_idx = next_node++;
			node.left_or_first = left_idx;
			node.count_or_right = right_idx;
			if (sp + 2 <= stack.size()) {
				stack[sp++] = StackFrame{mid, frame.end, right_idx};
				stack[sp++] = StackFrame{frame.begin, mid, left_idx};
			}
		}
		result.nodes.resize(next_node);
		return result;
	}

	[[nodiscard]] static BodyHitResult evaluate_3d_bodies(
		const std::array<double, 3>& ray_pos,
		const std::array<double, 3>& ray_dir,
		std::span<const GpuBodyData> bodies,
		const GpuCameraPushConstants& params,
		std::span<const uint32_t> candidate_indices = {},
		double max_distance = 1e30,
		const BodyBvh* bvh = nullptr,
		const ComplexSceneGpuData* complex_scene = nullptr
	) noexcept {
		BodyHitResult best_result{};
		if (bodies.empty()) return best_result;
		best_result.t_hit = max_distance;

		const bool use_bvh = (bvh != nullptr) && !bvh->nodes.empty() && (params.body_bvh_enabled != 0U) && (bodies.size() >= params.body_bvh_min_bodies);
		if (use_bvh && max_distance < 1.0e18 && bvh->radial_max > bvh->radial_min) {
			const double p_dot_d = ray_pos[0] * ray_dir[0] + ray_pos[1] * ray_dir[1] + ray_pos[2] * ray_dir[2];
			const double t_closest = std::clamp(-p_dot_d, 0.0, max_distance);
			const double cx = ray_pos[0] + t_closest * ray_dir[0];
			const double cy = ray_pos[1] + t_closest * ray_dir[1];
			const double cz = ray_pos[2] + t_closest * ray_dir[2];
			const double r_seg_min = std::sqrt(cx * cx + cy * cy + cz * cz);
			const double r0 = std::sqrt(ray_pos[0] * ray_pos[0] + ray_pos[1] * ray_pos[1] + ray_pos[2] * ray_pos[2]);
			const double ex = ray_pos[0] + max_distance * ray_dir[0];
			const double ey = ray_pos[1] + max_distance * ray_dir[1];
			const double ez = ray_pos[2] + max_distance * ray_dir[2];
			const double r1 = std::sqrt(ex * ex + ey * ey + ez * ez);
			const double r_seg_max = std::max(r0, r1);
			if (r_seg_max < bvh->radial_min || r_seg_min > bvh->radial_max) {
				return best_result;
			}
		}

		const bool enable_doppler = (params.render_flags & RenderFlags::ENABLE_BODY_DOPPLER_BEAMING) != 0U;
		const bool enable_redshift = (params.render_flags & RenderFlags::ENABLE_BODY_GRAV_REDSHIFT) != 0U;
		const bool enable_atmo = (params.render_flags & RenderFlags::ENABLE_ATMOSPHERE_SCATTERING) != 0U;
		const auto lighting_detail = static_cast<BodyLightingDetail>(std::min(params.body_lighting_detail, kBodyLightingDetailCount - 1U));
		const uint32_t shadow_caster_limit = std::max(params.body_shadow_caster_limit, 1U);
		const bool any_complex_scene = (complex_scene != nullptr && !complex_scene->empty());

		auto test_body = [&](size_t body_index) noexcept {
			if (body_index >= bodies.size()) return;
			const auto& body = bodies[body_index];
			if (body.preset_3d == 8U) return;
			const double bx = body.position[0];
			const double by = body.position[1];
			const double bz = body.position[2];
			if (!std::isfinite(bx) || !std::isfinite(by) || !std::isfinite(bz) || !std::isfinite(body.radius)) return;

			const double ox = ray_pos[0] - bx;
			const double oy = ray_pos[1] - by;
			const double oz = ray_pos[2] - bz;

			const double radius = std::max(body.radius, 1e-6);
			const double oblateness = std::clamp(body.oblateness_ratio, 0.1, 5.0);

			double scale_a = radius, scale_b = radius, scale_c = radius;
			if (body.geometry_model == 0U) {
				scale_c = radius * oblateness;
			} else if (body.geometry_model == 2U) {
				scale_c = radius / std::max(oblateness, 0.1);
			} else if (body.geometry_model == 3U) {
				scale_b = radius * 0.85;
				scale_c = radius * oblateness;
			}

			const bool has_complex_shape = any_complex_scene && (body.complex_shape_index < complex_scene->shapes.size());
			double complex_bound = 1.0;
			if (has_complex_shape) {
				const auto& cs = complex_scene->shapes[body.complex_shape_index];
				complex_bound = static_cast<double>(std::max(cs.bound_radius, 0.2f));
			}
			const bool has_extended_atmo = enable_atmo && (body.atmosphere_mode != 2U) && (body.atmosphere_detail_level > 0U) && (body.atmosphere_thickness > 0.0) && (params.body_atmosphere_global_intensity > 0.0);
			const double atmo_outer_mult = has_extended_atmo ? (1.0 + AtmospherePhysicsEvaluator::shell_fraction(body)) : 1.0;
			double max_axis = std::max({scale_a, scale_b, scale_c}) * atmo_outer_mult;
			if (has_complex_shape) {
				const auto& cs = complex_scene->shapes[body.complex_shape_index];
				max_axis = std::max({scale_a * static_cast<double>(cs.axis_scale_x), scale_b * static_cast<double>(cs.axis_scale_y), scale_c * static_cast<double>(cs.axis_scale_z)}) * complex_bound * atmo_outer_mult;
			}
			const double dist_center_sq = ox * ox + oy * oy + oz * oz;
			const double b_proj = ox * ray_dir[0] + oy * ray_dir[1] + oz * ray_dir[2];
			const double c_sph = dist_center_sq - max_axis * max_axis;
			if (c_sph > 0.0 && b_proj > 0.0) return;
			if (b_proj * b_proj - c_sph < 0.0) return;

			const double inv_a2 = 1.0 / (scale_a * scale_a);
			const double inv_b2 = 1.0 / (scale_b * scale_b);
			const double inv_c2 = 1.0 / (scale_c * scale_c);

			const auto body_rotation = BodyOrientation::normalized(body.orientation);
			const std::array<double, 3> local_origin = BodyOrientation::rotate_inverse(body_rotation, std::array<double, 3>{ox, oy, oz});
			const std::array<double, 3> local_dir = BodyOrientation::rotate_inverse(body_rotation, ray_dir);

			const double A = local_dir[0] * local_dir[0] * inv_a2 + local_dir[1] * local_dir[1] * inv_b2 + local_dir[2] * local_dir[2] * inv_c2;
			const double B = 2.0 * (local_origin[0] * local_dir[0] * inv_a2 + local_origin[1] * local_dir[1] * inv_b2 + local_origin[2] * local_dir[2] * inv_c2);
			const double C = local_origin[0] * local_origin[0] * inv_a2 + local_origin[1] * local_origin[1] * inv_b2 + local_origin[2] * local_origin[2] * inv_c2 - 1.0;

			const double discr = B * B - 4.0 * A * C;
			double t = -1.0;
			double lx = 0.0, ly = 0.0, lz = 0.0;
			double lnx = 0.0, lny = 0.0, lnz = 1.0;
			bool march_handled_atmo = false;
			AtmosphereMarchResult march_res{};

			const double g_over_c2 = params.gravitational_constant / std::max(params.speed_of_light * params.speed_of_light, 1.0e-12);
			if (has_extended_atmo && body.atmosphere_detail_level == 3U && (params.body_render_low_power_mode == 0U)) {
				const auto light_preview = BodyLighting::resolve(params, std::array<double, 3>{bx, by, bz}, bodies, body_index);
				const std::array<double, 3> local_light_dir = BodyOrientation::rotate_inverse(body_rotation, light_preview.direction);
				march_res = AtmospherePhysicsEvaluator::march_curved_refractive(
					body, local_origin, local_dir, ray_dir, local_light_dir,
					light_preview.color, light_preview.intensity, light_preview.lit,
					scale_a, scale_b, scale_c, best_result.t_hit, params.body_atmosphere_global_intensity, g_over_c2
				);
				if (march_res.crossed_shell) {
					march_handled_atmo = true;
					const std::array<double, 3> bent_world = BodyOrientation::rotate(body_rotation, march_res.ray_dir_world);
					best_result.refracted_dir = bent_world;
					best_result.dir_refracted = true;
					if (march_res.hit_surface && march_res.hit_t > 1e-9 && march_res.hit_t < best_result.t_hit) {
						t = march_res.hit_t;
						lx = march_res.surface_local_pos[0];
						ly = march_res.surface_local_pos[1];
						lz = march_res.surface_local_pos[2];
						lnx = march_res.surface_local_normal[0];
						lny = march_res.surface_local_normal[1];
						lnz = march_res.surface_local_normal[2];
					} else {
						const float trans_avg = (march_res.transmittance[0] + march_res.transmittance[1] + march_res.transmittance[2]) / 3.0f;
						for (size_t c = 0; c < 3; ++c) {
							best_result.atmosphere_limb[c] += best_result.atmosphere_limb[3] * march_res.in_scatter[c];
						}
						best_result.atmosphere_limb[3] *= trans_avg;
						return;
					}
				}
			}

			if (has_complex_shape && !march_handled_atmo) {
				const double dist_cam_c = std::sqrt(ox * ox + oy * oy + oz * oz);
				const double ang_px_c = params.field_of_view_rad / std::max(static_cast<double>(params.screen_width), 1.0);
				const double app_rad_c = std::asin(std::clamp(max_axis / std::max(dist_cam_c, 1e-9), 0.0, 1.0));
				const double cov_c = app_rad_c / std::max(ang_px_c, 1e-12);
				const auto complex_hit = ComplexBodyRaytracer::intersect_complex_body(
					complex_scene->shapes[body.complex_shape_index],
					*complex_scene,
					local_origin,
					local_dir,
					scale_a,
					scale_b,
					scale_c,
					cov_c,
					params.body_render_low_power_mode != 0U,
					best_result.t_hit
				);
				if (!complex_hit.hit || complex_hit.t <= 1e-9 || complex_hit.t >= best_result.t_hit) {
					return;
				}
				t = complex_hit.t;
				lx = complex_hit.local_pos[0];
				ly = complex_hit.local_pos[1];
				lz = complex_hit.local_pos[2];
				lnx = complex_hit.local_normal[0];
				lny = complex_hit.local_normal[1];
				lnz = complex_hit.local_normal[2];
			} else if (!march_handled_atmo) {
				if (A > 1e-300 && discr >= 0.0) {
					const double sqrt_discr = std::sqrt(discr);
					const double t1 = (-B - sqrt_discr) / (2.0 * A);
					const double t2 = (-B + sqrt_discr) / (2.0 * A);
					if (t1 > 1e-9) t = t1;
					else if (t2 > 1e-9 && C < -1e-6) t = t2;
				}
				if (t <= 1e-9 || t >= best_result.t_hit) {
					if (has_extended_atmo && A > 1e-300) {
						const double t_closest = -B / (2.0 * A);
						if ((t_closest > 0.0 && t_closest <= max_distance) || (C < atmo_outer_mult * atmo_outer_mult - 1.0 && t_closest <= 0.0 && max_distance > 1.0e10)) {
							const double t_eval = std::max(t_closest, 0.0);
							const std::array<double, 3> p_cl{local_origin[0] + t_eval * local_dir[0], local_origin[1] + t_eval * local_dir[1], local_origin[2] + t_eval * local_dir[2]};
							const double r_norm_min = std::sqrt(p_cl[0] * p_cl[0] * inv_a2 + p_cl[1] * p_cl[1] * inv_b2 + p_cl[2] * p_cl[2] * inv_c2);
							if (r_norm_min > 1.0 && r_norm_min < atmo_outer_mult) {
								const std::array<double, 3> world_cl = BodyOrientation::rotate(body_rotation, p_cl);
								const std::array<double, 3> limb_world_pos{bx + world_cl[0], by + world_cl[1], bz + world_cl[2]};
								const auto light_limb = BodyLighting::resolve(params, limb_world_pos, bodies, body_index);
								std::array<float, 3> limb_scat{};
								std::array<float, 3> limb_trans{};
								AtmospherePhysicsEvaluator::evaluate_limb(
									body, world_cl, ray_dir, light_limb.direction,
									light_limb.color, light_limb.intensity, light_limb.lit,
									r_norm_min, params.body_atmosphere_global_intensity,
									limb_scat, limb_trans
								);
								const float trans_avg = (limb_trans[0] + limb_trans[1] + limb_trans[2]) / 3.0f;
								for (size_t c = 0; c < 3; ++c) {
									best_result.atmosphere_limb[c] += best_result.atmosphere_limb[3] * limb_scat[c];
								}
								best_result.atmosphere_limb[3] *= trans_avg;
							}
						}
					}
					return;
				}
				lx = local_origin[0] + t * local_dir[0];
				ly = local_origin[1] + t * local_dir[1];
				lz = local_origin[2] + t * local_dir[2];
				lnx = lx * inv_a2;
				lny = ly * inv_b2;
				lnz = lz * inv_c2;
				const double n_len = std::sqrt(lnx * lnx + lny * lny + lnz * lnz);
				if (n_len > 1e-12) {
					lnx /= n_len; lny /= n_len; lnz /= n_len;
				}
			}

			const double hit_x = ray_pos[0] + t * ray_dir[0];
			const double hit_y = ray_pos[1] + t * ray_dir[1];
			const double hit_z = ray_pos[2] + t * ray_dir[2];

			const std::array<double, 3> world_normal = BodyOrientation::rotate(body_rotation, std::array<double, 3>{lnx, lny, lnz});
			const double nx = world_normal[0];
			const double ny = world_normal[1];
			const double nz = world_normal[2];

			const double dist_to_camera_for_lod = std::sqrt(ox * ox + oy * oy + oz * oz);
			const double angular_pixel_size_lod = params.field_of_view_rad / std::max(static_cast<double>(params.screen_width), 1.0);
			const double max_axis_scale_lod = std::max({scale_a, scale_b, scale_c});
			const double apparent_angular_radius_lod = std::asin(std::clamp(max_axis_scale_lod / std::max(dist_to_camera_for_lod, 1e-9), 0.0, 1.0));
			const double pixel_coverage_ratio_lod = apparent_angular_radius_lod / std::max(angular_pixel_size_lod, 1e-12);
			const bool lod_point = (params.body_render_low_power_mode == 0U) && (pixel_coverage_ratio_lod < static_cast<double>(std::max(params.body_render_point_pixel_threshold, 1U)));
			const bool lod_simple = (params.body_render_low_power_mode != 0U) || lod_point || (pixel_coverage_ratio_lod < static_cast<double>(params.body_render_lod_pixel_threshold));
			const bool is_photo_mode = Optics::is_photographic_surface_mode(body.surface_texture_mode) && (params.body_render_low_power_mode == 0U);
			const bool shade_surface = !lod_simple || is_photo_mode;
			std::array<float, 3> photo_emissive{0.0f, 0.0f, 0.0f};

			const double norm_lx = lx / scale_a;
			const double norm_ly = ly / scale_b;
			const double norm_lz_raw = lz / scale_c;
			const double norm_len = std::max(std::sqrt(norm_lx * norm_lx + norm_ly * norm_ly + norm_lz_raw * norm_lz_raw), 1e-12);
			const double norm_lz = std::clamp(norm_lz_raw / norm_len, -1.0, 1.0);
			const double theta = std::acos(norm_lz);
			const double phi = std::atan2(norm_ly, norm_lx);

			const double view_dot_n = std::max(0.0, -(ray_dir[0] * nx + ray_dir[1] * ny + ray_dir[2] * nz));

			const auto light = BodyLighting::resolve(params, std::array<double, 3>{hit_x, hit_y, hit_z}, bodies, body_index);
			const double light_dir_x = light.direction[0];
			const double light_dir_y = light.direction[1];
			const double light_dir_z = light.direction[2];
			const double to_light_len = light.distance;
			const bool has_light_source = light.lit;
			const double raw_ndl = light.lit ? (nx * light_dir_x + ny * light_dir_y + nz * light_dir_z) : 1.0;

			bool occluded = false;
			const float terminator_softness = is_photo_mode ? std::max(params.light_terminator_softness, body.earth_terminator_softness) : params.light_terminator_softness;
			if (!lod_point && lighting_detail != BodyLightingDetail::Minimal && raw_ndl > -static_cast<double>(terminator_softness) && has_light_source && (params.render_flags & RenderFlags::ENABLE_BODY_SHADOWS) != 0U) {
				uint32_t casters_tested = 0;
				auto test_shadow_occluder = [&](size_t shadow_i) noexcept -> bool {
					if (shadow_i == body_index || static_cast<int>(shadow_i) == light.source_body_index) return false;
					const auto& occluder = bodies[shadow_i];
					if (occluder.body_id >= kBeaconBodyIdBase) return false;
					++casters_tested;
					const double ocx = occluder.position[0] - hit_x;
					const double ocy = occluder.position[1] - hit_y;
					const double ocz = occluder.position[2] - hit_z;
					const double proj = ocx * light_dir_x + ocy * light_dir_y + ocz * light_dir_z;
					if (proj <= 1e-6 || proj >= to_light_len) return false;
					const double closest_x = hit_x + light_dir_x * proj - occluder.position[0];
					const double closest_y = hit_y + light_dir_y * proj - occluder.position[1];
					const double closest_z = hit_z + light_dir_z * proj - occluder.position[2];
					const double dist_sq = closest_x * closest_x + closest_y * closest_y + closest_z * closest_z;
					const double occluder_radius = std::max(occluder.radius, 1e-6) * std::max(occluder.oblateness_ratio, 1.0);
					return dist_sq < occluder_radius * occluder_radius;
				};
				if (use_bvh) {
					const std::array<double, 3> shadow_orig{hit_x, hit_y, hit_z};
					const std::array<double, 3> inv_light_dir = safe_inverse_direction(light.direction);
					std::array<uint32_t, 64> s_stack{};
					size_t s_sp = 0;
					if (ray_aabb_hit(shadow_orig, inv_light_dir, to_light_len, bvh->nodes[0])) {
						s_stack[s_sp++] = 0U;
					}
					while (s_sp > 0 && casters_tested < shadow_caster_limit) {
						const GpuBodyBvhNode& snode = bvh->nodes[s_stack[--s_sp]];
						if ((snode.count_or_right & kBvhLeafFlag) != 0U) {
							if (test_shadow_occluder(snode.left_or_first)) {
								occluded = true;
								break;
							}
						} else {
							if (s_sp + 2 <= s_stack.size()) {
								if (ray_aabb_hit(shadow_orig, inv_light_dir, to_light_len, bvh->nodes[snode.left_or_first])) {
									s_stack[s_sp++] = snode.left_or_first;
								}
								if (ray_aabb_hit(shadow_orig, inv_light_dir, to_light_len, bvh->nodes[snode.count_or_right])) {
									s_stack[s_sp++] = snode.count_or_right;
								}
							}
						}
					}
				} else {
					for (size_t shadow_i = 0; shadow_i < bodies.size(); ++shadow_i) {
						if (casters_tested >= shadow_caster_limit) break;
						if (test_shadow_occluder(shadow_i)) {
							occluded = true;
							break;
						}
					}
				}
				if (!occluded && !light.at_origin && params.horizon_radius > 0.0) {
					const double proj_h = (-hit_x) * light_dir_x + (-hit_y) * light_dir_y + (-hit_z) * light_dir_z;
					if (proj_h > 1e-6 && proj_h < to_light_len) {
						const double closest_hx = hit_x + light_dir_x * proj_h;
						const double closest_hy = hit_y + light_dir_y * proj_h;
						const double closest_hz = hit_z + light_dir_z * proj_h;
						const double dist_h_sq = closest_hx * closest_hx + closest_hy * closest_hy + closest_hz * closest_hz;
						if (dist_h_sq < params.horizon_radius * params.horizon_radius) {
							occluded = true;
						}
					}
				}
			}

			const double effective_sun_facing = occluded ? -1.0 : raw_ndl;

			float r_surf = static_cast<float>(body.color_primary[0]);
			float g_surf = static_cast<float>(body.color_primary[1]);
			float b_surf = static_cast<float>(body.color_primary[2]);
			const uint32_t active_texture_mode = body.surface_texture_mode;
			bool city_lights_mode = false;
			float city_lights_speckle = 0.0f;

			if (is_photo_mode) {
				const auto texture_id = Optics::surface_mode_to_body_texture(body.surface_texture_mode);
				const auto tex_quality = Optics::body_texture_quality_from_index(body.earth_map_quality);
				const double tex_u_unwrapped = (phi + std::numbers::pi_v<double>) * (1.0 / (2.0 * std::numbers::pi_v<double>));
				const double tex_u = std::isfinite(tex_u_unwrapped) ? (tex_u_unwrapped - std::floor(tex_u_unwrapped)) : 0.0;
				const double tex_v = std::isfinite(theta) ? std::clamp(theta * (1.0 / std::numbers::pi_v<double>), 0.0, 1.0) : 0.5;
				auto& tex_loader = Optics::EarthTextureLoader::instance();

				if (texture_id == Optics::BodyTextureId::Earth) {
					const auto earth_variant = Optics::earth_map_variant_from_index(body.earth_map_variant);
					std::array<float, 3> earth_day_rgb{r_surf, g_surf, b_surf};
					std::array<float, 3> earth_night_rgb{0.0f, 0.0f, 0.0f};
					if (Optics::earth_variant_uses_day_map(earth_variant)) {
						if (const auto sampled = tex_loader.sample(Optics::EarthMapKind::Day, tex_quality, tex_u, tex_v)) {
							earth_day_rgb = *sampled;
						}
					}
					if (Optics::earth_variant_uses_night_map(earth_variant)) {
						if (const auto sampled = tex_loader.sample(Optics::EarthMapKind::Night, tex_quality, tex_u, tex_v)) {
							earth_night_rgb = *sampled;
						}
					}
					const float earth_sun_facing = static_cast<float>(effective_sun_facing);
					const EarthSurfaceColor earth_color = EarthSurfaceShading::blend(earth_variant, EarthTerminator::blend_softness(body.earth_terminator_softness), earth_sun_facing, earth_day_rgb, earth_night_rgb);
					r_surf = earth_color.albedo[0];
					g_surf = earth_color.albedo[1];
					b_surf = earth_color.albedo[2];
					photo_emissive = earth_color.emissive;
				} else {
					if (const auto sampled = tex_loader.sample_texture(texture_id, tex_quality, tex_u, tex_v)) {
						r_surf = (*sampled)[0];
						g_surf = (*sampled)[1];
						b_surf = (*sampled)[2];
					}
					if (static_cast<size_t>(texture_id) < Optics::kBodyTextureIdCount && Optics::kBodyTextureDescriptors[static_cast<size_t>(texture_id)].is_emissive_star) {
						photo_emissive = {r_surf * 1.5f, g_surf * 1.5f, b_surf * 1.5f};
					}
				}
			} else if (!lod_simple) {
				const float noise_scale_f = static_cast<float>(std::max(body.noise_scale, 0.1) * std::max(body.texture_detail_scale, 0.1));
				const float roughness_f = static_cast<float>(std::clamp(body.noise_roughness, 0.05, 1.0));
				const float sample_x = static_cast<float>(std::sin(theta) * std::cos(phi)) * noise_scale_f;
				const float sample_y = static_cast<float>(std::sin(theta) * std::sin(phi)) * noise_scale_f;
				const float sample_z = static_cast<float>(std::cos(theta)) * noise_scale_f;

				const float n_val = FastNoise3D::fbm(sample_x, sample_y, sample_z, static_cast<int>(std::clamp(params.body_noise_octaves, 1U, 6U)), roughness_f);

				const float r2 = static_cast<float>(body.color_secondary[0]);
				const float g2 = static_cast<float>(body.color_secondary[1]);
				const float b2 = static_cast<float>(body.color_secondary[2]);

				const float n_val_secondary = FastNoise3D::fbm(sample_x * 2.3f + 11.0f, sample_y * 2.3f - 7.0f, sample_z * 2.3f + 3.0f, static_cast<int>(std::clamp(params.body_noise_octaves, 1U, 6U)), roughness_f);

				const uint32_t mode = body.surface_texture_mode;

				if (mode == 0U) {
					if (n_val < 0.0f) {
						const float ocean_t = std::clamp((n_val + 1.0f) * 0.5f, 0.0f, 1.0f);
						r_surf = 0.02f + 0.05f * ocean_t;
						g_surf = 0.15f + 0.25f * ocean_t;
						b_surf = 0.5f + 0.4f * ocean_t;
						const float spec = std::pow(static_cast<float>(view_dot_n), 32.0f);
						r_surf += spec * 0.8f; g_surf += spec * 0.8f; b_surf += spec * 0.9f;
					} else {
						const float mix_t = std::clamp(n_val * 2.0f, 0.0f, 1.0f);
						r_surf = r_surf * (1.0f - mix_t) + r2 * mix_t;
						g_surf = g_surf * (1.0f - mix_t) + g2 * mix_t;
						b_surf = b_surf * (1.0f - mix_t) + b2 * mix_t;
					}
				} else if (mode == 1U) {
					r_surf = static_cast<float>(body.color_primary[0]);
					g_surf = static_cast<float>(body.color_primary[1]);
					b_surf = static_cast<float>(body.color_primary[2]);
				} else if (mode == 2U) {
					const float palette_t = std::clamp((n_val + 1.0f) * 0.5f, 0.0f, 1.0f);
					const float mid_r = (r_surf + r2) * 0.5f;
					const float mid_g = (g_surf + g2) * 0.5f;
					const float mid_b = (b_surf + b2) * 0.5f;
					if (palette_t < 0.5f) {
						const float local_t = palette_t * 2.0f;
						r_surf = r_surf * (1.0f - local_t) + mid_r * local_t;
						g_surf = g_surf * (1.0f - local_t) + mid_g * local_t;
						b_surf = b_surf * (1.0f - local_t) + mid_b * local_t;
					} else {
						const float local_t = (palette_t - 0.5f) * 2.0f;
						r_surf = mid_r * (1.0f - local_t) + r2 * local_t;
						g_surf = mid_g * (1.0f - local_t) + g2 * local_t;
						b_surf = mid_b * (1.0f - local_t) + b2 * local_t;
					}
				} else if (mode == 3U) {
					const float band = std::sin(static_cast<float>(theta) * 16.0f + n_val * 4.0f);
					const float mix_t = std::clamp((band + 1.0f) * 0.5f, 0.0f, 1.0f);
					r_surf = r_surf * (1.0f - mix_t) + r2 * mix_t;
					g_surf = g_surf * (1.0f - mix_t) + g2 * mix_t;
					b_surf = b_surf * (1.0f - mix_t) + b2 * mix_t;
				} else if (mode == 4U) {
					const float crater = (n_val > 0.25f) ? 0.65f : 1.0f;
					const float rim = (n_val > 0.2f && n_val < 0.3f) ? 1.25f : 1.0f;
					r_surf *= crater * rim; g_surf *= crater * rim; b_surf *= crater * rim;
					const float speckle_t = std::clamp((n_val_secondary + 1.0f) * 0.35f, 0.0f, 1.0f);
					r_surf = r_surf * (1.0f - speckle_t * 0.3f) + r2 * speckle_t * 0.3f;
					g_surf = g_surf * (1.0f - speckle_t * 0.3f) + g2 * speckle_t * 0.3f;
					b_surf = b_surf * (1.0f - speckle_t * 0.3f) + b2 * speckle_t * 0.3f;
				} else if (mode == 5U) {
					const float gran = std::pow(std::abs(n_val), 0.6f);
					const float cos_v = static_cast<float>(view_dot_n);
					const float limb = 0.4f + 0.6f * cos_v;
					const float emission = static_cast<float>(std::max(body.emission_intensity, 1.5));
					r_surf = (r_surf * gran + 0.25f) * limb * emission;
					g_surf = (g_surf * gran + 0.18f) * limb * emission;
					b_surf = (b_surf * gran + 0.08f) * limb * emission;
				} else if (mode == 6U) {
					const float flow = std::sin(static_cast<float>(phi) * 6.0f + n_val * 5.0f + n_val_secondary * 3.0f);
					const float streak = std::clamp(flow * 0.5f + 0.5f, 0.0f, 1.0f);
					const float heat = std::clamp(std::abs(n_val_secondary) * 1.4f, 0.0f, 1.0f);
					const float emission = static_cast<float>(std::max(body.emission_intensity, 1.0));
					r_surf = (0.95f + 0.35f * heat) * (0.55f + 0.45f * streak) * emission;
					g_surf = (0.55f + 0.25f * heat) * (0.55f + 0.45f * streak) * emission;
					b_surf = (0.20f + 0.10f * heat) * (0.35f + 0.25f * streak) * emission;
				} else if (mode == 7U) {
					const float vein = std::sin((sample_x + sample_y + sample_z) * 3.0f + n_val * 8.0f * static_cast<float>(std::max(body.texture_detail_scale, 0.1)));
					const float vein_sharp = std::pow(std::abs(vein), 0.15f);
					const float base_t = std::clamp((n_val_secondary + 1.0f) * 0.5f, 0.0f, 1.0f);
					const float mr = r_surf * (1.0f - base_t) + r2 * base_t;
					const float mg = g_surf * (1.0f - base_t) + g2 * base_t;
					const float mb = b_surf * (1.0f - base_t) + b2 * base_t;
					const float r3 = static_cast<float>(body.color_tertiary[0]);
					const float g3 = static_cast<float>(body.color_tertiary[1]);
					const float b3 = static_cast<float>(body.color_tertiary[2]);
					r_surf = mr * vein_sharp + r3 * (1.0f - vein_sharp);
					g_surf = mg * vein_sharp + g3 * (1.0f - vein_sharp);
					b_surf = mb * vein_sharp + b3 * (1.0f - vein_sharp);
				} else if (mode == 8U) {
					const float band_freq = 10.0f + static_cast<float>(body.texture_detail_scale) * 6.0f;
					const float band = std::sin(static_cast<float>(theta) * band_freq + n_val * 2.5f);
					const float band_t = std::clamp((band + 1.0f) * 0.5f, 0.0f, 1.0f);
					r_surf = r_surf * (1.0f - band_t) + r2 * band_t;
					g_surf = g_surf * (1.0f - band_t) + g2 * band_t;
					b_surf = b_surf * (1.0f - band_t) + b2 * band_t;
					const float polar = std::pow(std::abs(std::cos(static_cast<float>(theta))), 3.0f) * static_cast<float>(std::clamp(body.polar_cap_strength, 0.0, 1.0));
					const float r3 = static_cast<float>(body.color_tertiary[0]);
					const float g3 = static_cast<float>(body.color_tertiary[1]);
					const float b3 = static_cast<float>(body.color_tertiary[2]);
					r_surf = r_surf * (1.0f - polar) + r3 * polar;
					g_surf = g_surf * (1.0f - polar) + g3 * polar;
					b_surf = b_surf * (1.0f - polar) + b3 * polar;
					if (body.ring_system_enabled > 0.5) {
						const float equatorial_band = std::pow(std::clamp(1.0f - std::abs(static_cast<float>(theta) - 1.57079633f) * 3.5f, 0.0f, 1.0f), 2.0f) * 0.35f;
						r_surf *= (1.0f - equatorial_band);
						g_surf *= (1.0f - equatorial_band);
						b_surf *= (1.0f - equatorial_band);
					}
				} else if (mode == 9U) {
					const float crack = std::pow(std::clamp(1.0f - std::abs(n_val) * 2.2f, 0.0f, 1.0f), 6.0f);
					r_surf = r_surf * (1.0f - crack) + r2 * crack;
					g_surf = g_surf * (1.0f - crack) + g2 * crack;
					b_surf = b_surf * (1.0f - crack) + b2 * crack;
					const float shimmer = std::clamp((n_val_secondary + 1.0f) * 0.25f, 0.0f, 0.5f);
					const float r3 = static_cast<float>(body.color_tertiary[0]);
					const float g3 = static_cast<float>(body.color_tertiary[1]);
					const float b3 = static_cast<float>(body.color_tertiary[2]);
					r_surf = r_surf * (1.0f - shimmer) + r3 * shimmer;
					g_surf = g_surf * (1.0f - shimmer) + g3 * shimmer;
					b_surf = b_surf * (1.0f - shimmer) + b3 * shimmer;
				} else if (mode == 10U) {
					const float crack_glow = std::pow(std::clamp(1.0f - std::abs(n_val) * 1.8f, 0.0f, 1.0f), 4.0f);
					const float r3 = static_cast<float>(body.color_tertiary[0]);
					const float g3 = static_cast<float>(body.color_tertiary[1]);
					const float b3 = static_cast<float>(body.color_tertiary[2]);
					r_surf = r_surf * (1.0f - crack_glow) + r3 * crack_glow * 2.2f;
					g_surf = g_surf * (1.0f - crack_glow) + g3 * crack_glow * 2.2f;
					b_surf = b_surf * (1.0f - crack_glow) + b3 * crack_glow * 2.2f;
					const float patchiness = std::clamp((n_val_secondary + 1.0f) * 0.5f, 0.0f, 1.0f);
					r_surf = r_surf * (1.0f - patchiness * 0.3f) + r2 * patchiness * 0.3f;
					g_surf = g_surf * (1.0f - patchiness * 0.3f) + g2 * patchiness * 0.3f;
					b_surf = b_surf * (1.0f - patchiness * 0.3f) + b2 * patchiness * 0.3f;
				} else if (mode == 11U) {
					const float mix_t = std::clamp((n_val + 1.0f) * 0.5f, 0.0f, 1.0f);
					r_surf = r_surf * (1.0f - mix_t) + r2 * mix_t;
					g_surf = g_surf * (1.0f - mix_t) + g2 * mix_t;
					b_surf = b_surf * (1.0f - mix_t) + b2 * mix_t;
					city_lights_mode = true;
					city_lights_speckle = std::clamp((n_val_secondary + 1.0f) * 0.5f, 0.0f, 1.0f);
				} else if (mode == 12U) {
					const float wisp1 = FastNoise3D::fbm(sample_x * 0.5f, sample_y * 0.5f, sample_z * 0.5f, 3, 0.6f);
					const float wisp2 = FastNoise3D::fbm(sample_x * 1.7f + 5.0f, sample_y * 1.7f, sample_z * 1.7f - 5.0f, 3, 0.6f);
					const float t_1 = std::clamp((wisp1 + 1.0f) * 0.5f, 0.0f, 1.0f);
					const float t_2 = std::clamp((wisp2 + 1.0f) * 0.5f, 0.0f, 1.0f);
					const float r3 = static_cast<float>(body.color_tertiary[0]);
					const float g3 = static_cast<float>(body.color_tertiary[1]);
					const float b3 = static_cast<float>(body.color_tertiary[2]);
					r_surf = r_surf * (1.0f - t_1) * (1.0f - t_2) + r2 * t_1 * (1.0f - t_2) + r3 * t_2;
					g_surf = g_surf * (1.0f - t_1) * (1.0f - t_2) + g2 * t_1 * (1.0f - t_2) + g3 * t_2;
					b_surf = b_surf * (1.0f - t_1) * (1.0f - t_2) + b2 * t_1 * (1.0f - t_2) + b3 * t_2;
				} else {
					const float mix_t = std::clamp((n_val + 1.0f) * 0.5f, 0.0f, 1.0f);
					r_surf = r_surf * (1.0f - mix_t) + r2 * mix_t;
					g_surf = g_surf * (1.0f - mix_t) + g2 * mix_t;
					b_surf = b_surf * (1.0f - mix_t) + b2 * mix_t;
				}
			}

			std::array<float, 3> body_emissive = photo_emissive;
			float layer_cover = 0.0f;
			if (shade_surface) {
				const float sun_facing = static_cast<float>(effective_sun_facing);
				SurfaceShadingState shading_state;
				shading_state.color = {r_surf, g_surf, b_surf};
				shading_state.emissive = photo_emissive;
				shading_state.city_lights = city_lights_mode;
				shading_state.city_speckle = city_lights_speckle;
				BodySurfaceShading::apply<FastNoise3D>(body, active_texture_mode, static_cast<float>(theta), static_cast<float>(phi), static_cast<float>(params.time), sun_facing, shading_state, static_cast<float>(view_dot_n));
				r_surf = shading_state.color[0];
				g_surf = shading_state.color[1];
				b_surf = shading_state.color[2];
				city_lights_mode = shading_state.city_lights;
				city_lights_speckle = shading_state.city_speckle;
				body_emissive = shading_state.emissive;
				layer_cover = shading_state.layer_cover;
			}

			double diffuse_term = occluded ? 0.0 : (light.lit ? std::max(0.0, raw_ndl) : 1.0);
			double specular_term = 0.0;
			if (!occluded && !lod_point && lighting_detail != BodyLightingDetail::Minimal && diffuse_term > 0.0 && has_light_source) {
				const double half_x = light_dir_x - ray_dir[0];
				const double half_y = light_dir_y - ray_dir[1];
				const double half_z = light_dir_z - ray_dir[2];
				const double half_len = std::sqrt(half_x * half_x + half_y * half_y + half_z * half_z);
				if (half_len > 1e-9) {
					const double spec_dot = std::max(0.0, (nx * half_x + ny * half_y + nz * half_z) / half_len);
					const double roughness = std::clamp(body.specular_roughness, 0.0, 1.0);
					const double shininess = 4.0 + (1.0 - roughness) * 80.0;
					specular_term = std::pow(spec_dot, shininess) * (1.0 - roughness) * 0.6;
				}
			}

			const std::array<float, 3> solar_atmo_trans = (!lod_simple && enable_atmo)
				? AtmospherePhysicsEvaluator::solar_transmittance(body, std::array<double, 3>{nx, ny, nz}, light.direction, light.lit, occluded, params.body_atmosphere_global_intensity, g_over_c2)
				: std::array<float, 3>{1.0f, 1.0f, 1.0f};
			std::array<float, 3> light_factor{1.0f, 1.0f, 1.0f};
			if (!lod_point) {
				const float lit_amount = light.lit
					? static_cast<float>(occluded ? 0.0 : BodyLighting::wrapped_diffuse(raw_ndl, terminator_softness))
					: 1.0f;
				const float ambient_level = light.lit ? params.light_ambient : 0.0f;
				const float direct_level = lit_amount * light.intensity;
				for (size_t c = 0; c < 3; ++c) {
					light_factor[c] = ambient_level + direct_level * light.color[c] * solar_atmo_trans[c];
				}
				if (params.body_emission_lighting_enabled != 0U && lighting_detail != BodyLightingDetail::Minimal) {
					const auto emitted = BodyLighting::emitted_irradiance(params, std::array<double, 3>{hit_x, hit_y, hit_z}, std::array<double, 3>{nx, ny, nz}, bodies, body_index, light.source_body_index);
					for (size_t c = 0; c < 3; ++c) {
						light_factor[c] += emitted[c];
					}
				}
			}
			const float self_glow = static_cast<float>(std::max(body.emission_intensity, 0.0)) * std::max(body.emission_color[3], 0.0f);
			if (self_glow > 0.0f) {
				for (size_t c = 0; c < 3; ++c) {
					light_factor[c] += self_glow;
				}
			}

			const float specular_scaled = static_cast<float>(specular_term) * light.intensity * params.light_specular_scale;
			r_surf = r_surf * light_factor[0] + specular_scaled * light.color[0] * solar_atmo_trans[0] * 0.9f;
			g_surf = g_surf * light_factor[1] + specular_scaled * light.color[1] * solar_atmo_trans[1] * 0.95f;
			b_surf = b_surf * light_factor[2] + specular_scaled * light.color[2] * solar_atmo_trans[2];

			const float emissive_scale = is_photo_mode ? (1.0f + self_glow) : 1.0f;
			r_surf += body_emissive[0] * emissive_scale;
			g_surf += body_emissive[1] * emissive_scale;
			b_surf += body_emissive[2] * emissive_scale;

			if (!lod_point && body.thermal_inertia > 0.0f) {
				const std::array<double, 3> world_spin_axis = BodyOrientation::rotate(body_rotation, std::array<double, 3>{body.spin_axis[0], body.spin_axis[1], body.spin_axis[2]});
				const double ax_len = std::sqrt(world_spin_axis[0] * world_spin_axis[0] + world_spin_axis[1] * world_spin_axis[1] + world_spin_axis[2] * world_spin_axis[2]);
				const std::array<double, 3> ax = (ax_len > 1e-9) ? std::array<double, 3>{world_spin_axis[0] / ax_len, world_spin_axis[1] / ax_len, world_spin_axis[2] / ax_len} : std::array<double, 3>{0.0, 0.0, 1.0};
				const double lag = static_cast<double>(body.thermal_phase_lag_rad);
				const double c_lag = std::cos(lag);
				const double s_lag = std::sin(lag);
				const double ax_dot_l = ax[0] * light_dir_x + ax[1] * light_dir_y + ax[2] * light_dir_z;
				const std::array<double, 3> ax_cross_l{
					ax[1] * light_dir_z - ax[2] * light_dir_y,
					ax[2] * light_dir_x - ax[0] * light_dir_z,
					ax[0] * light_dir_y - ax[1] * light_dir_x
				};
				const std::array<double, 3> l_lag{
					light_dir_x * c_lag + ax_cross_l[0] * s_lag + ax[0] * ax_dot_l * (1.0 - c_lag),
					light_dir_y * c_lag + ax_cross_l[1] * s_lag + ax[1] * ax_dot_l * (1.0 - c_lag),
					light_dir_z * c_lag + ax_cross_l[2] * s_lag + ax[2] * ax_dot_l * (1.0 - c_lag)
				};
				const double thermal_ndl = light.lit ? (nx * l_lag[0] + ny * l_lag[1] + nz * l_lag[2]) : 1.0;
				const double cond = static_cast<double>(std::clamp(body.surface_conductivity, 0.0f, 1.0f));
				const float ret = std::clamp(body.night_heat_retention, 0.0f, 1.0f);
				const float therm_wrap = static_cast<float>(std::clamp((thermal_ndl + 0.15 + 0.65 * cond) / (1.15 + 0.65 * cond), 0.0, 1.0));
				const float residual_heat = (ret * 0.55f + (1.0f - ret * 0.55f) * therm_wrap) * body.thermal_inertia;
				const double eff_temp = body.temperature * (0.65 + 0.75 * static_cast<double>(residual_heat)) + static_cast<double>(body.tidal_heating_power) * 180.0;
				const auto planck_col = BodyLighting::blackbody_rgb(eff_temp);
				const float hot_emit = static_cast<float>(std::clamp((eff_temp - 550.0) / 1400.0, 0.0, 3.0)) * residual_heat;
				const float warm_ir = residual_heat * static_cast<float>(std::clamp(body.temperature / 1500.0, 0.02, 0.35)) * 0.32f;
				r_surf += planck_col[0] * hot_emit + warm_ir * 1.10f;
				g_surf += planck_col[1] * hot_emit + warm_ir * 0.42f;
				b_surf += planck_col[2] * hot_emit + warm_ir * 0.12f;
			}

			if (!lod_point && body.tidal_heating_power > 0.0f) {
				const float f_scale = std::clamp(body.geothermal_fissure_scale, 0.5f, 64.0f);
				const float sx = static_cast<float>(std::sin(theta) * std::cos(phi)) * f_scale;
				const float sy = static_cast<float>(std::sin(theta) * std::sin(phi)) * f_scale;
				const float sz = static_cast<float>(std::cos(theta)) * f_scale;
				const float fn1 = std::abs(FastNoise3D::fbm(sx, sy, sz, 3, 0.55f));
				const float fn2 = std::abs(FastNoise3D::fbm(sx * 1.9f + 13.7f, sy * 1.9f - 7.1f, sz * 1.9f + 5.3f, 2, 0.5f));
				const float crack = std::pow(std::clamp(1.0f - std::min(fn1, fn2) * 2.8f, 0.0f, 1.0f), 4.0f);
				const float tidal_strain_mod = 0.75f + 0.5f * std::clamp(body.tidal_love_k2, 0.0f, 1.5f) * static_cast<float>(std::sin(theta) * std::sin(theta));
				const float heat_p = body.tidal_heating_power * tidal_strain_mod;
				const float fissure_emit = crack * heat_p * body.geothermal_fissure_glow;
				const float crustal_ir = heat_p * 0.14f;
				r_surf += fissure_emit * 1.55f + crustal_ir * 1.10f;
				g_surf += fissure_emit * 0.62f + crustal_ir * 0.28f;
				b_surf += fissure_emit * 0.14f + crustal_ir * 0.04f;
			}

			if (city_lights_mode && body.night_side_light_intensity > 0.0 && !lod_point) {
				const float night_mask = static_cast<float>(std::clamp(1.0 - diffuse_term * 5.0, 0.0, 1.0)) * (1.0f - layer_cover);
				const float city_glow = night_mask * static_cast<float>(body.night_side_light_intensity) * city_lights_speckle;
				r_surf += city_glow * 1.1f;
				g_surf += city_glow * 0.95f;
				b_surf += city_glow * 0.6f;
			}

			if (enable_doppler) {
				const double vx = body.velocity[0];
				const double vy = body.velocity[1];
				const double vz = body.velocity[2];
				const double v_sq = vx * vx + vy * vy + vz * vz;
				if (v_sq > 1e-12) {
					const double beta = std::min(std::sqrt(v_sq), 0.9999);
					const double beta_dot_n = (vx * ray_dir[0] + vy * ray_dir[1] + vz * ray_dir[2]) / beta;
					const double gamma = 1.0 / std::sqrt(1.0 - beta * beta);
					const double doppler = 1.0 / (gamma * (1.0 - beta * beta_dot_n));
					const float d_factor = static_cast<float>(std::clamp(doppler * doppler * doppler, 0.1, 10.0));
					r_surf *= d_factor;
					g_surf *= d_factor;
					b_surf *= d_factor;
				}
			}

			if (enable_redshift && body.mass > 0.0) {
				const double z_factor = std::sqrt(std::max(1.0 - 2.0 * body.mass / radius, 0.05));
				const float z_f = static_cast<float>(z_factor);
				r_surf *= z_f;
				g_surf *= (z_f * 0.9f);
				b_surf *= (z_f * 0.7f);
			}

			if (enable_atmo && !lod_simple && body.atmosphere_mode != 2U) {
				if (march_handled_atmo) {
					r_surf = r_surf * march_res.transmittance[0] + march_res.in_scatter[0];
					g_surf = g_surf * march_res.transmittance[1] + march_res.in_scatter[1];
					b_surf = b_surf * march_res.transmittance[2] + march_res.in_scatter[2];
				} else {
					const auto atmo_rgb = AtmospherePhysicsEvaluator::evaluate(
						body,
						std::array<double, 3>{hit_x, hit_y, hit_z},
						ray_dir,
						std::array<double, 3>{nx, ny, nz},
						light.direction,
						light.color,
						light.intensity,
						light.lit,
						occluded,
						view_dot_n,
						params.body_atmosphere_global_intensity,
						std::array<float, 3>{r_surf, g_surf, b_surf},
						g_over_c2
					);
					r_surf = atmo_rgb[0];
					g_surf = atmo_rgb[1];
					b_surf = atmo_rgb[2];
				}
			}

			best_result.hit = true;
			best_result.t_hit = t;
			best_result.body_id = body.body_id;
			const auto finite_channel = [](float value) noexcept -> float {
				return std::isfinite(value) ? std::clamp(value, 0.0f, 10.0f) : 0.0f;
			};
			best_result.color.r = finite_channel(r_surf);
			best_result.color.g = finite_channel(g_surf);
			best_result.color.b = finite_channel(b_surf);
			best_result.color.a = 1.0f;
			best_result.color.status_flags |= PixelFlags::BODY_SURFACE_HIT;
		};

		if (use_bvh && (candidate_indices.empty() || candidate_indices.size() >= params.body_bvh_min_bodies)) {
			const std::array<double, 3> inv_dir = safe_inverse_direction(ray_dir);
			std::array<uint32_t, 64> bvh_stack{};
			size_t bvh_sp = 0;
			if (ray_aabb_hit(ray_pos, inv_dir, best_result.t_hit, bvh->nodes[0])) {
				bvh_stack[bvh_sp++] = 0U;
			}
			while (bvh_sp > 0) {
				const GpuBodyBvhNode& node = bvh->nodes[bvh_stack[--bvh_sp]];
				if ((node.count_or_right & kBvhLeafFlag) != 0U) {
					test_body(node.left_or_first);
				} else if (bvh_sp + 2 <= bvh_stack.size()) {
					if (ray_aabb_hit(ray_pos, inv_dir, best_result.t_hit, bvh->nodes[node.left_or_first])) {
						bvh_stack[bvh_sp++] = node.left_or_first;
					}
					if (ray_aabb_hit(ray_pos, inv_dir, best_result.t_hit, bvh->nodes[node.count_or_right])) {
						bvh_stack[bvh_sp++] = node.count_or_right;
					}
				}
			}
		} else {
			const size_t candidate_count = candidate_indices.empty() ? bodies.size() : candidate_indices.size();
			for (size_t candidate_i = 0; candidate_i < candidate_count; ++candidate_i) {
				const size_t body_index = candidate_indices.empty() ? candidate_i : static_cast<size_t>(candidate_indices[candidate_i]);
				test_body(body_index);
			}
		}

		return best_result;
	}

	[[nodiscard]] static BodyHitResult evaluate_3d_body_segment(
		const std::array<double, 3>& from,
		const std::array<double, 3>& to,
		std::span<const GpuBodyData> bodies,
		const GpuCameraPushConstants& params,
		std::span<const uint32_t> candidates,
		const BodyBvh* bvh = nullptr,
		const ComplexSceneGpuData* complex_scene = nullptr
	) noexcept {
		const double dx = to[0] - from[0];
		const double dy = to[1] - from[1];
		const double dz = to[2] - from[2];
		const double length = std::sqrt(dx * dx + dy * dy + dz * dz);
		if (length <= 1e-12) {
			return BodyHitResult{};
		}
		const std::array<double, 3> direction{dx / length, dy / length, dz / length};
		return evaluate_3d_bodies(from, direction, bodies, params, candidates, length + 1e-6, bvh, complex_scene);
	}

	[[nodiscard]] static bool ray_occluded_by_horizon(
		const std::array<double, 3>& origin,
		const std::array<double, 3>& direction,
		double horizon_radius,
		double max_distance
	) noexcept {
		if (horizon_radius <= 0.0) return false;
		const double b = origin[0] * direction[0] + origin[1] * direction[1] + origin[2] * direction[2];
		const double c = origin[0] * origin[0] + origin[1] * origin[1] + origin[2] * origin[2] - horizon_radius * horizon_radius;
		const double discriminant = b * b - c;
		if (discriminant < 0.0) return false;
		const double sqrt_disc = std::sqrt(discriminant);
		const double t_near = -b - sqrt_disc;
		const double t_far = -b + sqrt_disc;
		double t_hit = -1.0;
		if (t_near > 1e-6) t_hit = t_near;
		else if (t_far > 1e-6) t_hit = t_far;
		if (t_hit <= 1e-6) return false;
		return t_hit < max_distance;
	}

	[[nodiscard]] static BodyTileCullResult compute_body_screen_tiles(
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies,
		const ComplexSceneGpuData* complex_scene = nullptr
	) noexcept {
		BodyTileCullResult result;
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		constexpr size_t TILE = 32;
		const size_t tiles_x = (width + TILE - 1) / TILE;
		const size_t tiles_y = (height + TILE - 1) / TILE;
		result.total_tile_count = tiles_x * tiles_y;
		result.tile_mask.assign(result.total_tile_count, 0U);
		result.tile_offsets.assign(result.total_tile_count, 0U);
		result.tile_counts.assign(result.total_tile_count, 0U);
		if (bodies.empty() || result.total_tile_count == 0) {
			return result;
		}

		const double aspect = static_cast<double>(width) / static_cast<double>(height);
		const auto proj_mode = static_cast<Observer::ProjectionMode>(params.projection_mode);
		const double fov_rad = params.field_of_view_rad;
		const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);

		const double fwd_x = params.tetrad_e1[1], fwd_y = params.tetrad_e1[2], fwd_z = params.tetrad_e1[3];
		const double rgt_x = params.tetrad_e2[1], rgt_y = params.tetrad_e2[2], rgt_z = params.tetrad_e2[3];
		const double up_x  = params.tetrad_e3[1], up_y  = params.tetrad_e3[2], up_z  = params.tetrad_e3[3];

		const double r_obs = params.observer_position[1];
		const double theta_obs = params.observer_position[2];
		const double phi_obs = params.observer_position[3];
		const std::array<double, 3> obs_pos{
			r_obs * std::sin(theta_obs) * std::cos(phi_obs),
			r_obs * std::sin(theta_obs) * std::sin(phi_obs),
			r_obs * std::cos(theta_obs)
		};

		std::vector<uint8_t> cover_all(bodies.size(), 0U);
		std::vector<std::array<size_t, 4>> body_tile_bounds(bodies.size());

		for (size_t bi = 0; bi < bodies.size(); ++bi) {
			const auto& b = bodies[bi];
			double radius = std::max(b.radius, 1e-6);
			if (b.preset_3d == 8U) {
				radius = std::max(radius, static_cast<double>(b.disk.outer_radius_mass_units) * std::max(b.mass, 1e-6));
			}
			const double oblateness = std::clamp(b.oblateness_ratio, 0.1, 5.0);
			const double atmo_scale = (b.atmosphere_detail_level > 0U && b.atmosphere_mode != 2U && b.atmosphere_thickness > 0.0)
				? (1.0 + std::clamp(static_cast<double>(b.atmosphere_scale_height) * 5.5, 0.03, 0.75))
				: 1.0;
			double complex_scale_mult = 1.0;
			if (complex_scene != nullptr && b.complex_shape_index < complex_scene->shapes.size()) {
				const auto& cs = complex_scene->shapes[b.complex_shape_index];
				complex_scale_mult = static_cast<double>(std::max({cs.axis_scale_x, cs.axis_scale_y, cs.axis_scale_z}) * std::max(cs.bound_radius, 0.2f));
			}
			const double bounding_radius = radius * std::max(1.0, oblateness) * atmo_scale * complex_scale_mult * 1.2;

			const double cx = b.position[0] - obs_pos[0];
			const double cy = b.position[1] - obs_pos[1];
			const double cz = b.position[2] - obs_pos[2];
			const double center_dist = std::sqrt(cx * cx + cy * cy + cz * cz);

			if (center_dist <= bounding_radius * 1.05 || b.preset_3d == 8U) {
				cover_all[bi] = 1U;
				for (size_t t = 0; t < result.total_tile_count; ++t) {
					if (result.tile_mask[t] == 0U) {
						result.tile_mask[t] = 1U;
						++result.marked_tile_count;
					}
					++result.tile_counts[t];
				}
				continue;
			}

			const std::array<std::array<double, 3>, 7> offsets{{
				{0.0, 0.0, 0.0},
				{bounding_radius, 0.0, 0.0},
				{-bounding_radius, 0.0, 0.0},
				{0.0, bounding_radius, 0.0},
				{0.0, -bounding_radius, 0.0},
				{0.0, 0.0, bounding_radius},
				{0.0, 0.0, -bounding_radius}
			}};

			bool any_visible = false;
			double u_min = 1e18, u_max = -1e18, v_min = 1e18, v_max = -1e18;

			for (const auto& off : offsets) {
				const double px = cx + off[0];
				const double py = cy + off[1];
				const double pz = cz + off[2];

				const double fwd = px * fwd_x + py * fwd_y + pz * fwd_z;
				const double right = px * rgt_x + py * rgt_y + pz * rgt_z;
				const double up = px * up_x + py * up_y + pz * up_z;

				const auto uv = Observer::direction_to_screen_uv(proj_mode, fwd, right, up, fov_rad);
				if (!uv.has_value()) continue;

				double u_screen = uv->first;
				double v_screen = uv->second;
				if (is_allsky) {
					if ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U) {
						if (aspect < 2.0) {
							u_screen /= std::max(aspect * 0.5, 1e-9);
						} else if (aspect > 2.0) {
							v_screen /= std::max(2.0 / aspect, 1e-9);
						}
					}
				} else {
					u_screen /= std::max(aspect, 1e-9);
				}
				if (!std::isfinite(u_screen) || !std::isfinite(v_screen)) continue;

				any_visible = true;
				u_min = std::min(u_min, u_screen);
				u_max = std::max(u_max, u_screen);
				v_min = std::min(v_min, v_screen);
				v_max = std::max(v_max, v_screen);
			}

			if (!any_visible) {
				cover_all[bi] = 2U;
				continue;
			}

			constexpr double margin = 0.03;
			const double px0 = ((u_min - margin) * 0.5 + 0.5) * static_cast<double>(width);
			const double px1 = ((u_max + margin) * 0.5 + 0.5) * static_cast<double>(width);
			const double py0 = (1.0 - (v_max + margin)) * 0.5 * static_cast<double>(height);
			const double py1 = (1.0 - (v_min - margin)) * 0.5 * static_cast<double>(height);

			if (px1 < 0.0 || py1 < 0.0 || px0 > static_cast<double>(width) || py0 > static_cast<double>(height)) {
				cover_all[bi] = 2U;
				continue;
			}

			const size_t tx0 = static_cast<size_t>(std::clamp(std::floor(px0 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_x - 1)));
			const size_t tx1 = static_cast<size_t>(std::clamp(std::floor(px1 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_x - 1)));
			const size_t ty0 = static_cast<size_t>(std::clamp(std::floor(py0 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_y - 1)));
			const size_t ty1 = static_cast<size_t>(std::clamp(std::floor(py1 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_y - 1)));
			body_tile_bounds[bi] = {tx0, tx1, ty0, ty1};

			for (size_t ty = ty0; ty <= ty1; ++ty) {
				for (size_t tx = tx0; tx <= tx1; ++tx) {
					const size_t idx = ty * tiles_x + tx;
					if (result.tile_mask[idx] == 0U) {
						result.tile_mask[idx] = 1U;
						++result.marked_tile_count;
					}
					++result.tile_counts[idx];
				}
			}
		}

		size_t total_candidates = 0;
		for (size_t t = 0; t < result.total_tile_count; ++t) {
			result.tile_offsets[t] = static_cast<uint32_t>(total_candidates);
			total_candidates += result.tile_counts[t];
		}
		result.candidate_pool.resize(total_candidates);

		std::vector<uint32_t> written(result.total_tile_count, 0U);
		for (size_t bi = 0; bi < bodies.size(); ++bi) {
			if (cover_all[bi] == 2U) continue;
			if (cover_all[bi] == 1U) {
				for (size_t t = 0; t < result.total_tile_count; ++t) {
					if (written[t] < result.tile_counts[t]) {
						result.candidate_pool[result.tile_offsets[t] + written[t]++] = static_cast<uint32_t>(bi);
					}
				}
				continue;
			}
			const auto& bounds = body_tile_bounds[bi];
			for (size_t ty = bounds[2]; ty <= bounds[3]; ++ty) {
				for (size_t tx = bounds[0]; tx <= bounds[1]; ++tx) {
					const size_t idx = ty * tiles_x + tx;
					if (written[idx] < result.tile_counts[idx]) {
						result.candidate_pool[result.tile_offsets[idx] + written[idx]++] = static_cast<uint32_t>(bi);
					}
				}
			}
		}

		return result;
	}
};

}
