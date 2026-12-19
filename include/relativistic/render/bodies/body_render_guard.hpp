#pragma once

#include "relativistic/optics/textures/earth_texture_catalog.hpp"
#include "relativistic/render/gpu_types.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace Relativistic::Render {

struct BodyGuardReport {
	size_t inspected{0};
	size_t repaired{0};
	size_t discarded{0};

	[[nodiscard]] bool clean() const noexcept {
		return repaired == 0 && discarded == 0;
	}
};

class BodyRenderGuard {
private:
	static constexpr double kMaxCoordinate = 1.0e15;
	static constexpr double kMaxColor = 64.0;

	struct Repair {
		bool applied{false};

		void real(double& value, double low, double high, double fallback) noexcept {
			const double next = std::isfinite(value) ? std::clamp(value, low, high) : fallback;
			applied = applied || !(next == value);
			value = next;
		}

		void real(float& value, float low, float high, float fallback) noexcept {
			const float next = std::isfinite(value) ? std::clamp(value, low, high) : fallback;
			applied = applied || !(next == value);
			value = next;
		}

		void index(uint32_t& value, uint32_t maximum, uint32_t fallback) noexcept {
			if (value > maximum) {
				value = fallback;
				applied = true;
			}
		}
	};

	static void repair_layer(GpuSurfaceLayer& layer, Repair& repair) noexcept {
		for (float& channel : layer.color) {
			repair.real(channel, 0.0f, 16.0f, 1.0f);
		}
		repair.real(layer.opacity, 0.0f, 1.0f, 0.0f);
		repair.real(layer.scale, 0.01f, 1024.0f, 6.0f);
		repair.real(layer.contrast, 0.0f, 128.0f, 1.0f);
		repair.real(layer.threshold, 0.0f, 1.0f, 0.35f);
		repair.real(layer.softness, 0.001f, 1.0f, 0.3f);
		repair.real(layer.mask_width, 0.01f, 1.0f, 0.35f);
		repair.real(layer.rotation_factor, -1000.0f, 1000.0f, 0.0f);
		repair.real(layer.emission, 0.0f, 1024.0f, 0.0f);
		repair.index(layer.pattern, 19U, 0U);
		repair.index(layer.blend, 9U, 0U);
		repair.index(layer.mask, 10U, 0U);
		const uint32_t octaves = std::clamp<uint32_t>(layer.octaves, 1U, 10U);
		if (octaves != layer.octaves) {
			layer.octaves = octaves;
			repair.applied = true;
		}
		repair.index(layer.enabled, 1U, 1U);
	}

