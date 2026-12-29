#pragma once

#include "relativistic/render/gpu_types.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <numbers>
#include <unordered_map>
#include <utility>

namespace Relativistic::Render {

inline constexpr size_t kMaxBodyPaletteStops = 16;

enum class PaletteMappingMode : uint32_t {
	Disabled = 0,
	SmoothGradient = 1,
	SteppedBands = 2,
	NoiseMapped = 3,
	LatitudeMapped = 4,
	ElevationRidged = 5,
	VoronoiRegions = 6,
	BiomesAndOceans = 7
};

inline constexpr uint32_t kPaletteMappingModeCount = 8;

inline constexpr std::array<const char*, kPaletteMappingModeCount> kPaletteMappingModeNames{
	"Disabled (Use Standard 3-Color Mode)",
	"Smooth Gradient (Noise-Driven)",
	"Stepped Bands (Quantized Ratios)",
	"Fractal Noise Blended",
	"Latitude / Polar-to-Equator Gradient",
	"Elevation & Ridge Height Map",
	"Voronoi Plate / Cell Regions",
	"Ocean & Continental Biomes"
};

struct BodyColorStop {
	std::array<float, 4> color{0.5f, 0.5f, 0.5f, 1.0f};
	float weight{1.0f};
	bool locked{false};
	bool enabled{true};

	void sanitize() noexcept {
		for (float& c : color) {
			if (!std::isfinite(c)) c = 0.5f;
			c = std::clamp(c, 0.0f, 16.0f);
		}
		if (!std::isfinite(weight)) weight = 1.0f;
		weight = std::clamp(weight, 0.01f, 100.0f);
	}
};

struct BodyColorPaletteConfig {
	bool enabled{false};
	PaletteMappingMode mapping_mode{PaletteMappingMode::NoiseMapped};
	uint32_t stop_count{3};
	std::array<BodyColorStop, kMaxBodyPaletteStops> stops{{
		{{0.08f, 0.25f, 0.55f, 1.0f}, 1.0f, false, true},
		{{0.25f, 0.55f, 0.30f, 1.0f}, 1.0f, false, true},
		{{0.85f, 0.82f, 0.72f, 1.0f}, 1.0f, false, true}
	}};
	float hue_shift_deg{0.0f};
	float saturation_scale{1.0f};
	float brightness_scale{1.0f};
	float contrast{1.0f};
	float color_jitter{0.0f};
	float gradient_scale{4.0f};
	float gradient_offset{0.0f};
	float blend_with_base{1.0f};
	uint32_t seed{42};

	void sanitize() noexcept {
		if (static_cast<uint32_t>(mapping_mode) >= kPaletteMappingModeCount) {
			mapping_mode = PaletteMappingMode::NoiseMapped;
		}
		stop_count = std::clamp<uint32_t>(stop_count, 1U, static_cast<uint32_t>(kMaxBodyPaletteStops));
		for (uint32_t i = 0; i < stop_count; ++i) {
			stops[i].sanitize();
		}
		hue_shift_deg = std::clamp(hue_shift_deg, -180.0f, 180.0f);
		saturation_scale = std::clamp(saturation_scale, 0.0f, 3.0f);
		brightness_scale = std::clamp(brightness_scale, 0.0f, 4.0f);
		contrast = std::clamp(contrast, 0.1f, 3.0f);
		color_jitter = std::clamp(color_jitter, 0.0f, 1.0f);
		gradient_scale = std::clamp(gradient_scale, 0.1f, 64.0f);
		gradient_offset = std::clamp(gradient_offset, -1.0f, 1.0f);
		blend_with_base = std::clamp(blend_with_base, 0.0f, 1.0f);
	}

	[[nodiscard]] float total_active_weight() const noexcept {
		float sum = 0.0f;
		for (uint32_t i = 0; i < stop_count; ++i) {
			if (stops[i].enabled) {
				sum += std::max(stops[i].weight, 0.01f);
			}
		}
		return std::max(sum, 1e-4f);
	}

	bool add_stop(const std::array<float, 4>& col, float weight = 1.0f, bool locked = false) noexcept {
		if (stop_count >= kMaxBodyPaletteStops) return false;
		stops[stop_count] = BodyColorStop{col, weight, locked, true};
		stops[stop_count].sanitize();
		++stop_count;
		return true;
	}

