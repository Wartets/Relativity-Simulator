#pragma once

#include "relativistic/dynamics/complex_body_geometry.hpp"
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

struct ComplexHitResult {
	bool hit{false};
	double t{1e30};
	std::array<double, 3> local_pos{0.0, 0.0, 0.0};
	std::array<double, 3> local_normal{0.0, 0.0, 1.0};
};

class ComplexBodyRaytracer {
private:
	static constexpr uint32_t kBvhLeafFlag = 0x80000000U;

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

	[[nodiscard]] static std::array<float, 3> apply_domain_deforms(const GpuComplexShape& s, const std::array<float, 3>& p_in) noexcept {
		std::array<float, 3> p = p_in;
		const uint32_t df = s.deform_flags;
		if (df == 0U) return p;

		if ((df & (1U << 10U)) != 0U) {
			p = {std::abs(p[0]), std::abs(p[1]), std::abs(p[2])};
		}
		if ((df & (1U << 6U)) != 0U) {
			p[0] /= std::max(1.0f + s.deform_asym_x * (p[0] >= 0.0f ? 1.0f : -0.5f), 0.25f);
			p[1] /= std::max(1.0f + s.deform_asym_y * (p[1] >= 0.0f ? 1.0f : -0.5f), 0.25f);
			p[2] /= std::max(1.0f + s.deform_asym_z * (p[2] >= 0.0f ? 1.0f : -0.5f), 0.25f);
		}
		if ((df & (1U << 2U)) != 0U) {
			const float k = std::max(0.15f, 1.0f + s.deform_taper * p[2]);
			p[0] /= k;
			p[1] /= k;
		}
		if ((df & (1U << 3U)) != 0U) {
			p[0] -= s.deform_shear_xy * p[1] + s.deform_shear_xz * p[2];
		}
		if ((df & (1U << 0U)) != 0U) {
			const float ang = -s.deform_twist * p[2];
			const float c = std::cos(ang);
			const float sn = std::sin(ang);
			p = {c * p[0] - sn * p[1], sn * p[0] + c * p[1], p[2]};
		}
		if ((df & (1U << 1U)) != 0U) {
			const float ang = -s.deform_bend * p[2];
			const float c = std::cos(ang);
			const float sn = std::sin(ang);
			p = {c * p[0] - sn * p[2], p[1], sn * p[0] + c * p[2]};
		}
		if ((df & (1U << 9U)) != 0U) {
			const float wf = s.deform_warp_freq;
			const float wa = s.deform_warp_amp;
			p[0] += noise3(p[0] * wf + 3.1f, p[1] * wf - 1.7f, p[2] * wf + 5.3f, s.seed + 301U) * wa;
			p[1] += noise3(p[0] * wf - 4.3f, p[1] * wf + 2.9f, p[2] * wf - 2.1f, s.seed + 401U) * wa;
			p[2] += noise3(p[0] * wf + 1.9f, p[1] * wf + 6.1f, p[2] * wf - 3.7f, s.seed + 503U) * wa;
		}
		return p;
	}

