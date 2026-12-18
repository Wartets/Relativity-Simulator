#pragma once

#include "relativistic/dynamics/complex_body_geometry.hpp"
#include "relativistic/dynamics/interaction_config.hpp"
#include "relativistic/dynamics/interaction_solver.hpp"
#include "relativistic/dynamics/pn/pn_body.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace Relativistic::Dynamics {

enum class ComplexCollisionMode : uint32_t {
	ExactShape = 0,
	BoundingSphereMean = 1,
	BoundingSphereFull = 2
};

struct ComplexCollisionConfig {
	bool auto_simplify_enabled{true};
	uint32_t auto_simplify_threshold{32};
	ComplexCollisionMode simplified_mode{ComplexCollisionMode::BoundingSphereMean};
	ComplexCollisionMode manual_mode{ComplexCollisionMode::ExactShape};
};

class ComplexCollisionSolver {
private:
	[[nodiscard]] static float hash3_f(int32_t x, int32_t y, int32_t z, uint32_t seed) noexcept {
		uint32_t h = static_cast<uint32_t>(x) * 374761393U + static_cast<uint32_t>(y) * 668265263U + static_cast<uint32_t>(z) * 2147483647U + seed * 1274126177U;
		h ^= h >> 16;
		h *= 0x7feb352dU;
		h ^= h >> 15;
		h *= 0x846ca68bU;
		h ^= h >> 16;
		return static_cast<float>(h & 0x00FFFFFFU) * (1.0f / 16777216.0f);
	}

	[[nodiscard]] static float noise3(float x, float y, float z, uint32_t seed) noexcept {
		const int32_t xi = static_cast<int32_t>(std::floor(x));
		const int32_t yi = static_cast<int32_t>(std::floor(y));
		const int32_t zi = static_cast<int32_t>(std::floor(z));
		const float fx = x - static_cast<float>(xi);
		const float fy = y - static_cast<float>(yi);
		const float fz = z - static_cast<float>(zi);
		const float u = fx * fx * (3.0f - 2.0f * fx);
		const float v = fy * fy * (3.0f - 2.0f * fy);
		const float w = fz * fz * (3.0f - 2.0f * fz);
		const float c000 = hash3_f(xi, yi, zi, seed) * 2.0f - 1.0f;
		const float c100 = hash3_f(xi + 1, yi, zi, seed) * 2.0f - 1.0f;
		const float c010 = hash3_f(xi, yi + 1, zi, seed) * 2.0f - 1.0f;
		const float c110 = hash3_f(xi + 1, yi + 1, zi, seed) * 2.0f - 1.0f;
		const float c001 = hash3_f(xi, yi, zi + 1, seed) * 2.0f - 1.0f;
		const float c101 = hash3_f(xi + 1, yi, zi + 1, seed) * 2.0f - 1.0f;
		const float c011 = hash3_f(xi, yi + 1, zi + 1, seed) * 2.0f - 1.0f;
		const float c111 = hash3_f(xi + 1, yi + 1, zi + 1, seed) * 2.0f - 1.0f;
		const float c00 = c000 + (c100 - c000) * u;
		const float c10 = c010 + (c110 - c010) * u;
		const float c01 = c001 + (c101 - c001) * u;
		const float c11 = c011 + (c111 - c011) * u;
		const float c0 = c00 + (c10 - c00) * v;
		const float c1 = c01 + (c11 - c01) * v;
		return c0 + (c1 - c0) * w;
	}

	[[nodiscard]] static float fbm(float x, float y, float z, uint32_t octaves, float roughness, uint32_t seed) noexcept {
		float sum = 0.0f;
		float amp = 1.0f;
		float freq = 1.0f;
		float norm = 0.0f;
		for (uint32_t i = 0; i < octaves; ++i) {
			sum += noise3(x * freq, y * freq, z * freq, seed + i * 7919U) * amp;
			norm += amp;
			amp *= roughness;
			freq *= 2.0f;
		}
		return sum / std::max(norm, 1e-5f);
	}