	bool remove_stop(uint32_t index) noexcept {
		if (stop_count <= 1U || index >= stop_count) return false;
		for (uint32_t i = index; i + 1U < stop_count; ++i) {
			stops[i] = stops[i + 1U];
		}
		--stop_count;
		return true;
	}

	bool move_stop(uint32_t index, int delta) noexcept {
		const int target = static_cast<int>(index) + delta;
		if (index >= stop_count || target < 0 || target >= static_cast<int>(stop_count)) return false;
		std::swap(stops[index], stops[static_cast<uint32_t>(target)]);
		return true;
	}

	void equalize_weights() noexcept {
		for (uint32_t i = 0; i < stop_count; ++i) {
			if (!stops[i].locked) {
				stops[i].weight = 1.0f;
			}
		}
	}

	[[nodiscard]] std::array<float, 3> sample_at(float t) const noexcept {
		const float total_w = total_active_weight();
		const float clamped_t = std::clamp(t, 0.0f, 1.0f);
		float prev_pos = 0.0f;
		std::array<float, 3> prev_col{0.5f, 0.5f, 0.5f};
		bool has_prev = false;
		for (uint32_t i = 0; i < stop_count; ++i) {
			if (!stops[i].enabled) continue;
			const float w_frac = std::max(stops[i].weight, 0.01f) / total_w;
			const float end_pos = prev_pos + w_frac;
			const float mid_pos = prev_pos + 0.5f * w_frac;
			const std::array<float, 3> cur_col{stops[i].color[0], stops[i].color[1], stops[i].color[2]};
			if (!has_prev) {
				if (clamped_t <= mid_pos) return cur_col;
				prev_col = cur_col;
				prev_pos = mid_pos;
				has_prev = true;
			} else {
				if (clamped_t <= mid_pos) {
					const float local_t = std::clamp((clamped_t - prev_pos) / std::max(mid_pos - prev_pos, 1e-5f), 0.0f, 1.0f);
					return {
						prev_col[0] + (cur_col[0] - prev_col[0]) * local_t,
						prev_col[1] + (cur_col[1] - prev_col[1]) * local_t,
						prev_col[2] + (cur_col[2] - prev_col[2]) * local_t
					};
				}
				prev_col = cur_col;
				prev_pos = mid_pos;
			}
			if (i + 1U == stop_count || end_pos >= 1.0f) {
				return cur_col;
			}
		}
		return prev_col;
	}

	void randomize_unlocked(uint32_t new_seed) noexcept {
		seed = new_seed;
		uint32_t s = new_seed ^ 0x9E3779B9U;
		auto next_f = [&s]() noexcept -> float {
			s ^= s << 13;
			s ^= s >> 17;
			s ^= s << 5;
			return static_cast<float>(s & 0x00FFFFFFU) * (1.0f / 16777216.0f);
		};
		const float base_hue = next_f();
		for (uint32_t i = 0; i < stop_count; ++i) {
			if (stops[i].locked) continue;
			const float h = std::fmod(base_hue + next_f() * 0.65f, 1.0f);
			const float sat = 0.35f + next_f() * 0.6f;
			const float val = 0.25f + next_f() * 0.72f;
			const float c = val * sat;
			const float hp = h * 6.0f;
			const float x = c * (1.0f - std::abs(std::fmod(hp, 2.0f) - 1.0f));
			float r = 0.0f, g = 0.0f, b = 0.0f;
			if (hp < 1.0f) { r = c; g = x; }
			else if (hp < 2.0f) { r = x; g = c; }
			else if (hp < 3.0f) { g = c; b = x; }
			else if (hp < 4.0f) { g = x; b = c; }
			else if (hp < 5.0f) { r = x; b = c; }
			else { r = c; b = x; }
			const float m = val - c;
			stops[i].color = {r + m, g + m, b + m, 1.0f};
			stops[i].weight = 0.4f + next_f() * 2.2f;
		}
	}

