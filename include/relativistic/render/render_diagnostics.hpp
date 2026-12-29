#pragma once

#include "relativistic/core/diagnostics/diagnostics_registry.hpp"
#include "relativistic/render/gpu_types.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Relativistic::Render {

enum class DispatchState : uint32_t {
	InFlight = 0,
	Completed = 1,
	Failed = 2
};

struct RenderTelemetrySnapshot {
	bool has_frame_stats{false};
	uint64_t total_pixels_processed{0};
	uint64_t horizon_pixels_absorbed{0};
	uint64_t celestial_pixels_hit{0};
	uint64_t accretion_disk_pixels_hit{0};
	uint64_t saturated_ray_pixels{0};
	double average_iterations_used{0.0};
	uint32_t min_iterations_used{0};
	uint32_t max_iterations_used{0};
	bool used_gpu_path{false};
	bool paused_for_gpu_compile{false};
	bool bodies_patched_over_gpu_background{false};
	bool bodies_rendered_on_gpu{false};
	uint32_t bodies_sent_this_frame{0};
	uint32_t bodies_total_enabled_this_frame{0};
	double tile_prepass_skip_ms{0.0};
	double full_raytrace_tiles_ms{0.0};
	uint64_t tile_prepass_skip_tile_count{0};
	uint64_t full_raytrace_tile_count{0};
	double pixel_classification_ms{0.0};
	uint64_t body_tile_count{0};
	uint64_t body_tile_total_count{0};
	bool used_cluster_path{false};
	bool gpu_compute_enabled{false};
	bool gpu_compute_available{false};
	bool startup_gpu_skipped{false};
	bool cpu_fallback_during_compile{true};
	bool compiling_active_precision{false};
	bool failed_active_precision{false};
	bool cluster_active{false};
	uint32_t cluster_workers_active{0};
	uint32_t reconstruction_mode{0};
	double discontinuity_blend_threshold{0.25};
	std::string gpu_fallback_reason{};
};

class RenderDiagnostics {
private:
	[[nodiscard]] static const char* metric_name(uint32_t metric_id) noexcept {
		switch (static_cast<MetricId>(metric_id)) {
			case MetricId::FlatMinkowski: return "FlatMinkowski";
			case MetricId::Schwarzschild: return "Schwarzschild";
			case MetricId::Kerr: return "Kerr";
			case MetricId::KerrSchild: return "KerrSchild";
			case MetricId::ReissnerNordstrom: return "ReissnerNordstrom";
			case MetricId::KerrNewman: return "KerrNewman";
			case MetricId::SchwarzschildDeSitter: return "SchwarzschildDeSitter";
			case MetricId::FLRW: return "FLRW";
			case MetricId::MorrisThorne: return "MorrisThorne";
			case MetricId::Alcubierre: return "Alcubierre";
			case MetricId::LemaitreTolmanBondi: return "LemaitreTolmanBondi";
			case MetricId::QuintessenceCosmology: return "QuintessenceCosmology";
			case MetricId::ChaplyginCosmology: return "ChaplyginCosmology";
			case MetricId::EvaporatingBlackHole: return "EvaporatingBlackHole";
			case MetricId::EddingtonFinkelstein: return "EddingtonFinkelstein";
			case MetricId::PainleveGullstrand: return "PainleveGullstrand";
			case MetricId::TeVeS: return "TeVeS";
			case MetricId::NullConeQuantum: return "NullConeQuantum";
		}
		return "Unknown";
	}

	[[nodiscard]] static const char* precision_name(uint32_t precision) noexcept {
		switch (static_cast<PrecisionMode>(precision)) {
			case PrecisionMode::NativeFloat64: return "FP64";
			case PrecisionMode::DoubleSingleEmulation: return "DoubleSingle";
			case PrecisionMode::NativeFloat32: return "FP32";
		}
		return "Unknown";
	}