	[[nodiscard]] static float voronoi_f1(float x, float y, float z, uint32_t seed) noexcept {
		const int32_t ix = static_cast<int32_t>(std::floor(x));
		const int32_t iy = static_cast<int32_t>(std::floor(y));
		const int32_t iz = static_cast<int32_t>(std::floor(z));
		float f1 = 1e9f;
		for (int32_t dz = -1; dz <= 1; ++dz) {
			for (int32_t dy = -1; dy <= 1; ++dy) {
				for (int32_t dx = -1; dx <= 1; ++dx) {
					const int32_t cx = ix + dx;
					const int32_t cy = iy + dy;
					const int32_t cz = iz + dz;
					const float ox = static_cast<float>(cx) + hash3_f(cx, cy, cz, seed);
					const float oy = static_cast<float>(cy) + hash3_f(cx, cy, cz, seed + 131U);
					const float oz = static_cast<float>(cz) + hash3_f(cx, cy, cz, seed + 263U);
					const float d = std::sqrt((ox - x) * (ox - x) + (oy - y) * (oy - y) + (oz - z) * (oz - z));
					if (d < f1) f1 = d;
				}
			}
		}
		return f1;
	}

	[[nodiscard]] static float smin(float a, float b, float k) noexcept {
		const float h = std::clamp(0.5f + 0.5f * (b - a) / std::max(k, 1e-4f), 0.0f, 1.0f);
		return b + (a - b) * h - k * h * (1.0f - h);
	}