	void apply_preset(uint32_t preset_idx) noexcept {
		enabled = true;
		auto set_stop = [&](uint32_t idx, float r, float g, float b, float w) noexcept {
			if (!stops[idx].locked) {
				stops[idx].color = {r, g, b, 1.0f};
				stops[idx].weight = w;
			}
			stops[idx].enabled = true;
		};
		switch (preset_idx) {
			case 0:
				mapping_mode = PaletteMappingMode::BiomesAndOceans;
				stop_count = 6;
				set_stop(0, 0.02f, 0.12f, 0.42f, 3.0f);
				set_stop(1, 0.06f, 0.35f, 0.65f, 2.0f);
				set_stop(2, 0.82f, 0.76f, 0.56f, 0.6f);
				set_stop(3, 0.16f, 0.48f, 0.20f, 2.2f);
				set_stop(4, 0.52f, 0.42f, 0.30f, 1.4f);
				set_stop(5, 0.94f, 0.95f, 0.98f, 0.8f);
				break;
			case 1:
				mapping_mode = PaletteMappingMode::ElevationRidged;
				stop_count = 5;
				set_stop(0, 0.10f, 0.08f, 0.09f, 2.5f);
				set_stop(1, 0.28f, 0.15f, 0.12f, 2.0f);
				set_stop(2, 0.75f, 0.22f, 0.06f, 1.2f);
				set_stop(3, 1.45f, 0.55f, 0.08f, 0.8f);
				set_stop(4, 2.20f, 1.35f, 0.35f, 0.4f);
				break;
			case 2:
				mapping_mode = PaletteMappingMode::LatitudeMapped;
				stop_count = 6;
				set_stop(0, 0.78f, 0.68f, 0.52f, 1.8f);
				set_stop(1, 0.55f, 0.36f, 0.22f, 1.5f);
				set_stop(2, 0.92f, 0.86f, 0.74f, 2.0f);
				set_stop(3, 0.72f, 0.42f, 0.24f, 1.4f);
				set_stop(4, 0.86f, 0.58f, 0.38f, 1.2f);
				set_stop(5, 0.45f, 0.38f, 0.35f, 1.0f);
				break;
			case 3:
				mapping_mode = PaletteMappingMode::NoiseMapped;
				stop_count = 5;
				set_stop(0, 0.12f, 0.28f, 0.55f, 2.0f);
				set_stop(1, 0.32f, 0.62f, 0.84f, 2.2f);
				set_stop(2, 0.68f, 0.88f, 0.96f, 1.8f);
				set_stop(3, 0.92f, 0.96f, 1.00f, 1.2f);
				set_stop(4, 0.22f, 0.18f, 0.45f, 0.8f);
				break;
			case 4:
				mapping_mode = PaletteMappingMode::VoronoiRegions;
				stop_count = 5;
				set_stop(0, 0.45f, 0.48f, 0.52f, 2.0f);
				set_stop(1, 0.68f, 0.62f, 0.55f, 1.8f);
				set_stop(2, 0.28f, 0.30f, 0.34f, 1.5f);
				set_stop(3, 0.85f, 0.72f, 0.45f, 0.6f);
				set_stop(4, 0.18f, 0.20f, 0.22f, 1.2f);
				break;
			case 5:
			default:
				mapping_mode = PaletteMappingMode::SmoothGradient;
				stop_count = 5;
				set_stop(0, 0.08f, 0.12f, 0.35f, 1.5f);
				set_stop(1, 0.12f, 0.65f, 0.78f, 1.5f);
				set_stop(2, 0.45f, 0.92f, 0.55f, 1.2f);
				set_stop(3, 0.95f, 0.55f, 0.22f, 1.0f);
				set_stop(4, 0.85f, 0.20f, 0.65f, 1.0f);
				break;
		}
		sanitize();
	}
};

struct BodySurfaceModsConfig {
	float domain_warp_amp{0.0f};
	float domain_warp_freq{2.0f};
	float latitude_anisotropy{1.0f};
	float sea_level{0.0f};
	float specular_boost{1.0f};
	float fresnel_rim_strength{0.0f};
	std::array<float, 3> fresnel_rim_color{0.6f, 0.8f, 1.0f};
	float subsurface_glow{0.0f};