	[[nodiscard]] static const char* projection_name(uint32_t mode) noexcept {
		switch (mode) {
			case 0U: return "Pinhole";
			case 1U: return "FisheyeEquisolid";
			case 2U: return "FisheyeStereographic";
			case 3U: return "Equirectangular360";
			case 4U: return "FisheyeEquidistant";
			case 5U: return "FisheyeOrthographic";
			case 6U: return "PaniniCylindrical";
			case 7U: return "HammerAitoff";
		}
		return "Unknown";
	}

	[[nodiscard]] static const char* tonemapping_name(uint32_t mode) noexcept {
		switch (mode) {
			case 0U: return "Clamp";
			case 1U: return "ACES";
			case 2U: return "Logarithmic";
			case 3U: return "ReinhardExtended";
		}
		return "Unknown";
	}

	[[nodiscard]] static const char* reconstruction_name(uint32_t mode) noexcept {
		switch (mode) {
			case 0U: return "Off";
			case 1U: return "Checkerboard2x";
			case 2U: return "TemporalReprojection";
		}
		return "Unknown";
	}

	[[nodiscard]] static std::string decode_render_flags(uint32_t flags) {
		std::string decoded;
		const auto append_flag = [&](uint32_t bit, const char* label) {
			if ((flags & bit) != 0U) {
				if (!decoded.empty()) decoded += "|";
				decoded += label;
			}
		};
		append_flag(RenderFlags::USE_GRID_SKYBOX, "GRID_SKY");
		append_flag(RenderFlags::USE_SCALAR_PIPELINE, "SCALAR_PIPE");
		append_flag(RenderFlags::USE_PER_FRAME_THREADS, "PER_FRAME_THREADS");
		append_flag(RenderFlags::USE_TILED_DISTRIBUTION, "TILED_DIST");
		append_flag(RenderFlags::FORCE_TEXTURE_REALLOCATION, "FORCE_TEX_REALLOC");
		append_flag(RenderFlags::USE_LOD_SYSTEM, "LOD");
		append_flag(RenderFlags::SPACE_SKIP_ENABLED, "SPACE_SKIP");
		append_flag(RenderFlags::ADAPTIVE_TILE_PREPASS, "TILE_PREPASS");
		append_flag(RenderFlags::ENABLE_3D_BODY_RAYTRACING, "3D_BODIES");
		append_flag(RenderFlags::ENABLE_BODY_DOPPLER_BEAMING, "BODY_DOPPLER");
		append_flag(RenderFlags::ENABLE_BODY_GRAV_REDSHIFT, "BODY_REDSHIFT");
		append_flag(RenderFlags::ENABLE_ATMOSPHERE_SCATTERING, "ATMOSPHERE");
		append_flag(RenderFlags::ENABLE_BODY_SHADOWS, "BODY_SHADOWS");
		append_flag(RenderFlags::BODIES_ONLY_MODE, "BODIES_ONLY");
		append_flag(RenderFlags::ENABLE_BODY_DISK_OCCLUSION, "BODY_DISK_OCC");
		append_flag(RenderFlags::ALLSKY_PRESERVE_ASPECT, "ALLSKY_ASPECT");
		append_flag(RenderFlags::ASYNC_PBO_STREAMING, "ASYNC_PBO");
		append_flag(RenderFlags::CHECKERBOARD_2X, "CB_2X");
		append_flag(RenderFlags::TEMPORAL_REPROJECTION, "TEMPORAL_REPROJ");
		append_flag(RenderFlags::CHECKERBOARD_PHASE, "CB_PHASE");
		return decoded.empty() ? std::string("none") : decoded;
	}

