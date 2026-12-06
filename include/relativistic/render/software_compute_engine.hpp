#pragma once

#include "relativistic/core/kerr_schild_null_integrator.hpp"
#include "relativistic/core/math/christoffel.hpp"
#include "relativistic/core/math/geodesic_bundle.hpp"
#include "relativistic/core/schwarzschild_null_integrator.hpp"
#include "relativistic/core/spherical_planar_null_integrator.hpp"
#include "relativistic/core/thread_pool.hpp"
#include "relativistic/cosmology/dark_energy_models.hpp"
#include "relativistic/dark_matter/dark_matter_field.hpp"
#include "relativistic/magnetosphere/blandford_znajek.hpp"
#include "relativistic/metrics/eddington_finkelstein.hpp"
#include "relativistic/metrics/kerr_invariants.hpp"
#include "relativistic/metrics/kerr_newman.hpp"
#include "relativistic/metrics/kerr_schild.hpp"
#include "relativistic/metrics/kerr.hpp"
#include "relativistic/metrics/lemaitre_tolman_bondi.hpp"
#include "relativistic/metrics/null_cone_quantum.hpp"
#include "relativistic/metrics/painleve_gullstrand.hpp"
#include "relativistic/metrics/reissner_nordstrom.hpp"
#include "relativistic/metrics/schwarzschild_de_sitter.hpp"
#include "relativistic/metrics/schwarzschild.hpp"
#include "relativistic/metrics/subsidiary_source_field.hpp"
#include "relativistic/metrics/vaidya_evaporating.hpp"
#include "relativistic/modified_gravity/teves.hpp"
#include "relativistic/observer/direction_projection.hpp"
#include "relativistic/observer/observer_aberration.hpp"
#include "relativistic/observer/observer_tetrad.hpp"
#include "relativistic/optics/carter_ray_classifier.hpp"
#include "relativistic/optics/cie_observer.hpp"
#include "relativistic/optics/spectrum.hpp"
#include "relativistic/optics/textures/earth_texture_image.hpp"
#include "relativistic/optics/textures/sky_panorama_image.hpp"
#include "relativistic/render/accretion_disk/accretion_disk_model.hpp"
#include "relativistic/render/accretion_disk/hydro_disk_shading.hpp"
#include "relativistic/render/bodies/atmosphere_physics.hpp"
#include "relativistic/render/bodies/body_lighting.hpp"
#include "relativistic/render/bodies/body_orientation.hpp"
#include "relativistic/render/bodies/body_surface_shading.hpp"
#include "relativistic/render/bodies/earth_surface_shading.hpp"
#include "relativistic/render/bodies/earth_terminator.hpp"
#include "relativistic/render/bodies/earth_texture_requirements.hpp"
#include "relativistic/render/double_single.hpp"
#include "relativistic/render/gpu_types.hpp"
#include <vector>
#include <span>
#include <thread>
#include <atomic>
#include <cmath>
#include <numbers>
#include <algorithm>
#include <array>
#include <utility>
#include <chrono>

namespace Relativistic::Render {

class SoftwareComputeEngine {
public:
	struct RenderStageStats {
		std::atomic<int64_t> tile_prepass_skip_ns{0};
		std::atomic<int64_t> full_trace_ns{0};
		std::atomic<uint64_t> tile_prepass_skip_count{0};
		std::atomic<uint64_t> full_trace_tile_count{0};
		std::atomic<uint64_t> body_tile_count{0};
		std::atomic<uint64_t> total_tile_count{0};
	};

private:
	[[nodiscard]] static constexpr uint32_t hash_u32(uint32_t x) noexcept {
		x ^= x >> 16;
		x *= 0x7feb352dU;
		x ^= x >> 15;
		x *= 0x846ca68bU;
		x ^= x >> 16;
		return x;
	}

	[[nodiscard]] static float hash_to_float(uint32_t x) noexcept {
		return static_cast<float>(hash_u32(x) & 0x00FFFFFFU) * (1.0f / 16777216.0f);
	}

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

	[[nodiscard]] static BodyHitResult evaluate_3d_bodies(
		const std::array<double, 3>& ray_pos,
		const std::array<double, 3>& ray_dir,
		std::span<const GpuBodyData> bodies,
		const GpuCameraPushConstants& params,
		std::span<const uint32_t> candidate_indices = {},
		double max_distance = 1e30
	) noexcept {
		BodyHitResult best_result{};
		if (bodies.empty()) return best_result;
		best_result.t_hit = max_distance;

		const bool enable_doppler = (params.render_flags & RenderFlags::ENABLE_BODY_DOPPLER_BEAMING) != 0U;
		const bool enable_redshift = (params.render_flags & RenderFlags::ENABLE_BODY_GRAV_REDSHIFT) != 0U;
		const bool enable_atmo = (params.render_flags & RenderFlags::ENABLE_ATMOSPHERE_SCATTERING) != 0U;
		const auto lighting_detail = static_cast<BodyLightingDetail>(std::min(params.body_lighting_detail, kBodyLightingDetailCount - 1U));
		const uint32_t shadow_caster_limit = std::max(params.body_shadow_caster_limit, 1U);

		const size_t candidate_count = candidate_indices.empty() ? bodies.size() : candidate_indices.size();
		for (size_t candidate_i = 0; candidate_i < candidate_count; ++candidate_i) {
			const size_t body_index = candidate_indices.empty() ? candidate_i : static_cast<size_t>(candidate_indices[candidate_i]);
			if (body_index >= bodies.size()) continue;
			const auto& body = bodies[body_index];
			if (body.preset_3d == 8U) continue;
			const double bx = body.position[0];
			const double by = body.position[1];
			const double bz = body.position[2];
			if (!std::isfinite(bx) || !std::isfinite(by) || !std::isfinite(bz) || !std::isfinite(body.radius)) continue;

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

			const bool has_extended_atmo = enable_atmo && (body.atmosphere_mode != 2U) && (body.atmosphere_detail_level > 0U) && (body.atmosphere_thickness > 0.0) && (params.body_atmosphere_global_intensity > 0.0);
			const double atmo_outer_mult = has_extended_atmo ? (1.0 + AtmospherePhysicsEvaluator::shell_fraction(body)) : 1.0;
			const double max_axis = std::max({scale_a, scale_b, scale_c}) * atmo_outer_mult;
			const double dist_center_sq = ox * ox + oy * oy + oz * oz;
			const double b_proj = ox * ray_dir[0] + oy * ray_dir[1] + oz * ray_dir[2];
			const double c_sph = dist_center_sq - max_axis * max_axis;
			if (c_sph > 0.0 && b_proj > 0.0) continue;
			if (b_proj * b_proj - c_sph < 0.0) continue;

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
						continue;
					}
				}
			}