	static void repair_disk(GpuDiskProfile& disk, Repair& repair) noexcept {
		std::array<float, sizeof(GpuDiskProfile) / sizeof(float)> raw{};
		std::memcpy(raw.data(), &disk, sizeof(disk));
		const bool finite = std::all_of(raw.begin(), raw.end(), [](float value) noexcept { return std::isfinite(value); });
		if (!finite) {
			disk = GpuDiskProfile{};
			repair.applied = true;
		}
		repair.real(disk.inner_radius_scale, 1.0f, 1000.0f, 1.0f);
		repair.real(disk.outer_radius_mass_units, 1.0f, 1.0e6f, 24.0f);
	}

public:
	[[nodiscard]] static bool sanitize(GpuBodyData& body, bool* repaired = nullptr) noexcept {
		const bool placed = std::isfinite(body.position[0]) && std::isfinite(body.position[1]) && std::isfinite(body.position[2])
			&& std::abs(body.position[0]) <= kMaxCoordinate && std::abs(body.position[1]) <= kMaxCoordinate && std::abs(body.position[2]) <= kMaxCoordinate
			&& std::isfinite(body.radius);
		if (!placed) {
			return false;
		}

		Repair repair;
		body.position[3] = 0.0;
		body.velocity[3] = 0.0;
		for (size_t axis = 0; axis < 3; ++axis) {
			repair.real(body.velocity[axis], -kMaxCoordinate, kMaxCoordinate, 0.0);
		}
		repair.real(body.radius, 1.0e-6, kMaxCoordinate, 1.0);
		repair.real(body.mass, 0.0, 1.0e60, 0.0);
		repair.real(body.charge, -1.0e60, 1.0e60, 0.0);
		repair.real(body.temperature, 0.0, 1.0e9, 5778.0);
		repair.real(body.noise_scale, 0.05, 256.0, 4.0);
		repair.real(body.noise_roughness, 0.05, 1.0, 0.5);
		repair.real(body.atmosphere_thickness, 0.0, 2.0, 0.15);
		repair.real(body.specular_roughness, 0.0, 1.0, 0.3);
		repair.real(body.emission_intensity, 0.0, 1.0e5, 0.0);
		for (float& ch : body.emission_color) repair.real(ch, 0.0f, 64.0f, 1.0f);
		repair.real(body.emission_falloff, 0.0f, 6.0f, 2.0f);
		repair.real(body.emission_range, 0.0f, 1.0e15f, 0.0f);
		repair.index(body.emission_color_mode, 2U, 0U);
		repair.index(body.emission_illuminates_others, 1U, 1U);
		repair.real(body.rotation_speed, -1.0e6, 1.0e6, 0.0);
		repair.real(body.oblateness_ratio, 0.1, 5.0, 1.0);
		repair.real(body.spin_parameter, -1.0, 1.0, 0.0);
		repair.real(body.texture_detail_scale, 0.1, 64.0, 1.0);
		repair.real(body.polar_cap_strength, 0.0, 1.0, 0.0);
		repair.real(body.ring_system_enabled, 0.0, 1.0, 0.0);
		repair.real(body.night_side_light_intensity, 0.0, 16.0, 0.0);
		repair.real(body.earth_terminator_softness, 0.0f, 1.0f, 0.45f);
		for (double& channel : body.color_primary) repair.real(channel, 0.0, kMaxColor, 0.0);
		for (double& channel : body.color_secondary) repair.real(channel, 0.0, kMaxColor, 0.0);
		for (double& channel : body.color_tertiary) repair.real(channel, 0.0, kMaxColor, 0.0);
		for (double& channel : body.atmosphere_color) repair.real(channel, 0.0, kMaxColor, 0.0);

		repair.index(body.geometry_model, 6U, 1U);
		repair.index(body.surface_texture_mode, Optics::kPhotographicSurfaceTextureModeBase + static_cast<uint32_t>(Optics::kBodyTextureIdCount) - 1U, 0U);
		repair.index(body.atmosphere_mode, 5U, 2U);
		repair.index(body.preset_3d, 9U, 9U);
		repair.index(body.earth_map_variant, 2U, 0U);
		repair.index(body.earth_map_quality, 1U, 0U);

		for (size_t axis = 0; axis < 3; ++axis) {
			if (!std::isfinite(body.spin_axis[axis])) {
				body.spin_axis = {0.0, 0.0, 1.0, 0.0};
				repair.applied = true;
				break;
			}
		}
		const double axis_length = std::sqrt(body.spin_axis[0] * body.spin_axis[0] + body.spin_axis[1] * body.spin_axis[1] + body.spin_axis[2] * body.spin_axis[2]);
		if (axis_length < 1.0e-9) {
			body.spin_axis = {0.0, 0.0, 1.0, 0.0};
			repair.applied = true;
		}

		bool orientation_finite = true;
		for (size_t component = 0; component < 4; ++component) {
			if (!std::isfinite(body.orientation[component])) {
				orientation_finite = false;
				break;
			}
		}
		if (!orientation_finite) {
			body.orientation = {1.0, 0.0, 0.0, 0.0};
			repair.applied = true;
		} else {
			const double q_norm_sq = body.orientation[0] * body.orientation[0]
				+ body.orientation[1] * body.orientation[1]
				+ body.orientation[2] * body.orientation[2]
				+ body.orientation[3] * body.orientation[3];
			if (q_norm_sq < 1.0e-12) {
				body.orientation = {1.0, 0.0, 0.0, 0.0};
				repair.applied = true;
			} else if (std::abs(q_norm_sq - 1.0) > 1.0e-6) {
				const double inv_norm = 1.0 / std::sqrt(q_norm_sq);
				for (double& component : body.orientation) {
					component *= inv_norm;
				}
				repair.applied = true;
			}
		}

		if (body.surface_layer_count > kMaxSurfaceLayers) {
			body.surface_layer_count = static_cast<uint32_t>(kMaxSurfaceLayers);
			repair.applied = true;
		}
		for (GpuSurfaceLayer& layer : body.surface_layers) {
			repair_layer(layer, repair);
		}
		repair_disk(body.disk, repair);

		repair.index(body.atmosphere_detail_level, 3U, 0U);
		repair.index(body.atmosphere_profile_type, 1U, 0U);
		repair.real(body.atmosphere_scale_height, 0.005f, 0.8f, 0.08f);
		repair.real(body.atmosphere_surface_density, 0.0f, 50.0f, 1.0f);
		repair.real(body.atmosphere_refractive_index_n0, 0.0f, 0.5f, 0.00029f);
		repair.real(body.atmosphere_rayleigh_r, 0.0f, 10.0f, 0.18f);
		repair.real(body.atmosphere_rayleigh_g, 0.0f, 10.0f, 0.42f);
		repair.real(body.atmosphere_rayleigh_b, 0.0f, 10.0f, 1.00f);
		repair.real(body.atmosphere_mie_density, 0.0f, 10.0f, 0.15f);
		repair.real(body.atmosphere_mie_anisotropy, -0.95f, 0.95f, 0.76f);
		repair.real(body.atmosphere_absorption_r, 0.0f, 10.0f, 0.05f);
		repair.real(body.atmosphere_absorption_g, 0.0f, 10.0f, 0.04f);
		repair.real(body.atmosphere_absorption_b, 0.0f, 10.0f, 0.01f);
		repair.real(body.atmosphere_adiabatic_index, 1.05f, 2.0f, 1.4f);
		repair.real(body.thermal_inertia, 0.0f, 1.0f, 0.0f);
		repair.real(body.surface_conductivity, 0.0f, 1.0f, 0.0f);
		repair.real(body.thermal_phase_lag_rad, -1.5f, 1.5f, 0.0f);
		repair.real(body.night_heat_retention, 0.0f, 1.0f, 0.0f);
		repair.real(body.tidal_love_k2, 0.0f, 1.5f, 0.3f);
		repair.real(body.tidal_rigidity, 0.0f, 1.0e15f, 0.5f);
		repair.real(body.tidal_heating_power, 0.0f, 20.0f, 0.0f);
		repair.real(body.geothermal_fissure_glow, 0.0f, 25.0f, 0.0f);
		repair.real(body.geothermal_fissure_scale, 0.5f, 64.0f, 8.0f);
		repair.real(body.moment_of_inertia_factor, 0.05f, 0.67f, 0.4f);

		repair.index(body.palette_enabled, 1U, 0U);
		repair.index(body.palette_mapping_mode, 7U, 3U);
		if (body.palette_stop_count > kMaxPaletteStops) {
			body.palette_stop_count = static_cast<uint32_t>(kMaxPaletteStops);
			repair.applied = true;
		}
		repair.real(body.palette_hue_shift_rad, -3.15f, 3.15f, 0.0f);
		repair.real(body.palette_saturation_scale, 0.0f, 3.0f, 1.0f);
		repair.real(body.palette_brightness_scale, 0.0f, 4.0f, 1.0f);
		repair.real(body.palette_contrast, 0.1f, 3.0f, 1.0f);
		repair.real(body.palette_color_jitter, 0.0f, 1.0f, 0.0f);
		repair.real(body.palette_gradient_scale, 0.1f, 64.0f, 4.0f);
		repair.real(body.palette_gradient_offset, -1.0f, 1.0f, 0.0f);
		repair.real(body.palette_blend_with_base, 0.0f, 1.0f, 1.0f);
		for (GpuBodyColorStop& stop : body.palette_stops) {
			for (float& ch : stop.color) repair.real(ch, 0.0f, 16.0f, 0.5f);
			repair.real(stop.weight, 0.01f, 100.0f, 1.0f);
			repair.real(stop.cumulative_pos, 0.0f, 1.0f, 0.0f);
			repair.index(stop.enabled, 1U, 0U);
		}
		repair.real(body.surf_domain_warp_amp, 0.0f, 3.0f, 0.0f);
		repair.real(body.surf_domain_warp_freq, 0.2f, 16.0f, 2.0f);
		repair.real(body.surf_lat_anisotropy, 0.2f, 5.0f, 1.0f);
		repair.real(body.surf_sea_level, -0.8f, 0.8f, 0.0f);
		repair.real(body.surf_specular_boost, 0.0f, 5.0f, 1.0f);
		repair.real(body.surf_fresnel_rim_strength, 0.0f, 4.0f, 0.0f);
		repair.real(body.surf_subsurface_glow, 0.0f, 3.0f, 0.0f);
		repair.real(body.surf_fresnel_rim_r, 0.0f, 4.0f, 0.6f);
		repair.real(body.surf_fresnel_rim_g, 0.0f, 4.0f, 0.8f);
		repair.real(body.surf_fresnel_rim_b, 0.0f, 4.0f, 1.0f);

		if (repaired != nullptr) {
			*repaired = repair.applied;
		}
		return true;
	}

	[[nodiscard]] static std::vector<GpuBodyData> sanitized_copy(std::span<const GpuBodyData> source, BodyGuardReport* report = nullptr) {
		std::vector<GpuBodyData> result;
		result.reserve(source.size());
		BodyGuardReport local;
		for (const GpuBodyData& body : source) {
			++local.inspected;
			GpuBodyData copy = body;
			bool repaired = false;
			if (!sanitize(copy, &repaired)) {
				++local.discarded;
				continue;
			}
			if (repaired) {
				++local.repaired;
			}
			result.push_back(copy);
		}
		if (report != nullptr) {
			*report = local;
		}
		return result;
	}
};

}