	static void append_dispatch_and_telemetry(std::string& text, const GpuCameraPushConstants& c, std::string_view route, DispatchState state, double duration_ms, const RenderTelemetrySnapshot* tel) {
		using Core::Diagnostics::append_format;
		append_format(text, "  State                %s\n  Route                %.*s\n  Duration             %.3f ms (%.2f FPS)\n", state_name(state), static_cast<int>(route.size()), route.data(), duration_ms, (duration_ms > 0.0) ? (1000.0 / duration_ms) : 0.0);
		append_format(text, "  Frame                %ux%u, rows %u+%u, tile (%u,%u)+(%ux%u), projection %s (%u), precision %s (%u), tonemap %s (%u), exposure %.4g\n", c.screen_width, c.screen_height, c.dispatch_row_offset, c.dispatch_row_count, c.tile_origin_x, c.tile_origin_y, c.tile_extent_x, c.tile_extent_y, projection_name(c.projection_mode), c.projection_mode, precision_name(c.precision_mode), c.precision_mode, tonemapping_name(c.tonemapping_mode), c.tonemapping_mode, c.camera_exposure);
		append_format(text, "  Pipeline             interlace %u/%u, gpu band depth %u, persistent queue %s (%ux%u), spectral lut %s (size %u), sim time %.6g\n", c.interlace_mode, c.interlace_phase, c.gpu_band_pipeline_depth, (c.gpu_persistent_queue_enabled != 0U) ? "on" : "off", c.gpu_persistent_tile_size, c.gpu_persistent_tile_size, (c.spectral_lut_enabled != 0U) ? "on" : "off", c.spectral_lut_size, c.time);
		const std::string flags_str = decode_render_flags(c.render_flags);
		append_format(text, "  Render flags         0x%08X (%s)\n", c.render_flags, flags_str.c_str());

		if (tel != nullptr) {
			append_format(text, "  Backend status       gpu_enabled=%s, gpu_ready=%s, startup_gpu_skipped=%s, cpu_fallback_compile=%s, compiling_precision=%s, failed_precision=%s\n", tel->gpu_compute_enabled ? "yes" : "no", tel->gpu_compute_available ? "yes" : "no", tel->startup_gpu_skipped ? "yes" : "no", tel->cpu_fallback_during_compile ? "yes" : "no", tel->compiling_active_precision ? "yes" : "no", tel->failed_active_precision ? "yes" : "no");
			if (!tel->gpu_fallback_reason.empty()) {
				append_format(text, "  GPU fallback reason  %s\n", tel->gpu_fallback_reason.c_str());
			}
			append_format(text, "  Cluster & Reconst    cluster_active=%s (workers %u, used %s), reconstruction=%s (%u, threshold %.3f)\n", tel->cluster_active ? "yes" : "no", tel->cluster_workers_active, tel->used_cluster_path ? "yes" : "no", reconstruction_name(tel->reconstruction_mode), tel->reconstruction_mode, tel->discontinuity_blend_threshold);
			if (tel->has_frame_stats) {
				append_format(text, "  Pixel stats          total %llu, horizon %llu, celestial %llu, disk %llu, saturated %llu\n", static_cast<unsigned long long>(tel->total_pixels_processed), static_cast<unsigned long long>(tel->horizon_pixels_absorbed), static_cast<unsigned long long>(tel->celestial_pixels_hit), static_cast<unsigned long long>(tel->accretion_disk_pixels_hit), static_cast<unsigned long long>(tel->saturated_ray_pixels));
				append_format(text, "  Iterations           avg %.2f, min %u, max %u\n", tel->average_iterations_used, tel->min_iterations_used, tel->max_iterations_used);
				append_format(text, "  Stage timings        prepass_skip %.3f ms (%llu tiles), full_trace %.3f ms (%llu tiles), classify %.3f ms, body_tiles %llu/%llu\n", tel->tile_prepass_skip_ms, static_cast<unsigned long long>(tel->tile_prepass_skip_tile_count), tel->full_raytrace_tiles_ms, static_cast<unsigned long long>(tel->full_raytrace_tile_count), tel->pixel_classification_ms, static_cast<unsigned long long>(tel->body_tile_count), static_cast<unsigned long long>(tel->body_tile_total_count));
				append_format(text, "  Body dispatch        gpu_path=%s, paused_compile=%s, bodies_on_gpu=%s, patched=%s, sent=%u, total_enabled=%u\n", tel->used_gpu_path ? "yes" : "no", tel->paused_for_gpu_compile ? "yes" : "no", tel->bodies_rendered_on_gpu ? "yes" : "no", tel->bodies_patched_over_gpu_background ? "yes" : "no", tel->bodies_sent_this_frame, tel->bodies_total_enabled_this_frame);
			}
		}
	}