	[[nodiscard]] static float evaluate_sdf_base(const GpuComplexShape& s, const std::array<float, 3>& p) noexcept {
		const float r = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
		const float freq = s.noise_frequency;
		const float amp = s.displacement_amplitude;
		const uint32_t oct = std::clamp<uint32_t>(s.noise_octaves, 1U, 6U);
		const float inv_r = (r > 1e-5f) ? (1.0f / r) : 1.0f;
		const float ux = p[0] * inv_r;
		const float uy = p[1] * inv_r;
		const float uz = p[2] * inv_r;
		const float fbm_val = (amp > 1e-5f) ? fbm(ux * freq, uy * freq, uz * freq, oct, s.roughness, s.seed) : 0.0f;
		const float lobe_blend = std::clamp(s.deform_lobe_blend, 0.01f, 0.8f);
		const uint32_t active_formula = (s.extended_formula != 0U) ? s.extended_formula : s.formula;

		switch (active_formula) {
			case 1U: {
				const float vf = voronoi_f1(ux * freq * (1.0f + s.crater_density), uy * freq * (1.0f + s.crater_density), uz * freq * (1.0f + s.crater_density), s.seed);
				const float bowl = std::clamp(1.0f - vf * 1.8f, 0.0f, 1.0f);
				return r - (1.0f + amp * 0.35f * fbm_val - bowl * bowl * s.crater_depth);
			}
			case 2U: {
				const float sep = std::clamp(s.secondary_param, 0.1f, 0.85f);
				const float r_lobe2 = 0.65f * std::clamp(s.tertiary_param, 0.35f, 1.0f);
				const float d1 = std::sqrt((p[0] - sep) * (p[0] - sep) + p[1] * p[1] + p[2] * p[2]) - 0.65f;
				const float d2 = std::sqrt((p[0] + sep) * (p[0] + sep) + p[1] * p[1] + p[2] * p[2]) - r_lobe2;
				return smin(d1, d2, std::clamp(0.15f * s.sharpness, 0.02f, 0.5f)) - amp * 0.35f * fbm_val;
			}
			case 3U: {
				const float q_x = std::sqrt(p[0] * p[0] + p[1] * p[1]) - 0.68f;
				return std::sqrt(q_x * q_x + p[2] * p[2]) - std::clamp(s.secondary_param, 0.08f, 0.48f) - amp * 0.25f * fbm_val;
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
				return r - std::clamp(sf(phi) * sf(theta), 0.25f, 1.5f) * (1.0f + amp * 0.2f * fbm_val);
			}
			case 5U: {
				if (r < 1e-5f) return -1.0f;
				const float y20 = 0.5f * (3.0f * uz * uz - 1.0f);
				const float y32 = uz * (ux * ux - uy * uy);
				const float uz2 = uz * uz;
				const float y40 = 0.125f * (35.0f * uz2 * uz2 - 30.0f * uz2 + 3.0f);
				return r - (1.0f + amp * (s.secondary_param * y20 + s.tertiary_param * y32 + 0.3f * y40));
			}
			case 6U: {
				const float vf = voronoi_f1(ux * freq, uy * freq, uz * freq, s.seed);
				return r - std::max(1.0f - amp * std::pow(vf, std::max(s.sharpness, 0.5f)), 0.35f);
			}
			case 7U: {
				const float twist = s.secondary_param * p[2];
				const float c = std::cos(twist);
				const float sn = std::sin(twist);
				const float qx = c * p[0] - sn * p[1];
				const float qy = sn * p[0] + c * p[1];
				const float bx = std::abs(qx) - 0.55f;
				const float by = std::abs(qy) - 0.45f;
				const float bz = std::abs(p[2]) - 0.85f;
				const float out_d = std::sqrt(std::max(bx, 0.0f) * std::max(bx, 0.0f) + std::max(by, 0.0f) * std::max(by, 0.0f) + std::max(bz, 0.0f) * std::max(bz, 0.0f));
				return out_d + std::min(std::max({bx, by, bz}), 0.0f) - amp * 0.15f * fbm(qx * freq, qy * freq, p[2] * freq, oct, s.roughness, s.seed);
			}
			case 8U: {
				const float sep = std::clamp(s.secondary_param * 0.85f, 0.2f, 0.9f);
				const float d1 = std::sqrt((p[0] - sep) * (p[0] - sep) + p[1] * p[1] + p[2] * p[2]) - 0.48f;
				const float d2 = std::sqrt((p[0] + sep) * (p[0] + sep) + p[1] * p[1] + p[2] * p[2]) - (0.48f * std::clamp(s.tertiary_param, 0.3f, 1.0f));
				const float h = std::clamp((p[0] + sep) / (2.0f * sep), 0.0f, 1.0f);
				const float dx_b = (p[0] + sep) - 2.0f * sep * h;
				const float d_bar = std::sqrt(dx_b * dx_b + p[1] * p[1] + p[2] * p[2]) - std::clamp(s.quaternary_param * 0.28f, 0.06f, 0.35f);
				return smin(smin(d1, d2, lobe_blend), d_bar, lobe_blend) - amp * 0.2f * fbm_val;
			}
			case 9U: {
				const float cav = fbm(p[0] * std::max(freq, 1.0f), p[1] * std::max(freq, 1.0f), p[2] * std::max(freq, 1.0f), oct, s.roughness, s.seed + 55U);
				return std::max(r - 1.0f, (amp * 0.55f - 0.1f) - cav);
			}
			case 10U: {
				return (std::abs(p[0]) + std::abs(p[1]) + std::abs(p[2]) - 1.0f) * 0.57735027f - amp * 0.12f * fbm_val;
			}
			case 11U: {
				const float twists = std::max(s.secondary_param * 4.0f, 1.0f);
				const float phi = std::atan2(p[1], p[0]);
				const float pitch = 1.2f / twists;
				const float target_z = (phi / 6.2831853f) * pitch;
				const float dz = std::fmod(p[2] - target_z + 0.5f * pitch + 10.0f * pitch, pitch) - 0.5f * pitch;
				const float qr = std::sqrt(p[0] * p[0] + p[1] * p[1]) - 0.55f;
				const float d_helix = std::sqrt(qr * qr + dz * dz) - std::clamp(s.tertiary_param * 0.3f, 0.08f, 0.32f);
				return std::max(std::abs(p[2]) - 0.9f, d_helix) - amp * 0.15f * fbm_val;
			}
			case 12U: {
				const float core = r - std::clamp(s.secondary_param * 0.6f, 0.25f, 0.65f);
				const float qr = std::sqrt(p[0] * p[0] + p[1] * p[1]) - 0.85f;
				const float ring = std::sqrt(qr * qr + p[2] * p[2]) - std::clamp(s.tertiary_param * 0.18f, 0.04f, 0.22f);
				return smin(core, ring, 0.08f) - amp * 0.15f * fbm_val;
			}
			case 13U: {
				const float sep = std::clamp(s.secondary_param * 0.7f, 0.2f, 0.75f);
				const float d1 = std::sqrt((p[0] - sep) * (p[0] - sep) + p[1] * p[1] + p[2] * p[2]) - 0.45f;
				const float d2 = std::sqrt((p[0] + 0.5f * sep) * (p[0] + 0.5f * sep) + (p[1] - 0.866f * sep) * (p[1] - 0.866f * sep) + p[2] * p[2]) - 0.42f;
				const float d3 = std::sqrt((p[0] + 0.5f * sep) * (p[0] + 0.5f * sep) + (p[1] + 0.866f * sep) * (p[1] + 0.866f * sep) + p[2] * p[2]) - (0.42f * std::clamp(s.tertiary_param, 0.4f, 1.0f));
				return smin(smin(d1, d2, lobe_blend), d3, lobe_blend) - amp * 0.22f * fbm_val;
			}
			case 14U: {
				const float outer_d = r - 1.0f - amp * 0.25f * fbm_val;
				const float inner_d = (0.55f - r) + amp * 0.18f * fbm(p[0] * freq * 1.5f, p[1] * freq * 1.5f, p[2] * freq * 1.5f, oct, s.roughness, s.seed + 19U);
				const float cut = p[0] + p[1] * 0.3f - 0.15f;
				return std::max(std::max(outer_d, inner_d), cut);
			}
			case 15U: {
				const float steps = std::max(s.sharpness * 4.0f, 2.0f);
				const float h_step = std::floor((p[2] + 1.0f) * 0.5f * steps) / steps;
				const float rad_step = std::max(0.35f, 1.0f - 0.55f * h_step);
				return std::max(std::sqrt(p[0] * p[0] + p[1] * p[1]) - rad_step, std::abs(p[2]) - 0.85f) - amp * 0.2f * fbm_val;
			}
			case 16U: {
				const float phi = std::atan2(p[1], p[0]);
				const float theta = std::acos(std::clamp(uz, -1.0f, 1.0f));
				const float f_sp = std::max(freq * 1.5f, 2.0f);
				const float spike = std::pow(std::abs(std::sin(theta * f_sp) * std::cos(phi * f_sp)), std::max(s.sharpness, 1.0f));
				return r - (0.72f + amp * 0.65f * spike + 0.1f * fbm_val);
			}
			case 17U: {
				const float n1 = std::abs(fbm(p[0] * std::max(freq, 1.0f), p[1] * std::max(freq, 1.0f), p[2] * std::max(freq, 1.0f), oct, s.roughness, s.seed));
				const float n2 = std::abs(fbm(p[0] * std::max(freq * 1.6f, 1.5f) + 7.3f, p[1] * std::max(freq * 1.6f, 1.5f) + 7.3f, p[2] * std::max(freq * 1.6f, 1.5f) + 7.3f, oct, s.roughness, s.seed + 33U));
				return std::max(r - 1.05f, std::min(n1, n2) - std::clamp(0.18f + amp * 0.3f, 0.08f, 0.45f));
			}
			case 18U: {
				const float gf = std::max(freq * 1.4f, 2.0f);
				const float g = std::sin(p[0] * gf) * std::cos(p[1] * gf) + std::sin(p[1] * gf) * std::cos(p[2] * gf) + std::sin(p[2] * gf) * std::cos(p[0] * gf);
				return std::max(r - 1.0f, std::abs(g) - std::clamp(0.15f + amp * 0.35f, 0.05f, 0.55f));
			}
			case 19U: {
				const float sf = std::max(freq * 1.4f, 2.0f);
				const float s_p = std::cos(p[0] * sf) + std::cos(p[1] * sf) + std::cos(p[2] * sf);
				return std::max(r - 1.0f, std::abs(s_p) - std::clamp(0.2f + amp * 0.4f, 0.08f, 0.7f));
			}
			case 20U: {
				const float ribs = std::sin(std::atan2(p[1], p[0]) * std::max(freq * 3.0f, 4.0f));
				const float qr = std::sqrt(p[0] * p[0] + p[1] * p[1]) - 0.62f;
				return std::sqrt(qr * qr + p[2] * p[2]) - (0.28f + amp * 0.15f * ribs);
			}
			case 21U: {
				const float flutes = std::cos(std::atan2(p[1], p[0]) * std::max(freq * 3.0f, 5.0f));
				const float rad_col = 0.65f - amp * 0.18f * flutes;
				return std::max(std::sqrt(p[0] * p[0] + p[1] * p[1]) - rad_col, std::abs(p[2]) - 0.9f);
			}
			case 22U: {
				const float vf = voronoi_f1(p[0] * std::max(freq, 1.5f), p[1] * std::max(freq, 1.5f), p[2] * std::max(freq, 1.5f), s.seed);
				return std::max(r - 1.05f, vf - std::clamp(0.35f - amp * 0.25f, 0.1f, 0.5f));
			}
			case 23U: {
				const float d1 = std::sqrt((p[0] - 0.35f) * (p[0] - 0.35f) + (p[1] - 0.15f) * (p[1] - 0.15f) + (p[2] - 0.1f) * (p[2] - 0.1f)) - 0.55f;
				const float d2 = std::sqrt((p[0] + 0.32f) * (p[0] + 0.32f) + (p[1] + 0.25f) * (p[1] + 0.25f) + (p[2] + 0.05f) * (p[2] + 0.05f)) - 0.50f;
				const float d3 = std::sqrt(p[0] * p[0] + (p[1] + 0.35f) * (p[1] + 0.35f) + (p[2] - 0.28f) * (p[2] - 0.28f)) - 0.46f;
				return smin(smin(d1, d2, 0.28f), d3, 0.28f) - amp * 0.2f * fbm_val;
			}
			case 0U:
			default: {
				const float vf = voronoi_f1(ux * freq * (1.2f + s.crater_density), uy * freq * (1.2f + s.crater_density), uz * freq * (1.2f + s.crater_density), s.seed + 97U);
				const float crater = std::pow(std::clamp(1.0f - vf * 1.9f, 0.0f, 1.0f), 2.5f) * s.crater_depth;
				return r - std::max(0.25f, 1.0f + amp * fbm_val - crater);
			}
		}
	}