			if (!march_handled_atmo) {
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
					continue;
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

			const double norm_lz = std::clamp(lz / scale_c, -1.0, 1.0);
			const double theta = std::acos(norm_lz);
			const double phi = std::atan2(ly, lx);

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
				for (size_t shadow_i = 0; shadow_i < bodies.size(); ++shadow_i) {
					if (casters_tested >= shadow_caster_limit) break;
					if (shadow_i == body_index || static_cast<int>(shadow_i) == light.source_body_index) continue;
					const auto& occluder = bodies[shadow_i];
					if (occluder.body_id >= kBeaconBodyIdBase) continue;
					++casters_tested;
					const double ocx = occluder.position[0] - hit_x;
					const double ocy = occluder.position[1] - hit_y;
					const double ocz = occluder.position[2] - hit_z;
					const double proj = ocx * light_dir_x + ocy * light_dir_y + ocz * light_dir_z;
					if (proj <= 1e-6 || proj >= to_light_len) continue;
					const double closest_x = hit_x + light_dir_x * proj - occluder.position[0];
					const double closest_y = hit_y + light_dir_y * proj - occluder.position[1];
					const double closest_z = hit_z + light_dir_z * proj - occluder.position[2];
					const double dist_sq = closest_x * closest_x + closest_y * closest_y + closest_z * closest_z;
					const double occluder_radius = std::max(occluder.radius, 1e-6) * std::max(occluder.oblateness_ratio, 1.0);
					if (dist_sq < occluder_radius * occluder_radius) {
						occluded = true;
						break;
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
					if (Optics::kBodyTextureDescriptors[static_cast<size_t>(texture_id)].is_emissive_star) {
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
		}

		return best_result;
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

	struct BodyTileCullResult {
		std::vector<uint8_t> tile_mask{};
		std::vector<uint32_t> tile_offsets{};
		std::vector<uint32_t> tile_counts{};
		std::vector<uint32_t> candidate_pool{};
		size_t marked_tile_count{0};
		size_t total_tile_count{0};
	};

	[[nodiscard]] static BodyTileCullResult compute_body_screen_tiles(
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> source_bodies
	) noexcept {
		std::vector<GpuBodyData> culling_storage(source_bodies.begin(), source_bodies.end());
		for (auto& culling_body : culling_storage) {
			if (culling_body.preset_3d == 8U) {
				culling_body.radius = std::max(culling_body.radius, static_cast<double>(culling_body.disk.outer_radius_mass_units) * std::max(culling_body.mass, 1e-6));
			}
		}
		const std::span<const GpuBodyData> bodies(culling_storage);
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

		for (size_t bi = 0; bi < bodies.size(); ++bi) {
			const auto& b = bodies[bi];
			const double radius = std::max(b.radius, 1e-6);
			const double oblateness = std::clamp(b.oblateness_ratio, 0.1, 5.0);
			const double atmo_scale = (b.atmosphere_detail_level > 0U && b.atmosphere_mode != 2U && b.atmosphere_thickness > 0.0)
				? (1.0 + std::clamp(static_cast<double>(b.atmosphere_scale_height) * 5.5, 0.03, 0.75))
				: 1.0;
			const double bounding_radius = radius * std::max(1.0, oblateness) * atmo_scale * 1.2;

			const double cx = b.position[0] - obs_pos[0];
			const double cy = b.position[1] - obs_pos[1];
			const double cz = b.position[2] - obs_pos[2];
			const double center_dist = std::sqrt(cx * cx + cy * cy + cz * cz);

			if (center_dist <= bounding_radius * 1.05 || b.preset_3d == 8U) {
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

				const double u_screen = is_allsky ? uv->first : (uv->first / std::max(aspect, 1e-9));
				const double v_screen = uv->second;
				if (!std::isfinite(u_screen) || !std::isfinite(v_screen)) continue;

				any_visible = true;
				u_min = std::min(u_min, u_screen);
				u_max = std::max(u_max, u_screen);
				v_min = std::min(v_min, v_screen);
				v_max = std::max(v_max, v_screen);
			}

			if (!any_visible) continue;

			constexpr double margin = 0.03;
			const double px0 = ((u_min - margin) * 0.5 + 0.5) * static_cast<double>(width);
			const double px1 = ((u_max + margin) * 0.5 + 0.5) * static_cast<double>(width);
			const double py0 = ((v_min - margin) * 0.5 + 0.5) * static_cast<double>(height);
			const double py1 = ((v_max + margin) * 0.5 + 0.5) * static_cast<double>(height);

			if (px1 < 0.0 || py1 < 0.0 || px0 > static_cast<double>(width) || py0 > static_cast<double>(height)) {
				continue;
			}

			const size_t tx0 = static_cast<size_t>(std::clamp(std::floor(px0 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_x - 1)));
			const size_t tx1 = static_cast<size_t>(std::clamp(std::floor(px1 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_x - 1)));
			const size_t ty0 = static_cast<size_t>(std::clamp(std::floor(py0 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_y - 1)));
			const size_t ty1 = static_cast<size_t>(std::clamp(std::floor(py1 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_y - 1)));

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
			const auto& b = bodies[bi];
			const double radius = std::max(b.radius, 1e-6);
			const double oblateness = std::clamp(b.oblateness_ratio, 0.1, 5.0);
			const double atmo_scale = (b.atmosphere_detail_level > 0U && b.atmosphere_mode != 2U && b.atmosphere_thickness > 0.0)
				? (1.0 + std::clamp(static_cast<double>(b.atmosphere_scale_height) * 5.5, 0.03, 0.75))
				: 1.0;
			const double bounding_radius = radius * std::max(1.0, oblateness) * atmo_scale * 1.2;

			const double cx = b.position[0] - obs_pos[0];
			const double cy = b.position[1] - obs_pos[1];
			const double cz = b.position[2] - obs_pos[2];
			const double center_dist = std::sqrt(cx * cx + cy * cy + cz * cz);

			if (center_dist <= bounding_radius * 1.05 || b.preset_3d == 8U) {
				for (size_t t = 0; t < result.total_tile_count; ++t) {
					if (written[t] < result.tile_counts[t]) {
						result.candidate_pool[result.tile_offsets[t] + written[t]++] = static_cast<uint32_t>(bi);
					}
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

				const double u_screen = is_allsky ? uv->first : (uv->first / std::max(aspect, 1e-9));
				const double v_screen = uv->second;
				if (!std::isfinite(u_screen) || !std::isfinite(v_screen)) continue;

				any_visible = true;
				u_min = std::min(u_min, u_screen);
				u_max = std::max(u_max, u_screen);
				v_min = std::min(v_min, v_screen);
				v_max = std::max(v_max, v_screen);
			}

			if (!any_visible) continue;

			constexpr double margin = 0.03;
			const double px0 = ((u_min - margin) * 0.5 + 0.5) * static_cast<double>(width);
			const double px1 = ((u_max + margin) * 0.5 + 0.5) * static_cast<double>(width);
			const double py0 = ((v_min - margin) * 0.5 + 0.5) * static_cast<double>(height);
			const double py1 = ((v_max + margin) * 0.5 + 0.5) * static_cast<double>(height);

			if (px1 < 0.0 || py1 < 0.0 || px0 > static_cast<double>(width) || py0 > static_cast<double>(height)) {
				continue;
			}

			const size_t tx0 = static_cast<size_t>(std::clamp(std::floor(px0 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_x - 1)));
			const size_t tx1 = static_cast<size_t>(std::clamp(std::floor(px1 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_x - 1)));
			const size_t ty0 = static_cast<size_t>(std::clamp(std::floor(py0 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_y - 1)));
			const size_t ty1 = static_cast<size_t>(std::clamp(std::floor(py1 / static_cast<double>(TILE)), 0.0, static_cast<double>(tiles_y - 1)));

			for (size_t ty = ty0; ty <= ty1; ++ty) {
				for (size_t tx = tx0; tx <= tx1; ++tx) {
					const size_t idx = ty * tiles_x + tx;
					if (written[idx] < result.tile_counts[idx]) {
						result.candidate_pool[result.tile_offsets[idx] + written[idx]++] = static_cast<uint32_t>(bi);
					}
				}
			}
		}

		return result;
	}

public:
	struct TileRegion {
		uint32_t origin_x{0};
		uint32_t origin_y{0};
		uint32_t width{0};
		uint32_t height{0};
	};

	[[nodiscard]] static bool dispatch_tile(
		const GpuCameraPushConstants& params,
		const TileRegion& region,
		std::span<GpuPixelOutput> tile_output,
		std::span<const GpuBodyData> bodies,
		const std::atomic<bool>* cancel_flag = nullptr
	) noexcept {
		constexpr size_t TILE = 32;
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const size_t tile_pixels = static_cast<size_t>(region.width) * static_cast<size_t>(region.height);
		if (width == 0 || height == 0 || tile_pixels == 0 || tile_output.size() < tile_pixels) {
			return false;
		}
		if (region.width > TILE || region.height > TILE || (region.origin_x % TILE) != 0 || (region.origin_y % TILE) != 0) {
			return false;
		}
		if (static_cast<size_t>(region.origin_x) + region.width > width || static_cast<size_t>(region.origin_y) + region.height > height) {
			return false;
		}

		try {
			static thread_local std::vector<GpuPixelOutput> strip;
			static thread_local std::vector<uint8_t> selection;
			static thread_local std::vector<uint8_t> exclusion;
			static thread_local Core::ThreadPool inline_pool(1);

			const size_t strip_pixels = width * static_cast<size_t>(region.height);
			if (strip.size() < strip_pixels) {
				strip.resize(strip_pixels);
			}
			for (uint32_t row = 0; row < region.height; ++row) {
				std::fill_n(strip.begin() + static_cast<std::ptrdiff_t>(static_cast<size_t>(row) * width + region.origin_x), region.width, GpuPixelOutput{});
			}

			const size_t tiles_x = (width + TILE - 1) / TILE;
			const size_t tiles_y = (height + TILE - 1) / TILE;
			const size_t tile_total = tiles_x * tiles_y;
			const size_t tile_slot = (region.origin_y / TILE) * tiles_x + (region.origin_x / TILE);
			selection.assign(tile_total, 0U);
			selection[tile_slot] = 1U;
			exclusion.assign(tile_total, 1U);
			exclusion[tile_slot] = 0U;

			GpuCameraPushConstants window = params;
			window.dispatch_row_offset = region.origin_y;
			window.dispatch_row_count = region.height;
			window.interlace_mode = 0U;
			window.render_flags &= ~RenderFlags::USE_PER_FRAME_THREADS;
			GpuCameraPushConstants simd_window = window;
			simd_window.render_flags |= RenderFlags::USE_TILED_DISTRIBUTION;
			GpuCameraPushConstants scalar_window = window;
			scalar_window.render_flags &= ~RenderFlags::USE_TILED_DISTRIBUTION;

			const std::span<GpuPixelOutput> strip_span(strip.data(), strip_pixels);
			const std::span<const uint8_t> only_selected(selection);
			const std::span<const uint8_t> all_but_selected(exclusion);

			Optics::EarthTextureLoader::instance().trim_when_idle(EarthTextureRequirements::gather(bodies).any());

			const bool heavy = HydroDiskShader::requires_scalar_pipeline(params.hydro_disk)
				|| params.jet.enabled > 0.5f
				|| DarkMatter::DarkMatterLensing::is_active(params.dark_matter)
				|| params.metric_type >= 7U;
			bool has_spacetime_sources = false;
			for (const auto& b : bodies) {
				if (b.preset_3d == 8U) {
					has_spacetime_sources = true;
					break;
				}
			}
			const bool single_precision = (params.precision_mode == static_cast<uint32_t>(PrecisionMode::DoubleSingleEmulation));
			const bool scalar_only = heavy
				|| has_spacetime_sources
				|| (params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U
				|| (params.render_flags & RenderFlags::USE_SCALAR_PIPELINE) != 0U
				|| requires_exact_metric_path(params)
				|| (!single_precision && Observer::has_observer_boost(params.observer_boost));

			BodyTileCullResult cull;
			bool body_tile = false;
			if (!scalar_only && !bodies.empty()) {
				cull = compute_body_screen_tiles(params, bodies);
				body_tile = tile_slot < cull.tile_mask.size() && cull.tile_mask[tile_slot] != 0U;
			}

			if (single_precision) {
				dispatch_ds_scalar(scalar_window, strip_span, bodies, &inline_pool, cancel_flag, only_selected, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
			} else if (scalar_only) {
				dispatch_fp64_scalar(scalar_window, strip_span, bodies, &inline_pool, cancel_flag, only_selected);
			} else if (body_tile) {
				dispatch_fp64_scalar(scalar_window, strip_span, bodies, &inline_pool, cancel_flag, only_selected, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
			} else {
				dispatch_fp64_simd(simd_window, strip_span, &inline_pool, cancel_flag, nullptr, all_but_selected);
			}

			if (cancel_flag != nullptr && cancel_flag->load(std::memory_order_relaxed)) {
				return false;
			}
			for (uint32_t row = 0; row < region.height; ++row) {
				const GpuPixelOutput* source = strip.data() + static_cast<size_t>(row) * width + region.origin_x;
				std::copy_n(source, region.width, tile_output.data() + static_cast<size_t>(row) * region.width);
			}
			return true;
		} catch (...) {
			return false;
		}
	}

	[[nodiscard]] static bool requires_exact_metric_path(const GpuCameraPushConstants& params) noexcept {
		if (params.metric_mass <= 0.0) {
			return false;
		}
		const double mass_scale = std::max(params.metric_mass, 1e-4);
		const bool is_spin_family = (params.metric_type == 2U || params.metric_type == 3U || params.metric_type == 5U);
		const bool has_significant_spin = is_spin_family && std::abs(params.metric_spin) > 1e-9 * mass_scale;
		const bool is_charge_family = (params.metric_type == 4U || params.metric_type == 5U);
		const bool has_significant_charge = is_charge_family && std::abs(params.metric_charge) > 1e-9 * mass_scale;
		const bool has_cosmological_term = (params.metric_type == 6U) && (std::abs(params.cosmological_lambda) > 1e-18);
		const bool is_quantum_metric = (params.metric_type == 17U);
		return has_significant_spin || has_significant_charge || has_cosmological_term || is_quantum_metric;
	}

private:

	struct RowWindow {
		size_t first{0};
		size_t last{0};
		size_t count{0};
	};

	[[nodiscard]] static RowWindow resolve_row_window(const GpuCameraPushConstants& params) noexcept {
		const size_t height = params.screen_height;
		if (params.dispatch_row_count == 0U) {
			return RowWindow{0, height, height};
		}
		const size_t first = std::min<size_t>(params.dispatch_row_offset, height);
		const size_t last = std::min<size_t>(first + params.dispatch_row_count, height);
		return RowWindow{first, last, last - first};
	}

	[[nodiscard]] static double kerr_isco_radius(double m, double a_spin) noexcept {
		const double a_star = std::clamp(a_spin / std::max(m, 1e-12), -0.9999999, 0.9999999);
		const double abs_a = std::abs(a_star);
		const double orbit_sign = (a_star >= 0.0) ? -1.0 : 1.0;
		const double cbrt_term = std::cbrt(std::max(1.0 - abs_a * abs_a, 0.0));
		const double z1 = 1.0 + cbrt_term * (std::cbrt(1.0 + abs_a) + std::cbrt(1.0 - abs_a));
		const double z2 = std::sqrt(3.0 * abs_a * abs_a + z1 * z1);
		const double r_isco_over_m = 3.0 + z2 + orbit_sign * std::sqrt(std::max((3.0 - z1) * (3.0 + z1 + 2.0 * z2), 0.0));
		return r_isco_over_m * m;
	}

	[[nodiscard]] static std::array<double, 3> spherical_to_cartesian(double r, double theta, double phi) noexcept {
		const double sin_t = std::sin(theta);
		return {r * sin_t * std::cos(phi), r * sin_t * std::sin(phi), r * std::cos(theta)};
	}

	[[nodiscard]] static bool uses_novikov_thorne_disk(const GpuCameraPushConstants& params) noexcept {
		return params.hydro_disk.model == static_cast<uint32_t>(HydroDiskModel::NovikovThorne);
	}

	[[nodiscard]] static bool uses_fishbone_moncrief_disk(const GpuCameraPushConstants& params) noexcept {
		return params.hydro_disk.model == static_cast<uint32_t>(HydroDiskModel::FishboneMoncrief);
	}

	static void accumulate_jet_segment(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& from,
		const std::array<double, 3>& to,
		double& accum_r,
		double& accum_g,
		double& accum_b,
		double& throughput,
		uint32_t& status
	) noexcept {
		if (params.jet.enabled < 0.5f) {
			return;
		}
		const auto segment = Magnetosphere::JetEmissionIntegrator::integrate(params.jet, from, to);
		if (!segment.active) {
			return;
		}
		accum_r += throughput * segment.radiance[0];
		accum_g += throughput * segment.radiance[1];
		accum_b += throughput * segment.radiance[2];
		throughput *= segment.transmittance;
		status |= PixelFlags::JET_EMISSION_HIT;
	}

	static void accumulate_novikov_thorne_crossing(
		const GpuCameraPushConstants& params,
		const GpuDiskProfile& disk,
		const DiskSurfacePoint& point,
		double& accum_r,
		double& accum_g,
		double& accum_b,
		double& throughput
	) noexcept {
		const auto& context = HydroDiskShader::context(params.hydro_disk, point.mass, point.spin, point.inner_radius, point.outer_radius);
		const auto shaded = context.shade_thin_disk(disk, point);
		accum_r += throughput * static_cast<double>(shaded.radiance[0]);
		accum_g += throughput * static_cast<double>(shaded.radiance[1]);
		accum_b += throughput * static_cast<double>(shaded.radiance[2]);
		throughput *= (1.0 - shaded.opacity);
	}

	static void accumulate_fishbone_moncrief_segment(
		const GpuCameraPushConstants& params,
		const GpuDiskProfile& disk,
		double mass,
		double spin,
		double inner_radius,
		double outer_radius,
		const std::array<double, 3>& from,
		const std::array<double, 3>& to,
		double angular_momentum_ratio,
		double& accum_r,
		double& accum_g,
		double& accum_b,
		double& throughput,
		double& redshift,
		uint32_t& status
	) noexcept {
		const auto& context = HydroDiskShader::context(params.hydro_disk, mass, spin, inner_radius, outer_radius);
		const auto segment = context.integrate_segment(disk, from, to, angular_momentum_ratio);
		if (segment.opacity <= 1e-6) {
			return;
		}
		accum_r += throughput * segment.radiance[0];
		accum_g += throughput * segment.radiance[1];
		accum_b += throughput * segment.radiance[2];
		throughput *= (1.0 - segment.opacity);
		redshift = segment.redshift;
		status |= PixelFlags::ACCRETION_DISK_HIT;
	}

	template <typename Scalar>
	[[nodiscard]] static std::array<Scalar, 3> local_frame_to_travel_direction(
		Scalar theta,
		Scalar phi,
		Scalar local_r,
		Scalar local_theta,
		Scalar local_phi
	) noexcept {
		using std::sin;
		using std::cos;
		using std::sqrt;
		const Scalar sin_t = sin(theta);
		const Scalar cos_t = cos(theta);
		const Scalar sin_p = sin(phi);
		const Scalar cos_p = cos(phi);
		const Scalar x = -(local_r * sin_t * cos_p + local_theta * cos_t * cos_p - local_phi * sin_p);
		const Scalar y = -(local_r * sin_t * sin_p + local_theta * cos_t * sin_p + local_phi * cos_p);
		const Scalar z = -(local_r * cos_t - local_theta * sin_t);
		const Scalar length = sqrt(x * x + y * y + z * z);
		if (length <= static_cast<Scalar>(1e-12f)) {
			return {static_cast<Scalar>(1.0f), static_cast<Scalar>(0.0f), static_cast<Scalar>(0.0f)};
		}
		const Scalar inv_length = static_cast<Scalar>(1.0f) / length;
		return {x * inv_length, y * inv_length, z * inv_length};
	}

	template <typename Scalar>
	[[nodiscard]] static std::array<Scalar, 3> schwarzschild_travel_direction(
		Scalar r,
		Scalar theta,
		Scalar phi,
		Scalar pr,
		Scalar ptheta,
		Scalar pphi,
		Scalar rs
	) noexcept {
		using std::sin;
		using std::sqrt;
		const Scalar f = std::max(static_cast<Scalar>(1.0f) - rs / r, static_cast<Scalar>(1e-6f));
		return local_frame_to_travel_direction(theta, phi, pr / sqrt(f), r * ptheta, r * sin(theta) * pphi);
	}

	static void step_schwarzschild_null_rk4_ds(
		DoubleSingle& ray_r,
		DoubleSingle& ray_theta,
		DoubleSingle& ray_phi,
		DoubleSingle& ray_pr,
		DoubleSingle& ray_ptheta,
		DoubleSingle& ray_pphi,
		const DoubleSingle& dt,
		const DoubleSingle& rs
	) noexcept {
		const DoubleSingle two_pi(2.0 * std::numbers::pi_v<double>);
		const DoubleSingle pi_ds(std::numbers::pi_v<double>);
		const DoubleSingle sin_t = ds_sin(ray_theta);
		const DoubleSingle cos_t = ds_cos(ray_theta);
		const DoubleSingle phi_red = ray_phi - two_pi * ds_floor((ray_phi + pi_ds) / two_pi);
		const DoubleSingle sin_p = ds_sin(phi_red);
		const DoubleSingle cos_p = ds_cos(phi_red);

		using Vec3 = std::array<DoubleSingle, 3>;
		Vec3 pos{ray_r * sin_t * cos_p, ray_r * sin_t * sin_p, ray_r * cos_t};
		const DoubleSingle r_pth = ray_r * ray_ptheta;
		const DoubleSingle r_st_pphi = ray_r * sin_t * ray_pphi;
		Vec3 vel{
			ray_pr * sin_t * cos_p + r_pth * cos_t * cos_p - r_st_pphi * sin_p,
			ray_pr * sin_t * sin_p + r_pth * cos_t * sin_p + r_st_pphi * cos_p,
			ray_pr * cos_t - r_pth * sin_t
		};

		const Vec3 ang{
			pos[1] * vel[2] - pos[2] * vel[1],
			pos[2] * vel[0] - pos[0] * vel[2],
			pos[0] * vel[1] - pos[1] * vel[0]
		};
		const DoubleSingle h2 = ang[0] * ang[0] + ang[1] * ang[1] + ang[2] * ang[2];
		const DoubleSingle neg_1_5_rs_h2 = DoubleSingle(-1.5f) * rs * h2;
		const auto accel = [&](const Vec3& p) noexcept -> Vec3 {
			const DoubleSingle r2 = ds_max(p[0] * p[0] + p[1] * p[1] + p[2] * p[2], DoubleSingle(1e-30f));
			const DoubleSingle r = ds_sqrt(r2);
			const DoubleSingle coeff = neg_1_5_rs_h2 / (r2 * r2 * r);
			return {p[0] * coeff, p[1] * coeff, p[2] * coeff};
		};
		const auto add_scaled = [](const Vec3& a, const Vec3& b, const DoubleSingle& s) noexcept -> Vec3 {
			return {a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s};
		};

		const DoubleSingle half_dt = dt * 0.5f;
		const Vec3 k1x = vel;
		const Vec3 k1v = accel(pos);
		const Vec3 p1 = add_scaled(pos, k1x, half_dt);
		const Vec3 v1 = add_scaled(vel, k1v, half_dt);
		const Vec3 k2x = v1;
		const Vec3 k2v = accel(p1);
		const Vec3 p2 = add_scaled(pos, k2x, half_dt);
		const Vec3 v2 = add_scaled(vel, k2v, half_dt);
		const Vec3 k3x = v2;
		const Vec3 k3v = accel(p2);
		const Vec3 p3 = add_scaled(pos, k3x, dt);
		const Vec3 v3 = add_scaled(vel, k3v, dt);
		const Vec3 k4x = v3;
		const Vec3 k4v = accel(p3);

		const DoubleSingle sixth = dt / 6.0f;
		for (size_t i = 0; i < 3; ++i) {
			pos[i] += sixth * (k1x[i] + 2.0f * (k2x[i] + k3x[i]) + k4x[i]);
			vel[i] += sixth * (k1v[i] + 2.0f * (k2v[i] + k3v[i]) + k4v[i]);
		}

		const DoubleSingle rho2 = pos[0] * pos[0] + pos[1] * pos[1];
		const DoubleSingle rho = ds_sqrt(rho2);
		const DoubleSingle r_new = ds_sqrt(rho2 + pos[2] * pos[2]);
		if (r_new.hi < 1e-30f) {
			return;
		}

		ray_r = r_new;
		ray_theta = ds_atan2(rho, pos[2]);
		ray_pr = (pos[0] * vel[0] + pos[1] * vel[1] + pos[2] * vel[2]) / r_new;
		if (rho.hi > 1e-10f * r_new.hi) {
			const DoubleSingle phi_new = ds_atan2(pos[1], pos[0]);
			DoubleSingle delta = phi_new - ray_phi;
			delta -= two_pi * ds_floor(delta / two_pi + 0.5f);
			ray_phi += delta;
			const DoubleSingle xy_dot = pos[0] * vel[0] + pos[1] * vel[1];
			ray_ptheta = (pos[2] * xy_dot - rho2 * vel[2]) / (r_new * r_new * rho);
			ray_pphi = (pos[0] * vel[1] - pos[1] * vel[0]) / rho2;
		} else {
			const DoubleSingle lat = ds_sqrt(vel[0] * vel[0] + vel[1] * vel[1]);
			if (lat.hi > 0.0f) {
				const DoubleSingle phi_new = ds_atan2(vel[1], vel[0]);
				DoubleSingle delta = phi_new - ray_phi;
				delta -= two_pi * ds_floor(delta / two_pi + 0.5f);
				ray_phi += delta;
			}
			ray_ptheta = ((pos[2].hi >= 0.0f) ? lat : -lat) / r_new;
			ray_pphi = DoubleSingle(0.0f, 0.0f);
		}
	}

	[[nodiscard]] static BodyHitResult evaluate_3d_body_segment(
		const std::array<double, 3>& from,
		const std::array<double, 3>& to,
		std::span<const GpuBodyData> bodies,
		const GpuCameraPushConstants& params,
		std::span<const uint32_t> candidates
	) noexcept {
		const double dx = to[0] - from[0];
		const double dy = to[1] - from[1];
		const double dz = to[2] - from[2];
		const double length = std::sqrt(dx * dx + dy * dy + dz * dz);
		if (length <= 1e-12) {
			return BodyHitResult{};
		}
		const std::array<double, 3> direction{dx / length, dy / length, dz / length};
		return evaluate_3d_bodies(from, direction, bodies, params, candidates, length + 1e-6);
	}

	template <typename Scalar>
	[[nodiscard]] static bool attempt_analytic_space_skip(
		Scalar& ray_r, Scalar& ray_theta, Scalar& ray_phi,
		Scalar& ray_pr, Scalar& ray_ptheta, Scalar& ray_pphi,
		Scalar space_skip_radius, Scalar escape_radius, Scalar mass
	) noexcept {
		using std::sin;
		using std::cos;
		using std::sqrt;
		using std::acos;
		using std::atan2;
		using std::abs;
		if (ray_r <= space_skip_radius) {
			return false;
		}

		const Scalar sin_t = sin(ray_theta);
		const Scalar cos_t = cos(ray_theta);
		const Scalar sin_p = sin(ray_phi);
		const Scalar cos_p = cos(ray_phi);

		const Scalar px = ray_r * sin_t * cos_p;
		const Scalar py = ray_r * sin_t * sin_p;
		const Scalar pz = ray_r * cos_t;

		const Scalar local_radial = ray_pr / sqrt(std::max(static_cast<Scalar>(1.0f) - static_cast<Scalar>(2.0f) * mass / ray_r, static_cast<Scalar>(1e-6f)));
		Scalar dx = -(local_radial * sin_t * cos_p + ray_r * ray_ptheta * cos_t * cos_p - ray_r * sin_t * ray_pphi * sin_p);
		Scalar dy = -(local_radial * sin_t * sin_p + ray_r * ray_ptheta * cos_t * sin_p + ray_r * sin_t * ray_pphi * cos_p);
		Scalar dz = -(local_radial * cos_t - ray_r * ray_ptheta * sin_t);

		const Scalar dir_norm_sq = dx * dx + dy * dy + dz * dz;
		if (dir_norm_sq <= static_cast<Scalar>(1e-30f)) {
			return false;
		}

		const Scalar cross_x = py * dz - pz * dy;
		const Scalar cross_y = pz * dx - px * dz;
		const Scalar cross_z = px * dy - py * dx;
		const Scalar cross_norm = sqrt(cross_x * cross_x + cross_y * cross_y + cross_z * cross_z);
		const Scalar dir_norm_for_impact = sqrt(dir_norm_sq);
		const Scalar impact_parameter_relative = (dir_norm_for_impact > static_cast<Scalar>(1e-30f)) ? (cross_norm / dir_norm_for_impact) : static_cast<Scalar>(0.0f);
		if (impact_parameter_relative > mass * static_cast<Scalar>(0.05f) && mass > static_cast<Scalar>(0.0f)) {
			const Scalar impact_parameter = impact_parameter_relative;
			const Scalar deflection = (static_cast<Scalar>(4.0f) * mass / std::max(impact_parameter, mass * static_cast<Scalar>(1e-6f))) * (static_cast<Scalar>(1.0f) + static_cast<Scalar>(15.0 * std::numbers::pi / 16.0) * (mass / std::max(impact_parameter, mass * static_cast<Scalar>(1e-6f))));
			const Scalar nx = cross_x / cross_norm;
			const Scalar ny = cross_y / cross_norm;
			const Scalar nz = cross_z / cross_norm;
			const Scalar wx = ny * dz - nz * dy;
			const Scalar wy = nz * dx - nx * dz;
			const Scalar wz = nx * dy - ny * dx;
			const Scalar cos_a = cos(deflection);
			const Scalar sin_a = sin(deflection);
			const Scalar rdx = dx * cos_a + wx * sin_a;
			const Scalar rdy = dy * cos_a + wy * sin_a;
			const Scalar rdz = dz * cos_a + wz * sin_a;
			dx = rdx;
			dy = rdy;
			dz = rdz;
		}

		const Scalar p_dot_d = px * dx + py * dy + pz * dz;
		const Scalar p_dot_p = px * px + py * py + pz * pz;

		auto sphere_hit = [&](Scalar radius, Scalar& t_out) noexcept -> bool {
			const Scalar c_coeff = p_dot_p - radius * radius;
			const Scalar b_coeff = static_cast<Scalar>(2.0f) * p_dot_d;
			const Scalar discr = b_coeff * b_coeff - static_cast<Scalar>(4.0f) * dir_norm_sq * c_coeff;
			if (discr < static_cast<Scalar>(0.0f)) {
				return false;
			}
			const Scalar sqrt_discr = sqrt(discr);
			const Scalar t1 = (-b_coeff - sqrt_discr) / (static_cast<Scalar>(2.0f) * dir_norm_sq);
			const Scalar t2 = (-b_coeff + sqrt_discr) / (static_cast<Scalar>(2.0f) * dir_norm_sq);
			Scalar best = static_cast<Scalar>(-1.0f);
			if (t1 > static_cast<Scalar>(1e-9f)) best = t1;
			if (t2 > static_cast<Scalar>(1e-9f) && (best < static_cast<Scalar>(0.0f) || t2 < best)) best = t2;
			if (best <= static_cast<Scalar>(0.0f)) return false;
			t_out = best;
			return true;
		};

		Scalar t_skip = static_cast<Scalar>(0.0f);
		Scalar t_escape = static_cast<Scalar>(0.0f);
		const bool hits_skip_boundary = sphere_hit(space_skip_radius, t_skip);
		const bool hits_escape = sphere_hit(escape_radius, t_escape);

		Scalar t_leap;
		if (hits_skip_boundary && hits_escape) {
			t_leap = std::min(t_skip, t_escape);
		} else if (hits_skip_boundary) {
			t_leap = t_skip;
		} else if (hits_escape) {
			t_leap = t_escape;
		} else {
			return false;
		}

		if (t_leap <= static_cast<Scalar>(1e-6f)) {
			return false;
		}

		const Scalar new_px = px + t_leap * dx;
		const Scalar new_py = py + t_leap * dy;
		const Scalar new_pz = pz + t_leap * dz;

		const Scalar new_r = sqrt(new_px * new_px + new_py * new_py + new_pz * new_pz);
		if (new_r <= static_cast<Scalar>(1e-9f)) {
			return false;
		}

		const Scalar new_theta = acos(std::clamp(new_pz / new_r, static_cast<Scalar>(-1.0f), static_cast<Scalar>(1.0f)));
		const Scalar new_phi = atan2(new_py, new_px);
		const Scalar new_sin_t = sin(new_theta);
		const Scalar safe_sin_t = (abs(new_sin_t) > static_cast<Scalar>(1e-9f)) ? new_sin_t : ((new_sin_t >= static_cast<Scalar>(0.0f)) ? static_cast<Scalar>(1e-9f) : static_cast<Scalar>(-1e-9f));

		const Scalar new_local_f = std::max(static_cast<Scalar>(1.0f) - static_cast<Scalar>(2.0f) * mass / new_r, static_cast<Scalar>(1e-6f));
		const Scalar inv_dir_len = static_cast<Scalar>(1.0f) / sqrt(dir_norm_sq);
		const Scalar travel_x = dx * inv_dir_len;
		const Scalar travel_y = dy * inv_dir_len;
		const Scalar travel_z = dz * inv_dir_len;
		const Scalar travel_radial = (new_px * travel_x + new_py * travel_y + new_pz * travel_z) / new_r;
		const Scalar inv_sqrt_new_f = static_cast<Scalar>(1.0f) / sqrt(new_local_f);
		const Scalar new_pr = -travel_radial;
		const Scalar new_ptheta = -((travel_radial * (new_pz / new_r) - travel_z) / (new_r * safe_sin_t)) * inv_sqrt_new_f;
		const Scalar r2_sin2 = new_r * new_r * new_sin_t * new_sin_t;
		const Scalar new_pphi = (abs(r2_sin2) > static_cast<Scalar>(1e-12f)) ? (-((new_px * travel_y - new_py * travel_x) / r2_sin2) * inv_sqrt_new_f) : static_cast<Scalar>(0.0f);

		ray_r = new_r;
		ray_theta = new_theta;
		ray_phi = new_phi;
		ray_pr = new_pr;
		ray_ptheta = new_ptheta;
		ray_pphi = new_pphi;
		return true;
	}

	template <typename MetricType>
		requires Metrics::SpacetimeMetric<MetricType, double>
	[[nodiscard]] static GpuPixelOutput trace_exact_photon(
		const MetricType& metric,
		double n1, double n2, double n3,
		double r_obs, double theta_obs, double phi_obs,
		double m, double rs, double rh, double isco,
		double escape_radius, uint32_t max_steps,
		bool has_accretion_disk,
		double turbulence_aa_factor,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies = {},
		std::span<const uint32_t> body_candidates = {}
	) noexcept {
		const auto tetrad = Observer::ObserverTetrad<double>::make_zamo(metric, Core::FourVector<double>(0.0, r_obs, theta_obs, phi_obs));

		Core::FourVector<double> x(0.0, r_obs, theta_obs, phi_obs);
		Core::FourVector<double> u = tetrad.construct_light_ray(-n1, -n2, -n3);

		const double disk_spin = (params.metric_type == 4U) ? 0.0 : std::clamp(params.metric_spin, -0.999 * m, 0.999 * m);
		const double disk_inner = isco * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * m, disk_inner * 1.05);

		if constexpr (std::is_same_v<MetricType, Metrics::KerrMetric<double>>) {
			const auto invariants = Metrics::compute_kerr_invariants_bl(metric, x, u);
			const double xi = invariants.angular_momentum_z / std::max(std::abs(invariants.energy), 1e-12);
			const double eta = invariants.carter_constant / std::max(invariants.energy * invariants.energy, 1e-24);
			const auto phase_result = Optics::CarterPhaseClassifier<double>::classify(m, metric.spin(), r_obs, rh, disk_outer, xi, eta, u(1) < 0.0);
			if (phase_result.phase == Optics::GeodesicPhaseClass::CertainAbsorption) {
				return GpuPixelOutput{
					.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 1.0f,
					.redshift = 0.0f, .affine_parameter = 0.0f,
					.status_flags = PixelFlags::HORIZON_ABSORBED, .iterations_used = 0
				};
			}
		}

		auto compute_acc = [&](const Core::FourVector<double>& xs, const Core::FourVector<double>& us) noexcept -> Core::FourVector<double> {
			const auto gamma = Core::compute_christoffel<Core::DerivativeOrder::EighthOrder, MetricType, double>(metric, xs);
			Core::FourVector<double> acc;
			acc.zero();
			for (size_t mu = 0; mu < 4; ++mu) {
				double sum = 0.0;
				for (size_t alpha = 0; alpha < 4; ++alpha) {
					const double u_a = us(alpha);
					if (u_a == 0.0) continue;
					sum -= gamma(mu, alpha, alpha) * u_a * u_a;
					for (size_t beta = alpha + 1; beta < 4; ++beta) {
						const double u_b = us(beta);
						if (u_b != 0.0) {
							sum -= 2.0 * gamma(mu, alpha, beta) * u_a * u_b;
						}
					}
				}
				acc(mu) = sum;
			}
			return acc;
		};

		double accum_r = 0.0, accum_g = 0.0, accum_b = 0.0;
		double throughput = 1.0;
		double redshift_rec = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;

		for (uint32_t step = 0; step < max_steps && throughput > 0.01; ++step) {
			iters = step + 1;

			if (x(1) <= rh) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (x(1) >= escape_radius) {
				status = PixelFlags::CELESTIAL_HIT;
				break;
			}

			if ((params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U && !DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				const double effective_skip_r = has_accretion_disk
					? std::max(params.space_skip_radius_scale * m, disk_outer * 1.05)
					: std::max(params.space_skip_radius_scale * m, rh * 2.0);
				if (x(1) > effective_skip_r) {
					const auto skip_origin = spherical_to_cartesian(x(1), x(2), x(3));
					if (attempt_analytic_space_skip(x(1), x(2), x(3), u(1), u(2), u(3), effective_skip_r, escape_radius, m)) {
						if (!bodies.empty()) {
							const auto skip_hit = evaluate_3d_body_segment(skip_origin, spherical_to_cartesian(x(1), x(2), x(3)), bodies, params, body_candidates);
							if (skip_hit.hit) {
								accum_r += throughput * static_cast<double>(skip_hit.color.r);
								accum_g += throughput * static_cast<double>(skip_hit.color.g);
								accum_b += throughput * static_cast<double>(skip_hit.color.b);
								status |= PixelFlags::BODY_SURFACE_HIT;
								throughput = 0.0;
								break;
							}
						}
						continue;
					}
				}
			}

			const double cur_r = x(1);
			const double rh_scale = std::max(rh, 0.02 * m);
			const double r_scale = std::max(cur_r - rh, 0.02 * m);
			const double pole_guard = std::clamp(std::abs(std::sin(x(2))) * 12.0 * params.pole_guard_precision_scale, 0.02, 1.0);
			const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((cur_r - 20.0 * rh_scale) / (80.0 * rh_scale), 0.0, 1.0);
			double dt_magnitude = std::clamp(params.step_size_factor * std::sqrt(cur_r * r_scale) * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale) * pole_guard;
			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, spherical_to_cartesian(x(1), x(2), x(3))));
			}
			const double dt = -dt_magnitude;

			const double prev_r = x(1);
			const double prev_theta = x(2);
			const double prev_phi = x(3);

			const auto k1_x = u;
			const auto k1_u = compute_acc(x, u);

			Core::FourVector<double> x2 = x, u2 = u;
			for (size_t i = 0; i < 4; ++i) {
				x2(i) += 0.5 * dt * k1_x(i);
				u2(i) += 0.5 * dt * k1_u(i);
			}
			const auto k2_x = u2;
			const auto k2_u = compute_acc(x2, u2);

			Core::FourVector<double> x3 = x, u3 = u;
			for (size_t i = 0; i < 4; ++i) {
				x3(i) += 0.5 * dt * k2_x(i);
				u3(i) += 0.5 * dt * k2_u(i);
			}
			const auto k3_x = u3;
			const auto k3_u = compute_acc(x3, u3);

			Core::FourVector<double> x4 = x, u4 = u;
			for (size_t i = 0; i < 4; ++i) {
				x4(i) += dt * k3_x(i);
				u4(i) += dt * k3_u(i);
			}
			const auto k4_x = u4;
			const auto k4_u = compute_acc(x4, u4);

			const double sixth_dt = dt / 6.0;
			for (size_t i = 0; i < 4; ++i) {
				x(i) += sixth_dt * (k1_x(i) + 2.0 * k2_x(i) + 2.0 * k3_x(i) + k4_x(i));
				u(i) += sixth_dt * (k1_u(i) + 2.0 * k2_u(i) + 2.0 * k3_u(i) + k4_u(i));
			}

			if (!std::isfinite(x(1)) || !std::isfinite(x(2)) || !std::isfinite(x(3)) || !std::isfinite(u(1)) || !std::isfinite(u(2)) || !std::isfinite(u(3))) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				const auto dm_from = spherical_to_cartesian(prev_r, prev_theta, prev_phi);
				apply_dark_matter_spherical_kick(params, dm_from, x(1), x(2), x(3), u(1), u(2), u(3), dt);
				accumulate_dark_matter_emission(params, dm_from, spherical_to_cartesian(x(1), x(2), x(3)), accum_r, accum_g, accum_b, throughput);
			}

			if (x(2) < 0.0) {
				x(2) = -x(2);
				x(3) += std::numbers::pi_v<double>;
				u(2) = -u(2);
			} else if (x(2) > std::numbers::pi_v<double>) {
				x(2) = 2.0 * std::numbers::pi_v<double> - x(2);
				x(3) += std::numbers::pi_v<double>;
				u(2) = -u(2);
			}

			if (!bodies.empty()) {
				const double seg_x0 = prev_r * std::sin(prev_theta) * std::cos(prev_phi);
				const double seg_y0 = prev_r * std::sin(prev_theta) * std::sin(prev_phi);
				const double seg_z0 = prev_r * std::cos(prev_theta);
				const double seg_x1 = x(1) * std::sin(x(2)) * std::cos(x(3));
				const double seg_y1 = x(1) * std::sin(x(2)) * std::sin(x(3));
				const double seg_z1 = x(1) * std::cos(x(2));
				const double seg_dx = seg_x1 - seg_x0;
				const double seg_dy = seg_y1 - seg_y0;
				const double seg_dz = seg_z1 - seg_z0;
				const double seg_len = std::sqrt(seg_dx * seg_dx + seg_dy * seg_dy + seg_dz * seg_dz);
				if (seg_len > 1e-12) {
					const std::array<double, 3> seg_orig{seg_x0, seg_y0, seg_z0};
					const std::array<double, 3> seg_dir{seg_dx / seg_len, seg_dy / seg_len, seg_dz / seg_len};
					const auto seg_hit = evaluate_3d_bodies(seg_orig, seg_dir, bodies, params, body_candidates);
					if (seg_hit.hit && seg_hit.t_hit <= seg_len + 1e-6) {
						accum_r += throughput * static_cast<double>(seg_hit.color.r);
						accum_g += throughput * static_cast<double>(seg_hit.color.g);
						accum_b += throughput * static_cast<double>(seg_hit.color.b);
						status |= PixelFlags::BODY_SURFACE_HIT;
						throughput = 0.0;
						break;
					}
				}
			}

			const double mid_plane = std::numbers::pi_v<double> * 0.5;
			if (has_accretion_disk && disk_profile.enabled > 0.5f && uses_fishbone_moncrief_disk(params)) {
				const double torus_sin = std::sin(x(2));
				accumulate_fishbone_moncrief_segment(
					params, disk_profile, m, disk_spin, disk_inner, disk_outer,
					spherical_to_cartesian(prev_r, prev_theta, prev_phi), spherical_to_cartesian(x(1), x(2), x(3)),
					u(3) * (x(1) * x(1) * torus_sin * torus_sin),
					accum_r, accum_g, accum_b, throughput, redshift_rec, status
				);
			}
			accumulate_jet_segment(params, spherical_to_cartesian(prev_r, prev_theta, prev_phi), spherical_to_cartesian(x(1), x(2), x(3)), accum_r, accum_g, accum_b, throughput, status);
			if (has_accretion_disk && disk_profile.enabled > 0.5f && !uses_fishbone_moncrief_disk(params) && (prev_theta - mid_plane) * (x(2) - mid_plane) <= 0.0) {
				const double d_th_span = std::abs(x(2) - prev_theta);
				const double s_cross = (d_th_span > 1e-12) ? std::clamp(std::abs(prev_theta - mid_plane) / d_th_span, 0.0, 1.0) : 0.5;
				const double r_cross = prev_r + s_cross * (x(1) - prev_r);
				const double phi_cross = prev_phi + s_cross * (x(3) - prev_phi);

				if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > rh * 1.02) {
					status |= PixelFlags::ACCRETION_DISK_HIT;

					const double sin2_x = std::max(std::sin(x(2)) * std::sin(x(2)), 1e-8);
					const double l_over_e = u(3) * (r_cross * r_cross * sin2_x);
					if (uses_novikov_thorne_disk(params)) {
						const double nt_redshift = AccretionDiskModel::redshift_at(m, disk_spin, r_cross, l_over_e);
						redshift_rec = nt_redshift;
						accumulate_novikov_thorne_crossing(params, disk_profile, DiskSurfacePoint{
							.mass = m, .spin = disk_spin, .inner_radius = disk_inner, .outer_radius = disk_outer,
							.radius = r_cross, .azimuth = phi_cross, .redshift = nt_redshift,
							.time = params.time, .detail_scale = turbulence_aa_factor
						}, accum_r, accum_g, accum_b, throughput);
						continue;
					}
					const double g_doppler = AccretionDiskModel::redshift_at(m, disk_spin, r_cross, l_over_e);
					redshift_rec = g_doppler;

					const auto shaded = AccretionDiskModel::shade(disk_profile, DiskSurfacePoint{
						.mass = m, .spin = disk_spin, .inner_radius = disk_inner, .outer_radius = disk_outer,
						.radius = r_cross, .azimuth = phi_cross, .redshift = g_doppler,
						.time = params.time, .detail_scale = turbulence_aa_factor
					});

					accum_r += throughput * static_cast<double>(shaded.radiance[0]);
					accum_g += throughput * static_cast<double>(shaded.radiance[1]);
					accum_b += throughput * static_cast<double>(shaded.radiance[2]);
					throughput *= (1.0 - shaded.opacity);
				}
			}
		}

		if (rh > 0.0 && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && x(1) < 3.0 * rs) {
			throughput = 0.0;
		}

		if (status & PixelFlags::CELESTIAL_HIT || throughput > 0.01) {
			const auto g_exit = metric.metric_tensor(x);
			const auto exit_direction = local_frame_to_travel_direction(
				x(2), x(3),
				std::sqrt(std::max(g_exit(1, 1), 0.0)) * u(1),
				std::sqrt(std::max(g_exit(2, 2), 0.0)) * u(2),
				std::sqrt(std::max(g_exit(3, 3), 0.0)) * u(3)
			);
			bool exit_body_hit = false;
			if (!bodies.empty()) {
				const auto exit_origin = spherical_to_cartesian(x(1), x(2), x(3));
				const auto exit_hit = evaluate_3d_bodies(exit_origin, exit_direction, bodies, params, body_candidates);
				if (exit_hit.hit) {
					accum_r += throughput * static_cast<double>(exit_hit.color.r);
					accum_g += throughput * static_cast<double>(exit_hit.color.g);
					accum_b += throughput * static_cast<double>(exit_hit.color.b);
					status |= PixelFlags::BODY_SURFACE_HIT;
					exit_body_hit = true;
				}
			}
			const std::array<float, 3> sky_rgb = exit_body_hit
				? std::array<float, 3>{0.0f, 0.0f, 0.0f}
				: compute_sky_radiance(exit_direction[0], exit_direction[1], exit_direction[2], params);
			accum_r += throughput * static_cast<double>(sky_rgb[0]);
			accum_g += throughput * static_cast<double>(sky_rgb[1]);
			accum_b += throughput * static_cast<double>(sky_rgb[2]);
		}

		const auto mapped_srgb = apply_tonemapping({accum_r, accum_g, accum_b}, params.tonemapping_mode, params.camera_exposure);

		return GpuPixelOutput{
			.r = mapped_srgb[0],
			.g = mapped_srgb[1],
			.b = mapped_srgb[2],
			.a = 1.0f,
			.redshift = static_cast<float>(redshift_rec),
			.affine_parameter = static_cast<float>(iters * 0.05),
			.status_flags = status,
			.iterations_used = iters
		};
	}

	[[nodiscard]] static GpuPixelOutput trace_kerr_schild_photon(
		double m, double a_spin,
		double n_r, double n_th, double n_ph,
		double r_obs, double theta_obs, double phi_obs,
		double rs, double rh, double isco,
		double escape_radius, uint32_t max_steps,
		bool has_accretion_disk,
		double turbulence_aa_factor,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies = {},
		std::span<const uint32_t> body_candidates = {}
	) noexcept {
		const double sin_to = std::sin(theta_obs);
		const double cos_to = std::cos(theta_obs);
		const double sin_po = std::sin(phi_obs);
		const double cos_po = std::cos(phi_obs);
		const std::array<double, 3> outward{
			n_r * sin_to * cos_po + n_th * cos_to * cos_po - n_ph * sin_po,
			n_r * sin_to * sin_po + n_th * cos_to * sin_po + n_ph * cos_po,
			n_r * cos_to - n_th * sin_to
		};

		Core::KerrSchildNullState<double> state;
		state.position = Core::kerr_schild_position_from_boyer_lindquist(r_obs, theta_obs, phi_obs, a_spin);
		state.momentum = Core::kerr_schild_initial_momentum(state.position, m, a_spin, outward);
		const double angular_momentum_z = state.position[0] * state.momentum[1] - state.position[1] * state.momentum[0];

		const double disk_spin = std::clamp(a_spin, -0.999 * m, 0.999 * m);
		const double disk_inner = isco * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * m, disk_inner * 1.05);

		auto point = Core::boyer_lindquist_from_kerr_schild(state.position, a_spin, phi_obs);

		double accum_r = 0.0, accum_g = 0.0, accum_b = 0.0;
		double throughput = 1.0;
		double redshift_rec = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;

		for (uint32_t step = 0; step < max_steps && throughput > 0.01; ++step) {
			iters = step + 1;

			if (point.r <= rh * 1.0001) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (point.r >= escape_radius) {
				status = PixelFlags::CELESTIAL_HIT;
				break;
			}

			const double r_scale = std::max(point.r - rh, 0.02 * m);
			const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((point.r - 20.0 * rh) / (80.0 * rh), 0.0, 1.0);
			double dt_magnitude = std::clamp(params.step_size_factor * std::sqrt(point.r * r_scale) * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, spherical_to_cartesian(point.r, point.theta, point.phi)));
			}
			const double dt = -dt_magnitude;

			const auto previous = point;
			Core::step_kerr_schild_null_rk4(state, dt, m, a_spin);

			if (!std::isfinite(state.position[0]) || !std::isfinite(state.position[1]) || !std::isfinite(state.position[2])
				|| !std::isfinite(state.momentum[0]) || !std::isfinite(state.momentum[1]) || !std::isfinite(state.momentum[2])) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				const auto dm_from = spherical_to_cartesian(previous.r, previous.theta, previous.phi);
				const std::array<double, 3> dm_to{state.position[0], state.position[1], state.position[2]};
				const std::array<double, 3> dm_middle{0.5 * (dm_from[0] + dm_to[0]), 0.5 * (dm_from[1] + dm_to[1]), 0.5 * (dm_from[2] + dm_to[2])};
				const auto dm_kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, dm_middle, {state.momentum[0], state.momentum[1], state.momentum[2]}, dt);
				state.momentum[0] = dm_kicked[0];
				state.momentum[1] = dm_kicked[1];
				state.momentum[2] = dm_kicked[2];
				accumulate_dark_matter_emission(params, dm_from, dm_to, accum_r, accum_g, accum_b, throughput);
			}

			point = Core::boyer_lindquist_from_kerr_schild(state.position, a_spin, previous.phi);

			if (!bodies.empty()) {
				const auto segment_hit = evaluate_3d_body_segment(
					spherical_to_cartesian(previous.r, previous.theta, previous.phi),
					spherical_to_cartesian(point.r, point.theta, point.phi),
					bodies, params, body_candidates
				);
				if (segment_hit.hit) {
					accum_r += throughput * static_cast<double>(segment_hit.color.r);
					accum_g += throughput * static_cast<double>(segment_hit.color.g);
					accum_b += throughput * static_cast<double>(segment_hit.color.b);
					status |= PixelFlags::BODY_SURFACE_HIT;
					throughput = 0.0;
					break;
				}
			}

			const double mid_plane = std::numbers::pi_v<double> * 0.5;
			if (has_accretion_disk && disk_profile.enabled > 0.5f && uses_fishbone_moncrief_disk(params)) {
				accumulate_fishbone_moncrief_segment(
					params, disk_profile, m, disk_spin, disk_inner, disk_outer,
					spherical_to_cartesian(previous.r, previous.theta, previous.phi), spherical_to_cartesian(point.r, point.theta, point.phi),
					angular_momentum_z,
					accum_r, accum_g, accum_b, throughput, redshift_rec, status
				);
			}
			accumulate_jet_segment(params, spherical_to_cartesian(previous.r, previous.theta, previous.phi), spherical_to_cartesian(point.r, point.theta, point.phi), accum_r, accum_g, accum_b, throughput, status);
			if (has_accretion_disk && disk_profile.enabled > 0.5f && !uses_fishbone_moncrief_disk(params) && (previous.theta - mid_plane) * (point.theta - mid_plane) <= 0.0) {
				const double span = std::abs(point.theta - previous.theta);
				const double s_cross = (span > 1e-12) ? std::clamp(std::abs(previous.theta - mid_plane) / span, 0.0, 1.0) : 0.5;
				const double r_cross = previous.r + s_cross * (point.r - previous.r);
				const double phi_cross = previous.phi + s_cross * (point.phi - previous.phi);

				if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > rh * 1.02) {
					status |= PixelFlags::ACCRETION_DISK_HIT;
					const double g_doppler = AccretionDiskModel::redshift_at(m, disk_spin, r_cross, angular_momentum_z);
					if (uses_novikov_thorne_disk(params)) {
						redshift_rec = g_doppler;
						accumulate_novikov_thorne_crossing(params, disk_profile, DiskSurfacePoint{
							.mass = m, .spin = disk_spin, .inner_radius = disk_inner, .outer_radius = disk_outer,
							.radius = r_cross, .azimuth = phi_cross, .redshift = g_doppler,
							.time = params.time, .detail_scale = turbulence_aa_factor
						}, accum_r, accum_g, accum_b, throughput);
						continue;
					}
					redshift_rec = g_doppler;

					const auto shaded = AccretionDiskModel::shade(disk_profile, DiskSurfacePoint{
						.mass = m, .spin = disk_spin, .inner_radius = disk_inner, .outer_radius = disk_outer,
						.radius = r_cross, .azimuth = phi_cross, .redshift = g_doppler,
						.time = params.time, .detail_scale = turbulence_aa_factor
					});
					accum_r += throughput * static_cast<double>(shaded.radiance[0]);
					accum_g += throughput * static_cast<double>(shaded.radiance[1]);
					accum_b += throughput * static_cast<double>(shaded.radiance[2]);
					throughput *= (1.0 - shaded.opacity);
				}
			}
		}

		if ((status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && point.r < 3.0 * rs) {
			throughput = 0.0;
		}

		if ((status & PixelFlags::CELESTIAL_HIT) != 0U || throughput > 0.01) {
			const auto velocity = Core::kerr_schild_null_derivatives(state, m, a_spin).position;
			const double speed = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2]);
			const double inverse_speed = (speed > 1e-12) ? (1.0 / speed) : 1.0;
			const std::array<double, 3> exit_direction{-velocity[0] * inverse_speed, -velocity[1] * inverse_speed, -velocity[2] * inverse_speed};

			bool exit_body_hit = false;
			if (!bodies.empty()) {
				const auto exit_hit = evaluate_3d_bodies(spherical_to_cartesian(point.r, point.theta, point.phi), exit_direction, bodies, params, body_candidates);
				if (exit_hit.hit) {
					accum_r += throughput * static_cast<double>(exit_hit.color.r);
					accum_g += throughput * static_cast<double>(exit_hit.color.g);
					accum_b += throughput * static_cast<double>(exit_hit.color.b);
					status |= PixelFlags::BODY_SURFACE_HIT;
					exit_body_hit = true;
				}
			}
			if (!exit_body_hit) {
				const auto sky_rgb = compute_sky_radiance(exit_direction[0], exit_direction[1], exit_direction[2], params);
				accum_r += throughput * static_cast<double>(sky_rgb[0]);
				accum_g += throughput * static_cast<double>(sky_rgb[1]);
				accum_b += throughput * static_cast<double>(sky_rgb[2]);
				status |= PixelFlags::CELESTIAL_HIT;
			}
		}

		const auto mapped_srgb = apply_tonemapping({accum_r, accum_g, accum_b}, params.tonemapping_mode, params.camera_exposure);

		return GpuPixelOutput{
			.r = mapped_srgb[0],
			.g = mapped_srgb[1],
			.b = mapped_srgb[2],
			.a = 1.0f,
			.redshift = static_cast<float>(redshift_rec),
			.affine_parameter = static_cast<float>(iters * 0.05),
			.status_flags = status,
			.iterations_used = iters
		};
	}

	template <typename MetricType>
		requires Metrics::SpacetimeMetric<MetricType, double>
	[[nodiscard]] static GpuPixelOutput trace_planar_photon(
		const MetricType& metric,
		double n_r, double n_th, double n_ph,
		double r_obs, double theta_obs, double phi_obs,
		double m, double rs, double rh, double isco,
		double escape_radius, uint32_t max_steps,
		bool has_accretion_disk,
		double turbulence_aa_factor,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies = {},
		std::span<const uint32_t> body_candidates = {}
	) noexcept {
		const double half_pi = std::numbers::pi_v<double> * 0.5;
		const double sin_to = std::sin(theta_obs);
		const double cos_to = std::cos(theta_obs);
		const double sin_po = std::sin(phi_obs);
		const double cos_po = std::cos(phi_obs);
		const std::array<double, 3> e_r{sin_to * cos_po, sin_to * sin_po, cos_to};
		const std::array<double, 3> e_th{cos_to * cos_po, cos_to * sin_po, -sin_to};
		const std::array<double, 3> e_ph{-sin_po, cos_po, 0.0};

		const double tangential = std::hypot(n_th, n_ph);
		std::array<double, 3> e_t = e_th;
		if (tangential > 1e-12) {
			for (size_t i = 0; i < 3; ++i) {
				e_t[i] = (n_th * e_th[i] + n_ph * e_ph[i]) / tangential;
			}
		}
		const std::array<double, 3> orbit_normal{
			e_r[1] * e_t[2] - e_r[2] * e_t[1],
			e_r[2] * e_t[0] - e_r[0] * e_t[2],
			e_r[0] * e_t[1] - e_r[1] * e_t[0]
		};

		const auto observer_metric = metric.metric_tensor(Core::FourVector<double>(0.0, r_obs, half_pi, 0.0));
		const double lapse_obs = std::max(-observer_metric(0, 0), 1e-12);
		const double g_rr_obs = std::max(observer_metric(1, 1), 1e-12);
		const double g_pp_obs = std::max(observer_metric(3, 3), 1e-12);

		Core::PlanarNullState<double> state{
			r_obs, 0.0,
			1.0 / std::sqrt(lapse_obs),
			-n_r / std::sqrt(g_rr_obs),
			-tangential / std::sqrt(g_pp_obs)
		};
		const double inverse_energy = 1.0 / (lapse_obs * state.ut);
		state.ut *= inverse_energy;
		state.ur *= inverse_energy;
		state.upsi *= inverse_energy;
		const double angular_momentum = g_pp_obs * state.upsi;
		const double angular_momentum_z = angular_momentum * orbit_normal[2];

		const auto position_at = [&](double radius, double psi) noexcept -> std::array<double, 3> {
			const double along_radial = radius * std::cos(psi);
			const double along_tangent = radius * std::sin(psi);
			return {
				along_radial * e_r[0] + along_tangent * e_t[0],
				along_radial * e_r[1] + along_tangent * e_t[1],
				along_radial * e_r[2] + along_tangent * e_t[2]
			};
		};

		const double disk_inner = isco * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * m, disk_inner * 1.05);

		double accum_r = 0.0, accum_g = 0.0, accum_b = 0.0;
		double throughput = 1.0;
		double redshift_rec = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;

		for (uint32_t step = 0; step < max_steps && throughput > 0.01; ++step) {
			iters = step + 1;

			const auto g = metric.metric_tensor(Core::FourVector<double>(0.0, state.r, half_pi, 0.0));
			const double lapse = -g(0, 0);

			if (rh > 0.0 && state.r <= rh * 1.0001) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (rh <= 0.0 && state.r <= 1e-4 * m) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (lapse <= 1e-9) {
				if (state.r < r_obs) {
					status = PixelFlags::HORIZON_ABSORBED;
					throughput = 0.0;
				} else {
					status = PixelFlags::CELESTIAL_HIT;
				}
				break;
			}
			if (state.r >= escape_radius) {
				status = PixelFlags::CELESTIAL_HIT;
				break;
			}

			const double rh_scale = std::max(rh, 0.02 * m);
			const double r_scale = std::max(state.r - rh, 0.02 * m);
			const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((state.r - 20.0 * rh_scale) / (80.0 * rh_scale), 0.0, 1.0);
			double dt_magnitude = std::clamp(params.step_size_factor * std::sqrt(state.r * r_scale) * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, position_at(state.r, state.psi)));
			}
			const double dt = -dt_magnitude;

			const auto previous = state;
			Core::step_planar_null_rk4(metric, state, dt);

			if (!std::isfinite(state.r) || !std::isfinite(state.psi) || !std::isfinite(state.ur) || !std::isfinite(state.upsi) || state.r <= 0.0) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				const auto dm_from = position_at(previous.r, previous.psi);
				const auto dm_to = position_at(state.r, state.psi);
				const std::array<double, 3> dm_middle{0.5 * (dm_from[0] + dm_to[0]), 0.5 * (dm_from[1] + dm_to[1]), 0.5 * (dm_from[2] + dm_to[2])};
				const double dm_cos = std::cos(state.psi);
				const double dm_sin = std::sin(state.psi);
				std::array<double, 3> dm_radial{};
				std::array<double, 3> dm_tangent{};
				std::array<double, 3> dm_velocity{};
				for (size_t i = 0; i < 3; ++i) {
					dm_radial[i] = dm_cos * e_r[i] + dm_sin * e_t[i];
					dm_tangent[i] = -dm_sin * e_r[i] + dm_cos * e_t[i];
					dm_velocity[i] = state.ur * dm_radial[i] + state.r * state.upsi * dm_tangent[i];
				}
				const auto dm_kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, dm_middle, dm_velocity, dt);
				std::array<double, 3> dm_delta{dm_kicked[0] - dm_velocity[0], dm_kicked[1] - dm_velocity[1], dm_kicked[2] - dm_velocity[2]};
				const double dm_normal_component = dm_delta[0] * orbit_normal[0] + dm_delta[1] * orbit_normal[1] + dm_delta[2] * orbit_normal[2];
				double dm_radial_speed = 0.0;
				double dm_tangential_speed = 0.0;
				for (size_t i = 0; i < 3; ++i) {
					dm_delta[i] -= dm_normal_component * orbit_normal[i];
					const double component = dm_velocity[i] + dm_delta[i];
					dm_radial_speed += component * dm_radial[i];
					dm_tangential_speed += component * dm_tangent[i];
				}
				state.ur = dm_radial_speed;
				if (state.r > 1e-12) {
					state.upsi = dm_tangential_speed / state.r;
				}
				accumulate_dark_matter_emission(params, dm_from, dm_to, accum_r, accum_g, accum_b, throughput);
			}

			const auto from = position_at(previous.r, previous.psi);
			const auto to = position_at(state.r, state.psi);

			if (!bodies.empty()) {
				const auto segment_hit = evaluate_3d_body_segment(from, to, bodies, params, body_candidates);
				if (segment_hit.hit) {
					accum_r += throughput * static_cast<double>(segment_hit.color.r);
					accum_g += throughput * static_cast<double>(segment_hit.color.g);
					accum_b += throughput * static_cast<double>(segment_hit.color.b);
					status |= PixelFlags::BODY_SURFACE_HIT;
					throughput = 0.0;
					break;
				}
			}

			if (has_accretion_disk && disk_profile.enabled > 0.5f && uses_fishbone_moncrief_disk(params)) {
				accumulate_fishbone_moncrief_segment(
					params, disk_profile, m, 0.0, disk_inner, disk_outer,
					from, to, angular_momentum_z,
					accum_r, accum_g, accum_b, throughput, redshift_rec, status
				);
			}
			accumulate_jet_segment(params, from, to, accum_r, accum_g, accum_b, throughput, status);
			if (has_accretion_disk && disk_profile.enabled > 0.5f && !uses_fishbone_moncrief_disk(params) && from[2] * to[2] <= 0.0) {
				const double z_span = std::abs(from[2]) + std::abs(to[2]);
				const double s_cross = (z_span > 1e-15) ? (std::abs(from[2]) / z_span) : 0.5;
				const double r_cross = previous.r + s_cross * (state.r - previous.r);
				const double psi_cross = previous.psi + s_cross * (state.psi - previous.psi);

				if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > rh * 1.02) {
					const auto cross_position = position_at(r_cross, psi_cross);
					const double azimuth = std::atan2(cross_position[1], cross_position[0]);
					status |= PixelFlags::ACCRETION_DISK_HIT;
					const double g_doppler = AccretionDiskModel::redshift_at(m, 0.0, r_cross, angular_momentum_z);
					if (uses_novikov_thorne_disk(params)) {
						redshift_rec = g_doppler;
						accumulate_novikov_thorne_crossing(params, disk_profile, DiskSurfacePoint{
							.mass = m, .spin = 0.0, .inner_radius = disk_inner, .outer_radius = disk_outer,
							.radius = r_cross, .azimuth = azimuth, .redshift = g_doppler,
							.time = params.time, .detail_scale = turbulence_aa_factor
						}, accum_r, accum_g, accum_b, throughput);
						continue;
					}
					redshift_rec = g_doppler;

					const auto shaded = AccretionDiskModel::shade(disk_profile, DiskSurfacePoint{
						.mass = m, .spin = 0.0, .inner_radius = disk_inner, .outer_radius = disk_outer,
						.radius = r_cross, .azimuth = azimuth, .redshift = g_doppler,
						.time = params.time, .detail_scale = turbulence_aa_factor
					});
					accum_r += throughput * static_cast<double>(shaded.radiance[0]);
					accum_g += throughput * static_cast<double>(shaded.radiance[1]);
					accum_b += throughput * static_cast<double>(shaded.radiance[2]);
					throughput *= (1.0 - shaded.opacity);
				}
			}
		}

		if (rh > 0.0 && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && state.r < 3.0 * rs) {
			throughput = 0.0;
		}

		if ((status & PixelFlags::CELESTIAL_HIT) != 0U || throughput > 0.01) {
			const auto g_exit = metric.metric_tensor(Core::FourVector<double>(0.0, state.r, half_pi, 0.0));
			const double radial_speed = std::sqrt(std::max(g_exit(1, 1), 0.0)) * state.ur;
			const double tangential_speed = std::sqrt(std::max(g_exit(3, 3), 0.0)) * state.upsi;
			const double cos_psi = std::cos(state.psi);
			const double sin_psi = std::sin(state.psi);
			std::array<double, 3> exit_direction{};
			for (size_t i = 0; i < 3; ++i) {
				exit_direction[i] = -(radial_speed * (cos_psi * e_r[i] + sin_psi * e_t[i]) + tangential_speed * (-sin_psi * e_r[i] + cos_psi * e_t[i]));
			}
			const double length = std::sqrt(exit_direction[0] * exit_direction[0] + exit_direction[1] * exit_direction[1] + exit_direction[2] * exit_direction[2]);
			const double inverse_length = (length > 1e-12) ? (1.0 / length) : 1.0;
			for (double& component : exit_direction) {
				component *= inverse_length;
			}

			bool exit_body_hit = false;
			if (!bodies.empty()) {
				const auto exit_hit = evaluate_3d_bodies(position_at(state.r, state.psi), exit_direction, bodies, params, body_candidates);
				if (exit_hit.hit) {
					accum_r += throughput * static_cast<double>(exit_hit.color.r);
					accum_g += throughput * static_cast<double>(exit_hit.color.g);
					accum_b += throughput * static_cast<double>(exit_hit.color.b);
					status |= PixelFlags::BODY_SURFACE_HIT;
					exit_body_hit = true;
				}
			}
			if (!exit_body_hit) {
				const auto sky_rgb = compute_sky_radiance(exit_direction[0], exit_direction[1], exit_direction[2], params);
				accum_r += throughput * static_cast<double>(sky_rgb[0]);
				accum_g += throughput * static_cast<double>(sky_rgb[1]);
				accum_b += throughput * static_cast<double>(sky_rgb[2]);
				status |= PixelFlags::CELESTIAL_HIT;
			}
		}

		const auto mapped_srgb = apply_tonemapping({accum_r, accum_g, accum_b}, params.tonemapping_mode, params.camera_exposure);

		return GpuPixelOutput{
			.r = mapped_srgb[0],
			.g = mapped_srgb[1],
			.b = mapped_srgb[2],
			.a = 1.0f,
			.redshift = static_cast<float>(redshift_rec),
			.affine_parameter = static_cast<float>(iters * 0.05),
			.status_flags = status,
			.iterations_used = iters
		};
	}

	static void extended_warp_shape(const GpuCameraPushConstants& params, double rs, double& f, double& df) noexcept {
		const double sigma = std::max(params.warp_wall_sharpness, 1.0e-3);
		const double radius = std::max(params.warp_bubble_radius, 1.0e-3);
		const double tp = std::tanh(sigma * (rs + radius));
		const double tm = std::tanh(sigma * (rs - radius));
		const double tr = std::tanh(sigma * radius);
		f = (tp - tm) / (2.0 * tr);
		df = sigma * ((1.0 - tp * tp) - (1.0 - tm * tm)) / (2.0 * tr);
	}

	[[nodiscard]] static double extended_hubble(const GpuCameraPushConstants& params, double a) noexcept {
		if (params.metric_type == 11U || params.metric_type == 12U) {
			return Cosmology::TabulatedExpansionHistory::hubble(params.cosmology, a);
		}
		const double h0 = std::max(std::sqrt(std::max(params.cosmological_lambda, 0.0) / 2.1), 1.0e-3);
		const double inv_a = 1.0 / std::max(a, 1.0e-6);
		const double inv_a3 = inv_a * inv_a * inv_a;
		return h0 * std::sqrt(9.0e-5 * inv_a3 * inv_a + 0.3 * inv_a3 + 0.7);
	}

	[[nodiscard]] static std::array<double, 4> extended_derivatives(
		const GpuCameraPushConstants& params,
		uint32_t kind,
		const std::array<double, 4>& x,
		const std::array<double, 4>& u,
		std::array<double, 4>& dx
	) noexcept {
		if (kind == 7U) {
			const double a = std::max(x[0], 1.0e-6);
			const double h = extended_hubble(params, a);
			const double speed_sq = u[1] * u[1] + u[2] * u[2] + u[3] * u[3];
			dx = {a * h * u[0], u[1], u[2], u[3]};
			return {-a * a * h * speed_sq, -2.0 * h * u[0] * u[1], -2.0 * h * u[0] * u[2], -2.0 * h * u[0] * u[3]};
		}
		dx = u;
		if (kind == 8U) {
			const double b0 = std::max(params.wormhole_throat, 1.0e-3);
			const double l = x[1];
			const double r2 = l * l + b0 * b0;
			const double r = std::sqrt(r2);
			const double tidal = params.wormhole_tidal_potential;
			const double dphi = tidal * l / (r2 * r);
			const double e2 = std::exp(-2.0 * tidal / r);
			const double sin_t = std::sin(x[2]);
			const double cos_t = std::cos(x[2]);
			const double safe_sin = (std::abs(sin_t) > 1.0e-9) ? sin_t : ((sin_t >= 0.0) ? 1.0e-9 : -1.0e-9);
			const double g = l / r2;
			return {
				-2.0 * dphi * u[0] * u[1],
				-dphi * e2 * u[0] * u[0] + l * u[2] * u[2] + l * sin_t * sin_t * u[3] * u[3],
				-2.0 * g * u[1] * u[2] + sin_t * cos_t * u[3] * u[3],
				-2.0 * g * u[1] * u[3] - 2.0 * (cos_t / safe_sin) * u[2] * u[3]
			};
		}
		const double rs = std::max(std::sqrt(x[1] * x[1] + x[2] * x[2] + x[3] * x[3]), 1.0e-9);
		double f = 0.0;
		double df = 0.0;
		extended_warp_shape(params, rs, f, df);
		const double s = params.warp_velocity * f;
		const double gradient_scale = params.warp_velocity * df / rs;
		const std::array<double, 3> grad{gradient_scale * x[1], gradient_scale * x[2], gradient_scale * x[3]};
		const double ug = u[1] * grad[0] + u[2] * grad[1] + u[3] * grad[2];
		const double term_common = s * u[0] * u[0] - u[0] * u[1];
		const double a_t = ug * (2.0 * s * u[0] - u[1]);
		const double a_x = -ug * u[0] - grad[0] * term_common;
		const double a_y = -grad[1] * term_common;
		const double a_z = -grad[2] * term_common;
		return {a_t + s * a_x, s * a_t - (1.0 - s * s) * a_x, -a_y, -a_z};
	}

	[[nodiscard]] static GpuPixelOutput trace_extended_photon(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& ray_dir,
		std::span<const GpuBodyData> bodies
	) noexcept {
		const uint32_t kind = (params.metric_type == 11U || params.metric_type == 12U) ? 7U : params.metric_type;
		const double pi = std::numbers::pi_v<double>;
		const double obs_r = std::max(params.observer_position[1], 1.0e-6);
		const double obs_th = std::clamp(params.observer_position[2], 0.001, pi - 0.001);
		const double obs_ph = params.observer_position[3];
		const auto obs_cart = spherical_to_cartesian(obs_r, obs_th, obs_ph);
		const double sin_t = std::sin(obs_th);
		const double cos_t = std::cos(obs_th);
		const double sin_p = std::sin(obs_ph);
		const double cos_p = std::cos(obs_ph);
		const std::array<double, 3> er{sin_t * cos_p, sin_t * sin_p, cos_t};
		const std::array<double, 3> eth{cos_t * cos_p, cos_t * sin_p, -sin_t};
		const std::array<double, 3> eph{-sin_p, cos_p, 0.0};
		const auto dot3 = [](const std::array<double, 3>& a, const std::array<double, 3>& b) noexcept {
			return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		};
		const double b0 = std::max(params.wormhole_throat, 1.0e-3);

		std::array<double, 4> x{0.0, obs_cart[0], obs_cart[1], obs_cart[2]};
		std::array<double, 4> u{-1.0, ray_dir[0], ray_dir[1], ray_dir[2]};
		if (kind == 8U) {
			const double r_areal = std::max(obs_r, b0 * 1.0001);
			const double l0 = std::sqrt(std::max(r_areal * r_areal - b0 * b0, 0.0));
			x = {0.0, l0, obs_th, obs_ph};
			u = {-std::exp(params.wormhole_tidal_potential / r_areal), dot3(ray_dir, er), dot3(ray_dir, eth) / r_areal, dot3(ray_dir, eph) / (r_areal * sin_t)};
		} else if (kind == 9U) {
			double wf = 0.0;
			double wdf = 0.0;
			extended_warp_shape(params, std::sqrt(dot3(obs_cart, obs_cart)), wf, wdf);
			u[1] -= params.warp_velocity * wf;
		} else {
			x[0] = 1.0;
		}

		const auto to_cartesian = [&](const std::array<double, 4>& state) noexcept -> std::array<double, 3> {
			if (kind == 8U) {
				return spherical_to_cartesian(std::sqrt(state[1] * state[1] + b0 * b0), state[2], state[3]);
			}
			return {state[1], state[2], state[3]};
		};

		std::array<double, 3> accum{0.0, 0.0, 0.0};
		double throughput = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;
		double redshift = 1.0;
		bool exited = false;
		const bool bodies_traced = ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty();
		const bool dark_matter_active = (kind != 8U) && DarkMatter::DarkMatterLensing::is_active(params.dark_matter);
		const double escape = std::max(params.escape_radius, 1.0);
		const double warp_radius = std::max(params.warp_bubble_radius, 1.0e-3);
		const double warp_sigma = std::max(params.warp_wall_sharpness, 1.0e-3);
		const double far_scale = params.far_field_step_scale;
		std::array<double, 3> prev_cart = to_cartesian(x);
		bool prev_valid = (kind != 8U) || (x[1] > 0.0);

		for (uint32_t step = 0; step < params.max_integration_steps && throughput > 0.01; ++step) {
			iters = step + 1;
			const double radius_xyz = std::sqrt(x[1] * x[1] + x[2] * x[2] + x[3] * x[3]);
			if (kind == 8U && std::abs(x[1]) >= escape) {
				exited = true;
				break;
			}
			if (kind == 9U && radius_xyz >= escape) {
				exited = true;
				break;
			}
			if (kind == 7U) {
				if (x[0] < 1.0e-3) {
					status = PixelFlags::HORIZON_ABSORBED;
					throughput = 0.0;
					break;
				}
				if (radius_xyz >= escape) {
					exited = true;
					break;
				}
			}

			double dt = 0.0;
			if (kind == 8U) {
				const double r_areal = std::sqrt(x[1] * x[1] + b0 * b0);
				const double pole_guard = std::clamp(std::abs(std::sin(x[2])) * 12.0 * params.pole_guard_precision_scale, 0.02, 1.0);
				const double far_factor = 1.0 + (far_scale - 1.0) * std::clamp((r_areal - 20.0 * b0) / std::max(80.0 * b0, 1.0e-9), 0.0, 1.0);
				dt = std::clamp(params.step_size_factor * std::sqrt(r_areal * b0) * far_factor, params.min_step_size, params.max_step_size * far_scale) * pole_guard;
			} else if (kind == 9U) {
				const double wall_scale = std::abs(radius_xyz - warp_radius) + 1.0 / warp_sigma;
				const double far_factor = 1.0 + (far_scale - 1.0) * std::clamp((radius_xyz - 3.0 * warp_radius) / std::max(10.0 * warp_radius, 1.0e-9), 0.0, 1.0);
				dt = std::clamp(params.step_size_factor * wall_scale * far_factor, params.min_step_size, params.max_step_size * far_scale);
			} else {
				const double h = extended_hubble(params, x[0]);
				const double speed = std::max(std::sqrt(u[1] * u[1] + u[2] * u[2] + u[3] * u[3]), 1.0e-9);
				const double spatial_step = params.step_size_factor * 30.0 / speed;
				const double time_step = 0.03 / std::max(h * std::abs(u[0]), 1.0e-12);
				dt = std::clamp(std::min(spatial_step, time_step), 1.0e-9, params.max_step_size * far_scale);
			}
			if (dark_matter_active) {
				const double speed = std::max(std::sqrt(u[1] * u[1] + u[2] * u[2] + u[3] * u[3]), 1.0);
				dt = std::min(dt, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, prev_cart) / speed);
			}

			std::array<double, 4> k1x{};
			std::array<double, 4> k2x{};
			std::array<double, 4> k3x{};
			std::array<double, 4> k4x{};
			std::array<double, 4> xs{};
			std::array<double, 4> us{};
			const auto k1u = extended_derivatives(params, kind, x, u, k1x);
			for (size_t i = 0; i < 4; ++i) {
				xs[i] = x[i] + 0.5 * dt * k1x[i];
				us[i] = u[i] + 0.5 * dt * k1u[i];
			}
			const auto k2u = extended_derivatives(params, kind, xs, us, k2x);
			for (size_t i = 0; i < 4; ++i) {
				xs[i] = x[i] + 0.5 * dt * k2x[i];
				us[i] = u[i] + 0.5 * dt * k2u[i];
			}
			const auto k3u = extended_derivatives(params, kind, xs, us, k3x);
			for (size_t i = 0; i < 4; ++i) {
				xs[i] = x[i] + dt * k3x[i];
				us[i] = u[i] + dt * k3u[i];
			}
			const auto k4u = extended_derivatives(params, kind, xs, us, k4x);
			const double sixth = dt / 6.0;
			for (size_t i = 0; i < 4; ++i) {
				x[i] += sixth * (k1x[i] + 2.0 * k2x[i] + 2.0 * k3x[i] + k4x[i]);
				u[i] += sixth * (k1u[i] + 2.0 * k2u[i] + 2.0 * k3u[i] + k4u[i]);
			}

			if (!std::isfinite(x[0]) || !std::isfinite(x[1]) || !std::isfinite(x[2]) || !std::isfinite(x[3])
				|| !std::isfinite(u[0]) || !std::isfinite(u[1]) || !std::isfinite(u[2]) || !std::isfinite(u[3])) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			if (kind == 8U) {
				if (x[2] < 0.0) {
					x[2] = -x[2];
					x[3] += pi;
					u[2] = -u[2];
				} else if (x[2] > pi) {
					x[2] = 2.0 * pi - x[2];
					x[3] += pi;
					u[2] = -u[2];
				}
			}

			const std::array<double, 3> cart = to_cartesian(x);
			if (dark_matter_active) {
				const std::array<double, 3> middle{0.5 * (prev_cart[0] + cart[0]), 0.5 * (prev_cart[1] + cart[1]), 0.5 * (prev_cart[2] + cart[2])};
				std::array<double, 3> shift{0.0, 0.0, 0.0};
				if (kind == 9U) {
					double wf = 0.0;
					double wdf = 0.0;
					extended_warp_shape(params, std::sqrt(x[1] * x[1] + x[2] * x[2] + x[3] * x[3]), wf, wdf);
					shift[0] = params.warp_velocity * wf;
				}
				const std::array<double, 3> view{u[1] + shift[0], u[2] + shift[1], u[3] + shift[2]};
				const auto kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, middle, view, dt);
				u[1] = kicked[0] - shift[0];
				u[2] = kicked[1] - shift[1];
				u[3] = kicked[2] - shift[2];
				accumulate_dark_matter_emission(params, prev_cart, cart, accum[0], accum[1], accum[2], throughput);
			}

			const bool cart_valid = (kind != 8U) || (x[1] > 0.0);
			if (bodies_traced && prev_valid && cart_valid) {
				const auto segment_hit = evaluate_3d_body_segment(prev_cart, cart, bodies, params, {});
				if (segment_hit.hit) {
					accum[0] += throughput * static_cast<double>(segment_hit.color.r);
					accum[1] += throughput * static_cast<double>(segment_hit.color.g);
					accum[2] += throughput * static_cast<double>(segment_hit.color.b);
					status |= PixelFlags::BODY_SURFACE_HIT;
					throughput = 0.0;
					break;
				}
			}
			prev_cart = cart;
			prev_valid = cart_valid;
		}

		if (exited) {
			std::array<double, 3> sky_dir{};
			if (kind == 8U) {
				sky_dir = spherical_to_cartesian(1.0, x[2], x[3]);
			} else {
				const double length = std::max(std::sqrt(u[1] * u[1] + u[2] * u[2] + u[3] * u[3]), 1.0e-12);
				sky_dir = {u[1] / length, u[2] / length, u[3] / length};
			}
			auto sky = compute_sky_radiance(sky_dir[0], sky_dir[1], sky_dir[2], params);
			if (kind == 8U && x[1] < 0.0) {
				sky = {sky[2], sky[1], sky[0]};
			}
			if (kind == 7U) {
				const float a = static_cast<float>(x[0]);
				sky = {sky[0] * a * a, sky[1] * a * a * a, sky[2] * a * a * a * a};
				redshift = x[0];
			}
			accum[0] += throughput * static_cast<double>(sky[0]);
			accum[1] += throughput * static_cast<double>(sky[1]);
			accum[2] += throughput * static_cast<double>(sky[2]);
			status |= PixelFlags::CELESTIAL_HIT;
		}

		const auto mapped = apply_tonemapping({accum[0], accum[1], accum[2]}, params.tonemapping_mode, params.camera_exposure);
		return GpuPixelOutput{
			.r = mapped[0],
			.g = mapped[1],
			.b = mapped[2],
			.a = 1.0f,
			.redshift = static_cast<float>(redshift),
			.affine_parameter = static_cast<float>(iters * 0.05),
			.status_flags = status,
			.iterations_used = iters
		};
	}

	template <typename MetricType>
		requires Metrics::SpacetimeMetric<MetricType, double>
	[[nodiscard]] static GpuPixelOutput trace_spherical_photon(
		const MetricType& metric,
		double time_origin,
		double radius_origin,
		const std::array<double, 3>& ray_dir,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies
	) noexcept {
		using Vec3 = std::array<double, 3>;
		const double pi = std::numbers::pi_v<double>;
		const double half_pi = 0.5 * pi;
		const auto dot3 = [](const Vec3& a, const Vec3& b) noexcept { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
		const auto cross3 = [](const Vec3& a, const Vec3& b) noexcept -> Vec3 {
			return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
		};
		const auto normalized = [&](const Vec3& v) noexcept -> Vec3 {
			const double length = std::sqrt(dot3(v, v));
			const double inverse = (length > 1e-300) ? (1.0 / length) : 0.0;
			return {v[0] * inverse, v[1] * inverse, v[2] * inverse};
		};

		const double obs_theta = std::clamp(params.observer_position[2], 0.001, pi - 0.001);
		const Vec3 obs_cart = spherical_to_cartesian(std::max(params.observer_position[1], 1.0e-6), obs_theta, params.observer_position[3]);
		const Vec3 e_radial = normalized(obs_cart);
		const Vec3 direction = normalized(ray_dir);
		const double n_radial = dot3(direction, e_radial);
		const Vec3 lateral{direction[0] - n_radial * e_radial[0], direction[1] - n_radial * e_radial[1], direction[2] - n_radial * e_radial[2]};
		double n_tangent = std::sqrt(dot3(lateral, lateral));
		Vec3 e_tangent{0.0, 0.0, 0.0};
		if (n_tangent > 1e-12) {
			e_tangent = normalized(lateral);
		} else {
			n_tangent = 0.0;
			const Vec3 helper = (std::abs(e_radial[2]) < 0.9) ? Vec3{0.0, 0.0, 1.0} : Vec3{1.0, 0.0, 0.0};
			e_tangent = normalized(cross3(helper, e_radial));
		}
		const Vec3 plane_normal = cross3(e_radial, e_tangent);

		const auto plane_dirs = [&](double psi, Vec3& radial_hat, Vec3& tangent_hat) noexcept {
			const double c = std::cos(psi);
			const double s = std::sin(psi);
			for (size_t i = 0; i < 3; ++i) {
				radial_hat[i] = c * e_radial[i] + s * e_tangent[i];
				tangent_hat[i] = -s * e_radial[i] + c * e_tangent[i];
			}
		};

		const auto make_frame = [](const Core::MetricTensor<double>& g, Core::FourVector<double>& u, Core::FourVector<double>& e) noexcept {
			const double g00 = std::min(g(0, 0), -1e-12);
			const double u_t = 1.0 / std::sqrt(-g00);
			const double e_r = 1.0 / std::sqrt(std::max(g(1, 1) - g(0, 1) * g(0, 1) / g00, 1e-12));
			u.zero();
			e.zero();
			u(0) = u_t;
			e(0) = -g(0, 1) * e_r / g00;
			e(1) = e_r;
		};

		const auto g_dot = [](const Core::MetricTensor<double>& g, const Core::FourVector<double>& a, const Core::FourVector<double>& b) noexcept {
			return g(0, 0) * a(0) * b(0) + g(0, 1) * (a(0) * b(1) + a(1) * b(0)) + g(1, 1) * a(1) * b(1) + g(3, 3) * a(3) * b(3);
		};

		const auto horizon_at = [&](double coordinate_time) noexcept -> double {
			if constexpr (requires { metric.mass_at(coordinate_time); }) {
				return 2.0 * metric.mass_at(coordinate_time);
			} else if constexpr (requires { metric.schwarzschild_radius(); }) {
				return metric.schwarzschild_radius();
			} else {
				return 0.0;
			}
		};

		const auto compute_acc = [&](const Core::FourVector<double>& xs, const Core::FourVector<double>& us) noexcept -> Core::FourVector<double> {
			const auto gamma = Core::compute_christoffel<Core::DerivativeOrder::EighthOrder, MetricType, double>(metric, xs);
			Core::FourVector<double> acc;
			acc.zero();
			for (size_t mu = 0; mu < 4; ++mu) {
				double sum = 0.0;
				for (size_t alpha = 0; alpha < 4; ++alpha) {
					const double u_a = us(alpha);
					if (u_a == 0.0) continue;
					sum -= gamma(mu, alpha, alpha) * u_a * u_a;
					for (size_t beta = alpha + 1; beta < 4; ++beta) {
						const double u_b = us(beta);
						if (u_b != 0.0) {
							sum -= 2.0 * gamma(mu, alpha, beta) * u_a * u_b;
						}
					}
				}
				acc(mu) = sum;
			}
			return acc;
		};

		Core::FourVector<double> x(time_origin, radius_origin, half_pi, 0.0);
		const auto g_start = metric.metric_tensor(x);
		Core::FourVector<double> frame_u;
		Core::FourVector<double> frame_e;
		make_frame(g_start, frame_u, frame_e);
		Core::FourVector<double> k;
		k.zero();
		k(0) = -frame_u(0) + n_radial * frame_e(0);
		k(1) = n_radial * frame_e(1);
		k(3) = n_tangent / std::sqrt(std::max(g_start(3, 3), 1e-24));

		const double mass = std::max(params.metric_mass, 1e-4);
		const bool has_disk = horizon_at(time_origin) > 0.0 && disk_profile.enabled > 0.5f;
		const double disk_inner = 6.0 * mass * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * mass, disk_inner * 1.05);
		const bool bodies_traced = ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty();
		const bool dark_active = DarkMatter::DarkMatterLensing::is_active(params.dark_matter);
		const bool need_cart = bodies_traced || has_disk || dark_active;

		double accum_r = 0.0;
		double accum_g = 0.0;
		double accum_b = 0.0;
		double throughput = 1.0;
		double redshift_rec = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;
		bool exited = false;
		Vec3 prev_cart = obs_cart;

		for (uint32_t step = 0; step < params.max_integration_steps && throughput > 0.01; ++step) {
			iters = step + 1;
			const auto g = metric.metric_tensor(x);
			const double areal = std::sqrt(std::max(g(3, 3), 1e-24));

			if constexpr (requires { metric.is_regular(x); }) {
				if (!metric.is_regular(x)) {
					status = PixelFlags::HORIZON_ABSORBED;
					throughput = 0.0;
					break;
				}
			}
			const double horizon = horizon_at(x(0));
			if (horizon > 0.0 && x(1) <= horizon * 1.0001) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (areal >= params.escape_radius) {
				exited = true;
				break;
			}

			double dt_mag = 0.0;
			if (horizon > 0.0) {
				const double r_scale = std::max(x(1) - horizon, 0.02 * mass);
				const double far_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((x(1) - 20.0 * horizon) / std::max(80.0 * horizon, 1e-9), 0.0, 1.0);
				dt_mag = std::clamp(params.step_size_factor * std::sqrt(x(1) * r_scale) * far_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			} else {
				double hubble = 0.0;
				if constexpr (requires { metric.profile(); }) {
					const auto shell = metric.profile().shell(std::max(std::abs(x(1)), 1e-9), x(0));
					hubble = shell.velocity / std::max(shell.radius, 1e-12);
				}
				const double scale = std::min(areal, 0.1 / std::max(hubble, 1e-6));
				dt_mag = std::clamp(params.step_size_factor * scale, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			}
			if (dark_active) {
				dt_mag = std::min(dt_mag, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, prev_cart));
			}
			const double dt = dt_mag;
			const Core::FourVector<double> k_before = k;

			const auto k1_x = k;
			const auto k1_u = compute_acc(x, k);
			Core::FourVector<double> x2 = x;
			Core::FourVector<double> u2 = k;
			for (size_t i = 0; i < 4; ++i) {
				x2(i) += 0.5 * dt * k1_x(i);
				u2(i) += 0.5 * dt * k1_u(i);
			}
			const auto k2_x = u2;
			const auto k2_u = compute_acc(x2, u2);
			Core::FourVector<double> x3 = x;
			Core::FourVector<double> u3 = k;
			for (size_t i = 0; i < 4; ++i) {
				x3(i) += 0.5 * dt * k2_x(i);
				u3(i) += 0.5 * dt * k2_u(i);
			}
			const auto k3_x = u3;
			const auto k3_u = compute_acc(x3, u3);
			Core::FourVector<double> x4 = x;
			Core::FourVector<double> u4 = k;
			for (size_t i = 0; i < 4; ++i) {
				x4(i) += dt * k3_x(i);
				u4(i) += dt * k3_u(i);
			}
			const auto k4_x = u4;
			const auto k4_u = compute_acc(x4, u4);
			const double sixth_dt = dt / 6.0;
			for (size_t i = 0; i < 4; ++i) {
				x(i) += sixth_dt * (k1_x(i) + 2.0 * k2_x(i) + 2.0 * k3_x(i) + k4_x(i));
				k(i) += sixth_dt * (k1_u(i) + 2.0 * k2_u(i) + 2.0 * k3_u(i) + k4_u(i));
			}
			x(2) = half_pi;
			k(2) = 0.0;

			if (!std::isfinite(x(0)) || !std::isfinite(x(1)) || !std::isfinite(x(3)) || !std::isfinite(k(0)) || !std::isfinite(k(1)) || !std::isfinite(k(3))) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (x(1) < 0.0) {
				x(1) = -x(1);
				k(1) = -k(1);
				x(3) += pi;
			}

			if (!need_cart) {
				continue;
			}

			const auto g_after = metric.metric_tensor(x);
			const double areal_after = std::sqrt(std::max(g_after(3, 3), 1e-24));
			Vec3 radial_hat{};
			Vec3 tangent_hat{};
			plane_dirs(x(3), radial_hat, tangent_hat);
			const Vec3 cart{areal_after * radial_hat[0], areal_after * radial_hat[1], areal_after * radial_hat[2]};

			if (dark_active) {
				const Vec3 middle{0.5 * (prev_cart[0] + cart[0]), 0.5 * (prev_cart[1] + cart[1]), 0.5 * (prev_cart[2] + cart[2])};
				accumulate_dark_matter_emission(params, prev_cart, cart, accum_r, accum_g, accum_b, throughput);
				Core::FourVector<double> kick_u;
				Core::FourVector<double> kick_e;
				make_frame(g_after, kick_u, kick_e);
				const double omega = g_dot(g_after, k, kick_u);
				const double radial_part = g_dot(g_after, k, kick_e);
				const double tangent_part = k(3) * areal_after;
				const double norm = std::hypot(radial_part, tangent_part);
				if (norm > 1e-12) {
					const Vec3 look{
						(radial_part * radial_hat[0] + tangent_part * tangent_hat[0]) / norm,
						(radial_part * radial_hat[1] + tangent_part * tangent_hat[1]) / norm,
						(radial_part * radial_hat[2] + tangent_part * tangent_hat[2]) / norm
					};
					const auto kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, middle, look, dt);
					const double plane_radial = dot3(kicked, radial_hat);
					const double plane_tangent = dot3(kicked, tangent_hat);
					const double plane_norm = std::hypot(plane_radial, plane_tangent);
					if (plane_norm > 1e-12) {
						const double new_radial = omega * plane_radial / plane_norm;
						const double new_tangent = omega * plane_tangent / plane_norm;
						k(0) = -omega * kick_u(0) + new_radial * kick_e(0);
						k(1) = new_radial * kick_e(1);
						k(3) = new_tangent / areal_after;
					}
				}
			}

			if (bodies_traced) {
				const auto segment_hit = evaluate_3d_body_segment(prev_cart, cart, bodies, params, std::span<const uint32_t>{});
				if (segment_hit.hit) {
					accum_r += throughput * static_cast<double>(segment_hit.color.r);
					accum_g += throughput * static_cast<double>(segment_hit.color.g);
					accum_b += throughput * static_cast<double>(segment_hit.color.b);
					status |= PixelFlags::BODY_SURFACE_HIT;
					throughput = 0.0;
					break;
				}
			}

			if (has_disk) {
				const double energy = std::max(std::abs(g(0, 0) * k_before(0) + g(0, 1) * k_before(1)), 1e-12);
				const double l_over_e = -g(3, 3) * k_before(3) * plane_normal[2] / energy;
				if (uses_fishbone_moncrief_disk(params)) {
					accumulate_fishbone_moncrief_segment(params, disk_profile, mass, 0.0, disk_inner, disk_outer, prev_cart, cart, l_over_e, accum_r, accum_g, accum_b, throughput, redshift_rec, status);
				} else if (prev_cart[2] * cart[2] <= 0.0) {
					const double z_span = std::abs(prev_cart[2]) + std::abs(cart[2]);
					const double s_cross = (z_span > 1e-15) ? (std::abs(prev_cart[2]) / z_span) : 0.5;
					const double cross_x = prev_cart[0] + s_cross * (cart[0] - prev_cart[0]);
					const double cross_y = prev_cart[1] + s_cross * (cart[1] - prev_cart[1]);
					const double r_cross = std::hypot(cross_x, cross_y);
					if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > horizon * 1.02) {
						const double azimuth = std::atan2(cross_y, cross_x);
						status |= PixelFlags::ACCRETION_DISK_HIT;
						const double g_doppler = AccretionDiskModel::redshift_at(mass, 0.0, r_cross, l_over_e);
						redshift_rec = g_doppler;
						const DiskSurfacePoint point{
							.mass = mass, .spin = 0.0, .inner_radius = disk_inner, .outer_radius = disk_outer,
							.radius = r_cross, .azimuth = azimuth, .redshift = g_doppler,
							.time = params.time, .detail_scale = 1.0
						};
						if (uses_novikov_thorne_disk(params)) {
							accumulate_novikov_thorne_crossing(params, disk_profile, point, accum_r, accum_g, accum_b, throughput);
						} else {
							const auto shaded = AccretionDiskModel::shade(disk_profile, point);
							accum_r += throughput * static_cast<double>(shaded.radiance[0]);
							accum_g += throughput * static_cast<double>(shaded.radiance[1]);
							accum_b += throughput * static_cast<double>(shaded.radiance[2]);
							throughput *= (1.0 - shaded.opacity);
						}
					}
				}
			}
			prev_cart = cart;
		}

		if (exited) {
			const auto g_exit = metric.metric_tensor(x);
			const double areal_exit = std::sqrt(std::max(g_exit(3, 3), 1e-24));
			Core::FourVector<double> exit_u;
			Core::FourVector<double> exit_e;
			make_frame(g_exit, exit_u, exit_e);
			const double omega = g_dot(g_exit, k, exit_u);
			const double radial_part = g_dot(g_exit, k, exit_e);
			const double tangent_part = k(3) * areal_exit;
			const double norm = std::max(std::hypot(radial_part, tangent_part), 1e-12);
			Vec3 radial_hat{};
			Vec3 tangent_hat{};
			plane_dirs(x(3), radial_hat, tangent_hat);
			const Vec3 sky_direction{
				(radial_part * radial_hat[0] + tangent_part * tangent_hat[0]) / norm,
				(radial_part * radial_hat[1] + tangent_part * tangent_hat[1]) / norm,
				(radial_part * radial_hat[2] + tangent_part * tangent_hat[2]) / norm
			};
			const auto sky_rgb = compute_sky_radiance(sky_direction[0], sky_direction[1], sky_direction[2], params);
			accum_r += throughput * static_cast<double>(sky_rgb[0]);
			accum_g += throughput * static_cast<double>(sky_rgb[1]);
			accum_b += throughput * static_cast<double>(sky_rgb[2]);
			status |= PixelFlags::CELESTIAL_HIT;
			if constexpr (requires { metric.profile(); }) {
				redshift_rec = 1.0 / std::max(omega, 1e-6);
			}
		}

		const auto mapped_srgb = apply_tonemapping({accum_r, accum_g, accum_b}, params.tonemapping_mode, params.camera_exposure);
		return GpuPixelOutput{
			.r = mapped_srgb[0],
			.g = mapped_srgb[1],
			.b = mapped_srgb[2],
			.a = 1.0f,
			.redshift = static_cast<float>(redshift_rec),
			.affine_parameter = static_cast<float>(iters * 0.05),
			.status_flags = status,
			.iterations_used = iters
		};
	}

	struct MultiSourceData {
		static constexpr size_t kMaxSources = 16;
		size_t count{0};
		std::array<std::array<double, 4>, kMaxSources> position_mass{};
		std::array<std::array<double, 4>, kMaxSources> axis_spin{};
		std::array<std::array<double, 4>, kMaxSources> frame_x_horizon{};
		std::array<std::array<double, 4>, kMaxSources> frame_y_equatorial{};
		std::array<std::array<double, 2>, kMaxSources> disk_range{};
		std::array<uint32_t, kMaxSources> body_slot{};
		
		std::array<double, kMaxSources> potential_cache{};
		std::array<std::array<double, 3>, kMaxSources> direction_cache{};

		[[nodiscard]] std::array<double, 3> to_local(size_t i, const std::array<double, 3>& d) const noexcept {
			return {
				d[0] * frame_x_horizon[i][0] + d[1] * frame_x_horizon[i][1] + d[2] * frame_x_horizon[i][2],
				d[0] * frame_y_equatorial[i][0] + d[1] * frame_y_equatorial[i][1] + d[2] * frame_y_equatorial[i][2],
				d[0] * axis_spin[i][0] + d[1] * axis_spin[i][1] + d[2] * axis_spin[i][2]
			};
		}

		[[nodiscard]] std::array<double, 3> to_world(size_t i, const std::array<double, 3>& l) const noexcept {
			return {
				l[0] * frame_x_horizon[i][0] + l[1] * frame_y_equatorial[i][0] + l[2] * axis_spin[i][0],
				l[0] * frame_x_horizon[i][1] + l[1] * frame_y_equatorial[i][1] + l[2] * axis_spin[i][1],
				l[0] * frame_x_horizon[i][2] + l[1] * frame_y_equatorial[i][2] + l[2] * axis_spin[i][2]
			};
		}
	};

	[[nodiscard]] static MultiSourceData build_multi_source_data(
		const GpuCameraPushConstants& pc,
		std::span<const GpuBodyData> bodies
	) noexcept {
		MultiSourceData ms;
		const bool primary_allowed = (pc.metric_type == 1U || pc.metric_type == 2U || pc.metric_type == 3U);
		if (pc.metric_type != 0U && !primary_allowed) {
			return ms;
		}
		if (primary_allowed && pc.metric_mass > 0.0) {
			const double m = pc.metric_mass;
			const double a = (pc.metric_type == 1U) ? 0.0 : std::clamp(pc.metric_spin, -0.999 * m, 0.999 * m);
			const double rh = m + std::sqrt(std::max(m * m - a * a, 0.0));
			const double isco = kerr_isco_radius(m, a);
			const double inner = isco * static_cast<double>(std::max(pc.primary_disk.inner_radius_scale, 1.0f));
			const double outer = std::max(static_cast<double>(pc.primary_disk.outer_radius_mass_units) * m, inner * 1.05);
			const bool primary_disk_on = pc.primary_disk.enabled > 0.5f && pc.hydro_disk.model != 2U;

			ms.position_mass[0] = {0.0, 0.0, 0.0, m};
			ms.axis_spin[0] = {0.0, 0.0, 1.0, a};
			ms.frame_x_horizon[0] = {1.0, 0.0, 0.0, rh};
			ms.frame_y_equatorial[0] = {0.0, 1.0, 0.0, std::sqrt(rh * rh + a * a)};
			ms.disk_range[0] = primary_disk_on ? std::array<double, 2>{inner, outer} : std::array<double, 2>{-1.0, -1.0};
			ms.body_slot[0] = 0xFFFFFFFFU;
			ms.count = 1;
		}

		for (size_t bi = 0; bi < bodies.size() && ms.count < MultiSourceData::kMaxSources; ++bi) {
			if (bodies[bi].preset_3d != 8U) continue;
			double mb = std::max(bodies[bi].mass, 1e-9);
			double ab = std::clamp(bodies[bi].spin_parameter, -0.9999, 0.9999) * mb;
			double rhb = mb + std::sqrt(std::max(mb * mb - ab * ab, 0.0));
			
			const double axis_len = std::sqrt(bodies[bi].spin_axis[0] * bodies[bi].spin_axis[0] + bodies[bi].spin_axis[1] * bodies[bi].spin_axis[1] + bodies[bi].spin_axis[2] * bodies[bi].spin_axis[2]);
			std::array<double, 3> axis = (axis_len > 1e-12) ? std::array<double, 3>{bodies[bi].spin_axis[0]/axis_len, bodies[bi].spin_axis[1]/axis_len, bodies[bi].spin_axis[2]/axis_len} : std::array<double, 3>{0.0, 0.0, 1.0};
			
			std::array<double, 3> helper = (std::abs(axis[2]) < 0.9) ? std::array<double, 3>{0.0, 0.0, 1.0} : std::array<double, 3>{1.0, 0.0, 0.0};
			std::array<double, 3> fx{
				helper[1] * axis[2] - helper[2] * axis[1],
				helper[2] * axis[0] - helper[0] * axis[2],
				helper[0] * axis[1] - helper[1] * axis[0]
			};
			double fx_len = std::sqrt(fx[0]*fx[0] + fx[1]*fx[1] + fx[2]*fx[2]);
			fx = {fx[0]/fx_len, fx[1]/fx_len, fx[2]/fx_len};
			std::array<double, 3> fy{
				axis[1] * fx[2] - axis[2] * fx[1],
				axis[2] * fx[0] - axis[0] * fx[2],
				axis[0] * fx[1] - axis[1] * fx[0]
			};
			
			double isco_b = kerr_isco_radius(mb, ab);
			double inner_b = isco_b * static_cast<double>(std::max(bodies[bi].disk.inner_radius_scale, 1.0f));
			double outer_b = std::max(static_cast<double>(bodies[bi].disk.outer_radius_mass_units) * mb, inner_b * 1.05);
			
			ms.position_mass[ms.count] = {bodies[bi].position[0], bodies[bi].position[1], bodies[bi].position[2], mb};
			ms.axis_spin[ms.count] = {axis[0], axis[1], axis[2], ab};
			ms.frame_x_horizon[ms.count] = {fx[0], fx[1], fx[2], rhb};
			ms.frame_y_equatorial[ms.count] = {fy[0], fy[1], fy[2], std::sqrt(rhb * rhb + ab * ab)};
			ms.disk_range[ms.count] = (bodies[bi].disk.enabled > 0.5f) ? std::array<double, 2>{inner_b, outer_b} : std::array<double, 2>{-1.0, -1.0};
			ms.body_slot[ms.count] = static_cast<uint32_t>(bi);
			++ms.count;
		}
		return ms;
	}

	static void ks_field(const std::array<double, 3>& x, double mass, double a, double& r, double& h, std::array<double, 3>& k) noexcept {
		double a2 = a * a;
		double z2 = x[2] * x[2];
		double diff = (x[0]*x[0] + x[1]*x[1] + x[2]*x[2]) - a2;
		double r2 = std::max(0.5 * (diff + std::sqrt(diff * diff + 4.0 * a2 * z2)), 1e-24);
		r = std::sqrt(r2);
		double den = r2 * r2 + a2 * z2;
		double rpa = r2 + a2;
		h = mass * r2 * r / den;
		k = {(r * x[0] + a * x[1]) / rpa, (r * x[1] - a * x[0]) / rpa, x[2] / r};
	}

	static void ks_source_terms(const std::array<double, 3>& x, const std::array<double, 3>& p, double mass, double a, std::array<double, 3>& dx, std::array<double, 3>& dp) noexcept {
		double r, h;
		std::array<double, 3> k;
		ks_field(x, mass, a, r, h, k);
		double a2 = a * a;
		double z2 = x[2] * x[2];
		double r2 = r * r;
		double r3 = r2 * r;
		double r4 = r2 * r2;
		double den = r4 + a2 * z2;
		double den2 = den * den;
		double rpa = r2 + a2;
		double inv_rpa2 = 1.0 / (rpa * rpa);
		double s = k[0]*p[0] + k[1]*p[1] + k[2]*p[2] + 1.0;

		dx = {-2.0 * h * s * k[0], -2.0 * h * s * k[1], -2.0 * h * s * k[2]};

		std::array<double, 3> dr{r3 * x[0] / den, r3 * x[1] / den, r * rpa * x[2] / den};
		double bracket = 3.0 * a2 * z2 - r4;
		std::array<double, 3> dh{
			mass * dr[0] * r2 * bracket / den2,
			mass * dr[1] * r2 * bracket / den2,
			mass * dr[2] * r2 * bracket / den2 - 2.0 * mass * a2 * r3 * x[2] / den2
		};

		double nx = r * x[0] + a * x[1];
		double ny = r * x[1] - a * x[0];
		std::array<double, 3> dk_dot_p;
		dk_dot_p[0] = (((dr[0] * x[0] + r) * rpa - nx * 2.0 * r * dr[0]) * inv_rpa2) * p[0]
			+ (((dr[0] * x[1] - a) * rpa - ny * 2.0 * r * dr[0]) * inv_rpa2) * p[1]
			+ (-x[2] * dr[0] / r2) * p[2];
		dk_dot_p[1] = (((dr[1] * x[0] + a) * rpa - nx * 2.0 * r * dr[1]) * inv_rpa2) * p[0]
			+ (((dr[1] * x[1] + r) * rpa - ny * 2.0 * r * dr[1]) * inv_rpa2) * p[1]
			+ (-x[2] * dr[1] / r2) * p[2];
		dk_dot_p[2] = (((dr[2] * x[0]) * rpa - nx * 2.0 * r * dr[2]) * inv_rpa2) * p[0]
			+ (((dr[2] * x[1]) * rpa - ny * 2.0 * r * dr[2]) * inv_rpa2) * p[1]
			+ ((r - x[2] * dr[2]) / r2) * p[2];

		dp = {
			dh[0] * s * s + 2.0 * h * s * dk_dot_p[0],
			dh[1] * s * s + 2.0 * h * s * dk_dot_p[1],
			dh[2] * s * s + 2.0 * h * s * dk_dot_p[2]
		};
	}

	static void ms_rhs(const MultiSourceData& ms, const std::array<double, 3>& x, const std::array<double, 3>& p, std::array<double, 3>& dx, std::array<double, 3>& dp) noexcept {
		dx = p;
		dp = {0.0, 0.0, 0.0};
		for (size_t i = 0; i < ms.count; ++i) {
			std::array<double, 3> local_x = ms.to_local(i, {x[0] - ms.position_mass[i][0], x[1] - ms.position_mass[i][1], x[2] - ms.position_mass[i][2]});
			std::array<double, 3> local_p = ms.to_local(i, p);
			std::array<double, 3> local_dx, local_dp;
			ks_source_terms(local_x, local_p, ms.position_mass[i][3], ms.axis_spin[i][3], local_dx, local_dp);
			std::array<double, 3> world_dx = ms.to_world(i, local_dx);
			std::array<double, 3> world_dp = ms.to_world(i, local_dp);
			dx[0] += world_dx[0]; dx[1] += world_dx[1]; dx[2] += world_dx[2];
			dp[0] += world_dp[0]; dp[1] += world_dp[1]; dp[2] += world_dp[2];
		}
	}

	static void ms_rk4_step(const MultiSourceData& ms, std::array<double, 3>& x, std::array<double, 3>& p, double dt) noexcept {
		std::array<double, 3> k1x, k1p, k2x, k2p, k3x, k3p, k4x, k4p;
		ms_rhs(ms, x, p, k1x, k1p);
		ms_rhs(ms, {x[0] + 0.5 * dt * k1x[0], x[1] + 0.5 * dt * k1x[1], x[2] + 0.5 * dt * k1x[2]}, {p[0] + 0.5 * dt * k1p[0], p[1] + 0.5 * dt * k1p[1], p[2] + 0.5 * dt * k1p[2]}, k2x, k2p);
		ms_rhs(ms, {x[0] + 0.5 * dt * k2x[0], x[1] + 0.5 * dt * k2x[1], x[2] + 0.5 * dt * k2x[2]}, {p[0] + 0.5 * dt * k2p[0], p[1] + 0.5 * dt * k2p[1], p[2] + 0.5 * dt * k2p[2]}, k3x, k3p);
		ms_rhs(ms, {x[0] + dt * k3x[0], x[1] + dt * k3x[1], x[2] + dt * k3x[2]}, {p[0] + dt * k3p[0], p[1] + dt * k3p[1], p[2] + dt * k3p[2]}, k4x, k4p);
		double sixth = dt / 6.0;
		for(int i=0; i<3; ++i) {
			x[i] += sixth * (k1x[i] + 2.0 * k2x[i] + 2.0 * k3x[i] + k4x[i]);
			p[i] += sixth * (k1p[i] + 2.0 * k2p[i] + 2.0 * k3p[i] + k4p[i]);
		}
	}

	static double ms_metric_dot(
		const std::array<double, MultiSourceData::kMaxSources>& pot,
		const std::array<std::array<double, 3>, MultiSourceData::kMaxSources>& dir,
		size_t count,
		const std::array<double, 4>& a,
		const std::array<double, 4>& b
	) noexcept {
		double value = -a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
		for (size_t i = 0; i < count; ++i) {
			double la = a[0] + dir[i][0] * a[1] + dir[i][1] * a[2] + dir[i][2] * a[3];
			double lb = b[0] + dir[i][0] * b[1] + dir[i][1] * b[2] + dir[i][2] * b[3];
			value += 2.0 * pot[i] * la * lb;
		}
		return value;
	}

	static std::array<double, 4> ms_lift(
		const std::array<double, MultiSourceData::kMaxSources>& pot,
		const std::array<std::array<double, 3>, MultiSourceData::kMaxSources>& dir,
		size_t count,
		const std::array<double, 3>& v,
		double inverse_lapse_sq
	) noexcept {
		double shift = 0.0;
		for (size_t i = 0; i < count; ++i) {
			shift += pot[i] * (dir[i][0] * v[0] + dir[i][1] * v[1] + dir[i][2] * v[2]);
		}
		return {2.0 * shift * inverse_lapse_sq, v[0], v[1], v[2]};
	}

	static std::array<double, 3> ms_initial_momentum(const MultiSourceData& ms, const std::array<double, 3>& x, const std::array<double, 3>& outward) noexcept {
		std::array<double, MultiSourceData::kMaxSources> potential_cache{};
		std::array<std::array<double, 3>, MultiSourceData::kMaxSources> direction_cache{};
		double potential_sum = 0.0;
		for (size_t i = 0; i < ms.count; ++i) {
			double r, h;
			std::array<double, 3> k;
			std::array<double, 3> local_x = ms.to_local(i, {x[0] - ms.position_mass[i][0], x[1] - ms.position_mass[i][1], x[2] - ms.position_mass[i][2]});
			ks_field(local_x, ms.position_mass[i][3], ms.axis_spin[i][3], r, h, k);
			potential_cache[i] = h;
			direction_cache[i] = ms.to_world(i, k);
			potential_sum += h;
		}
		double inverse_lapse_sq = 1.0 / std::max(1.0 - 2.0 * potential_sum, 1e-6);
		double u0 = std::sqrt(inverse_lapse_sq);
		auto e1 = ms_lift(potential_cache, direction_cache, ms.count, {1.0, 0.0, 0.0}, inverse_lapse_sq);
		auto e2 = ms_lift(potential_cache, direction_cache, ms.count, {0.0, 1.0, 0.0}, inverse_lapse_sq);
		auto e3 = ms_lift(potential_cache, direction_cache, ms.count, {0.0, 0.0, 1.0}, inverse_lapse_sq);
		
		double e1_norm = std::sqrt(std::max(ms_metric_dot(potential_cache, direction_cache, ms.count, e1, e1), 1e-30));
		for(int j=0; j<4; ++j) e1[j] /= e1_norm;
		
		double e2_dot_e1 = ms_metric_dot(potential_cache, direction_cache, ms.count, e2, e1);
		for(int j=0; j<4; ++j) e2[j] -= e2_dot_e1 * e1[j];
		double e2_norm = std::sqrt(std::max(ms_metric_dot(potential_cache, direction_cache, ms.count, e2, e2), 1e-30));
		for(int j=0; j<4; ++j) e2[j] /= e2_norm;
		
		double e3_dot_e1 = ms_metric_dot(potential_cache, direction_cache, ms.count, e3, e1);
		double e3_dot_e2 = ms_metric_dot(potential_cache, direction_cache, ms.count, e3, e2);
		for(int j=0; j<4; ++j) e3[j] -= e3_dot_e1 * e1[j] + e3_dot_e2 * e2[j];
		double e3_norm = std::sqrt(std::max(ms_metric_dot(potential_cache, direction_cache, ms.count, e3, e3), 1e-30));
		for(int j=0; j<4; ++j) e3[j] /= e3_norm;
		
		std::array<double, 4> v = {u0 - outward[0]*e1[0] - outward[1]*e2[0] - outward[2]*e3[0],
								   -outward[0]*e1[1] - outward[1]*e2[1] - outward[2]*e3[1],
								   -outward[0]*e1[2] - outward[1]*e2[2] - outward[2]*e3[2],
								   -outward[0]*e1[3] - outward[1]*e2[3] - outward[2]*e3[3]};
		
		std::array<double, 3> momentum = {v[1], v[2], v[3]};
		double time_component = -v[0];
		for (size_t i = 0; i < ms.count; ++i) {
			double lv = v[0] + direction_cache[i][0]*v[1] + direction_cache[i][1]*v[2] + direction_cache[i][2]*v[3];
			time_component += 2.0 * potential_cache[i] * lv;
			momentum[0] += 2.0 * potential_cache[i] * lv * direction_cache[i][0];
			momentum[1] += 2.0 * potential_cache[i] * lv * direction_cache[i][1];
			momentum[2] += 2.0 * potential_cache[i] * lv * direction_cache[i][2];
		}
		double inv_pt = 1.0 / std::max(-time_component, 1e-12);
		return {momentum[0] * inv_pt, momentum[1] * inv_pt, momentum[2] * inv_pt};
	}

	static bool ms_inside_horizon(const MultiSourceData& ms, const std::array<double, 3>& x) noexcept {
		for (size_t i = 0; i < ms.count; ++i) {
			const auto l = ms.to_local(i, {x[0] - ms.position_mass[i][0], x[1] - ms.position_mass[i][1], x[2] - ms.position_mass[i][2]});
			const double a = ms.axis_spin[i][3];
			const double a2 = a * a;
			const double diff = (l[0]*l[0] + l[1]*l[1] + l[2]*l[2]) - a2;
			const double r2 = std::max(0.5 * (diff + std::sqrt(diff * diff + 4.0 * a2 * l[2]*l[2])), 1e-24);
			const double r = std::sqrt(r2);
			const double rh = ms.frame_x_horizon[i][3];
			if (r <= rh * 1.0001 || (r2 - 2.0 * ms.position_mass[i][3] * r + a2) <= 0.0) return true;
		}
		return false;
	}

	static bool ms_horizon_entry(const MultiSourceData& ms, size_t i, const std::array<double, 3>& from, const std::array<double, 3>& to, double& t) noexcept {
		t = 2.0;
		const double inverse_eq = 1.0 / std::max(ms.frame_y_equatorial[i][3] * 1.0001, 1e-12);
		const double inverse_pol = 1.0 / std::max(ms.frame_x_horizon[i][3] * 1.0001, 1e-12);
		const auto ls = ms.to_local(i, {from[0] - ms.position_mass[i][0], from[1] - ms.position_mass[i][1], from[2] - ms.position_mass[i][2]});
		const auto le = ms.to_local(i, {to[0] - ms.position_mass[i][0], to[1] - ms.position_mass[i][1], to[2] - ms.position_mass[i][2]});
		const std::array<double, 3> s{ls[0]*inverse_eq, ls[1]*inverse_eq, ls[2]*inverse_pol};
		const std::array<double, 3> e{le[0]*inverse_eq, le[1]*inverse_eq, le[2]*inverse_pol};
		const std::array<double, 3> d{e[0]-s[0], e[1]-s[1], e[2]-s[2]};
		const double c = s[0]*s[0] + s[1]*s[1] + s[2]*s[2] - 1.0;
		if (c <= 0.0) { t = 0.0; return true; }
		const double qa = d[0]*d[0] + d[1]*d[1] + d[2]*d[2];
		if (qa <= 1e-30) {
			if (e[0]*e[0] + e[1]*e[1] + e[2]*e[2] <= 1.0) {
				t = 0.5;
				return true;
			}
			return false;
		}
		const double qb = 2.0 * (s[0]*d[0] + s[1]*d[1] + s[2]*d[2]);
		const double discriminant = qb*qb - 4.0*qa*c;
		if (discriminant >= 0.0) {
			const double sqrt_disc = std::sqrt(discriminant);
			const double t1 = (-qb - sqrt_disc) / (2.0 * qa);
			const double t2 = (-qb + sqrt_disc) / (2.0 * qa);
			if (t1 >= 0.0 && t1 <= 1.0) {
				t = t1;
				return true;
			}
			if (t2 >= 0.0 && t2 <= 1.0) {
				t = t2;
				return true;
			}
		}
		if (e[0]*e[0] + e[1]*e[1] + e[2]*e[2] <= 1.0) {
			t = std::clamp(-qb / (2.0 * qa), 0.0, 1.0);
			return true;
		}
		return false;
	}

	static bool ms_disk_crossing(const MultiSourceData& ms, size_t i, const std::array<double, 3>& from, const std::array<double, 3>& to, const std::array<double, 3>& p_from, const std::array<double, 3>& p_to, double& t, double& radius, double& azimuth, double& lz) noexcept {
		t = 2.0; radius = 0.0; azimuth = 0.0; lz = 0.0;
		double inner = ms.disk_range[i][0];
		double outer = ms.disk_range[i][1];
		if (inner < 0.0) return false;
		auto ls = ms.to_local(i, {from[0] - ms.position_mass[i][0], from[1] - ms.position_mass[i][1], from[2] - ms.position_mass[i][2]});
		auto le = ms.to_local(i, {to[0] - ms.position_mass[i][0], to[1] - ms.position_mass[i][1], to[2] - ms.position_mass[i][2]});
		double dz = le[2] - ls[2];
		if (ls[2] * le[2] > 0.0 || std::abs(dz) <= 1e-15) return false;
		double s_ratio = std::clamp(std::abs(ls[2]) / std::abs(dz), 0.0, 1.0);
		std::array<double, 3> c{ls[0] + s_ratio*(le[0]-ls[0]), ls[1] + s_ratio*(le[1]-ls[1]), ls[2] + s_ratio*(le[2]-ls[2])};
		double spin = ms.axis_spin[i][3];
		double r = std::sqrt(std::max(c[0]*c[0] + c[1]*c[1] - spin*spin, 0.0));
		if (r < inner || r > outer || r <= ms.frame_x_horizon[i][3] * 1.02) return false;
		const auto pl = ms.to_local(i, {p_from[0] + s_ratio*(p_to[0]-p_from[0]), p_from[1] + s_ratio*(p_to[1]-p_from[1]), p_from[2] + s_ratio*(p_to[2]-p_from[2])});
		t = s_ratio;
		radius = r;
		azimuth = std::atan2(c[1], c[0]) - std::atan2(spin, r);
		const double pl_mag = std::sqrt(pl[0]*pl[0] + pl[1]*pl[1] + pl[2]*pl[2]);
		lz = (c[0] * pl[1] - c[1] * pl[0]) / std::max(pl_mag, 1e-30);
		return true;
	}

	static GpuPixelOutput trace_multi_source(
		const MultiSourceData& ms,
		const std::array<double, 3>& ray_dir,
		double r_obs, double theta_obs, double phi_obs,
		const GpuCameraPushConstants& params,
		const GpuDiskProfile& disk_profile,
		std::span<const GpuBodyData> bodies,
		std::span<const uint32_t> body_candidates
	) noexcept {
		const std::array<double, 3> origin = spherical_to_cartesian(std::max(r_obs, 1.0e-6), theta_obs, phi_obs);
		std::array<double, 3> x = origin;
		std::array<double, 3> accum = {0.0, 0.0, 0.0};
		double throughput = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;
		double redshift = 1.0;
		bool escaped = false;

		if (ms_inside_horizon(ms, x)) {
			return GpuPixelOutput{
				.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 1.0f,
				.redshift = 0.0f, .affine_parameter = 0.0f,
				.status_flags = 1u, .iterations_used = 0u
			};
		}

		std::array<double, 3> p = ms_initial_momentum(ms, x, ray_dir);
		const bool has_primary_source = (ms.count > 0 && ms.body_slot[0] == 0xFFFFFFFFU);
		const bool bodies_traced = ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty();
		const bool dark_matter_enabled = DarkMatter::DarkMatterLensing::is_active(params.dark_matter);
		const bool torus_enabled = has_primary_source && (disk_profile.enabled > 0.5f) && uses_fishbone_moncrief_disk(params);
		const bool jet_enabled = has_primary_source && (params.jet.enabled > 0.5f);
		const double primary_mass = has_primary_source ? ms.position_mass[0][3] : 0.0;
		const double primary_spin = has_primary_source ? ms.axis_spin[0][3] : 0.0;
		const double primary_isco = has_primary_source ? kerr_isco_radius(primary_mass, primary_spin) : 0.0;
		const double primary_disk_inner = primary_isco * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double primary_disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * primary_mass, primary_disk_inner * 1.05);
		const double angular_pixel_size = params.field_of_view_rad / std::max(static_cast<double>(params.screen_width), 1.0);
		std::array<double, MultiSourceData::kMaxSources> c_rad{};
		std::array<double, MultiSourceData::kMaxSources> c_az{};
		std::array<double, MultiSourceData::kMaxSources> c_lz{};
		
		for (uint32_t step = 0; step < params.max_integration_steps && throughput > 0.01; ++step) {
			iters = step + 1;
			if (std::sqrt(x[0]*x[0] + x[1]*x[1] + x[2]*x[2]) >= params.escape_radius) {
				escaped = true;
				break;
			}

			if (ms_inside_horizon(ms, x)) {
				status |= 1u;
				throughput = 0.0;
				break;
			}
			
			double scale = 1.0e30;
			double far_blend = 1.0;
			for (size_t i = 0; i < ms.count; ++i) {
				const double rh_i = ms.frame_x_horizon[i][3];
				const auto l = ms.to_local(i, {x[0] - ms.position_mass[i][0], x[1] - ms.position_mass[i][1], x[2] - ms.position_mass[i][2]});
				const double a = ms.axis_spin[i][3];
				const double a2 = a * a;
				const double diff = (l[0]*l[0] + l[1]*l[1] + l[2]*l[2]) - a2;
				const double r2 = std::max(0.5 * (diff + std::sqrt(diff * diff + 4.0 * a2 * l[2]*l[2])), 1e-24);
				const double r = std::sqrt(r2);
				const double r_dist = std::max(r - rh_i, 0.005 * ms.position_mass[i][3]);
				scale = std::min(scale, std::sqrt(r * r_dist));
				scale = std::min(scale, std::max(0.35 * r_dist, params.min_step_size));
				far_blend = std::min(far_blend, std::clamp((r - 20.0 * rh_i) / std::max(80.0 * rh_i, 1e-9), 0.0, 1.0));
			}
			const double far_factor = 1.0 + (params.far_field_step_scale - 1.0) * far_blend;
			double dt_mag = std::clamp(params.step_size_factor * scale * far_factor, params.min_step_size, params.max_step_size * far_factor);
			if (dark_matter_enabled) {
				dt_mag = std::min(dt_mag, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, x));
			}
			const double dt = -dt_mag;
			
			std::array<double, 3> x_prev = x;
			std::array<double, 3> p_prev = p;
			ms_rk4_step(ms, x, p, dt);
			
			if (!std::isfinite(x[0]) || !std::isfinite(x[1]) || !std::isfinite(x[2]) || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) {
				status |= 1u;
				throughput = 0.0;
				break;
			}

			if (dark_matter_enabled) {
				const std::array<double, 3> middle{0.5 * (x_prev[0] + x[0]), 0.5 * (x_prev[1] + x[1]), 0.5 * (x_prev[2] + x[2])};
				p = DarkMatter::DarkMatterLensing::kick(params.dark_matter, middle, p, dt);
				accumulate_dark_matter_emission(params, x_prev, x, accum[0], accum[1], accum[2], throughput);
			}
			
			std::array<double, 3> segment = {x[0] - x_prev[0], x[1] - x_prev[1], x[2] - x_prev[2]};
			double segment_length = std::sqrt(segment[0]*segment[0] + segment[1]*segment[1] + segment[2]*segment[2]);
			if (segment_length <= 1.0e-14) continue;
			
			double absorb_t = 2.0;
			std::array<double, MultiSourceData::kMaxSources> crossing_t{};
			for (size_t i = 0; i < ms.count; ++i) {
				double horizon_t = 2.0;
				if (ms_horizon_entry(ms, i, x_prev, x, horizon_t)) {
					absorb_t = std::min(absorb_t, horizon_t);
				}
				double crossing_param = 0.0;
				double crossing_radius = 0.0;
				double crossing_azimuth = 0.0;
				double crossing_lz = 0.0;
				if (ms_disk_crossing(ms, i, x_prev, x, p_prev, p, crossing_param, crossing_radius, crossing_azimuth, crossing_lz)) {
					crossing_t[i] = crossing_param;
					c_rad[i] = crossing_radius;
					c_az[i] = crossing_azimuth;
					c_lz[i] = crossing_lz;
				} else {
					crossing_t[i] = -1.0;
				}
			}
			
			double body_t = 2.0;
			std::array<float, 3> body_color = {0.0f, 0.0f, 0.0f};
			if (bodies_traced) {
				const auto seg_hit = evaluate_3d_body_segment(x_prev, x, bodies, params, body_candidates);
				if (seg_hit.hit) {
					body_t = seg_hit.t_hit / segment_length;
					body_color = {seg_hit.color.r, seg_hit.color.g, seg_hit.color.b};
				}
			}
			
			double limit_t = std::min(absorb_t, body_t);
			const double clip_t = std::min(limit_t, 1.0);
			if (clip_t > 0.0 && (torus_enabled || jet_enabled)) {
				const std::array<double, 3> x_clipped = (clip_t < 1.0)
					? std::array<double, 3>{x_prev[0] + clip_t * segment[0], x_prev[1] + clip_t * segment[1], x_prev[2] + clip_t * segment[2]}
					: x;
				if (torus_enabled) {
					const double torus_ratio = x_prev[0] * p_prev[1] - x_prev[1] * p_prev[0];
					accumulate_fishbone_moncrief_segment(
						params, disk_profile, primary_mass, primary_spin, primary_disk_inner, primary_disk_outer,
						x_prev, x_clipped, torus_ratio,
						accum[0], accum[1], accum[2], throughput, redshift, status
					);
				}
				if (jet_enabled && throughput > 0.01) {
					accumulate_jet_segment(params, x_prev, x_clipped, accum[0], accum[1], accum[2], throughput, status);
				}
			}

			for (size_t pass = 0; pass < ms.count && throughput > 0.01; ++pass) {
				size_t pick = MultiSourceData::kMaxSources;
				double best = limit_t;
				for (size_t i = 0; i < ms.count; ++i) {
					if (crossing_t[i] >= 0.0 && crossing_t[i] < best) {
						best = crossing_t[i];
						pick = i;
					}
				}
				if (pick == MultiSourceData::kMaxSources) break;
				crossing_t[pick] = -1.0;
				
				const double r_c = c_rad[pick];
				const double az_c = c_az[pick];
				const double lz_c = c_lz[pick];
				
				double m_b = ms.position_mass[pick][3];
				double a_b = ms.axis_spin[pick][3];
				double inner_b = ms.disk_range[pick][0];
				double outer_b = ms.disk_range[pick][1];
				double g_doppler = AccretionDiskModel::redshift_at(m_b, a_b, r_c, lz_c);
				const double dx_o = origin[0] - ms.position_mass[pick][0];
				const double dy_o = origin[1] - ms.position_mass[pick][1];
				const double dz_o = origin[2] - ms.position_mass[pick][2];
				const double view_distance = std::max(std::sqrt(dx_o * dx_o + dy_o * dy_o + dz_o * dz_o), 1.0e-9);
				const double detail = std::clamp((2.0 * ms.frame_x_horizon[pick][3] / view_distance) / std::max(angular_pixel_size * 24.0, 1.0e-9), 0.0, 1.0);
				
				DiskSurfacePoint dsp{
					.mass = m_b, .spin = a_b, .inner_radius = inner_b, .outer_radius = outer_b,
					.radius = r_c, .azimuth = az_c, .redshift = g_doppler,
					.time = params.time, .detail_scale = detail
				};
				
				redshift = g_doppler;
				status |= 4u;
				if (ms.body_slot[pick] == 0xFFFFFFFFU) {
					if (uses_novikov_thorne_disk(params)) {
						accumulate_novikov_thorne_crossing(params, disk_profile, dsp, accum[0], accum[1], accum[2], throughput);
					} else {
						const auto shaded = AccretionDiskModel::shade(disk_profile, dsp);
						accum[0] += throughput * static_cast<double>(shaded.radiance[0]);
						accum[1] += throughput * static_cast<double>(shaded.radiance[1]);
						accum[2] += throughput * static_cast<double>(shaded.radiance[2]);
						throughput *= (1.0 - shaded.opacity);
					}
				} else {
					const auto shaded = AccretionDiskModel::shade(bodies[ms.body_slot[pick]].disk, dsp);
					accum[0] += throughput * static_cast<double>(shaded.radiance[0]);
					accum[1] += throughput * static_cast<double>(shaded.radiance[1]);
					accum[2] += throughput * static_cast<double>(shaded.radiance[2]);
					throughput *= (1.0 - shaded.opacity);
				}
			}
			
			if (throughput > 0.01 && body_t <= absorb_t && body_t <= 1.0) {
				accum[0] += throughput * static_cast<double>(body_color[0]);
				accum[1] += throughput * static_cast<double>(body_color[1]);
				accum[2] += throughput * static_cast<double>(body_color[2]);
				status |= 16u;
				throughput = 0.0;
				break;
			}
			if (absorb_t <= 1.0) {
				status |= 1u;
				throughput = 0.0;
				break;
			}
		}
		
		if (!escaped && (status & 1u) == 0u && throughput > 0.01) {
			for (size_t i = 0; i < ms.count; ++i) {
				double dx = x[0] - ms.position_mass[i][0];
				double dy = x[1] - ms.position_mass[i][1];
				double dz = x[2] - ms.position_mass[i][2];
				if (std::sqrt(dx*dx + dy*dy + dz*dz) < 6.0 * ms.position_mass[i][3]) {
					throughput = 0.0;
				}
			}
		}
		
		if (escaped || throughput > 0.01) {
			std::array<double, 3> flow, unused_momentum;
			ms_rhs(ms, x, p, flow, unused_momentum);
			double flow_len = std::sqrt(flow[0]*flow[0] + flow[1]*flow[1] + flow[2]*flow[2]);
			std::array<double, 3> dir_out = (flow_len > 1e-12) ? std::array<double, 3>{-flow[0]/flow_len, -flow[1]/flow_len, -flow[2]/flow_len} : std::array<double, 3>{0.0, 0.0, -1.0};
			
			bool exit_body_hit = false;
			if (bodies_traced) {
				const auto exit_hit = evaluate_3d_bodies(x, dir_out, bodies, params, body_candidates);
				if (exit_hit.hit) {
					accum[0] += throughput * static_cast<double>(exit_hit.color.r);
					accum[1] += throughput * static_cast<double>(exit_hit.color.g);
					accum[2] += throughput * static_cast<double>(exit_hit.color.b);
					status |= 16u;
					exit_body_hit = true;
				}
			}
			if (!exit_body_hit) {
				const auto sky_rgb = compute_sky_radiance(dir_out[0], dir_out[1], dir_out[2], params);
				accum[0] += throughput * static_cast<double>(sky_rgb[0]);
				accum[1] += throughput * static_cast<double>(sky_rgb[1]);
				accum[2] += throughput * static_cast<double>(sky_rgb[2]);
				status |= 2u;
			}
		}
		
		const auto mapped = apply_tonemapping(accum, params.tonemapping_mode, params.camera_exposure);
		return GpuPixelOutput{
			.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f,
			.redshift = static_cast<float>(redshift), .affine_parameter = static_cast<float>(iters * 0.05),
			.status_flags = status, .iterations_used = iters
		};
	}

	[[nodiscard]] static GpuPixelOutput trace_spherical_spacetime_dispatch(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& ray_dir,
		const GpuDiskProfile& disk_profile,
		std::span<const GpuBodyData> bodies
	) noexcept {
		const double mass = std::max(params.metric_mass, 1e-4);
		const double radius = std::max(params.observer_position[1], 1e-6);
		switch (params.metric_type) {
			case 10U: {
				Cosmology::LtbParameters ltb;
				ltb.hubble0 = static_cast<double>(params.cosmology.ltb_hubble0);
				ltb.void_radius = static_cast<double>(params.cosmology.ltb_void_radius);
				ltb.void_width = static_cast<double>(params.cosmology.ltb_void_width);
				ltb.omega_inner = static_cast<double>(params.cosmology.ltb_omega_inner);
				ltb.omega_outer = static_cast<double>(params.cosmology.ltb_omega_outer);
				ltb.sanitize();
				const Metrics::LemaitreTolmanBondiMetric<double> metric(ltb);
				const double present = metric.present_time();
				double comoving = radius;
				for (int iteration = 0; iteration < 8; ++iteration) {
					const auto state = metric.profile().derivatives(comoving, present);
					if (!state.regular || std::abs(state.radius_r) < 1e-9) break;
					const double update = (state.radius - radius) / state.radius_r;
					comoving = std::max(comoving - update, 1e-6);
					if (std::abs(update) < 1e-10 * std::max(comoving, 1.0)) break;
				}
				return trace_spherical_photon(metric, present, comoving, ray_dir, disk_profile, params, bodies);
			}
			case 13U: {
				const Metrics::VaidyaEvaporatingMetric<double> metric(mass, static_cast<double>(params.cosmology.evaporation_rate));
				return trace_spherical_photon(metric, 0.0, radius, ray_dir, disk_profile, params, bodies);
			}
			case 14U: {
				const Metrics::EddingtonFinkelsteinMetric<double> metric(mass);
				return trace_spherical_photon(metric, 0.0, radius, ray_dir, disk_profile, params, bodies);
			}
			case 15U: {
				const Metrics::PainleveGullstrandMetric<double> metric(mass);
				return trace_spherical_photon(metric, 0.0, radius, ray_dir, disk_profile, params, bodies);
			}
			case 16U: {
				const double critical_acceleration = std::max(params.teves_critical_acceleration, 1.0e-12);
				const ModifiedGravity::TeVeSSpacetimeMetric<double> metric(mass, critical_acceleration, 0.01, 1.0, 1.0);
				const double lower_bound = metric.schwarzschild_radius() * 1.0002;
				double coordinate = std::max(radius, lower_bound);
				for (int iteration = 0; iteration < 12; ++iteration) {
					const double phi = metric.scalar_field_phi(coordinate);
					const double shrink = std::exp(-phi);
					const double slope = shrink * (1.0 - coordinate * metric.d_phi_dr(coordinate));
					if (!(slope > 1.0e-9)) break;
					const double update = (coordinate * shrink - radius) / slope;
					coordinate = std::max(coordinate - update, lower_bound);
					if (std::abs(update) < 1.0e-12 * std::max(coordinate, 1.0)) break;
				}
				return trace_spherical_photon(metric, 0.0, coordinate, ray_dir, disk_profile, params, bodies);
			}
			default:
				return GpuPixelOutput{};
		}
	}

	[[nodiscard]] static GpuPixelOutput trace_exact_photon_dispatch(
		uint32_t metric_type,
		double m, double a_spin, double charge,
		double n1, double n2, double n3,
		double r_obs, double theta_obs, double phi_obs,
		double rs, double escape_radius, uint32_t max_steps,
		bool has_accretion_disk,
		double turbulence_aa_factor,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies = {},
		std::span<const uint32_t> body_candidates = {},
		const MultiSourceData* multi_sources = nullptr
	) noexcept {
		if (multi_sources != nullptr) {
			if (multi_sources->count > 1 || (multi_sources->count == 1 && multi_sources->body_slot[0] != 0xFFFFFFFFU)) {
				const double sin_to = std::sin(theta_obs);
				const double cos_to = std::cos(theta_obs);
				const double sin_po = std::sin(phi_obs);
				const double cos_po = std::cos(phi_obs);
				const std::array<double, 3> cart_dir{
					n1 * sin_to * cos_po + n2 * cos_to * cos_po - n3 * sin_po,
					n1 * sin_to * sin_po + n2 * cos_to * sin_po + n3 * cos_po,
					n1 * cos_to - n2 * sin_to
				};
				return trace_multi_source(*multi_sources, cart_dir, r_obs, theta_obs, phi_obs, params, disk_profile, bodies, body_candidates);
			}
		} else {
			MultiSourceData ms = build_multi_source_data(params, bodies);
			if (ms.count > 1 || (ms.count == 1 && ms.body_slot[0] != 0xFFFFFFFFU)) {
				const double sin_to = std::sin(theta_obs);
				const double cos_to = std::cos(theta_obs);
				const double sin_po = std::sin(phi_obs);
				const double cos_po = std::cos(phi_obs);
				const std::array<double, 3> cart_dir{
					n1 * sin_to * cos_po + n2 * cos_to * cos_po - n3 * sin_po,
					n1 * sin_to * sin_po + n2 * cos_to * sin_po + n3 * cos_po,
					n1 * cos_to - n2 * sin_to
				};
				return trace_multi_source(ms, cart_dir, r_obs, theta_obs, phi_obs, params, disk_profile, bodies, body_candidates);
			}
		}
		if (metric_type == 4U) {
			const Metrics::ReissnerNordstromMetric<double> metric(m, charge, 1.0, 1.0, 1.0);
			const double rh = metric.outer_horizon_radius();
			const double isco = kerr_isco_radius(m, 0.0);
			return trace_planar_photon(metric, n1, n2, n3, r_obs, theta_obs, phi_obs, m, rs, rh, isco, escape_radius, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
		}
		if (metric_type == 5U) {
			const Metrics::KerrNewmanMetric<double> metric(m, a_spin, charge, 1.0, 1.0, 1.0);
			const double rh = metric.outer_horizon_radius();
			const double isco = kerr_isco_radius(m, a_spin);
			return trace_exact_photon(metric, n1, n2, n3, r_obs, theta_obs, phi_obs, m, rs, rh, isco, escape_radius, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
		}
		if (metric_type == 2U || metric_type == 3U) {
			const double kerr_horizon = m + std::sqrt(std::max(m * m - a_spin * a_spin, 0.0));
			return trace_kerr_schild_photon(m, a_spin, n1, n2, n3, r_obs, theta_obs, phi_obs, rs, kerr_horizon, kerr_isco_radius(m, a_spin), escape_radius, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
		}
		if (metric_type == 6U) {
			const Metrics::SchwarzschildDeSitterMetric<double> de_sitter_metric(m, params.cosmological_lambda, 1.0, 1.0);
			double de_sitter_horizon = rs;
			for (int iteration = 0; iteration < 48; ++iteration) {
				const double lapse = de_sitter_metric.lapse_function(de_sitter_horizon);
				const double slope = rs / (de_sitter_horizon * de_sitter_horizon) - 2.0 * params.cosmological_lambda * de_sitter_horizon / 3.0;
				if (std::abs(slope) < 1e-30) break;
				de_sitter_horizon -= lapse / slope;
			}
			if (!std::isfinite(de_sitter_horizon) || de_sitter_horizon <= 0.0) {
				de_sitter_horizon = rs;
			}
			return trace_planar_photon(de_sitter_metric, n1, n2, n3, r_obs, theta_obs, phi_obs, m, rs, de_sitter_horizon, kerr_isco_radius(m, 0.0), escape_radius, max_steps, false, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
		}
		if (metric_type == 17U) {
			const Metrics::NullConeQuantumMetric<double> quantum_metric(
				m,
				params.quantum_gamma0,
				params.quantum_alpha_loop,
				params.quantum_chi_anom,
				params.quantum_l_planck,
				params.speed_of_light,
				params.gravitational_constant,
				1.0
			);
			const double rh_quantum = quantum_metric.has_horizon() ? quantum_metric.outer_horizon_radius() : (0.1 * quantum_metric.core_radius());
			const double isco_quantum = quantum_metric.isco_radius();
			return trace_planar_photon(quantum_metric, n1, n2, n3, r_obs, theta_obs, phi_obs, m, rs, rh_quantum, isco_quantum, escape_radius, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
		}
		const double effective_spin = (metric_type == 2U || metric_type == 3U || metric_type == 5U) ? a_spin : 0.0;
		const Metrics::KerrMetric<double> metric(m, effective_spin, 1.0, 1.0);
		const double rh = metric.outer_horizon_radius();
		const double isco = kerr_isco_radius(m, effective_spin);
		return trace_exact_photon(metric, n1, n2, n3, r_obs, theta_obs, phi_obs, m, rs, rh, isco, escape_radius, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
	}

	[[nodiscard]] static std::array<double, 3> rotate_direction_around_z(double x, double y, double z, double angle_rad) noexcept {
		if (angle_rad == 0.0) {
			return {x, y, z};
		}
		const double c = std::cos(angle_rad);
		const double s = std::sin(angle_rad);
		return {x * c - y * s, x * s + y * c, z};
	}

	[[nodiscard]] static std::array<float, 3> apply_hue_saturation(const std::array<float, 3>& rgb, double hue_shift_rad, double saturation) noexcept {
		if (hue_shift_rad == 0.0 && saturation == 1.0) {
			return rgb;
		}
		const float r = rgb[0], g = rgb[1], b = rgb[2];
		const float max_c = std::max({r, g, b});
		const float min_c = std::min({r, g, b});
		const float delta = max_c - min_c;
		float h = 0.0f;
		if (delta > 1e-8f) {
			if (max_c == r) {
				h = std::fmod((g - b) / delta, 6.0f);
			} else if (max_c == g) {
				h = (b - r) / delta + 2.0f;
			} else {
				h = (r - g) / delta + 4.0f;
			}
			h *= 60.0f;
			if (h < 0.0f) h += 360.0f;
		}
		const float s_val = (max_c > 1e-8f) ? (delta / max_c) : 0.0f;
		const float v_val = max_c;

		h += static_cast<float>(hue_shift_rad * (180.0 / std::numbers::pi_v<double>));
		h = std::fmod(h, 360.0f);
		if (h < 0.0f) h += 360.0f;
		const float s_new = std::clamp(s_val * static_cast<float>(saturation), 0.0f, 1.0f);

		const float c_val = v_val * s_new;
		const float x_val = c_val * (1.0f - std::abs(std::fmod(h / 60.0f, 2.0f) - 1.0f));
		const float m_val = v_val - c_val;

		float r2 = 0.0f, g2 = 0.0f, b2 = 0.0f;
		if (h < 60.0f) { r2 = c_val; g2 = x_val; b2 = 0.0f; }
		else if (h < 120.0f) { r2 = x_val; g2 = c_val; b2 = 0.0f; }
		else if (h < 180.0f) { r2 = 0.0f; g2 = c_val; b2 = x_val; }
		else if (h < 240.0f) { r2 = 0.0f; g2 = x_val; b2 = c_val; }
		else if (h < 300.0f) { r2 = x_val; g2 = 0.0f; b2 = c_val; }
		else { r2 = c_val; g2 = 0.0f; b2 = x_val; }

		return {r2 + m_val, g2 + m_val, b2 + m_val};
	}

	[[nodiscard]] static std::array<float, 3> compute_sky_radiance(double dir_x, double dir_y, double dir_z, const GpuCameraPushConstants& params) noexcept {
		if (params.sky.enabled == 0U) {
			return {0.0f, 0.0f, 0.0f};
		}
		return SkyboxRenderer::sample_sky(
			dir_x, dir_y, dir_z,
			params.sky.to_settings(),
			params.field_of_view_rad,
			params.time,
			params.sky_background_source,
			params.sky_panorama_id,
			params.sky_panorama_quality
		);
	}

	[[nodiscard]] static std::array<float, 3> apply_tonemapping(
		const std::array<double, 3>& linear_color,
		uint32_t tonemap_mode,
		double exposure_ev
	) noexcept {
		const double exp_scale = std::exp2(exposure_ev);
		double r = std::max(0.0, linear_color[0] * exp_scale);
		double g = std::max(0.0, linear_color[1] * exp_scale);
		double b = std::max(0.0, linear_color[2] * exp_scale);

		auto aces_curve = [](double x) noexcept -> double {
			constexpr double aces_a = 2.51;
			constexpr double aces_b = 0.03;
			constexpr double aces_c = 2.43;
			constexpr double aces_d = 0.59;
			constexpr double aces_e = 0.14;
			return std::clamp((x * (aces_a * x + aces_b)) / (x * (aces_c * x + aces_d) + aces_e), 0.0, 1.0);
		};

		switch (tonemap_mode) {
			case 1:
				r = aces_curve(r);
				g = aces_curve(g);
				b = aces_curve(b);
				break;
			case 2: {
				const double lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
				if (lum > 0.0) {
					const double mapped_lum = std::log10(1.0 + lum * 100.0) / std::log10(1.0 + 10000.0);
					const double scale = std::clamp(mapped_lum / lum, 0.0, 1.0);
					r = std::clamp(r * scale, 0.0, 1.0);
					g = std::clamp(g * scale, 0.0, 1.0);
					b = std::clamp(b * scale, 0.0, 1.0);
				}
				break;
			}
			case 3:
				r = (r * (1.0 + r / 25.0)) / (1.0 + r);
				g = (g * (1.0 + g / 25.0)) / (1.0 + g);
				b = (b * (1.0 + b / 25.0)) / (1.0 + b);
				break;
			case 0:
			default:
				r = std::clamp(r, 0.0, 1.0);
				g = std::clamp(g, 0.0, 1.0);
				b = std::clamp(b, 0.0, 1.0);
				break;
		}

		auto to_srgb = [](double linear) noexcept -> float {
			if (linear <= 0.0031308) {
				return static_cast<float>(12.92 * linear);
			}
			return static_cast<float>(1.055 * std::pow(linear, 1.0 / 2.4) - 0.055);
		};

		return {to_srgb(r), to_srgb(g), to_srgb(b)};
	}

	struct SubsidiarySourceHit {
		bool absorbed{false};
		bool disk_hit{false};
		std::array<float, 3> color{0.0f, 0.0f, 0.0f};
		double opacity{0.0};
		std::array<float, 3> rim_color{0.0f, 0.0f, 0.0f};
	};

	[[nodiscard]] static std::vector<Metrics::SubsidiarySourceParams> collect_subsidiary_sources(
		std::span<const GpuBodyData> bodies
	) {
		std::vector<Metrics::SubsidiarySourceParams> sources;
		sources.reserve(bodies.size());
		for (const auto& body : bodies) {
			if (body.preset_3d != 8U) continue;
			sources.push_back(Metrics::SubsidiarySourceParams::from_gpu_body(body));
		}
		return sources;
	}

	[[nodiscard]] static std::array<double, 3> spherical_state_to_cartesian_velocity(
		double r, double theta, double phi, double pr, double ptheta, double pphi
	) noexcept {
		const double sin_t = std::sin(theta);
		const double cos_t = std::cos(theta);
		const double sin_p = std::sin(phi);
		const double cos_p = std::cos(phi);
		const double vx = pr * sin_t * cos_p + r * ptheta * cos_t * cos_p - r * sin_t * pphi * sin_p;
		const double vy = pr * sin_t * sin_p + r * ptheta * cos_t * sin_p + r * sin_t * pphi * cos_p;
		const double vz = pr * cos_t - r * ptheta * sin_t;
		return {vx, vy, vz};
	}

	static void cartesian_velocity_to_spherical_state(
		double r, double theta, double phi,
		const std::array<double, 3>& v,
		double& pr, double& ptheta, double& pphi
	) noexcept {
		const double sin_t = std::sin(theta);
		const double cos_t = std::cos(theta);
		const double sin_p = std::sin(phi);
		const double cos_p = std::cos(phi);
		const double safe_sin_t = (std::abs(sin_t) > 1e-9) ? sin_t : ((sin_t >= 0.0) ? 1e-9 : -1e-9);
		pr = v[0] * sin_t * cos_p + v[1] * sin_t * sin_p + v[2] * cos_t;
		ptheta = (v[0] * cos_t * cos_p + v[1] * cos_t * sin_p - v[2] * sin_t) / std::max(r, 1e-9);
		pphi = (-v[0] * sin_p + v[1] * cos_p) / std::max(r * safe_sin_t, 1e-9);
	}

	static void apply_dark_matter_spherical_kick(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& previous_position,
		double ray_r, double ray_theta, double ray_phi,
		double& ray_pr, double& ray_ptheta, double& ray_pphi,
		double dt
	) noexcept {
		const auto current_position = spherical_to_cartesian(ray_r, ray_theta, ray_phi);
		const auto velocity = spherical_state_to_cartesian_velocity(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi);
		const std::array<double, 3> middle{
			0.5 * (previous_position[0] + current_position[0]),
			0.5 * (previous_position[1] + current_position[1]),
			0.5 * (previous_position[2] + current_position[2])
		};
		const auto kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, middle, velocity, dt);
		cartesian_velocity_to_spherical_state(ray_r, ray_theta, ray_phi, kicked, ray_pr, ray_ptheta, ray_pphi);
	}

	static void accumulate_dark_matter_emission(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& from,
		const std::array<double, 3>& to,
		double& accum_r, double& accum_g, double& accum_b,
		double throughput
	) noexcept {
		if ((params.dark_matter.flags & DarkMatterFieldFlags::VISUALIZATION) == 0U) {
			return;
		}
		const std::array<double, 3> middle{0.5 * (from[0] + to[0]), 0.5 * (from[1] + to[1]), 0.5 * (from[2] + to[2])};
		const double dx = to[0] - from[0];
		const double dy = to[1] - from[1];
		const double dz = to[2] - from[2];
		const auto emission = DarkMatter::DarkMatterLensing::emission(params.dark_matter, middle, std::sqrt(dx * dx + dy * dy + dz * dz));
		accum_r += throughput * emission[0];
		accum_g += throughput * emission[1];
		accum_b += throughput * emission[2];
	}

	static void apply_subsidiary_deflection_step(
		double& ray_r, double ray_theta, double ray_phi,
		double& ray_pr, double& ray_ptheta, double& ray_pphi,
		double dt,
		const std::vector<Metrics::SubsidiarySourceParams>& sources
	) noexcept {
		if (sources.empty()) return;
		const auto pos = spherical_to_cartesian(ray_r, ray_theta, ray_phi);

		const auto v = spherical_state_to_cartesian_velocity(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi);
		const double speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
		if (speed < 1e-12) return;
		const std::array<double, 3> dir{v[0] / speed, v[1] / speed, v[2] / speed};

		const auto new_dir = Metrics::SubsidiarySourceField::apply_all_source_corrections(pos, dir, std::abs(dt) * speed, sources);
		const std::array<double, 3> new_v{new_dir[0] * speed, new_dir[1] * speed, new_dir[2] * speed};

		double new_pr = 0.0, new_ptheta = 0.0, new_pphi = 0.0;
		cartesian_velocity_to_spherical_state(ray_r, ray_theta, ray_phi, new_v, new_pr, new_ptheta, new_pphi);
		ray_pr = new_pr;
		ray_ptheta = new_ptheta;
		ray_pphi = new_pphi;
	}

	[[nodiscard]] static SubsidiarySourceHit evaluate_subsidiary_spacetime_sources(
		const std::array<double, 3>& seg_start,
		const std::array<double, 3>& seg_end,
		const std::vector<Metrics::SubsidiarySourceParams>& sources,
		double time
	) noexcept {
		SubsidiarySourceHit result{};
		for (const auto& source : sources) {
			if (Metrics::SubsidiarySourceField::segment_crosses_horizon(seg_start, seg_end, source)) {
				result.absorbed = true;
				return result;
			}

			const double seg_dx = seg_end[0] - seg_start[0];
			const double seg_dy = seg_end[1] - seg_start[1];
			const double seg_dz = seg_end[2] - seg_start[2];
			const double seg_len_sq = seg_dx * seg_dx + seg_dy * seg_dy + seg_dz * seg_dz;
			if (seg_len_sq > 1e-24 && source.horizon_radius > 0.0) {
				const auto rim_start = source.to_local({seg_start[0] - source.position[0], seg_start[1] - source.position[1], seg_start[2] - source.position[2]});
				const auto rim_delta = source.to_local({seg_dx, seg_dy, seg_dz});
				const double inverse_equatorial = 1.0 / std::max(source.equatorial_horizon_radius, 1e-12);
				const double inverse_polar = 1.0 / std::max(source.horizon_radius, 1e-12);
				const double sx = rim_start[0] * inverse_equatorial;
				const double sy = rim_start[1] * inverse_equatorial;
				const double sz = rim_start[2] * inverse_polar;
				const double dxs = rim_delta[0] * inverse_equatorial;
				const double dys = rim_delta[1] * inverse_equatorial;
				const double dzs = rim_delta[2] * inverse_polar;
				const double scaled_len_sq = std::max(dxs * dxs + dys * dys + dzs * dzs, 1e-30);
				const double t_closest = std::clamp(-(sx * dxs + sy * dys + sz * dzs) / scaled_len_sq, 0.0, 1.0);
				const double cx = sx + t_closest * dxs;
				const double cy = sy + t_closest * dys;
				const double cz = sz + t_closest * dzs;
				const double d_closest = std::sqrt(cx * cx + cy * cy + cz * cz);
				const double rim_band = 0.12;
				if (d_closest > 1.0 && d_closest < 1.0 + rim_band) {
					const double ring = 1.0 - (d_closest - 1.0) / rim_band;
					const double rim_intensity = ring * ring * std::min(std::sqrt(seg_len_sq) / (rim_band * source.equatorial_horizon_radius), 1.0) * 0.35;
					result.rim_color[0] += static_cast<float>(rim_intensity);
					result.rim_color[1] += static_cast<float>(rim_intensity * 0.75);
					result.rim_color[2] += static_cast<float>(rim_intensity * 0.45);
				}
			}

			const auto crossing = Metrics::SubsidiarySourceField::segment_crosses_disk(seg_start, seg_end, source);
			if (crossing.has_value()) {
				const auto shaded = AccretionDiskModel::shade(source.disk, DiskSurfacePoint{
					.mass = source.mass, .spin = source.spin,
					.inner_radius = source.disk_inner_radius, .outer_radius = source.disk_outer_radius,
					.radius = crossing->radius, .azimuth = crossing->azimuth, .redshift = crossing->redshift,
					.time = time, .detail_scale = 1.0
				});
				result.disk_hit = true;
				result.color = shaded.radiance;
				result.opacity = shaded.opacity;
				return result;
			}
			if (Metrics::SubsidiarySourceField::segment_is_captured(seg_start, seg_end, source)) {
				result.absorbed = true;
				return result;
			}
		}
		return result;
	}

private:
	static void fill_bodies_only_sky(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool,
		const std::atomic<bool>* cancel_flag
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		if (width == 0 || height == 0) return;
		const RowWindow rows = resolve_row_window(params);
		const double aspect = static_cast<double>(width) / static_cast<double>(height);
		const auto proj_mode = static_cast<Observer::ProjectionMode>(params.projection_mode);
		const double fov_rad = params.field_of_view_rad;
		const double fwd_x = params.tetrad_e1[1], fwd_y = params.tetrad_e1[2], fwd_z = params.tetrad_e1[3];
		const double rgt_x = params.tetrad_e2[1], rgt_y = params.tetrad_e2[2], rgt_z = params.tetrad_e2[3];
		const double up_x  = params.tetrad_e3[1], up_y  = params.tetrad_e3[2], up_z  = params.tetrad_e3[3];

		auto render_slice = [&](size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const double v_raw = 1.0 - (static_cast<double>(y) + 0.5) / static_cast<double>(height) * 2.0;
				const double v_norm = (preserve_allsky && aspect > 2.0) ? (v_raw * (2.0 / aspect)) : v_raw;
				for (size_t x = 0; x < width; ++x) {
					const double u_base = (static_cast<double>(x) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
					const double u_norm = is_allsky
						? ((preserve_allsky && aspect < 2.0) ? (u_base * aspect * 0.5) : u_base)
						: (u_base * aspect);
					const auto n_local = Observer::CameraProjector<double>::compute_ray_direction(proj_mode, u_norm, v_norm, fov_rad);
					const double dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
					const double dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
					const double dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;
					const auto sky_rgb = compute_sky_radiance(dir_x, dir_y, dir_z, params);
					const auto mapped = apply_tonemapping({sky_rgb[0], sky_rgb[1], sky_rgb[2]}, params.tonemapping_mode, params.camera_exposure);
					const size_t idx = (y - rows.first) * width + x;
					if (idx < output_framebuffer.size()) {
						output_framebuffer[idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
					}
				}
			}
		};

		if (pool != nullptr) {
			pool->parallel_for(height, [&](size_t y_start, size_t y_end) noexcept { render_slice(y_start, y_end); });
		} else {
			const unsigned int num_threads = std::max(1u, std::thread::hardware_concurrency());
			std::vector<std::jthread> workers;
			workers.reserve(num_threads);
			const size_t rows_per_thread = (height + num_threads - 1) / num_threads;
			for (size_t t = 0; t < num_threads; ++t) {
				const size_t y_start = t * rows_per_thread;
				const size_t y_end = std::min(y_start + rows_per_thread, height);
				if (y_start < y_end) workers.emplace_back(render_slice, y_start, y_end);
			}
		}
	}

public:
	static void dispatch_fp64_scalar(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies = {},
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		std::span<const uint8_t> body_tile_mask = {},
		std::span<const uint32_t> tile_offsets = {},
		std::span<const uint32_t> tile_counts = {},
		std::span<const uint32_t> candidate_pool = {}
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const RowWindow rows = resolve_row_window(params);
		const size_t total_pixels = width * rows.count;

		double min_body_r = 1e30;
		double max_body_r = -1e30;
		for (const auto& b : bodies) {
			const double radius = std::max(b.radius, 1e-6);
			const double oblateness = std::clamp(b.oblateness_ratio, 0.1, 5.0);
			const double subsidiary_disk_extent = (b.preset_3d == 8U) ? (24.0 * std::max(b.mass, 1e-6)) : 0.0;
			const double bound_r = std::max(radius * std::max(1.0, oblateness), subsidiary_disk_extent) * 1.2;
			const double d = std::sqrt(b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2]);
			min_body_r = std::min(min_body_r, std::max(0.0, d - bound_r));
			max_body_r = std::max(max_body_r, d + bound_r);
		}

		if (output_framebuffer.size() < total_pixels || width == 0 || height == 0) {
			return;
		}

		const auto subsidiary_sources = collect_subsidiary_sources(bodies);
		const auto multi_source_data = build_multi_source_data(params, bodies);
		const bool dark_matter_present = DarkMatter::DarkMatterLensing::is_active(params.dark_matter);

		const unsigned int num_threads = std::max(1u, std::thread::hardware_concurrency());
		std::vector<std::jthread> workers;
		workers.reserve(num_threads);

		const uint32_t metric_id = params.metric_type;
		const bool is_wormhole = (metric_id == 8);
		const bool is_warp = (metric_id == 9);
		const bool is_flat = (metric_id == 0) || (!is_wormhole && !is_warp && metric_id != 7 && metric_id != 10 && metric_id != 11 && metric_id != 12 && params.metric_mass <= 0.0);
		const bool has_accretion_disk = !is_flat && (metric_id == 1 || metric_id == 2 || metric_id == 3 || metric_id == 4 || metric_id == 5);
		const bool has_event_horizon = (!is_wormhole && !is_warp && !is_flat);

		const double m = is_flat ? 0.0 : std::max(params.metric_mass, 1e-4);
		const bool spin_metric = (metric_id == 2U || metric_id == 3U || metric_id == 5U);
		const bool charge_metric = (metric_id == 4U || metric_id == 5U);
		const double a_spin = spin_metric ? std::clamp(params.metric_spin, -0.999 * m, 0.999 * m) : 0.0;
		const double charge_sq = charge_metric ? (params.metric_charge * params.metric_charge) : 0.0;
		const double rs = 2.0 * m;
		const double rh = (std::abs(a_spin) > 1e-12 || charge_sq > 1e-18 * m * m) ? (m + std::sqrt(std::max(m * m - a_spin * a_spin - charge_sq, 0.0))) : rs;
		const double aspect = static_cast<double>(width) / static_cast<double>(height);

		const auto primary_disk = AccretionDiskModel::resolve_primary_profile(params);
		const double isco = (std::abs(a_spin) > 1e-12) ? kerr_isco_radius(m, a_spin) : (6.0 * m);
		const double disk_inner = isco * static_cast<double>(std::max(primary_disk.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(primary_disk.outer_radius_mass_units) * m, disk_inner * 1.05);

		const double fwd_x = params.tetrad_e1[1], fwd_y = params.tetrad_e1[2], fwd_z = params.tetrad_e1[3];
		const double rgt_x = params.tetrad_e2[1], rgt_y = params.tetrad_e2[2], rgt_z = params.tetrad_e2[3];
		const double up_x  = params.tetrad_e3[1], up_y  = params.tetrad_e3[2], up_z  = params.tetrad_e3[3];

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const double effective_space_skip_radius = has_accretion_disk
			? std::max(params.space_skip_radius_scale * m, disk_outer * 1.05)
			: std::max(params.space_skip_radius_scale * m, rh * 2.0);

		const bool use_exact_metric_path = requires_exact_metric_path(params) || !subsidiary_sources.empty();
		const bool lod_active = (params.render_flags & RenderFlags::USE_LOD_SYSTEM) != 0U && params.lod_distance_threshold > 0.0;
		const double r_obs_frame = std::max(params.observer_position[1], rh * 1.02);
		uint32_t effective_max_steps = (lod_active && r_obs_frame > params.lod_distance_threshold)
			? std::min(params.max_integration_steps, params.lod_reduced_steps)
			: params.max_integration_steps;
		if (use_exact_metric_path) {
			effective_max_steps = std::max(effective_max_steps / 2U, 256U);
		}
		if (!subsidiary_sources.empty()) {
			const uint32_t subsidiary_divisor = static_cast<uint32_t>(std::min<size_t>(subsidiary_sources.size() + 1, 8));
			effective_max_steps = std::max(effective_max_steps / subsidiary_divisor, 256U);
		}

		const double angular_pixel_size = params.field_of_view_rad / std::max(static_cast<double>(width), 1.0);
		const double bh_angular_diameter = (2.0 * rh) / r_obs_frame;
		const double turbulence_aa_factor = std::clamp(bh_angular_diameter / std::max(angular_pixel_size * 24.0, 1e-9), 0.0, 1.0);

		auto render_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (params.projection_mode == 3 || params.projection_mode == 7);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const double v_raw = 1.0 - (static_cast<double>(y) + 0.5) / static_cast<double>(height) * 2.0;
				const double v_norm = (preserve_allsky && aspect > 2.0) ? (v_raw * (2.0 / aspect)) : v_raw;
				for (size_t x = x_start; x < x_end; ++x) {
					const size_t pixel_idx = (y - rows.first) * width + x;
					if (pixel_idx >= output_framebuffer.size()) continue;
					if (!body_tile_mask.empty()) {
						const size_t mask_tiles_x = (width + 31) / 32;
						if (body_tile_mask[(y / 32) * mask_tiles_x + (x / 32)] == 0U) continue;
					}
					const double u_base = (static_cast<double>(x) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
					const double u_coord = is_allsky
						? ((preserve_allsky && aspect < 2.0) ? (u_base * aspect * 0.5) : u_base)
						: (u_base * aspect);
					const auto n_local = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
						static_cast<Observer::ProjectionMode>(params.projection_mode),
						u_coord, v_norm, params.field_of_view_rad
					), params.observer_boost);

					const double ray_dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
					const double ray_dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
					const double ray_dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;

					if (params.metric_type >= 10U && params.metric_type <= 16U && params.metric_type != 11U && params.metric_type != 12U && (params.render_flags & RenderFlags::BODIES_ONLY_MODE) == 0U) {
						output_framebuffer[pixel_idx] = trace_spherical_spacetime_dispatch(params, {ray_dir_x, ray_dir_y, ray_dir_z}, primary_disk, bodies);
						continue;
					}

					if (((params.metric_type >= 7U && params.metric_type <= 9U) || params.metric_type == 11U || params.metric_type == 12U) && (params.render_flags & RenderFlags::BODIES_ONLY_MODE) == 0U) {
						output_framebuffer[pixel_idx] = trace_extended_photon(params, {ray_dir_x, ray_dir_y, ray_dir_z}, bodies);
						continue;
					}

					bool has_deferred_body = false;
					GpuPixelOutput deferred_body_color{};
					double deferred_body_distance = 1e30;
					std::array<double, 3> deferred_ray_orig{0.0, 0.0, 0.0};

					std::span<const uint32_t> body_candidates{};
					if (!tile_offsets.empty() && !tile_counts.empty() && !candidate_pool.empty()) {
						const size_t mask_tiles_x = (width + 31) / 32;
						const size_t tile_idx = (y / 32) * mask_tiles_x + (x / 32);
						if (tile_idx < tile_counts.size() && tile_counts[tile_idx] > 0) {
							const size_t pool_begin = tile_offsets[tile_idx];
							const size_t pool_count = tile_counts[tile_idx];
							if (tile_idx < tile_offsets.size() && pool_begin + pool_count <= candidate_pool.size()) {
								body_candidates = std::span<const uint32_t>(candidate_pool.data() + pool_begin, pool_count);
							}
						}
					}

					const bool bodies_only_mode_active = (params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U;
					const bool bodies_need_curved_path = (has_event_horizon || !subsidiary_sources.empty() || dark_matter_present)
						&& !bodies_only_mode_active
						&& ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U)
						&& !bodies.empty();

					if (((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty() && !bodies_need_curved_path) {
						const std::array<double, 3> ray_orig{
							params.observer_position[1] * std::sin(params.observer_position[2]) * std::cos(params.observer_position[3]),
							params.observer_position[1] * std::sin(params.observer_position[2]) * std::sin(params.observer_position[3]),
							params.observer_position[1] * std::cos(params.observer_position[2])
						};
						const std::array<double, 3> ray_direction{static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z)};
						const auto body_hit = evaluate_3d_bodies(ray_orig, ray_direction, bodies, params, body_candidates);
						if (body_hit.hit && (!has_event_horizon || !ray_occluded_by_horizon(ray_orig, ray_direction, rh, body_hit.t_hit))) {
							output_framebuffer[pixel_idx] = body_hit.color;
							continue;
						}
						if (bodies_only_mode_active || (!has_event_horizon && subsidiary_sources.empty() && !dark_matter_present)) {
							const auto& sky_dir_ref = body_hit.dir_refracted ? body_hit.refracted_dir : ray_direction;
							const auto sky_rgb = compute_sky_radiance(sky_dir_ref[0], sky_dir_ref[1], sky_dir_ref[2], params);
							const double r_l = static_cast<double>(body_hit.atmosphere_limb[0]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[0]);
							const double g_l = static_cast<double>(body_hit.atmosphere_limb[1]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[1]);
							const double b_l = static_cast<double>(body_hit.atmosphere_limb[2]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[2]);
							const auto mapped = apply_tonemapping({r_l, g_l, b_l}, params.tonemapping_mode, params.camera_exposure);
							output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
							continue;
						}
					} else if (bodies_only_mode_active) {
						const auto sky_rgb = compute_sky_radiance(static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z), params);
						const auto mapped = apply_tonemapping({sky_rgb[0], sky_rgb[1], sky_rgb[2]}, params.tonemapping_mode, params.camera_exposure);
						output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
						continue;
					}

					const double r_obs = std::max(static_cast<double>(params.observer_position[1]), rh * 1.02);
					const double theta_obs = std::clamp(params.observer_position[2], 0.001, std::numbers::pi_v<double> - 0.001);
					const double phi_obs = params.observer_position[3];

					const double sin_to = std::sin(theta_obs);
					const double cos_to = std::cos(theta_obs);
					const double sin_po = std::sin(phi_obs);
					const double cos_po = std::cos(phi_obs);

					const double er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
					const double eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
					const double eph_x = -sin_po, eph_y = cos_po, eph_z = 0.0;

					const double n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
					const double n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
					const double n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

					if (use_exact_metric_path) {
						output_framebuffer[pixel_idx] = trace_exact_photon_dispatch(
							params.metric_type, m, a_spin, params.metric_charge,
							n_r, n_th, n_ph,
							r_obs, theta_obs, phi_obs,
							rs, params.escape_radius, effective_max_steps,
							has_accretion_disk, turbulence_aa_factor, primary_disk, params,
							bodies_need_curved_path ? bodies : std::span<const GpuBodyData>{}, body_candidates,
							&multi_source_data
						);
						continue;
					}

					const double factor_obs = std::max(1.0 - rs / r_obs, 1e-6);
					const double sqrt_factor_obs = std::sqrt(factor_obs);

					const double p_r_init = -n_r;
					const double p_theta_init = -n_th / (r_obs * sqrt_factor_obs);
					const double p_phi_init = -n_ph / (r_obs * sin_to * sqrt_factor_obs);

					double ray_r = r_obs;
					double ray_theta = theta_obs;
					double ray_phi = phi_obs;

					double ray_pr = p_r_init;
					double ray_ptheta = p_theta_init;
					double ray_pphi = p_phi_init;

					const double E_cons = 1.0;
					const double Lz_cons = p_phi_init * (r_obs * r_obs * sin_to * sin_to);

					const double carter_eta_estimate = (r_obs * r_obs * ray_ptheta) * (r_obs * r_obs * ray_ptheta) + Lz_cons * Lz_cons * (cos_to * cos_to) / std::max(sin_to * sin_to, 1e-12);
					const auto carter_phase = Optics::CarterPhaseClassifier<double>::classify(m, 0.0, r_obs, rh, disk_outer, Lz_cons, carter_eta_estimate, ray_pr < 0.0);
					if (carter_phase.phase == Optics::GeodesicPhaseClass::CertainAbsorption) {
						output_framebuffer[pixel_idx] = GpuPixelOutput{
							.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 1.0f,
							.redshift = 0.0f, .affine_parameter = 0.0f,
							.status_flags = PixelFlags::HORIZON_ABSORBED, .iterations_used = 0
						};
						continue;
					}
					const bool force_ray_space_skip = (carter_phase.phase == Optics::GeodesicPhaseClass::CertainEscape) && !dark_matter_present;
					const double effective_space_skip_radius_for_ray = force_ray_space_skip
						? std::min(effective_space_skip_radius, carter_phase.outer_turning_point * 1.05)
						: effective_space_skip_radius;

					double accumulated_r = 0.0;
					double accumulated_g = 0.0;
					double accumulated_b = 0.0;
					double throughput = 1.0;
					double redshift_rec = 1.0;
					double body_visible_throughput = 1.0;

					uint32_t status = 0;
					uint32_t iters = 0;

					for (uint32_t step = 0; step < effective_max_steps && throughput > 0.01; ++step) {
						iters = step + 1;

						const double delta_kerr = ray_r * ray_r - 2.0 * m * ray_r + a_spin * a_spin + charge_sq;
						if (has_event_horizon && (ray_r <= rh * 1.0001 || delta_kerr <= 0.0)) {
							status = PixelFlags::HORIZON_ABSORBED;
							throughput = 0.0;
							break;
						}

						if (ray_r >= params.escape_radius) {
							status = PixelFlags::CELESTIAL_HIT;
							break;
						}

						if ((space_skip_enabled || force_ray_space_skip) && ray_r > effective_space_skip_radius_for_ray && subsidiary_sources.empty() && !dark_matter_present) {
							const auto skip_origin = spherical_to_cartesian(ray_r, ray_theta, ray_phi);
							if (attempt_analytic_space_skip(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, effective_space_skip_radius_for_ray, params.escape_radius, m)) {
								if (bodies_need_curved_path) {
									const auto skip_hit = evaluate_3d_body_segment(skip_origin, spherical_to_cartesian(ray_r, ray_theta, ray_phi), bodies, params, body_candidates);
									if (skip_hit.hit) {
										accumulated_r += throughput * static_cast<double>(skip_hit.color.r);
										accumulated_g += throughput * static_cast<double>(skip_hit.color.g);
										accumulated_b += throughput * static_cast<double>(skip_hit.color.b);
										status |= PixelFlags::BODY_SURFACE_HIT;
										throughput = 0.0;
										break;
									}
								}
								continue;
							}
						}

						const double r_scale = std::max(ray_r - rh, 0.02 * m);
						const double smooth_dt = params.step_size_factor * std::sqrt(ray_r * r_scale);
						const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((ray_r - 20.0 * rh) / (80.0 * rh), 0.0, 1.0);
						double subsidiary_horizon_guard = 1.0;
						if (!subsidiary_sources.empty()) {
							const auto ray_cartesian_pos = spherical_to_cartesian(ray_r, ray_theta, ray_phi);
							double nearest_horizon_ratio = 1e30;
							for (const auto& subsidiary_source : subsidiary_sources) {
								nearest_horizon_ratio = std::min(nearest_horizon_ratio, subsidiary_source.horizon_ratio(ray_cartesian_pos));
							}
							subsidiary_horizon_guard = std::clamp(nearest_horizon_ratio / 8.0, 0.03, 1.0);
						}
						double dt_magnitude = std::clamp(smooth_dt * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale) * subsidiary_horizon_guard;
						if (dark_matter_present) {
							dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, spherical_to_cartesian(ray_r, ray_theta, ray_phi)));
						}
						const double dt = -dt_magnitude;

						const double prev_r = ray_r;
						const double prev_theta = ray_theta;
						const double prev_phi = ray_phi;

						Core::SphericalNullState<double> photon_state{ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi};
						Core::step_schwarzschild_null_rk4<double>(photon_state, dt, rs);
						ray_r = photon_state.r;
						ray_theta = photon_state.theta;
						ray_phi = photon_state.phi;
						ray_pr = photon_state.dr;
						ray_ptheta = photon_state.dtheta;
						ray_pphi = photon_state.dphi;

						if (dark_matter_present) {
							const auto dark_matter_from = spherical_to_cartesian(prev_r, prev_theta, prev_phi);
							apply_dark_matter_spherical_kick(params, dark_matter_from, ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, dt);
							accumulate_dark_matter_emission(params, dark_matter_from, spherical_to_cartesian(ray_r, ray_theta, ray_phi), accumulated_r, accumulated_g, accumulated_b, throughput);
						}

						if (bodies_need_curved_path && !subsidiary_sources.empty()) {
							apply_subsidiary_deflection_step(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, dt, subsidiary_sources);
						}

						if (ray_theta < 0.0) {
							ray_theta = -ray_theta;
							ray_phi += std::numbers::pi_v<double>;
							ray_ptheta = -ray_ptheta;
						} else if (ray_theta > std::numbers::pi_v<double>) {
							ray_theta = 2.0 * std::numbers::pi_v<double> - ray_theta;
							ray_phi += std::numbers::pi_v<double>;
							ray_ptheta = -ray_ptheta;
						}

						const bool inside_body_shell = (ray_r >= min_body_r && ray_r <= max_body_r);
						if (bodies_need_curved_path && (inside_body_shell || !subsidiary_sources.empty())) {
							const double seg_x0 = prev_r * std::sin(prev_theta) * std::cos(prev_phi);
							const double seg_y0 = prev_r * std::sin(prev_theta) * std::sin(prev_phi);
							const double seg_z0 = prev_r * std::cos(prev_theta);
							const double seg_x1 = ray_r * std::sin(ray_theta) * std::cos(ray_phi);
							const double seg_y1 = ray_r * std::sin(ray_theta) * std::sin(ray_phi);
							const double seg_z1 = ray_r * std::cos(ray_theta);
							const double seg_dx = seg_x1 - seg_x0;
							const double seg_dy = seg_y1 - seg_y0;
							const double seg_dz = seg_z1 - seg_z0;
							const double seg_len = std::sqrt(seg_dx * seg_dx + seg_dy * seg_dy + seg_dz * seg_dz);
							if (seg_len > 1e-12) {
								const auto subsidiary_hit = evaluate_subsidiary_spacetime_sources({seg_x0, seg_y0, seg_z0}, {seg_x1, seg_y1, seg_z1}, subsidiary_sources, params.time);
								if (subsidiary_hit.absorbed) {
									throughput = 0.0;
									status |= PixelFlags::HORIZON_ABSORBED;
									break;
								}
								accumulated_r += throughput * static_cast<double>(subsidiary_hit.rim_color[0]);
								accumulated_g += throughput * static_cast<double>(subsidiary_hit.rim_color[1]);
								accumulated_b += throughput * static_cast<double>(subsidiary_hit.rim_color[2]);
								if (subsidiary_hit.disk_hit) {
									accumulated_r += throughput * static_cast<double>(subsidiary_hit.color[0]);
									accumulated_g += throughput * static_cast<double>(subsidiary_hit.color[1]);
									accumulated_b += throughput * static_cast<double>(subsidiary_hit.color[2]);
									status |= PixelFlags::ACCRETION_DISK_HIT;
									throughput *= (1.0 - subsidiary_hit.opacity);
								}
								const std::array<double, 3> seg_orig{seg_x0, seg_y0, seg_z0};
								const std::array<double, 3> seg_dir{seg_dx / seg_len, seg_dy / seg_len, seg_dz / seg_len};
								const auto seg_hit = evaluate_3d_bodies(seg_orig, seg_dir, bodies, params, body_candidates);
								if (seg_hit.atmosphere_limb[3] < 0.9999f) {
									accumulated_r += throughput * static_cast<double>(seg_hit.atmosphere_limb[0]);
									accumulated_g += throughput * static_cast<double>(seg_hit.atmosphere_limb[1]);
									accumulated_b += throughput * static_cast<double>(seg_hit.atmosphere_limb[2]);
									throughput *= static_cast<double>(seg_hit.atmosphere_limb[3]);
								}
								if (seg_hit.dir_refracted && (!seg_hit.hit || seg_hit.t_hit > seg_len + 1e-6)) {
									const auto curr_v = spherical_state_to_cartesian_velocity(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi);
									const double v_speed = std::sqrt(curr_v[0] * curr_v[0] + curr_v[1] * curr_v[1] + curr_v[2] * curr_v[2]);
									if (v_speed > 1e-12) {
										const std::array<double, 3> bent_v{seg_hit.refracted_dir[0] * v_speed, seg_hit.refracted_dir[1] * v_speed, seg_hit.refracted_dir[2] * v_speed};
										cartesian_velocity_to_spherical_state(ray_r, ray_theta, ray_phi, bent_v, ray_pr, ray_ptheta, ray_pphi);
									}
								}
								if (seg_hit.hit && seg_hit.t_hit <= seg_len + 1e-6) {
									accumulated_r += throughput * static_cast<double>(seg_hit.color.r);
									accumulated_g += throughput * static_cast<double>(seg_hit.color.g);
									accumulated_b += throughput * static_cast<double>(seg_hit.color.b);
									status |= PixelFlags::BODY_SURFACE_HIT;
									throughput = 0.0;
									break;
								}
							}
						}

						const double mid_plane = std::numbers::pi_v<double> * 0.5;
						if (has_accretion_disk && primary_disk.enabled > 0.5f && uses_fishbone_moncrief_disk(params)) {
							accumulate_fishbone_moncrief_segment(
								params, primary_disk, m, 0.0, disk_inner, disk_outer,
								spherical_to_cartesian(prev_r, prev_theta, prev_phi), spherical_to_cartesian(ray_r, ray_theta, ray_phi),
								Lz_cons / std::max(std::abs(E_cons), 1e-12),
								accumulated_r, accumulated_g, accumulated_b, throughput, redshift_rec, status
							);
						}
						accumulate_jet_segment(params, spherical_to_cartesian(prev_r, prev_theta, prev_phi), spherical_to_cartesian(ray_r, ray_theta, ray_phi), accumulated_r, accumulated_g, accumulated_b, throughput, status);
						if (has_accretion_disk && !uses_fishbone_moncrief_disk(params) && (prev_theta - mid_plane) * (ray_theta - mid_plane) <= 0.0) {
							const double d_th_span = std::abs(ray_theta - prev_theta);
							const double s_cross = (d_th_span > 1e-12) ? std::clamp(std::abs(prev_theta - mid_plane) / d_th_span, 0.0, 1.0) : 0.5;
							const double r_cross = prev_r + s_cross * (ray_r - prev_r);
							const double phi_cross = prev_phi + s_cross * (ray_phi - prev_phi);

							if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
								status |= PixelFlags::ACCRETION_DISK_HIT;

								const double l_over_e = Lz_cons / std::max(std::abs(E_cons), 1e-12);
								if (uses_novikov_thorne_disk(params)) {
									const double nt_redshift = AccretionDiskModel::redshift_at(m, 0.0, r_cross, l_over_e);
									redshift_rec = nt_redshift;
									accumulate_novikov_thorne_crossing(params, primary_disk, DiskSurfacePoint{
										.mass = m, .spin = 0.0, .inner_radius = disk_inner, .outer_radius = disk_outer,
										.radius = r_cross, .azimuth = phi_cross, .redshift = nt_redshift,
										.time = params.time, .detail_scale = turbulence_aa_factor
									}, accumulated_r, accumulated_g, accumulated_b, throughput);
									continue;
								}
								const double g_doppler = AccretionDiskModel::redshift_at(m, 0.0, r_cross, l_over_e);
								redshift_rec = g_doppler;

								const auto shaded = AccretionDiskModel::shade(primary_disk, DiskSurfacePoint{
									.mass = m, .spin = 0.0, .inner_radius = disk_inner, .outer_radius = disk_outer,
									.radius = r_cross, .azimuth = phi_cross, .redshift = g_doppler,
									.time = params.time, .detail_scale = turbulence_aa_factor
								});
								const auto& disk_rgb = shaded.radiance;
								const double alpha_opacity = shaded.opacity;

								bool skip_this_crossing = false;
								if (has_deferred_body) {
									const double cross_x = r_cross * std::cos(phi_cross);
									const double cross_y = r_cross * std::sin(phi_cross);
									const double dx_c = cross_x - deferred_ray_orig[0];
									const double dy_c = cross_y - deferred_ray_orig[1];
									const double cross_dist = std::sqrt(dx_c * dx_c + dy_c * dy_c);
									if (deferred_body_distance <= cross_dist) {
										skip_this_crossing = true;
									} else {
										body_visible_throughput *= (1.0 - alpha_opacity);
									}
								}

								if (!skip_this_crossing) {
									accumulated_r += throughput * static_cast<double>(disk_rgb[0]);
									accumulated_g += throughput * static_cast<double>(disk_rgb[1]);
									accumulated_b += throughput * static_cast<double>(disk_rgb[2]);
									throughput *= (1.0 - alpha_opacity);
								}
							}
						}
					}

					if (has_event_horizon && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && ray_r < 3.0 * rs) {
						throughput = 0.0;
					}

					if (status & PixelFlags::CELESTIAL_HIT || throughput > 0.01) {
						const auto exit_direction = schwarzschild_travel_direction(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, rs);
						bool exit_body_hit = false;
						std::array<double, 3> sky_exit_dir = exit_direction;
						if (bodies_need_curved_path) {
							const auto exit_origin = spherical_to_cartesian(ray_r, ray_theta, ray_phi);
							const auto exit_hit = evaluate_3d_bodies(exit_origin, exit_direction, bodies, params, body_candidates);
							if (exit_hit.atmosphere_limb[3] < 0.9999f) {
								accumulated_r += throughput * static_cast<double>(exit_hit.atmosphere_limb[0]);
								accumulated_g += throughput * static_cast<double>(exit_hit.atmosphere_limb[1]);
								accumulated_b += throughput * static_cast<double>(exit_hit.atmosphere_limb[2]);
								throughput *= static_cast<double>(exit_hit.atmosphere_limb[3]);
							}
							if (exit_hit.dir_refracted) {
								sky_exit_dir = exit_hit.refracted_dir;
							}
							if (exit_hit.hit) {
								accumulated_r += throughput * static_cast<double>(exit_hit.color.r);
								accumulated_g += throughput * static_cast<double>(exit_hit.color.g);
								accumulated_b += throughput * static_cast<double>(exit_hit.color.b);
								status |= PixelFlags::BODY_SURFACE_HIT;
								exit_body_hit = true;
							}
						}
						const std::array<float, 3> sky_rgb = exit_body_hit
							? std::array<float, 3>{0.0f, 0.0f, 0.0f}
							: compute_sky_radiance(sky_exit_dir[0], sky_exit_dir[1], sky_exit_dir[2], params);
						accumulated_r += throughput * static_cast<double>(sky_rgb[0]);
						accumulated_g += throughput * static_cast<double>(sky_rgb[1]);
						accumulated_b += throughput * static_cast<double>(sky_rgb[2]);
					}

					if (has_deferred_body && body_visible_throughput > 0.01) {
						const double blend = std::clamp(body_visible_throughput, 0.0, 1.0);
						accumulated_r = accumulated_r * (1.0 - blend) + static_cast<double>(deferred_body_color.r) * blend;
						accumulated_g = accumulated_g * (1.0 - blend) + static_cast<double>(deferred_body_color.g) * blend;
						accumulated_b = accumulated_b * (1.0 - blend) + static_cast<double>(deferred_body_color.b) * blend;
						status |= PixelFlags::BODY_SURFACE_HIT;
					}

					const auto mapped_srgb = apply_tonemapping(
						{accumulated_r, accumulated_g, accumulated_b},
						params.tonemapping_mode,
						params.camera_exposure
					);

					output_framebuffer[pixel_idx] = GpuPixelOutput{
						.r = mapped_srgb[0],
						.g = mapped_srgb[1],
						.b = mapped_srgb[2],
						.a = 1.0f,
						.redshift = static_cast<float>(redshift_rec),
						.affine_parameter = static_cast<float>(iters * 0.05),
						.status_flags = status,
						.iterations_used = iters
					};
				}
			}
		};

		auto render_slice = [&](size_t y_start, size_t y_end) noexcept {
			render_rect(0, width, y_start, y_end);
		};

		auto render_tile_range = [&](size_t t_start, size_t t_end) noexcept {
			constexpr size_t TILE = 32;
			const size_t tiles_x = (width + TILE - 1) / TILE;
			for (size_t t = t_start; t < t_end; ++t) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				const size_t tx = (t % tiles_x) * TILE;
				const size_t ty = (t / tiles_x) * TILE;
				render_rect(tx, std::min(tx + TILE, width), ty, std::min(ty + TILE, height));
			}
		};

		const bool use_tiling = (params.render_flags & RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
		constexpr size_t TILE_DIM = 32;
		const size_t total_tiles = ((width + TILE_DIM - 1) / TILE_DIM) * ((height + TILE_DIM - 1) / TILE_DIM);

		if (pool != nullptr && !(params.render_flags & RenderFlags::USE_PER_FRAME_THREADS)) {
			if (use_tiling) {
				pool->parallel_for(total_tiles, [&](size_t t_start, size_t t_end) noexcept {
					render_tile_range(t_start, t_end);
				});
			} else {
				pool->parallel_for(height, [&](size_t y_start, size_t y_end) noexcept {
					render_slice(y_start, y_end);
				});
			}
		} else {
			if (use_tiling) {
				const size_t tiles_per_thread = (total_tiles + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t t_start = t * tiles_per_thread;
					const size_t t_end = std::min(t_start + tiles_per_thread, total_tiles);
					if (t_start < t_end) {
						workers.emplace_back(render_tile_range, t_start, t_end);
					}
				}
			} else {
				const size_t rows_per_thread = (height + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t y_start = t * rows_per_thread;
					const size_t y_end = std::min(y_start + rows_per_thread, height);
					if (y_start < y_end) {
						workers.emplace_back(render_slice, y_start, y_end);
					}
				}
			}
		}
	}

	static void dispatch_fp64_simd(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr,
		std::span<const uint8_t> skip_tile_mask = {}
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const RowWindow rows = resolve_row_window(params);
		const size_t total_pixels = width * rows.count;

		if (output_framebuffer.size() < total_pixels || width == 0 || height == 0) {
			return;
		}

		if ((params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U) {
			fill_bodies_only_sky(params, output_framebuffer, pool, cancel_flag);
			return;
		}

		const uint32_t metric_id = params.metric_type;
		const bool is_wormhole = (metric_id == 8);
		const bool is_warp = (metric_id == 9);
		const bool is_flat = (metric_id == 0) || (!is_wormhole && !is_warp && metric_id != 7 && metric_id != 10 && metric_id != 11 && metric_id != 12 && params.metric_mass <= 0.0);
		const bool has_accretion_disk = !is_flat && (metric_id == 1 || metric_id == 2 || metric_id == 3 || metric_id == 4 || metric_id == 5);
		const bool has_event_horizon = (!is_wormhole && !is_warp && !is_flat);

		const double m = is_flat ? 0.0 : std::max(params.metric_mass, 1e-4);
		const bool spin_metric = (metric_id == 2U || metric_id == 3U || metric_id == 5U);
		const bool charge_metric = (metric_id == 4U || metric_id == 5U);
		const double a_spin = spin_metric ? std::clamp(params.metric_spin, -0.999 * m, 0.999 * m) : 0.0;
		const double charge_sq = charge_metric ? (params.metric_charge * params.metric_charge) : 0.0;
		const double rs = 2.0 * m;
		const double rh = (std::abs(a_spin) > 1e-12 || charge_sq > 1e-18 * m * m) ? (m + std::sqrt(std::max(m * m - a_spin * a_spin - charge_sq, 0.0))) : rs;
		const double aspect = static_cast<double>(width) / static_cast<double>(height);

		const auto primary_disk = AccretionDiskModel::resolve_primary_profile(params);
		const double isco = (std::abs(a_spin) > 1e-12) ? kerr_isco_radius(m, a_spin) : (6.0 * m);
		const double disk_inner = isco * static_cast<double>(std::max(primary_disk.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(primary_disk.outer_radius_mass_units) * m, disk_inner * 1.05);

		const double fwd_x = params.tetrad_e1[1], fwd_y = params.tetrad_e1[2], fwd_z = params.tetrad_e1[3];
		const double rgt_x = params.tetrad_e2[1], rgt_y = params.tetrad_e2[2], rgt_z = params.tetrad_e2[3];
		const double up_x  = params.tetrad_e3[1], up_y  = params.tetrad_e3[2], up_z  = params.tetrad_e3[3];

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const double effective_space_skip_radius = has_accretion_disk
			? std::max(params.space_skip_radius_scale * m, disk_outer * 1.05)
			: std::max(params.space_skip_radius_scale * m, rh * 2.0);

		const bool lod_active_simd = (params.render_flags & RenderFlags::USE_LOD_SYSTEM) != 0U && params.lod_distance_threshold > 0.0;
		const double r_obs_pre = std::max(params.observer_position[1], rh * 1.02);
		const uint32_t effective_max_steps_simd = (lod_active_simd && r_obs_pre > params.lod_distance_threshold)
			? std::min(params.max_integration_steps, params.lod_reduced_steps)
			: params.max_integration_steps;

		const double r_obs = std::max(params.observer_position[1], rh * 1.02);
		const double theta_obs = std::clamp(params.observer_position[2], 0.001, std::numbers::pi_v<double> - 0.001);
		const double phi_obs = params.observer_position[3];

		const double angular_pixel_size_simd = params.field_of_view_rad / std::max(static_cast<double>(width), 1.0);
		const double bh_angular_diameter_simd = (2.0 * rh) / r_obs;
		const double turbulence_aa_factor_simd = std::clamp(bh_angular_diameter_simd / std::max(angular_pixel_size_simd * 24.0, 1e-9), 0.0, 1.0);

		const double sin_to = std::sin(theta_obs);
		const double cos_to = std::cos(theta_obs);
		const double sin_po = std::sin(phi_obs);
		const double cos_po = std::cos(phi_obs);

		const double er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
		const double eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
		const double eph_x = -sin_po, eph_y = cos_po, eph_z = 0.0;

		const double factor_obs = std::max(1.0 - rs / r_obs, 1e-6);
		const double sqrt_factor_obs = std::sqrt(factor_obs);

		const auto proj_mode = static_cast<Observer::ProjectionMode>(params.projection_mode);
		const double fov_rad = params.field_of_view_rad;

		auto render_simd_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const double v_raw = 1.0 - (static_cast<double>(y) + 0.5) / static_cast<double>(height) * 2.0;
				const double v_norm = (preserve_allsky && aspect > 2.0) ? (v_raw * (2.0 / aspect)) : v_raw;

				for (size_t x = x_start; x < x_end; x += 4) {
					Core::GeodesicBundle4d bundle;
					const size_t lanes = std::min(size_t{4}, x_end - x);

					std::array<double, 4> accum_r{0.0, 0.0, 0.0, 0.0};
					std::array<double, 4> accum_g{0.0, 0.0, 0.0, 0.0};
					std::array<double, 4> accum_b{0.0, 0.0, 0.0, 0.0};
					std::array<double, 4> throughput{1.0, 1.0, 1.0, 1.0};
					std::array<double, 4> redshift_rec{1.0, 1.0, 1.0, 1.0};
					std::array<uint32_t, 4> status{0, 0, 0, 0};
					std::array<uint32_t, 4> iters{0, 0, 0, 0};

					for (size_t l = 0; l < 4; ++l) {
						if (l < lanes) {
							const size_t cur_x = x + l;
							const double u_base = (static_cast<double>(cur_x) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
							const double u_norm = is_allsky
								? ((preserve_allsky && aspect < 2.0) ? (u_base * aspect * 0.5) : u_base)
								: (u_base * aspect);

							const auto n_local = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
								proj_mode, u_norm, v_norm, fov_rad
							), params.observer_boost);

							const double ray_dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
							const double ray_dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
							const double ray_dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;

							const double n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
							const double n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
							const double n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

							bundle.x0[l] = 0.0;
							bundle.x1[l] = r_obs;
							bundle.x2[l] = theta_obs;
							bundle.x3[l] = phi_obs;

							bundle.p0[l] = 1.0 / factor_obs;
							bundle.p1[l] = -n_r;
							bundle.p2[l] = -n_th / (r_obs * sqrt_factor_obs);
							bundle.p3[l] = -n_ph / (r_obs * sin_to * sqrt_factor_obs);

							const double lane_lz = bundle.p3[l] * (r_obs * r_obs * sin_to * sin_to);
							const double lane_eta = (r_obs * r_obs * bundle.p2[l]) * (r_obs * r_obs * bundle.p2[l]) + lane_lz * lane_lz * (cos_to * cos_to) / std::max(sin_to * sin_to, 1e-12);
							const auto lane_phase = Optics::CarterPhaseClassifier<double>::classify(m, 0.0, r_obs, rh, disk_outer, lane_lz, lane_eta, bundle.p1[l] < 0.0);
							if (lane_phase.phase == Optics::GeodesicPhaseClass::CertainAbsorption) {
								status[l] = PixelFlags::HORIZON_ABSORBED;
								throughput[l] = 0.0;
								bundle.active_mask[l] = false;
							} else {
								bundle.active_mask[l] = true;
							}
						} else {
							bundle.x0[l] = 0.0;
							bundle.x1[l] = r_obs;
							bundle.x2[l] = theta_obs;
							bundle.x3[l] = phi_obs;
							bundle.p0[l] = 1.0;
							bundle.p1[l] = 0.0;
							bundle.p2[l] = 0.0;
							bundle.p3[l] = 0.0;
							bundle.active_mask[l] = false;
						}
					}

					const uint32_t step_limit = effective_max_steps_simd;
					for (uint32_t step = 0; step < step_limit && bundle.active_mask.any(); ++step) {
						for (size_t l = 0; l < lanes; ++l) {
							if (bundle.active_mask[l]) {
								iters[l] = step + 1;
								const double delta_k = bundle.x1[l] * bundle.x1[l] - 2.0 * m * bundle.x1[l] + a_spin * a_spin + charge_sq;
								if (has_event_horizon && (bundle.x1[l] <= rh * 1.0001 || delta_k <= 0.0)) {
									status[l] |= PixelFlags::HORIZON_ABSORBED;
									throughput[l] = 0.0;
									bundle.active_mask[l] = false;
								} else if (bundle.x1[l] >= params.escape_radius) {
									status[l] |= PixelFlags::CELESTIAL_HIT;
									bundle.active_mask[l] = false;
								}
							}
						}

						if (!bundle.active_mask.any()) break;

						if (space_skip_enabled) {
							for (size_t l = 0; l < lanes; ++l) {
								if (bundle.active_mask[l] && bundle.x1[l] > effective_space_skip_radius) {
									static_cast<void>(attempt_analytic_space_skip(bundle.x1[l], bundle.x2[l], bundle.x3[l], bundle.p1[l], bundle.p2[l], bundle.p3[l], effective_space_skip_radius, params.escape_radius, m));
								}
							}
						}

						for (size_t l = 0; l < 4; ++l) {
							if (bundle.active_mask[l]) {
								const double r_scale = std::max(bundle.x1[l] - rh, 0.02 * m);
								const double smooth_dt = params.step_size_factor * std::sqrt(bundle.x1[l] * r_scale);
								const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((bundle.x1[l] - 20.0 * rh) / (80.0 * rh), 0.0, 1.0);
								bundle.step_size[l] = -std::clamp(smooth_dt * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale);
							} else {
								bundle.step_size[l] = -0.01;
							}
						}

						std::array<double, 4> prev_r{bundle.x1[0], bundle.x1[1], bundle.x1[2], bundle.x1[3]};
						std::array<double, 4> prev_th{bundle.x2[0], bundle.x2[1], bundle.x2[2], bundle.x2[3]};
						std::array<double, 4> prev_phi{bundle.x3[0], bundle.x3[1], bundle.x3[2], bundle.x3[3]};

						bundle.step_schwarzschild_null(m, params.escape_radius, 1.0, 1.0);

						for (size_t l = 0; l < lanes; ++l) {
							if (bundle.horizon_mask[l]) {
								status[l] |= PixelFlags::HORIZON_ABSORBED;
								throughput[l] = 0.0;
							}
							if (bundle.celestial_mask[l]) {
								status[l] |= PixelFlags::CELESTIAL_HIT;
							}
						}

						const double mid_plane = std::numbers::pi_v<double> * 0.5;
						for (size_t l = 0; l < lanes; ++l) {
							if (has_accretion_disk && throughput[l] > 0.01 && ((prev_th[l] - mid_plane) * (bundle.x2[l] - mid_plane) <= 0.0)) {
								const double d_th_span = std::abs(bundle.x2[l] - prev_th[l]);
								const double s_cross = (d_th_span > 1e-12) ? std::clamp(std::abs(prev_th[l] - mid_plane) / d_th_span, 0.0, 1.0) : 0.5;
								const double r_cross = prev_r[l] + s_cross * (bundle.x1[l] - prev_r[l]);
								const double phi_cross = prev_phi[l] + s_cross * (bundle.x3[l] - prev_phi[l]);

								if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
									status[l] |= PixelFlags::ACCRETION_DISK_HIT;

									const double sin_cross = std::sin(bundle.x2[l]);
									const double l_over_e = bundle.p3[l] * (bundle.x1[l] * bundle.x1[l] * std::max(sin_cross * sin_cross, 1e-6));
									const double g_doppler = AccretionDiskModel::redshift_at(m, 0.0, r_cross, l_over_e);
									redshift_rec[l] = g_doppler;

									const auto shaded = AccretionDiskModel::shade(primary_disk, DiskSurfacePoint{
										.mass = m, .spin = 0.0, .inner_radius = disk_inner, .outer_radius = disk_outer,
										.radius = r_cross, .azimuth = phi_cross, .redshift = g_doppler,
										.time = params.time, .detail_scale = turbulence_aa_factor_simd
									});
									const auto& disk_rgb = shaded.radiance;
									const double alpha_opacity = shaded.opacity;

									accum_r[l] += throughput[l] * static_cast<double>(disk_rgb[0]);
									accum_g[l] += throughput[l] * static_cast<double>(disk_rgb[1]);
									accum_b[l] += throughput[l] * static_cast<double>(disk_rgb[2]);
									throughput[l] *= (1.0 - alpha_opacity);
								}
							}
						}
					}

					for (size_t l = 0; l < lanes; ++l) {
						if (has_event_horizon && (status[l] & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && bundle.x1[l] < 3.0 * rs) {
							throughput[l] = 0.0;
						}
						if (status[l] & PixelFlags::CELESTIAL_HIT || throughput[l] > 0.01) {
							const auto exit_direction = schwarzschild_travel_direction(bundle.x1[l], bundle.x2[l], bundle.x3[l], bundle.p1[l], bundle.p2[l], bundle.p3[l], rs);
							const double dir_x = exit_direction[0];
							const double dir_y = exit_direction[1];
							const double dir_z = exit_direction[2];

							const auto sky_rgb = compute_sky_radiance(dir_x, dir_y, dir_z, params);
							accum_r[l] += throughput[l] * static_cast<double>(sky_rgb[0]);
							accum_g[l] += throughput[l] * static_cast<double>(sky_rgb[1]);
							accum_b[l] += throughput[l] * static_cast<double>(sky_rgb[2]);
						}

						const auto mapped_srgb = apply_tonemapping(
							{accum_r[l], accum_g[l], accum_b[l]},
							params.tonemapping_mode,
							params.camera_exposure
						);

						const size_t out_idx = (y - rows.first) * width + (x + l);
						if (out_idx < output_framebuffer.size()) {
							output_framebuffer[out_idx] = GpuPixelOutput{
								.r = mapped_srgb[0],
								.g = mapped_srgb[1],
								.b = mapped_srgb[2],
								.a = 1.0f,
								.redshift = static_cast<float>(redshift_rec[l]),
								.affine_parameter = static_cast<float>(iters[l] * 0.05),
								.status_flags = status[l],
								.iterations_used = iters[l]
							};
						}
					}
				}
			}
		};

		const bool adaptive_prepass_enabled = (params.render_flags & RenderFlags::ADAPTIVE_TILE_PREPASS) != 0U;

		auto compute_tile_ray_direction = [&](size_t px, size_t py) noexcept -> std::array<double, 3> {
			const double v_norm = 1.0 - (static_cast<double>(py) + 0.5) / static_cast<double>(height) * 2.0;
			const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
			const double u_norm = is_allsky
				? (((static_cast<double>(px) + 0.5) / static_cast<double>(width)) * 2.0 - 1.0)
				: (((static_cast<double>(px) + 0.5) / static_cast<double>(width) * 2.0 - 1.0) * aspect);
			const auto n_local = Observer::CameraProjector<double>::compute_ray_direction(proj_mode, u_norm, v_norm, fov_rad);
			return {
				n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x,
				n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y,
				n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z
			};
		};

		auto tile_is_pure_far_field_sky = [&](size_t x0, size_t x1, size_t y0, size_t y1) noexcept -> bool {
			if (!adaptive_prepass_enabled || has_accretion_disk || r_obs < 160.0 * rh) {
				return false;
			}
			const size_t mid_x = (x0 + x1) / 2;
			const size_t mid_y = (y0 + y1) / 2;
			const std::array<std::pair<size_t, size_t>, 5> sample_pts{{{x0, y0}, {x1 - 1, y0}, {x0, y1 - 1}, {x1 - 1, y1 - 1}, {mid_x, mid_y}}};
			for (const auto& pt : sample_pts) {
				const auto dir = compute_tile_ray_direction(pt.first, pt.second);
				const double radial_component = dir[0] * er_x + dir[1] * er_y + dir[2] * er_z;
				const double lateral_a = dir[0] * eth_x + dir[1] * eth_y + dir[2] * eth_z;
				const double lateral_b = dir[0] * eph_x + dir[1] * eph_y + dir[2] * eph_z;
				const double impact_parameter = r_obs * std::sqrt(std::max(lateral_a * lateral_a + lateral_b * lateral_b, 1e-30));
				if (radial_component > -0.05 || impact_parameter < 150.0 * rh) {
					return false;
				}
			}
			return true;
		};

		auto fill_tile_with_analytic_sky = [&](size_t x0, size_t x1, size_t y0, size_t y1) noexcept {
			const double obs_x = r_obs * sin_to * cos_po;
			const double obs_y = r_obs * sin_to * sin_po;
			const double obs_z = r_obs * cos_to;
			for (size_t y = y0; y < y1; ++y) {
				if (y < rows.first || y >= rows.last) continue;
				for (size_t x = x0; x < x1; ++x) {
					const size_t idx = (y - rows.first) * width + x;
					if (idx >= output_framebuffer.size()) continue;
					const auto dir = compute_tile_ray_direction(x, y);
					std::array<double, 3> deflected_dir = dir;
					if (m > 1e-6) {
						const double proj = obs_x * dir[0] + obs_y * dir[1] + obs_z * dir[2];
						const double bx = obs_x - proj * dir[0];
						const double by = obs_y - proj * dir[1];
						const double bz = obs_z - proj * dir[2];
						const double b_sq = bx * bx + by * by + bz * bz;
						if (b_sq > 1e-12) {
							const double b_len = std::sqrt(b_sq);
							const double alpha = (4.0 * m / b_len) * (1.0 + (15.0 * std::numbers::pi / 16.0) * (m / b_len));
							const double cos_a = std::cos(alpha);
							const double sin_a = std::sin(alpha);
							const double inv_b = 1.0 / b_len;
							const double b_hat_x = bx * inv_b;
							const double b_hat_y = by * inv_b;
							const double b_hat_z = bz * inv_b;
							deflected_dir[0] = dir[0] * cos_a - b_hat_x * sin_a;
							deflected_dir[1] = dir[1] * cos_a - b_hat_y * sin_a;
							deflected_dir[2] = dir[2] * cos_a - b_hat_z * sin_a;
							const double norm = std::sqrt(deflected_dir[0] * deflected_dir[0] + deflected_dir[1] * deflected_dir[1] + deflected_dir[2] * deflected_dir[2]);
							if (norm > 1e-12) {
								deflected_dir[0] /= norm;
								deflected_dir[1] /= norm;
								deflected_dir[2] /= norm;
							}
						}
					}
					const auto sky_rgb = compute_sky_radiance(deflected_dir[0], deflected_dir[1], deflected_dir[2], params);
					const auto mapped_srgb = apply_tonemapping({sky_rgb[0], sky_rgb[1], sky_rgb[2]}, params.tonemapping_mode, params.camera_exposure);
					output_framebuffer[idx] = GpuPixelOutput{
						.r = mapped_srgb[0],
						.g = mapped_srgb[1],
						.b = mapped_srgb[2],
						.a = 1.0f,
						.redshift = 1.0f,
						.affine_parameter = 0.0f,
						.status_flags = PixelFlags::CELESTIAL_HIT,
						.iterations_used = 1
					};
				}
			}
		};

		auto render_simd_slice = [&](size_t y_start, size_t y_end) noexcept {
			render_simd_rect(0, width, y_start, y_end);
		};

		auto render_simd_tile_range = [&](size_t t_start, size_t t_end) noexcept {
			constexpr size_t TILE = 32;
			const size_t tiles_x = (width + TILE - 1) / TILE;
			for (size_t t = t_start; t < t_end; ++t) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (!skip_tile_mask.empty() && t < skip_tile_mask.size() && skip_tile_mask[t] != 0U) {
					continue;
				}
				const size_t tx = (t % tiles_x) * TILE;
				const size_t ty = (t / tiles_x) * TILE;
				const size_t tile_x_end = std::min(tx + TILE, width);
				const size_t tile_y_end = std::min(ty + TILE, height);
				if (tile_is_pure_far_field_sky(tx, tile_x_end, ty, tile_y_end)) {
					const auto skip_t0 = std::chrono::steady_clock::now();
					fill_tile_with_analytic_sky(tx, tile_x_end, ty, tile_y_end);
					if (stage_stats != nullptr) {
						const auto skip_t1 = std::chrono::steady_clock::now();
						stage_stats->tile_prepass_skip_ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(skip_t1 - skip_t0).count(), std::memory_order_relaxed);
						stage_stats->tile_prepass_skip_count.fetch_add(1, std::memory_order_relaxed);
					}
					continue;
				}
				const auto trace_t0 = std::chrono::steady_clock::now();
				render_simd_rect(tx, tile_x_end, ty, tile_y_end);
				if (stage_stats != nullptr) {
					const auto trace_t1 = std::chrono::steady_clock::now();
					stage_stats->full_trace_ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(trace_t1 - trace_t0).count(), std::memory_order_relaxed);
					stage_stats->full_trace_tile_count.fetch_add(1, std::memory_order_relaxed);
				}
			}
		};

		const bool use_tiling = (params.render_flags & RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
		constexpr size_t TILE_DIM = 32;
		const size_t total_tiles = ((width + TILE_DIM - 1) / TILE_DIM) * ((height + TILE_DIM - 1) / TILE_DIM);

		if (pool != nullptr && !(params.render_flags & RenderFlags::USE_PER_FRAME_THREADS)) {
			if (use_tiling) {
				pool->parallel_for(total_tiles, [&](size_t t_start, size_t t_end) noexcept {
					render_simd_tile_range(t_start, t_end);
				});
			} else {
				pool->parallel_for(height, [&](size_t y_start, size_t y_end) noexcept {
					render_simd_slice(y_start, y_end);
				});
			}
		} else {
			const unsigned int num_threads = std::max(1u, std::thread::hardware_concurrency());
			std::vector<std::jthread> workers;
			workers.reserve(num_threads);
			if (use_tiling) {
				const size_t tiles_per_thread = (total_tiles + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t t_start = t * tiles_per_thread;
					const size_t t_end = std::min(t_start + tiles_per_thread, total_tiles);
					if (t_start < t_end) {
						workers.emplace_back(render_simd_tile_range, t_start, t_end);
					}
				}
			} else {
				const size_t rows_per_thread = (height + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t y_start = t * rows_per_thread;
					const size_t y_end = std::min(y_start + rows_per_thread, height);
					if (y_start < y_end) {
						workers.emplace_back(render_simd_slice, y_start, y_end);
					}
				}
			}
		}
	}

	static void dispatch_fp32_scalar(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies = {},
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		std::span<const uint8_t> body_tile_mask = {},
		std::span<const uint32_t> tile_offsets = {},
		std::span<const uint32_t> tile_counts = {},
		std::span<const uint32_t> candidate_pool = {}
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const RowWindow rows = resolve_row_window(params);
		const size_t total_pixels = width * rows.count;

		float min_body_r = 1e30f;
		float max_body_r = -1e30f;
		for (const auto& b : bodies) {
			const float radius = static_cast<float>(std::max(b.radius, 1e-6));
			const float oblateness = static_cast<float>(std::clamp(b.oblateness_ratio, 0.1, 5.0));
			const float bound_r = radius * std::max(1.0f, oblateness) * 1.2f;
			const float d = static_cast<float>(std::sqrt(b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2]));
			min_body_r = std::min(min_body_r, std::max(0.0f, d - bound_r));
			max_body_r = std::max(max_body_r, d + bound_r);
		}

		if (output_framebuffer.size() < total_pixels || width == 0 || height == 0) {
			return;
		}

		const unsigned int num_threads = std::max(1u, std::thread::hardware_concurrency());
		std::vector<std::jthread> workers;
		workers.reserve(num_threads);

		const uint32_t metric_id = params.metric_type;
		const bool is_wormhole = (metric_id == 8);
		const bool is_warp = (metric_id == 9);
		const bool is_flat = (metric_id == 0) || (!is_wormhole && !is_warp && metric_id != 7 && metric_id != 10 && metric_id != 11 && metric_id != 12 && params.metric_mass <= 0.0);
		const bool has_accretion_disk = !is_flat && (metric_id == 1 || metric_id == 2 || metric_id == 3 || metric_id == 4 || metric_id == 5);
		const bool has_event_horizon = (!is_wormhole && !is_warp && !is_flat);

		const float m = is_flat ? 0.0f : static_cast<float>(std::max(params.metric_mass, 1e-4));
		const bool spin_metric = (metric_id == 2U || metric_id == 3U || metric_id == 5U);
		const bool charge_metric = (metric_id == 4U || metric_id == 5U);
		const float a_spin = spin_metric ? static_cast<float>(std::clamp(params.metric_spin, -0.999 * static_cast<double>(m), 0.999 * static_cast<double>(m))) : 0.0f;
		const float charge_f = charge_metric ? static_cast<float>(params.metric_charge) : 0.0f;
		const float charge_sq = charge_f * charge_f;
		const float rs = 2.0f * m;
		const float rh = (std::abs(a_spin) > 1e-6f || charge_sq > 1e-12f * m * m) ? (m + std::sqrt(std::max(m * m - a_spin * a_spin - charge_sq, 0.0f))) : rs;
		const float aspect = static_cast<float>(width) / static_cast<float>(height);

		const float isco = (std::abs(a_spin) > 1e-6f) ? static_cast<float>(kerr_isco_radius(static_cast<double>(m), static_cast<double>(a_spin))) : (6.0f * m);
		const auto primary_disk = AccretionDiskModel::resolve_primary_profile(params);
		const float disk_inner = isco * std::max(primary_disk.inner_radius_scale, 1.0f);
		const float disk_outer = std::max(primary_disk.outer_radius_mass_units * m, disk_inner * 1.05f);

		const float fwd_x = static_cast<float>(params.tetrad_e1[1]), fwd_y = static_cast<float>(params.tetrad_e1[2]), fwd_z = static_cast<float>(params.tetrad_e1[3]);
		const float rgt_x = static_cast<float>(params.tetrad_e2[1]), rgt_y = static_cast<float>(params.tetrad_e2[2]), rgt_z = static_cast<float>(params.tetrad_e2[3]);
		const float up_x  = static_cast<float>(params.tetrad_e3[1]), up_y  = static_cast<float>(params.tetrad_e3[2]), up_z  = static_cast<float>(params.tetrad_e3[3]);

		const float pi_f = std::numbers::pi_v<float>;

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const float effective_space_skip_radius = has_accretion_disk
			? std::max(static_cast<float>(params.space_skip_radius_scale) * m, disk_outer * 1.05f)
			: std::max(static_cast<float>(params.space_skip_radius_scale) * m, rh * 2.0f);

		const bool use_exact_metric_path = requires_exact_metric_path(params);
		const bool lod_active = (params.render_flags & RenderFlags::USE_LOD_SYSTEM) != 0U && params.lod_distance_threshold > 0.0;
		const double r_obs_frame = std::max(params.observer_position[1], static_cast<double>(rh) * 1.02);
		const uint32_t effective_max_steps = (lod_active && r_obs_frame > params.lod_distance_threshold)
			? std::min(params.max_integration_steps, params.lod_reduced_steps)
			: params.max_integration_steps;

		const double angular_pixel_size_d = params.field_of_view_rad / std::max(static_cast<double>(width), 1.0);
		const double bh_angular_diameter_d = (2.0 * static_cast<double>(rh)) / r_obs_frame;
		const float turbulence_aa_factor = static_cast<float>(std::clamp(bh_angular_diameter_d / std::max(angular_pixel_size_d * 24.0, 1e-9), 0.0, 1.0));

		auto render_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (params.projection_mode == 3 || params.projection_mode == 7);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const float v_raw = 1.0f - (static_cast<float>(y) + 0.5f) / static_cast<float>(height) * 2.0f;
				const float v_norm = (preserve_allsky && aspect > 2.0f) ? (v_raw * (2.0f / aspect)) : v_raw;
				for (size_t x = x_start; x < x_end; ++x) {
					const size_t pixel_idx = (y - rows.first) * width + x;
					if (pixel_idx >= output_framebuffer.size()) continue;
					if (!body_tile_mask.empty()) {
						const size_t mask_tiles_x = (width + 31) / 32;
						if (body_tile_mask[(y / 32) * mask_tiles_x + (x / 32)] == 0U) continue;
					}
					const float u_base = (static_cast<float>(x) + 0.5f) / static_cast<float>(width) * 2.0f - 1.0f;
					const float u_coord = is_allsky
						? ((preserve_allsky && aspect < 2.0f) ? (u_base * aspect * 0.5f) : u_base)
						: (u_base * aspect);
					const auto n_local = Observer::CameraProjector<float>::compute_ray_direction(
						static_cast<Observer::ProjectionMode>(params.projection_mode),
						u_coord, v_norm, static_cast<float>(params.field_of_view_rad)
					);

					const float ray_dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
					const float ray_dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
					const float ray_dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;

					std::span<const uint32_t> body_candidates_f32{};
					if (!tile_offsets.empty() && !tile_counts.empty() && !candidate_pool.empty()) {
						const size_t mask_tiles_x = (width + 31) / 32;
						const size_t tile_idx = (y / 32) * mask_tiles_x + (x / 32);
						if (tile_idx < tile_counts.size() && tile_counts[tile_idx] > 0) {
							body_candidates_f32 = std::span<const uint32_t>(candidate_pool.data() + tile_offsets[tile_idx], tile_counts[tile_idx]);
						}
					}

					const bool bodies_only_mode_active_f32 = (params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U;
					const bool bodies_need_curved_path_f32 = has_event_horizon
						&& !bodies_only_mode_active_f32
						&& ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U)
						&& !bodies.empty();

					if (((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty() && !bodies_need_curved_path_f32) {
						const std::array<double, 3> ray_orig{
							params.observer_position[1] * std::sin(params.observer_position[2]) * std::cos(params.observer_position[3]),
							params.observer_position[1] * std::sin(params.observer_position[2]) * std::sin(params.observer_position[3]),
							params.observer_position[1] * std::cos(params.observer_position[2])
						};
						const std::array<double, 3> ray_direction{static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z)};
						const auto body_hit = evaluate_3d_bodies(ray_orig, ray_direction, bodies, params, body_candidates_f32);
						if (body_hit.hit && (!has_event_horizon || !ray_occluded_by_horizon(ray_orig, ray_direction, static_cast<double>(rh), body_hit.t_hit))) {
							output_framebuffer[pixel_idx] = body_hit.color;
							continue;
						}
						if (bodies_only_mode_active_f32) {
							const auto& sky_dir_ref = body_hit.dir_refracted ? body_hit.refracted_dir : ray_direction;
							const auto sky_rgb = compute_sky_radiance(sky_dir_ref[0], sky_dir_ref[1], sky_dir_ref[2], params);
							const double r_l = static_cast<double>(body_hit.atmosphere_limb[0]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[0]);
							const double g_l = static_cast<double>(body_hit.atmosphere_limb[1]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[1]);
							const double b_l = static_cast<double>(body_hit.atmosphere_limb[2]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[2]);
							const auto mapped = apply_tonemapping({r_l, g_l, b_l}, params.tonemapping_mode, params.camera_exposure);
							output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
							continue;
						}
					} else if (bodies_only_mode_active_f32) {
						const auto sky_rgb = compute_sky_radiance(static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z), params);
						const auto mapped = apply_tonemapping({sky_rgb[0], sky_rgb[1], sky_rgb[2]}, params.tonemapping_mode, params.camera_exposure);
						output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
						continue;
					}

					const float r_obs = std::max(static_cast<float>(params.observer_position[1]), rh * 1.02f);
					const float theta_obs = std::clamp(static_cast<float>(params.observer_position[2]), 0.001f, pi_f - 0.001f);
					const float phi_obs = static_cast<float>(params.observer_position[3]);

					const float sin_to = std::sin(theta_obs);
					const float cos_to = std::cos(theta_obs);
					const float sin_po = std::sin(phi_obs);
					const float cos_po = std::cos(phi_obs);

					const float er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
					const float eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
					const float eph_x = -sin_po, eph_y = cos_po, eph_z = 0.0f;

					const float n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
					const float n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
					const float n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

					if (use_exact_metric_path) {
						output_framebuffer[pixel_idx] = trace_exact_photon_dispatch(
							params.metric_type, static_cast<double>(m), static_cast<double>(a_spin), params.metric_charge,
							static_cast<double>(n_r), static_cast<double>(n_th), static_cast<double>(n_ph),
							static_cast<double>(r_obs), static_cast<double>(theta_obs), static_cast<double>(phi_obs),
							static_cast<double>(rs), params.escape_radius, effective_max_steps,
							has_accretion_disk, static_cast<double>(turbulence_aa_factor), primary_disk, params
						);
						continue;
					}

					const float factor_obs = std::max(1.0f - rs / r_obs, 1e-4f);
					const float sqrt_factor_obs = std::sqrt(factor_obs);

					const float p_r_init = -n_r;
					const float p_theta_init = -n_th / (r_obs * sqrt_factor_obs);
					const float p_phi_init = -n_ph / (r_obs * sin_to * sqrt_factor_obs);

					float ray_r = r_obs;
					float ray_theta = theta_obs;
					float ray_phi = phi_obs;

					float ray_pr = p_r_init;
					float ray_ptheta = p_theta_init;
					float ray_pphi = p_phi_init;

					const float E_cons = 1.0f;
					const float Lz_cons = p_phi_init * (r_obs * r_obs * sin_to * sin_to);

					float accumulated_r = 0.0f;
					float accumulated_g = 0.0f;
					float accumulated_b = 0.0f;
					float throughput = 1.0f;
					float redshift_rec = 1.0f;

					uint32_t status = 0;
					uint32_t iters = 0;

					for (uint32_t step = 0; step < effective_max_steps && throughput > 0.01f; ++step) {
						iters = step + 1;

						const float delta_kerr_f = ray_r * ray_r - 2.0f * m * ray_r + a_spin * a_spin + charge_sq;
						if (has_event_horizon && (ray_r <= rh * 1.0001f || delta_kerr_f <= 0.0f)) {
							status = PixelFlags::HORIZON_ABSORBED;
							throughput = 0.0f;
							break;
						}

						if (ray_r >= static_cast<float>(params.escape_radius)) {
							status = PixelFlags::CELESTIAL_HIT;
							break;
						}

						if (space_skip_enabled && ray_r > effective_space_skip_radius) {
							const std::array<double, 3> skip_origin_f32{
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::cos(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::sin(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::cos(static_cast<double>(ray_theta))
							};
							if (attempt_analytic_space_skip(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, effective_space_skip_radius, static_cast<float>(params.escape_radius), m)) {
								if (bodies_need_curved_path_f32) {
									const std::array<double, 3> skip_end_f32{
										static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::cos(static_cast<double>(ray_phi)),
										static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::sin(static_cast<double>(ray_phi)),
										static_cast<double>(ray_r) * std::cos(static_cast<double>(ray_theta))
									};
									const auto skip_hit_f32 = evaluate_3d_body_segment(skip_origin_f32, skip_end_f32, bodies, params, body_candidates_f32);
									if (skip_hit_f32.hit) {
										accumulated_r += throughput * skip_hit_f32.color.r;
										accumulated_g += throughput * skip_hit_f32.color.g;
										accumulated_b += throughput * skip_hit_f32.color.b;
										status |= PixelFlags::BODY_SURFACE_HIT;
										throughput = 0.0f;
										break;
									}
								}
								continue;
							}
						}

						const float r_scale = std::max(ray_r - rh, 0.02f * m);
						const float smooth_dt = static_cast<float>(params.step_size_factor) * std::sqrt(ray_r * r_scale);
						const float dt = -std::clamp(smooth_dt, static_cast<float>(params.min_step_size), static_cast<float>(params.max_step_size));

						const float prev_r = ray_r;
						const float prev_theta = ray_theta;
						const float prev_phi = ray_phi;
						const std::array<double, 3> segment_from_f32{
							static_cast<double>(prev_r) * std::sin(static_cast<double>(prev_theta)) * std::cos(static_cast<double>(prev_phi)),
							static_cast<double>(prev_r) * std::sin(static_cast<double>(prev_theta)) * std::sin(static_cast<double>(prev_phi)),
							static_cast<double>(prev_r) * std::cos(static_cast<double>(prev_theta))
						};

						Core::SphericalNullState<float> photon_state{ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi};
						Core::step_schwarzschild_null_rk4<float>(photon_state, dt, rs);
						ray_r = photon_state.r;
						ray_theta = photon_state.theta;
						ray_phi = photon_state.phi;
						ray_pr = photon_state.dr;
						ray_ptheta = photon_state.dtheta;
						ray_pphi = photon_state.dphi;

						bool body_segment_hit_f32 = false;
						Render::GpuPixelOutput body_segment_color_f32{};
						const bool inside_body_shell_f32 = (ray_r >= min_body_r && ray_r <= max_body_r);
						if (bodies_need_curved_path_f32 && inside_body_shell_f32) {
							const std::array<double, 3> segment_to_f32{
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::cos(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::sin(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::cos(static_cast<double>(ray_theta))
							};
							const auto seg_hit_f32 = evaluate_3d_body_segment(segment_from_f32, segment_to_f32, bodies, params, body_candidates_f32);
							if (seg_hit_f32.hit) {
								body_segment_hit_f32 = true;
								body_segment_color_f32 = seg_hit_f32.color;
							}
						}

						const float mid_plane = pi_f * 0.5f;
						if (has_accretion_disk && (prev_theta - mid_plane) * (ray_theta - mid_plane) <= 0.0f) {
							const float d_th_span = std::abs(ray_theta - prev_theta);
							const float s_cross = (d_th_span > 1e-6f) ? std::clamp(std::abs(prev_theta - mid_plane) / d_th_span, 0.0f, 1.0f) : 0.5f;
							const float r_cross = prev_r + s_cross * (ray_r - prev_r);
							const float phi_cross = prev_phi + s_cross * (ray_phi - prev_phi);

							if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
								status |= PixelFlags::ACCRETION_DISK_HIT;

								const double l_over_e = static_cast<double>(Lz_cons) / std::max(std::abs(static_cast<double>(E_cons)), 1e-12);
								const double g_doppler = AccretionDiskModel::redshift_at(static_cast<double>(m), 0.0, static_cast<double>(r_cross), l_over_e);
								redshift_rec = static_cast<float>(g_doppler);

								const auto shaded = AccretionDiskModel::shade(primary_disk, DiskSurfacePoint{
									.mass = static_cast<double>(m), .spin = 0.0, .inner_radius = static_cast<double>(disk_inner), .outer_radius = static_cast<double>(disk_outer),
									.radius = static_cast<double>(r_cross), .azimuth = static_cast<double>(phi_cross), .redshift = g_doppler,
									.time = params.time, .detail_scale = static_cast<double>(turbulence_aa_factor)
								});
								const auto& disk_rgb = shaded.radiance;
								const float alpha_opacity = static_cast<float>(shaded.opacity);

								accumulated_r += throughput * disk_rgb[0];
								accumulated_g += throughput * disk_rgb[1];
								accumulated_b += throughput * disk_rgb[2];
								throughput *= (1.0f - alpha_opacity);
							}
						}

						if (body_segment_hit_f32 && throughput > 0.01f) {
							accumulated_r += throughput * body_segment_color_f32.r;
							accumulated_g += throughput * body_segment_color_f32.g;
							accumulated_b += throughput * body_segment_color_f32.b;
							status |= PixelFlags::BODY_SURFACE_HIT;
							throughput = 0.0f;
							break;
						}
					}

					if (has_event_horizon && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && ray_r < 3.0f * rs) {
						throughput = 0.0f;
					}

					if (status & PixelFlags::CELESTIAL_HIT || throughput > 0.01f) {
						const auto exit_direction_f32 = schwarzschild_travel_direction(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, rs);

						bool exit_body_hit_f32 = false;
						if (bodies_need_curved_path_f32) {
							const std::array<double, 3> exit_origin_f32{
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::cos(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::sin(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::cos(static_cast<double>(ray_theta))
							};
							const std::array<double, 3> exit_dir_f32{
								static_cast<double>(exit_direction_f32[0]), static_cast<double>(exit_direction_f32[1]), static_cast<double>(exit_direction_f32[2])
							};
							const auto exit_hit_f32 = evaluate_3d_bodies(exit_origin_f32, exit_dir_f32, bodies, params, body_candidates_f32);
							if (exit_hit_f32.hit) {
								accumulated_r += throughput * exit_hit_f32.color.r;
								accumulated_g += throughput * exit_hit_f32.color.g;
								accumulated_b += throughput * exit_hit_f32.color.b;
								status |= PixelFlags::BODY_SURFACE_HIT;
								exit_body_hit_f32 = true;
							}
						}

						if (!exit_body_hit_f32) {
							const auto sky_rgb = compute_sky_radiance(
								static_cast<double>(exit_direction_f32[0]), static_cast<double>(exit_direction_f32[1]), static_cast<double>(exit_direction_f32[2]),
								params
							);
							accumulated_r += throughput * sky_rgb[0];
							accumulated_g += throughput * sky_rgb[1];
							accumulated_b += throughput * sky_rgb[2];
						}
					}

					const auto mapped_srgb = apply_tonemapping(
						{static_cast<double>(accumulated_r), static_cast<double>(accumulated_g), static_cast<double>(accumulated_b)},
						params.tonemapping_mode,
						params.camera_exposure
					);

					output_framebuffer[pixel_idx] = GpuPixelOutput{
						.r = mapped_srgb[0],
						.g = mapped_srgb[1],
						.b = mapped_srgb[2],
						.a = 1.0f,
						.redshift = redshift_rec,
						.affine_parameter = static_cast<float>(iters) * 0.05f,
						.status_flags = status,
						.iterations_used = iters
					};
				}
			}
		};

		auto render_slice = [&](size_t y_start, size_t y_end) noexcept {
			render_rect(0, width, y_start, y_end);
		};

		auto render_tile_range = [&](size_t t_start, size_t t_end) noexcept {
			constexpr size_t TILE = 32;
			const size_t tiles_x = (width + TILE - 1) / TILE;
			for (size_t t = t_start; t < t_end; ++t) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				const size_t tx = (t % tiles_x) * TILE;
				const size_t ty = (t / tiles_x) * TILE;
				render_rect(tx, std::min(tx + TILE, width), ty, std::min(ty + TILE, height));
			}
		};

		const bool use_tiling = (params.render_flags & RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
		constexpr size_t TILE_DIM = 32;
		const size_t total_tiles = ((width + TILE_DIM - 1) / TILE_DIM) * ((height + TILE_DIM - 1) / TILE_DIM);

		if (pool != nullptr && !(params.render_flags & RenderFlags::USE_PER_FRAME_THREADS)) {
			if (use_tiling) {
				pool->parallel_for(total_tiles, [&](size_t t_start, size_t t_end) noexcept {
					render_tile_range(t_start, t_end);
				});
			} else {
				pool->parallel_for(height, [&](size_t y_start, size_t y_end) noexcept {
					render_slice(y_start, y_end);
				});
			}
		} else {
			if (use_tiling) {
				const size_t tiles_per_thread = (total_tiles + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t t_start = t * tiles_per_thread;
					const size_t t_end = std::min(t_start + tiles_per_thread, total_tiles);
					if (t_start < t_end) {
						workers.emplace_back(render_tile_range, t_start, t_end);
					}
				}
			} else {
				const size_t rows_per_thread = (height + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t y_start = t * rows_per_thread;
					const size_t y_end = std::min(y_start + rows_per_thread, height);
					if (y_start < y_end) {
						workers.emplace_back(render_slice, y_start, y_end);
					}
				}
			}
		}
	}

	static void dispatch_fp32_simd(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		std::span<const uint8_t> skip_tile_mask = {}
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const RowWindow rows = resolve_row_window(params);
		const size_t total_pixels = width * rows.count;

		if (output_framebuffer.size() < total_pixels || width == 0 || height == 0) {
			return;
		}

		if ((params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U) {
			fill_bodies_only_sky(params, output_framebuffer, pool, cancel_flag);
			return;
		}

		const uint32_t metric_id = params.metric_type;
		const bool is_wormhole = (metric_id == 8);
		const bool is_warp = (metric_id == 9);
		const bool is_flat = (metric_id == 0) || (!is_wormhole && !is_warp && metric_id != 7 && metric_id != 10 && metric_id != 11 && metric_id != 12 && params.metric_mass <= 0.0);
		const bool has_accretion_disk = !is_flat && (metric_id == 1 || metric_id == 2 || metric_id == 3 || metric_id == 4 || metric_id == 5);
		const bool has_event_horizon = (!is_wormhole && !is_warp && !is_flat);

		const float m = is_flat ? 0.0f : static_cast<float>(std::max(params.metric_mass, 1e-4));
		const bool spin_metric = (metric_id == 2U || metric_id == 3U || metric_id == 5U);
		const bool charge_metric = (metric_id == 4U || metric_id == 5U);
		const float a_spin = spin_metric ? static_cast<float>(std::clamp(params.metric_spin, -0.999 * static_cast<double>(m), 0.999 * static_cast<double>(m))) : 0.0f;
		const float charge_f = charge_metric ? static_cast<float>(params.metric_charge) : 0.0f;
		const float charge_sq = charge_f * charge_f;
		const float rs = 2.0f * m;
		const float rh = (std::abs(a_spin) > 1e-6f || charge_sq > 1e-12f * m * m) ? (m + std::sqrt(std::max(m * m - a_spin * a_spin - charge_sq, 0.0f))) : rs;
		const float aspect = static_cast<float>(width) / static_cast<float>(height);

		const float isco = (std::abs(a_spin) > 1e-6f) ? static_cast<float>(kerr_isco_radius(static_cast<double>(m), static_cast<double>(a_spin))) : (6.0f * m);
		const auto primary_disk = AccretionDiskModel::resolve_primary_profile(params);
		const float disk_inner = isco * std::max(primary_disk.inner_radius_scale, 1.0f);
		const float disk_outer = std::max(primary_disk.outer_radius_mass_units * m, disk_inner * 1.05f);

		const float fwd_x = static_cast<float>(params.tetrad_e1[1]), fwd_y = static_cast<float>(params.tetrad_e1[2]), fwd_z = static_cast<float>(params.tetrad_e1[3]);
		const float rgt_x = static_cast<float>(params.tetrad_e2[1]), rgt_y = static_cast<float>(params.tetrad_e2[2]), rgt_z = static_cast<float>(params.tetrad_e2[3]);
		const float up_x  = static_cast<float>(params.tetrad_e3[1]), up_y  = static_cast<float>(params.tetrad_e3[2]), up_z  = static_cast<float>(params.tetrad_e3[3]);

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const float effective_space_skip_radius = has_accretion_disk
			? std::max(static_cast<float>(params.space_skip_radius_scale) * m, disk_outer * 1.05f)
			: std::max(static_cast<float>(params.space_skip_radius_scale) * m, rh * 2.0f);

		const bool lod_active_simd = (params.render_flags & RenderFlags::USE_LOD_SYSTEM) != 0U && params.lod_distance_threshold > 0.0;
		const double r_obs_pre_f = std::max(params.observer_position[1], static_cast<double>(rh) * 1.02);
		const uint32_t effective_max_steps_simd = (lod_active_simd && r_obs_pre_f > params.lod_distance_threshold)
			? std::min(params.max_integration_steps, params.lod_reduced_steps)
			: params.max_integration_steps;

		const float r_obs = std::max(static_cast<float>(params.observer_position[1]), rh * 1.02f);
		const float theta_obs = std::clamp(static_cast<float>(params.observer_position[2]), 0.001f, std::numbers::pi_v<float> - 0.001f);
		const float phi_obs = static_cast<float>(params.observer_position[3]);

		const double angular_pixel_size_simd_f = params.field_of_view_rad / std::max(static_cast<double>(width), 1.0);
		const double bh_angular_diameter_simd_f = (2.0 * static_cast<double>(rh)) / static_cast<double>(r_obs);
		const float turbulence_aa_factor_simd_f = static_cast<float>(std::clamp(bh_angular_diameter_simd_f / std::max(angular_pixel_size_simd_f * 24.0, 1e-9), 0.0, 1.0));

		const float sin_to = std::sin(theta_obs);
		const float cos_to = std::cos(theta_obs);
		const float sin_po = std::sin(phi_obs);
		const float cos_po = std::cos(phi_obs);

		const float er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
		const float eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
		const float eph_x = -sin_po, eph_y = cos_po, eph_z = 0.0f;

		const float factor_obs = std::max(1.0f - rs / r_obs, 1e-4f);
		const float sqrt_factor_obs = std::sqrt(factor_obs);

		const auto proj_mode = static_cast<Observer::ProjectionMode>(params.projection_mode);
		const float fov_rad = static_cast<float>(params.field_of_view_rad);

		auto render_simd_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const float v_raw = 1.0f - (static_cast<float>(y) + 0.5f) / static_cast<float>(height) * 2.0f;
				const float v_norm = (preserve_allsky && aspect > 2.0f) ? (v_raw * (2.0f / aspect)) : v_raw;

				for (size_t x = x_start; x < x_end; x += 8) {
					Core::GeodesicBundle8f bundle;
					const size_t lanes = std::min(size_t{8}, x_end - x);

					std::array<float, 8> accum_r{};
					std::array<float, 8> accum_g{};
					std::array<float, 8> accum_b{};
					std::array<float, 8> throughput{};
					std::array<float, 8> redshift_rec{};
					throughput.fill(1.0f);
					redshift_rec.fill(1.0f);
					std::array<uint32_t, 8> status{};
					std::array<uint32_t, 8> iters{};

					for (size_t l = 0; l < 8; ++l) {
						if (l < lanes) {
							const size_t cur_x = x + l;
							const float u_base = (static_cast<float>(cur_x) + 0.5f) / static_cast<float>(width) * 2.0f - 1.0f;
							const float u_norm = is_allsky
								? ((preserve_allsky && aspect < 2.0f) ? (u_base * aspect * 0.5f) : u_base)
								: (u_base * aspect);

							const auto n_local = Observer::CameraProjector<float>::compute_ray_direction(
								proj_mode, u_norm, v_norm, fov_rad
							);

							const float ray_dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
							const float ray_dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
							const float ray_dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;

							const float n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
							const float n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
							const float n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

							bundle.x0[l] = 0.0f;
							bundle.x1[l] = r_obs;
							bundle.x2[l] = theta_obs;
							bundle.x3[l] = phi_obs;

							bundle.p0[l] = 1.0f / factor_obs;
							bundle.p1[l] = -n_r;
							bundle.p2[l] = -n_th / (r_obs * sqrt_factor_obs);
							bundle.p3[l] = -n_ph / (r_obs * sin_to * sqrt_factor_obs);
							bundle.active_mask[l] = true;
						} else {
							bundle.x0[l] = 0.0f;
							bundle.x1[l] = r_obs;
							bundle.x2[l] = theta_obs;
							bundle.x3[l] = phi_obs;
							bundle.p0[l] = 1.0f;
							bundle.p1[l] = 0.0f;
							bundle.p2[l] = 0.0f;
							bundle.p3[l] = 0.0f;
							bundle.active_mask[l] = false;
						}
					}

					const uint32_t step_limit = effective_max_steps_simd;
					for (uint32_t step = 0; step < step_limit && bundle.active_mask.any(); ++step) {
						for (size_t l = 0; l < lanes; ++l) {
							if (bundle.active_mask[l]) {
								iters[l] = step + 1;
								const float delta_k = bundle.x1[l] * bundle.x1[l] - 2.0f * m * bundle.x1[l] + a_spin * a_spin + charge_sq;
								if (has_event_horizon && (bundle.x1[l] <= rh * 1.0001f || delta_k <= 0.0f)) {
									status[l] |= PixelFlags::HORIZON_ABSORBED;
									throughput[l] = 0.0f;
									bundle.active_mask[l] = false;
								} else if (bundle.x1[l] >= static_cast<float>(params.escape_radius)) {
									status[l] |= PixelFlags::CELESTIAL_HIT;
									bundle.active_mask[l] = false;
								}
							}
						}

						if (!bundle.active_mask.any()) break;

						if (space_skip_enabled) {
							for (size_t l = 0; l < lanes; ++l) {
								if (bundle.active_mask[l] && bundle.x1[l] > effective_space_skip_radius) {
									static_cast<void>(attempt_analytic_space_skip(bundle.x1[l], bundle.x2[l], bundle.x3[l], bundle.p1[l], bundle.p2[l], bundle.p3[l], effective_space_skip_radius, static_cast<float>(params.escape_radius), m));
								}
							}
						}

						for (size_t l = 0; l < 8; ++l) {
							if (bundle.active_mask[l]) {
								const float r_scale = std::max(bundle.x1[l] - rh, 0.02f * m);
								const float smooth_dt = static_cast<float>(params.step_size_factor) * std::sqrt(bundle.x1[l] * r_scale);
								bundle.step_size[l] = -std::clamp(smooth_dt, static_cast<float>(params.min_step_size), static_cast<float>(params.max_step_size));
							} else {
								bundle.step_size[l] = -0.01f;
							}
						}

						std::array<float, 8> prev_r{bundle.x1[0], bundle.x1[1], bundle.x1[2], bundle.x1[3], bundle.x1[4], bundle.x1[5], bundle.x1[6], bundle.x1[7]};
						std::array<float, 8> prev_th{bundle.x2[0], bundle.x2[1], bundle.x2[2], bundle.x2[3], bundle.x2[4], bundle.x2[5], bundle.x2[6], bundle.x2[7]};
						std::array<float, 8> prev_phi{bundle.x3[0], bundle.x3[1], bundle.x3[2], bundle.x3[3], bundle.x3[4], bundle.x3[5], bundle.x3[6], bundle.x3[7]};

						bundle.step_schwarzschild_null(m, static_cast<float>(params.escape_radius), 1.0f, 1.0f);

						for (size_t l = 0; l < lanes; ++l) {
							if (bundle.horizon_mask[l]) {
								status[l] |= PixelFlags::HORIZON_ABSORBED;
								throughput[l] = 0.0f;
							}
							if (bundle.celestial_mask[l]) {
								status[l] |= PixelFlags::CELESTIAL_HIT;
							}
						}

						const float mid_plane = std::numbers::pi_v<float> * 0.5f;
						for (size_t l = 0; l < lanes; ++l) {
							if (has_accretion_disk && throughput[l] > 0.01f && ((prev_th[l] - mid_plane) * (bundle.x2[l] - mid_plane) <= 0.0f)) {
								const float d_th_span = std::abs(bundle.x2[l] - prev_th[l]);
								const float s_cross = (d_th_span > 1e-6f) ? std::clamp(std::abs(prev_th[l] - mid_plane) / d_th_span, 0.0f, 1.0f) : 0.5f;
								const float r_cross = prev_r[l] + s_cross * (bundle.x1[l] - prev_r[l]);
								const float phi_cross = prev_phi[l] + s_cross * (bundle.x3[l] - prev_phi[l]);

								if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
									status[l] |= PixelFlags::ACCRETION_DISK_HIT;

									const float sin_x_l = std::sin(bundle.x2[l]);
									const double l_over_e = static_cast<double>(bundle.p3[l] * (bundle.x1[l] * bundle.x1[l] * std::max(sin_x_l * sin_x_l, 1e-6f)));
									const double g_doppler = AccretionDiskModel::redshift_at(static_cast<double>(m), 0.0, static_cast<double>(r_cross), l_over_e);
									redshift_rec[l] = static_cast<float>(g_doppler);

									const auto shaded = AccretionDiskModel::shade(primary_disk, DiskSurfacePoint{
										.mass = static_cast<double>(m), .spin = 0.0, .inner_radius = static_cast<double>(disk_inner), .outer_radius = static_cast<double>(disk_outer),
										.radius = static_cast<double>(r_cross), .azimuth = static_cast<double>(phi_cross), .redshift = g_doppler,
										.time = params.time, .detail_scale = static_cast<double>(turbulence_aa_factor_simd_f)
									});
									const auto& disk_rgb = shaded.radiance;
									const float alpha_opacity = static_cast<float>(shaded.opacity);

									accum_r[l] += throughput[l] * disk_rgb[0];
									accum_g[l] += throughput[l] * disk_rgb[1];
									accum_b[l] += throughput[l] * disk_rgb[2];
									throughput[l] *= (1.0f - alpha_opacity);
								}
							}
						}
					}

					for (size_t l = 0; l < lanes; ++l) {
						if (has_event_horizon && (status[l] & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && bundle.x1[l] < 3.0f * rs) {
							throughput[l] = 0.0f;
						}
						if (status[l] & PixelFlags::CELESTIAL_HIT || throughput[l] > 0.01f) {
							const auto exit_direction = schwarzschild_travel_direction(bundle.x1[l], bundle.x2[l], bundle.x3[l], bundle.p1[l], bundle.p2[l], bundle.p3[l], rs);
							const float dir_x = exit_direction[0];
							const float dir_y = exit_direction[1];
							const float dir_z = exit_direction[2];

							const auto sky_rgb = compute_sky_radiance(static_cast<double>(dir_x), static_cast<double>(dir_y), static_cast<double>(dir_z), params);
							accum_r[l] += throughput[l] * sky_rgb[0];
							accum_g[l] += throughput[l] * sky_rgb[1];
							accum_b[l] += throughput[l] * sky_rgb[2];
						}

						const auto mapped_srgb = apply_tonemapping(
							{static_cast<double>(accum_r[l]), static_cast<double>(accum_g[l]), static_cast<double>(accum_b[l])},
							params.tonemapping_mode,
							params.camera_exposure
						);

						const size_t out_idx = (y - rows.first) * width + (x + l);
						if (out_idx < output_framebuffer.size()) {
							output_framebuffer[out_idx] = GpuPixelOutput{
								.r = mapped_srgb[0],
								.g = mapped_srgb[1],
								.b = mapped_srgb[2],
								.a = 1.0f,
								.redshift = redshift_rec[l],
								.affine_parameter = static_cast<float>(iters[l]) * 0.05f,
								.status_flags = status[l],
								.iterations_used = iters[l]
							};
						}
					}
				}
			}
		};

		auto render_simd_slice = [&](size_t y_start, size_t y_end) noexcept {
			render_simd_rect(0, width, y_start, y_end);
		};

		auto render_simd_tile_range = [&](size_t t_start, size_t t_end) noexcept {
			constexpr size_t TILE = 32;
			const size_t tiles_x = (width + TILE - 1) / TILE;
			for (size_t t = t_start; t < t_end; ++t) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (!skip_tile_mask.empty() && t < skip_tile_mask.size() && skip_tile_mask[t] != 0U) {
					continue;
				}
				const size_t tx = (t % tiles_x) * TILE;
				const size_t ty = (t / tiles_x) * TILE;
				render_simd_rect(tx, std::min(tx + TILE, width), ty, std::min(ty + TILE, height));
			}
		};

		const bool use_tiling = (params.render_flags & RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
		constexpr size_t TILE_DIM = 32;
		const size_t total_tiles = ((width + TILE_DIM - 1) / TILE_DIM) * ((height + TILE_DIM - 1) / TILE_DIM);

		if (pool != nullptr && !(params.render_flags & RenderFlags::USE_PER_FRAME_THREADS)) {
			if (use_tiling) {
				pool->parallel_for(total_tiles, [&](size_t t_start, size_t t_end) noexcept {
					render_simd_tile_range(t_start, t_end);
				});
			} else {
				pool->parallel_for(height, [&](size_t y_start, size_t y_end) noexcept {
					render_simd_slice(y_start, y_end);
				});
			}
		} else {
			const unsigned int num_threads = std::max(1u, std::thread::hardware_concurrency());
			std::vector<std::jthread> workers;
			workers.reserve(num_threads);
			if (use_tiling) {
				const size_t tiles_per_thread = (total_tiles + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t t_start = t * tiles_per_thread;
					const size_t t_end = std::min(t_start + tiles_per_thread, total_tiles);
					if (t_start < t_end) {
						workers.emplace_back(render_simd_tile_range, t_start, t_end);
					}
				}
			} else {
				const size_t rows_per_thread = (height + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t y_start = t * rows_per_thread;
					const size_t y_end = std::min(y_start + rows_per_thread, height);
					if (y_start < y_end) {
						workers.emplace_back(render_simd_slice, y_start, y_end);
					}
				}
			}
		}
	}

	static void dispatch_fp32(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		dispatch_fp32(params, output_framebuffer, std::span<const GpuBodyData>{}, pool, cancel_flag, stage_stats);
	}

	static void dispatch_fp32(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		static_cast<void>(stage_stats);
		Optics::EarthTextureLoader::instance().trim_when_idle(EarthTextureRequirements::gather(bodies).any());
		const bool requires_exact_kerr = requires_exact_metric_path(params);
		bool has_spacetime_sources = false;
		for (const auto& b : bodies) {
			if (b.preset_3d == 8U) {
				has_spacetime_sources = true;
				break;
			}
		}
		if (has_spacetime_sources || HydroDiskShader::requires_scalar_pipeline(params.hydro_disk) || params.jet.enabled > 0.5f || DarkMatter::DarkMatterLensing::is_active(params.dark_matter) || params.metric_type >= 7U) {
			dispatch_fp64(params, output_framebuffer, bodies, pool, cancel_flag, stage_stats);
			return;
		}
		if (requires_exact_kerr || (params.render_flags & RenderFlags::USE_SCALAR_PIPELINE)) {
			dispatch_fp32_scalar(params, output_framebuffer, bodies, pool, cancel_flag);
			return;
		}
		if (bodies.empty()) {
			dispatch_fp32_simd(params, output_framebuffer, pool, cancel_flag);
			return;
		}
		const auto cull = compute_body_screen_tiles(params, bodies);
		if (cull.marked_tile_count == 0) {
			dispatch_fp32_simd(params, output_framebuffer, pool, cancel_flag);
			return;
		}
		dispatch_fp32_simd(params, output_framebuffer, pool, cancel_flag, cull.tile_mask);
		if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
		dispatch_fp32_scalar(params, output_framebuffer, bodies, pool, cancel_flag, cull.tile_mask, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
	}

	static void dispatch_fp64(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		dispatch_fp64(params, output_framebuffer, std::span<const GpuBodyData>{}, pool, cancel_flag, stage_stats);
	}

	static void dispatch_fp64(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		Optics::EarthTextureLoader::instance().trim_when_idle(EarthTextureRequirements::gather(bodies).any());
		const bool requires_exact_kerr = requires_exact_metric_path(params);
		bool has_spacetime_sources = false;
		for (const auto& b : bodies) {
			if (b.preset_3d == 8U) {
				has_spacetime_sources = true;
				break;
			}
		}
		if (has_spacetime_sources || HydroDiskShader::requires_scalar_pipeline(params.hydro_disk) || params.jet.enabled > 0.5f || DarkMatter::DarkMatterLensing::is_active(params.dark_matter) || params.metric_type >= 7U) {
			dispatch_fp64_scalar(params, output_framebuffer, bodies, pool, cancel_flag);
			return;
		}
		if (requires_exact_kerr || Observer::has_observer_boost(params.observer_boost) || (params.render_flags & RenderFlags::USE_SCALAR_PIPELINE)) {
			dispatch_fp64_scalar(params, output_framebuffer, bodies, pool, cancel_flag);
			return;
		}
		if (bodies.empty()) {
			dispatch_fp64_simd(params, output_framebuffer, pool, cancel_flag, stage_stats);
			return;
		}
		const auto cull = compute_body_screen_tiles(params, bodies);
		if (stage_stats != nullptr) {
			stage_stats->body_tile_count.store(cull.marked_tile_count, std::memory_order_relaxed);
			stage_stats->total_tile_count.store(cull.total_tile_count, std::memory_order_relaxed);
		}
		if (cull.marked_tile_count == 0) {
			dispatch_fp64_simd(params, output_framebuffer, pool, cancel_flag, stage_stats);
			return;
		}
		dispatch_fp64_simd(params, output_framebuffer, pool, cancel_flag, stage_stats, cull.tile_mask);
		if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
		dispatch_fp64_scalar(params, output_framebuffer, bodies, pool, cancel_flag, cull.tile_mask, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
	}

	static void dispatch_ds_scalar(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies = {},
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		std::span<const uint8_t> body_tile_mask = {},
		std::span<const uint32_t> tile_offsets = {},
		std::span<const uint32_t> tile_counts = {},
		std::span<const uint32_t> candidate_pool = {}
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const RowWindow rows = resolve_row_window(params);
		const size_t total_pixels = width * rows.count;
		if (output_framebuffer.size() < total_pixels || width == 0 || height == 0) {
			return;
		}

		const auto subsidiary_sources = collect_subsidiary_sources(bodies);
		const bool dark_matter_present = DarkMatter::DarkMatterLensing::is_active(params.dark_matter);
		const bool heavy = HydroDiskShader::requires_scalar_pipeline(params.hydro_disk)
			|| params.jet.enabled > 0.5f
			|| dark_matter_present
			|| !subsidiary_sources.empty()
			|| params.metric_type >= 7U
			|| requires_exact_metric_path(params);
		if (heavy) {
			dispatch_fp64_scalar(params, output_framebuffer, bodies, pool, cancel_flag, body_tile_mask, tile_offsets, tile_counts, candidate_pool);
			return;
		}

		double min_body_r = 1e30;
		double max_body_r = -1e30;
		for (const auto& b : bodies) {
			const double radius = std::max(b.radius, 1e-6);
			const double oblateness = std::clamp(b.oblateness_ratio, 0.1, 5.0);
			const double bound_r = radius * std::max(1.0, oblateness) * 1.2;
			const double d = std::sqrt(b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2]);
			min_body_r = std::min(min_body_r, std::max(0.0, d - bound_r));
			max_body_r = std::max(max_body_r, d + bound_r);
		}

		const uint32_t metric_id = params.metric_type;
		const bool is_flat = (metric_id == 0) || (params.metric_mass <= 0.0);
		const bool has_accretion_disk = !is_flat && (metric_id == 1 || metric_id == 2 || metric_id == 3 || metric_id == 4 || metric_id == 5);
		const bool has_event_horizon = !is_flat;

		const DoubleSingle m = is_flat ? DoubleSingle(0.0f) : DoubleSingle(std::max(params.metric_mass, 1e-4));
		const DoubleSingle rs = m * 2.0f;
		const DoubleSingle rh = rs;
		const DoubleSingle aspect(static_cast<double>(width) / static_cast<double>(height));

		const auto primary_disk = AccretionDiskModel::resolve_primary_profile(params);
		const double isco = 6.0 * static_cast<double>(m);
		const double disk_inner = isco * static_cast<double>(std::max(primary_disk.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(primary_disk.outer_radius_mass_units) * static_cast<double>(m), disk_inner * 1.05);

		const DoubleSingle fwd_x(params.tetrad_e1[1]), fwd_y(params.tetrad_e1[2]), fwd_z(params.tetrad_e1[3]);
		const DoubleSingle rgt_x(params.tetrad_e2[1]), rgt_y(params.tetrad_e2[2]), rgt_z(params.tetrad_e2[3]);
		const DoubleSingle up_x(params.tetrad_e3[1]),  up_y(params.tetrad_e3[2]),  up_z(params.tetrad_e3[3]);

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const DoubleSingle effective_skip_radius(has_accretion_disk
			? std::max(params.space_skip_radius_scale * static_cast<double>(m), disk_outer * 1.05)
			: std::max(params.space_skip_radius_scale * static_cast<double>(m), static_cast<double>(rh) * 2.0));
		const DoubleSingle escape_r_ds(params.escape_radius);

		const bool lod_active = (params.render_flags & RenderFlags::USE_LOD_SYSTEM) != 0U && params.lod_distance_threshold > 0.0;
		const DoubleSingle r_obs_ds = ds_max(DoubleSingle(params.observer_position[1]), rh * 1.02f);
		const uint32_t effective_max_steps = (lod_active && static_cast<double>(r_obs_ds) > params.lod_distance_threshold)
			? std::min(params.max_integration_steps, params.lod_reduced_steps)
			: params.max_integration_steps;

		const double angular_pixel_size = params.field_of_view_rad / std::max(static_cast<double>(width), 1.0);
		const double bh_angular_diameter = (2.0 * static_cast<double>(rh)) / static_cast<double>(r_obs_ds);
		const double turbulence_aa_factor = std::clamp(bh_angular_diameter / std::max(angular_pixel_size * 24.0, 1e-9), 0.0, 1.0);

		const DoubleSingle pi_ds(std::numbers::pi_v<double>);
		const DoubleSingle half_pi_ds(std::numbers::pi_v<double> * 0.5);
		const DoubleSingle theta_obs_ds = ds_clamp(DoubleSingle(params.observer_position[2]), DoubleSingle(0.001f), pi_ds - DoubleSingle(0.001f));
		const DoubleSingle phi_obs_ds(params.observer_position[3]);
		const DoubleSingle sin_to = ds_sin(theta_obs_ds);
		const DoubleSingle cos_to = ds_cos(theta_obs_ds);
		const DoubleSingle sin_po = ds_sin(phi_obs_ds);
		const DoubleSingle cos_po = ds_cos(phi_obs_ds);
		const DoubleSingle er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
		const DoubleSingle eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
		const DoubleSingle eph_x = -sin_po, eph_y = cos_po, eph_z(0.0f);
		const DoubleSingle factor_obs = ds_max(DoubleSingle(1.0f) - rs / r_obs_ds, DoubleSingle(1e-6f));
		const DoubleSingle sqrt_factor_obs = ds_sqrt(factor_obs);

		const auto proj_mode = static_cast<Observer::ProjectionMode>(params.projection_mode);
		const DoubleSingle w_ds(static_cast<double>(width)), h_ds(static_cast<double>(height));

		auto render_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (params.projection_mode == 3 || params.projection_mode == 7);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const DoubleSingle v_raw = DoubleSingle(1.0f) - ((DoubleSingle(static_cast<double>(y)) + 0.5f) / h_ds) * 2.0f;
				const DoubleSingle v_norm = (preserve_allsky && static_cast<double>(aspect) > 2.0) ? (v_raw * (DoubleSingle(2.0f) / aspect)) : v_raw;

				for (size_t x = x_start; x < x_end; ++x) {
					const size_t pixel_idx = (y - rows.first) * width + x;
					if (pixel_idx >= output_framebuffer.size()) continue;
					if (!body_tile_mask.empty()) {
						const size_t mask_tiles_x = (width + 31) / 32;
						if (body_tile_mask[(y / 32) * mask_tiles_x + (x / 32)] == 0U) continue;
					}
					const DoubleSingle u_base = ((DoubleSingle(static_cast<double>(x)) + 0.5f) / w_ds) * 2.0f - 1.0f;
					const DoubleSingle u_coord = is_allsky
						? ((preserve_allsky && static_cast<double>(aspect) < 2.0) ? (u_base * aspect * 0.5f) : u_base)
						: (u_base * aspect);
					const auto n_local_d = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
						proj_mode, static_cast<double>(u_coord), static_cast<double>(v_norm), params.field_of_view_rad
					), params.observer_boost);
					const DoubleSingle nl0(n_local_d[0]), nl1(n_local_d[1]), nl2(n_local_d[2]);
					const DoubleSingle ray_dir_x = nl0 * fwd_x + nl2 * rgt_x + nl1 * up_x;
					const DoubleSingle ray_dir_y = nl0 * fwd_y + nl2 * rgt_y + nl1 * up_y;
					const DoubleSingle ray_dir_z = nl0 * fwd_z + nl2 * rgt_z + nl1 * up_z;

					std::span<const uint32_t> body_candidates{};
					if (!tile_offsets.empty() && !tile_counts.empty() && !candidate_pool.empty()) {
						const size_t mask_tiles_x = (width + 31) / 32;
						const size_t tile_idx = (y / 32) * mask_tiles_x + (x / 32);
						if (tile_idx < tile_counts.size() && tile_counts[tile_idx] > 0) {
							const size_t pool_begin = tile_offsets[tile_idx];
							const size_t pool_count = tile_counts[tile_idx];
							if (tile_idx < tile_offsets.size() && pool_begin + pool_count <= candidate_pool.size()) {
								body_candidates = std::span<const uint32_t>(candidate_pool.data() + pool_begin, pool_count);
							}
						}
					}

					const bool bodies_only_active = (params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U;
					const bool bodies_curved = has_event_horizon && !bodies_only_active && ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty();

					if (((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty() && !bodies_curved) {
						const std::array<double, 3> ray_orig{
							static_cast<double>(r_obs_ds * er_x),
							static_cast<double>(r_obs_ds * er_y),
							static_cast<double>(r_obs_ds * er_z)
						};
						const std::array<double, 3> ray_direction{static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z)};
						const auto body_hit = evaluate_3d_bodies(ray_orig, ray_direction, bodies, params, body_candidates);
						if (body_hit.hit && (!has_event_horizon || !ray_occluded_by_horizon(ray_orig, ray_direction, static_cast<double>(rh), body_hit.t_hit))) {
							output_framebuffer[pixel_idx] = body_hit.color;
							continue;
						}
						if (bodies_only_active || !has_event_horizon) {
							const auto& sky_ref = body_hit.dir_refracted ? body_hit.refracted_dir : ray_direction;
							const auto sky_rgb = compute_sky_radiance(sky_ref[0], sky_ref[1], sky_ref[2], params);
							const double r_l = static_cast<double>(body_hit.atmosphere_limb[0]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[0]);
							const double g_l = static_cast<double>(body_hit.atmosphere_limb[1]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[1]);
							const double b_l = static_cast<double>(body_hit.atmosphere_limb[2]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[2]);
							const auto mapped = apply_tonemapping({r_l, g_l, b_l}, params.tonemapping_mode, params.camera_exposure);
							output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
							continue;
						}
					} else if (bodies_only_active) {
						const auto sky_rgb = compute_sky_radiance(static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z), params);
						const auto mapped = apply_tonemapping({sky_rgb[0], sky_rgb[1], sky_rgb[2]}, params.tonemapping_mode, params.camera_exposure);
						output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
						continue;
					}

					const DoubleSingle n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
					const DoubleSingle n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
					const DoubleSingle n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

					DoubleSingle ray_r = r_obs_ds;
					DoubleSingle ray_theta = theta_obs_ds;
					DoubleSingle ray_phi = phi_obs_ds;
					DoubleSingle ray_pr = -n_r;
					DoubleSingle ray_ptheta = -n_th / (r_obs_ds * sqrt_factor_obs);
					DoubleSingle ray_pphi = -n_ph / (r_obs_ds * sin_to * sqrt_factor_obs);
					const DoubleSingle Lz_cons = ray_pphi * (r_obs_ds * r_obs_ds * sin_to * sin_to);

					double accum_r = 0.0, accum_g = 0.0, accum_b = 0.0;
					double throughput = 1.0, redshift_rec = 1.0;
					uint32_t status = 0, iters = 0;

					for (uint32_t step = 0; step < effective_max_steps && throughput > 0.01; ++step) {
						iters = step + 1;
						if (has_event_horizon && ray_r <= rh * 1.0001f) {
							status = PixelFlags::HORIZON_ABSORBED;
							throughput = 0.0;
							break;
						}
						if (ray_r >= escape_r_ds) {
							status = PixelFlags::CELESTIAL_HIT;
							break;
						}
						if (space_skip_enabled && ray_r > effective_skip_radius) {
							const auto skip_origin = spherical_to_cartesian(static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi));
							if (attempt_analytic_space_skip(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, effective_skip_radius, escape_r_ds, m)) {
								if (bodies_curved) {
									const auto skip_hit = evaluate_3d_body_segment(skip_origin, spherical_to_cartesian(static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi)), bodies, params, body_candidates);
									if (skip_hit.hit) {
										accum_r += throughput * static_cast<double>(skip_hit.color.r);
										accum_g += throughput * static_cast<double>(skip_hit.color.g);
										accum_b += throughput * static_cast<double>(skip_hit.color.b);
										status |= PixelFlags::BODY_SURFACE_HIT;
										throughput = 0.0;
										break;
									}
								}
								continue;
							}
						}

						const double r_d = static_cast<double>(ray_r);
						const double rh_d = static_cast<double>(rh);
						const double m_d = static_cast<double>(m);
						const double r_scale = std::max(r_d - rh_d, 0.02 * m_d);
						const double far_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((r_d - 20.0 * rh_d) / std::max(80.0 * rh_d, 1e-9), 0.0, 1.0);
						const DoubleSingle dt(-std::clamp(params.step_size_factor * std::sqrt(r_d * r_scale) * far_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale));

						const DoubleSingle prev_r = ray_r, prev_theta = ray_theta, prev_phi = ray_phi;
						step_schwarzschild_null_rk4_ds(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, dt, rs);

						if (!ds_isfinite(ray_r) || !ds_isfinite(ray_theta) || !ds_isfinite(ray_phi)) {
							status = PixelFlags::HORIZON_ABSORBED;
							throughput = 0.0;
							break;
						}
						if (ray_theta.hi < 0.0f) {
							ray_theta = -ray_theta;
							ray_phi += pi_ds;
							ray_ptheta = -ray_ptheta;
						} else if (ray_theta > pi_ds) {
							ray_theta = DoubleSingle(2.0f) * pi_ds - ray_theta;
							ray_phi += pi_ds;
							ray_ptheta = -ray_ptheta;
						}

						const double cr_d = static_cast<double>(ray_r);
						if (bodies_curved && cr_d >= min_body_r && cr_d <= max_body_r) {
							const auto seg_from = spherical_to_cartesian(static_cast<double>(prev_r), static_cast<double>(prev_theta), static_cast<double>(prev_phi));
							const auto seg_to = spherical_to_cartesian(cr_d, static_cast<double>(ray_theta), static_cast<double>(ray_phi));
							const double dx = seg_to[0] - seg_from[0], dy = seg_to[1] - seg_from[1], dz = seg_to[2] - seg_from[2];
							const double seg_len = std::sqrt(dx * dx + dy * dy + dz * dz);
							if (seg_len > 1e-12) {
								const auto seg_hit = evaluate_3d_bodies(seg_from, {dx / seg_len, dy / seg_len, dz / seg_len}, bodies, params, body_candidates);
								if (seg_hit.atmosphere_limb[3] < 0.9999f) {
									accum_r += throughput * static_cast<double>(seg_hit.atmosphere_limb[0]);
									accum_g += throughput * static_cast<double>(seg_hit.atmosphere_limb[1]);
									accum_b += throughput * static_cast<double>(seg_hit.atmosphere_limb[2]);
									throughput *= static_cast<double>(seg_hit.atmosphere_limb[3]);
								}
								if (seg_hit.hit && seg_hit.t_hit <= seg_len + 1e-6) {
									accum_r += throughput * static_cast<double>(seg_hit.color.r);
									accum_g += throughput * static_cast<double>(seg_hit.color.g);
									accum_b += throughput * static_cast<double>(seg_hit.color.b);
									status |= PixelFlags::BODY_SURFACE_HIT;
									throughput = 0.0;
									break;
								}
							}
						}

						if (has_accretion_disk && ((prev_theta - half_pi_ds) * (ray_theta - half_pi_ds)).hi <= 0.0f) {
							const DoubleSingle d_th_span = ds_abs(ray_theta - prev_theta);
							const DoubleSingle s_cross = (d_th_span.hi > 1e-12f) ? ds_clamp(ds_abs(prev_theta - half_pi_ds) / d_th_span, DoubleSingle(0.0f), DoubleSingle(1.0f)) : DoubleSingle(0.5f);
							const double r_cross = static_cast<double>(prev_r + s_cross * (ray_r - prev_r));
							const double phi_cross = static_cast<double>(prev_phi + s_cross * (ray_phi - prev_phi));
							if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
								status |= PixelFlags::ACCRETION_DISK_HIT;
								const double g_doppler = AccretionDiskModel::redshift_at(static_cast<double>(m), 0.0, r_cross, static_cast<double>(Lz_cons));
								redshift_rec = g_doppler;
								const auto shaded = AccretionDiskModel::shade(primary_disk, DiskSurfacePoint{
									.mass = static_cast<double>(m), .spin = 0.0, .inner_radius = disk_inner, .outer_radius = disk_outer,
									.radius = r_cross, .azimuth = phi_cross, .redshift = g_doppler,
									.time = params.time, .detail_scale = turbulence_aa_factor
								});
								accum_r += throughput * static_cast<double>(shaded.radiance[0]);
								accum_g += throughput * static_cast<double>(shaded.radiance[1]);
								accum_b += throughput * static_cast<double>(shaded.radiance[2]);
								throughput *= (1.0 - shaded.opacity);
							}
						}
					}

					if (has_event_horizon && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && ray_r < rs * 3.0f) {
						throughput = 0.0;
					}
					if ((status & PixelFlags::CELESTIAL_HIT) != 0U || throughput > 0.01) {
						const auto exit_dir_ds = schwarzschild_travel_direction(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, rs);
						std::array<double, 3> exit_dir{static_cast<double>(exit_dir_ds[0]), static_cast<double>(exit_dir_ds[1]), static_cast<double>(exit_dir_ds[2])};
						bool exit_hit = false;
						if (bodies_curved) {
							const auto exit_origin = spherical_to_cartesian(static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi));
							const auto body_exit = evaluate_3d_bodies(exit_origin, exit_dir, bodies, params, body_candidates);
							if (body_exit.atmosphere_limb[3] < 0.9999f) {
								accum_r += throughput * static_cast<double>(body_exit.atmosphere_limb[0]);
								accum_g += throughput * static_cast<double>(body_exit.atmosphere_limb[1]);
								accum_b += throughput * static_cast<double>(body_exit.atmosphere_limb[2]);
								throughput *= static_cast<double>(body_exit.atmosphere_limb[3]);
							}
							if (body_exit.dir_refracted) exit_dir = body_exit.refracted_dir;
							if (body_exit.hit) {
								accum_r += throughput * static_cast<double>(body_exit.color.r);
								accum_g += throughput * static_cast<double>(body_exit.color.g);
								accum_b += throughput * static_cast<double>(body_exit.color.b);
								status |= PixelFlags::BODY_SURFACE_HIT;
								exit_hit = true;
							}
						}
						if (!exit_hit) {
							const auto sky_rgb = compute_sky_radiance(exit_dir[0], exit_dir[1], exit_dir[2], params);
							accum_r += throughput * static_cast<double>(sky_rgb[0]);
							accum_g += throughput * static_cast<double>(sky_rgb[1]);
							accum_b += throughput * static_cast<double>(sky_rgb[2]);
						}
					}

					const auto mapped = apply_tonemapping({accum_r, accum_g, accum_b}, params.tonemapping_mode, params.camera_exposure);
					output_framebuffer[pixel_idx] = GpuPixelOutput{
						.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f,
						.redshift = static_cast<float>(redshift_rec),
						.affine_parameter = static_cast<float>(iters) * 0.05f,
						.status_flags = status,
						.iterations_used = iters
					};
				}
			}
		};

		auto render_slice = [&](size_t y_start, size_t y_end) noexcept {
			render_rect(0, width, y_start, y_end);
		};
		auto render_tile_range = [&](size_t t_start, size_t t_end) noexcept {
			constexpr size_t TILE = 32;
			const size_t tiles_x = (width + TILE - 1) / TILE;
			for (size_t t = t_start; t < t_end; ++t) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				const size_t tx = (t % tiles_x) * TILE;
				const size_t ty = (t / tiles_x) * TILE;
				render_rect(tx, std::min(tx + TILE, width), ty, std::min(ty + TILE, height));
			}
		};

		const bool use_tiling = (params.render_flags & RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
		constexpr size_t TILE_DIM = 32;
		const size_t total_tiles = ((width + TILE_DIM - 1) / TILE_DIM) * ((height + TILE_DIM - 1) / TILE_DIM);
		if (pool != nullptr && !(params.render_flags & RenderFlags::USE_PER_FRAME_THREADS)) {
			if (use_tiling) {
				pool->parallel_for(total_tiles, [&](size_t t_start, size_t t_end) noexcept { render_tile_range(t_start, t_end); });
			} else {
				pool->parallel_for(height, [&](size_t y_start, size_t y_end) noexcept { render_slice(y_start, y_end); });
			}
		} else {
			const unsigned int num_threads = std::max(1u, std::thread::hardware_concurrency());
			std::vector<std::jthread> workers;
			workers.reserve(num_threads);
			if (use_tiling) {
				const size_t per_thread = (total_tiles + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t ts = t * per_thread, te = std::min(ts + per_thread, total_tiles);
					if (ts < te) workers.emplace_back(render_tile_range, ts, te);
				}
			} else {
				const size_t per_thread = (height + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t ys = t * per_thread, ye = std::min(ys + per_thread, height);
					if (ys < ye) workers.emplace_back(render_slice, ys, ye);
				}
			}
		}
	}

	static void dispatch_double_single(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		dispatch_double_single(params, output_framebuffer, std::span<const GpuBodyData>{}, pool, cancel_flag, stage_stats);
	}

	static void dispatch_double_single(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		static_cast<void>(stage_stats);
		Optics::EarthTextureLoader::instance().trim_when_idle(EarthTextureRequirements::gather(bodies).any());
		dispatch_ds_scalar(params, output_framebuffer, bodies, pool, cancel_flag);
	}
};

}