	[[nodiscard]] static float evaluate_sdf(const ComplexBodyDefinition& s, const std::array<float, 3>& p) noexcept {
		const float r = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
		const float freq = s.noise_frequency;
		const float amp = s.displacement_amplitude;
		const uint32_t oct = std::clamp<uint32_t>(s.noise_octaves, 1U, 6U);

		switch (static_cast<uint32_t>(s.formula)) {
			case 1U: {
				const float inv_r = (r > 1e-5f) ? (1.0f / r) : 1.0f;
				const float ux = p[0] * inv_r;
				const float uy = p[1] * inv_r;
				const float uz = p[2] * inv_r;
				const float vf = voronoi_f1(ux * freq * (1.0f + s.crater_density), uy * freq * (1.0f + s.crater_density), uz * freq * (1.0f + s.crater_density), s.seed);
				const float bowl = std::clamp(1.0f - vf * 1.8f, 0.0f, 1.0f);
				const float crater = bowl * bowl * s.crater_depth;
				const float micro = amp * 0.35f * fbm(ux * freq * 1.7f, uy * freq * 1.7f, uz * freq * 1.7f, oct, s.roughness, s.seed + 17U);
				return r - (1.0f + micro - crater);
			}
			case 2U: {
				const float sep = std::clamp(s.secondary_param, 0.1f, 0.85f);
				const float r_lobe1 = 0.65f;
				const float r_lobe2 = 0.65f * std::clamp(s.tertiary_param, 0.35f, 1.0f);
				const float d1 = std::sqrt((p[0] - sep) * (p[0] - sep) + p[1] * p[1] + p[2] * p[2]) - r_lobe1;
				const float d2 = std::sqrt((p[0] + sep) * (p[0] + sep) + p[1] * p[1] + p[2] * p[2]) - r_lobe2;
				const float base = smin(d1, d2, std::clamp(0.15f * s.sharpness, 0.02f, 0.5f));
				const float n = amp * 0.35f * fbm(p[0] * freq, p[1] * freq, p[2] * freq, oct, s.roughness, s.seed);
				return base - n;
			}
			case 3U: {
				const float major_r = 0.68f;
				const float minor_r = std::clamp(s.secondary_param, 0.08f, 0.48f);
				const float q_x = std::sqrt(p[0] * p[0] + p[1] * p[1]) - major_r;
				const float d_torus = std::sqrt(q_x * q_x + p[2] * p[2]) - minor_r;
				const float n = amp * 0.25f * fbm(p[0] * freq, p[1] * freq, p[2] * freq, oct, s.roughness, s.seed);
				return d_torus - n;
			}
			case 4U: {
				if (r < 1e-5f) return -1.0f;
				const float phi = std::atan2(p[1], p[0]);
				const float theta = std::asin(std::clamp(p[2] / r, -1.0f, 1.0f));
				const float m_fold = std::max(s.secondary_param * 4.0f, 1.0f);
				const float n1 = std::max(s.sharpness, 0.3f);
				const float n2 = std::max(s.tertiary_param * 2.0f, 0.2f);
				auto sf = [&](float ang) noexcept -> float {
					const float t = m_fold * ang * 0.25f;
					const float sum = std::pow(std::abs(std::cos(t)), n2) + std::pow(std::abs(std::sin(t)), n2);
					return (sum > 1e-6f) ? std::pow(sum, -1.0f / n1) : 1.0f;
				};
				const float r_sf = sf(phi) * sf(theta);
				return r - std::clamp(r_sf, 0.25f, 1.5f) * (1.0f + amp * 0.2f * fbm(p[0] * freq, p[1] * freq, p[2] * freq, oct, s.roughness, s.seed));
			}
			case 5U: {
				if (r < 1e-5f) return -1.0f;
				const float ux = p[0] / r;
				const float uy = p[1] / r;
				const float uz = p[2] / r;
				const float y20 = 0.5f * (3.0f * uz * uz - 1.0f);
				const float y32 = uz * (ux * ux - uy * uy);
				const float uz2 = uz * uz;
				const float y40 = 0.125f * (35.0f * uz2 * uz2 - 30.0f * uz2 + 3.0f);
				const float disp = amp * (s.secondary_param * y20 + s.tertiary_param * y32 + 0.3f * y40);
				return r - (1.0f + disp);
			}
			case 6U: {
				const float inv_r = (r > 1e-5f) ? (1.0f / r) : 1.0f;
				const float ux = p[0] * inv_r;
				const float uy = p[1] * inv_r;
				const float uz = p[2] * inv_r;
				const float vf = voronoi_f1(ux * freq, uy * freq, uz * freq, s.seed);
				const float facet = 1.0f - amp * std::pow(vf, std::max(s.sharpness, 0.5f));
				return r - std::max(facet, 0.35f);
			}
			case 7U: {
				const float twist = s.secondary_param * p[2];
				const float c = std::cos(twist);
				const float sn = std::sin(twist);
				const float qx = c * p[0] - sn * p[1];
				const float qy = sn * p[0] + c * p[1];
				const float qz = p[2];
				const float bx = std::abs(qx) - 0.55f;
				const float by = std::abs(qy) - 0.45f;
				const float bz = std::abs(qz) - 0.85f;
				const float out_d = std::sqrt(std::max(bx, 0.0f) * std::max(bx, 0.0f) + std::max(by, 0.0f) * std::max(by, 0.0f) + std::max(bz, 0.0f) * std::max(bz, 0.0f));
				const float in_d = std::min(std::max({bx, by, bz}), 0.0f);
				return out_d + in_d - amp * 0.15f * fbm(qx * freq, qy * freq, qz * freq, oct, s.roughness, s.seed);
			}
			case 0U:
			default: {
				const float inv_r = (r > 1e-5f) ? (1.0f / r) : 1.0f;
				const float ux = p[0] * inv_r;
				const float uy = p[1] * inv_r;
				const float uz = p[2] * inv_r;
				const float n1 = fbm(ux * freq, uy * freq, uz * freq, oct, s.roughness, s.seed);
				const float vf = voronoi_f1(ux * freq * (1.2f + s.crater_density), uy * freq * (1.2f + s.crater_density), uz * freq * (1.2f + s.crater_density), s.seed + 97U);
				const float crater = std::pow(std::clamp(1.0f - vf * 1.9f, 0.0f, 1.0f), 2.5f) * s.crater_depth;
				return r - std::max(0.25f, 1.0f + amp * n1 - crater);
			}
		}
	}