	[[nodiscard]] static float evaluate_sdf(const GpuComplexShape& s, const std::array<float, 3>& p_in) noexcept {
		const auto p = apply_domain_deforms(s, p_in);
		float d = evaluate_sdf_base(s, p);
		const uint32_t df = s.deform_flags;
		if (df == 0U) return d;

		if ((df & (1U << 4U)) != 0U) {
			const float rf = s.deform_ripple_freq;
			const float ra = s.deform_ripple_amp;
			const float rxy = std::sqrt(p_in[0] * p_in[0] + p_in[1] * p_in[1]);
			d -= ra * std::sin(p_in[2] * rf) * std::cos(rxy * rf * 0.5f);
		}
		if ((df & (1U << 5U)) != 0U && s.deform_terrace_steps >= 1.0f) {
			const float st = s.deform_terrace_steps;
			d = std::floor(d * st + 0.5f) / st;
		}
		if ((df & (1U << 8U)) != 0U && s.deform_fracture_depth > 1e-4f) {
			const float vf = voronoi_f1(p[0] * s.deform_fracture_scale, p[1] * s.deform_fracture_scale, p[2] * s.deform_fracture_scale, s.seed + 777U);
			const float t = std::clamp(vf / 0.14f, 0.0f, 1.0f);
			const float crack = t * t * (3.0f - 2.0f * t);
			d += (1.0f - crack) * s.deform_fracture_depth;
		}
		if ((df & (1U << 7U)) != 0U && s.deform_hollow_thickness > 1e-4f) {
			d = std::abs(d) - s.deform_hollow_thickness * 0.15f;
		}
		return d;
	}