	static void append_metric_and_integration(std::string& text, const GpuCameraPushConstants& c) {
		using Core::Diagnostics::append_format;
		append_format(text, "  Metric               %s (%u), mass %.9g, spin %.9g, charge %.9g, horizon %.9g, lambda %.6g\n", metric_name(c.metric_type), c.metric_type, c.metric_mass, c.metric_spin, c.metric_charge, c.horizon_radius, c.cosmological_lambda);
		append_format(text, "  Metric extensions    throat %.6g, warp_v %.6g, warp_r %.6g, warp_sharp %.6g, wh_tidal %.6g, teves_a0 %.6g\n", c.wormhole_throat, c.warp_velocity, c.warp_bubble_radius, c.warp_wall_sharpness, c.wormhole_tidal_potential, c.teves_critical_acceleration);
		append_format(text, "  Quantum BH           gamma0 %.6g, alpha_loop %.6g, chi_anom %.6g, l_planck %.6g, c %.9g, G %.9g\n", c.quantum_gamma0, c.quantum_alpha_loop, c.quantum_chi_anom, c.quantum_l_planck, c.speed_of_light, c.gravitational_constant);
		append_format(text, "  Integration          max_steps %u, init %.6g, factor %.6g, min %.6g, max %.6g, far_field %.4g, pole_guard %.4g, escape %.6g\n", c.max_integration_steps, c.initial_step_size, c.step_size_factor, c.min_step_size, c.max_step_size, c.far_field_step_scale, c.pole_guard_precision_scale, c.escape_radius);
		append_format(text, "  Acceleration         space_skip_r %.4g, lod_dist %.4g, lod_steps %u\n", c.space_skip_radius_scale, c.lod_distance_threshold, c.lod_reduced_steps);
	}

	static void append_observer_and_lighting(std::string& text, const GpuCameraPushConstants& c, std::array<double, 3>& out_eye) {
		using Core::Diagnostics::append_format;
		const double sin_theta = std::sin(c.observer_position[2]);
		out_eye = {
			c.observer_position[1] * sin_theta * std::cos(c.observer_position[3]),
			c.observer_position[1] * sin_theta * std::sin(c.observer_position[3]),
			c.observer_position[1] * std::cos(c.observer_position[2])
		};
		append_format(text, "  Observer             r=%.9g theta=%.9g phi=%.9g, cartesian (%.9g, %.9g, %.9g), fov %.6g rad\n", c.observer_position[1], c.observer_position[2], c.observer_position[3], out_eye[0], out_eye[1], out_eye[2], c.field_of_view_rad);
		append_format(text, "  Tetrad               e1=(%.6g,%.6g,%.6g) e2=(%.6g,%.6g,%.6g) e3=(%.6g,%.6g,%.6g) boost=(%.6g,%.6g,%.6g)\n", c.tetrad_e1[1], c.tetrad_e1[2], c.tetrad_e1[3], c.tetrad_e2[1], c.tetrad_e2[2], c.tetrad_e2[3], c.tetrad_e3[1], c.tetrad_e3[2], c.tetrad_e3[3], c.observer_boost[0], c.observer_boost[1], c.observer_boost[2]);
		append_format(text, "  Light                mode %u, atten %u, body_id %u, intensity %.4g, color (%.3f,%.3f,%.3f), ambient %.4g, term %.4g, spec %.4g\n", c.light_source_mode, c.light_attenuation_mode, c.light_source_body_id, static_cast<double>(c.light_intensity), static_cast<double>(c.light_color_r), static_cast<double>(c.light_color_g), static_cast<double>(c.light_color_b), static_cast<double>(c.light_ambient), static_cast<double>(c.light_terminator_softness), static_cast<double>(c.light_specular_scale));
		append_format(text, "  Light geometry       dir=(%.4g,%.4g,%.4g) pos=(%.6g,%.6g,%.6g) ref_dist=%.4g, body_emit_light=%u (gain %.4g, ref %.4g)\n", static_cast<double>(c.light_direction_x), static_cast<double>(c.light_direction_y), static_cast<double>(c.light_direction_z), static_cast<double>(c.light_position_x), static_cast<double>(c.light_position_y), static_cast<double>(c.light_position_z), static_cast<double>(c.light_reference_distance), c.body_emission_lighting_enabled, static_cast<double>(c.body_emission_lighting_gain), static_cast<double>(c.body_emission_lighting_reference_distance));
		append_format(text, "  Body render config   detail %u, shadow_casters %u, emit_sources %u, lod_px %u, point_px %u, low_power %u, octaves %u, atmo_global %.3g\n", c.body_lighting_detail, c.body_shadow_caster_limit, c.body_emission_source_limit, c.body_render_lod_pixel_threshold, c.body_render_point_pixel_threshold, c.body_render_low_power_mode, c.body_noise_octaves, c.body_atmosphere_global_intensity);
	}