	void sanitize() noexcept {
		domain_warp_amp = std::clamp(domain_warp_amp, 0.0f, 3.0f);
		domain_warp_freq = std::clamp(domain_warp_freq, 0.2f, 16.0f);
		latitude_anisotropy = std::clamp(latitude_anisotropy, 0.2f, 5.0f);
		sea_level = std::clamp(sea_level, -0.8f, 0.8f);
		specular_boost = std::clamp(specular_boost, 0.0f, 5.0f);
		fresnel_rim_strength = std::clamp(fresnel_rim_strength, 0.0f, 4.0f);
		for (float& c : fresnel_rim_color) c = std::clamp(c, 0.0f, 4.0f);
		subsurface_glow = std::clamp(subsurface_glow, 0.0f, 3.0f);
	}
};

class BodyColorPaletteRegistry {
private:
	mutable std::mutex mutex_{};
	std::unordered_map<uint32_t, BodyColorPaletteConfig> palettes_{};
	std::unordered_map<uint32_t, BodySurfaceModsConfig> surface_mods_{};

public:
	[[nodiscard]] BodyColorPaletteConfig get_palette(uint32_t body_id) const {
		std::lock_guard<std::mutex> lock(mutex_);
		const auto it = palettes_.find(body_id);
		return (it != palettes_.end()) ? it->second : BodyColorPaletteConfig{};
	}

	void set_palette(uint32_t body_id, BodyColorPaletteConfig cfg) {
		cfg.sanitize();
		std::lock_guard<std::mutex> lock(mutex_);
		palettes_[body_id] = cfg;
	}

	[[nodiscard]] BodySurfaceModsConfig get_surface_mods(uint32_t body_id) const {
		std::lock_guard<std::mutex> lock(mutex_);
		const auto it = surface_mods_.find(body_id);
		return (it != surface_mods_.end()) ? it->second : BodySurfaceModsConfig{};
	}

	void set_surface_mods(uint32_t body_id, BodySurfaceModsConfig mods) {
		mods.sanitize();
		std::lock_guard<std::mutex> lock(mutex_);
		surface_mods_[body_id] = mods;
	}

	void erase(uint32_t body_id) {
		std::lock_guard<std::mutex> lock(mutex_);
		palettes_.erase(body_id);
		surface_mods_.erase(body_id);
	}

	void clear() {
		std::lock_guard<std::mutex> lock(mutex_);
		palettes_.clear();
		surface_mods_.clear();
	}

	void apply_to(uint32_t body_id, GpuBodyData& data) const {
		const BodyColorPaletteConfig pal = get_palette(body_id);
		const BodySurfaceModsConfig mods = get_surface_mods(body_id);

		data.palette_enabled = (pal.enabled && pal.mapping_mode != PaletteMappingMode::Disabled) ? 1U : 0U;
		data.palette_mapping_mode = static_cast<uint32_t>(pal.mapping_mode);
		data.palette_stop_count = std::min<uint32_t>(pal.stop_count, static_cast<uint32_t>(kMaxBodyPaletteStops));
		data.palette_seed = pal.seed;
		data.palette_hue_shift_rad = pal.hue_shift_deg * (std::numbers::pi_v<float> / 180.0f);
		data.palette_saturation_scale = pal.saturation_scale;
		data.palette_brightness_scale = pal.brightness_scale;
		data.palette_contrast = pal.contrast;
		data.palette_color_jitter = pal.color_jitter;
		data.palette_gradient_scale = pal.gradient_scale;
		data.palette_gradient_offset = pal.gradient_offset;
		data.palette_blend_with_base = pal.blend_with_base;

		const float total_w = pal.total_active_weight();
		float accum_w = 0.0f;
		for (size_t i = 0; i < kMaxBodyPaletteStops; ++i) {
			if (i < pal.stop_count && pal.stops[i].enabled) {
				const float w = std::max(pal.stops[i].weight, 0.01f);
				accum_w += w / total_w;
				data.palette_stops[i].color = pal.stops[i].color;
				data.palette_stops[i].weight = w;
				data.palette_stops[i].cumulative_pos = std::clamp(accum_w, 0.0f, 1.0f);
				data.palette_stops[i].enabled = 1U;
			} else {
				data.palette_stops[i] = GpuBodyColorStop{};
			}
		}

		data.surf_domain_warp_amp = mods.domain_warp_amp;
		data.surf_domain_warp_freq = mods.domain_warp_freq;
		data.surf_lat_anisotropy = mods.latitude_anisotropy;
		data.surf_sea_level = mods.sea_level;
		data.surf_specular_boost = mods.specular_boost;
		data.surf_fresnel_rim_strength = mods.fresnel_rim_strength;
		data.surf_subsurface_glow = mods.subsurface_glow;
		data.surf_fresnel_rim_r = mods.fresnel_rim_color[0];
		data.surf_fresnel_rim_g = mods.fresnel_rim_color[1];
		data.surf_fresnel_rim_b = mods.fresnel_rim_color[2];
	}
};

}