	[[nodiscard]] static std::array<double, 3> rotate_by_quat(const std::array<double, 4>& q, const std::array<double, 3>& v) noexcept {
		const double tx = q[2] * v[2] - q[3] * v[1] + q[0] * v[0];
		const double ty = q[3] * v[0] - q[1] * v[2] + q[0] * v[1];
		const double tz = q[1] * v[1] - q[2] * v[0] + q[0] * v[2];
		return {
			v[0] + 2.0 * (q[2] * tz - q[3] * ty),
			v[1] + 2.0 * (q[3] * tx - q[1] * tz),
			v[2] + 2.0 * (q[1] * ty - q[2] * tx)
		};
	}

	[[nodiscard]] static std::array<double, 3> rotate_inv_quat(const std::array<double, 4>& q, const std::array<double, 3>& v) noexcept {
		return rotate_by_quat({q[0], -q[1], -q[2], -q[3]}, v);
	}

public:
	[[nodiscard]] static ComplexCollisionMode resolve_effective_mode(const ComplexCollisionConfig& cfg, size_t active_body_count) noexcept {
		if (cfg.auto_simplify_enabled && active_body_count >= static_cast<size_t>(cfg.auto_simplify_threshold)) {
			return cfg.simplified_mode;
		}
		return cfg.manual_mode;
	}

	[[nodiscard]] static double mean_bounding_radius(const PostNewtonianBody& b, const ComplexBodyDefinition& def) noexcept {
		const double base_r = std::max(b.effective_radius(), 1.0e-6);
		const double mean_axis = (static_cast<double>(def.axis_scales[0]) + static_cast<double>(def.axis_scales[1]) + static_cast<double>(def.axis_scales[2])) / 3.0;
		const double shape_r = (def.source_type == ComplexShapeSourceType::TriangleMesh && !def.mesh.empty())
			? std::max(0.5 * (1.0 + static_cast<double>(def.bounding_radius())), 0.2)
			: 1.0;
		return base_r * mean_axis * shape_r;
	}

	[[nodiscard]] static double full_bounding_radius(const PostNewtonianBody& b, const ComplexBodyDefinition& def) noexcept {
		const double base_r = std::max(b.effective_radius(), 1.0e-6);
		const double max_axis = static_cast<double>(std::max({def.axis_scales[0], def.axis_scales[1], def.axis_scales[2]}));
		const double br = static_cast<double>(std::max(def.bounding_radius(), 0.2f));
		return base_r * max_axis * br;
	}