	static void append_sky_and_extensions(std::string& text, const GpuCameraPushConstants& c) {
		using Core::Diagnostics::append_format;
		append_format(text, "  Sky                  enabled %s, source %u, panorama %u/%u (%ux%u), cache %u (res %u), seed %u, master %.3g, qual %.2f\n", (c.sky.enabled != 0U) ? "yes" : "no", c.sky_background_source, c.sky_panorama_id, c.sky_panorama_quality, c.sky_panorama_width, c.sky_panorama_height, c.sky_cache_enabled, c.sky_cache_resolution, c.sky.seed, c.sky.master_intensity, c.sky.quality_factor);
		append_format(text, "  Sky layers           stars=%u(dens %.3g, br %.3g, prof %u, place %u) neb=%u(int %.3g, oct %u, lay %u) gal=%u(dens %.3g, br %.3g, morph %u)\n", c.sky.stars_enabled, c.sky_star_density, c.sky_star_brightness, c.sky.star_profile_model, c.sky.star_placement_model, c.sky.nebula_enabled, c.sky_nebula_intensity, c.sky.nebula_octaves, c.sky.nebula_layer_count, c.sky.galaxies_enabled, c.sky_galaxy_density, c.sky_galaxy_brightness, c.sky.galaxy_morphology_model);
		append_format(text, "  Sky exotic & grid    clusters=%u(dens %.3g, mem %u) dust=%u(dens %.3g, int %.3g) quasar=%u pulsar=%u snr=%u grid=%u(op %.3g, fill %u)\n", c.sky.clusters_enabled, c.sky_cluster_density, c.sky.cluster_member_count, c.sky.dust_enabled, c.sky_dust_density, c.sky_dust_intensity, c.sky.quasar_enabled, c.sky.pulsar_enabled, c.sky.snr_enabled, c.sky.grid_enabled, c.sky_grid_opacity, c.sky.grid_cell_fill_mode);
		append_format(text, "  Sky grading          hue %.4g rad, sat %.3g, rot %.4g rad, bg (%.3g,%.3g,%.3g), dyn_rot %u, dyn_mot %u, fov_qual %u\n", c.sky_hue_shift_rad, c.sky_saturation, c.sky_rotation_rad, c.sky_background_r, c.sky_background_g, c.sky_background_b, c.sky.dynamic_rotation, c.sky.dynamic_motion, c.sky.adaptive_fov_quality);
		append_format(text, "  Body textures        earth_day %u px, earth_night %u px, catalog_widths [%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u]\n", c.earth_day_width, c.earth_night_width, c.body_texture_widths[0], c.body_texture_widths[1], c.body_texture_widths[2], c.body_texture_widths[3], c.body_texture_widths[4], c.body_texture_widths[5], c.body_texture_widths[6], c.body_texture_widths[7], c.body_texture_widths[8], c.body_texture_widths[9], c.body_texture_widths[10], c.body_texture_widths[11], c.body_texture_widths[12], c.body_texture_widths[13]);

		append_format(text, "  Primary disk         enabled %.0f, r_in %.3g, r_out %.3g M, T_peak %.1f K, T_floor %.1f K, bright %.3g, op %.3g, beam %.3g, sat %.3g\n", static_cast<double>(c.primary_disk.enabled), static_cast<double>(c.primary_disk.inner_radius_scale), static_cast<double>(c.primary_disk.outer_radius_mass_units), static_cast<double>(c.primary_disk.peak_temperature_k), static_cast<double>(c.primary_disk.floor_temperature_k), static_cast<double>(c.primary_disk.brightness), static_cast<double>(c.primary_disk.opacity_scale), static_cast<double>(c.primary_disk.extra_beaming_exponent), static_cast<double>(c.primary_disk.color_saturation));
		append_format(text, "  Primary disk detail  exp %.3g, zt %.3g, edge %.3g, rot %.3g, ring(%.2g,%.2g,%.2g), spiral(%g,%.2g,%.2g), turb(%.2g,%.2g,%g), grain(%.2g,%.2g)\n", static_cast<double>(c.primary_disk.temperature_exponent), static_cast<double>(c.primary_disk.zero_torque_strength), static_cast<double>(c.primary_disk.edge_softness), static_cast<double>(c.primary_disk.rotation_speed_scale), static_cast<double>(c.primary_disk.ring_amplitude), static_cast<double>(c.primary_disk.ring_frequency), static_cast<double>(c.primary_disk.ring_sharpness), static_cast<double>(c.primary_disk.spiral_arm_count), static_cast<double>(c.primary_disk.spiral_amplitude), static_cast<double>(c.primary_disk.spiral_pitch), static_cast<double>(c.primary_disk.turbulence_amplitude), static_cast<double>(c.primary_disk.turbulence_scale), static_cast<double>(c.primary_disk.turbulence_octaves), static_cast<double>(c.primary_disk.grain_amplitude), static_cast<double>(c.primary_disk.grain_scale));
		append_format(text, "  Hydro disk           model %u, mdot %.3g, r_in %.3g, r_c %.3g, gamma %.4g, tau %.3g, dens %.3g, flags 0x%X, l %.4g, w_in %.4g, bounds [%.3g,%.3g]\n", c.hydro_disk.model, static_cast<double>(c.hydro_disk.accretion_rate_scale), static_cast<double>(c.hydro_disk.torus_inner_radius), static_cast<double>(c.hydro_disk.torus_center_radius), static_cast<double>(c.hydro_disk.adiabatic_index), static_cast<double>(c.hydro_disk.optical_depth_scale), static_cast<double>(c.hydro_disk.sampling_density), c.hydro_disk.flags, static_cast<double>(c.hydro_disk.specific_angular_momentum), static_cast<double>(c.hydro_disk.potential_inner), static_cast<double>(c.hydro_disk.inner_bound), static_cast<double>(c.hydro_disk.outer_bound));
		append_format(text, "  Relativistic jet     enabled %.0f, geom %.0f, B_H %.3g T, sigma %.3g, r=[%.3g,%.3g], gamma=[%.3g,%.3g], model %.0f, freq %.3g Hz, bright %.3g, samples %.0f\n", static_cast<double>(c.jet.enabled), static_cast<double>(c.jet.geometry), static_cast<double>(c.jet.horizon_field_tesla), static_cast<double>(c.jet.magnetization), static_cast<double>(c.jet.inner_radius), static_cast<double>(c.jet.outer_radius), static_cast<double>(c.jet.lorentz_inner), static_cast<double>(c.jet.lorentz_max), static_cast<double>(c.jet.emission_model), static_cast<double>(c.jet.observing_frequency_hz), static_cast<double>(c.jet.brightness), static_cast<double>(c.jet.max_samples));
		append_format(text, "  Dark matter          halos %u, flags 0x%X, lens_str %.3g, vis_int %.3g, vis_mode %.0f, step_frac %.3g\n", c.dark_matter.halo_count, c.dark_matter.flags, static_cast<double>(c.dark_matter.lensing_strength), static_cast<double>(c.dark_matter.visual_intensity), static_cast<double>(c.dark_matter.visual_mode), static_cast<double>(c.dark_matter.step_fraction));
		const uint32_t dm_listed = std::min<uint32_t>(c.dark_matter.halo_count, 8U);
		for (uint32_t hi = 0; hi < dm_listed; ++hi) {
			const auto& h = c.dark_matter.halos[hi];
			append_format(text, "    dm[%u] prof=%u flags=0x%X pos=(%.4g,%.4g,%.4g) mass_norm=%.4g r_s=%.4g trunc=%.4g q=(%.3g,%.3g)\n", hi, h.profile, h.flags, static_cast<double>(h.position_x), static_cast<double>(h.position_y), static_cast<double>(h.position_z), static_cast<double>(h.mass_norm), static_cast<double>(h.scale_radius), static_cast<double>(h.truncation_radius), static_cast<double>(h.axis_ratio_y), static_cast<double>(h.axis_ratio_z));
		}
		append_format(text, "  Cosmology            table %u, H0 %.4g, ltb(H0 %.4g, r_v %.4g, w_v %.4g, Om_in %.3g, Om_out %.3g, t0 %.4g), evap_rate %.4g\n", c.cosmology.table_size, static_cast<double>(c.cosmology.hubble0), static_cast<double>(c.cosmology.ltb_hubble0), static_cast<double>(c.cosmology.ltb_void_radius), static_cast<double>(c.cosmology.ltb_void_width), static_cast<double>(c.cosmology.ltb_omega_inner), static_cast<double>(c.cosmology.ltb_omega_outer), static_cast<double>(c.cosmology.ltb_present_time), static_cast<double>(c.cosmology.evaporation_rate));
	}