	[[nodiscard]] static std::array<float, 3> compute_sdf_normal(const GpuComplexShape& s, const std::array<float, 3>& p, uint32_t quality) noexcept {
		if (quality == 2U) {
			const float len = std::max(std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]), 1e-6f);
			return {p[0] / len, p[1] / len, p[2] / len};
		}
		const float e = std::max(s.hit_epsilon * 1.5f, 0.0015f);
		if (quality == 1U) {
			const float d0 = evaluate_sdf(s, {p[0] + e, p[1] - e, p[2] - e});
			const float d1 = evaluate_sdf(s, {p[0] - e, p[1] - e, p[2] + e});
			const float d2 = evaluate_sdf(s, {p[0] - e, p[1] + e, p[2] - e});
			const float d3 = evaluate_sdf(s, {p[0] + e, p[1] + e, p[2] + e});
			const float nx = d0 - d1 - d2 + d3;
			const float ny = -d0 - d1 + d2 + d3;
			const float nz = -d0 + d1 - d2 + d3;
			const float len = std::max(std::sqrt(nx * nx + ny * ny + nz * nz), 1e-9f);
			return {nx / len, ny / len, nz / len};
		}
		const float nx = evaluate_sdf(s, {p[0] + e, p[1], p[2]}) - evaluate_sdf(s, {p[0] - e, p[1], p[2]});
		const float ny = evaluate_sdf(s, {p[0], p[1] + e, p[2]}) - evaluate_sdf(s, {p[0], p[1] - e, p[2]});
		const float nz = evaluate_sdf(s, {p[0], p[1], p[2] + e}) - evaluate_sdf(s, {p[0], p[1], p[2] - e});
		const float len = std::max(std::sqrt(nx * nx + ny * ny + nz * nz), 1e-9f);
		return {nx / len, ny / len, nz / len};
	}

	[[nodiscard]] static bool ray_aabb_hit(const std::array<float, 3>& o, const std::array<float, 3>& inv_d, float t_max, const GpuBodyBvhNode& node) noexcept {
		const float tx0 = (node.min_x - o[0]) * inv_d[0];
		const float tx1 = (node.max_x - o[0]) * inv_d[0];
		const float ty0 = (node.min_y - o[1]) * inv_d[1];
		const float ty1 = (node.max_y - o[1]) * inv_d[1];
		const float tz0 = (node.min_z - o[2]) * inv_d[2];
		const float tz1 = (node.max_z - o[2]) * inv_d[2];
		const float t_enter = std::max({std::min(tx0, tx1), std::min(ty0, ty1), std::min(tz0, tz1), 0.0f});
		const float t_exit = std::min({std::max(tx0, tx1), std::max(ty0, ty1), std::max(tz0, tz1), t_max});
		return t_exit >= t_enter;
	}

	[[nodiscard]] static bool ray_triangle_hit(
		const std::array<float, 3>& orig,
		const std::array<float, 3>& dir,
		const GpuMeshTriangle& tri,
		float t_max,
		float& out_t
	) noexcept {
		const float e1x = tri.v1_x - tri.v0_x;
		const float e1y = tri.v1_y - tri.v0_y;
		const float e1z = tri.v1_z - tri.v0_z;
		const float e2x = tri.v2_x - tri.v0_x;
		const float e2y = tri.v2_y - tri.v0_y;
		const float e2z = tri.v2_z - tri.v0_z;
		const float px = dir[1] * e2z - dir[2] * e2y;
		const float py = dir[2] * e2x - dir[0] * e2z;
		const float pz = dir[0] * e2y - dir[1] * e2x;
		const float det = e1x * px + e1y * py + e1z * pz;
		if (std::abs(det) < 1e-8f) return false;
		const float inv_det = 1.0f / det;
		const float tx = orig[0] - tri.v0_x;
		const float ty = orig[1] - tri.v0_y;
		const float tz = orig[2] - tri.v0_z;
		const float u = (tx * px + ty * py + tz * pz) * inv_det;
		if (u < 0.0f || u > 1.0f) return false;
		const float qx = ty * e1z - tz * e1y;
		const float qy = tz * e1x - tx * e1z;
		const float qz = tx * e1y - ty * e1x;
		const float v = (dir[0] * qx + dir[1] * qy + dir[2] * qz) * inv_det;
		if (v < 0.0f || u + v > 1.0f) return false;
		const float t = (e2x * qx + e2y * qy + e2z * qz) * inv_det;
		if (t > 1e-5f && t < t_max) {
			out_t = t;
			return true;
		}
		return false;
	}

