#pragma once

#include "relativistic/render/gpu_types.hpp"
#include "relativistic/optics/textures/earth_texture_catalog.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Relativistic::Render {

struct SurfaceShadingState {
	std::array<float, 3> color{0.0f, 0.0f, 0.0f};
	std::array<float, 3> emissive{0.0f, 0.0f, 0.0f};
	bool city_lights{false};
	float city_speckle{0.0f};
	float layer_cover{0.0f};
};

class BodySurfaceShading {
private:
	[[nodiscard]] static float smooth_step(float edge0, float edge1, float x) noexcept {
		const float t = std::clamp((x - edge0) / std::max(edge1 - edge0, 1e-6f), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	[[nodiscard]] static float hash3_scalar(int32_t x, int32_t y, int32_t z, uint32_t seed) noexcept {
		uint32_t h = static_cast<uint32_t>(x) * 374761393U + static_cast<uint32_t>(y) * 668265263U + static_cast<uint32_t>(z) * 2147483647U + seed * 1274126177U;
		h ^= h >> 16;
		h *= 0x7feb352dU;
		h ^= h >> 15;
		h *= 0x846ca68bU;
		h ^= h >> 16;
		return static_cast<float>(h & 0x00FFFFFFU) * (1.0f / 16777216.0f);
	}

	static void voronoi_3d(float x, float y, float z, uint32_t seed, float& out_f1, float& out_f2) noexcept {
		const int32_t ix = static_cast<int32_t>(std::floor(x));
		const int32_t iy = static_cast<int32_t>(std::floor(y));
		const int32_t iz = static_cast<int32_t>(std::floor(z));
		float f1 = 1.0e9f;
		float f2 = 1.0e9f;
		for (int32_t dz = -1; dz <= 1; ++dz) {
			for (int32_t dy = -1; dy <= 1; ++dy) {
				for (int32_t dx = -1; dx <= 1; ++dx) {
					const int32_t cx = ix + dx;
					const int32_t cy = iy + dy;
					const int32_t cz = iz + dz;
					const float ox = static_cast<float>(cx) + hash3_scalar(cx, cy, cz, seed);
					const float oy = static_cast<float>(cy) + hash3_scalar(cx, cy, cz, seed + 131U);
					const float oz = static_cast<float>(cz) + hash3_scalar(cx, cy, cz, seed + 263U);
					const float ddx = ox - x;
					const float ddy = oy - y;
					const float ddz = oz - z;
					const float d = std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz);
					if (d < f1) {
						f2 = f1;
						f1 = d;
					} else if (d < f2) {
						f2 = d;
					}
				}
			}
		}
		out_f1 = f1;
		out_f2 = f2;
	}

	template <typename Noise>
	[[nodiscard]] static float pattern_value(
		uint32_t pattern,
		float px, float py, float pz,
		float theta, float phi,
		float scale, int octaves, uint32_t raw_seed
	) noexcept {
		const bool packed = ((raw_seed & 0xF0000000U) == 0xA0000000U) || ((raw_seed & 0xF0000000U) == 0xB0000000U);
		const uint32_t seed = packed ? (raw_seed & 0xFFFU) : raw_seed;
		const float warp_amount = packed ? (static_cast<float>((raw_seed >> 12U) & 0xFU) * 0.2f) : 0.0f;
		const uint32_t aniso_bits = packed ? ((raw_seed >> 20U) & 0xFU) : 4U;
		const float aniso = std::pow(2.0f, (static_cast<float>(aniso_bits) - 4.0f) * 0.25f);

		float wx = px * aniso;
		float wy = py * aniso;
		float wz = pz / std::max(aniso, 0.1f);

		const float qx0 = wx * scale + static_cast<float>(seed % 977U) * 0.731f;
		const float qy0 = wy * scale - static_cast<float>(seed % 613U) * 0.417f;
		const float qz0 = wz * scale + static_cast<float>(seed % 389U) * 0.293f;

		float qx = qx0;
		float qy = qy0;
		float qz = qz0;
		if (warp_amount > 0.0f) {
			const float dwx = Noise::fbm(qx0 * 0.7f + 3.1f, qy0 * 0.7f - 1.7f, qz0 * 0.7f + 5.3f, std::min(octaves, 4), 0.55f);
			const float dwy = Noise::fbm(qx0 * 0.7f - 4.3f, qy0 * 0.7f + 2.9f, qz0 * 0.7f - 2.1f, std::min(octaves, 4), 0.55f);
			const float dwz = Noise::fbm(qx0 * 0.7f + 1.9f, qy0 * 0.7f + 6.1f, qz0 * 0.7f - 3.7f, std::min(octaves, 4), 0.55f);
			qx += dwx * warp_amount;
			qy += dwy * warp_amount;
			qz += dwz * warp_amount;
		}

		const auto fbm = [&](float multiplier, int count, float roughness, float offset) noexcept {
			return Noise::fbm(qx * multiplier + offset, qy * multiplier + offset, qz * multiplier + offset, count, roughness);
		};

		switch (pattern) {
			case 1U: {
				const float r = 1.0f - std::abs(fbm(1.0f, octaves, 0.5f, 0.0f));
				return r * r;
			}
			case 2U:
				return std::abs(fbm(1.0f, octaves, 0.5f, 0.0f));
			case 3U:
				return 0.5f + 0.5f * std::sin(theta * scale * 2.0f + fbm(1.0f, octaves, 0.5f, 0.0f) * 2.0f);
			case 4U:
				return 0.5f + 0.5f * std::sin(phi * scale + fbm(1.0f, octaves, 0.5f, 0.0f) * 2.0f);
			case 5U: {
				const float n = 0.5f + 0.5f * fbm(4.0f, 2, 0.5f, 0.0f);
				return smooth_step(0.55f, 1.0f, n);
			}
			case 6U: {
				const float c = 0.5f + 0.5f * fbm(1.0f, octaves, 0.5f, 0.0f);
				return std::clamp(smooth_step(0.55f, 0.62f, c) - 0.6f * smooth_step(0.62f, 0.85f, c), 0.0f, 1.0f);
			}
			case 7U: {
				const float n = fbm(1.0f, octaves, 0.5f, 0.0f);
				return std::pow(std::clamp(1.0f - std::abs(n) * 2.2f, 0.0f, 1.0f), 6.0f);
			}
			case 8U:
				return 0.5f + 0.5f * std::sin((phi + theta) * scale * 0.5f + fbm(1.0f, octaves, 0.5f, 0.0f) * 6.0f);
			case 9U: {
				const float warp = fbm(0.5f, 2, 0.5f, 0.0f);
				return 0.5f + 0.5f * fbm(1.0f, octaves, 0.55f, warp * 1.5f);
			}
			case 10U: {
				float f1 = 0.0f;
				float f2 = 0.0f;
				voronoi_3d(qx * 0.6f, qy * 0.6f, qz * 0.6f, seed, f1, f2);
				return std::clamp(1.0f - f1 * 1.25f, 0.0f, 1.0f);
			}
			case 11U: {
				float f1 = 0.0f;
				float f2 = 0.0f;
				voronoi_3d(qx * 0.6f, qy * 0.6f, qz * 0.6f, seed, f1, f2);
				return std::clamp(1.0f - smooth_step(0.02f, 0.22f, f2 - f1), 0.0f, 1.0f);
			}
			case 12U: {
				const float w1 = fbm(0.65f, std::min(octaves, 4), 0.55f, 0.0f);
				const float w2 = Noise::fbm(qx * 1.2f + w1 * 2.4f, qy * 1.2f - w1 * 2.4f, qz * 1.2f + w1 * 1.8f, octaves, 0.58f);
				return std::clamp(0.5f + 0.5f * w2, 0.0f, 1.0f);
			}
			case 13U: {
				float f1 = 0.0f;
				float f2 = 0.0f;
				voronoi_3d(qx * 0.35f, qy * 0.35f, qz * 0.35f, seed + 71U, f1, f2);
				const float swirl = std::exp(-f1 * 3.5f);
				const float angle = phi * 3.0f + f1 * 14.0f + fbm(1.2f, 3, 0.5f, 0.0f) * 3.0f;
				return std::clamp(swirl * (0.6f + 0.4f * std::sin(angle)), 0.0f, 1.0f);
			}
			case 14U: {
				const float u = phi * scale * 0.45f;
				const float v = (theta - 1.57079633f) * scale * 0.45f;
				const float hx = std::abs(std::sin(u));
				const float hy = std::abs(std::sin(0.5f * u + 0.8660254f * v));
				const float hz = std::abs(std::sin(-0.5f * u + 0.8660254f * v));
				const float hex = std::min({hx, hy, hz});
				return 1.0f - smooth_step(0.05f, 0.14f, hex);
			}
			case 15U: {
				const float gx = std::abs(qx - std::round(qx));
				const float gy = std::abs(qy - std::round(qy));
				const float gz = std::abs(qz - std::round(qz));
				const float grid = std::min({gx, gy, gz});
				const float mask_n = 0.5f + 0.5f * fbm(0.35f, 2, 0.5f, 11.0f);
				return (1.0f - smooth_step(0.03f, 0.09f, grid)) * smooth_step(0.35f, 0.65f, mask_n);
			}
			case 16U: {
				const float elev = 0.5f + 0.5f * fbm(0.8f, octaves, 0.52f, 0.0f);
				return smooth_step(0.46f, 0.52f, elev) * 0.5f + smooth_step(0.55f, 0.85f, elev) * 0.5f;
			}
			case 17U: {
				const float a = std::abs(fbm(1.0f, octaves, 0.55f, 0.0f));
				const float b = std::abs(fbm(1.8f, std::max(octaves - 1, 1), 0.5f, 17.3f));
				return std::pow(std::clamp(1.0f - std::min(a, b) * 3.0f, 0.0f, 1.0f), 4.0f);
			}
			case 18U: {
				const float curtain = std::sin(phi * scale * 0.8f + fbm(0.6f, 3, 0.5f, 0.0f) * 5.0f);
				const float ripple = 0.5f + 0.5f * std::sin(theta * scale * 2.5f + fbm(1.5f, 2, 0.5f, 7.0f) * 3.0f);
				return std::clamp(std::pow(std::abs(curtain), 2.0f) * ripple, 0.0f, 1.0f);
			}
			case 19U: {
				const float n1 = std::abs(fbm(1.1f, octaves, 0.52f, 0.0f));
				const float n2 = std::abs(fbm(1.3f, octaves, 0.52f, 23.7f));
				const float web = std::exp(-6.0f * n1) + std::exp(-6.0f * n2);
				return std::clamp(web * 0.6f, 0.0f, 1.0f);
			}
			default:
				return 0.5f + 0.5f * fbm(1.0f, octaves, 0.5f, 0.0f);
		}
	}

	[[nodiscard]] static float mask_value(uint32_t mask, float cos_theta, float sun_facing, float view_dot_n, float width) noexcept {
		switch (mask) {
			case 1U: return smooth_step(1.0f - width, 1.0f, std::abs(cos_theta));
			case 2U: return 1.0f - smooth_step(0.0f, width, std::abs(cos_theta));
			case 3U: return smooth_step(-0.5f * width, 0.5f * width, cos_theta);
			case 4U: return 1.0f - smooth_step(-0.5f * width, 0.5f * width, cos_theta);
			case 5U: return smooth_step(-0.5f * width, 0.5f * width, sun_facing);
			case 6U: return 1.0f - smooth_step(-0.5f * width, 0.5f * width, sun_facing);
			case 7U: {
				const float lat = std::abs(cos_theta);
				return smooth_step(0.2f, 0.4f, lat) * (1.0f - smooth_step(0.75f - width * 0.3f, 0.9f, lat));
			}
			case 8U: return 1.0f - smooth_step(0.0f, std::max(width, 0.05f), std::abs(sun_facing));
			case 9U: {
				const float polar_dist = 1.0f - std::abs(cos_theta);
				return std::exp(-std::pow((polar_dist - 0.14f) / std::max(width * 0.25f, 0.02f), 2.0f));
			}
			case 10U: return std::pow(1.0f - std::clamp(view_dot_n, 0.0f, 1.0f), std::max(1.0f / std::max(width, 0.1f), 0.5f));
			default: return 1.0f;
		}
	}

	[[nodiscard]] static float blend_channel(uint32_t blend, float base, float layer, float amount) noexcept {
		switch (blend) {
			case 1U:
				return base + layer * amount;
			case 2U:
				return base + (base * layer - base) * amount;
			case 3U:
				return base + ((1.0f - (1.0f - base) * (1.0f - layer)) - base) * amount;
			case 4U: {
				const float result = (base < 0.5f)
					? 2.0f * base * layer
					: 1.0f - 2.0f * (1.0f - base) * (1.0f - layer);
				return base + (result - base) * amount;
			}
			case 5U:
				return std::max(base - layer * amount, 0.0f);
			case 6U:
				return base + (std::min(base, layer) - base) * amount;
			case 7U:
				return base + (std::max(base, layer) - base) * amount;
			case 8U: {
				const float dodged = (layer >= 0.999f) ? 1.0f : std::min(1.0f, base / std::max(1.0f - layer, 1e-4f));
				return base + (dodged - base) * amount;
			}
			case 9U:
				return base + (std::abs(base - layer) - base) * amount;
			default:
				return base + (layer - base) * amount;
		}
	}

	[[nodiscard]] static std::array<float, 3> sample_palette(const GpuBodyData& body, float t_raw, bool stepped) noexcept {
		const uint32_t count = std::min<uint32_t>(body.palette_stop_count, static_cast<uint32_t>(kMaxPaletteStops));
		if (count == 0U) return {0.5f, 0.5f, 0.5f};
		const float t = std::clamp(t_raw, 0.0f, 1.0f);
		float prev_pos = 0.0f;
		std::array<float, 3> prev_col{body.palette_stops[0].color[0], body.palette_stops[0].color[1], body.palette_stops[0].color[2]};
		bool has_prev = false;
		for (uint32_t i = 0; i < count; ++i) {
			if (body.palette_stops[i].enabled == 0U) continue;
			const float end_pos = body.palette_stops[i].cumulative_pos;
			const std::array<float, 3> cur_col{body.palette_stops[i].color[0], body.palette_stops[i].color[1], body.palette_stops[i].color[2]};
			if (stepped) {
				if (t <= end_pos || i + 1U == count) return cur_col;
				prev_pos = end_pos;
			} else {
				const float mid_pos = 0.5f * (prev_pos + end_pos);
				if (!has_prev) {
					if (t <= mid_pos) return cur_col;
					prev_col = cur_col;
					prev_pos = mid_pos;
					has_prev = true;
				} else {
					if (t <= mid_pos) {
						const float lt = std::clamp((t - prev_pos) / std::max(mid_pos - prev_pos, 1e-5f), 0.0f, 1.0f);
						return {
							prev_col[0] + (cur_col[0] - prev_col[0]) * lt,
							prev_col[1] + (cur_col[1] - prev_col[1]) * lt,
							prev_col[2] + (cur_col[2] - prev_col[2]) * lt
						};
					}
					prev_col = cur_col;
					prev_pos = mid_pos;
				}
			}
		}
		return prev_col;
	}

	[[nodiscard]] static std::array<float, 3> apply_hsv_grade(const std::array<float, 3>& rgb, float hue_rad, float sat_scale, float bright_scale, float contrast_val) noexcept {
		std::array<float, 3> c{
			std::max((rgb[0] - 0.5f) * contrast_val + 0.5f, 0.0f),
			std::max((rgb[1] - 0.5f) * contrast_val + 0.5f, 0.0f),
			std::max((rgb[2] - 0.5f) * contrast_val + 0.5f, 0.0f)
		};
		const float luma = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
		for (float& ch : c) {
			ch = std::max(luma + (ch - luma) * sat_scale, 0.0f);
		}
		if (std::abs(hue_rad) > 1e-4f) {
			const float ch = std::cos(hue_rad);
			const float sh = std::sin(hue_rad);
			constexpr float k = 0.57735027f;
			const float k_dot_c = k * (c[0] + c[1] + c[2]);
			const std::array<float, 3> cross_kc{
				k * (c[2] - c[1]),
				k * (c[0] - c[2]),
				k * (c[1] - c[0])
			};
			for (size_t i = 0; i < 3; ++i) {
				c[i] = std::max(c[i] * ch + cross_kc[i] * sh + k * k_dot_c * (1.0f - ch), 0.0f);
			}
		}
		return {c[0] * bright_scale, c[1] * bright_scale, c[2] * bright_scale};
	}

public:
	template <typename Noise>
	static void apply(
		const GpuBodyData& body,
		uint32_t texture_mode,
		float theta,
		float phi,
		float time,
		float sun_facing,
		SurfaceShadingState& state,
		float view_dot_n = 1.0f
	) noexcept {
		const float cos_theta = std::cos(theta);
		const float sin_theta = std::sin(theta);
		const float detail = static_cast<float>(std::max(body.texture_detail_scale, 0.02));
		const float noise_scale = static_cast<float>(std::max(body.noise_scale, 0.05)) * detail;
		const std::array<float, 3> tertiary{
			static_cast<float>(body.color_tertiary[0]),
			static_cast<float>(body.color_tertiary[1]),
			static_cast<float>(body.color_tertiary[2])
		};

		const bool is_photo = Optics::is_photographic_surface_mode(texture_mode);
		if (!is_photo && body.palette_enabled != 0U && body.palette_stop_count > 0U) {
			const uint32_t pmode = body.palette_mapping_mode;
			const float p_scale = std::max(body.palette_gradient_scale, 0.1f);
			const float p_off = body.palette_gradient_offset;
			const float px = sin_theta * std::cos(phi) * p_scale;
			const float py = sin_theta * std::sin(phi) * p_scale;
			const float pz = cos_theta * p_scale;
			const float n_p = Noise::fbm(px + static_cast<float>(body.palette_seed % 97U) * 0.37f, py, pz, 4, static_cast<float>(std::clamp(body.noise_roughness, 0.05, 1.0)));
			const float n_s = Noise::fbm(px * 2.1f + 7.0f, py * 2.1f - 3.0f, pz * 2.1f + 5.0f, 3, 0.55f);
			float t_pal = 0.5f;
			bool stepped = (pmode == 2U);
			if (pmode == 1U || pmode == 2U || pmode == 3U) {
				t_pal = std::clamp(0.5f + 0.5f * n_p + 0.15f * n_s, 0.0f, 1.0f);
			} else if (pmode == 4U) {
				t_pal = std::abs(cos_theta) + 0.12f * n_p;
			} else if (pmode == 5U) {
				t_pal = 1.0f - std::abs(n_p);
			} else if (pmode == 6U) {
				float f1 = 0.0f;
				float f2 = 0.0f;
				voronoi_3d(px * 0.8f, py * 0.8f, pz * 0.8f, body.palette_seed, f1, f2);
				t_pal = std::clamp(f1 * 0.85f + 0.15f * n_s, 0.0f, 1.0f);
				stepped = true;
			} else if (pmode == 7U) {
				t_pal = std::clamp(0.5f + 0.5f * n_p + 0.18f * (1.0f - std::abs(cos_theta)), 0.0f, 1.0f);
			}
			if (body.palette_color_jitter > 1e-4f) {
				t_pal += body.palette_color_jitter * 0.25f * n_s;
			}
			const float t_wrapped = (t_pal + p_off) - std::floor(t_pal + p_off);
			const auto pal_col = apply_hsv_grade(sample_palette(body, t_wrapped, stepped), body.palette_hue_shift_rad, body.palette_saturation_scale, body.palette_brightness_scale, body.palette_contrast);
			const float blend_w = std::clamp(body.palette_blend_with_base, 0.0f, 1.0f);
			for (size_t c = 0; c < 3; ++c) {
				state.color[c] = state.color[c] * (1.0f - blend_w) + pal_col[c] * blend_w;
			}
		}

		if (texture_mode != 8U && !is_photo) {
			const float polar_strength = static_cast<float>(std::clamp(body.polar_cap_strength, 0.0, 1.0));
			if (polar_strength > 0.0f) {
				const float weight = std::pow(std::abs(cos_theta), 3.0f) * polar_strength;
				for (size_t c = 0; c < 3; ++c) {
					state.color[c] = state.color[c] * (1.0f - weight) + tertiary[c] * weight;
				}
			}
			if (body.ring_system_enabled > 0.5) {
				const float band = std::pow(std::clamp(1.0f - std::abs(theta - 1.57079633f) * 3.5f, 0.0f, 1.0f), 2.0f) * 0.35f;
				for (size_t c = 0; c < 3; ++c) {
					state.color[c] *= (1.0f - band);
				}
			}
		}
		if (body.surf_fresnel_rim_strength > 1e-4f) {
			const float rim = std::pow(1.0f - std::clamp(view_dot_n, 0.0f, 1.0f), 3.0f) * body.surf_fresnel_rim_strength;
			state.color[0] += body.surf_fresnel_rim_r * rim;
			state.color[1] += body.surf_fresnel_rim_g * rim;
			state.color[2] += body.surf_fresnel_rim_b * rim;
		}
		if (body.surf_subsurface_glow > 1e-4f) {
			const float sss = std::pow(1.0f - std::clamp(view_dot_n, 0.0f, 1.0f), 1.5f) * std::clamp(sun_facing + 0.5f, 0.0f, 1.0f) * body.surf_subsurface_glow;
			for (size_t c = 0; c < 3; ++c) {
				state.emissive[c] += state.color[c] * sss;
			}
		}

		if (texture_mode != 11U && !is_photo && body.night_side_light_intensity > 0.0) {
			const float sx = sin_theta * std::cos(phi) * noise_scale;
			const float sy = sin_theta * std::sin(phi) * noise_scale;
			const float sz = cos_theta * noise_scale;
			const float speckle = Noise::fbm(sx * 2.3f + 11.0f, sy * 2.3f - 7.0f, sz * 2.3f + 3.0f, 3, 0.5f);
			float cluster = smooth_step(0.30f, 0.78f, (speckle + 1.0f) * 0.5f);
			if (texture_mode == 0U) {
				const float land_n = Noise::fbm(sx, sy, sz, 3, 0.5f);
				cluster *= smooth_step(0.02f, 0.20f, land_n);
			}
			state.city_lights = true;
			state.city_speckle = cluster;
		}

		const uint32_t layer_total = std::min<uint32_t>(body.surface_layer_count, static_cast<uint32_t>(kMaxSurfaceLayers));
		for (uint32_t li = 0; li < layer_total; ++li) {
			const GpuSurfaceLayer& layer = body.surface_layers[li];
			if (layer.enabled == 0U || layer.opacity <= 0.0f) {
				continue;
			}
			const bool use_palette_color = (layer.seed & 0xF0000000U) == 0xB0000000U;
			const bool packed = ((layer.seed & 0xF0000000U) == 0xA0000000U) || use_palette_color;
			const uint32_t terrace_level = packed ? ((layer.seed >> 16U) & 0xFU) : 0U;
			const bool invert_pattern = packed && (((layer.seed >> 24U) & 1U) != 0U);
			const bool invert_mask = packed && (((layer.seed >> 25U) & 1U) != 0U);
			const uint32_t ridge_mode = packed ? ((layer.seed >> 26U) & 0x3U) : 0U;

			const float layer_phi = phi + layer.rotation_factor * time;
			const float px = sin_theta * std::cos(layer_phi);
			const float py = sin_theta * std::sin(layer_phi);
			const int octaves = static_cast<int>(std::clamp<uint32_t>(layer.octaves, 1U, 10U));
			float value = pattern_value<Noise>(layer.pattern, px, py, cos_theta, theta, layer_phi, layer.scale, octaves, layer.seed);
			if (ridge_mode == 1U) value = value * value;
			else if (ridge_mode == 2U) value = value * value * value * value;
			else if (ridge_mode == 3U) value = std::sqrt(std::max(value, 0.0f));
			if (invert_pattern) value = 1.0f - value;
			value = std::clamp((value - 0.5f) * layer.contrast + 0.5f, 0.0f, 1.0f);
			if (terrace_level > 0U) {
				const float steps = static_cast<float>(terrace_level + 1U);
				value = std::floor(value * steps) / steps;
			}
			value = smooth_step(layer.threshold, layer.threshold + std::max(layer.softness, 0.001f), value);
			float mask = mask_value(layer.mask, cos_theta, sun_facing, view_dot_n, layer.mask_width);
			if (invert_mask) mask = 1.0f - mask;
			const float amount = std::clamp(layer.opacity * mask * value, 0.0f, 1.0f);

			if ((layer.blend == 0U || layer.blend == 2U) && layer.emission <= 0.001f) {
				for (size_t c = 0; c < 3; ++c) {
					state.emissive[c] *= (1.0f - amount);
				}
				state.layer_cover = std::clamp(state.layer_cover + amount * (1.0f - state.layer_cover), 0.0f, 1.0f);
			}
			std::array<float, 3> layer_rgb{layer.color[0], layer.color[1], layer.color[2]};
			if (use_palette_color && body.palette_stop_count > 0U) {
				const float phase = static_cast<float>((layer.seed & 0xFFFU) % 100U) * 0.01f;
				const float t_w = (value + phase) - std::floor(value + phase);
				layer_rgb = sample_palette(body, t_w, false);
			}
			for (size_t c = 0; c < 3; ++c) {
				state.color[c] = blend_channel(layer.blend, state.color[c], layer_rgb[c], amount);
				state.emissive[c] += layer_rgb[c] * amount * layer.emission;
			}
		}
	}
};

}