	static void append_bodies_catalog(std::string& text, std::span<const GpuBodyData> bodies, const std::array<double, 3>& eye) {
		using Core::Diagnostics::append_format;
		append_format(text, "  Bodies               %llu submitted (GPU body_count field=%u)\n", static_cast<unsigned long long>(bodies.size()), static_cast<unsigned>(bodies.size()));
		const size_t listed = std::min(bodies.size(), kMaximumBodyLines);
		for (size_t i = 0; i < listed; ++i) {
			const GpuBodyData& b = bodies[i];
			const double dx = b.position[0] - eye[0];
			const double dy = b.position[1] - eye[1];
			const double dz = b.position[2] - eye[2];
			const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
			const double ratio = distance / std::max(b.radius, 1.0e-9);
			append_format(text, "    [%llu] id=%u preset=%u geom=%u tex=%u earth(var=%u,q=%u,soft=%.3f) pos=(%.9g,%.9g,%.9g) vel=(%.4g,%.4g,%.4g) r=%.9g m=%.6g q=%.3g T=%.1fK oblate=%.3g spin=%.3g cam_d=%.9g (%.4f R)%s\n", static_cast<unsigned long long>(i), b.body_id, b.preset_3d, b.geometry_model, b.surface_texture_mode, b.earth_map_variant, b.earth_map_quality, static_cast<double>(b.earth_terminator_softness), b.position[0], b.position[1], b.position[2], b.velocity[0], b.velocity[1], b.velocity[2], b.radius, b.mass, b.charge, b.temperature, b.oblateness_ratio, b.spin_parameter, distance, ratio, (ratio < 1.0) ? " CAMERA INSIDE" : "");
			append_format(text, "      surface: col1=(%.2f,%.2f,%.2f) col2=(%.2f,%.2f,%.2f) col3=(%.2f,%.2f,%.2f) noise=(%.2g,%.2g) detail=%.2g polar=%.2g ring=%.0f night=%.2g spec_r=%.2g emit=%.3g (mode=%u,illum=%u)\n", b.color_primary[0], b.color_primary[1], b.color_primary[2], b.color_secondary[0], b.color_secondary[1], b.color_secondary[2], b.color_tertiary[0], b.color_tertiary[1], b.color_tertiary[2], b.noise_scale, b.noise_roughness, b.texture_detail_scale, b.polar_cap_strength, b.ring_system_enabled, b.night_side_light_intensity, b.specular_roughness, b.emission_intensity, b.emission_color_mode, b.emission_illuminates_others);
			append_format(text, "      atmo&phys: mode=%u thick=%.3g detail=%u prof=%u h_s=%.3g rho0=%.3g n0=%.5g mie=(%.3g,%.2f) therm_in=%.2f cond=%.2f k2=%.2f tide_P=%.3g moi=%.2f layers=%u\n", b.atmosphere_mode, b.atmosphere_thickness, b.atmosphere_detail_level, b.atmosphere_profile_type, static_cast<double>(b.atmosphere_scale_height), static_cast<double>(b.atmosphere_surface_density), static_cast<double>(b.atmosphere_refractive_index_n0), static_cast<double>(b.atmosphere_mie_density), static_cast<double>(b.atmosphere_mie_anisotropy), static_cast<double>(b.thermal_inertia), static_cast<double>(b.surface_conductivity), static_cast<double>(b.tidal_love_k2), static_cast<double>(b.tidal_heating_power), static_cast<double>(b.moment_of_inertia_factor), b.surface_layer_count);
			if (b.preset_3d == 8U || b.disk.enabled > 0.5f) {
				append_format(text, "      disk: enabled=%.0f r_in=%.3g r_out=%.3g T_peak=%.1fK bright=%.3g op=%.3g\n", static_cast<double>(b.disk.enabled), static_cast<double>(b.disk.inner_radius_scale), static_cast<double>(b.disk.outer_radius_mass_units), static_cast<double>(b.disk.peak_temperature_k), static_cast<double>(b.disk.brightness), static_cast<double>(b.disk.opacity_scale));
			}
			const uint32_t layer_n = std::min<uint32_t>(b.surface_layer_count, static_cast<uint32_t>(kMaxSurfaceLayers));
			for (uint32_t li = 0; li < layer_n; ++li) {
				const auto& l = b.surface_layers[li];
				if (l.enabled == 0U) continue;
				append_format(text, "      layer[%u]: pat=%u blend=%u mask=%u op=%.2f scale=%.2f emit=%.2f oct=%u\n", li, l.pattern, l.blend, l.mask, static_cast<double>(l.opacity), static_cast<double>(l.scale), static_cast<double>(l.emission), l.octaves);
			}
		}
		if (bodies.size() > listed) {
			append_format(text, "    ... %llu more bodies\n", static_cast<unsigned long long>(bodies.size() - listed));
		}
	}

public:
	static constexpr size_t kMaximumBodyLines = 32;