public:
	static void append_mesh_bvh(
		const Dynamics::ComplexMeshData& mesh,
		std::vector<GpuMeshTriangle>& out_triangles,
		std::vector<GpuBodyBvhNode>& out_nodes,
		uint32_t& out_bvh_root,
		uint32_t& out_triangle_count
	) {
		if (mesh.empty()) {
			out_bvh_root = 0U;
			out_triangle_count = 0U;
			return;
		}
		struct TriBuild {
			GpuMeshTriangle tri{};
			std::array<float, 3> bmin{};
			std::array<float, 3> bmax{};
			std::array<float, 3> centroid{};
		};
		std::vector<TriBuild> items;
		items.reserve(mesh.indices.size());
		for (const auto& idx : mesh.indices) {
			if (idx[0] >= mesh.vertices.size() || idx[1] >= mesh.vertices.size() || idx[2] >= mesh.vertices.size()) continue;
			const auto& v0 = mesh.vertices[idx[0]];
			const auto& v1 = mesh.vertices[idx[1]];
			const auto& v2 = mesh.vertices[idx[2]];
			const float e1x = v1[0] - v0[0], e1y = v1[1] - v0[1], e1z = v1[2] - v0[2];
			const float e2x = v2[0] - v0[0], e2y = v2[1] - v0[1], e2z = v2[2] - v0[2];
			float nx = e1y * e2z - e1z * e2y;
			float ny = e1z * e2x - e1x * e2z;
			float nz = e1x * e2y - e1y * e2x;
			const float nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
			if (nlen > 1e-8f) {
				nx /= nlen; ny /= nlen; nz /= nlen;
			} else {
				nx = 0.0f; ny = 0.0f; nz = 1.0f;
			}
			TriBuild tb;
			tb.tri = GpuMeshTriangle{v0[0], v0[1], v0[2], 0.0f, v1[0], v1[1], v1[2], 0.0f, v2[0], v2[1], v2[2], 0.0f, nx, ny, nz, 0.0f};
			for (size_t c = 0; c < 3; ++c) {
				tb.bmin[c] = std::min({v0[c], v1[c], v2[c]}) - 1e-4f;
				tb.bmax[c] = std::max({v0[c], v1[c], v2[c]}) + 1e-4f;
				tb.centroid[c] = (v0[c] + v1[c] + v2[c]) / 3.0f;
			}
			items.push_back(tb);
		}
		if (items.empty()) {
			out_bvh_root = 0U;
			out_triangle_count = 0U;
			return;
		}
		const uint32_t tri_base = static_cast<uint32_t>(out_triangles.size());
		out_triangle_count = static_cast<uint32_t>(items.size());
		out_bvh_root = static_cast<uint32_t>(out_nodes.size());
		const size_t max_new_nodes = items.size() * 2U;
		out_nodes.resize(out_bvh_root + max_new_nodes);

		struct Frame {
			size_t begin;
			size_t end;
			uint32_t node_idx;
		};
		std::array<Frame, 64> stack{};
		size_t sp = 0;
		uint32_t next_node = out_bvh_root + 1U;
		stack[sp++] = Frame{0, items.size(), out_bvh_root};

		while (sp > 0) {
			const Frame f = stack[--sp];
			GpuBodyBvhNode& node = out_nodes[f.node_idx];
			std::array<float, 3> bmin = items[f.begin].bmin;
			std::array<float, 3> bmax = items[f.begin].bmax;
			std::array<float, 3> cmin = items[f.begin].centroid;
			std::array<float, 3> cmax = items[f.begin].centroid;
			for (size_t k = f.begin + 1; k < f.end; ++k) {
				for (size_t c = 0; c < 3; ++c) {
					bmin[c] = std::min(bmin[c], items[k].bmin[c]);
					bmax[c] = std::max(bmax[c], items[k].bmax[c]);
					cmin[c] = std::min(cmin[c], items[k].centroid[c]);
					cmax[c] = std::max(cmax[c], items[k].centroid[c]);
				}
			}
			node.min_x = bmin[0]; node.min_y = bmin[1]; node.min_z = bmin[2];
			node.max_x = bmax[0]; node.max_y = bmax[1]; node.max_z = bmax[2];
			const size_t count = f.end - f.begin;
			if (count == 1) {
				node.left_or_first = tri_base + static_cast<uint32_t>(f.begin);
				node.count_or_right = kBvhLeafFlag | 1U;
				continue;
			}
			size_t axis = 0;
			float span = cmax[0] - cmin[0];
			if ((cmax[1] - cmin[1]) > span) { axis = 1; span = cmax[1] - cmin[1]; }
			if ((cmax[2] - cmin[2]) > span) { axis = 2; }
			const size_t mid = f.begin + count / 2;
			std::nth_element(items.begin() + static_cast<std::ptrdiff_t>(f.begin), items.begin() + static_cast<std::ptrdiff_t>(mid), items.begin() + static_cast<std::ptrdiff_t>(f.end), [axis](const TriBuild& a, const TriBuild& b) noexcept {
				return a.centroid[axis] < b.centroid[axis];
			});
			const uint32_t left_idx = next_node++;
			const uint32_t right_idx = next_node++;
			node.left_or_first = left_idx;
			node.count_or_right = right_idx;
			if (sp + 2 <= stack.size()) {
				stack[sp++] = Frame{mid, f.end, right_idx};
				stack[sp++] = Frame{f.begin, mid, left_idx};
			}
		}
		out_nodes.resize(next_node);
		out_triangles.reserve(out_triangles.size() + items.size());
		for (const auto& it : items) {
			out_triangles.push_back(it.tri);
		}
	}

	[[nodiscard]] static ComplexHitResult intersect_complex_body(
		const GpuComplexShape& shape,
		const ComplexSceneGpuData& scene,
		const std::array<double, 3>& local_origin,
		const std::array<double, 3>& local_dir,
		double scale_a,
		double scale_b,
		double scale_c,
		double coverage,
		bool low_power_mode,
		double max_dist
	) noexcept {
		ComplexHitResult res;
		const double sa = scale_a * static_cast<double>(shape.axis_scale_x);
		const double sb = scale_b * static_cast<double>(shape.axis_scale_y);
		const double sc = scale_c * static_cast<double>(shape.axis_scale_z);
		const double br = static_cast<double>(std::max(shape.bound_radius, 0.2f));
		const double ba = sa * br, bb = sb * br, bc = sc * br;
		const double inv_ba2 = 1.0 / (ba * ba), inv_bb2 = 1.0 / (bb * bb), inv_bc2 = 1.0 / (bc * bc);

		const double A = local_dir[0] * local_dir[0] * inv_ba2 + local_dir[1] * local_dir[1] * inv_bb2 + local_dir[2] * local_dir[2] * inv_bc2;
		const double B = 2.0 * (local_origin[0] * local_dir[0] * inv_ba2 + local_origin[1] * local_dir[1] * inv_bb2 + local_origin[2] * local_dir[2] * inv_bc2);
		const double C = local_origin[0] * local_origin[0] * inv_ba2 + local_origin[1] * local_origin[1] * inv_bb2 + local_origin[2] * local_origin[2] * inv_bc2 - 1.0;
		const double discr = B * B - 4.0 * A * C;
		if (!(A > 1e-300) || !(discr >= 0.0)) return res;

		const double sqrt_d = std::sqrt(discr);
		const double t_enter = std::max((-B - sqrt_d) / (2.0 * A), 1e-9);
		const double t_exit = std::min((-B + sqrt_d) / (2.0 * A), max_dist);
		if (t_exit <= t_enter) return res;

		uint32_t eff_mode = shape.render_mode;
		if (low_power_mode) {
			eff_mode = 3U;
		} else if (eff_mode == 0U) {
			if (coverage < static_cast<double>(shape.lod_proxy_pixel_threshold)) {
				eff_mode = 3U;
			} else if (coverage < static_cast<double>(shape.lod_full_pixel_threshold)) {
				eff_mode = 2U;
			} else {
				eff_mode = 1U;
			}
		}

		if (eff_mode == 3U) {
			res.hit = true;
			res.t = t_enter;
			res.local_pos = {local_origin[0] + t_enter * local_dir[0], local_origin[1] + t_enter * local_dir[1], local_origin[2] + t_enter * local_dir[2]};
			double nx = res.local_pos[0] * inv_ba2, ny = res.local_pos[1] * inv_bb2, nz = res.local_pos[2] * inv_bc2;
			const double nl = std::max(std::sqrt(nx * nx + ny * ny + nz * nz), 1e-12);
			res.local_normal = {nx / nl, ny / nl, nz / nl};
			return res;
		}

		const std::array<float, 3> norm_o{
			static_cast<float>(local_origin[0] / sa),
			static_cast<float>(local_origin[1] / sb),
			static_cast<float>(local_origin[2] / sc)
		};
		const std::array<float, 3> scaled_d{
			static_cast<float>(local_dir[0] / sa),
			static_cast<float>(local_dir[1] / sb),
			static_cast<float>(local_dir[2] / sc)
		};
		const float d_scale = std::sqrt(scaled_d[0] * scaled_d[0] + scaled_d[1] * scaled_d[1] + scaled_d[2] * scaled_d[2]);
		if (d_scale <= 1e-12f) return res;
		const std::array<float, 3> norm_d{scaled_d[0] / d_scale, scaled_d[1] / d_scale, scaled_d[2] / d_scale};
		const float tn_enter = static_cast<float>(t_enter) * d_scale;
		const float tn_exit = static_cast<float>(t_exit) * d_scale;

		if (shape.source_type == 1U && shape.mesh_triangle_count > 0U && shape.mesh_bvh_root < scene.bvh_nodes.size()) {
			const std::array<float, 3> inv_nd{
				(std::abs(norm_d[0]) > 1e-12f) ? (1.0f / norm_d[0]) : ((norm_d[0] >= 0.0f) ? 1e12f : -1e12f),
				(std::abs(norm_d[1]) > 1e-12f) ? (1.0f / norm_d[1]) : ((norm_d[1] >= 0.0f) ? 1e12f : -1e12f),
				(std::abs(norm_d[2]) > 1e-12f) ? (1.0f / norm_d[2]) : ((norm_d[2] >= 0.0f) ? 1e12f : -1e12f)
			};
			float best_tn = tn_exit;
			std::array<float, 3> best_n{0.0f, 0.0f, 1.0f};
			bool tri_hit = false;
			std::array<uint32_t, 16> stack{};
			size_t sp = 0;
			if (ray_aabb_hit(norm_o, inv_nd, best_tn, scene.bvh_nodes[shape.mesh_bvh_root])) {
				stack[sp++] = shape.mesh_bvh_root;
			}
			while (sp > 0) {
				const GpuBodyBvhNode& node = scene.bvh_nodes[stack[--sp]];
				if ((node.count_or_right & kBvhLeafFlag) != 0U) {
					if (node.left_or_first < scene.triangles.size()) {
						float th = 0.0f;
						const auto& tri = scene.triangles[node.left_or_first];
						if (ray_triangle_hit(norm_o, norm_d, tri, best_tn, th)) {
							best_tn = th;
							best_n = {tri.n_x, tri.n_y, tri.n_z};
							tri_hit = true;
						}
					}
				} else if (sp + 2 <= stack.size()) {
					if (ray_aabb_hit(norm_o, inv_nd, best_tn, scene.bvh_nodes[node.left_or_first])) {
						stack[sp++] = node.left_or_first;
					}
					if (ray_aabb_hit(norm_o, inv_nd, best_tn, scene.bvh_nodes[node.count_or_right])) {
						stack[sp++] = node.count_or_right;
					}
				}
			}
			if (tri_hit) {
				res.hit = true;
				res.t = static_cast<double>(best_tn) / static_cast<double>(d_scale);
				res.local_pos = {local_origin[0] + res.t * local_dir[0], local_origin[1] + res.t * local_dir[1], local_origin[2] + res.t * local_dir[2]};
				double nx = static_cast<double>(best_n[0]) / sa, ny = static_cast<double>(best_n[1]) / sb, nz = static_cast<double>(best_n[2]) / sc;
				const double nl = std::max(std::sqrt(nx * nx + ny * ny + nz * nz), 1e-12);
				res.local_normal = {nx / nl, ny / nl, nz / nl};
			}
			return res;
		}

		const uint32_t steps = (eff_mode == 2U) ? 10U : std::clamp(shape.max_raymarch_steps, 8U, 32U);
		const uint32_t n_qual = (eff_mode == 2U) ? std::max(shape.normal_quality, 1U) : shape.normal_quality;
		const float relax = std::clamp(shape.step_relaxation, 0.2f, 1.0f);
		const float eps = std::clamp(shape.hit_epsilon, 0.0001f, 0.05f);

		float t_curr = tn_enter;
		float d_prev = evaluate_sdf(shape, {norm_o[0] + t_curr * norm_d[0], norm_o[1] + t_curr * norm_d[1], norm_o[2] + t_curr * norm_d[2]});
		float t_prev = t_curr;
		bool found = false;

		if (d_prev <= eps) {
			found = true;
		} else {
			for (uint32_t i = 0; i < steps; ++i) {
				const float step_len = std::max(d_prev * relax, eps * 2.0f);
				t_prev = t_curr;
				t_curr += step_len;
				if (t_curr > tn_exit) break;
				const float d_curr = evaluate_sdf(shape, {norm_o[0] + t_curr * norm_d[0], norm_o[1] + t_curr * norm_d[1], norm_o[2] + t_curr * norm_d[2]});
				if (d_curr <= eps) {
					float lo = t_prev;
					float hi = t_curr;
					for (int b = 0; b < 4; ++b) {
						const float mid = 0.5f * (lo + hi);
						const float dm = evaluate_sdf(shape, {norm_o[0] + mid * norm_d[0], norm_o[1] + mid * norm_d[1], norm_o[2] + mid * norm_d[2]});
						if (dm <= 0.0f) hi = mid;
						else lo = mid;
					}
					t_curr = 0.5f * (lo + hi);
					found = true;
					break;
				}
				d_prev = d_curr;
			}
		}

		if (found) {
			res.hit = true;
			res.t = static_cast<double>(t_curr) / static_cast<double>(d_scale);
			res.local_pos = {local_origin[0] + res.t * local_dir[0], local_origin[1] + res.t * local_dir[1], local_origin[2] + res.t * local_dir[2]};
			const std::array<float, 3> p_hit{norm_o[0] + t_curr * norm_d[0], norm_o[1] + t_curr * norm_d[1], norm_o[2] + t_curr * norm_d[2]};
			const auto n_norm = compute_sdf_normal(shape, p_hit, n_qual);
			double nx = static_cast<double>(n_norm[0]) / sa, ny = static_cast<double>(n_norm[1]) / sb, nz = static_cast<double>(n_norm[2]) / sc;
			const double nl = std::max(std::sqrt(nx * nx + ny * ny + nz * nz), 1e-12);
			res.local_normal = {nx / nl, ny / nl, nz / nl};
		}
		return res;
	}
};

}