	[[nodiscard]] static double exact_directional_radius(
		const PostNewtonianBody& b,
		const ComplexBodyDefinition& def,
		const std::array<double, 3>& world_dir,
		std::array<double, 3>& out_world_normal
	) noexcept {
		const double base_r = std::max(b.effective_radius(), 1.0e-6);
		const auto q = b.normalized_orientation();
		const auto local_dir = rotate_inv_quat(q, world_dir);
		const double sx = std::max(static_cast<double>(def.axis_scales[0]), 0.05);
		const double sy = std::max(static_cast<double>(def.axis_scales[1]), 0.05);
		const double sz = std::max(static_cast<double>(def.axis_scales[2]), 0.05);

		if (def.source_type == ComplexShapeSourceType::TriangleMesh && !def.mesh.empty()) {
			double max_proj = 0.05;
			for (const auto& v : def.mesh.vertices) {
				const double proj = static_cast<double>(v[0]) * sx * local_dir[0] + static_cast<double>(v[1]) * sy * local_dir[1] + static_cast<double>(v[2]) * sz * local_dir[2];
				if (proj > max_proj) max_proj = proj;
			}
			out_world_normal = world_dir;
			return base_r * max_proj;
		}

		const std::array<double, 3> unscaled{local_dir[0] / sx, local_dir[1] / sy, local_dir[2] / sz};
		const double u_len = std::max(std::sqrt(unscaled[0] * unscaled[0] + unscaled[1] * unscaled[1] + unscaled[2] * unscaled[2]), 1.0e-9);
		const std::array<float, 3> u_hat{static_cast<float>(unscaled[0] / u_len), static_cast<float>(unscaled[1] / u_len), static_cast<float>(unscaled[2] / u_len)};

		float lo = 0.1f;
		float hi = std::max(def.bounding_radius(), 1.2f);
		for (int i = 0; i < 10; ++i) {
			const float mid = 0.5f * (lo + hi);
			const float d = evaluate_sdf(def, {u_hat[0] * mid, u_hat[1] * mid, u_hat[2] * mid});
			if (d <= 0.0f) lo = mid;
			else hi = mid;
		}
		const float r_hit = 0.5f * (lo + hi);
		const std::array<float, 3> p_hit{u_hat[0] * r_hit, u_hat[1] * r_hit, u_hat[2] * r_hit};
		const float eps = 0.005f;
		const float gx = evaluate_sdf(def, {p_hit[0] + eps, p_hit[1], p_hit[2]}) - evaluate_sdf(def, {p_hit[0] - eps, p_hit[1], p_hit[2]});
		const float gy = evaluate_sdf(def, {p_hit[0], p_hit[1] + eps, p_hit[2]}) - evaluate_sdf(def, {p_hit[0], p_hit[1] - eps, p_hit[2]});
		const float gz = evaluate_sdf(def, {p_hit[0], p_hit[1], p_hit[2] + eps}) - evaluate_sdf(def, {p_hit[0], p_hit[1], p_hit[2] - eps});
		std::array<double, 3> n_loc{static_cast<double>(gx) / sx, static_cast<double>(gy) / sy, static_cast<double>(gz) / sz};
		const double n_len = std::sqrt(n_loc[0] * n_loc[0] + n_loc[1] * n_loc[1] + n_loc[2] * n_loc[2]);
		if (n_len > 1.0e-9) {
			n_loc = {n_loc[0] / n_len, n_loc[1] / n_len, n_loc[2] / n_len};
			out_world_normal = rotate_by_quat(q, n_loc);
		} else {
			out_world_normal = world_dir;
		}
		return base_r * static_cast<double>(r_hit) / u_len;
	}