	[[nodiscard]] static const char* state_name(DispatchState state) noexcept {
		switch (state) {
			case DispatchState::InFlight: return "in flight";
			case DispatchState::Completed: return "completed";
			case DispatchState::Failed: return "failed";
		}
		return "unknown";
	}

	[[nodiscard]] static std::string describe(const GpuCameraPushConstants& c, std::span<const GpuBodyData> bodies, std::string_view route, DispatchState state, double duration_ms, const RenderTelemetrySnapshot* telemetry = nullptr) {
		std::string text;
		text.reserve(32768);
		std::array<double, 3> eye{0.0, 0.0, 0.0};
		append_dispatch_and_telemetry(text, c, route, state, duration_ms, telemetry);
		append_metric_and_integration(text, c);
		append_observer_and_lighting(text, c, eye);
		append_sky_and_extensions(text, c);
		append_bodies_catalog(text, bodies, eye);
		return text;
	}

	static void publish(const GpuCameraPushConstants& constants, std::span<const GpuBodyData> bodies, std::string_view route, DispatchState state, double duration_ms, const RenderTelemetrySnapshot* telemetry = nullptr) noexcept {
		try {
			Core::Diagnostics::publish_render_snapshot(describe(constants, bodies, route, state, duration_ms, telemetry));
		} catch (...) {
		}
	}
};

}