	template <typename FragCfg, typename AnnCfg, typename OutcomeType>
	static void apply_exact_complex_collisions(
		std::span<PostNewtonianBody> bodies,
		const ComplexBodyRegistry& registry,
		const CollisionInteractionConfig& collision_cfg,
		const FragCfg& frag_cfg,
		const AnnCfg& ann_cfg,
		double dt,
		OutcomeType& outcome
	) noexcept {
		if ((!collision_cfg.enabled && !ann_cfg.enabled) || dt <= 0.0 || registry.empty()) {
			return;
		}
		const size_t n = bodies.size();
		for (size_t i = 0; i < n; ++i) {
			auto& bi = bodies[i];
			if (!bi.enabled) continue;
			const auto def_i = registry.get(bi.id);
			const double max_ri = def_i.enabled ? full_bounding_radius(bi, def_i) : std::max(bi.effective_radius(), 1.0e-6);

			for (size_t j = i + 1; j < n; ++j) {
				auto& bj = bodies[j];
				if (!bj.enabled) continue;
				const auto def_j = registry.get(bj.id);
				if (!def_i.enabled && !def_j.enabled) continue;

				const double max_rj = def_j.enabled ? full_bounding_radius(bj, def_j) : std::max(bj.effective_radius(), 1.0e-6);
				const double dx = bj.position[0] - bi.position[0];
				const double dy = bj.position[1] - bi.position[1];
				const double dz = bj.position[2] - bi.position[2];
				const double dist2 = dx * dx + dy * dy + dz * dz;
				const double broad_r = max_ri + max_rj;
				if (dist2 > broad_r * broad_r) continue;

				const double dist = std::sqrt(std::max(dist2, 1.0e-24));
				const std::array<double, 3> dir_ij{dx / dist, dy / dist, dz / dist};
				const std::array<double, 3> dir_ji{-dir_ij[0], -dir_ij[1], -dir_ij[2]};

				std::array<double, 3> ni_world = dir_ij;
				std::array<double, 3> nj_world = dir_ji;
				const double eff_ri = def_i.enabled ? exact_directional_radius(bi, def_i, dir_ij, ni_world) : max_ri;
				const double eff_rj = def_j.enabled ? exact_directional_radius(bj, def_j, dir_ji, nj_world) : max_rj;
				const double contact_dist = eff_ri + eff_rj;

				if (ann_cfg.enabled && dist <= contact_dist * ann_cfg.contact_distance_scale) {
					const bool opp_charge = !ann_cfg.require_opposite_charge || (bi.charge * bj.charge < 0.0);
					if (opp_charge) {
						bi.enabled = false;
						bj.enabled = false;
						bi.integrity = 0.0;
						bj.integrity = 0.0;
						outcome.annihilated_body_ids.push_back(bi.id);
						outcome.annihilated_body_ids.push_back(bj.id);
						continue;
					}
				}

				if (!collision_cfg.enabled || dist >= contact_dist) continue;

				std::array<double, 3> n_contact{ni_world[0] - nj_world[0], ni_world[1] - nj_world[1], ni_world[2] - nj_world[2]};
				const double nc_len = std::sqrt(n_contact[0] * n_contact[0] + n_contact[1] * n_contact[1] + n_contact[2] * n_contact[2]);
				if (nc_len > 1.0e-9) {
					n_contact = {n_contact[0] / nc_len, n_contact[1] / nc_len, n_contact[2] / nc_len};
				} else {
					n_contact = dir_ij;
				}
				if ((n_contact[0] * dir_ij[0] + n_contact[1] * dir_ij[1] + n_contact[2] * dir_ij[2]) < 0.0) {
					n_contact = dir_ij;
				}

				const double overlap = contact_dist - dist;
				const double inv_mi = (bi.mass > 1.0e-12) ? (1.0 / bi.mass) : 0.0;
				const double inv_mj = (bj.mass > 1.0e-12) ? (1.0 / bj.mass) : 0.0;
				const double inv_m_sum = inv_mi + inv_mj;
				if (inv_m_sum <= 0.0) continue;

				if (collision_cfg.position_correction_factor > 0.0) {
					const double corr = overlap * collision_cfg.position_correction_factor / inv_m_sum;
					for (size_t c = 0; c < 3; ++c) {
						bi.position[c] -= corr * inv_mi * n_contact[c];
						bj.position[c] += corr * inv_mj * n_contact[c];
					}
				}

				const auto eff_ym = [](const PostNewtonianBody& b) noexcept -> double {
					if (b.critical_temperature > 0.0 && b.temperature > b.critical_temperature) {
						return std::max(b.youngs_modulus_hot, 0.0);
					}
					return std::max(b.youngs_modulus_cold, 0.0);
				};
				const double ym_i = eff_ym(bi);
				const double ym_j = eff_ym(bj);
				if (ym_i > 0.0 && ym_j > 0.0 && collision_cfg.contact_stiffness_scale > 0.0) {
					const double e_star = (ym_i * ym_j) / (ym_i + ym_j);
					const double r_star = (eff_ri * eff_rj) / std::max(eff_ri + eff_rj, 1.0e-9);
					const double f_hertz = (4.0 / 3.0) * e_star * std::sqrt(r_star) * std::pow(overlap, 1.5) * collision_cfg.contact_stiffness_scale;
					const double dv_i = f_hertz * inv_mi * dt;
					const double dv_j = f_hertz * inv_mj * dt;
					for (size_t c = 0; c < 3; ++c) {
						bi.velocity[c] -= dv_i * n_contact[c];
						bj.velocity[c] += dv_j * n_contact[c];
					}
				}

				const std::array<double, 3> v_rel{bj.velocity[0] - bi.velocity[0], bj.velocity[1] - bi.velocity[1], bj.velocity[2] - bi.velocity[2]};
				const double vn = v_rel[0] * n_contact[0] + v_rel[1] * n_contact[1] + v_rel[2] * n_contact[2];
				if (vn < 0.0) {
					const double e_res = (collision_cfg.response_model == CollisionResponseModel::Inelastic)
						? 0.0
						: std::clamp(0.5 * (bi.restitution + bj.restitution) * collision_cfg.restitution_multiplier, 0.0, 1.0);
					const double j_imp = -(1.0 + e_res) * vn / inv_m_sum;
					for (size_t c = 0; c < 3; ++c) {
						bi.velocity[c] -= j_imp * inv_mi * n_contact[c];
						bj.velocity[c] += j_imp * inv_mj * n_contact[c];
					}

					if (collision_cfg.consider_friction) {
						const std::array<double, 3> vt{v_rel[0] - vn * n_contact[0], v_rel[1] - vn * n_contact[1], v_rel[2] - vn * n_contact[2]};
						const double vt_len = std::sqrt(vt[0] * vt[0] + vt[1] * vt[1] + vt[2] * vt[2]);
						if (vt_len > 1.0e-12) {
							const std::array<double, 3> t_hat{vt[0] / vt_len, vt[1] / vt_len, vt[2] / vt_len};
							const double mu_fric = std::clamp(0.5 * (bi.friction_coefficient + bj.friction_coefficient), 0.0, 2.0);
							const double jt = std::min(vt_len / inv_m_sum, mu_fric * std::abs(j_imp));
							for (size_t c = 0; c < 3; ++c) {
								bi.velocity[c] += jt * inv_mi * t_hat[c];
								bj.velocity[c] -= jt * inv_mj * t_hat[c];
							}
							if (collision_cfg.consider_rotation) {
								const std::array<double, 3> torque_dir{
									n_contact[1] * t_hat[2] - n_contact[2] * t_hat[1],
									n_contact[2] * t_hat[0] - n_contact[0] * t_hat[2],
									n_contact[0] * t_hat[1] - n_contact[1] * t_hat[0]
								};
								const double spin_delta_i = (2.5 * jt * inv_mi) / std::max(eff_ri, 1.0e-6);
								const double spin_delta_j = (2.5 * jt * inv_mj) / std::max(eff_rj, 1.0e-6);
								bi.rotation_speed += spin_delta_i * (torque_dir[0] * bi.rotation_axis_3d[0] + torque_dir[1] * bi.rotation_axis_3d[1] + torque_dir[2] * bi.rotation_axis_3d[2]);
								bj.rotation_speed += spin_delta_j * (torque_dir[0] * bj.rotation_axis_3d[0] + torque_dir[1] * bj.rotation_axis_3d[1] + torque_dir[2] * bj.rotation_axis_3d[2]);
							}
						}
					}

					if (frag_cfg.enabled && frag_cfg.collision_energy_to_integrity_loss > 0.0) {
						const double mu_red = 1.0 / inv_m_sum;
						const double e_impact = 0.5 * mu_red * vn * vn;
						const double loss = e_impact * frag_cfg.collision_energy_to_integrity_loss;
						bi.integrity = std::max(0.0, bi.integrity - loss);
						bj.integrity = std::max(0.0, bj.integrity - loss);
						if (bi.integrity <= 0.0) outcome.shattered_body_ids.push_back(bi.id);
						if (bj.integrity <= 0.0) outcome.shattered_body_ids.push_back(bj.id);
					}
				}
			}
		}
	}
};

}
