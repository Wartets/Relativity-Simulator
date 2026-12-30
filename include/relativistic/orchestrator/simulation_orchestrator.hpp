#pragma once

#include "relativistic/core/diagnostics/crash_reporter.hpp"
#include "relativistic/core/diagnostics/diagnostics_registry.hpp"
#include "relativistic/core/engine_log.hpp"
#include "relativistic/core/physical_constants_engine.hpp"
#include "relativistic/core/spsc_queue.hpp"
#include "relativistic/cosmology/cosmology_settings.hpp"
#include "relativistic/dark_matter/dark_matter_field.hpp"
#include "relativistic/dynamics/body_surface_layers.hpp"
#include "relativistic/dynamics/bulk_body_actions.hpp"
#include "relativistic/dynamics/complex_body_geometry.hpp"
#include "relativistic/dynamics/complex_shape_modifiers.hpp"
#include "relativistic/dynamics/pn/pn_integrator.hpp"
#include "relativistic/dynamics/pn/pn_nbody_system.hpp"
#include "relativistic/io/scenario/scenario_locator.hpp"
#include "relativistic/io/scenario/scenario_serializer.hpp"
#include "relativistic/metrics/null_cone_quantum.hpp"
#include "relativistic/observer/coordinate_systems.hpp"
#include "relativistic/orchestrator/command.hpp"
#include "relativistic/orchestrator/performance_auto_tuner.hpp"
#include "relativistic/orchestrator/performance_profiler.hpp"
#include "relativistic/orchestrator/scheduler.hpp"
#include "relativistic/render/accretion_disk/accretion_disk_settings.hpp"
#include "relativistic/render/accretion_disk/hydro_disk_settings.hpp"
#include "relativistic/render/accretion_disk/hydro_disk_shading.hpp"
#include "relativistic/render/bodies/atmosphere_physics.hpp"
#include "relativistic/render/bodies/body_color_palette.hpp"
#include "relativistic/render/bodies/body_lighting.hpp"
#include "relativistic/render/bodies/complex_body_raytracer.hpp"
#include "relativistic/render/camera_motion_controller.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/jet/jet_settings.hpp"
#include "relativistic/render/skybox/skybox_renderer.hpp"
#include "relativistic/render/viewport_display_config.hpp"
#include "relativistic/units/unit_system.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <optional>
#include <cmath>
#include <numbers>
#include <fstream>
#include <sstream>
#include <cctype>
#include <mutex>
#include <functional>
#include <random>
#include <vector>

namespace Relativistic::Orchestrator {

enum class MotionQualityMode : uint32_t {
	Disabled = 0,
	Automatic = 1,
	Fixed = 2,
	Schematic = 3,
	IntelligentAdaptive = 4
};

struct PhysicalParameters {
	double mass{1.0};
	double spin{0.0};
	double charge{0.0};
	double cosmological_lambda{0.0};
	double wormhole_throat{1.0};
	double warp_velocity{1.0};
	double warp_bubble_radius{15.0};
	double warp_wall_sharpness{0.4};
	double wormhole_tidal_potential{0.0};
	double teves_critical_acceleration{1.0e-3};
	double quantum_gamma0{1.0};
	double quantum_alpha_loop{1.0};
	double quantum_chi_anom{0.0};
	double quantum_l_planck{0.2};
	uint32_t projection_mode{3};
	uint32_t time_flow_mode{0};
	double camera_speed{10.0};
	double camera_fov_deg{60.0};
	double camera_exposure{0.0};
	uint32_t tonemapping_mode{0};
	double integration_rtol{1e-01};
	double integration_atol{1e-04};
	double initial_step_size{-0.05};
	double integration_min_step{0.0008};
	double integration_max_step{38.0};
	double integration_step_factor{0.45};
	double escape_radius{100.0};
	double resolution_scale{0.5};
	uint32_t max_ray_steps{2048};
	uint32_t performance_preset{1};
	uint32_t camera_mode{0};
	bool camera_collision_enabled{false};
	double camera_collision_clearance{0.05};
	bool camera_motion_live_refresh{true};
	uint32_t surface_walk_body_id{0};
	uint32_t visual_overlays_flags{Relativistic::Render::RenderFlags::SKYBOX_STARS | Relativistic::Render::RenderFlags::USE_TILED_DISTRIBUTION | Relativistic::Render::RenderFlags::ENABLE_BODY_DOPPLER_BEAMING | Relativistic::Render::RenderFlags::ENABLE_BODY_GRAV_REDSHIFT | Relativistic::Render::RenderFlags::ENABLE_ATMOSPHERE_SCATTERING | Relativistic::Render::RenderFlags::ENABLE_3D_BODY_RAYTRACING | Relativistic::Render::RenderFlags::ASYNC_PBO_STREAMING};
	double sky_star_density{91.064};
	double sky_star_brightness{1.81};
	double sky_nebula_intensity{0.23};
	double sky_grid_opacity{0.5};
	double sky_rotation_deg{0.0};
	double sky_hue_shift_deg{0.0};
	double sky_saturation{0.84};
	double sky_background_r{0.0};
	double sky_background_g{0.0};
	double sky_background_b{0.0};
	double sky_star_brightness_variation{0.5};
	double sky_star_size_variation{0.54};
	double sky_star_color_variation{1.0};
	double sky_star_temperature_bias{0.32};
	uint32_t sky_procedural_seed{56};
	uint32_t sky_background_source{0};
	uint32_t sky_panorama_id{0};
	uint32_t sky_panorama_quality{1};
	bool sky_cache_enabled{false};
	uint32_t sky_cache_resolution{1};
	double sky_galaxy_density{0.5};
	double sky_galaxy_brightness{0.07};
	double sky_galaxy_size_scale{1.0};
	double sky_dust_density{3.85};
	double sky_dust_intensity{1.3};
	double sky_dust_scale{3.82};
	double sky_cluster_density{0.184};
	double sky_cluster_brightness{0.0};
	double sky_cluster_size_scale{1.61};
	Render::ProceduralSkySettings sky{};

	void sync_sky_fields() noexcept {
		const double master = std::max(sky.master_intensity, 0.0);
		sky_rotation_deg = sky.orientation_yaw_deg;
		sky_hue_shift_deg = sky.hue_shift_deg;
		sky_saturation = sky.saturation;
		sky_procedural_seed = sky.seed;
		sky_star_density = sky.stars_enabled ? sky.star_density : 0.0;
		sky_star_brightness = sky.stars_enabled ? (sky.star_brightness * master) : 0.0;
		sky_nebula_intensity = sky.nebula_enabled ? (sky.nebula_intensity * master * sky.nebula_quality_factor) : 0.0;
		sky_grid_opacity = sky.grid_enabled ? (sky.grid_opacity * master) : 0.0;
		sky_background_r = static_cast<double>(sky.background_color[0]) * master;
		sky_background_g = static_cast<double>(sky.background_color[1]) * master;
		sky_background_b = static_cast<double>(sky.background_color[2]) * master;
		sky_star_brightness_variation = sky.star_brightness_variation;
		sky_star_size_variation = std::clamp((sky.star_size_max - sky.star_size_min) * 500.0, 0.0, 1.0);
		sky_star_color_variation = sky.star_color_variation;
		sky_star_temperature_bias = sky.star_temperature_bias;
		sky_galaxy_density = sky.galaxies_enabled ? sky.galaxy_density : 0.0;
		sky_galaxy_brightness = sky.galaxies_enabled ? (sky.galaxy_brightness * master) : 0.0;
		sky_galaxy_size_scale = sky.galaxy_size_scale;
		sky_dust_density = sky.dust_enabled ? sky.dust_density : 0.0;
		sky_dust_intensity = sky.dust_enabled ? (sky.dust_intensity * master * sky.dust_quality_factor) : 0.0;
		sky_dust_scale = sky.dust_scale;
		sky_cluster_density = sky.clusters_enabled ? sky.cluster_density : 0.0;
		sky_cluster_brightness = sky.clusters_enabled ? (sky.cluster_brightness * master * sky.cluster_quality_factor) : 0.0;
		sky_cluster_size_scale = sky.cluster_size_scale;

		if (sky.grid_enabled && sky.grid_opacity > 0.0) {
			visual_overlays_flags |= Render::RenderFlags::USE_GRID_SKYBOX;
		} else {
			visual_overlays_flags &= ~Render::RenderFlags::USE_GRID_SKYBOX;
		}
	}

	uint32_t work_distribution_mode{1};
	bool force_texture_reallocation{false};
	bool async_pbo_streaming_enabled{true};
	uint32_t async_pbo_ring_depth{2};
	uint32_t gpu_band_pipeline_depth{2};
	bool multi_gpu_enabled{false};
	double multi_gpu_load_balance_smoothing{0.80};
	uint32_t rolling_average_frame_count{10};
	double render_distance_scale{470.0};
	bool lod_enabled{false};
	double lod_distance_scale{1000.0};
	uint32_t lod_reduced_ray_steps{256};
	bool use_gpu_compute{true};
	uint32_t motion_quality_mode{1};
	double motion_quality_scale{0.65};
	double motion_target_fps{20.0};
	double motion_min_scale{0.25};
	double motion_max_scale{1.00};
	double motion_stability_smoothing{0.88};
	double motion_step_budget_scale{0.40};
	double motion_settle_delay_ms{250.0};
	double motion_recovery_rate{1.5};
	bool motion_prefer_checkerboard{true};
	uint32_t step_controller_mode{1};
	bool space_skipping_enabled{false};
	double space_skip_radius_scale{140.0};
	double pole_guard_precision_scale{5.5};
	double far_field_step_scale{7.8};
	bool schematic_mode_enabled{false};
	bool schematic_allow_simulation{true};
	double post_contrast{1.0};
	double post_saturation{1.0};
	double post_lift{0.0};
	double post_gamma{1.0};
	double post_gain{1.0};
	double post_vignette_strength{0.0};
	double post_highlights{0.0};
	double post_shadows{0.0};
	bool gpu_post_processing_enabled{true};
	bool gpu_persistent_queue_enabled{true};
	uint32_t gpu_persistent_tile_size{16};
	bool gpu_specialized_pipelines{true};
	uint32_t shader_optimization_level{2};
	uint32_t shader_max_archived_per_precision{3};
	bool interlace_rendering_enabled{false};
	uint32_t reconstruction_mode{0};
	double discontinuity_blend_threshold{0.25};
	bool spectral_lut_enabled{true};
	uint32_t spectral_lut_size{1024};
	bool dynamic_resolution_enabled{false};
	double dynamic_resolution_target_fps{20.0};
	bool adaptive_tile_prepass_enabled{false};
	double prepass_distance_threshold_rh{160.0};
	double prepass_impact_margin_rh{150.0};
	bool async_ui_diagnostics{true};
	double diagnostics_update_rate_hz{10.0};
	bool body_bvh_enabled{true};
	uint32_t body_bvh_min_bodies{8};
	bool cpu_analytic_christoffel{true};
	bool cpu_fallback_during_gpu_compile{true};
	uint32_t body_render_lod_pixel_threshold{10};
	bool body_shadows_enabled{true};
	double body_atmosphere_global_intensity{1.0};
	bool body_render_low_power_mode{false};
	bool bodies_only_render_mode{false};
	bool body_disk_occlusion_enabled{true};
	uint32_t body_render_point_pixel_threshold{2};
	uint32_t body_noise_octaves{4};
	uint32_t complex_render_mode{0};
	uint32_t complex_normal_quality{1};
	uint32_t complex_max_raymarch_steps{24};
	double complex_step_relaxation{0.75};
	double complex_hit_epsilon{0.002};
	uint32_t complex_lod_full_pixel_threshold{24};
	uint32_t complex_lod_proxy_pixel_threshold{6};
	bool complex_cast_shadows{true};
	double disk_temperature_scale_k{12546.0};
	double disk_temperature_floor_k{1200.0};
	double disk_doppler_beaming_exponent{0.0};
	double disk_color_saturation{1.0};
	Render::AccretionDiskSettings primary_disk{};
	Render::HydroDiskSettings hydro_disk{};
	Render::JetSettings jet{};
	DarkMatter::DarkMatterFieldSettings dark_matter{};
	Cosmology::CosmologySettings cosmology{};
	uint32_t light_source_mode{0};
	uint32_t light_attenuation_mode{0};
	uint32_t light_source_body_id{0};
	bool body_emission_lighting_enabled{false};
	uint32_t body_lighting_detail{2};
	uint32_t body_shadow_caster_limit{32};
	uint32_t body_emission_source_limit{8};
	double light_intensity{1.0};
	double light_color_r{1.0};
	double light_color_g{1.0};
	double light_color_b{1.0};
	double light_ambient{0.04};
	double light_terminator_softness{0.12};
	double light_specular_scale{1.0};
	double light_direction_azimuth_deg{45.0};
	double light_direction_elevation_deg{35.0};
	double light_position_x{100.0};
	double light_position_y{0.0};
	double light_position_z{0.0};
	double light_reference_distance{50.0};
	double body_emission_lighting_gain{1.0};
	double body_emission_lighting_reference_distance{30.0};
	Render::ViewportDisplayConfig viewport_display{};
};

struct CustomParameterEntry {
	char name[64]{};
	double value{0.0};
	bool active{false};
};

struct CameraState {
	std::array<double, 3> position{-5.0, 37.0, -7.0};
	std::array<double, 3> target{0.0, 0.0, 0.0};
	std::array<double, 3> velocity{0.0, 0.0, 0.0};
	double pitch{0.0};
	double yaw{130.0};
	double roll{0.0};
	double fov_deg{60.0};
	double speed{15.0};
	double radius{37.986839};
	double theta{1.7561299};
	double phi{1.7051178};
	double orbit_distance{37.986839};

	struct OrientationBasis {
		std::array<double, 3> forward{1.0, 0.0, 0.0};
		std::array<double, 3> right{0.0, -1.0, 0.0};
		std::array<double, 3> up{0.0, 0.0, 1.0};
	};

	[[nodiscard]] OrientationBasis orientation_basis() const noexcept {
		constexpr double degrees_to_radians = std::numbers::pi_v<double> / 180.0;
		const double cp = std::cos(pitch * degrees_to_radians);
		const double sp = std::sin(pitch * degrees_to_radians);
		const double cy = std::cos(yaw * degrees_to_radians);
		const double sy = std::sin(yaw * degrees_to_radians);
		const double cr = std::cos(roll * degrees_to_radians);
		const double sr = std::sin(roll * degrees_to_radians);

		const std::array<double, 3> level_right{sy, -cy, 0.0};
		const std::array<double, 3> level_up{-sp * cy, -sp * sy, cp};

		OrientationBasis basis;
		basis.forward = {cp * cy, cp * sy, sp};
		for (size_t i = 0; i < 3; ++i) {
			basis.right[i] = cr * level_right[i] - sr * level_up[i];
			basis.up[i] = sr * level_right[i] + cr * level_up[i];
		}
		return basis;
	}

	[[nodiscard]] std::array<double, 3> spherical_coordinates() const noexcept {
		const double distance = std::sqrt(position[0] * position[0] + position[1] * position[1] + position[2] * position[2]);
		const double polar = (distance > 1e-12) ? std::acos(std::clamp(position[2] / distance, -1.0, 1.0)) : (std::numbers::pi_v<double> / 2.0);
		return {std::max(distance, 1e-6), polar, std::atan2(position[1], position[0])};
	}

	void synchronize_spherical() noexcept {
		const auto coordinates = spherical_coordinates();
		radius = coordinates[0];
		theta = coordinates[1];
		phi = coordinates[2];
	}
};

template <size_t QueueCapacity = 1024>
class SimulationOrchestrator {
public:
	static constexpr uint32_t CUSTOM_PERFORMANCE_PRESET = 6;
	static constexpr uint32_t AUTO_TUNED_PERFORMANCE_PRESET = 7;
	static constexpr const char* CUSTOM_SCENARIO_NAME = "Custom Spacetime";
	using PostCommandAction = std::function<void(SimulationOrchestrator&)>;

private:
	Core::SpscQueue<Command, QueueCapacity> command_queue_;
	Core::SpscQueue<CommandResult, QueueCapacity> result_queue_;

	Scheduler<double> scheduler_;
	PhysicalParameters params_;
	CameraState camera_{};
	std::string active_metric_name_{"Schwarzschild"};
	std::string active_integrator_name_{"RK45"};
	std::string active_scenario_name_{CUSTOM_SCENARIO_NAME};
	std::string active_scenario_path_{};
	CameraState home_camera_{};
	Dynamics::PostNewtonianSystem nbody_system_{};
	Dynamics::BodySurfaceLayerRegistry surface_layers_{};
	Render::BodyEmissionRegistry body_emissions_{};
	Render::BodyExtendedPhysicsRegistry extended_physics_{};
	Render::BodyColorPaletteRegistry color_palettes_{};
	Dynamics::ComplexBodyRegistry complex_bodies_{};
	Dynamics::ComplexShapeModifiersRegistry complex_modifiers_{};
	PerformanceProfiler profiler_{};
	Core::ConstantsEngine constants_engine_{};
	Dynamics::InteractionConfig interaction_config_{};
	Dynamics::ComplexCollisionConfig complex_collision_config_{};
	Units::UnitDisplayPreferences unit_preferences_{};
	std::array<CustomParameterEntry, 32> custom_params_{};
	std::mutex post_command_mutex_{};
	std::vector<PostCommandAction> post_command_actions_{};
	std::mutex command_producer_mutex_{};
	Observer::CoordinatePreferences coordinate_preferences_{};
	PerformanceAutoTuner auto_tuner_{};
	mutable Render::CameraMotionController motion_controller_{};
	mutable std::array<double, 3> motion_prev_cam_pos_{0.0, 0.0, 0.0};
	mutable double motion_prev_cam_pitch_{0.0};
	mutable double motion_prev_cam_yaw_{0.0};
	mutable double motion_prev_cam_roll_{0.0};
	mutable bool motion_prev_cam_initialized_{false};
	mutable bool motion_move_pending_{false};
	mutable std::chrono::steady_clock::time_point motion_last_tick_tp_{};
	mutable std::chrono::steady_clock::time_point motion_last_move_tp_{};
	mutable double motion_last_frame_ms_{50.0};
	bool user_schematic_mode_{false};
	std::atomic<bool> post_command_pending_{false};

	struct CosmologyCache {
		std::mutex mutex;
		Cosmology::DarkEnergyParameters key{};
		uint32_t metric{0};
		double hubble0{-1.0};
		bool valid{false};
		Cosmology::ExpansionHistoryBuilder::Result result{};
	};
	mutable CosmologyCache cosmology_cache_{};

	std::atomic<bool> is_running_{true};
	std::atomic<uint64_t> commands_processed_{0};
	std::atomic<uint64_t> state_version_{1};
	std::atomic<uint64_t> pending_screenshot_requests_{0};
	std::atomic<int> pending_sequence_action_{0};
	std::mutex pending_capture_mutex_{};
	std::string pending_screenshot_pattern_{};

	void sync_camera_spherical_from_cartesian() noexcept {
		camera_.synchronize_spherical();
	}

	bool detect_camera_pose_changed() const noexcept {
		if (!motion_prev_cam_initialized_) {
			motion_prev_cam_pos_ = camera_.position;
			motion_prev_cam_pitch_ = camera_.pitch;
			motion_prev_cam_yaw_ = camera_.yaw;
			motion_prev_cam_roll_ = camera_.roll;
			motion_prev_cam_initialized_ = true;
			return false;
		}
		const double dx = camera_.position[0] - motion_prev_cam_pos_[0];
		const double dy = camera_.position[1] - motion_prev_cam_pos_[1];
		const double dz = camera_.position[2] - motion_prev_cam_pos_[2];
		const bool moved = (dx * dx + dy * dy + dz * dz) > 1.0e-14
			|| std::abs(camera_.pitch - motion_prev_cam_pitch_) > 1.0e-6
			|| std::abs(camera_.yaw - motion_prev_cam_yaw_) > 1.0e-6
			|| std::abs(camera_.roll - motion_prev_cam_roll_) > 1.0e-6;
		if (moved) {
			motion_prev_cam_pos_ = camera_.position;
			motion_prev_cam_pitch_ = camera_.pitch;
			motion_prev_cam_yaw_ = camera_.yaw;
			motion_prev_cam_roll_ = camera_.roll;
			motion_last_move_tp_ = std::chrono::steady_clock::now();
		}
		return moved;
	}

	void update_motion_schematic_state(bool force_moving = false) noexcept {
		const auto now = std::chrono::steady_clock::now();
		if (force_moving) {
			motion_last_move_tp_ = now;
			motion_prev_cam_pos_ = camera_.position;
			motion_prev_cam_pitch_ = camera_.pitch;
			motion_prev_cam_yaw_ = camera_.yaw;
			motion_prev_cam_roll_ = camera_.roll;
			motion_prev_cam_initialized_ = true;
		}
		const bool moved = detect_camera_pose_changed() || force_moving;
		if (moved) {
			motion_move_pending_ = true;
		}
		if (params_.motion_quality_mode == static_cast<uint32_t>(MotionQualityMode::Schematic)) {
			double dt_s = 0.016;
			if (motion_last_tick_tp_ != std::chrono::steady_clock::time_point{}) {
				dt_s = std::clamp(std::chrono::duration<double>(now - motion_last_tick_tp_).count(), 0.001, 0.25);
			}
			motion_last_tick_tp_ = now;
			const auto out = evaluate_motion_quality(moved, motion_last_frame_ms_, dt_s);
			if (params_.schematic_mode_enabled != out.schematic_active) {
				params_.schematic_mode_enabled = out.schematic_active;
				state_version_.fetch_add(1, std::memory_order_release);
			}
		} else if (params_.schematic_mode_enabled != user_schematic_mode_) {
			params_.schematic_mode_enabled = user_schematic_mode_;
			state_version_.fetch_add(1, std::memory_order_release);
		}
	}

	void sync_central_body_with_system() noexcept {
		if (!has_primary_black_hole()) {
			nbody_system_.clear_central_body();
			return;
		}

		std::lock_guard<std::recursive_mutex> bodies_lock(nbody_system_.bodies_mutex());
		bool body_at_center = false;
		for (const auto& b : nbody_system_.bodies()) {
			const double d2 = b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2];
			if (d2 < 1e-12 && b.mass > 0.5 * params_.mass) {
				body_at_center = true;
				break;
			}
		}

		if (!body_at_center) {
			Dynamics::PostNewtonianBody cb(
				0, params_.mass, 2.0 * params_.mass,
				{0.0, 0.0, 0.0}, {0.0, 0.0, 0.0},
				{0.0, 0.0, params_.spin * params_.mass}
			);
			cb.set_name("Central Object");
			nbody_system_.set_central_body(cb, true);
		} else {
			nbody_system_.clear_central_body();
		}
	}

	void sync_nbody_constants_with_engine() noexcept {
		auto cfg = nbody_system_.config();
		cfg.speed_of_light = constants_engine_.sim_speed_of_light();
		cfg.gravitational_constant = constants_engine_.sim_gravitational_constant();
		nbody_system_.set_config(cfg);
	}

	void restore_home_camera() noexcept {
		const double preserved_speed = camera_.speed;
		camera_ = home_camera_;
		camera_.speed = preserved_speed;
		camera_.velocity = {0.0, 0.0, 0.0};
		params_.camera_fov_deg = camera_.fov_deg;
		sync_camera_spherical_from_cartesian();
		camera_.orbit_distance = camera_.radius;
	}

	void restore_active_scenario() noexcept {
		if (active_scenario_path_.empty()) {
			return;
		}
		const std::string scenario_path = active_scenario_path_;
		CommandResult reload_result{};
		load_scenario_file(scenario_path.c_str(), reload_result);
		if (!reload_result.success) {
			active_scenario_name_ = CUSTOM_SCENARIO_NAME;
			active_scenario_path_.clear();
		}
	}

	void handle_horizon_absorption() noexcept {
		std::vector<Dynamics::PostNewtonianBody> bodies_copy;
		{
			std::lock_guard<std::recursive_mutex> lock(nbody_system_.bodies_mutex());
			const auto span = nbody_system_.bodies();
			bodies_copy.assign(span.begin(), span.end());
		}

		bool primary_absorbed_any = false;
		if (has_primary_black_hole()) {
			double r_h = 0.0;
			if (active_metric_name_ == "NullConeQuantum" || active_metric_name_.find("Null-Cone") != std::string::npos || active_metric_name_.find("Quantum") != std::string::npos) {
				const Metrics::NullConeQuantumMetric<double> qm(
					params_.mass,
					params_.quantum_gamma0,
					params_.quantum_alpha_loop,
					params_.quantum_chi_anom,
					params_.quantum_l_planck,
					constants_engine_.sim_speed_of_light(),
					constants_engine_.sim_gravitational_constant()
				);
				r_h = qm.has_horizon() ? qm.outer_horizon_radius() : qm.core_radius();
			} else {
				const double c_sim = std::max(constants_engine_.sim_speed_of_light(), 1.0e-12);
				const double g_sim = constants_engine_.sim_gravitational_constant();
				const double g_over_c2 = g_sim / (c_sim * c_sim);
				const double r_g = params_.mass * g_over_c2;
				const bool spin_active = (active_metric_name_.find("Kerr") != std::string::npos);
				const bool charge_active = (active_metric_name_.find("Reissner") != std::string::npos) || (active_metric_name_.find("Newman") != std::string::npos);
				const double a = spin_active ? std::clamp(params_.spin * g_over_c2, -0.999 * r_g, 0.999 * r_g) : 0.0;
				const double q = charge_active ? (params_.charge * std::sqrt(std::max(g_over_c2, 0.0))) : 0.0;
				r_h = r_g + std::sqrt(std::max(r_g * r_g - a * a - q * q, 0.0));
			}
			for (auto& b : bodies_copy) {
				if (!b.enabled || b.is_spacetime_source) continue;
				const double r = std::sqrt(b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2]);
				if (r > 1e-6 && r <= r_h * 1.001) {
					params_.mass += b.mass;
					b.enabled = false;
					b.integrity = 0.0;
					primary_absorbed_any = true;
				}
			}
			for (auto& b : bodies_copy) {
				if (!b.enabled || !b.is_spacetime_source) continue;
				const double distance = std::sqrt(b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2]);
				if (distance > r_h + b.kerr_outer_horizon_radius()) continue;
				const double orbital_angular_momentum = b.mass * (b.position[0] * b.velocity[1] - b.position[1] * b.velocity[0]);
				const double total_angular_momentum = params_.spin * params_.mass + b.spin[2] * b.mass + orbital_angular_momentum;
				params_.mass += b.mass;
				params_.spin = std::clamp(total_angular_momentum / params_.mass, -0.999 * params_.mass, 0.999 * params_.mass);
				b.enabled = false;
				b.integrity = 0.0;
				primary_absorbed_any = true;
			}
		}

		struct SourceInfo {
			size_t index;
			double horizon_radius;
		};

		std::vector<SourceInfo> sources;
		for (size_t i = 0; i < bodies_copy.size(); ++i) {
			if (bodies_copy[i].enabled && bodies_copy[i].is_spacetime_source) {
				sources.push_back(SourceInfo{i, bodies_copy[i].kerr_outer_horizon_radius()});
			}
		}

		bool sources_changed = false;

		for (const auto& source : sources) {
			auto& sb = bodies_copy[source.index];
			if (!sb.enabled) continue;
			for (auto& b : bodies_copy) {
				if (!b.enabled || b.is_spacetime_source) continue;
				const double dx = b.position[0] - sb.position[0];
				const double dy = b.position[1] - sb.position[1];
				const double dz = b.position[2] - sb.position[2];
				const double r = std::sqrt(dx * dx + dy * dy + dz * dz);
				if (r <= sb.kerr_outer_horizon_radius() * 1.001) {
					const double m_total = sb.mass + b.mass;
					if (m_total > 0.0) {
						for (size_t c = 0; c < 3; ++c) {
							sb.velocity[c] = (sb.mass * sb.velocity[c] + b.mass * b.velocity[c]) / m_total;
							sb.spin[c] += b.spin[c];
						}
					}
					sb.mass = m_total;
					sb.charge += b.charge;
					sb.enforce_spacetime_source_invariants();
					b.enabled = false;
					b.integrity = 0.0;
					sources_changed = true;
				}
			}
		}

		for (size_t i = 0; i < sources.size(); ++i) {
			auto& sa = bodies_copy[sources[i].index];
			if (!sa.enabled) continue;
			for (size_t j = i + 1; j < sources.size(); ++j) {
				auto& sbo = bodies_copy[sources[j].index];
				if (!sbo.enabled) continue;
				const double dx = sa.position[0] - sbo.position[0];
				const double dy = sa.position[1] - sbo.position[1];
				const double dz = sa.position[2] - sbo.position[2];
				const double r = std::sqrt(dx * dx + dy * dy + dz * dz);
				const double contact = std::max(sa.kerr_outer_horizon_radius(), sbo.kerr_outer_horizon_radius());
				if (r <= contact * 1.05) {
					const double m_total = sa.mass + sbo.mass;
					auto& survivor = (sa.mass >= sbo.mass) ? sa : sbo;
					auto& merged = (sa.mass >= sbo.mass) ? sbo : sa;
					for (size_t c = 0; c < 3; ++c) {
						survivor.velocity[c] = (sa.mass * sa.velocity[c] + sbo.mass * sbo.velocity[c]) / m_total;
						survivor.spin[c] += merged.spin[c];
					}
					survivor.mass = m_total;
					survivor.charge += merged.charge;
					survivor.enforce_spacetime_source_invariants();
					merged.enabled = false;
					merged.integrity = 0.0;
					sources_changed = true;
				}
			}
		}

		if (primary_absorbed_any || sources_changed) {
			Core::Diagnostics::record_milestone(std::string("horizon absorption or merger event (primary absorbed: ") + (primary_absorbed_any ? "yes" : "no") + ", sources changed: " + (sources_changed ? "yes" : "no") + ", central mass now " + std::to_string(params_.mass) + ")");
			std::vector<Dynamics::PostNewtonianBody> survivors;
			survivors.reserve(bodies_copy.size());
			for (auto& b : bodies_copy) {
				if (b.enabled) survivors.push_back(b);
			}

			std::lock_guard<std::recursive_mutex> lock(nbody_system_.bodies_mutex());
			nbody_system_.clear_bodies();
			for (auto& sb : survivors) {
				nbody_system_.add_body(sb);
			}
			nbody_system_.update_accelerations();
			sync_central_body_with_system();
		}
	}

	void advance_evaporation(double dt) noexcept {
		const auto& evaporation = params_.cosmology.evaporation;
		if (!evaporation.enabled || !has_primary_black_hole()) return;
		const double mass_scale = constants_engine_.mass_scale();
		const double time_scale = constants_engine_.time_scale();
		if (!(mass_scale > 0.0) || !(time_scale > 0.0)) return;
		Semiclassical::BlackHoleState state;
		state.mass_kg = params_.mass * mass_scale;
		state.spin_star = std::clamp(params_.spin / params_.mass, -0.999, 0.999);
		Semiclassical::EvaporatingBlackHole::advance(state, dt * time_scale * evaporation.time_acceleration, evaporation);
		params_.mass = std::max(state.mass_kg / mass_scale, 1.0e-9);
		params_.spin = state.spin_star * params_.mass;
	}

	void step_nbody_dynamics(double dt) noexcept {
		if (dt <= 0.0 || nbody_system_.body_count() == 0) return;
		std::lock_guard<std::recursive_mutex> step_lock(nbody_system_.bodies_mutex());
		std::vector<std::pair<size_t, Dynamics::PostNewtonianBody>> disabled_bodies;
		for (size_t i = 0; i < nbody_system_.bodies().size(); ++i) {
			if (!nbody_system_.bodies()[i].enabled) disabled_bodies.emplace_back(i, nbody_system_.bodies()[i]);
		}

		double max_omega = 0.0;
		bool any_enabled = false;
		const double g_sim = constants_engine_.sim_gravitational_constant();
		const bool primary_active = has_primary_black_hole();
		const auto& bodies_ref = nbody_system_.bodies();
		for (size_t i = 0; i < bodies_ref.size(); ++i) {
			const auto& b = bodies_ref[i];
			if (!b.enabled) continue;
			any_enabled = true;
			if (primary_active) {
				const double r = std::sqrt(b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2]);
				const double omega = std::sqrt(g_sim * (params_.mass + b.mass) / std::max(r * r * r, 1e-6));
				if (omega > max_omega) max_omega = omega;
			}
			for (size_t j = i + 1; j < bodies_ref.size(); ++j) {
				const auto& other = bodies_ref[j];
				if (!other.enabled) continue;
				const double mu = g_sim * (b.mass + other.mass);
				if (mu <= 0.0) continue;
				const double dx = b.position[0] - other.position[0];
				const double dy = b.position[1] - other.position[1];
				const double dz = b.position[2] - other.position[2];
				const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
				const double d_min = std::max(d, std::max(b.radius + other.radius, 1e-2));
				const double omega = std::sqrt(mu / std::max(d_min * d_min * d_min, 1e-6));
				if (omega > max_omega) max_omega = omega;
			}
		}

		if (!any_enabled) return;
		const bool is_symplectic_6 = (active_integrator_name_.find("Gauss") != std::string::npos) && (active_integrator_name_.find("6") != std::string::npos);
		const bool is_symplectic_4 = !is_symplectic_6 && ((active_integrator_name_.find("Symplectic") != std::string::npos) || (active_integrator_name_.find("Gauss") != std::string::npos));
		const bool is_vernier = (active_integrator_name_.find("Vernier") != std::string::npos);
		const bool is_cash_karp = (active_integrator_name_.find("Cash") != std::string::npos);
		const bool is_hermite = (active_integrator_name_.find("Hermite") != std::string::npos);

		double phase_budget = 0.05;
		if (is_vernier) phase_budget = 0.0125;
		else if (is_symplectic_6) phase_budget = 0.015;
		else if (is_hermite) phase_budget = 0.025;
		else if (is_cash_karp) phase_budget = 0.035;
		else if (is_symplectic_4) phase_budget = 0.04;

		const double rtol_scale = std::clamp(std::pow(std::clamp(params_.integration_rtol, 1.0e-12, 1.0e-1) / 1.0e-6, 0.2), 0.2, 2.0);
		const double safe_sub_dt = (max_omega > 1e-12) ? ((phase_budget * rtol_scale) / max_omega) : dt;
		const size_t max_sub_steps = (is_vernier || is_symplectic_6) ? size_t{2000} : size_t{1000};
		const size_t sub_steps = std::clamp(static_cast<size_t>(std::ceil(dt / std::max(safe_sub_dt, 1.0e-6))), size_t{1}, max_sub_steps);
		const double sub_dt = dt / static_cast<double>(sub_steps);
		const bool use_symplectic = is_symplectic_4 || is_symplectic_6;

		for (size_t s = 0; s < sub_steps; ++s) {
			if (use_symplectic) {
				if (is_symplectic_6) {
					const double quarter_dt = sub_dt * 0.25;
					for (int k = 0; k < 4; ++k) {
						Dynamics::SymplecticForestRuthPNIntegrator::step(nbody_system_, quarter_dt);
					}
				} else {
					Dynamics::SymplecticForestRuthPNIntegrator::step(nbody_system_, sub_dt);
				}
			} else if (is_vernier) {
				const double quarter_dt = sub_dt * 0.25;
				for (int k = 0; k < 4; ++k) {
					Dynamics::RungeKutta4PNIntegrator::step(nbody_system_, quarter_dt);
				}
			} else if (is_hermite || is_cash_karp) {
				const double half_dt = sub_dt * 0.5;
				Dynamics::RungeKutta4PNIntegrator::step(nbody_system_, half_dt);
				Dynamics::RungeKutta4PNIntegrator::step(nbody_system_, half_dt);
			} else {
				Dynamics::RungeKutta4PNIntegrator::step(nbody_system_, sub_dt);
			}
			nbody_system_.step_interactions(sub_dt);
			handle_horizon_absorption();
			{
				std::lock_guard<std::recursive_mutex> lock(nbody_system_.bodies_mutex());
				bool any_annihilated = false;
				for (const auto& b : nbody_system_.bodies()) {
					if (!b.enabled || b.integrity <= 0.0 || b.mass <= 0.0) {
						any_annihilated = true;
						break;
					}
				}
				if (any_annihilated) {
					std::vector<Dynamics::PostNewtonianBody> survivors;
					survivors.reserve(nbody_system_.body_count());
					for (const auto& b : nbody_system_.bodies()) {
						if (b.enabled && b.integrity > 0.0 && b.mass > 0.0) {
							survivors.push_back(b);
						} else {
							surface_layers_.erase(b.id);
							body_emissions_.erase(b.id);
							extended_physics_.erase(b.id);
							color_palettes_.erase(b.id);
							complex_bodies_.erase(b.id);
							complex_modifiers_.erase(b.id);
						}
					}
					nbody_system_.clear_bodies();
					for (auto& sb : survivors) {
						nbody_system_.add_body(sb);
					}
					nbody_system_.update_accelerations();
					sync_central_body_with_system();
				} else {
					for (const auto& [index, state] : disabled_bodies) {
						if (index < nbody_system_.bodies().size()) nbody_system_.bodies()[index] = state;
					}
				}
			}
		}
	}

public:
	void advance_simulation(double dt) noexcept {
		if (dt <= 0.0) return;

		advance_evaporation(dt);
		sync_central_body_with_system();
		nbody_system_.set_interaction_config(interaction_config_);
		nbody_system_.set_complex_collision_config(complex_collision_config_);
		nbody_system_.set_complex_bodies_registry(&complex_bodies_);
		nbody_system_.set_external_field(resolve_dark_matter_field(nbody_system_.time()));

		if (nbody_system_.body_count() > 0) {
			step_nbody_dynamics(dt);
			nbody_system_.advance_orientations(dt);
			refresh_all_extended_physics(dt);
		}

		if (params_.camera_mode == 3 && !scheduler_.is_paused()) {
			constexpr double position_limit = 1.0e12;
			const std::array<double, 3> advanced{
				camera_.position[0] + camera_.velocity[0] * dt,
				camera_.position[1] + camera_.velocity[1] * dt,
				camera_.position[2] + camera_.velocity[2] * dt
			};
			if (std::isfinite(advanced[0]) && std::isfinite(advanced[1]) && std::isfinite(advanced[2])) {
				camera_.position = {
					std::clamp(advanced[0], -position_limit, position_limit),
					std::clamp(advanced[1], -position_limit, position_limit),
					std::clamp(advanced[2], -position_limit, position_limit)
				};
			} else {
				camera_.velocity = {0.0, 0.0, 0.0};
			}
			sync_camera_spherical_from_cartesian();
		}

		state_version_.fetch_add(1, std::memory_order_release);
	}
	SimulationOrchestrator() noexcept {
		scheduler_.pause();
		sync_camera_spherical_from_cartesian();
		camera_.orbit_distance = camera_.radius;
		home_camera_ = camera_;
		sync_central_body_with_system();
		sync_nbody_constants_with_engine();
		nbody_system_.set_complex_bodies_registry(&complex_bodies_);
		nbody_system_.set_complex_collision_config(complex_collision_config_);
		interaction_config_.electromagnetic.vacuum_permittivity = constants_engine_.sim_vacuum_permittivity();
		interaction_config_.electromagnetic.vacuum_permeability = constants_engine_.sim_vacuum_permeability();
	}

	[[nodiscard]] bool enqueue_command(const Command& cmd) noexcept {
		std::lock_guard<std::mutex> lock(command_producer_mutex_);
		const bool pushed = command_queue_.try_push(cmd);
		if (!pushed) {
			Core::Diagnostics::count_dropped_command();
			Core::Diagnostics::record_command(std::string("DROPPED (queue full): ") + command_type_name(cmd.type));
		}
		return pushed;
	}

	[[nodiscard]] bool enqueue_command(Command&& cmd) noexcept {
		std::lock_guard<std::mutex> lock(command_producer_mutex_);
		const CommandType dropped_type = cmd.type;
		const bool pushed = command_queue_.try_push(std::move(cmd));
		if (!pushed) {
			Core::Diagnostics::count_dropped_command();
			Core::Diagnostics::record_command(std::string("DROPPED (queue full): ") + command_type_name(dropped_type));
		}
		return pushed;
	}

	[[nodiscard]] bool poll_result(CommandResult& res) noexcept {
		return result_queue_.try_pop(res);
	}

	void process_incoming_commands() noexcept {
		Command cmd;
		while (command_queue_.try_pop(cmd)) {
			CommandResult result{.success = true, .message = {}};
			apply_command(cmd, result);
			commands_processed_.fetch_add(1, std::memory_order_relaxed);
			static_cast<void>(result_queue_.try_push(result));
		}
		run_post_command_actions();
		update_motion_schematic_state(false);
	}

	void queue_post_command_action(PostCommandAction action) {
		std::lock_guard<std::mutex> lock(post_command_mutex_);
		post_command_actions_.push_back(std::move(action));
		post_command_pending_.store(true, std::memory_order_release);
	}

private:
	void run_post_command_actions() noexcept {
		if (!post_command_pending_.load(std::memory_order_acquire)) {
			return;
		}
		std::vector<PostCommandAction> actions;
		{
			std::lock_guard<std::mutex> lock(post_command_mutex_);
			actions.swap(post_command_actions_);
			post_command_pending_.store(false, std::memory_order_release);
		}
		for (auto& action : actions) {
			try {
				action(*this);
			} catch (...) {
				Core::log_error("A deferred orchestrator action failed and was skipped.");
			}
		}
		state_version_.fetch_add(1, std::memory_order_release);
	}

public:

	void apply_command(const Command& cmd, CommandResult& res) noexcept {
		res.success = true;
		Core::Diagnostics::count_command();
		{
			char trace[256];
			std::snprintf(trace, sizeof(trace), "Command type=%u parameter=%u value=%.9g steps=%llu name='%.32s' payload='%.96s'", static_cast<unsigned>(cmd.type), static_cast<unsigned>(cmd.param_type), cmd.numeric_value, static_cast<unsigned long long>(cmd.step_count), cmd.custom_param_name, cmd.text_payload);
			Core::log_trace(trace);
		}
		switch (cmd.type) {
			case CommandType::Pause:
				scheduler_.pause();
				std::strncpy(res.message, "Simulation paused", sizeof(res.message) - 1);
				break;
			case CommandType::Resume:
				scheduler_.resume();
				std::strncpy(res.message, "Simulation resumed", sizeof(res.message) - 1);
				break;
			case CommandType::Step:
				scheduler_.request_steps(cmd.step_count > 0 ? cmd.step_count : 1);
				std::strncpy(res.message, "Stepping simulation", sizeof(res.message) - 1);
				break;
			case CommandType::Warp:
				scheduler_.set_warp_factor(cmd.numeric_value);
				std::strncpy(res.message, "Warp factor updated", sizeof(res.message) - 1);
				break;
			case CommandType::Reset:
				scheduler_.reset();
				params_ = PhysicalParameters{};
				user_schematic_mode_ = false;
				camera_ = CameraState{};
				constants_engine_ = Core::ConstantsEngine{};
				sync_nbody_constants_with_engine();
				sync_camera_spherical_from_cartesian();
				camera_.orbit_distance = camera_.radius;
				home_camera_ = camera_;
				sync_central_body_with_system();
				for (auto& entry : custom_params_) {
					entry.active = false;
				}
				restore_active_scenario();
				state_version_.fetch_add(1, std::memory_order_release);
				std::strncpy(res.message, "Simulation reset to initial state", sizeof(res.message) - 1);
				break;
			case CommandType::SetTickRate:
				scheduler_.set_tick_rate(cmd.numeric_value);
				std::strncpy(res.message, "Tick rate updated", sizeof(res.message) - 1);
				break;
			case CommandType::SetParam:
				set_physical_param(cmd.param_type, cmd.numeric_value, cmd.custom_param_name);
				std::strncpy(res.message, "Parameter updated", sizeof(res.message) - 1);
				break;
			case CommandType::CameraMove:
				{
					const std::array<double, 3> moved{
						camera_.position[0] + cmd.vec_values[0],
						camera_.position[1] + cmd.vec_values[1],
						camera_.position[2] + cmd.vec_values[2]
					};
					constexpr double position_limit = 1.0e12;
					if (std::isfinite(moved[0]) && std::isfinite(moved[1]) && std::isfinite(moved[2])) {
						camera_.position = {
							std::clamp(moved[0], -position_limit, position_limit),
							std::clamp(moved[1], -position_limit, position_limit),
							std::clamp(moved[2], -position_limit, position_limit)
						};
						sync_camera_spherical_from_cartesian();
						update_motion_schematic_state(true);
						std::strncpy(res.message, "Camera translated", sizeof(res.message) - 1);
					} else {
						res.success = false;
						std::strncpy(res.message, "Camera translation rejected: non-finite result", sizeof(res.message) - 1);
					}
				}
				break;
			case CommandType::CameraRotate:
				if (std::isfinite(cmd.vec_values[0]) && std::isfinite(cmd.vec_values[1]) && std::isfinite(cmd.vec_values[2])) {
					camera_.pitch = std::clamp(camera_.pitch + cmd.vec_values[0], -89.0, 89.0);
					camera_.yaw = std::remainder(camera_.yaw + cmd.vec_values[1], 360.0);
					camera_.roll = std::remainder(camera_.roll + cmd.vec_values[2], 360.0);
					update_motion_schematic_state(true);
					std::strncpy(res.message, "Camera rotated", sizeof(res.message) - 1);
				} else {
					res.success = false;
					std::strncpy(res.message, "Camera rotation rejected: non-finite input", sizeof(res.message) - 1);
				}
				break;
			case CommandType::CameraSetFov:
				camera_.fov_deg = std::clamp(cmd.numeric_value, 5.0, 175.0);
				params_.camera_fov_deg = camera_.fov_deg;
				std::strncpy(res.message, "Camera FOV set", sizeof(res.message) - 1);
				break;
			case CommandType::CameraSetSpeed:
				camera_.speed = std::max(cmd.numeric_value, 0.001);
				params_.camera_speed = camera_.speed;
				std::strncpy(res.message, "Camera speed set", sizeof(res.message) - 1);
				break;
			case CommandType::CameraReset:
				restore_home_camera();
				std::strncpy(res.message, "Camera reset to default", sizeof(res.message) - 1);
				break;
			case CommandType::SetMetric:
				if (cmd.text_payload[0] != '\0') {
					active_metric_name_ = cmd.text_payload;
					sync_central_body_with_system();
				}
				std::strncpy(res.message, "Metric set", sizeof(res.message) - 1);
				break;
			case CommandType::SetIntegrator:
				if (cmd.text_payload[0] != '\0') {
					active_integrator_name_ = cmd.text_payload;
				}
				std::strncpy(res.message, "Integrator set", sizeof(res.message) - 1);
				break;
			case CommandType::LoadScenario:
				if (cmd.text_payload[0] != '\0') {
					load_scenario_file(cmd.text_payload, res);
				}
				break;
			case CommandType::SaveScenario:
				if (cmd.text_payload[0] != '\0') {
					save_scenario_file(cmd.text_payload, res, "Unknown", "");
				}
				break;
			case CommandType::Status:
				std::strncpy(res.message, "Status reported", sizeof(res.message) - 1);
				break;
			case CommandType::SetResolutionScale:
				params_.resolution_scale = std::clamp(cmd.numeric_value, 0.01, 2.0);
				std::strncpy(res.message, "Resolution scale updated", sizeof(res.message) - 1);
				break;
			case CommandType::SetRenderSteps:
				params_.max_ray_steps = static_cast<uint32_t>(std::clamp(cmd.step_count, uint64_t{16}, uint64_t{65536}));
				std::strncpy(res.message, "Max ray steps limit updated", sizeof(res.message) - 1);
				break;
			case CommandType::SetPerformancePreset:
				apply_performance_preset(static_cast<uint32_t>(cmd.step_count));
				std::strncpy(res.message, "Performance preset applied", sizeof(res.message) - 1);
				break;
			case CommandType::SetCameraMode:
				params_.camera_mode = static_cast<uint32_t>(cmd.step_count);
				std::strncpy(res.message, "Camera mode updated", sizeof(res.message) - 1);
				break;
			case CommandType::SetVisualOverlay:
				if (cmd.numeric_value > 0.5) {
					params_.visual_overlays_flags |= static_cast<uint32_t>(cmd.step_count);
				} else {
					params_.visual_overlays_flags &= ~static_cast<uint32_t>(cmd.step_count);
				}
				std::strncpy(res.message, "Visual overlay state toggled", sizeof(res.message) - 1);
				break;
			case CommandType::CaptureScreenshot:
				{
					std::lock_guard<std::mutex> lock(pending_capture_mutex_);
					pending_screenshot_pattern_ = cmd.text_payload;
				}
				pending_screenshot_requests_.fetch_add(1, std::memory_order_release);
				std::strncpy(res.message, "Screenshot requested", sizeof(res.message) - 1);
				break;
			case CommandType::CameraTeleport:
				camera_.position = {cmd.vec_values[0], cmd.vec_values[1], cmd.vec_values[2]};
				sync_camera_spherical_from_cartesian();
				camera_.orbit_distance = camera_.radius;
				std::strncpy(res.message, "Camera teleported", sizeof(res.message) - 1);
				break;
			case CommandType::CameraLookAt: {
				const double dx = cmd.vec_values[0] - camera_.position[0];
				const double dy = cmd.vec_values[1] - camera_.position[1];
				const double dz = cmd.vec_values[2] - camera_.position[2];
				const double d_tot = std::sqrt(dx * dx + dy * dy + dz * dz);
				if (d_tot > 1e-9) {
					if (params_.camera_mode == 4U) {
						params_.camera_mode = 0U;
					}
					constexpr double r2d = 180.0 / std::numbers::pi_v<double>;
					camera_.yaw = std::remainder(std::atan2(dy, dx) * r2d, 360.0);
					camera_.pitch = std::clamp(std::asin(std::clamp(dz / d_tot, -0.9999, 0.9999)) * r2d, -89.0, 89.0);
					camera_.roll = 0.0;
					std::strncpy(res.message, "Camera oriented toward target", sizeof(res.message) - 1);
				} else {
					res.success = false;
					std::strncpy(res.message, "Camera lookat rejected: target coincides with camera position", sizeof(res.message) - 1);
				}
				break;
			}
			case CommandType::CameraSnap: {
				const double m = std::max(params_.mass, 1e-4);
				if (cmd.step_count == 0) {
					const double a = params_.spin;
					const double r_h = (std::abs(a) > 1e-6) ? (m + std::sqrt(std::max(m * m - a * a, 0.0))) : (2.0 * m);
					const double r_isco = (std::abs(a) > 1e-6) ? std::max(r_h * 1.05, 6.0 * m - 4.0 * a) : (6.0 * m);
					camera_.position = {0.0, r_isco, 0.0};
					camera_.pitch = 0.0;
					camera_.yaw = 270.0;
					camera_.roll = 0.0;
					sync_camera_spherical_from_cartesian();
					camera_.orbit_distance = r_isco;
					std::strncpy(res.message, "Camera snapped to ISCO orbit", sizeof(res.message) - 1);
				} else {
					const double dist = (cmd.numeric_value > 0.0) ? cmd.numeric_value : (50.0 * m);
					camera_.position = {0.0, dist, 0.0};
					camera_.pitch = 0.0;
					camera_.yaw = 270.0;
					camera_.roll = 0.0;
					sync_camera_spherical_from_cartesian();
					camera_.orbit_distance = dist;
					std::strncpy(res.message, "Camera snapped to equatorial front view", sizeof(res.message) - 1);
				}
				break;
			}
			case CommandType::BulkBodyAction: {
				std::lock_guard<std::recursive_mutex> b_lock(nbody_system_.bodies_mutex());
				switch (cmd.step_count) {
					case 0:
						Dynamics::BulkBodyActions::invert_all_velocities(nbody_system_);
						std::strncpy(res.message, "Inverted all body orbital velocities", sizeof(res.message) - 1);
						break;
					case 1:
						Dynamics::BulkBodyActions::scatter_positions(nbody_system_);
						std::strncpy(res.message, "Scattered all body positions", sizeof(res.message) - 1);
						break;
					case 2:
						Dynamics::BulkBodyActions::snap_to_grid(nbody_system_, cmd.numeric_value > 0.0 ? cmd.numeric_value : 1.0);
						std::strncpy(res.message, "Snapped bodies to spatial grid", sizeof(res.message) - 1);
						break;
					case 3:
						Dynamics::BulkBodyActions::cull_outside_radius(nbody_system_, cmd.numeric_value > 0.0 ? cmd.numeric_value : 1000.0);
						std::strncpy(res.message, "Culled bodies outside radius", sizeof(res.message) - 1);
						break;
					case 4:
						Dynamics::BulkBodyActions::equalize_masses(nbody_system_);
						std::strncpy(res.message, "Equalized all body masses", sizeof(res.message) - 1);
						break;
					case 5:
						Dynamics::BulkBodyActions::average_masses(nbody_system_);
						std::strncpy(res.message, "Averaged all body masses", sizeof(res.message) - 1);
						break;
					case 6:
						Dynamics::BulkBodyActions::zero_all_spins(nbody_system_);
						std::strncpy(res.message, "Zeroed all body spin angular momenta", sizeof(res.message) - 1);
						break;
					case 7:
						nbody_system_.clear_bodies();
						sync_central_body_with_system();
						std::strncpy(res.message, "Cleared all bodies from catalog", sizeof(res.message) - 1);
						break;
					case 8: {
						const uint32_t remove_id = static_cast<uint32_t>(cmd.numeric_value);
						const bool removed = nbody_system_.remove_body(remove_id);
						if (removed) {
							std::snprintf(res.message, sizeof(res.message), "Removed body #%u", remove_id);
						} else {
							res.success = false;
							std::snprintf(res.message, sizeof(res.message), "Body #%u not found", remove_id);
						}
						break;
					}
					default:
						res.success = false;
						std::strncpy(res.message, "Unknown bulk body action", sizeof(res.message) - 1);
						break;
				}
				break;
			}
			case CommandType::ModifyBody: {
				std::lock_guard<std::recursive_mutex> b_lock(nbody_system_.bodies_mutex());
				if (cmd.step_count == 0) {
					uint32_t next_id = 1;
					for (const auto& b : nbody_system_.bodies()) {
						if (b.id >= next_id) next_id = b.id + 1;
					}
					const double m = std::max(cmd.numeric_value, 1e-9);
					const double r = (cmd.vec_values[3] > 0.0) ? cmd.vec_values[3] : 1.0;
					Dynamics::PostNewtonianBody new_b(
						next_id, m, r,
						{cmd.vec_values[0], cmd.vec_values[1], cmd.vec_values[2]},
						{0.0, 0.0, 0.0},
						{0.0, 0.0, 0.0}
					);
					if (cmd.text_payload[0] != '\0') {
						new_b.set_name(cmd.text_payload);
					}
					nbody_system_.add_body(new_b);
					std::snprintf(res.message, sizeof(res.message), "Added body #%u (M=%.4g, R=%.4g)", next_id, m, r);
				}
				break;
			}
			case CommandType::ResetPostProcessing:
				params_.post_contrast = 1.0;
				params_.post_saturation = 1.0;
				params_.post_lift = 0.0;
				params_.post_gamma = 1.0;
				params_.post_gain = 1.0;
				params_.post_vignette_strength = 0.0;
				params_.post_highlights = 0.0;
				params_.post_shadows = 0.0;
				std::strncpy(res.message, "Reset post-processing color grading to defaults", sizeof(res.message) - 1);
				break;
			case CommandType::Help:
				if (cmd.text_payload[0] != '\0') {
					std::snprintf(res.message, sizeof(res.message), "Help topic '%s' processed", cmd.text_payload);
				} else {
					std::snprintf(res.message, sizeof(res.message), "Help page %llu processed", static_cast<unsigned long long>(cmd.step_count));
				}
				break;
			case CommandType::TriggerExport:
				std::snprintf(res.message, sizeof(res.message), "Export triggered for: %s", cmd.text_payload[0] != '\0' ? cmd.text_payload : "all");
				Core::log_info(res.message);
				break;
			case CommandType::DiagnosticSnapshot: {
				const char* reason = cmd.text_payload[0] != '\0' ? cmd.text_payload : "diagnostic snapshot from console";
				const std::string folder = Core::Diagnostics::CrashReporter::capture_snapshot(reason);
				if (!folder.empty()) {
					std::snprintf(res.message, sizeof(res.message), "Snapshot saved to: %s", folder.c_str());
					Core::log_info(res.message);
				} else {
					res.success = false;
					std::strncpy(res.message, "Failed to capture snapshot", sizeof(res.message) - 1);
				}
				break;
			}
			case CommandType::ResetUnits:
				unit_preferences_ = Units::UnitDisplayPreferences{};
				std::strncpy(res.message, "Unit preferences reset to SI defaults", sizeof(res.message) - 1);
				break;
			case CommandType::TriggerCaptureSequence:
				pending_sequence_action_.store(cmd.numeric_value > 0.5 ? 1 : 2, std::memory_order_release);
				std::snprintf(res.message, sizeof(res.message), "Capture sequence command registered (%s)", cmd.numeric_value > 0.5 ? "start" : "stop");
				break;
			case CommandType::Shutdown:
				is_running_.store(false, std::memory_order_release);
				std::strncpy(res.message, "Shutdown initiated", sizeof(res.message) - 1);
				break;
			case CommandType::ConfigureCluster:
			case CommandType::None:
			default:
				res.success = false;
				std::strncpy(res.message, "Unknown or unsupported command", sizeof(res.message) - 1);
				break;
		}

		if (!res.success) {
			Core::log_warning(std::string("Command rejected: ") + res.message);
		}

		{
			char journal[352];
			std::snprintf(journal, sizeof(journal), "%s param=%u value=%.9g steps=%llu name='%.32s' payload='%.96s' tick=%llu -> %s (%.80s)", command_type_name(cmd.type), static_cast<unsigned>(cmd.param_type), cmd.numeric_value, static_cast<unsigned long long>(cmd.step_count), cmd.custom_param_name, cmd.text_payload, static_cast<unsigned long long>(scheduler_.current_tick()), res.success ? "ok" : "REJECTED", res.message);
			Core::Diagnostics::record_command(journal);
		}

		if (res.success && command_marks_custom_performance_preset(cmd)) {
			params_.performance_preset = CUSTOM_PERFORMANCE_PRESET;
		}

		if (res.success && cmd.type != CommandType::Status && cmd.type != CommandType::None) {
			state_version_.fetch_add(1, std::memory_order_release);
		}
	}

	[[nodiscard]] static constexpr bool command_marks_custom_performance_preset(const Command& cmd) noexcept {
		if (cmd.type == CommandType::SetResolutionScale || cmd.type == CommandType::SetRenderSteps || cmd.type == CommandType::SetVisualOverlay) {
			return true;
		}
		if (cmd.type != CommandType::SetParam) {
			return false;
		}
		switch (cmd.param_type) {
			case ParameterType::ResolutionScale:
			case ParameterType::MaxRaySteps:
			case ParameterType::IntegrationRtol:
			case ParameterType::IntegrationAtol:
			case ParameterType::IntegrationMinStep:
			case ParameterType::IntegrationMaxStep:
			case ParameterType::IntegrationStepFactor:
			case ParameterType::UseGpuCompute:
			case ParameterType::WorkDistributionMode:
			case ParameterType::ForceTextureReallocation:
			case ParameterType::RenderDistanceScale:
			case ParameterType::LodEnabled:
			case ParameterType::LodDistanceThreshold:
			case ParameterType::LodReducedSteps:
			case ParameterType::MotionQualityMode:
			case ParameterType::MotionQualityScale:
			case ParameterType::StepControllerMode:
			case ParameterType::SpaceSkippingEnabled:
			case ParameterType::SpaceSkipRadiusScale:
			case ParameterType::FarFieldStepScale:
			case ParameterType::AdaptiveTilePrepassEnabled:
			case ParameterType::BodyRenderLodPixelThreshold:
			case ParameterType::BodyRenderPointPixelThreshold:
			case ParameterType::BodyNoiseOctaves:
			case ParameterType::BodyShadowsEnabled:
			case ParameterType::BodyDiskOcclusionEnabled:
			case ParameterType::BodyAtmosphereGlobalIntensity:
			case ParameterType::BodyRenderLowPowerMode:
			case ParameterType::PrecisionMode:
			case ParameterType::AsyncPboStreamingEnabled:
			case ParameterType::AsyncPboRingDepth:
			case ParameterType::GpuBandPipelineDepth:
			case ParameterType::MultiGpuEnabled:
			case ParameterType::MultiGpuLoadBalanceSmoothing:
			case ParameterType::ReconstructionMode:
			case ParameterType::DiscontinuityBlendThreshold:
			case ParameterType::SpectralLutEnabled:
			case ParameterType::SpectralLutSize:
			case ParameterType::SkyCacheEnabled:
			case ParameterType::SkyCacheResolution:
			case ParameterType::PrepassDistanceThresholdRh:
			case ParameterType::PrepassImpactMarginRh:
			case ParameterType::BodyBvhEnabled:
			case ParameterType::BodyBvhMinBodies:
			case ParameterType::CpuAnalyticChristoffel:
			case ParameterType::SimdPipelineEnabled:
			case ParameterType::PersistentThreadPoolEnabled:
			case ParameterType::ComplexRenderMode:
			case ParameterType::ComplexNormalQuality:
			case ParameterType::ComplexMaxRaymarchSteps:
			case ParameterType::ComplexStepRelaxation:
			case ParameterType::ComplexHitEpsilon:
			case ParameterType::ComplexLodFullPixelThreshold:
			case ParameterType::ComplexLodProxyPixelThreshold:
			case ParameterType::ComplexCastShadows:
			case ParameterType::DynamicResolutionEnabled:
			case ParameterType::DynamicResolutionTargetFps:
			case ParameterType::InterlaceRenderingEnabled:
			case ParameterType::GpuPostProcessingEnabled:
			case ParameterType::Custom:
				return true;
			default:
				return false;
		}
	}

	void apply_performance_preset(uint32_t preset_index) noexcept {
		params_.performance_preset = preset_index;
		if (preset_index <= 5U) {
			const PhysicalParameters defaults{};
			set_physical_param(ParameterType::Custom, 0.0, "precision_mode");
			params_.viewport_display.pixel_filter = defaults.viewport_display.pixel_filter;
			params_.visual_overlays_flags &= ~(Render::RenderFlags::USE_SCALAR_PIPELINE | Render::RenderFlags::USE_PER_FRAME_THREADS | Render::RenderFlags::FORCE_TEXTURE_REALLOCATION);
			params_.visual_overlays_flags |= Render::RenderFlags::USE_TILED_DISTRIBUTION;
			params_.work_distribution_mode = 1U;
			params_.force_texture_reallocation = defaults.force_texture_reallocation;
			params_.async_pbo_streaming_enabled = defaults.async_pbo_streaming_enabled;
			params_.async_pbo_ring_depth = defaults.async_pbo_ring_depth;
			params_.gpu_band_pipeline_depth = defaults.gpu_band_pipeline_depth;
			if (defaults.async_pbo_streaming_enabled) {
				params_.visual_overlays_flags |= Render::RenderFlags::ASYNC_PBO_STREAMING;
			} else {
				params_.visual_overlays_flags &= ~Render::RenderFlags::ASYNC_PBO_STREAMING;
			}
			params_.render_distance_scale = defaults.render_distance_scale;
			params_.lod_enabled = defaults.lod_enabled;
			params_.lod_distance_scale = defaults.lod_distance_scale;
			params_.lod_reduced_ray_steps = defaults.lod_reduced_ray_steps;
			params_.space_skipping_enabled = defaults.space_skipping_enabled;
			params_.space_skip_radius_scale = defaults.space_skip_radius_scale;
			params_.pole_guard_precision_scale = defaults.pole_guard_precision_scale;
			params_.far_field_step_scale = defaults.far_field_step_scale;
			params_.dynamic_resolution_enabled = defaults.dynamic_resolution_enabled;
			params_.dynamic_resolution_target_fps = defaults.dynamic_resolution_target_fps;
			params_.adaptive_tile_prepass_enabled = defaults.adaptive_tile_prepass_enabled;
			params_.interlace_rendering_enabled = defaults.interlace_rendering_enabled;
			params_.reconstruction_mode = defaults.reconstruction_mode;
			params_.discontinuity_blend_threshold = defaults.discontinuity_blend_threshold;
			params_.spectral_lut_enabled = defaults.spectral_lut_enabled;
			params_.spectral_lut_size = defaults.spectral_lut_size;
			params_.use_gpu_compute = defaults.use_gpu_compute;
			params_.motion_quality_mode = defaults.motion_quality_mode;
			params_.motion_quality_scale = defaults.motion_quality_scale;
			params_.motion_target_fps = defaults.motion_target_fps;
			params_.motion_min_scale = defaults.motion_min_scale;
			params_.motion_max_scale = defaults.motion_max_scale;
			params_.motion_stability_smoothing = defaults.motion_stability_smoothing;
			params_.motion_step_budget_scale = defaults.motion_step_budget_scale;
			params_.motion_settle_delay_ms = defaults.motion_settle_delay_ms;
			params_.motion_recovery_rate = defaults.motion_recovery_rate;
			params_.motion_prefer_checkerboard = defaults.motion_prefer_checkerboard;
			params_.camera_motion_live_refresh = defaults.camera_motion_live_refresh;
			params_.step_controller_mode = defaults.step_controller_mode;
		}
		switch (preset_index) {
			case 0:
				params_.resolution_scale = 0.25;
				params_.max_ray_steps = 768;
				params_.integration_rtol = 1e-6;
				params_.integration_atol = 1e-10;
				params_.body_render_lod_pixel_threshold = 24;
				params_.body_render_point_pixel_threshold = 6;
				params_.body_noise_octaves = 1;
				params_.body_shadows_enabled = false;
				params_.body_disk_occlusion_enabled = false;
				params_.body_atmosphere_global_intensity = 0.0;
				params_.body_render_low_power_mode = true;
				break;
			case 1:
				params_.resolution_scale = 0.5;
				params_.max_ray_steps = 2048;
				params_.integration_rtol = 1e-8;
				params_.integration_atol = 1e-12;
				params_.body_render_lod_pixel_threshold = 16;
				params_.body_render_point_pixel_threshold = 4;
				params_.body_noise_octaves = 2;
				params_.body_shadows_enabled = false;
				params_.body_disk_occlusion_enabled = false;
				params_.body_atmosphere_global_intensity = 0.5;
				params_.body_render_low_power_mode = false;
				break;
			case 2:
				params_.resolution_scale = 1.00;
				params_.max_ray_steps = 6144;
				params_.integration_rtol = 1e-9;
				params_.integration_atol = 1e-13;
				params_.body_render_lod_pixel_threshold = 10;
				params_.body_render_point_pixel_threshold = 2;
				params_.body_noise_octaves = 4;
				params_.body_shadows_enabled = false;
				params_.body_disk_occlusion_enabled = false;
				params_.body_atmosphere_global_intensity = 1.0;
				params_.body_render_low_power_mode = false;
				break;
			case 3:
				params_.resolution_scale = 1.25;
				params_.max_ray_steps = 10240;
				params_.integration_rtol = 1e-10;
				params_.integration_atol = 1e-14;
				params_.body_render_lod_pixel_threshold = 6;
				params_.body_render_point_pixel_threshold = 1;
				params_.body_noise_octaves = 5;
				params_.body_shadows_enabled = true;
				params_.body_disk_occlusion_enabled = true;
				params_.body_atmosphere_global_intensity = 1.0;
				params_.body_render_low_power_mode = false;
				break;
			case 4:
				params_.resolution_scale = 1.50;
				params_.max_ray_steps = 16384;
				params_.integration_rtol = 1e-12;
				params_.integration_atol = 1e-15;
				params_.body_render_lod_pixel_threshold = 4;
				params_.body_render_point_pixel_threshold = 1;
				params_.body_noise_octaves = 6;
				params_.body_shadows_enabled = true;
				params_.body_disk_occlusion_enabled = true;
				params_.body_atmosphere_global_intensity = 1.25;
				params_.body_render_low_power_mode = false;
				break;
			case 5:
				params_.resolution_scale = 2.00;
				params_.max_ray_steps = 24576;
				params_.integration_rtol = 1e-14;
				params_.integration_atol = 1e-17;
				params_.body_render_lod_pixel_threshold = 4;
				params_.body_render_point_pixel_threshold = 1;
				params_.body_noise_octaves = 6;
				params_.body_shadows_enabled = true;
				params_.body_disk_occlusion_enabled = true;
				params_.body_atmosphere_global_intensity = 1.5;
				params_.body_render_low_power_mode = false;
				break;
			case 7:
				if (auto_tuner_.has_saved_preset()) {
					apply_performance_profile(auto_tuner_.saved_preset());
					params_.performance_preset = AUTO_TUNED_PERFORMANCE_PRESET;
				}
				return;
			default:
				return;
		}
		static constexpr std::array<uint32_t, 6> kPresetLightingDetail{0, 1, 2, 2, 2, 2};
		static constexpr std::array<uint32_t, 6> kPresetShadowCasters{4, 8, 16, 32, 64, 128};
		static constexpr std::array<uint32_t, 6> kPresetEmissionSources{1, 2, 4, 8, 16, 32};
		params_.body_lighting_detail = kPresetLightingDetail[preset_index];
		params_.body_shadow_caster_limit = kPresetShadowCasters[preset_index];
		params_.body_emission_source_limit = kPresetEmissionSources[preset_index];
	}

public:
	void load_scenario_file(const char* filepath, CommandResult& res, bool is_session_restore = false) noexcept {
		const auto resolved_path = IO::ScenarioLocator::resolve_file(filepath);
		std::ifstream file;
		if (resolved_path.has_value()) {
			file.open(*resolved_path);
		}
		if (!file.is_open()) {
			res.success = false;
			std::strncpy(res.message, "Failed to open scenario file", sizeof(res.message) - 1);
			Core::log_error(std::string("Failed to open scenario file: ") + filepath);
			Core::Diagnostics::set_environment("scenario.last.failure", std::string("cannot open ") + filepath);
			return;
		}
		std::stringstream buffer;
		buffer << file.rdbuf();
		const std::string content = buffer.str();
		const auto scenario_opt = IO::ScenarioSerializer::from_yaml(content);
		if (!scenario_opt.has_value()) {
			res.success = false;
			std::strncpy(res.message, "Failed to parse scenario YAML", sizeof(res.message) - 1);
			Core::log_error(std::string("Failed to parse scenario YAML: ") + filepath);
			Core::Diagnostics::set_environment("scenario.last.failure", std::string("cannot parse ") + filepath);
			return;
		}

		const auto& s = *scenario_opt;
		if (!is_session_restore) {
			const auto val_res = IO::ScenarioSerializer::validate(s);
			if (!val_res.is_valid) {
				res.success = false;
				std::strncpy(res.message, val_res.error_message.c_str(), sizeof(res.message) - 1);
				Core::log_warning(std::string("Scenario validation failed: ") + val_res.error_message);
				Core::Diagnostics::set_environment("scenario.last.failure", std::string("validation failed for ") + filepath + ": " + val_res.error_message);
				return;
			}
			active_scenario_name_ = s.scenario_name;
			active_scenario_path_ = resolved_path->generic_string();
		}
		active_metric_name_ = s.metric_type;
		params_.mass = s.central_mass;
		params_.spin = s.central_spin;
		params_.charge = s.central_charge;
		params_.cosmological_lambda = s.cosmological_lambda;
		params_.wormhole_throat = s.wormhole_throat;
		params_.warp_velocity = s.warp_velocity;
		active_integrator_name_ = s.integrator.scheme;

		if (std::abs(s.speed_of_light - 1.0) < 1e-6 && std::abs(s.gravitational_constant - 1.0) < 1e-6) {
			constants_engine_.apply_preset(Core::ConstantsPreset::Geometrized);
		} else if (std::abs(s.speed_of_light - Core::SIReferenceConstants::SPEED_OF_LIGHT) < 1.0) {
			constants_engine_.apply_preset(Core::ConstantsPreset::SI);
		} else {
			constants_engine_.set_speed_of_light(s.speed_of_light);
			constants_engine_.set_gravitational_constant(s.gravitational_constant);
		}
		const Units::MassUnit scenario_m_unit = Units::parse_mass_unit(s.units.mass_unit, Units::MassUnit::SolarMasses);
		if (s.central_mass > 0.0) {
			const double ref_kg = Units::convert_mass_to_kg(s.central_mass, scenario_m_unit);
			constants_engine_.set_reference_mass(ref_kg);
		} else {
			constants_engine_.set_reference_mass(Core::SIReferenceConstants::SOLAR_MASS);
		}
		sync_nbody_constants_with_engine();
		interaction_config_.electromagnetic.vacuum_permittivity = constants_engine_.sim_vacuum_permittivity();
		interaction_config_.electromagnetic.vacuum_permeability = constants_engine_.sim_vacuum_permeability();

		params_.warp_bubble_radius = s.warp_bubble_radius;
		params_.warp_wall_sharpness = s.warp_wall_sharpness;
		params_.wormhole_tidal_potential = s.wormhole_tidal_potential;
		params_.teves_critical_acceleration = s.teves_critical_acceleration;
		params_.quantum_gamma0 = s.quantum_gamma0;
		params_.quantum_alpha_loop = s.quantum_alpha_loop;
		params_.quantum_chi_anom = s.quantum_chi_anom;
		params_.quantum_l_planck = s.quantum_l_planck;
		params_.pole_guard_precision_scale = s.pole_guard_precision_scale;
		params_.far_field_step_scale = s.far_field_step_scale;

		scheduler_.reset();

		if (s.time.warp_factor > 0.0) {
			scheduler_.set_warp_factor(s.time.warp_factor);
		}
		if (s.time.tick_rate_hz >= 10.0 && s.time.tick_rate_hz <= 1000.0) {
			scheduler_.set_tick_rate(s.time.tick_rate_hz);
		}
		if (s.time.is_paused) {
			scheduler_.pause();
		} else {
			scheduler_.resume();
		}

		if (s.has_skybox) {
			params_.sky.enabled = s.skybox.enabled;
			params_.sky.stars_enabled = s.skybox.stars_enabled;
			params_.sky.star_density = s.skybox.star_density;
			params_.sky.star_brightness = s.skybox.star_brightness;
			params_.sky.nebula_enabled = s.skybox.nebulae_enabled;
			params_.sky.nebula_intensity = s.skybox.nebula_intensity;
			params_.sky.galaxies_enabled = s.skybox.galaxies_enabled;
			params_.sky.galaxy_density = s.skybox.galaxy_density;
			params_.sky.galaxy_brightness = s.skybox.galaxy_brightness;
			params_.sky.clusters_enabled = s.skybox.clusters_enabled;
			params_.sky.cluster_density = s.skybox.cluster_density;
			params_.sky.cluster_brightness = s.skybox.cluster_brightness;
			params_.sky.dust_enabled = s.skybox.dust_enabled;
			params_.sky.dust_density = s.skybox.dust_density;
			params_.sky.dust_intensity = s.skybox.dust_intensity;
			params_.sky.grid_enabled = s.skybox.grid_enabled;
			params_.sky.grid_opacity = s.skybox.grid_opacity;
			params_.sky.grid_line_width = s.skybox.grid_line_width;
			params_.sky.grid_cell_fill_mode = s.skybox.grid_cell_fill_mode;
			params_.sky.grid_cell_opacity = s.skybox.grid_cell_opacity;
			params_.sky.grid_cell_color_count = s.skybox.grid_cell_color_count;
			for (size_t c = 0; c < s.skybox.grid_cell_color_count && c < Render::ProceduralSkySettings::kMaxGridCellColors; ++c) {
				params_.sky.grid_cell_colors[c] = s.skybox.grid_cell_colors[c];
			}
			params_.sky.background_color = s.skybox.background_color;
			params_.sky_background_source = s.skybox.background_source;
			params_.sky_panorama_id = s.skybox.panorama_id;
			params_.sky.orientation_yaw_deg = s.skybox.orientation_yaw_deg;
			params_.sky.orientation_pitch_deg = s.skybox.orientation_pitch_deg;
			params_.sky.orientation_roll_deg = s.skybox.orientation_roll_deg;
			if (s.skybox.seed != 0U) {
				params_.sky.seed = s.skybox.seed;
			}
			params_.sync_sky_fields();
		} else {
			params_.sky = Render::ProceduralSkySettings{};
			params_.sky_background_source = 0;
			params_.sky_panorama_id = 0;
			params_.sky_panorama_quality = 0;
			params_.sync_sky_fields();
		}

		if (s.has_primary_disk) {
			params_.primary_disk.enabled = s.primary_disk.enabled;
			params_.primary_disk.inner_radius_scale = s.primary_disk.inner_radius_scale;
			params_.primary_disk.outer_radius_mass_units = s.primary_disk.outer_radius_mass_units;
			params_.primary_disk.peak_temperature_k = s.primary_disk.peak_temperature_k;
			params_.disk_temperature_scale_k = static_cast<double>(s.primary_disk.peak_temperature_k);
			params_.primary_disk.floor_temperature_k = s.primary_disk.floor_temperature_k;
			params_.disk_temperature_floor_k = static_cast<double>(s.primary_disk.floor_temperature_k);
			params_.primary_disk.brightness = s.primary_disk.brightness;
			params_.primary_disk.opacity_scale = s.primary_disk.opacity_scale;
			params_.primary_disk.extra_beaming_exponent = s.primary_disk.doppler_beaming_exponent;
			params_.disk_doppler_beaming_exponent = static_cast<double>(s.primary_disk.doppler_beaming_exponent);
			params_.primary_disk.color_saturation = s.primary_disk.color_saturation;
			params_.disk_color_saturation = static_cast<double>(s.primary_disk.color_saturation);
			params_.primary_disk.edge_softness = s.primary_disk.edge_softness;
			params_.primary_disk.temperature_exponent = s.primary_disk.temperature_exponent;
			params_.primary_disk.zero_torque_strength = s.primary_disk.zero_torque_strength;
			params_.primary_disk.tint_strength = s.primary_disk.tint_strength;
			params_.primary_disk.tint = s.primary_disk.tint;
			params_.primary_disk.rotation_speed_scale = s.primary_disk.rotation_speed_scale;
			params_.primary_disk.ring_amplitude = s.primary_disk.ring_amplitude;
			params_.primary_disk.ring_frequency = s.primary_disk.ring_frequency;
			params_.primary_disk.ring_sharpness = s.primary_disk.ring_sharpness;
			params_.primary_disk.spiral_arm_count = s.primary_disk.spiral_arm_count;
			params_.primary_disk.spiral_amplitude = s.primary_disk.spiral_amplitude;
			params_.primary_disk.spiral_pitch = s.primary_disk.spiral_pitch;
			params_.primary_disk.turbulence_amplitude = s.primary_disk.turbulence_amplitude;
			params_.primary_disk.turbulence_scale = s.primary_disk.turbulence_scale;
			params_.primary_disk.turbulence_octaves = s.primary_disk.turbulence_octaves;
			params_.primary_disk.radial_stretch = s.primary_disk.radial_stretch;
			params_.primary_disk.grain_amplitude = s.primary_disk.grain_amplitude;
			params_.primary_disk.grain_scale = s.primary_disk.grain_scale;
			params_.primary_disk.noise_seed = s.primary_disk.noise_seed;
			params_.hydro_disk.model = static_cast<Render::HydroDiskModel>(s.primary_disk.hydro_model);
			params_.hydro_disk.accretion_rate_scale = s.primary_disk.accretion_rate_scale;
			params_.hydro_disk.torus_inner_radius = s.primary_disk.torus_inner_radius;
			params_.hydro_disk.torus_center_radius = s.primary_disk.torus_center_radius;
			params_.hydro_disk.adiabatic_index = s.primary_disk.adiabatic_index;
			params_.hydro_disk.optical_depth_scale = s.primary_disk.optical_depth_scale;
			params_.hydro_disk.sampling_density = s.primary_disk.hydro_sampling_density;
		} else {
			params_.primary_disk = Render::AccretionDiskSettings{};
			params_.hydro_disk = Render::HydroDiskSettings{};
			params_.disk_doppler_beaming_exponent = 0.0;
			params_.disk_color_saturation = 1.0;
		}

		if (s.has_primary_jet) {
			params_.jet.enabled = s.primary_jet.enabled;
			params_.jet.geometry = static_cast<Render::JetFieldGeometry>(s.primary_jet.geometry);
			params_.jet.field_line_index = s.primary_jet.field_line_index;
			params_.jet.angular_velocity_law = static_cast<Render::JetAngularVelocityLaw>(s.primary_jet.angular_velocity_law);
			params_.jet.angular_velocity_fraction = s.primary_jet.angular_velocity_fraction;
			params_.jet.angular_velocity_variation = s.primary_jet.angular_velocity_variation;
			params_.jet.fixed_angular_velocity = s.primary_jet.fixed_angular_velocity;
			params_.jet.toroidal_field_scale = s.primary_jet.toroidal_field_scale;
			params_.jet.rotation_coupling = s.primary_jet.rotation_coupling;
			params_.jet.magnetization = s.primary_jet.magnetization;
			params_.jet.magnetization_index = s.primary_jet.magnetization_index;
			params_.jet.inner_radius_scale = s.primary_jet.inner_radius_scale;
			params_.jet.footpoint_edge_deg = s.primary_jet.footpoint_edge_deg;
			params_.jet.footpoint_softness_deg = s.primary_jet.footpoint_softness_deg;
			params_.jet.outer_radius_mass_units = s.primary_jet.outer_radius_mass_units;
			params_.jet.lorentz_factor_inner = s.primary_jet.lorentz_factor_inner;
			params_.jet.lorentz_factor_max = s.primary_jet.lorentz_factor_max;
			params_.jet.acceleration_radius_mass_units = s.primary_jet.acceleration_radius_mass_units;
			params_.jet.acceleration_index = s.primary_jet.acceleration_index;
			params_.jet.doppler_beaming_enabled = s.primary_jet.doppler_beaming_enabled;
			params_.jet.gravitational_redshift_enabled = s.primary_jet.gravitational_redshift_enabled;
			params_.jet.emission_model = static_cast<Render::JetEmissionModel>(s.primary_jet.emission_model);
			params_.jet.power_law_index = s.primary_jet.power_law_index;
			params_.jet.minimum_lorentz_factor = s.primary_jet.minimum_lorentz_factor;
			params_.jet.non_thermal_fraction = s.primary_jet.non_thermal_fraction;
			params_.jet.electron_temperature_k = s.primary_jet.electron_temperature_k;
			params_.jet.temperature_index = s.primary_jet.temperature_index;
			params_.jet.observing_frequency_hz = s.primary_jet.observing_frequency_hz;
			params_.jet.absorption_scale = s.primary_jet.absorption_scale;
			params_.jet.faraday_scale = s.primary_jet.faraday_scale;
			params_.jet.display_mode = static_cast<Render::JetDisplayMode>(s.primary_jet.display_mode);
			params_.jet.auto_normalization = s.primary_jet.auto_normalization;
			params_.jet.reference_brightness_temperature_k = s.primary_jet.reference_brightness_temperature_k;
			params_.jet.horizon_field_tesla = s.primary_jet.horizon_field_tesla;
			params_.jet.brightness = s.primary_jet.brightness;
			params_.jet.tint = s.primary_jet.tint;
			params_.jet.polarization_coherence = s.primary_jet.polarization_coherence;
			params_.jet.sampling_density = s.primary_jet.sampling_density;
			params_.jet.max_samples = s.primary_jet.max_samples;
			params_.jet.use_engine_length_scale = s.primary_jet.use_engine_length_scale;
			params_.jet.meters_per_length_unit = s.primary_jet.meters_per_length_unit;
		} else {
			params_.jet = Render::JetSettings{};
		}

		if (s.has_lighting) {
			params_.light_source_mode = s.lighting.source_mode;
			params_.light_attenuation_mode = s.lighting.attenuation_mode;
			params_.light_source_body_id = s.lighting.source_body_id;
			params_.body_emission_lighting_enabled = s.lighting.body_emission_lighting_enabled;
			params_.body_lighting_detail = s.lighting.body_lighting_detail;
			params_.body_shadow_caster_limit = s.lighting.body_shadow_caster_limit;
			params_.body_emission_source_limit = s.lighting.body_emission_source_limit;
			params_.light_intensity = s.lighting.intensity;
			params_.light_color_r = static_cast<double>(s.lighting.color[0]);
			params_.light_color_g = static_cast<double>(s.lighting.color[1]);
			params_.light_color_b = static_cast<double>(s.lighting.color[2]);
			params_.light_ambient = s.lighting.ambient;
			params_.light_terminator_softness = s.lighting.terminator_softness;
			params_.light_specular_scale = s.lighting.specular_scale;
			params_.light_direction_azimuth_deg = s.lighting.direction_azimuth_deg;
			params_.light_direction_elevation_deg = s.lighting.direction_elevation_deg;
			params_.light_position_x = s.lighting.position[0];
			params_.light_position_y = s.lighting.position[1];
			params_.light_position_z = s.lighting.position[2];
			params_.light_reference_distance = s.lighting.reference_distance;
			params_.body_emission_lighting_gain = s.lighting.body_emission_lighting_gain;
			params_.body_emission_lighting_reference_distance = s.lighting.body_emission_lighting_reference_distance;
			params_.body_atmosphere_global_intensity = s.lighting.body_atmosphere_global_intensity;
			params_.body_shadows_enabled = s.lighting.body_shadows_enabled;
			params_.body_disk_occlusion_enabled = s.lighting.body_disk_occlusion_enabled;
			params_.bodies_only_render_mode = s.lighting.bodies_only_render_mode;
		} else {
			const PhysicalParameters default_lighting{};
			params_.light_source_mode = default_lighting.light_source_mode;
			params_.light_attenuation_mode = default_lighting.light_attenuation_mode;
			params_.light_source_body_id = default_lighting.light_source_body_id;
			params_.body_emission_lighting_enabled = default_lighting.body_emission_lighting_enabled;
			params_.light_intensity = default_lighting.light_intensity;
			params_.light_color_r = default_lighting.light_color_r;
			params_.light_color_g = default_lighting.light_color_g;
			params_.light_color_b = default_lighting.light_color_b;
			params_.light_ambient = default_lighting.light_ambient;
			params_.light_terminator_softness = default_lighting.light_terminator_softness;
			params_.light_specular_scale = default_lighting.light_specular_scale;
			params_.light_direction_azimuth_deg = default_lighting.light_direction_azimuth_deg;
			params_.light_direction_elevation_deg = default_lighting.light_direction_elevation_deg;
			params_.light_position_x = default_lighting.light_position_x;
			params_.light_position_y = default_lighting.light_position_y;
			params_.light_position_z = default_lighting.light_position_z;
			params_.light_reference_distance = default_lighting.light_reference_distance;
			params_.body_emission_lighting_gain = default_lighting.body_emission_lighting_gain;
			params_.body_emission_lighting_reference_distance = default_lighting.body_emission_lighting_reference_distance;
			params_.body_atmosphere_global_intensity = default_lighting.body_atmosphere_global_intensity;
			params_.body_shadows_enabled = default_lighting.body_shadows_enabled;
			params_.body_disk_occlusion_enabled = default_lighting.body_disk_occlusion_enabled;
			params_.bodies_only_render_mode = default_lighting.bodies_only_render_mode;
		}

		if (s.has_dark_matter) {
			params_.dark_matter.enabled = s.dark_matter.enabled;
			params_.dark_matter.lensing_enabled = s.dark_matter.lensing_enabled;
			params_.dark_matter.visualization_enabled = s.dark_matter.visualization_enabled;
			params_.dark_matter.affects_bodies = s.dark_matter.affects_bodies;
			params_.dark_matter.lensing_strength = s.dark_matter.lensing_strength;
			params_.dark_matter.visualization_mode = s.dark_matter.visualization_mode;
			params_.dark_matter.visual_intensity = s.dark_matter.visual_intensity;
			params_.dark_matter.step_fraction = s.dark_matter.step_fraction;
			params_.dark_matter.clear();
			for (const auto& hc : s.dark_matter.halos) {
				DarkMatter::DarkMatterHaloSettings halo{};
				halo.enabled = hc.enabled;
				std::snprintf(halo.name.data(), halo.name.size(), "%s", hc.name.c_str());
				halo.profile = static_cast<DarkMatter::DarkMatterProfileType>(hc.profile);
				halo.mass = hc.mass;
				halo.scale_radius = hc.scale_radius;
				halo.concentration = hc.concentration;
				halo.shape = hc.shape;
				halo.softening = hc.softening;
				halo.truncation_radius = hc.truncation_radius;
				halo.anchor_body_id = hc.anchor_body_id;
				halo.position = hc.position;
				halo.velocity = hc.velocity;
				halo.axis_ratio_y = hc.axis_ratio_y;
				halo.axis_ratio_z = hc.axis_ratio_z;
				halo.yaw_deg = hc.yaw_deg;
				halo.pitch_deg = hc.pitch_deg;
				halo.roll_deg = hc.roll_deg;
				halo.lensing_enabled = hc.lensing_enabled;
				halo.affects_bodies = hc.affects_bodies;
				halo.visualize = hc.visualize;
				halo.lens_scale = hc.lens_scale;
				halo.visual_gain = hc.visual_gain;
				halo.tint = hc.tint;
				halo.orbit.enabled = hc.orbit_enabled;
				halo.orbit.radius = hc.orbit_radius;
				halo.orbit.eccentricity = hc.orbit_eccentricity;
				halo.orbit.inclination_deg = hc.orbit_inclination_deg;
				halo.orbit.node_deg = hc.orbit_node_deg;
				halo.orbit.periapsis_deg = hc.orbit_periapsis_deg;
				halo.orbit.phase_deg = hc.orbit_phase_deg;
				halo.orbit.angular_speed = hc.orbit_angular_speed;
				if (params_.dark_matter.add_halo(halo) < 0) break;
			}
			params_.dark_matter.sanitize();
		} else {
			params_.dark_matter = DarkMatter::DarkMatterFieldSettings{};
		}

		if (s.has_cosmology) {
			params_.cosmology.ltb.hubble0 = s.cosmology.ltb_hubble0;
			params_.cosmology.ltb.void_radius = s.cosmology.ltb_void_radius;
			params_.cosmology.ltb.void_width = s.cosmology.ltb_void_width;
			params_.cosmology.ltb.omega_inner = s.cosmology.ltb_omega_inner;
			params_.cosmology.ltb.omega_outer = s.cosmology.ltb_omega_outer;
			params_.cosmology.dark_energy.omega_matter = s.cosmology.de_omega_matter;
			params_.cosmology.dark_energy.omega_radiation = s.cosmology.de_omega_radiation;
			params_.cosmology.dark_energy.potential = static_cast<Cosmology::QuintessencePotential>(s.cosmology.de_potential);
			params_.cosmology.dark_energy.potential_slope = s.cosmology.de_potential_slope;
			params_.cosmology.dark_energy.potential_scale = s.cosmology.de_potential_scale;
			params_.cosmology.dark_energy.initial_field = s.cosmology.de_initial_field;
			params_.cosmology.dark_energy.chaplygin_stiffness = s.cosmology.de_chaplygin_stiffness;
			params_.cosmology.dark_energy.chaplygin_exponent = s.cosmology.de_chaplygin_exponent;
			params_.cosmology.evaporation.enabled = s.cosmology.evap_enabled;
			params_.cosmology.evaporation.spectrum = static_cast<Semiclassical::EmissionSpectrum>(s.cosmology.evap_spectrum);
			params_.cosmology.evaporation.custom_degrees_of_freedom = s.cosmology.evap_custom_dof;
			params_.cosmology.evaporation.model = static_cast<Semiclassical::StressTensorModel>(s.cosmology.evap_model);
			params_.cosmology.evaporation.greybody_factor = s.cosmology.evap_greybody_factor;
			params_.cosmology.evaporation.time_acceleration = s.cosmology.evap_time_acceleration;
			params_.cosmology.evaporation.spin_down_ratio = s.cosmology.evap_spin_down_ratio;
			params_.cosmology.evaporation.minimum_mass_kg = s.cosmology.evap_minimum_mass_kg;
			params_.cosmology.evaporation.detector_gap_ev = s.cosmology.evap_detector_gap_ev;
			params_.cosmology.evaporation.detector_coupling = s.cosmology.evap_detector_coupling;
			params_.cosmology.sanitize();
		} else {
			params_.cosmology = Cosmology::CosmologySettings{};
		}
		cosmology_cache_.valid = false;

		if (!s.units.distance_unit.empty()) unit_preferences_.distance = Units::parse_distance_unit(s.units.distance_unit, unit_preferences_.distance);
		if (!s.units.mass_unit.empty()) unit_preferences_.mass = Units::parse_mass_unit(s.units.mass_unit, unit_preferences_.mass);
		if (!s.units.velocity_unit.empty()) unit_preferences_.velocity = Units::parse_velocity_unit(s.units.velocity_unit, unit_preferences_.velocity);
		if (!s.units.time_unit.empty()) unit_preferences_.time = Units::parse_time_unit(s.units.time_unit, unit_preferences_.time);
		if (!s.units.energy_unit.empty()) unit_preferences_.energy = Units::parse_energy_unit(s.units.energy_unit, unit_preferences_.energy);
		if (!s.units.temperature_unit.empty()) unit_preferences_.temperature = Units::parse_temperature_unit(s.units.temperature_unit, unit_preferences_.temperature);
		if (!s.units.charge_unit.empty()) unit_preferences_.charge = Units::parse_charge_unit(s.units.charge_unit, unit_preferences_.charge);
		if (!s.units.angle_unit.empty()) unit_preferences_.angle = Units::parse_angle_unit(s.units.angle_unit, unit_preferences_.angle);

		interaction_config_.electromagnetic.electricity_enabled = s.interactions.electricity_enabled;
		interaction_config_.electromagnetic.magnetism_enabled = s.interactions.magnetism_enabled;
		interaction_config_.electromagnetic.vacuum_permittivity = s.interactions.vacuum_permittivity;
		interaction_config_.electromagnetic.vacuum_permeability = s.interactions.vacuum_permeability;
		interaction_config_.collisions.enabled = s.interactions.collisions_enabled;
		interaction_config_.collisions.response_model = static_cast<Dynamics::CollisionResponseModel>(s.interactions.collision_response_model);
		interaction_config_.collisions.consider_rotation = s.interactions.collision_consider_rotation;
		interaction_config_.collisions.consider_friction = s.interactions.collision_consider_friction;
		interaction_config_.collisions.restitution_multiplier = s.interactions.collision_restitution_multiplier;
		interaction_config_.collisions.contact_stiffness_scale = s.interactions.collision_stiffness_scale;
		interaction_config_.collisions.position_correction_factor = s.interactions.collision_position_correction_factor;
		interaction_config_.thermodynamics.enabled = s.interactions.thermodynamics_enabled;
		interaction_config_.thermodynamics.ambient_temperature_kelvin = s.interactions.ambient_temperature_kelvin;
		interaction_config_.thermodynamics.radiative_coupling_scale = s.interactions.radiative_coupling_scale;
		interaction_config_.fragmentation.enabled = s.interactions.fragmentation_enabled;
		interaction_config_.fragmentation.enable_tidal_stress = s.interactions.fragmentation_tidal_stress_enabled;
		interaction_config_.fragmentation.minimum_fragment_mass = s.interactions.minimum_fragment_mass;
		interaction_config_.fragmentation.max_fragments_per_event = s.interactions.max_fragments_per_event;
		interaction_config_.fragmentation.collision_energy_to_integrity_loss = s.interactions.collision_energy_to_integrity_loss;
		interaction_config_.fragmentation.tidal_stress_to_integrity_loss = s.interactions.tidal_stress_to_integrity_loss;
		interaction_config_.annihilation.enabled = s.interactions.annihilation_enabled;
		interaction_config_.annihilation.contact_distance_scale = s.interactions.annihilation_contact_scale;
		interaction_config_.annihilation.require_opposite_charge = s.interactions.annihilation_require_opposite_charge;

		std::lock_guard<std::recursive_mutex> bodies_lock(nbody_system_.bodies_mutex());
		nbody_system_.clear_bodies();
		surface_layers_.clear();
		body_emissions_.clear();
		extended_physics_.clear();
		color_palettes_.clear();
		complex_bodies_.clear();
		complex_modifiers_.clear();

		std::vector<std::array<double, 3>> resolved_positions(s.bodies.size());
		std::vector<std::array<double, 3>> resolved_velocities(s.bodies.size());
		std::vector<uint8_t> body_resolved(s.bodies.size(), 0U);
		for (size_t i = 0; i < s.bodies.size(); ++i) {
			resolved_positions[i] = {s.bodies[i].initial_position[1], s.bodies[i].initial_position[2], s.bodies[i].initial_position[3]};
			resolved_velocities[i] = {s.bodies[i].initial_velocity[1], s.bodies[i].initial_velocity[2], s.bodies[i].initial_velocity[3]};
			if (!s.bodies[i].has_orbit || s.bodies[i].semi_major_axis <= 0.0) {
				body_resolved[i] = 1U;
			}
		}

		for (size_t pass = 0; pass <= s.bodies.size(); ++pass) {
			bool any_resolved = false;
			for (size_t i = 0; i < s.bodies.size(); ++i) {
				if (body_resolved[i] != 0U) continue;
				const auto& b = s.bodies[i];
				int parent_index = -1;
				if (!b.parent_name.empty()) {
					for (size_t j = 0; j < s.bodies.size(); ++j) {
						if (j != i && s.bodies[j].name == b.parent_name) {
							parent_index = static_cast<int>(j);
							break;
						}
					}
				} else if (b.parent_id >= 0) {
					for (size_t j = 0; j < s.bodies.size(); ++j) {
						if (j != i && static_cast<int32_t>(s.bodies[j].body_id) == b.parent_id) {
							parent_index = static_cast<int>(j);
							break;
						}
					}
				}
				if (parent_index >= 0 && body_resolved[static_cast<size_t>(parent_index)] == 0U && pass < s.bodies.size()) {
					continue;
				}

				std::array<double, 3> parent_p{0.0, 0.0, 0.0};
				std::array<double, 3> parent_v{0.0, 0.0, 0.0};
				double parent_m = std::max(params_.mass, 1e-12);
				if (parent_index >= 0) {
					const size_t pi = static_cast<size_t>(parent_index);
					parent_p = resolved_positions[pi];
					parent_v = resolved_velocities[pi];
					parent_m = s.bodies[pi].mass;
				}

				const double a_sim = b.semi_major_axis;
				const double e = std::clamp(b.eccentricity, 0.0, 0.999);
				const double inc_rad = b.inclination_deg * (std::numbers::pi_v<double> / 180.0);
				const double node_rad = b.longitude_node_deg * (std::numbers::pi_v<double> / 180.0);
				const double peri_rad = b.argument_periapsis_deg * (std::numbers::pi_v<double> / 180.0);
				const double nu_rad = b.true_anomaly_deg * (std::numbers::pi_v<double> / 180.0);

				const double r_orb = a_sim * (1.0 - e * e) / std::max(1.0 + e * std::cos(nu_rad), 1e-6);
				const double mu = constants_engine_.sim_gravitational_constant() * (parent_m + b.mass);
				const double h_orb = std::sqrt(std::max(mu * a_sim * (1.0 - e * e), 1e-18));

				const double cos_o = std::cos(node_rad);
				const double sin_o = std::sin(node_rad);
				const double cos_i = std::cos(inc_rad);
				const double sin_i = std::sin(inc_rad);
				const double cos_w = std::cos(peri_rad);
				const double sin_w = std::sin(peri_rad);

				const std::array<double, 3> P_hat{
					cos_o * cos_w - sin_o * sin_w * cos_i,
					sin_o * cos_w + cos_o * sin_w * cos_i,
					sin_w * sin_i
				};
				const std::array<double, 3> Q_hat{
					-cos_o * sin_w - sin_o * cos_w * cos_i,
					-sin_o * sin_w + cos_o * cos_w * cos_i,
					cos_w * sin_i
				};

				const double cos_nu = std::cos(nu_rad);
				const double sin_nu = std::sin(nu_rad);

				const std::array<double, 3> r_rel{
					r_orb * (cos_nu * P_hat[0] + sin_nu * Q_hat[0]),
					r_orb * (cos_nu * P_hat[1] + sin_nu * Q_hat[1]),
					r_orb * (cos_nu * P_hat[2] + sin_nu * Q_hat[2])
				};

				const std::array<double, 3> v_rel{
					(mu / h_orb) * (-sin_nu * P_hat[0] + (e + cos_nu) * Q_hat[0]),
					(mu / h_orb) * (-sin_nu * P_hat[1] + (e + cos_nu) * Q_hat[1]),
					(mu / h_orb) * (-sin_nu * P_hat[2] + (e + cos_nu) * Q_hat[2])
				};

				resolved_positions[i] = {parent_p[0] + r_rel[0], parent_p[1] + r_rel[1], parent_p[2] + r_rel[2]};
				resolved_velocities[i] = {parent_v[0] + v_rel[0], parent_v[1] + v_rel[1], parent_v[2] + v_rel[2]};
				body_resolved[i] = 1U;
				any_resolved = true;
			}
			if (!any_resolved) break;
		}

		for (size_t body_idx = 0; body_idx < s.bodies.size(); ++body_idx) {
			const auto& b = s.bodies[body_idx];
			const std::array<double, 3>& init_p = resolved_positions[body_idx];
			const std::array<double, 3>& init_v = resolved_velocities[body_idx];

			Dynamics::PostNewtonianBody body(
				b.body_id, b.mass, b.radius,
				init_p, init_v,
				{0.0, 0.0, b.spin}, b.quadrupole_moment, b.j2, b.j3, b.j4,
				(b.reference_radius > 0.0) ? b.reference_radius : b.radius
			);
			if (!b.name.empty() && b.name != "CelestialBody") {
				body.set_name(b.name);
			}
			body.enabled = b.enabled;
			body.charge = b.charge;
			body.color = b.color;
			body.color_secondary = b.color_secondary;
			body.magnetic_moment = b.magnetic_moment;
			body.rotation_speed = b.rotation_speed;
			body.friction_coefficient = b.friction_coefficient;
			body.restitution = b.restitution;
			body.integrity = b.integrity;
			body.lifetime = b.lifetime;
			body.temperature = b.temperature;
			body.heat_capacity = b.heat_capacity;
			body.absorption_factor = b.absorption_factor;
			body.transmission_factor = b.transmission_factor;
			body.elasticity = b.elasticity;
			body.critical_temperature = b.critical_temperature;
			body.cold_resistance = b.cold_resistance;
			body.hot_resistance = b.hot_resistance;
			body.youngs_modulus_cold = b.youngs_modulus_cold;
			body.youngs_modulus_hot = b.youngs_modulus_hot;
			body.preset_3d = static_cast<Dynamics::Body3DPreset>(b.preset_3d);
			body.surface_texture_mode = static_cast<Dynamics::Body3DSurfaceTextureMode>(b.surface_texture_mode);
			body.geometry_model = static_cast<Dynamics::Body3DGeometryModel>(b.geometry_model);
			body.color_tertiary = b.color_tertiary;
			body.surface_noise_scale = b.surface_noise_scale;
			body.surface_roughness = b.surface_roughness;
			body.texture_detail_scale = b.texture_detail_scale;
			body.polar_cap_strength = b.polar_cap_strength;
			body.night_side_light_intensity = b.night_side_light_intensity;
			body.ring_system_enabled = b.ring_system_enabled;
			body.atmosphere_mode = static_cast<Dynamics::Body3DAtmosphereMode>(b.atmosphere_mode);
			body.atmosphere_thickness = b.atmosphere_thickness;
			body.atmosphere_color = b.atmosphere_color;
			body.emission_intensity = b.emission_intensity;
			body.specular_roughness = b.specular_roughness;
			body.rotation_speed_3d = b.rotation_speed_3d;
			body.rotation_axis_3d = b.rotation_axis_3d;
			body.set_orientation_euler_degrees(b.orientation_euler[0], b.orientation_euler[1], b.orientation_euler[2]);
			body.earth_map_variant = static_cast<Optics::EarthMapVariant>(b.earth_map_variant);
			body.earth_map_quality = b.earth_map_quality;
			body.earth_terminator_softness = b.earth_terminator_softness;
			body.set_composition(b.composition);

			if (!b.is_spacetime_source && b.has_spin_vector) {
				body.spin = b.spin_vector;
			}

			auto apply_disk_detail = [](Render::AccretionDiskSettings& dst, const IO::ScenarioAccretionDiskConfig& src) noexcept {
				dst.enabled = src.enabled;
				dst.inner_radius_scale = src.inner_radius_scale;
				dst.outer_radius_mass_units = src.outer_radius_mass_units;
				dst.peak_temperature_k = src.peak_temperature_k;
				dst.floor_temperature_k = src.floor_temperature_k;
				dst.brightness = src.brightness;
				dst.opacity_scale = src.opacity_scale;
				dst.extra_beaming_exponent = src.doppler_beaming_exponent;
				dst.color_saturation = src.color_saturation;
				dst.edge_softness = src.edge_softness;
				dst.temperature_exponent = src.temperature_exponent;
				dst.zero_torque_strength = src.zero_torque_strength;
				dst.tint_strength = src.tint_strength;
				dst.tint = src.tint;
				dst.rotation_speed_scale = src.rotation_speed_scale;
				dst.ring_amplitude = src.ring_amplitude;
				dst.ring_frequency = src.ring_frequency;
				dst.ring_sharpness = src.ring_sharpness;
				dst.spiral_arm_count = src.spiral_arm_count;
				dst.spiral_amplitude = src.spiral_amplitude;
				dst.spiral_pitch = src.spiral_pitch;
				dst.turbulence_amplitude = src.turbulence_amplitude;
				dst.turbulence_scale = src.turbulence_scale;
				dst.turbulence_octaves = src.turbulence_octaves;
				dst.radial_stretch = src.radial_stretch;
				dst.grain_amplitude = src.grain_amplitude;
				dst.grain_scale = src.grain_scale;
				dst.noise_seed = src.noise_seed;
			};

			if (b.is_spacetime_source) {
				body.is_spacetime_source = true;
				body.set_spin_state(b.spin, b.spin_axis);
				body.radius = body.kerr_outer_horizon_radius();
				body.reference_radius = body.radius;
				body.enforce_spacetime_source_invariants();
				if (b.has_disk_detail) {
					apply_disk_detail(body.accretion_disk, b.disk_detail);
				} else {
					body.accretion_disk.enabled = b.disk_enabled;
					body.accretion_disk.inner_radius_scale = b.disk_inner_scale;
					body.accretion_disk.outer_radius_mass_units = b.disk_outer_rg;
					body.accretion_disk.peak_temperature_k = b.disk_peak_temp;
					body.accretion_disk.floor_temperature_k = b.disk_floor_temp;
					body.accretion_disk.brightness = b.disk_brightness;
					body.accretion_disk.opacity_scale = b.disk_opacity;
					body.accretion_disk.extra_beaming_exponent = b.disk_beaming;
					body.accretion_disk.color_saturation = b.disk_saturation;
				}
			} else if (b.has_disk_detail) {
				apply_disk_detail(body.accretion_disk, b.disk_detail);
			} else if (b.disk_enabled) {
				body.accretion_disk.enabled = true;
				body.accretion_disk.inner_radius_scale = b.disk_inner_scale;
				body.accretion_disk.outer_radius_mass_units = b.disk_outer_rg;
				body.accretion_disk.peak_temperature_k = b.disk_peak_temp;
				body.accretion_disk.floor_temperature_k = b.disk_floor_temp;
				body.accretion_disk.brightness = b.disk_brightness;
				body.accretion_disk.opacity_scale = b.disk_opacity;
				body.accretion_disk.extra_beaming_exponent = b.disk_beaming;
				body.accretion_disk.color_saturation = b.disk_saturation;
			}

			const uint32_t added_id = nbody_system_.add_body(body);
			Dynamics::BodySurfaceLayerSet layers{};
			if (!b.surface_layers.empty()) {
				for (const auto& sl : b.surface_layers) {
					Dynamics::SurfaceLayerDefinition def{};
					def.enabled = sl.enabled;
					def.pattern = static_cast<Render::SurfaceLayerPattern>(sl.pattern);
					def.blend = static_cast<Render::SurfaceLayerBlend>(sl.blend);
					def.mask = static_cast<Render::SurfaceLayerMask>(sl.mask);
					def.color = {sl.color[0], sl.color[1], sl.color[2], 1.0f};
					def.opacity = sl.opacity;
					def.scale = sl.scale;
					def.contrast = sl.contrast;
					def.threshold = sl.threshold;
					def.softness = sl.softness;
					def.mask_width = sl.mask_width;
					def.rotation_factor = sl.rotation_factor;
					def.emission = sl.emission;
					def.octaves = sl.octaves;
					def.seed = sl.seed;
					if (!layers.add(def)) break;
				}
			} else {
				if (b.layer_template_1 >= 0) {
					static_cast<void>(layers.add(Dynamics::SurfaceLayerDefinition::from_template(static_cast<Dynamics::SurfaceLayerTemplate>(b.layer_template_1))));
				}
				if (b.layer_template_2 >= 0) {
					static_cast<void>(layers.add(Dynamics::SurfaceLayerDefinition::from_template(static_cast<Dynamics::SurfaceLayerTemplate>(b.layer_template_2))));
				}
			}
			if (layers.count > 0U) {
				surface_layers_.set(added_id, layers);
			}
			if (body.geometry_model == Dynamics::Body3DGeometryModel::ProceduralComplex || body.geometry_model == Dynamics::Body3DGeometryModel::Mesh) {
				Dynamics::ComplexBodyDefinition cdef{};
				cdef.enabled = true;
				cdef.source_type = (body.geometry_model == Dynamics::Body3DGeometryModel::Mesh)
					? Dynamics::ComplexShapeSourceType::TriangleMesh
					: Dynamics::ComplexShapeSourceType::ProceduralFormula;
				if (cdef.source_type == Dynamics::ComplexShapeSourceType::TriangleMesh) {
					cdef.mesh = Dynamics::ComplexMeshData::generate_irregular_asteroid(18U, added_id * 173U + 11U, 0.25f, 0.15f);
				} else {
					cdef.formula = Dynamics::ProceduralShapeFormula::AsteroidIrregular;
					cdef.displacement_amplitude = 0.28f;
					cdef.noise_frequency = 2.4f;
					cdef.crater_depth = 0.18f;
				}
				cdef.seed = added_id * 7919U + 42U;
				cdef.sanitize();
				complex_bodies_.set(added_id, cdef);
			}
			if (b.has_emission_config) {
				Render::BodyEmissionConfig em{};
				em.self_glow_multiplier = b.emission_config.self_glow_multiplier;
				em.color_mode = b.emission_config.color_mode;
				em.color = b.emission_config.color;
				em.illuminates_others = b.emission_config.illuminates_others;
				em.falloff_exponent = b.emission_config.falloff_exponent;
				em.max_range = b.emission_config.max_range;
				body_emissions_.set(added_id, em);
			}
			if (b.has_extended_physics) {
				Render::BodyExtendedPhysicsConfig ext{};
				ext.atmosphere.detail_level = static_cast<Render::AtmosphereDetailLevel>(b.extended_physics.atmo_detail_level);
				ext.atmosphere.profile_type = static_cast<Render::AtmosphereProfileType>(b.extended_physics.atmo_profile_type);
				ext.atmosphere.scale_height = b.extended_physics.atmo_scale_height;
				ext.atmosphere.surface_density = b.extended_physics.atmo_surface_density;
				ext.atmosphere.refractive_index_n0 = b.extended_physics.atmo_refractive_index_n0;
				ext.atmosphere.rayleigh_coefficients = b.extended_physics.atmo_rayleigh_coefficients;
				ext.atmosphere.mie_density = b.extended_physics.atmo_mie_density;
				ext.atmosphere.mie_anisotropy = b.extended_physics.atmo_mie_anisotropy;
				ext.atmosphere.absorption_coefficients = b.extended_physics.atmo_absorption_coefficients;
				ext.atmosphere.adiabatic_index = b.extended_physics.atmo_adiabatic_index;
				ext.internal_structure.enabled = b.extended_physics.internal_structure_enabled;
				for (size_t li = 0; li < ext.internal_structure.layers.size() && li < b.extended_physics.internal_layers.size(); ++li) {
					ext.internal_structure.layers[li].enabled = b.extended_physics.internal_layers[li].enabled;
					ext.internal_structure.layers[li].outer_radius_fraction = b.extended_physics.internal_layers[li].outer_radius_fraction;
					ext.internal_structure.layers[li].density_kg_m3 = b.extended_physics.internal_layers[li].density_kg_m3;
					ext.internal_structure.layers[li].shear_modulus_pa = b.extended_physics.internal_layers[li].shear_modulus_pa;
					ext.internal_structure.layers[li].viscosity_pa_s = b.extended_physics.internal_layers[li].viscosity_pa_s;
				}
				ext.thermal_inertia.enabled = b.extended_physics.thermal_inertia_enabled;
				ext.thermal_inertia.thermal_inertia = b.extended_physics.thermal_inertia;
				ext.thermal_inertia.surface_conductivity = b.extended_physics.surface_conductivity;
				ext.thermal_inertia.heat_retention_factor = b.extended_physics.heat_retention_factor;
				ext.tidal_geothermal.enabled = b.extended_physics.tidal_geothermal_enabled;
				ext.tidal_geothermal.heating_gain = b.extended_physics.tidal_heating_gain;
				ext.tidal_geothermal.viscosity_dissipation_scale = b.extended_physics.tidal_viscosity_dissipation_scale;
				ext.tidal_geothermal.fissure_luminescence_gain = b.extended_physics.tidal_fissure_luminescence_gain;
				ext.tidal_geothermal.fissure_scale = b.extended_physics.tidal_fissure_scale;
				ext.tidal_geothermal.manual_internal_heat_flux = b.extended_physics.tidal_manual_internal_heat_flux;
				refresh_body_extended_physics(body, ext);
				extended_physics_.set(added_id, ext);
			}
		}
		if (!s.patterns.empty()) {
			for (const auto& pat : s.patterns) {
				std::mt19937_64 prng(pat.seed > 0 ? pat.seed : 1337ULL);
				std::uniform_real_distribution<double> u01(0.0, 1.0);
				std::normal_distribution<double> norm01(0.0, 1.0);

				std::array<double, 3> p_center = pat.center_position;
				std::array<double, 3> v_center = pat.center_velocity;
				double p_mass = std::max(params_.mass, 1e-12);
				if (!pat.parent_name.empty()) {
					for (const auto& existing_b : nbody_system_.bodies()) {
						if (existing_b.has_name() && existing_b.name_view() == pat.parent_name) {
							p_center = existing_b.position;
							v_center = existing_b.velocity;
							p_mass = existing_b.mass;
							break;
						}
					}
				}

				const double i_rad = pat.plane_inclination_deg * (std::numbers::pi / 180.0);
				const double o_rad = pat.plane_longitude_node_deg * (std::numbers::pi / 180.0);
				const double w_rad = pat.plane_argument_periapsis_deg * (std::numbers::pi / 180.0);
				static_cast<void>(w_rad);
				const double sin_i = std::sin(i_rad), cos_i = std::cos(i_rad);
				const double sin_o = std::sin(o_rad), cos_o = std::cos(o_rad);
				const std::array<double, 3> u_hat{cos_o, sin_o, 0.0};
				const std::array<double, 3> v_hat{-cos_i * sin_o, cos_i * cos_o, sin_i};
				const std::array<double, 3> n_hat{sin_i * sin_o, -sin_i * cos_o, cos_i};
				const double g_sim = constants_engine_.sim_gravitational_constant();
				const double m_scale = constants_engine_.mass_scale();
				const double l_scale = constants_engine_.length_scale();

				uint32_t next_id = 1000;
				for (const auto& b_item : nbody_system_.bodies()) {
					if (b_item.id >= next_id) next_id = b_item.id + 1;
				}

				for (uint32_t k = 0; k < pat.object_count; ++k) {
					double r = pat.mean_semi_major_axis;
					if (pat.pattern_type.find("spherical") != std::string::npos) {
						const double q = std::clamp(u01(prng), 0.001, 0.99);
						r = pat.plummer_scale_radius * std::cbrt(q) / std::sqrt(std::max(1.0 - std::pow(q, 2.0 / 3.0), 1e-4));
					} else {
						if (pat.radial_distribution == "gaussian") {
							r = pat.mean_semi_major_axis + norm01(prng) * pat.radial_gaussian_sigma;
						} else {
							r = pat.mean_semi_major_axis + (u01(prng) - 0.5) * pat.radial_thickness;
						}
					}
					r = std::max(r, 0.2);

					std::array<double, 3> pos_rel{0.0, 0.0, 0.0};
					double theta_orb = u01(prng) * 2.0 * std::numbers::pi;
					if (pat.pattern_type.find("spherical") != std::string::npos) {
						const double cos_t = u01(prng) * 2.0 - 1.0;
						const double sin_t = std::sqrt(std::max(1.0 - cos_t * cos_t, 0.0));
						const double phi_s = u01(prng) * 2.0 * std::numbers::pi;
						pos_rel = {r * sin_t * std::cos(phi_s), r * sin_t * std::sin(phi_s), r * cos_t};
					} else {
						const double z_off = norm01(prng) * pat.vertical_scale_height;
						const double cos_th = std::cos(theta_orb);
						const double sin_th = std::sin(theta_orb);
						pos_rel = {
							r * (cos_th * u_hat[0] + sin_th * v_hat[0]) + z_off * n_hat[0],
							r * (cos_th * u_hat[1] + sin_th * v_hat[1]) + z_off * n_hat[1],
							r * (cos_th * u_hat[2] + sin_th * v_hat[2]) + z_off * n_hat[2]
						};
					}

					double m_b = pat.fixed_mass;
					if (pat.mass_distribution == "power_law") {
						const double p = 1.0 - pat.mass_power_law_alpha;
						const double u = u01(prng);
						const double v = std::pow(pat.min_mass, p) + u * (std::pow(pat.max_mass, p) - std::pow(pat.min_mass, p));
						m_b = std::pow(std::max(v, 1e-300), 1.0 / p);
					} else if (pat.mass_distribution == "log_uniform" || pat.mass_distribution == "log") {
						m_b = std::pow(10.0, std::log10(pat.min_mass) + u01(prng) * (std::log10(pat.max_mass) - std::log10(pat.min_mass)));
					} else if (pat.mass_distribution == "uniform") {
						m_b = pat.min_mass + u01(prng) * (pat.max_mass - pat.min_mass);
					}

					double rad_b = pat.fixed_radius;
					if (pat.radius_from_density) {
						const double mass_kg = m_b * m_scale;
						const double vol = mass_kg / std::max(pat.mean_density, 10.0);
						const double r_m = std::cbrt(3.0 * vol / (4.0 * std::numbers::pi));
						rad_b = std::clamp(r_m / l_scale, pat.min_radius, pat.max_radius);
					}

					const double mu = g_sim * (p_mass + m_b);
					std::array<double, 3> vel_rel{0.0, 0.0, 0.0};
					if (pat.velocity_mode == "keplerian_circular" || pat.velocity_mode == "circular") {
						const double v_c = std::sqrt(mu / r) * pat.mean_velocity_multiplier;
						const double cos_th = std::cos(theta_orb);
						const double sin_th = std::sin(theta_orb);
						const std::array<double, 3> e_t{-sin_th * u_hat[0] + cos_th * v_hat[0], -sin_th * u_hat[1] + cos_th * v_hat[1], -sin_th * u_hat[2] + cos_th * v_hat[2]};
						const double sgn = (u01(prng) < pat.prograde_fraction) ? 1.0 : -1.0;
						vel_rel = {sgn * v_c * e_t[0], sgn * v_c * e_t[1], sgn * v_c * e_t[2]};
					} else if (pat.velocity_mode == "isotropic_virial" || pat.velocity_mode == "virial") {
						const double v_rms = std::sqrt(mu / (2.0 * r));
						vel_rel = {norm01(prng) * v_rms * 0.577, norm01(prng) * v_rms * 0.577, norm01(prng) * v_rms * 0.577};
					}

					Dynamics::PostNewtonianBody nb(
						next_id++, m_b, rad_b,
						{p_center[0] + pos_rel[0], p_center[1] + pos_rel[1], p_center[2] + pos_rel[2]},
						{v_center[0] + vel_rel[0], v_center[1] + vel_rel[1], v_center[2] + vel_rel[2]},
						{0.0, 0.0, 0.0}
					);
					nb.reference_radius = rad_b;
					nb.set_name(pat.name_prefix + " " + std::to_string(k + 1));
					if (pat.temperature_equilibrium) {
						nb.temperature = pat.reference_temperature_k * std::pow(std::max(pat.mean_semi_major_axis / r, 1e-4), pat.temperature_falloff_exponent);
					}
					nbody_system_.add_body(nb);
				}
			}
		}

		nbody_system_.set_external_field(resolve_dark_matter_field(nbody_system_.time()));
		if (!s.bodies.empty() || !s.patterns.empty()) {
			nbody_system_.update_accelerations();
		}

		if (!s.observers.empty()) {
			camera_.position[0] = s.observers[0].position[1];
			camera_.position[1] = s.observers[0].position[2];
			camera_.position[2] = s.observers[0].position[3];
			camera_.fov_deg = s.observers[0].field_of_view_deg;
			params_.camera_fov_deg = camera_.fov_deg;
			sync_camera_spherical_from_cartesian();
			camera_.orbit_distance = camera_.radius;
			camera_.target = {0.0, 0.0, 0.0};
			camera_.velocity = {0.0, 0.0, 0.0};
			bool target_oriented = false;
			if (s.observers[0].has_target) {
				std::array<double, 3> tgt_pos{0.0, 0.0, 0.0};
				bool found_tgt = false;
				const auto& obs_cfg = s.observers[0];

				std::vector<std::string> target_tokens;
				std::stringstream ss(obs_cfg.target_name);
				std::string item;
				while (std::getline(ss, item, ',')) {
					while (!item.empty() && (item.front() == ' ' || item.front() == '\t')) item.erase(item.begin());
					while (!item.empty() && (item.back() == ' ' || item.back() == '\t')) item.pop_back();
					if (!item.empty()) target_tokens.push_back(item);
				}

				if (target_tokens.size() > 1) {
					std::array<double, 3> accum{0.0, 0.0, 0.0};
					double weight_sum = 0.0;
					const bool use_geometric = (obs_cfg.target_mode == "geometric" || obs_cfg.target_mode == "geometric_barycenter");
					for (const auto& tok : target_tokens) {
						std::string tok_l;
						for (char c : tok) tok_l.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
						for (const auto& b_item : nbody_system_.bodies()) {
							if (b_item.has_name()) {
								std::string bname_l;
								for (char c : b_item.name_view()) bname_l.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
								if (bname_l == tok_l) {
									const double w = use_geometric ? 1.0 : std::max(b_item.mass, 1e-9);
									accum[0] += b_item.position[0] * w;
									accum[1] += b_item.position[1] * w;
									accum[2] += b_item.position[2] * w;
									weight_sum += w;
									break;
								}
							}
						}
					}
					if (weight_sum > 0.0) {
						tgt_pos = {accum[0] / weight_sum, accum[1] / weight_sum, accum[2] / weight_sum};
						found_tgt = true;
					}
				}

				if (!found_tgt) {
					std::string tname_lower;
					tname_lower.reserve(obs_cfg.target_name.size());
					for (char c : obs_cfg.target_name) {
						tname_lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
					}
					if (tname_lower == "origin" || tname_lower == "center" || tname_lower == "central" || tname_lower == "black hole" || tname_lower == "singularity") {
						tgt_pos = {0.0, 0.0, 0.0};
						found_tgt = true;
					} else if (tname_lower == "horizon" || tname_lower == "event horizon") {
						const double rh = (params_.mass > 0.0) ? (params_.mass + std::sqrt(std::max(params_.mass * params_.mass - params_.spin * params_.spin, 0.0))) : 2.0;
						tgt_pos = {0.0, rh * 1.02, 0.0};
						found_tgt = true;
					} else if (tname_lower == "isco") {
						tgt_pos = {0.0, 6.0 * std::max(params_.mass, 1.0), 0.0};
						found_tgt = true;
					} else if (tname_lower == "throat" || tname_lower == "wormhole throat") {
						tgt_pos = {0.0, std::max(params_.wormhole_throat, 1.0), 0.0};
						found_tgt = true;
					} else if (tname_lower == "warp" || tname_lower == "warp bubble") {
						tgt_pos = {0.0, 0.0, 0.0};
						found_tgt = true;
					} else if (!obs_cfg.target_name.empty()) {
						for (const auto& b_item : nbody_system_.bodies()) {
							if (b_item.has_name()) {
								std::string bname_lower;
								for (char c : b_item.name_view()) bname_lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
								if (bname_lower == tname_lower) {
									tgt_pos = b_item.position;
									found_tgt = true;
									break;
								}
							}
						}
					} else if (obs_cfg.target_body_id >= 0) {
						for (const auto& b_item : nbody_system_.bodies()) {
							if (static_cast<int32_t>(b_item.id) == obs_cfg.target_body_id) {
								tgt_pos = b_item.position;
								found_tgt = true;
								break;
							}
						}
					}
				}

				if (found_tgt) {
					tgt_pos[0] += obs_cfg.look_at_offset[0];
					tgt_pos[1] += obs_cfg.look_at_offset[1];
					tgt_pos[2] += obs_cfg.look_at_offset[2];
					const double dx = tgt_pos[0] - camera_.position[0];
					const double dy = tgt_pos[1] - camera_.position[1];
					const double dz = tgt_pos[2] - camera_.position[2];
					const double d_tot = std::sqrt(dx * dx + dy * dy + dz * dz);
					if (d_tot > 1e-6) {
						camera_.yaw = std::remainder(std::atan2(dy, dx) * (180.0 / std::numbers::pi_v<double>), 360.0);
						camera_.pitch = std::clamp(std::asin(std::clamp(dz / d_tot, -0.9999, 0.9999)) * (180.0 / std::numbers::pi_v<double>), -89.0, 89.0);
						camera_.roll = 0.0;
						camera_.target = tgt_pos;
						target_oriented = true;
					}
				}
			}

			if (!target_oriented) {
				if (s.observers[0].has_explicit_orientation) {
					camera_.pitch = std::clamp(s.observers[0].orientation[0], -89.0, 89.0);
					camera_.yaw = s.observers[0].orientation[1];
					camera_.roll = s.observers[0].orientation[2];
				} else {
					const double dx = -camera_.position[0];
					const double dy = -camera_.position[1];
					const double dz = -camera_.position[2];
					const double d_tot = std::sqrt(dx * dx + dy * dy + dz * dz);
					if (d_tot > 1e-6) {
						camera_.yaw = std::atan2(dy, dx) * (180.0 / std::numbers::pi_v<double>);
						camera_.pitch = std::asin(std::clamp(dz / d_tot, -0.9999, 0.9999)) * (180.0 / std::numbers::pi_v<double>);
						camera_.roll = 0.0;
					}
				}
			}
			home_camera_ = camera_;
		}

		state_version_.fetch_add(1, std::memory_order_release);
		res.success = true;
		std::strncpy(res.message, "Scenario loaded successfully", sizeof(res.message) - 1);
		Core::Diagnostics::set_environment("scenario.name", active_scenario_name_);
		Core::Diagnostics::set_environment("scenario.path", active_scenario_path_);
		Core::Diagnostics::set_environment("scenario.metric", active_metric_name_);
		Core::Diagnostics::set_environment("scenario.integrator", active_integrator_name_);
		Core::Diagnostics::set_environment("scenario.bodies", std::to_string(s.bodies.size()));
		Core::Diagnostics::set_environment("scenario.last.failure", "none");
		Core::Diagnostics::record_milestone("scenario loaded: " + active_scenario_name_ + " (" + active_scenario_path_ + ")");
		Core::log_info("Scenario loaded: " + active_scenario_name_ + " (metric " + active_metric_name_ + ", " + std::to_string(s.bodies.size()) + " bodies, path " + active_scenario_path_ + ")");
	}

public:
	[[nodiscard]] IO::ScenarioDefinition build_scenario_definition(
		std::string_view author = "Unknown",
		std::string_view created_at = "",
		std::string_view version_tag = "1.0.0",
		std::string_view description = "",
		bool export_fits_enabled = true,
		bool export_hdf5_enabled = true,
		bool export_vtk_enabled = true,
		std::string_view export_directory = "./output"
	) noexcept {
		IO::ScenarioDefinition s;
		s.scenario_name = active_scenario_name_;
		s.metric_type = active_metric_name_;
		s.author = std::string(author);
		s.created_at = std::string(created_at);
		s.version_tag = std::string(version_tag);
		if (!description.empty()) {
			s.description = std::string(description);
		}
		s.output.fits_enabled = export_fits_enabled;
		s.output.hdf5_enabled = export_hdf5_enabled;
		s.output.vtk_enabled = export_vtk_enabled;
		if (!export_directory.empty()) {
			s.output.export_directory = std::string(export_directory);
		}
		s.central_mass = params_.mass;
		s.central_spin = params_.spin;
		s.central_charge = params_.charge;
		s.cosmological_lambda = params_.cosmological_lambda;
		s.wormhole_throat = params_.wormhole_throat;
		s.warp_velocity = params_.warp_velocity;
		s.warp_bubble_radius = params_.warp_bubble_radius;
		s.warp_wall_sharpness = params_.warp_wall_sharpness;
		s.wormhole_tidal_potential = params_.wormhole_tidal_potential;
		s.teves_critical_acceleration = params_.teves_critical_acceleration;
		s.quantum_gamma0 = params_.quantum_gamma0;
		s.quantum_alpha_loop = params_.quantum_alpha_loop;
		s.quantum_chi_anom = params_.quantum_chi_anom;
		s.quantum_l_planck = params_.quantum_l_planck;
		s.pole_guard_precision_scale = params_.pole_guard_precision_scale;
		s.far_field_step_scale = params_.far_field_step_scale;

		s.has_lighting = true;
		s.lighting.source_mode = params_.light_source_mode;
		s.lighting.attenuation_mode = params_.light_attenuation_mode;
		s.lighting.source_body_id = params_.light_source_body_id;
		s.lighting.body_emission_lighting_enabled = params_.body_emission_lighting_enabled;
		s.lighting.body_lighting_detail = params_.body_lighting_detail;
		s.lighting.body_shadow_caster_limit = params_.body_shadow_caster_limit;
		s.lighting.body_emission_source_limit = params_.body_emission_source_limit;
		s.lighting.intensity = params_.light_intensity;
		s.lighting.color = {static_cast<float>(params_.light_color_r), static_cast<float>(params_.light_color_g), static_cast<float>(params_.light_color_b)};
		s.lighting.ambient = params_.light_ambient;
		s.lighting.terminator_softness = params_.light_terminator_softness;
		s.lighting.specular_scale = params_.light_specular_scale;
		s.lighting.direction_azimuth_deg = params_.light_direction_azimuth_deg;
		s.lighting.direction_elevation_deg = params_.light_direction_elevation_deg;
		s.lighting.position = {params_.light_position_x, params_.light_position_y, params_.light_position_z};
		s.lighting.reference_distance = params_.light_reference_distance;
		s.lighting.body_emission_lighting_gain = params_.body_emission_lighting_gain;
		s.lighting.body_emission_lighting_reference_distance = params_.body_emission_lighting_reference_distance;
		s.lighting.body_atmosphere_global_intensity = params_.body_atmosphere_global_intensity;
		s.lighting.body_shadows_enabled = params_.body_shadows_enabled;
		s.lighting.body_disk_occlusion_enabled = params_.body_disk_occlusion_enabled;
		s.lighting.bodies_only_render_mode = params_.bodies_only_render_mode;

		s.has_dark_matter = params_.dark_matter.enabled || params_.dark_matter.count > 0U;
		if (s.has_dark_matter) {
			s.dark_matter.enabled = params_.dark_matter.enabled;
			s.dark_matter.lensing_enabled = params_.dark_matter.lensing_enabled;
			s.dark_matter.visualization_enabled = params_.dark_matter.visualization_enabled;
			s.dark_matter.affects_bodies = params_.dark_matter.affects_bodies;
			s.dark_matter.lensing_strength = params_.dark_matter.lensing_strength;
			s.dark_matter.visualization_mode = params_.dark_matter.visualization_mode;
			s.dark_matter.visual_intensity = params_.dark_matter.visual_intensity;
			s.dark_matter.step_fraction = params_.dark_matter.step_fraction;
			for (uint32_t hi = 0; hi < params_.dark_matter.count; ++hi) {
				const auto& h = params_.dark_matter.halos[hi];
				IO::ScenarioDarkMatterHaloConfig hc{};
				hc.enabled = h.enabled;
				hc.name = std::string(h.name.data());
				hc.profile = static_cast<uint32_t>(h.profile);
				hc.mass = h.mass;
				hc.scale_radius = h.scale_radius;
				hc.concentration = h.concentration;
				hc.shape = h.shape;
				hc.softening = h.softening;
				hc.truncation_radius = h.truncation_radius;
				hc.anchor_body_id = h.anchor_body_id;
				hc.position = h.position;
				hc.velocity = h.velocity;
				hc.axis_ratio_y = h.axis_ratio_y;
				hc.axis_ratio_z = h.axis_ratio_z;
				hc.yaw_deg = h.yaw_deg;
				hc.pitch_deg = h.pitch_deg;
				hc.roll_deg = h.roll_deg;
				hc.lensing_enabled = h.lensing_enabled;
				hc.affects_bodies = h.affects_bodies;
				hc.visualize = h.visualize;
				hc.lens_scale = h.lens_scale;
				hc.visual_gain = h.visual_gain;
				hc.tint = h.tint;
				hc.orbit_enabled = h.orbit.enabled;
				hc.orbit_radius = h.orbit.radius;
				hc.orbit_eccentricity = h.orbit.eccentricity;
				hc.orbit_inclination_deg = h.orbit.inclination_deg;
				hc.orbit_node_deg = h.orbit.node_deg;
				hc.orbit_periapsis_deg = h.orbit.periapsis_deg;
				hc.orbit_phase_deg = h.orbit.phase_deg;
				hc.orbit_angular_speed = h.orbit.angular_speed;
				s.dark_matter.halos.push_back(std::move(hc));
			}
		}

		s.has_cosmology = true;
		s.cosmology.ltb_hubble0 = params_.cosmology.ltb.hubble0;
		s.cosmology.ltb_void_radius = params_.cosmology.ltb.void_radius;
		s.cosmology.ltb_void_width = params_.cosmology.ltb.void_width;
		s.cosmology.ltb_omega_inner = params_.cosmology.ltb.omega_inner;
		s.cosmology.ltb_omega_outer = params_.cosmology.ltb.omega_outer;
		s.cosmology.de_omega_matter = params_.cosmology.dark_energy.omega_matter;
		s.cosmology.de_omega_radiation = params_.cosmology.dark_energy.omega_radiation;
		s.cosmology.de_potential = static_cast<uint32_t>(params_.cosmology.dark_energy.potential);
		s.cosmology.de_potential_slope = params_.cosmology.dark_energy.potential_slope;
		s.cosmology.de_potential_scale = params_.cosmology.dark_energy.potential_scale;
		s.cosmology.de_initial_field = params_.cosmology.dark_energy.initial_field;
		s.cosmology.de_chaplygin_stiffness = params_.cosmology.dark_energy.chaplygin_stiffness;
		s.cosmology.de_chaplygin_exponent = params_.cosmology.dark_energy.chaplygin_exponent;
		s.cosmology.evap_enabled = params_.cosmology.evaporation.enabled;
		s.cosmology.evap_spectrum = static_cast<uint32_t>(params_.cosmology.evaporation.spectrum);
		s.cosmology.evap_custom_dof = params_.cosmology.evaporation.custom_degrees_of_freedom;
		s.cosmology.evap_model = static_cast<uint32_t>(params_.cosmology.evaporation.model);
		s.cosmology.evap_greybody_factor = params_.cosmology.evaporation.greybody_factor;
		s.cosmology.evap_time_acceleration = params_.cosmology.evaporation.time_acceleration;
		s.cosmology.evap_spin_down_ratio = params_.cosmology.evaporation.spin_down_ratio;
		s.cosmology.evap_minimum_mass_kg = params_.cosmology.evaporation.minimum_mass_kg;
		s.cosmology.evap_detector_gap_ev = params_.cosmology.evaporation.detector_gap_ev;
		s.cosmology.evap_detector_coupling = params_.cosmology.evaporation.detector_coupling;

		s.time.warp_factor = scheduler_.warp_factor();
		s.time.tick_rate_hz = scheduler_.snapshot().tick_rate_hz;
		s.time.is_paused = scheduler_.is_paused();

		s.has_skybox = true;
		s.skybox.enabled = params_.sky.enabled;
		s.skybox.stars_enabled = params_.sky.stars_enabled;
		s.skybox.star_density = params_.sky.star_density;
		s.skybox.star_brightness = params_.sky.star_brightness;
		s.skybox.nebulae_enabled = params_.sky.nebula_enabled;
		s.skybox.nebula_intensity = params_.sky.nebula_intensity;
		s.skybox.galaxies_enabled = params_.sky.galaxies_enabled;
		s.skybox.galaxy_density = params_.sky.galaxy_density;
		s.skybox.galaxy_brightness = params_.sky.galaxy_brightness;
		s.skybox.clusters_enabled = params_.sky.clusters_enabled;
		s.skybox.cluster_density = params_.sky.cluster_density;
		s.skybox.cluster_brightness = params_.sky.cluster_brightness;
		s.skybox.dust_enabled = params_.sky.dust_enabled;
		s.skybox.dust_density = params_.sky.dust_density;
		s.skybox.dust_intensity = params_.sky.dust_intensity;
		s.skybox.grid_enabled = params_.sky.grid_enabled;
		s.skybox.grid_opacity = params_.sky.grid_opacity;
		s.skybox.grid_line_width = params_.sky.grid_line_width;
		s.skybox.grid_cell_fill_mode = params_.sky.grid_cell_fill_mode;
		s.skybox.grid_cell_opacity = params_.sky.grid_cell_opacity;
		s.skybox.grid_cell_color_count = params_.sky.grid_cell_color_count;
		for (size_t c = 0; c < params_.sky.grid_cell_color_count && c < Render::ProceduralSkySettings::kMaxGridCellColors; ++c) {
			s.skybox.grid_cell_colors[c] = params_.sky.grid_cell_colors[c];
		}
		s.skybox.background_color = params_.sky.background_color;
		s.skybox.background_source = params_.sky_background_source;
		s.skybox.panorama_id = params_.sky_panorama_id;
		s.skybox.orientation_yaw_deg = params_.sky.orientation_yaw_deg;
		s.skybox.orientation_pitch_deg = params_.sky.orientation_pitch_deg;
		s.skybox.orientation_roll_deg = params_.sky.orientation_roll_deg;
		s.skybox.seed = params_.sky.seed;

		s.has_primary_disk = true;
		s.primary_disk.enabled = params_.primary_disk.enabled;
		s.primary_disk.inner_radius_scale = params_.primary_disk.inner_radius_scale;
		s.primary_disk.outer_radius_mass_units = params_.primary_disk.outer_radius_mass_units;
		s.primary_disk.peak_temperature_k = params_.primary_disk.peak_temperature_k;
		s.primary_disk.floor_temperature_k = params_.primary_disk.floor_temperature_k;
		s.primary_disk.brightness = params_.primary_disk.brightness;
		s.primary_disk.opacity_scale = params_.primary_disk.opacity_scale;
		s.primary_disk.doppler_beaming_exponent = params_.primary_disk.extra_beaming_exponent;
		s.primary_disk.color_saturation = params_.primary_disk.color_saturation;
		s.primary_disk.edge_softness = params_.primary_disk.edge_softness;
		s.primary_disk.temperature_exponent = params_.primary_disk.temperature_exponent;
		s.primary_disk.zero_torque_strength = params_.primary_disk.zero_torque_strength;
		s.primary_disk.tint_strength = params_.primary_disk.tint_strength;
		s.primary_disk.tint = params_.primary_disk.tint;
		s.primary_disk.rotation_speed_scale = params_.primary_disk.rotation_speed_scale;
		s.primary_disk.ring_amplitude = params_.primary_disk.ring_amplitude;
		s.primary_disk.ring_frequency = params_.primary_disk.ring_frequency;
		s.primary_disk.ring_sharpness = params_.primary_disk.ring_sharpness;
		s.primary_disk.spiral_arm_count = params_.primary_disk.spiral_arm_count;
		s.primary_disk.spiral_amplitude = params_.primary_disk.spiral_amplitude;
		s.primary_disk.spiral_pitch = params_.primary_disk.spiral_pitch;
		s.primary_disk.turbulence_amplitude = params_.primary_disk.turbulence_amplitude;
		s.primary_disk.turbulence_scale = params_.primary_disk.turbulence_scale;
		s.primary_disk.turbulence_octaves = params_.primary_disk.turbulence_octaves;
		s.primary_disk.radial_stretch = params_.primary_disk.radial_stretch;
		s.primary_disk.grain_amplitude = params_.primary_disk.grain_amplitude;
		s.primary_disk.grain_scale = params_.primary_disk.grain_scale;
		s.primary_disk.noise_seed = params_.primary_disk.noise_seed;
		s.primary_disk.hydro_model = static_cast<uint32_t>(params_.hydro_disk.model);
		s.primary_disk.accretion_rate_scale = params_.hydro_disk.accretion_rate_scale;
		s.primary_disk.torus_inner_radius = params_.hydro_disk.torus_inner_radius;
		s.primary_disk.torus_center_radius = params_.hydro_disk.torus_center_radius;
		s.primary_disk.adiabatic_index = params_.hydro_disk.adiabatic_index;
		s.primary_disk.optical_depth_scale = params_.hydro_disk.optical_depth_scale;
		s.primary_disk.hydro_sampling_density = params_.hydro_disk.sampling_density;

		s.has_primary_jet = true;
		s.primary_jet.enabled = params_.jet.enabled;
		s.primary_jet.geometry = static_cast<uint32_t>(params_.jet.geometry);
		s.primary_jet.field_line_index = params_.jet.field_line_index;
		s.primary_jet.angular_velocity_law = static_cast<uint32_t>(params_.jet.angular_velocity_law);
		s.primary_jet.angular_velocity_fraction = params_.jet.angular_velocity_fraction;
		s.primary_jet.angular_velocity_variation = params_.jet.angular_velocity_variation;
		s.primary_jet.fixed_angular_velocity = params_.jet.fixed_angular_velocity;
		s.primary_jet.toroidal_field_scale = params_.jet.toroidal_field_scale;
		s.primary_jet.rotation_coupling = params_.jet.rotation_coupling;
		s.primary_jet.magnetization = params_.jet.magnetization;
		s.primary_jet.magnetization_index = params_.jet.magnetization_index;
		s.primary_jet.inner_radius_scale = params_.jet.inner_radius_scale;
		s.primary_jet.footpoint_edge_deg = params_.jet.footpoint_edge_deg;
		s.primary_jet.footpoint_softness_deg = params_.jet.footpoint_softness_deg;
		s.primary_jet.outer_radius_mass_units = params_.jet.outer_radius_mass_units;
		s.primary_jet.lorentz_factor_inner = params_.jet.lorentz_factor_inner;
		s.primary_jet.lorentz_factor_max = params_.jet.lorentz_factor_max;
		s.primary_jet.acceleration_radius_mass_units = params_.jet.acceleration_radius_mass_units;
		s.primary_jet.acceleration_index = params_.jet.acceleration_index;
		s.primary_jet.doppler_beaming_enabled = params_.jet.doppler_beaming_enabled;
		s.primary_jet.gravitational_redshift_enabled = params_.jet.gravitational_redshift_enabled;
		s.primary_jet.emission_model = static_cast<uint32_t>(params_.jet.emission_model);
		s.primary_jet.power_law_index = params_.jet.power_law_index;
		s.primary_jet.minimum_lorentz_factor = params_.jet.minimum_lorentz_factor;
		s.primary_jet.non_thermal_fraction = params_.jet.non_thermal_fraction;
		s.primary_jet.electron_temperature_k = params_.jet.electron_temperature_k;
		s.primary_jet.temperature_index = params_.jet.temperature_index;
		s.primary_jet.observing_frequency_hz = params_.jet.observing_frequency_hz;
		s.primary_jet.absorption_scale = params_.jet.absorption_scale;
		s.primary_jet.faraday_scale = params_.jet.faraday_scale;
		s.primary_jet.display_mode = static_cast<uint32_t>(params_.jet.display_mode);
		s.primary_jet.auto_normalization = params_.jet.auto_normalization;
		s.primary_jet.reference_brightness_temperature_k = params_.jet.reference_brightness_temperature_k;
		s.primary_jet.horizon_field_tesla = params_.jet.horizon_field_tesla;
		s.primary_jet.core_density_scale = 1.0f;
		s.primary_jet.brightness = params_.jet.brightness;
		s.primary_jet.tint = params_.jet.tint;
		s.primary_jet.polarization_coherence = params_.jet.polarization_coherence;
		s.primary_jet.sampling_density = params_.jet.sampling_density;
		s.primary_jet.max_samples = params_.jet.max_samples;
		s.primary_jet.use_engine_length_scale = params_.jet.use_engine_length_scale;
		s.primary_jet.meters_per_length_unit = params_.jet.meters_per_length_unit;

		s.speed_of_light = constants_engine_.sim_speed_of_light();
		s.gravitational_constant = constants_engine_.sim_gravitational_constant();
		s.units.distance_unit = Units::distance_unit_suffix(unit_preferences_.distance);
		s.units.mass_unit = Units::mass_unit_suffix(unit_preferences_.mass);
		s.units.velocity_unit = Units::velocity_unit_suffix(unit_preferences_.velocity);
		s.units.time_unit = Units::time_unit_suffix(unit_preferences_.time);
		s.units.energy_unit = Units::energy_unit_suffix(unit_preferences_.energy);
		s.units.temperature_unit = Units::temperature_unit_suffix(unit_preferences_.temperature);
		s.units.charge_unit = Units::charge_unit_suffix(unit_preferences_.charge);
		s.units.angle_unit = Units::angle_unit_suffix(unit_preferences_.angle);
		s.integrator.scheme = active_integrator_name_;
		s.integrator.relative_tolerance = params_.integration_rtol;
		s.integrator.absolute_tolerance = params_.integration_atol;

		s.interactions.electricity_enabled = interaction_config_.electromagnetic.electricity_enabled;
		s.interactions.magnetism_enabled = interaction_config_.electromagnetic.magnetism_enabled;
		s.interactions.vacuum_permittivity = interaction_config_.electromagnetic.vacuum_permittivity;
		s.interactions.vacuum_permeability = interaction_config_.electromagnetic.vacuum_permeability;
		s.interactions.collisions_enabled = interaction_config_.collisions.enabled;
		s.interactions.collision_response_model = static_cast<uint32_t>(interaction_config_.collisions.response_model);
		s.interactions.collision_consider_rotation = interaction_config_.collisions.consider_rotation;
		s.interactions.collision_consider_friction = interaction_config_.collisions.consider_friction;
		s.interactions.collision_restitution_multiplier = interaction_config_.collisions.restitution_multiplier;
		s.interactions.collision_stiffness_scale = interaction_config_.collisions.contact_stiffness_scale;
		s.interactions.collision_position_correction_factor = interaction_config_.collisions.position_correction_factor;
		s.interactions.thermodynamics_enabled = interaction_config_.thermodynamics.enabled;
		s.interactions.ambient_temperature_kelvin = interaction_config_.thermodynamics.ambient_temperature_kelvin;
		s.interactions.radiative_coupling_scale = interaction_config_.thermodynamics.radiative_coupling_scale;
		s.interactions.fragmentation_enabled = interaction_config_.fragmentation.enabled;
		s.interactions.fragmentation_tidal_stress_enabled = interaction_config_.fragmentation.enable_tidal_stress;
		s.interactions.minimum_fragment_mass = interaction_config_.fragmentation.minimum_fragment_mass;
		s.interactions.max_fragments_per_event = interaction_config_.fragmentation.max_fragments_per_event;
		s.interactions.collision_energy_to_integrity_loss = interaction_config_.fragmentation.collision_energy_to_integrity_loss;
		s.interactions.tidal_stress_to_integrity_loss = interaction_config_.fragmentation.tidal_stress_to_integrity_loss;
		s.interactions.annihilation_enabled = interaction_config_.annihilation.enabled;
		s.interactions.annihilation_contact_scale = interaction_config_.annihilation.contact_distance_scale;
		s.interactions.annihilation_require_opposite_charge = interaction_config_.annihilation.require_opposite_charge;

		IO::ScenarioObserverConfig obs;
		obs.position = {0.0, camera_.position[0], camera_.position[1], camera_.position[2]};
		obs.field_of_view_deg = camera_.fov_deg;
		obs.orientation = {camera_.pitch, camera_.yaw, camera_.roll};
		obs.has_explicit_orientation = true;
		obs.orientation_convention = 1;
		obs.position_unit = Units::distance_unit_suffix(unit_preferences_.distance);
		obs.fov_unit = "deg";
		s.observers.push_back(obs);

		{
			std::lock_guard<std::recursive_mutex> bodies_lock(nbody_system_.bodies_mutex());
			for (const auto& body : nbody_system_.bodies()) {
				IO::ScenarioBodyConfig bc;
			bc.name = body.has_name() ? std::string(body.name_view()) : ("Body_" + std::to_string(body.id));
			bc.body_id = body.id;
			bc.mass = body.mass;
			bc.radius = body.radius;
			bc.spin = body.is_spacetime_source ? body.kerr_spin_parameter() : std::sqrt(body.spin[0] * body.spin[0] + body.spin[1] * body.spin[1] + body.spin[2] * body.spin[2]);
			if (!body.is_spacetime_source) {
				bc.has_spin_vector = true;
				bc.spin_vector = body.spin;
			}
			bc.charge = body.charge;
			bc.enabled = body.enabled;
			bc.is_spacetime_source = body.is_spacetime_source;
			bc.preset_3d = static_cast<uint32_t>(body.preset_3d);
			bc.surface_texture_mode = static_cast<uint32_t>(body.surface_texture_mode);
			bc.geometry_model = static_cast<uint32_t>(body.geometry_model);
			bc.color = body.color;
			bc.color_secondary = body.color_secondary;
			bc.color_tertiary = body.color_tertiary;
			bc.surface_noise_scale = body.surface_noise_scale;
			bc.surface_roughness = body.surface_roughness;
			bc.texture_detail_scale = body.texture_detail_scale;
			bc.polar_cap_strength = body.polar_cap_strength;
			bc.night_side_light_intensity = body.night_side_light_intensity;
			bc.ring_system_enabled = body.ring_system_enabled;
			bc.atmosphere_mode = static_cast<uint32_t>(body.atmosphere_mode);
			bc.atmosphere_thickness = body.atmosphere_thickness;
			bc.atmosphere_color = body.atmosphere_color;
			bc.emission_intensity = body.emission_intensity;
			bc.specular_roughness = body.specular_roughness;
			bc.rotation_speed_3d = body.rotation_speed_3d;
			bc.rotation_axis_3d = body.rotation_axis_3d;
			bc.orientation_euler = body.orientation_euler_degrees();
			bc.spin_axis = body.spin_axis_unit();
			bc.earth_map_variant = static_cast<uint32_t>(body.earth_map_variant);
			bc.earth_map_quality = body.earth_map_quality;
			bc.earth_terminator_softness = body.earth_terminator_softness;
			bc.elasticity = body.elasticity;
			bc.youngs_modulus_cold = body.youngs_modulus_cold;
			bc.youngs_modulus_hot = body.youngs_modulus_hot;
			bc.critical_temperature = body.critical_temperature;
			bc.cold_resistance = body.cold_resistance;
			bc.hot_resistance = body.hot_resistance;
			bc.transmission_factor = body.transmission_factor;
			if (body.is_spacetime_source) {
				bc.disk_enabled = body.accretion_disk.enabled;
				bc.disk_inner_scale = body.accretion_disk.inner_radius_scale;
				bc.disk_outer_rg = body.accretion_disk.outer_radius_mass_units;
				bc.disk_peak_temp = body.accretion_disk.peak_temperature_k;
				bc.disk_floor_temp = body.accretion_disk.floor_temperature_k;
				bc.disk_brightness = body.accretion_disk.brightness;
				bc.disk_opacity = body.accretion_disk.opacity_scale;
				bc.disk_beaming = body.accretion_disk.extra_beaming_exponent;
				bc.disk_saturation = body.accretion_disk.color_saturation;
			}
			bc.magnetic_moment = body.magnetic_moment;
			bc.rotation_speed = body.rotation_speed;
			bc.friction_coefficient = body.friction_coefficient;
			bc.restitution = body.restitution;
			bc.integrity = body.integrity;
			bc.lifetime = body.lifetime;
			bc.temperature = body.temperature;
			bc.heat_capacity = body.heat_capacity;
			bc.absorption_factor = body.absorption_factor;
			bc.composition = std::string(body.composition.data());
			bc.initial_position = {0.0, body.position[0], body.position[1], body.position[2]};
			bc.initial_velocity = {0.0, body.velocity[0], body.velocity[1], body.velocity[2]};
			bc.quadrupole_moment = body.quadrupole_moment;
			bc.j2 = body.j2;
			bc.j3 = body.j3;
			bc.j4 = body.j4;
			bc.reference_radius = body.reference_radius;
			bc.mass_unit = Units::mass_unit_suffix(unit_preferences_.mass);
			bc.radius_unit = Units::distance_unit_suffix(unit_preferences_.distance);
			bc.position_unit = Units::distance_unit_suffix(unit_preferences_.distance);
			bc.velocity_unit = Units::velocity_unit_suffix(unit_preferences_.velocity);
			bc.temperature_unit = Units::temperature_unit_suffix(unit_preferences_.temperature);
			bc.charge_unit = Units::charge_unit_suffix(unit_preferences_.charge);
			if (body.is_spacetime_source || body.accretion_disk.enabled) {
				bc.has_disk_detail = true;
				bc.disk_detail.enabled = body.accretion_disk.enabled;
				bc.disk_detail.inner_radius_scale = body.accretion_disk.inner_radius_scale;
				bc.disk_detail.outer_radius_mass_units = body.accretion_disk.outer_radius_mass_units;
				bc.disk_detail.peak_temperature_k = body.accretion_disk.peak_temperature_k;
				bc.disk_detail.floor_temperature_k = body.accretion_disk.floor_temperature_k;
				bc.disk_detail.brightness = body.accretion_disk.brightness;
				bc.disk_detail.opacity_scale = body.accretion_disk.opacity_scale;
				bc.disk_detail.doppler_beaming_exponent = body.accretion_disk.extra_beaming_exponent;
				bc.disk_detail.color_saturation = body.accretion_disk.color_saturation;
				bc.disk_detail.edge_softness = body.accretion_disk.edge_softness;
				bc.disk_detail.temperature_exponent = body.accretion_disk.temperature_exponent;
				bc.disk_detail.zero_torque_strength = body.accretion_disk.zero_torque_strength;
				bc.disk_detail.tint_strength = body.accretion_disk.tint_strength;
				bc.disk_detail.tint = body.accretion_disk.tint;
				bc.disk_detail.rotation_speed_scale = body.accretion_disk.rotation_speed_scale;
				bc.disk_detail.ring_amplitude = body.accretion_disk.ring_amplitude;
				bc.disk_detail.ring_frequency = body.accretion_disk.ring_frequency;
				bc.disk_detail.ring_sharpness = body.accretion_disk.ring_sharpness;
				bc.disk_detail.spiral_arm_count = body.accretion_disk.spiral_arm_count;
				bc.disk_detail.spiral_amplitude = body.accretion_disk.spiral_amplitude;
				bc.disk_detail.spiral_pitch = body.accretion_disk.spiral_pitch;
				bc.disk_detail.turbulence_amplitude = body.accretion_disk.turbulence_amplitude;
				bc.disk_detail.turbulence_scale = body.accretion_disk.turbulence_scale;
				bc.disk_detail.turbulence_octaves = body.accretion_disk.turbulence_octaves;
				bc.disk_detail.radial_stretch = body.accretion_disk.radial_stretch;
				bc.disk_detail.grain_amplitude = body.accretion_disk.grain_amplitude;
				bc.disk_detail.grain_scale = body.accretion_disk.grain_scale;
				bc.disk_detail.noise_seed = body.accretion_disk.noise_seed;
			}
			{
				const auto layers = surface_layers_.get(body.id);
				for (uint32_t li = 0; li < layers.count; ++li) {
					const auto& src = layers.layers[li];
					IO::ScenarioSurfaceLayerConfig dst{};
					dst.enabled = src.enabled;
					dst.pattern = static_cast<uint32_t>(src.pattern);
					dst.blend = static_cast<uint32_t>(src.blend);
					dst.mask = static_cast<uint32_t>(src.mask);
					dst.color = {src.color[0], src.color[1], src.color[2]};
					dst.opacity = src.opacity;
					dst.scale = src.scale;
					dst.contrast = src.contrast;
					dst.threshold = src.threshold;
					dst.softness = src.softness;
					dst.mask_width = src.mask_width;
					dst.rotation_factor = src.rotation_factor;
					dst.emission = src.emission;
					dst.octaves = src.octaves;
					dst.seed = src.seed;
					bc.surface_layers.push_back(dst);
				}
			}
			{
				const auto em = body_emissions_.get(body.id);
				if (em.illuminates_others || em.color_mode != 0U || std::abs(em.self_glow_multiplier - 1.0f) > 1e-4f) {
					bc.has_emission_config = true;
					bc.emission_config.self_glow_multiplier = em.self_glow_multiplier;
					bc.emission_config.color_mode = em.color_mode;
					bc.emission_config.color = em.color;
					bc.emission_config.illuminates_others = em.illuminates_others;
					bc.emission_config.falloff_exponent = em.falloff_exponent;
					bc.emission_config.max_range = em.max_range;
				}
			}
			if (complex_bodies_.has(body.id)) {
				const auto def = complex_bodies_.get(body.id);
				bc.geometry_model = (def.source_type == Dynamics::ComplexShapeSourceType::TriangleMesh)
					? static_cast<uint32_t>(Dynamics::Body3DGeometryModel::Mesh)
					: static_cast<uint32_t>(Dynamics::Body3DGeometryModel::ProceduralComplex);
			}
			{
				const auto ext = extended_physics_.get(body.id);
				const bool has_custom_ext = ext.atmosphere.detail_level != Render::AtmosphereDetailLevel::SimpleRim
					|| ext.internal_structure.enabled
					|| ext.thermal_inertia.enabled
					|| ext.tidal_geothermal.enabled;
				if (has_custom_ext) {
					bc.has_extended_physics = true;
					bc.extended_physics.atmo_detail_level = static_cast<uint32_t>(ext.atmosphere.detail_level);
					bc.extended_physics.atmo_profile_type = static_cast<uint32_t>(ext.atmosphere.profile_type);
					bc.extended_physics.atmo_scale_height = ext.atmosphere.scale_height;
					bc.extended_physics.atmo_surface_density = ext.atmosphere.surface_density;
					bc.extended_physics.atmo_refractive_index_n0 = ext.atmosphere.refractive_index_n0;
					bc.extended_physics.atmo_rayleigh_coefficients = ext.atmosphere.rayleigh_coefficients;
					bc.extended_physics.atmo_mie_density = ext.atmosphere.mie_density;
					bc.extended_physics.atmo_mie_anisotropy = ext.atmosphere.mie_anisotropy;
					bc.extended_physics.atmo_absorption_coefficients = ext.atmosphere.absorption_coefficients;
					bc.extended_physics.atmo_adiabatic_index = ext.atmosphere.adiabatic_index;
					bc.extended_physics.internal_structure_enabled = ext.internal_structure.enabled;
					for (const auto& il : ext.internal_structure.layers) {
						IO::ScenarioBodyInternalLayerConfig dst_il{};
						dst_il.enabled = il.enabled;
						dst_il.outer_radius_fraction = il.outer_radius_fraction;
						dst_il.density_kg_m3 = il.density_kg_m3;
						dst_il.shear_modulus_pa = il.shear_modulus_pa;
						dst_il.viscosity_pa_s = il.viscosity_pa_s;
						bc.extended_physics.internal_layers.push_back(dst_il);
					}
					bc.extended_physics.thermal_inertia_enabled = ext.thermal_inertia.enabled;
					bc.extended_physics.thermal_inertia = ext.thermal_inertia.thermal_inertia;
					bc.extended_physics.surface_conductivity = ext.thermal_inertia.surface_conductivity;
					bc.extended_physics.heat_retention_factor = ext.thermal_inertia.heat_retention_factor;
					bc.extended_physics.tidal_geothermal_enabled = ext.tidal_geothermal.enabled;
					bc.extended_physics.tidal_heating_gain = ext.tidal_geothermal.heating_gain;
					bc.extended_physics.tidal_viscosity_dissipation_scale = ext.tidal_geothermal.viscosity_dissipation_scale;
					bc.extended_physics.tidal_fissure_luminescence_gain = ext.tidal_geothermal.fissure_luminescence_gain;
					bc.extended_physics.tidal_fissure_scale = ext.tidal_geothermal.fissure_scale;
					bc.extended_physics.tidal_manual_internal_heat_flux = ext.tidal_geothermal.manual_internal_heat_flux;
				}
			}
				s.bodies.push_back(bc);
			}
		}

		return s;
	}

	void save_scenario_file(
		const char* filepath,
		CommandResult& res,
		std::string_view author = "Unknown",
		std::string_view created_at = "",
		std::string_view version_tag = "1.0.0",
		std::string_view description = "",
		bool export_fits_enabled = true,
		bool export_hdf5_enabled = true,
		bool export_vtk_enabled = true,
		std::string_view export_directory = "./output",
		bool record_milestone_entry = true
	) noexcept {
		const IO::ScenarioDefinition s = build_scenario_definition(
			author, created_at, version_tag, description,
			export_fits_enabled, export_hdf5_enabled, export_vtk_enabled, export_directory
		);
		const std::string yaml_str = IO::ScenarioSerializer::to_yaml(s);
		std::ofstream out(filepath);
		if (!out.is_open()) {
			res.success = false;
			std::strncpy(res.message, "Failed to write scenario file", sizeof(res.message) - 1);
			Core::log_error(std::string("Failed to write scenario file: ") + filepath);
			return;
		}
		out << yaml_str;
		res.success = true;
		std::strncpy(res.message, "Scenario saved successfully", sizeof(res.message) - 1);
		if (record_milestone_entry) {
			Core::Diagnostics::record_milestone(std::string("scenario saved: ") + filepath);
		}
	}

	void set_physical_param(ParameterType param, double val, const char* custom_name = nullptr) noexcept {
		switch (param) {
			case ParameterType::Mass:
				params_.mass = std::max(val, 0.0);
				sync_central_body_with_system();
				break;
			case ParameterType::Spin:
				params_.spin = val;
				break;
			case ParameterType::Charge:
				params_.charge = val;
				break;
			case ParameterType::CosmologicalLambda:
				params_.cosmological_lambda = val;
				break;
			case ParameterType::WormholeThroat:
				params_.wormhole_throat = val;
				break;
			case ParameterType::WarpVelocity:
				params_.warp_velocity = val;
				break;
			case ParameterType::WarpBubbleRadius:
				params_.warp_bubble_radius = std::clamp(val, 0.5, 1000.0);
				break;
			case ParameterType::WarpWallSharpness:
				params_.warp_wall_sharpness = std::clamp(val, 0.01, 20.0);
				break;
			case ParameterType::WormholeTidalPotential:
				params_.wormhole_tidal_potential = std::clamp(val, -20.0, 20.0);
				break;
			case ParameterType::TevesCriticalAcceleration:
				params_.teves_critical_acceleration = std::clamp(val, 1.0e-9, 1.0);
				break;
			case ParameterType::QuantumGamma0:
				params_.quantum_gamma0 = std::clamp(val, 1.0e-4, 100.0);
				break;
			case ParameterType::QuantumAlphaLoop:
				params_.quantum_alpha_loop = std::clamp(val, 0.0, 50.0);
				break;
			case ParameterType::QuantumChiAnom:
				params_.quantum_chi_anom = std::clamp(val, -50.0, 50.0);
				break;
			case ParameterType::QuantumLPlanck:
				params_.quantum_l_planck = std::clamp(val, 1.0e-6, 10.0);
				break;
			case ParameterType::ProjectionMode:
				params_.projection_mode = static_cast<uint32_t>(val);
				break;
			case ParameterType::TimeFlowMode:
				params_.time_flow_mode = static_cast<uint32_t>(val);
				break;
			case ParameterType::CameraSpeed:
				camera_.speed = std::max(val, 0.001);
				params_.camera_speed = camera_.speed;
				break;
			case ParameterType::CameraFov:
				camera_.fov_deg = std::clamp(val, 5.0, 175.0);
				params_.camera_fov_deg = camera_.fov_deg;
				break;
			case ParameterType::CameraExposure:
				params_.camera_exposure = val;
				break;
			case ParameterType::TonemappingMode:
				params_.tonemapping_mode = static_cast<uint32_t>(val);
				break;
			case ParameterType::IntegrationRtol:
				params_.integration_rtol = val;
				break;
			case ParameterType::IntegrationAtol:
				params_.integration_atol = val;
				break;
			case ParameterType::IntegrationMinStep:
				params_.integration_min_step = std::clamp(val, 1e-6, 1.0);
				break;
			case ParameterType::IntegrationMaxStep:
				params_.integration_max_step = std::clamp(val, 0.01, 50.0);
				break;
			case ParameterType::IntegrationStepFactor:
				params_.integration_step_factor = std::clamp(val, 0.002, 0.5);
				break;
			case ParameterType::ResolutionScale:
				params_.resolution_scale = std::clamp(val, 0.01, 2.0);
				break;
			case ParameterType::MaxRaySteps:
				params_.max_ray_steps = static_cast<uint32_t>(std::clamp(val, 16.0, 65536.0));
				break;
			case ParameterType::PerformancePreset:
				apply_performance_preset(static_cast<uint32_t>(val));
				break;
			case ParameterType::CameraMode:
				params_.camera_mode = static_cast<uint32_t>(val);
				break;
			case ParameterType::VisualOverlays:
				params_.visual_overlays_flags = static_cast<uint32_t>(val);
				break;
			case ParameterType::SkyStarDensity:
				params_.sky_star_density = std::max(val, 0.0);
				params_.sky.star_density = params_.sky_star_density;
				break;
			case ParameterType::SkyStarBrightness:
				params_.sky_star_brightness = std::max(val, 0.0);
				params_.sky.star_brightness = params_.sky_star_brightness;
				break;
			case ParameterType::SkyNebulaIntensity:
				params_.sky_nebula_intensity = std::max(val, 0.0);
				params_.sky.nebula_intensity = params_.sky_nebula_intensity;
				break;
			case ParameterType::SkyGridOpacity:
				params_.sky_grid_opacity = std::max(val, 0.0);
				params_.sky.grid_opacity = params_.sky_grid_opacity;
				break;
			case ParameterType::SkyRotation:
				params_.sky_rotation_deg = val;
				params_.sky.orientation_yaw_deg = val;
				break;
			case ParameterType::SkyHueShift:
				params_.sky_hue_shift_deg = val;
				params_.sky.hue_shift_deg = val;
				break;
			case ParameterType::SkySaturation:
				params_.sky_saturation = std::max(val, 0.0);
				params_.sky.saturation = params_.sky_saturation;
				break;
			case ParameterType::SkyBackgroundR:
				params_.sky_background_r = std::clamp(val, Relativistic::Render::SkyBackgroundLimits::MIN_VALUE, Relativistic::Render::SkyBackgroundLimits::MAX_VALUE);
				params_.sky.background_color[0] = static_cast<float>(params_.sky_background_r);
				break;
			case ParameterType::SkyBackgroundG:
				params_.sky_background_g = std::clamp(val, Relativistic::Render::SkyBackgroundLimits::MIN_VALUE, Relativistic::Render::SkyBackgroundLimits::MAX_VALUE);
				params_.sky.background_color[1] = static_cast<float>(params_.sky_background_g);
				break;
			case ParameterType::SkyBackgroundB:
				params_.sky_background_b = std::clamp(val, Relativistic::Render::SkyBackgroundLimits::MIN_VALUE, Relativistic::Render::SkyBackgroundLimits::MAX_VALUE);
				params_.sky.background_color[2] = static_cast<float>(params_.sky_background_b);
				break;
			case ParameterType::SkyStarBrightnessVariation:
				params_.sky_star_brightness_variation = std::clamp(val, 0.0, 1.0);
				params_.sky.star_brightness_variation = params_.sky_star_brightness_variation;
				break;
			case ParameterType::SkyStarSizeVariation:
				params_.sky_star_size_variation = std::clamp(val, 0.0, 1.0);
				break;
			case ParameterType::SkyStarColorVariation:
				params_.sky_star_color_variation = std::clamp(val, 0.0, 2.0);
				params_.sky.star_color_variation = params_.sky_star_color_variation;
				break;
			case ParameterType::SkyStarTemperatureBias:
				params_.sky_star_temperature_bias = std::clamp(val, -1.0, 1.0);
				params_.sky.star_temperature_bias = params_.sky_star_temperature_bias;
				break;
			case ParameterType::SkyProceduralSeed:
				params_.sky_procedural_seed = static_cast<uint32_t>(std::max(val, 0.0));
				params_.sky.seed = params_.sky_procedural_seed;
				break;
			case ParameterType::SkyBackgroundSource:
				params_.sky_background_source = static_cast<uint32_t>(std::clamp(val, 0.0, 1.0));
				break;
			case ParameterType::SkyPanoramaId:
				params_.sky_panorama_id = static_cast<uint32_t>(std::clamp(val, 0.0, 2.0));
				break;
			case ParameterType::SkyPanoramaQuality:
				params_.sky_panorama_quality = static_cast<uint32_t>(std::clamp(val, 0.0, 2.0));
				break;
			case ParameterType::SkyGalaxyDensity:
				params_.sky_galaxy_density = std::clamp(val, 0.0, 4.0);
				params_.sky.galaxy_density = params_.sky_galaxy_density;
				break;
			case ParameterType::SkyGalaxyBrightness:
				params_.sky_galaxy_brightness = std::clamp(val, 0.0, 4.0);
				params_.sky.galaxy_brightness = params_.sky_galaxy_brightness;
				break;
			case ParameterType::SkyGalaxySizeScale:
				params_.sky_galaxy_size_scale = std::clamp(val, 0.05, 8.0);
				params_.sky.galaxy_size_scale = params_.sky_galaxy_size_scale;
				break;
			case ParameterType::SkyDustDensity:
				params_.sky_dust_density = std::clamp(val, 0.0, 4.0);
				params_.sky.dust_density = params_.sky_dust_density;
				break;
			case ParameterType::SkyDustIntensity:
				params_.sky_dust_intensity = std::clamp(val, 0.0, 4.0);
				params_.sky.dust_intensity = params_.sky_dust_intensity;
				break;
			case ParameterType::SkyDustScale:
				params_.sky_dust_scale = std::clamp(val, 0.05, 8.0);
				params_.sky.dust_scale = params_.sky_dust_scale;
				break;
			case ParameterType::SkyClusterDensity:
				params_.sky_cluster_density = std::clamp(val, 0.0, 4.0);
				params_.sky.cluster_density = params_.sky_cluster_density;
				break;
			case ParameterType::SkyClusterBrightness:
				params_.sky_cluster_brightness = std::clamp(val, 0.0, 4.0);
				params_.sky.cluster_brightness = params_.sky_cluster_brightness;
				break;
			case ParameterType::SkyClusterSizeScale:
				params_.sky_cluster_size_scale = std::clamp(val, 0.05, 8.0);
				params_.sky.cluster_size_scale = params_.sky_cluster_size_scale;
				break;
			case ParameterType::WorkDistributionMode:
				params_.work_distribution_mode = static_cast<uint32_t>(val);
				if (val > 0.5) {
					params_.visual_overlays_flags |= Relativistic::Render::RenderFlags::USE_TILED_DISTRIBUTION;
				} else {
					params_.visual_overlays_flags &= ~Relativistic::Render::RenderFlags::USE_TILED_DISTRIBUTION;
				}
				break;
			case ParameterType::ForceTextureReallocation:
				params_.force_texture_reallocation = (val > 0.5);
				if (val > 0.5) {
					params_.visual_overlays_flags |= Relativistic::Render::RenderFlags::FORCE_TEXTURE_REALLOCATION;
				} else {
					params_.visual_overlays_flags &= ~Relativistic::Render::RenderFlags::FORCE_TEXTURE_REALLOCATION;
				}
				break;
			case ParameterType::RollingAverageFrameCount:
				params_.rolling_average_frame_count = static_cast<uint32_t>(std::clamp(val, 2.0, 120.0));
				break;
			case ParameterType::RenderDistanceScale:
				params_.render_distance_scale = std::max(val, 0.0);
				break;
			case ParameterType::LodEnabled:
				params_.lod_enabled = (val > 0.5);
				break;
			case ParameterType::LodDistanceThreshold:
				params_.lod_distance_scale = std::max(val, 1.0);
				break;
			case ParameterType::LodReducedSteps:
				params_.lod_reduced_ray_steps = static_cast<uint32_t>(std::clamp(val, 16.0, 4096.0));
				break;
			case ParameterType::UseGpuCompute:
				params_.use_gpu_compute = (val > 0.5);
				break;
			case ParameterType::MotionQualityMode:
				params_.motion_quality_mode = static_cast<uint32_t>(std::clamp(val, 0.0, 4.0));
				if (params_.motion_quality_mode != static_cast<uint32_t>(MotionQualityMode::Schematic)) {
					params_.schematic_mode_enabled = user_schematic_mode_;
				}
				break;
			case ParameterType::MotionQualityScale:
				params_.motion_quality_scale = std::clamp(val, 0.05, 2.0);
				break;
			case ParameterType::StepControllerMode:
				params_.step_controller_mode = static_cast<uint32_t>(std::clamp(val, 0.0, 2.0));
				break;
			case ParameterType::SpaceSkippingEnabled:
				params_.space_skipping_enabled = (val > 0.5);
				break;
			case ParameterType::SpaceSkipRadiusScale:
				params_.space_skip_radius_scale = std::clamp(val, 5.0, 1000.0);
				break;
			case ParameterType::PoleGuardPrecisionScale:
				params_.pole_guard_precision_scale = std::clamp(val, 0.01, 10.0);
				break;
			case ParameterType::FarFieldStepScale:
				params_.far_field_step_scale = std::clamp(val, 1.0, 15.0);
				break;
			case ParameterType::SchematicModeEnabled:
				user_schematic_mode_ = (val > 0.5);
				params_.schematic_mode_enabled = user_schematic_mode_;
				break;
			case ParameterType::SchematicAllowSimulation:
				params_.schematic_allow_simulation = (val > 0.5);
				break;
			case ParameterType::PostContrast:
				params_.post_contrast = std::clamp(val, 0.1, 3.0);
				break;
			case ParameterType::PostSaturation:
				params_.post_saturation = std::clamp(val, 0.0, 3.0);
				break;
			case ParameterType::PostLift:
				params_.post_lift = std::clamp(val, -0.5, 0.5);
				break;
			case ParameterType::PostGamma:
				params_.post_gamma = std::clamp(val, 0.2, 3.0);
				break;
			case ParameterType::PostGain:
				params_.post_gain = std::clamp(val, 0.1, 3.0);
				break;
			case ParameterType::PostVignetteStrength:
				params_.post_vignette_strength = std::clamp(val, 0.0, 1.0);
				break;
			case ParameterType::PostHighlights:
				params_.post_highlights = std::clamp(val, -1.0, 1.0);
				break;
			case ParameterType::PostShadows:
				params_.post_shadows = std::clamp(val, -1.0, 1.0);
				break;
			case ParameterType::GpuPostProcessingEnabled:
				params_.gpu_post_processing_enabled = (val > 0.5);
				break;
			case ParameterType::InterlaceRenderingEnabled:
				params_.interlace_rendering_enabled = (val > 0.5);
				if (params_.interlace_rendering_enabled) {
					params_.reconstruction_mode = 0U;
				}
				break;
			case ParameterType::DynamicResolutionEnabled:
				params_.dynamic_resolution_enabled = (val > 0.5);
				break;
			case ParameterType::DynamicResolutionTargetFps:
				params_.dynamic_resolution_target_fps = std::clamp(val, 15.0, 240.0);
				break;
			case ParameterType::AdaptiveTilePrepassEnabled:
				params_.adaptive_tile_prepass_enabled = (val > 0.5);
				break;
			case ParameterType::BodyRenderLodPixelThreshold:
				params_.body_render_lod_pixel_threshold = static_cast<uint32_t>(std::clamp(val, 2.0, 64.0));
				break;
			case ParameterType::BodyShadowsEnabled:
				params_.body_shadows_enabled = (val > 0.5);
				break;
			case ParameterType::BodyAtmosphereGlobalIntensity:
				params_.body_atmosphere_global_intensity = std::clamp(val, 0.0, 3.0);
				break;
			case ParameterType::BodyRenderLowPowerMode:
				params_.body_render_low_power_mode = (val > 0.5);
				break;
			case ParameterType::BodiesOnlyRenderMode:
				params_.bodies_only_render_mode = (val > 0.5);
				break;
			case ParameterType::BodyDiskOcclusionEnabled:
				params_.body_disk_occlusion_enabled = (val > 0.5);
				break;
			case ParameterType::BodyRenderPointPixelThreshold:
				params_.body_render_point_pixel_threshold = static_cast<uint32_t>(std::clamp(val, 1.0, 16.0));
				break;
			case ParameterType::BodyNoiseOctaves:
				params_.body_noise_octaves = static_cast<uint32_t>(std::clamp(val, 1.0, 6.0));
				break;
			case ParameterType::DiskTemperatureScale:
				params_.disk_temperature_scale_k = std::clamp(val, 1000.0, 60000.0);
				params_.primary_disk.peak_temperature_k = static_cast<float>(params_.disk_temperature_scale_k);
				break;
			case ParameterType::DiskTemperatureFloor:
				params_.disk_temperature_floor_k = std::clamp(val, 0.0, 20000.0);
				params_.primary_disk.floor_temperature_k = static_cast<float>(params_.disk_temperature_floor_k);
				break;
			case ParameterType::DiskDopplerBeamingExponent:
				params_.disk_doppler_beaming_exponent = std::clamp(val, -2.0, 8.0);
				params_.primary_disk.extra_beaming_exponent = static_cast<float>(params_.disk_doppler_beaming_exponent);
				break;
			case ParameterType::DiskColorSaturation:
				params_.disk_color_saturation = std::clamp(val, 0.0, 3.0);
				params_.primary_disk.color_saturation = static_cast<float>(params_.disk_color_saturation);
				break;
			case ParameterType::LightSourceMode:
				params_.light_source_mode = std::min<uint32_t>(static_cast<uint32_t>(std::max(val, 0.0)), Relativistic::Render::kLightSourceModeCount - 1U);
				break;
			case ParameterType::LightAttenuationMode:
				params_.light_attenuation_mode = std::min<uint32_t>(static_cast<uint32_t>(std::max(val, 0.0)), Relativistic::Render::kLightAttenuationModeCount - 1U);
				break;
			case ParameterType::LightSourceBodyId:
				params_.light_source_body_id = static_cast<uint32_t>(std::max(val, 0.0));
				break;
			case ParameterType::LightIntensity:
				params_.light_intensity = std::clamp(val, 0.0, 50.0);
				break;
			case ParameterType::LightColorR:
				params_.light_color_r = std::clamp(val, 0.0, 4.0);
				break;
			case ParameterType::LightColorG:
				params_.light_color_g = std::clamp(val, 0.0, 4.0);
				break;
			case ParameterType::LightColorB:
				params_.light_color_b = std::clamp(val, 0.0, 4.0);
				break;
			case ParameterType::LightAmbient:
				params_.light_ambient = std::clamp(val, 0.0, 1.0);
				break;
			case ParameterType::LightTerminatorSoftness:
				params_.light_terminator_softness = std::clamp(val, 0.0, 1.0);
				break;
			case ParameterType::LightSpecularScale:
				params_.light_specular_scale = std::clamp(val, 0.0, 8.0);
				break;
			case ParameterType::LightDirectionAzimuth:
				params_.light_direction_azimuth_deg = std::clamp(val, -360.0, 360.0);
				break;
			case ParameterType::LightDirectionElevation:
				params_.light_direction_elevation_deg = std::clamp(val, -90.0, 90.0);
				break;
			case ParameterType::LightPositionX:
				params_.light_position_x = val;
				break;
			case ParameterType::LightPositionY:
				params_.light_position_y = val;
				break;
			case ParameterType::LightPositionZ:
				params_.light_position_z = val;
				break;
			case ParameterType::LightReferenceDistance:
				params_.light_reference_distance = std::clamp(val, 1e-3, 1.0e7);
				break;
			case ParameterType::BodyEmissionLightingEnabled:
				params_.body_emission_lighting_enabled = (val > 0.5);
				break;
			case ParameterType::BodyEmissionLightingGain:
				params_.body_emission_lighting_gain = std::clamp(val, 0.0, 1.0e5);
				break;
			case ParameterType::BodyEmissionLightingReferenceDistance:
				params_.body_emission_lighting_reference_distance = std::clamp(val, 1e-3, 1.0e7);
				break;
			case ParameterType::ConstantsPresetSelect:
				constants_engine_.apply_preset_by_index(static_cast<uint32_t>(val));
				sync_nbody_constants_with_engine();
				interaction_config_.electromagnetic.vacuum_permittivity = constants_engine_.sim_vacuum_permittivity();
				interaction_config_.electromagnetic.vacuum_permeability = constants_engine_.sim_vacuum_permeability();
				break;
			case ParameterType::ConstantSimC:
				constants_engine_.set_speed_of_light(val);
				sync_nbody_constants_with_engine();
				interaction_config_.electromagnetic.vacuum_permeability = constants_engine_.sim_vacuum_permeability();
				break;
			case ParameterType::ConstantSimG:
				constants_engine_.set_gravitational_constant(val);
				sync_nbody_constants_with_engine();
				break;
			case ParameterType::ConstantSimH:
				constants_engine_.set_planck_constant(val);
				break;
			case ParameterType::ConstantSimKB:
				constants_engine_.set_boltzmann_constant(val);
				break;
			case ParameterType::ConstantSimNA:
				constants_engine_.set_avogadro_constant(val);
				break;
			case ParameterType::ConstantSimKe:
				constants_engine_.set_coulomb_constant(val);
				interaction_config_.electromagnetic.vacuum_permittivity = constants_engine_.sim_vacuum_permittivity();
				interaction_config_.electromagnetic.vacuum_permeability = constants_engine_.sim_vacuum_permeability();
				break;
			case ParameterType::ConstantSimKcd:
				constants_engine_.set_luminous_efficacy(val);
				break;
			case ParameterType::InteractionElectricityEnabled:
				interaction_config_.electromagnetic.electricity_enabled = (val > 0.5);
				break;
			case ParameterType::InteractionMagnetismEnabled:
				interaction_config_.electromagnetic.magnetism_enabled = (val > 0.5);
				break;
			case ParameterType::InteractionVacuumPermittivity:
				interaction_config_.electromagnetic.vacuum_permittivity = std::max(val, 1e-30);
				break;
			case ParameterType::InteractionVacuumPermeability:
				interaction_config_.electromagnetic.vacuum_permeability = std::max(val, 1e-30);
				break;
			case ParameterType::InteractionCollisionsEnabled:
				interaction_config_.collisions.enabled = (val > 0.5);
				break;
			case ParameterType::InteractionCollisionResponseModel:
				interaction_config_.collisions.response_model = (val > 0.5) ? Dynamics::CollisionResponseModel::Inelastic : Dynamics::CollisionResponseModel::Elastic;
				break;
			case ParameterType::InteractionCollisionConsiderRotation:
				interaction_config_.collisions.consider_rotation = (val > 0.5);
				break;
			case ParameterType::InteractionCollisionConsiderFriction:
				interaction_config_.collisions.consider_friction = (val > 0.5);
				break;
			case ParameterType::InteractionCollisionRestitutionMultiplier:
				interaction_config_.collisions.restitution_multiplier = std::clamp(val, 0.0, 4.0);
				break;
			case ParameterType::InteractionThermodynamicsEnabled:
				interaction_config_.thermodynamics.enabled = (val > 0.5);
				break;
			case ParameterType::InteractionAmbientTemperature:
				interaction_config_.thermodynamics.ambient_temperature_kelvin = val;
				break;
			case ParameterType::InteractionRadiativeCouplingScale:
				interaction_config_.thermodynamics.radiative_coupling_scale = std::max(val, 0.0);
				break;
			case ParameterType::InteractionFragmentationEnabled:
				interaction_config_.fragmentation.enabled = (val > 0.5);
				break;
			case ParameterType::InteractionMinimumFragmentMass:
				interaction_config_.fragmentation.minimum_fragment_mass = std::max(val, 1e-12);
				break;
			case ParameterType::InteractionFragmentationMaxFragments:
				interaction_config_.fragmentation.max_fragments_per_event = static_cast<uint32_t>(std::clamp(val, 1.0, 8.0));
				break;
			case ParameterType::InteractionCollisionEnergyToIntegrityLoss:
				interaction_config_.fragmentation.collision_energy_to_integrity_loss = std::max(val, 0.0);
				break;
			case ParameterType::InteractionAnnihilationEnabled:
				interaction_config_.annihilation.enabled = (val > 0.5);
				break;
			case ParameterType::InteractionAnnihilationContactScale:
				interaction_config_.annihilation.contact_distance_scale = std::clamp(val, 0.01, 4.0);
				break;
			case ParameterType::InteractionAnnihilationRequireOppositeCharge:
				interaction_config_.annihilation.require_opposite_charge = (val > 0.5);
				break;
			case ParameterType::InteractionCollisionStiffnessScale:
				interaction_config_.collisions.contact_stiffness_scale = std::max(val, 0.0);
				break;
			case ParameterType::InteractionCollisionPositionCorrectionFactor:
				interaction_config_.collisions.position_correction_factor = std::clamp(val, 0.0, 1.0);
				break;
			case ParameterType::InteractionFragmentationTidalStressEnabled:
				interaction_config_.fragmentation.enable_tidal_stress = (val > 0.5);
				break;
			case ParameterType::InteractionFragmentationTidalStressToIntegrityLoss:
				interaction_config_.fragmentation.tidal_stress_to_integrity_loss = std::max(val, 0.0);
				break;
			case ParameterType::TickRate:
				scheduler_.set_tick_rate(val);
				break;
			case ParameterType::CameraCollisionEnabled:
				params_.camera_collision_enabled = (val > 0.5);
				break;
			case ParameterType::CameraCollisionClearance:
				params_.camera_collision_clearance = std::clamp(val, 0.0, 1.0e3);
				break;
			case ParameterType::CameraMotionLiveRefresh:
				params_.camera_motion_live_refresh = (val > 0.5);
				break;
			case ParameterType::JetEnabled:
				params_.jet.enabled = (val > 0.5);
				break;
			case ParameterType::JetLength:
				params_.jet.outer_radius_mass_units = static_cast<float>(std::clamp(val, 1.0, 2000.0));
				params_.jet.acceleration_radius_mass_units = static_cast<float>(std::clamp(val * 0.25, 1.0, 500.0));
				break;
			case ParameterType::JetOpeningAngle:
				params_.jet.footpoint_edge_deg = static_cast<float>(std::clamp(val, 0.5, 90.0));
				params_.jet.footpoint_softness_deg = static_cast<float>(std::clamp(val * 0.2, 0.1, 15.0));
				break;
			case ParameterType::JetLorentzFactor:
				params_.jet.lorentz_factor_max = static_cast<float>(std::clamp(val, 1.0, 100.0));
				break;
			case ParameterType::JetMagneticField:
				params_.jet.horizon_field_tesla = static_cast<float>(std::clamp(val, 0.0, 1.0e9));
				break;
			case ParameterType::JetPrecessionAngle:
				params_.jet.angular_velocity_variation = static_cast<float>(std::clamp(val, 0.0, 1.0));
				break;
			case ParameterType::DiskInnerRadius:
				params_.primary_disk.inner_radius_scale = static_cast<float>(std::clamp(val, 0.5, 20.0));
				params_.hydro_disk.torus_inner_radius = params_.primary_disk.inner_radius_scale * 6.0f;
				break;
			case ParameterType::DiskOuterRadius:
				params_.primary_disk.outer_radius_mass_units = static_cast<float>(std::clamp(val, 2.0, 500.0));
				params_.hydro_disk.torus_center_radius = params_.primary_disk.outer_radius_mass_units * 0.5f;
				break;
			case ParameterType::DarkMatterEnabled:
				params_.dark_matter.enabled = (val > 0.5);
				break;
			case ParameterType::DarkMatterLensing:
				params_.dark_matter.lensing_enabled = (val > 0.5);
				nbody_system_.set_external_field(resolve_dark_matter_field(nbody_system_.time()));
				break;
			case ParameterType::DarkMatterVisualization:
				params_.dark_matter.visualization_enabled = (val > 0.5);
				nbody_system_.set_external_field(resolve_dark_matter_field(nbody_system_.time()));
				break;
			case ParameterType::DarkMatterVizMode:
				params_.dark_matter.visualization_mode = static_cast<uint32_t>(std::clamp(val, 0.0, 3.0));
				nbody_system_.set_external_field(resolve_dark_matter_field(nbody_system_.time()));
				break;
			case ParameterType::DarkMatterAffectsBodies:
				params_.dark_matter.affects_bodies = (val > 0.5);
				nbody_system_.set_external_field(resolve_dark_matter_field(nbody_system_.time()));
				break;
			case ParameterType::CosmologyVoidRadius:
				params_.cosmology.ltb.void_radius = std::clamp(val, 1.0, 1.0e6);
				params_.cosmology.ltb.sanitize();
				cosmology_cache_.valid = false;
				break;
			case ParameterType::CosmologyVoidWidth:
				params_.cosmology.ltb.void_width = std::clamp(val, 0.1, 1.0e5);
				params_.cosmology.ltb.sanitize();
				cosmology_cache_.valid = false;
				break;
			case ParameterType::CosmologyHubble0:
				params_.cosmology.ltb.hubble0 = std::clamp(val, 0.001, 10.0);
				cosmology_cache_.valid = false;
				break;
			case ParameterType::CosmologyEvaporationEnabled:
				params_.cosmology.evaporation.enabled = (val > 0.5);
				break;
			case ParameterType::CosmologyEvaporationTimeAccel:
				params_.cosmology.evaporation.time_acceleration = std::max(val, 1.0);
				break;
			case ParameterType::SurfaceWalkTargetBodyId:
				params_.surface_walk_body_id = static_cast<uint32_t>(val);
				break;
			case ParameterType::SkyStarsEnabled:
				params_.sky.stars_enabled = (val > 0.5);
				params_.sync_sky_fields();
				break;
			case ParameterType::SkyGalaxiesEnabled:
				params_.sky.galaxies_enabled = (val > 0.5);
				params_.sync_sky_fields();
				break;
			case ParameterType::SkyDustEnabled:
				params_.sky.dust_enabled = (val > 0.5);
				params_.sync_sky_fields();
				break;
			case ParameterType::SkyClustersEnabled:
				params_.sky.clusters_enabled = (val > 0.5);
				params_.sync_sky_fields();
				break;
			case ParameterType::UnitDistanceSelect:
				unit_preferences_.distance = static_cast<Units::DistanceUnit>(std::clamp(val, 0.0, 9.0));
				break;
			case ParameterType::UnitVelocitySelect:
				unit_preferences_.velocity = static_cast<Units::VelocityUnit>(std::clamp(val, 0.0, 6.0));
				break;
			case ParameterType::UnitMassSelect:
				unit_preferences_.mass = static_cast<Units::MassUnit>(std::clamp(val, 0.0, 7.0));
				break;
			case ParameterType::UnitEnergySelect:
				unit_preferences_.energy = static_cast<Units::EnergyUnit>(std::clamp(val, 0.0, 7.0));
				break;
			case ParameterType::UnitTemperatureSelect:
				unit_preferences_.temperature = static_cast<Units::TemperatureUnit>(std::clamp(val, 0.0, 3.0));
				break;
			case ParameterType::UnitAngleSelect:
				unit_preferences_.angle = static_cast<Units::AngleUnit>(std::clamp(val, 0.0, 6.0));
				break;
			case ParameterType::UnitChargeSelect:
				unit_preferences_.charge = static_cast<Units::ChargeUnit>(std::clamp(val, 0.0, 5.0));
				break;
			case ParameterType::UnitCurrentSelect:
				unit_preferences_.current = static_cast<Units::CurrentUnit>(std::clamp(val, 0.0, 3.0));
				break;
			case ParameterType::UnitTimeSelect:
				unit_preferences_.time = static_cast<Units::TimeUnit>(std::clamp(val, 0.0, 7.0));
				break;
			case ParameterType::UnitAccelerationSelect:
				unit_preferences_.acceleration = static_cast<Units::AccelerationUnit>(std::clamp(val, 0.0, 4.0));
				break;
			case ParameterType::UnitDensitySelect:
				unit_preferences_.density = static_cast<Units::DensityUnit>(std::clamp(val, 0.0, 3.0));
				break;
			case ParameterType::UnitPressureSelect:
				unit_preferences_.pressure = static_cast<Units::PressureUnit>(std::clamp(val, 0.0, 6.0));
				break;
			case ParameterType::UnitPowerSelect:
				unit_preferences_.power = static_cast<Units::PowerUnit>(std::clamp(val, 0.0, 4.0));
				break;
			case ParameterType::UnitFrequencySelect:
				unit_preferences_.frequency = static_cast<Units::FrequencyUnit>(std::clamp(val, 0.0, 3.0));
				break;
			case ParameterType::UnitForceSelect:
				unit_preferences_.force = static_cast<Units::ForceUnit>(std::clamp(val, 0.0, 3.0));
				break;
			case ParameterType::UnitMagneticSelect:
				unit_preferences_.magnetic_field = static_cast<Units::MagneticFieldUnit>(std::clamp(val, 0.0, 2.0));
				break;
			case ParameterType::UnitVoltageSelect:
				unit_preferences_.voltage = static_cast<Units::VoltageUnit>(std::clamp(val, 0.0, 3.0));
				break;
			case ParameterType::UnitFrameRateSelect:
				unit_preferences_.frame_rate = static_cast<Units::FrameRateUnit>(std::clamp(val, 0.0, 3.0));
				break;
			case ParameterType::CoordDefaultSelect:
				coordinate_preferences_.widget_default = Observer::coordinate_system_from_index(static_cast<uint32_t>(val));
				break;
			case ParameterType::PrecisionMode:
				set_physical_param(ParameterType::Custom, static_cast<double>(std::clamp(static_cast<int>(val + 0.5), 0, 2)), "precision_mode");
				break;
			case ParameterType::CpuFallbackDuringGpuCompile:
				params_.cpu_fallback_during_gpu_compile = (val > 0.5);
				set_physical_param(ParameterType::Custom, params_.cpu_fallback_during_gpu_compile ? 1.0 : 0.0, "cpu_fallback_during_gpu_compile");
				break;
			case ParameterType::AsyncPboStreamingEnabled:
				params_.async_pbo_streaming_enabled = (val > 0.5);
				if (params_.async_pbo_streaming_enabled) {
					params_.visual_overlays_flags |= Relativistic::Render::RenderFlags::ASYNC_PBO_STREAMING;
				} else {
					params_.visual_overlays_flags &= ~Relativistic::Render::RenderFlags::ASYNC_PBO_STREAMING;
				}
				break;
			case ParameterType::AsyncPboRingDepth:
				params_.async_pbo_ring_depth = static_cast<uint32_t>(std::clamp(val, 2.0, 3.0));
				break;
			case ParameterType::GpuBandPipelineDepth:
				params_.gpu_band_pipeline_depth = static_cast<uint32_t>(std::clamp(val, 1.0, 3.0));
				break;
			case ParameterType::MultiGpuEnabled:
				params_.multi_gpu_enabled = (val > 0.5);
				break;
			case ParameterType::MultiGpuLoadBalanceSmoothing:
				params_.multi_gpu_load_balance_smoothing = std::clamp(val, 0.0, 0.95);
				break;
			case ParameterType::ReconstructionMode:
				params_.reconstruction_mode = static_cast<uint32_t>(std::clamp(val, 0.0, 2.0));
				if (params_.reconstruction_mode != 0U) {
					params_.interlace_rendering_enabled = false;
				}
				break;
			case ParameterType::DiscontinuityBlendThreshold:
				params_.discontinuity_blend_threshold = std::clamp(val, 0.01, 2.0);
				break;
			case ParameterType::SpectralLutEnabled:
				params_.spectral_lut_enabled = (val > 0.5);
				break;
			case ParameterType::SpectralLutSize:
				params_.spectral_lut_size = Render::AccretionDiskModel::sanitize_lut_size(static_cast<uint32_t>(std::max(val, 0.0) + 0.5));
				break;
			case ParameterType::SkyCacheEnabled:
				params_.sky_cache_enabled = (val > 0.5);
				break;
			case ParameterType::SkyCacheResolution:
				params_.sky_cache_resolution = static_cast<uint32_t>(std::clamp(val, 0.0, 3.0));
				break;
			case ParameterType::PrepassDistanceThresholdRh:
				params_.prepass_distance_threshold_rh = std::clamp(val, 20.0, 2000.0);
				break;
			case ParameterType::PrepassImpactMarginRh:
				params_.prepass_impact_margin_rh = std::clamp(val, 20.0, 2000.0);
				break;
			case ParameterType::AsyncUiDiagnostics:
				params_.async_ui_diagnostics = (val > 0.5);
				break;
			case ParameterType::DiagnosticsUpdateRateHz:
				params_.diagnostics_update_rate_hz = (val <= 0.0) ? 0.0 : std::clamp(val, 1.0, 60.0);
				break;
			case ParameterType::BodyBvhEnabled:
				params_.body_bvh_enabled = (val > 0.5);
				break;
			case ParameterType::BodyBvhMinBodies:
				params_.body_bvh_min_bodies = static_cast<uint32_t>(std::clamp(val, 2.0, 64.0));
				break;
			case ParameterType::CpuAnalyticChristoffel:
				params_.cpu_analytic_christoffel = (val > 0.5);
				break;
			case ParameterType::SimdPipelineEnabled:
				if (val > 0.5) {
					params_.visual_overlays_flags &= ~Relativistic::Render::RenderFlags::USE_SCALAR_PIPELINE;
				} else {
					params_.visual_overlays_flags |= Relativistic::Render::RenderFlags::USE_SCALAR_PIPELINE;
				}
				break;
			case ParameterType::PersistentThreadPoolEnabled:
				if (val > 0.5) {
					params_.visual_overlays_flags &= ~Relativistic::Render::RenderFlags::USE_PER_FRAME_THREADS;
				} else {
					params_.visual_overlays_flags |= Relativistic::Render::RenderFlags::USE_PER_FRAME_THREADS;
				}
				break;
			case ParameterType::ComplexRenderMode:
				params_.complex_render_mode = static_cast<uint32_t>(std::clamp(val, 0.0, 3.0));
				break;
			case ParameterType::ComplexNormalQuality:
				params_.complex_normal_quality = static_cast<uint32_t>(std::clamp(val, 0.0, 2.0));
				break;
			case ParameterType::ComplexMaxRaymarchSteps:
				params_.complex_max_raymarch_steps = static_cast<uint32_t>(std::clamp(val, 8.0, 32.0));
				break;
			case ParameterType::ComplexStepRelaxation:
				params_.complex_step_relaxation = std::clamp(val, 0.2, 1.0);
				break;
			case ParameterType::ComplexHitEpsilon:
				params_.complex_hit_epsilon = std::clamp(val, 0.0001, 0.05);
				break;
			case ParameterType::ComplexLodFullPixelThreshold:
				params_.complex_lod_full_pixel_threshold = static_cast<uint32_t>(std::clamp(val, 4.0, 256.0));
				break;
			case ParameterType::ComplexLodProxyPixelThreshold:
				params_.complex_lod_proxy_pixel_threshold = static_cast<uint32_t>(std::clamp(val, 1.0, 64.0));
				break;
			case ParameterType::ComplexCastShadows:
				params_.complex_cast_shadows = (val > 0.5);
				break;
			case ParameterType::InteractionComplexCollisionAutoSimplify:
				complex_collision_config_.auto_simplify_enabled = (val > 0.5);
				nbody_system_.set_complex_collision_config(complex_collision_config_);
				break;
			case ParameterType::InteractionComplexCollisionAutoThreshold:
				complex_collision_config_.auto_simplify_threshold = static_cast<uint32_t>(std::clamp(val, 2.0, 1024.0));
				nbody_system_.set_complex_collision_config(complex_collision_config_);
				break;
			case ParameterType::InteractionComplexCollisionSimplifiedMode:
				complex_collision_config_.simplified_mode = static_cast<Dynamics::ComplexCollisionMode>(std::clamp(static_cast<int>(val + 0.5), 1, 2));
				nbody_system_.set_complex_collision_config(complex_collision_config_);
				break;
			case ParameterType::InteractionComplexCollisionManualMode:
				complex_collision_config_.manual_mode = static_cast<Dynamics::ComplexCollisionMode>(std::clamp(static_cast<int>(val + 0.5), 0, 2));
				nbody_system_.set_complex_collision_config(complex_collision_config_);
				break;
			case ParameterType::Custom:
				if (custom_name != nullptr && custom_name[0] != '\0') {
					if (std::strncmp(custom_name, "sky_cache_enabled", sizeof(CustomParameterEntry::name)) == 0) {
						params_.sky_cache_enabled = (val > 0.5);
					} else if (std::strncmp(custom_name, "sky_cache_resolution", sizeof(CustomParameterEntry::name)) == 0) {
						params_.sky_cache_resolution = static_cast<uint32_t>(std::clamp(val, 0.0, 3.0));
					} else if (std::strncmp(custom_name, "async_pbo_streaming_enabled", sizeof(CustomParameterEntry::name)) == 0) {
						params_.async_pbo_streaming_enabled = (val > 0.5);
						if (params_.async_pbo_streaming_enabled) {
							params_.visual_overlays_flags |= Relativistic::Render::RenderFlags::ASYNC_PBO_STREAMING;
						} else {
							params_.visual_overlays_flags &= ~Relativistic::Render::RenderFlags::ASYNC_PBO_STREAMING;
						}
					} else if (std::strncmp(custom_name, "async_pbo_ring_depth", sizeof(CustomParameterEntry::name)) == 0) {
						params_.async_pbo_ring_depth = static_cast<uint32_t>(std::clamp(val, 2.0, 3.0));
					} else if (std::strncmp(custom_name, "gpu_band_pipeline_depth", sizeof(CustomParameterEntry::name)) == 0) {
						params_.gpu_band_pipeline_depth = static_cast<uint32_t>(std::clamp(val, 1.0, 3.0));
					} else if (std::strncmp(custom_name, "multi_gpu_enabled", sizeof(CustomParameterEntry::name)) == 0) {
						params_.multi_gpu_enabled = (val > 0.5);
					} else if (std::strncmp(custom_name, "multi_gpu_load_balance_smoothing", sizeof(CustomParameterEntry::name)) == 0) {
						params_.multi_gpu_load_balance_smoothing = std::clamp(val, 0.0, 0.95);
					} else if (std::strncmp(custom_name, "reconstruction_mode", sizeof(CustomParameterEntry::name)) == 0) {
						params_.reconstruction_mode = static_cast<uint32_t>(std::clamp(val, 0.0, 2.0));
						if (params_.reconstruction_mode != 0U) {
							params_.interlace_rendering_enabled = false;
						}
					} else if (std::strncmp(custom_name, "discontinuity_blend_threshold", sizeof(CustomParameterEntry::name)) == 0) {
						params_.discontinuity_blend_threshold = std::clamp(val, 0.01, 2.0);
					} else if (std::strncmp(custom_name, "spectral_lut_enabled", sizeof(CustomParameterEntry::name)) == 0) {
						params_.spectral_lut_enabled = (val > 0.5);
					} else if (std::strncmp(custom_name, "spectral_lut_size", sizeof(CustomParameterEntry::name)) == 0) {
						params_.spectral_lut_size = Render::AccretionDiskModel::sanitize_lut_size(static_cast<uint32_t>(std::max(val, 0.0) + 0.5));
					} else if (std::strncmp(custom_name, "prepass_distance_threshold_rh", sizeof(CustomParameterEntry::name)) == 0) {
						params_.prepass_distance_threshold_rh = std::clamp(val, 20.0, 2000.0);
					} else if (std::strncmp(custom_name, "prepass_impact_margin_rh", sizeof(CustomParameterEntry::name)) == 0) {
						params_.prepass_impact_margin_rh = std::clamp(val, 20.0, 2000.0);
					} else if (std::strncmp(custom_name, "async_ui_diagnostics", sizeof(CustomParameterEntry::name)) == 0) {
						params_.async_ui_diagnostics = (val > 0.5);
					} else if (std::strncmp(custom_name, "diagnostics_update_rate_hz", sizeof(CustomParameterEntry::name)) == 0) {
						params_.diagnostics_update_rate_hz = (val <= 0.0) ? 0.0 : std::clamp(val, 1.0, 60.0);
					} else if (std::strncmp(custom_name, "body_bvh_enabled", sizeof(CustomParameterEntry::name)) == 0) {
						params_.body_bvh_enabled = (val > 0.5);
					} else if (std::strncmp(custom_name, "body_bvh_min_bodies", sizeof(CustomParameterEntry::name)) == 0) {
						params_.body_bvh_min_bodies = static_cast<uint32_t>(std::clamp(val, 2.0, 64.0));
					} else if (std::strncmp(custom_name, "cpu_analytic_christoffel", sizeof(CustomParameterEntry::name)) == 0) {
						params_.cpu_analytic_christoffel = (val > 0.5);
					} else if (std::strncmp(custom_name, "gpu_persistent_queue_enabled", sizeof(CustomParameterEntry::name)) == 0) {
						params_.gpu_persistent_queue_enabled = (val > 0.5);
					} else if (std::strncmp(custom_name, "gpu_persistent_tile_size", sizeof(CustomParameterEntry::name)) == 0) {
						params_.gpu_persistent_tile_size = (static_cast<uint32_t>(std::max(val, 0.0) + 0.5) == 8U) ? 8U : 16U;
					} else if (std::strncmp(custom_name, "gpu_specialized_pipelines", sizeof(CustomParameterEntry::name)) == 0) {
						params_.gpu_specialized_pipelines = (val > 0.5);
					} else if (std::strncmp(custom_name, "shader_optimization_level", sizeof(CustomParameterEntry::name)) == 0) {
						params_.shader_optimization_level = static_cast<uint32_t>(std::clamp(val, 0.0, 2.0));
					} else if (std::strncmp(custom_name, "shader_max_archived_per_precision", sizeof(CustomParameterEntry::name)) == 0) {
						params_.shader_max_archived_per_precision = static_cast<uint32_t>(std::clamp(val, 1.0, 20.0));
					} else if (std::strncmp(custom_name, "motion_target_fps", sizeof(CustomParameterEntry::name)) == 0) {
						params_.motion_target_fps = std::clamp(val, 15.0, 240.0);
					} else if (std::strncmp(custom_name, "motion_min_scale", sizeof(CustomParameterEntry::name)) == 0) {
						params_.motion_min_scale = std::clamp(val, 0.10, 1.0);
						if (params_.motion_max_scale < params_.motion_min_scale) {
							params_.motion_max_scale = params_.motion_min_scale;
						}
					} else if (std::strncmp(custom_name, "motion_max_scale", sizeof(CustomParameterEntry::name)) == 0) {
						params_.motion_max_scale = std::clamp(val, 0.25, 1.0);
						if (params_.motion_min_scale > params_.motion_max_scale) {
							params_.motion_min_scale = params_.motion_max_scale;
						}
					} else if (std::strncmp(custom_name, "motion_stability_smoothing", sizeof(CustomParameterEntry::name)) == 0) {
						params_.motion_stability_smoothing = std::clamp(val, 0.0, 0.98);
					} else if (std::strncmp(custom_name, "motion_step_budget_scale", sizeof(CustomParameterEntry::name)) == 0) {
						params_.motion_step_budget_scale = std::clamp(val, 0.20, 1.0);
					} else if (std::strncmp(custom_name, "motion_settle_delay_ms", sizeof(CustomParameterEntry::name)) == 0) {
						params_.motion_settle_delay_ms = std::clamp(val, 0.0, 1000.0);
					} else if (std::strncmp(custom_name, "motion_recovery_rate", sizeof(CustomParameterEntry::name)) == 0) {
						params_.motion_recovery_rate = std::clamp(val, 0.5, 10.0);
					} else if (std::strncmp(custom_name, "motion_prefer_checkerboard", sizeof(CustomParameterEntry::name)) == 0) {
						params_.motion_prefer_checkerboard = (val > 0.5);
					}
					for (auto& entry : custom_params_) {
						if (entry.active && std::strncmp(entry.name, custom_name, sizeof(entry.name)) == 0) {
							entry.value = val;
							return;
						}
					}
					for (auto& entry : custom_params_) {
						if (!entry.active) {
							entry.active = true;
							std::strncpy(entry.name, custom_name, sizeof(entry.name) - 1);
							entry.value = val;
							return;
						}
					}
				}
				break;
			default:
				break;
		}
	}

	[[nodiscard]] double get_custom_param(std::string_view name, double fallback = 0.0) const noexcept {
		for (const auto& entry : custom_params_) {
			if (entry.active && name == entry.name) {
				return entry.value;
			}
		}
		return fallback;
	}

	[[nodiscard]] constexpr Scheduler<double>& scheduler() noexcept {
		return scheduler_;
	}

	[[nodiscard]] constexpr const Scheduler<double>& scheduler() const noexcept {
		return scheduler_;
	}

	[[nodiscard]] constexpr const PhysicalParameters& parameters() const noexcept {
		return params_;
	}

	[[nodiscard]] constexpr PhysicalParameters& parameters() noexcept {
		return params_;
	}

	[[nodiscard]] constexpr const CameraState& camera() const noexcept {
		return camera_;
	}

	[[nodiscard]] constexpr CameraState& camera() noexcept {
		return camera_;
	}

	[[nodiscard]] constexpr const CameraState& home_camera() const noexcept {
		return home_camera_;
	}

	[[nodiscard]] constexpr CameraState& home_camera() noexcept {
		return home_camera_;
	}

	[[nodiscard]] Dynamics::BodySurfaceLayerRegistry& surface_layers() noexcept {
		return surface_layers_;
	}

	[[nodiscard]] const Dynamics::BodySurfaceLayerRegistry& surface_layers() const noexcept {
		return surface_layers_;
	}

	[[nodiscard]] Render::BodyEmissionRegistry& body_emissions() noexcept {
		return body_emissions_;
	}

	[[nodiscard]] const Render::BodyEmissionRegistry& body_emissions() const noexcept {
		return body_emissions_;
	}

	[[nodiscard]] Render::BodyExtendedPhysicsRegistry& extended_physics() noexcept {
		return extended_physics_;
	}

	[[nodiscard]] const Render::BodyExtendedPhysicsRegistry& extended_physics() const noexcept {
		return extended_physics_;
	}

	[[nodiscard]] Render::BodyColorPaletteRegistry& color_palettes() noexcept {
		return color_palettes_;
	}

	[[nodiscard]] const Render::BodyColorPaletteRegistry& color_palettes() const noexcept {
		return color_palettes_;
	}

	[[nodiscard]] Dynamics::ComplexBodyRegistry& complex_bodies() noexcept {
		return complex_bodies_;
	}

	[[nodiscard]] const Dynamics::ComplexBodyRegistry& complex_bodies() const noexcept {
		return complex_bodies_;
	}

	[[nodiscard]] Dynamics::ComplexShapeModifiersRegistry& complex_modifiers() noexcept {
		return complex_modifiers_;
	}

	[[nodiscard]] const Dynamics::ComplexShapeModifiersRegistry& complex_modifiers() const noexcept {
		return complex_modifiers_;
	}

	[[nodiscard]] Render::ComplexSceneGpuData build_gpu_complex_scene() const {
		Render::ComplexSceneGpuData scene;
		scene.version = complex_bodies_.version();
		if (complex_bodies_.empty()) {
			return scene;
		}
		std::lock_guard<std::recursive_mutex> bodies_lock(nbody_system_.bodies_mutex());
		for (const auto& b : nbody_system_.bodies()) {
			if (!b.enabled) continue;
			const auto def = complex_bodies_.get(b.id);
			if (!def.enabled) continue;
			Render::GpuComplexShape shape{};
			shape.source_type = static_cast<uint32_t>(def.source_type);
			shape.formula = static_cast<uint32_t>(def.formula);
			shape.render_mode = std::min(params_.complex_render_mode, 3U);
			shape.normal_quality = std::min(params_.complex_normal_quality, 2U);
			shape.axis_scale_x = def.axis_scales[0];
			shape.axis_scale_y = def.axis_scales[1];
			shape.axis_scale_z = def.axis_scales[2];
			shape.displacement_amplitude = def.displacement_amplitude;
			shape.noise_frequency = def.noise_frequency;
			shape.noise_octaves = def.noise_octaves;
			shape.roughness = def.roughness;
			shape.crater_density = def.crater_density;
			shape.crater_depth = def.crater_depth;
			shape.sharpness = def.sharpness;
			shape.secondary_param = def.secondary_param;
			shape.tertiary_param = def.tertiary_param;
			shape.seed = def.seed;
			shape.max_raymarch_steps = std::clamp(params_.complex_max_raymarch_steps, 8U, 32U);
			shape.step_relaxation = static_cast<float>(std::clamp(params_.complex_step_relaxation, 0.2, 1.0));
			shape.hit_epsilon = static_cast<float>(std::clamp(params_.complex_hit_epsilon, 0.0001, 0.05));
			shape.lod_full_pixel_threshold = std::clamp(params_.complex_lod_full_pixel_threshold, 4U, 256U);
			shape.lod_proxy_pixel_threshold = std::clamp(params_.complex_lod_proxy_pixel_threshold, 1U, 64U);
			shape.bound_radius = def.bounding_radius();
			shape.cast_complex_shadows = params_.complex_cast_shadows ? 1U : 0U;
			complex_modifiers_.apply_to(b.id, shape);
			if (def.source_type == Dynamics::ComplexShapeSourceType::TriangleMesh && !def.mesh.empty()) {
				Render::ComplexBodyRaytracer::append_mesh_bvh(
					def.mesh, scene.triangles, scene.bvh_nodes, shape.mesh_bvh_root, shape.mesh_triangle_count
				);
			}
			scene.shapes.push_back(shape);
		}
		return scene;
	}

	void refresh_body_extended_physics(const Dynamics::PostNewtonianBody& b, Render::BodyExtendedPhysicsConfig& ext) const noexcept {
		const double g_sim = constants_engine_.sim_gravitational_constant();
		const double m_scale = constants_engine_.mass_scale();
		const double l_scale = constants_engine_.length_scale();
		ext.cached_metrics = ext.internal_structure.compute_metrics(b.mass * m_scale, b.radius * l_scale);
		const double effective_spin = (std::abs(b.rotation_speed_3d) > 1.0e-9f) ? static_cast<double>(b.rotation_speed_3d) : b.rotation_speed;
		ext.computed_phase_lag_rad = ext.thermal_inertia.compute_phase_lag_rad(effective_spin);
		if (ext.tidal_geothermal.enabled) {
			double raw_forcing = 0.0;
			if (has_primary_black_hole() && params_.mass > 0.0) {
				const double d = std::sqrt(b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2]);
				raw_forcing += Dynamics::TidalGeothermalConfig::compute_perturber_forcing(
					b.radius, b.speed(), d, params_.mass,
					ext.cached_metrics.tidal_love_number_k2, ext.cached_metrics.tidal_quality_factor_q, g_sim, b.mass
				);
			}
			std::lock_guard<std::recursive_mutex> lock(nbody_system_.bodies_mutex());
			for (const auto& other : nbody_system_.bodies()) {
				if (!other.enabled || other.id == b.id || !(other.mass > 0.0)) continue;
				const double dx = b.position[0] - other.position[0];
				const double dy = b.position[1] - other.position[1];
				const double dz = b.position[2] - other.position[2];
				const double d_other = std::sqrt(dx * dx + dy * dy + dz * dz);
				const double dvx = b.velocity[0] - other.velocity[0];
				const double dvy = b.velocity[1] - other.velocity[1];
				const double dvz = b.velocity[2] - other.velocity[2];
				const double v_rel = std::sqrt(dvx * dvx + dvy * dvy + dvz * dvz);
				raw_forcing += Dynamics::TidalGeothermalConfig::compute_perturber_forcing(
					b.radius, v_rel, d_other, other.mass,
					ext.cached_metrics.tidal_love_number_k2, ext.cached_metrics.tidal_quality_factor_q, g_sim, b.mass
				);
			}
			ext.computed_tidal_heating = ext.tidal_geothermal.normalize_tidal_heating(raw_forcing);
		} else {
			ext.computed_tidal_heating = 0.0;
		}
	}

	void refresh_all_extended_physics(double dt = 0.0) noexcept {
		std::lock_guard<std::recursive_mutex> lock(nbody_system_.bodies_mutex());
		for (auto& b : nbody_system_.bodies()) {
			if (!b.enabled || b.is_spacetime_source) continue;
			auto ext = extended_physics_.get(b.id);
			if (ext.internal_structure.enabled || ext.thermal_inertia.enabled || ext.tidal_geothermal.enabled || ext.applied_tidal_temperature_delta_k > 0.0) {
				refresh_body_extended_physics(b, ext);
				if (dt > 0.0) {
					if (ext.tidal_geothermal.enabled) {
						const double target_delta = ext.computed_tidal_heating * 180.0;
						const double inertia_tau = ext.thermal_inertia.enabled ? (0.5 + 4.0 * ext.thermal_inertia.thermal_inertia) : 1.0;
						const double alpha = 1.0 - std::exp(-dt * 0.25 / std::max(inertia_tau, 0.1));
						const double next_delta = ext.applied_tidal_temperature_delta_k + alpha * (target_delta - ext.applied_tidal_temperature_delta_k);
						b.temperature = std::max(0.0, b.temperature + (next_delta - ext.applied_tidal_temperature_delta_k));
						ext.applied_tidal_temperature_delta_k = next_delta;
					} else if (ext.applied_tidal_temperature_delta_k > 0.0) {
						b.temperature = std::max(0.0, b.temperature - ext.applied_tidal_temperature_delta_k);
						ext.applied_tidal_temperature_delta_k = 0.0;
					}
				}
				extended_physics_.set(b.id, ext);
			}
		}
	}

	[[nodiscard]] Relativistic::Render::GpuBodyData make_gpu_body_data_base(const Dynamics::PostNewtonianBody& body) const {
		Relativistic::Render::GpuBodyData data = body.to_gpu_body_data();
		surface_layers_.apply_to(body.id, data);
		body_emissions_.apply_to(body.id, data);
		extended_physics_.apply_to(body.id, data);
		color_palettes_.apply_to(body.id, data);
		return data;
	}

	[[nodiscard]] Relativistic::Render::GpuBodyData make_gpu_body_data(const Dynamics::PostNewtonianBody& body) const {
		Relativistic::Render::GpuBodyData data = make_gpu_body_data_base(body);
		if (body.enabled && !complex_bodies_.empty() && complex_bodies_.get(body.id).enabled) {
			std::lock_guard<std::recursive_mutex> bodies_lock(nbody_system_.bodies_mutex());
			uint32_t idx = 0U;
			for (const auto& b : nbody_system_.bodies()) {
				if (!b.enabled) continue;
				if (b.id == body.id) {
					data.complex_shape_index = idx;
					data.complex_render_flags = 1U;
					break;
				}
				if (complex_bodies_.get(b.id).enabled) {
					++idx;
				}
			}
		}
		return data;
	}

	[[nodiscard]] Relativistic::Render::GpuBodyData make_gpu_body_data(const Dynamics::PostNewtonianBody& body, uint32_t& complex_cursor) const {
		Relativistic::Render::GpuBodyData data = make_gpu_body_data_base(body);
		if (body.enabled && !complex_bodies_.empty() && complex_bodies_.get(body.id).enabled) {
			data.complex_shape_index = complex_cursor++;
			data.complex_render_flags = 1U;
		}
		return data;
	}

	[[nodiscard]] Dynamics::PostNewtonianSystem& nbody_system() noexcept {
		return nbody_system_;
	}

	[[nodiscard]] const Dynamics::PostNewtonianSystem& nbody_system() const noexcept {
		return nbody_system_;
	}

	[[nodiscard]] PerformanceProfiler& profiler() noexcept {
		return profiler_;
	}

	[[nodiscard]] const PerformanceProfiler& profiler() const noexcept {
		return profiler_;
	}

	[[nodiscard]] PerformanceAutoTuner& auto_tuner() noexcept {
		return auto_tuner_;
	}

	[[nodiscard]] const PerformanceAutoTuner& auto_tuner() const noexcept {
		return auto_tuner_;
	}

	[[nodiscard]] Render::CameraMotionController& motion_controller() noexcept {
		return motion_controller_;
	}

	[[nodiscard]] const Render::CameraMotionController& motion_controller() const noexcept {
		return motion_controller_;
	}

	void report_render_frame_time_ms(double frame_time_ms) const noexcept {
		if (std::isfinite(frame_time_ms) && frame_time_ms > 0.0) {
			motion_last_frame_ms_ = frame_time_ms;
		}
	}

	[[nodiscard]] bool user_schematic_mode() const noexcept {
		return user_schematic_mode_;
	}

	void set_user_schematic_mode(bool enabled) noexcept {
		user_schematic_mode_ = enabled;
		if (params_.motion_quality_mode != static_cast<uint32_t>(MotionQualityMode::Schematic)) {
			params_.schematic_mode_enabled = enabled;
		} else {
			update_motion_schematic_state(false);
		}
	}

	[[nodiscard]] bool is_motion_schematic_active() const noexcept {
		return params_.motion_quality_mode == static_cast<uint32_t>(MotionQualityMode::Schematic)
			&& params_.schematic_mode_enabled
			&& !user_schematic_mode_;
	}

	[[nodiscard]] Render::CameraMotionOutput evaluate_motion_quality(
		bool camera_moving_now,
		double last_frame_time_ms,
		double delta_seconds
	) const noexcept {
		Render::CameraMotionConfig cfg{};
		cfg.mode = params_.motion_quality_mode;
		cfg.base_resolution_scale = params_.resolution_scale;
		cfg.base_max_ray_steps = params_.max_ray_steps;
		cfg.fixed_motion_scale = params_.motion_quality_scale;
		cfg.target_fps = params_.motion_target_fps;
		cfg.min_relative_scale = params_.motion_min_scale;
		cfg.max_relative_scale = params_.motion_max_scale;
		cfg.stability_smoothing = params_.motion_stability_smoothing;
		cfg.step_budget_scale = params_.motion_step_budget_scale;
		cfg.settle_delay_ms = params_.motion_settle_delay_ms;
		cfg.recovery_rate = params_.motion_recovery_rate;
		cfg.prefer_checkerboard = params_.motion_prefer_checkerboard;
		cfg.interlace_enabled = params_.interlace_rendering_enabled;
		cfg.base_reconstruction_mode = params_.reconstruction_mode;
		cfg.user_schematic_mode = user_schematic_mode_;
		return motion_controller_.update(cfg, camera_moving_now, last_frame_time_ms, delta_seconds);
	}

	[[nodiscard]] PerformanceProfileSettings capture_performance_profile() const noexcept {
		PerformanceProfileSettings s{};
		s.resolution_scale = params_.resolution_scale;
		s.max_ray_steps = params_.max_ray_steps;
		s.precision_mode = static_cast<uint32_t>(std::clamp(static_cast<int>(get_custom_param("precision_mode", 0.0) + 0.5), 0, 2));
		s.pixel_filter = params_.viewport_display.pixel_filter;
		s.simd_pipeline = (params_.visual_overlays_flags & Render::RenderFlags::USE_SCALAR_PIPELINE) == 0U;
		s.persistent_thread_pool = (params_.visual_overlays_flags & Render::RenderFlags::USE_PER_FRAME_THREADS) == 0U;
		s.tiled_distribution = (params_.visual_overlays_flags & Render::RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
		s.render_distance_scale = params_.render_distance_scale;
		s.lod_enabled = params_.lod_enabled;
		s.lod_distance_scale = params_.lod_distance_scale;
		s.lod_reduced_ray_steps = params_.lod_reduced_ray_steps;
		s.space_skipping_enabled = params_.space_skipping_enabled;
		s.space_skip_radius_scale = params_.space_skip_radius_scale;
		s.pole_guard_precision_scale = params_.pole_guard_precision_scale;
		s.far_field_step_scale = params_.far_field_step_scale;
		s.force_texture_reallocation = (params_.visual_overlays_flags & Render::RenderFlags::FORCE_TEXTURE_REALLOCATION) != 0U;
		s.dynamic_resolution_enabled = params_.dynamic_resolution_enabled;
		s.dynamic_resolution_target_fps = params_.dynamic_resolution_target_fps;
		s.adaptive_tile_prepass_enabled = params_.adaptive_tile_prepass_enabled;
		s.interlace_rendering_enabled = params_.interlace_rendering_enabled;
		s.use_gpu_compute = params_.use_gpu_compute;
		s.motion_quality_mode = params_.motion_quality_mode;
		s.motion_quality_scale = params_.motion_quality_scale;
		s.camera_motion_live_refresh = params_.camera_motion_live_refresh;
		s.step_controller_mode = params_.step_controller_mode;
		s.integration_rtol = params_.integration_rtol;
		s.integration_atol = params_.integration_atol;
		s.body_render_lod_pixel_threshold = params_.body_render_lod_pixel_threshold;
		s.body_render_point_pixel_threshold = params_.body_render_point_pixel_threshold;
		s.body_noise_octaves = params_.body_noise_octaves;
		s.body_render_low_power_mode = params_.body_render_low_power_mode;
		s.body_shadows_enabled = params_.body_shadows_enabled;
		s.body_disk_occlusion_enabled = params_.body_disk_occlusion_enabled;
		s.body_atmosphere_global_intensity = params_.body_atmosphere_global_intensity;
		s.body_lighting_detail = params_.body_lighting_detail;
		s.body_shadow_caster_limit = params_.body_shadow_caster_limit;
		s.body_emission_source_limit = params_.body_emission_source_limit;
		s.async_pbo_streaming_enabled = params_.async_pbo_streaming_enabled;
		s.async_pbo_ring_depth = params_.async_pbo_ring_depth;
		s.gpu_band_pipeline_depth = params_.gpu_band_pipeline_depth;
		s.multi_gpu_enabled = params_.multi_gpu_enabled;
		s.multi_gpu_load_balance_smoothing = params_.multi_gpu_load_balance_smoothing;
		s.reconstruction_mode = params_.reconstruction_mode;
		s.discontinuity_blend_threshold = params_.discontinuity_blend_threshold;
		s.spectral_lut_enabled = params_.spectral_lut_enabled;
		s.spectral_lut_size = params_.spectral_lut_size;
		s.sky_cache_enabled = params_.sky_cache_enabled;
		s.sky_cache_resolution = params_.sky_cache_resolution;
		s.prepass_distance_threshold_rh = params_.prepass_distance_threshold_rh;
		s.prepass_impact_margin_rh = params_.prepass_impact_margin_rh;
		s.async_ui_diagnostics = params_.async_ui_diagnostics;
		s.diagnostics_update_rate_hz = params_.diagnostics_update_rate_hz;
		s.body_bvh_enabled = params_.body_bvh_enabled;
		s.body_bvh_min_bodies = params_.body_bvh_min_bodies;
		s.cpu_analytic_christoffel = params_.cpu_analytic_christoffel;
		s.gpu_post_processing_enabled = params_.gpu_post_processing_enabled;
		s.cpu_fallback_during_gpu_compile = params_.cpu_fallback_during_gpu_compile;
		s.rolling_average_frame_count = params_.rolling_average_frame_count;
		s.complex_render_mode = params_.complex_render_mode;
		s.complex_normal_quality = params_.complex_normal_quality;
		s.complex_max_raymarch_steps = params_.complex_max_raymarch_steps;
		s.complex_step_relaxation = params_.complex_step_relaxation;
		s.complex_hit_epsilon = params_.complex_hit_epsilon;
		s.complex_lod_full_pixel_threshold = params_.complex_lod_full_pixel_threshold;
		s.complex_lod_proxy_pixel_threshold = params_.complex_lod_proxy_pixel_threshold;
		s.complex_cast_shadows = params_.complex_cast_shadows;
		return s;
	}

	void apply_performance_profile(const PerformanceProfileSettings& s) noexcept {
		params_.resolution_scale = std::clamp(s.resolution_scale, 0.01, 2.00);
		params_.max_ray_steps = std::clamp(s.max_ray_steps, 16U, 65536U);
		set_physical_param(ParameterType::Custom, static_cast<double>(std::min<uint32_t>(s.precision_mode, 2U)), "precision_mode");
		params_.viewport_display.pixel_filter = s.pixel_filter;
		params_.viewport_display.sanitize();
		if (s.simd_pipeline) {
			params_.visual_overlays_flags &= ~Render::RenderFlags::USE_SCALAR_PIPELINE;
		} else {
			params_.visual_overlays_flags |= Render::RenderFlags::USE_SCALAR_PIPELINE;
		}
		if (s.persistent_thread_pool) {
			params_.visual_overlays_flags &= ~Render::RenderFlags::USE_PER_FRAME_THREADS;
		} else {
			params_.visual_overlays_flags |= Render::RenderFlags::USE_PER_FRAME_THREADS;
		}
		if (s.tiled_distribution) {
			params_.visual_overlays_flags |= Render::RenderFlags::USE_TILED_DISTRIBUTION;
		} else {
			params_.visual_overlays_flags &= ~Render::RenderFlags::USE_TILED_DISTRIBUTION;
		}
		params_.work_distribution_mode = s.tiled_distribution ? 1U : 0U;
		if (s.force_texture_reallocation) {
			params_.visual_overlays_flags |= Render::RenderFlags::FORCE_TEXTURE_REALLOCATION;
		} else {
			params_.visual_overlays_flags &= ~Render::RenderFlags::FORCE_TEXTURE_REALLOCATION;
		}
		params_.force_texture_reallocation = s.force_texture_reallocation;
		params_.async_pbo_streaming_enabled = s.async_pbo_streaming_enabled;
		if (params_.async_pbo_streaming_enabled) {
			params_.visual_overlays_flags |= Render::RenderFlags::ASYNC_PBO_STREAMING;
		} else {
			params_.visual_overlays_flags &= ~Render::RenderFlags::ASYNC_PBO_STREAMING;
		}
		params_.async_pbo_ring_depth = std::clamp(s.async_pbo_ring_depth, 2U, 3U);
		params_.gpu_band_pipeline_depth = std::clamp(s.gpu_band_pipeline_depth, 1U, 3U);
		params_.multi_gpu_enabled = s.multi_gpu_enabled;
		params_.multi_gpu_load_balance_smoothing = std::clamp(s.multi_gpu_load_balance_smoothing, 0.0, 0.95);
		params_.render_distance_scale = std::max(s.render_distance_scale, 0.0);
		params_.lod_enabled = s.lod_enabled;
		params_.lod_distance_scale = std::max(s.lod_distance_scale, 1.0);
		params_.lod_reduced_ray_steps = std::clamp(s.lod_reduced_ray_steps, 16U, 4096U);
		params_.space_skipping_enabled = s.space_skipping_enabled;
		params_.space_skip_radius_scale = std::clamp(s.space_skip_radius_scale, 5.0, 1000.0);
		params_.pole_guard_precision_scale = std::clamp(s.pole_guard_precision_scale, 0.01, 10.0);
		params_.far_field_step_scale = std::clamp(s.far_field_step_scale, 1.0, 15.0);
		params_.dynamic_resolution_enabled = s.dynamic_resolution_enabled;
		params_.dynamic_resolution_target_fps = std::clamp(s.dynamic_resolution_target_fps, 15.0, 240.0);
		params_.adaptive_tile_prepass_enabled = s.adaptive_tile_prepass_enabled;
		params_.prepass_distance_threshold_rh = std::clamp(s.prepass_distance_threshold_rh, 20.0, 2000.0);
		params_.prepass_impact_margin_rh = std::clamp(s.prepass_impact_margin_rh, 20.0, 2000.0);
		params_.interlace_rendering_enabled = s.interlace_rendering_enabled;
		params_.reconstruction_mode = params_.interlace_rendering_enabled ? 0U : std::min(s.reconstruction_mode, 2U);
		params_.discontinuity_blend_threshold = std::clamp(s.discontinuity_blend_threshold, 0.01, 2.0);
		params_.spectral_lut_enabled = s.spectral_lut_enabled;
		params_.spectral_lut_size = Render::AccretionDiskModel::sanitize_lut_size(s.spectral_lut_size);
		params_.sky_cache_enabled = s.sky_cache_enabled;
		params_.sky_cache_resolution = std::min(s.sky_cache_resolution, 3U);
		params_.async_ui_diagnostics = s.async_ui_diagnostics;
		params_.diagnostics_update_rate_hz = (s.diagnostics_update_rate_hz <= 0.0) ? 0.0 : std::clamp(s.diagnostics_update_rate_hz, 1.0, 60.0);
		params_.body_bvh_enabled = s.body_bvh_enabled;
		params_.body_bvh_min_bodies = std::clamp(s.body_bvh_min_bodies, 2U, 64U);
		params_.cpu_analytic_christoffel = s.cpu_analytic_christoffel;
		params_.gpu_post_processing_enabled = s.gpu_post_processing_enabled;
		params_.cpu_fallback_during_gpu_compile = s.cpu_fallback_during_gpu_compile;
		set_physical_param(ParameterType::Custom, params_.cpu_fallback_during_gpu_compile ? 1.0 : 0.0, "cpu_fallback_during_gpu_compile");
		params_.rolling_average_frame_count = std::clamp(s.rolling_average_frame_count, 2U, 120U);
		params_.complex_render_mode = std::min(s.complex_render_mode, 3U);
		params_.complex_normal_quality = std::min(s.complex_normal_quality, 2U);
		params_.complex_max_raymarch_steps = std::clamp(s.complex_max_raymarch_steps, 8U, 32U);
		params_.complex_step_relaxation = std::clamp(s.complex_step_relaxation, 0.2, 1.0);
		params_.complex_hit_epsilon = std::clamp(s.complex_hit_epsilon, 0.0001, 0.05);
		params_.complex_lod_full_pixel_threshold = std::clamp(s.complex_lod_full_pixel_threshold, 4U, 256U);
		params_.complex_lod_proxy_pixel_threshold = std::clamp(s.complex_lod_proxy_pixel_threshold, 1U, 64U);
		params_.complex_cast_shadows = s.complex_cast_shadows;
		params_.use_gpu_compute = s.use_gpu_compute;
		params_.motion_quality_mode = std::clamp(s.motion_quality_mode, 0U, 4U);
		params_.motion_quality_scale = std::clamp(s.motion_quality_scale, 0.05, 2.0);
		params_.camera_motion_live_refresh = s.camera_motion_live_refresh;
		params_.step_controller_mode = std::clamp(s.step_controller_mode, 0U, 2U);
		params_.integration_rtol = std::clamp(s.integration_rtol, 1.0e-16, 1.0e-1);
		params_.integration_atol = std::clamp(s.integration_atol, 1.0e-20, 1.0e-4);
		params_.body_render_lod_pixel_threshold = std::clamp(s.body_render_lod_pixel_threshold, 2U, 64U);
		params_.body_render_point_pixel_threshold = std::clamp(s.body_render_point_pixel_threshold, 1U, 16U);
		params_.body_noise_octaves = std::clamp(s.body_noise_octaves, 1U, 6U);
		params_.body_render_low_power_mode = s.body_render_low_power_mode;
		params_.body_shadows_enabled = s.body_shadows_enabled;
		params_.body_disk_occlusion_enabled = s.body_disk_occlusion_enabled;
		params_.body_atmosphere_global_intensity = std::clamp(s.body_atmosphere_global_intensity, 0.0, 3.0);
		params_.body_lighting_detail = std::clamp(s.body_lighting_detail, 0U, 2U);
		params_.body_shadow_caster_limit = std::clamp(s.body_shadow_caster_limit, 1U, 512U);
		params_.body_emission_source_limit = std::clamp(s.body_emission_source_limit, 1U, 512U);
		state_version_.fetch_add(1, std::memory_order_release);
	}

	[[nodiscard]] Core::ConstantsEngine& constants_engine() noexcept {
		return constants_engine_;
	}

	[[nodiscard]] const Core::ConstantsEngine& constants_engine() const noexcept {
		return constants_engine_;
	}

	[[nodiscard]] Dynamics::InteractionConfig& interaction_config() noexcept {
		return interaction_config_;
	}

	[[nodiscard]] const Dynamics::InteractionConfig& interaction_config() const noexcept {
		return interaction_config_;
	}

	[[nodiscard]] Dynamics::ComplexCollisionConfig& complex_collision_config() noexcept {
		return complex_collision_config_;
	}

	[[nodiscard]] const Dynamics::ComplexCollisionConfig& complex_collision_config() const noexcept {
		return complex_collision_config_;
	}

	[[nodiscard]] Units::UnitDisplayPreferences& unit_preferences() noexcept {
		return unit_preferences_;
	}

	[[nodiscard]] const Units::UnitDisplayPreferences& unit_preferences() const noexcept {
		return unit_preferences_;
	}

	[[nodiscard]] Observer::CoordinatePreferences& coordinate_preferences() noexcept {
		return coordinate_preferences_;
	}

	[[nodiscard]] const Observer::CoordinatePreferences& coordinate_preferences() const noexcept {
		return coordinate_preferences_;
	}

	[[nodiscard]] bool has_walkable_bodies() const noexcept {
		std::lock_guard<std::recursive_mutex> lock(nbody_system_.bodies_mutex());
		for (const auto& b : nbody_system_.bodies()) {
			if (b.enabled && !b.is_spacetime_source) {
				return true;
			}
		}
		return false;
	}

	[[nodiscard]] double physical_speed_of_light() const noexcept {
		return constants_engine_.sim_speed_of_light();
	}

	[[nodiscard]] double physical_gravitational_constant() const noexcept {
		return constants_engine_.sim_gravitational_constant();
	}

	[[nodiscard]] bool has_primary_black_hole() const noexcept {
		if (params_.mass <= 0.0) {
			return false;
		}
		const uint32_t id = metric_name_to_id(active_metric_name_);
		using Id = Relativistic::Render::MetricId;
		return id != static_cast<uint32_t>(Id::FlatMinkowski)
			&& id != static_cast<uint32_t>(Id::FLRW)
			&& id != static_cast<uint32_t>(Id::MorrisThorne)
			&& id != static_cast<uint32_t>(Id::Alcubierre)
			&& id != static_cast<uint32_t>(Id::LemaitreTolmanBondi)
			&& id != static_cast<uint32_t>(Id::QuintessenceCosmology)
			&& id != static_cast<uint32_t>(Id::ChaplyginCosmology);
	}

	[[nodiscard]] const std::string& active_metric_name() const noexcept {
		return active_metric_name_;
	}

	void set_active_metric_name(std::string_view name) {
		active_metric_name_ = name;
	}

	[[nodiscard]] const std::string& active_integrator_name() const noexcept {
		return active_integrator_name_;
	}

	void set_active_integrator_name(std::string_view name) {
		active_integrator_name_ = name;
	}

	[[nodiscard]] const std::string& active_scenario_name() const noexcept {
		return active_scenario_name_;
	}

	void set_active_scenario_name(std::string_view name) {
		active_scenario_name_ = name;
	}

	[[nodiscard]] const std::string& active_scenario_path() const noexcept {
		return active_scenario_path_;
	}

	void set_active_scenario_path(std::string_view path) {
		active_scenario_path_ = path;
	}

	[[nodiscard]] bool is_running() const noexcept {
		return is_running_.load(std::memory_order_acquire);
	}

	void stop() noexcept {
		is_running_.store(false, std::memory_order_release);
	}

	[[nodiscard]] uint64_t total_commands_processed() const noexcept {
		return commands_processed_.load(std::memory_order_relaxed);
	}

	[[nodiscard]] uint64_t state_version() const noexcept {
		return state_version_.load(std::memory_order_acquire);
	}

	void notify_state_changed() noexcept {
		state_version_.fetch_add(1, std::memory_order_release);
	}

	[[nodiscard]] bool consume_screenshot_request(std::string& pattern_out) {
		if (pending_screenshot_requests_.load(std::memory_order_acquire) == 0U) {
			return false;
		}
		pending_screenshot_requests_.fetch_sub(1, std::memory_order_acq_rel);
		std::lock_guard<std::mutex> lock(pending_capture_mutex_);
		pattern_out = std::move(pending_screenshot_pattern_);
		pending_screenshot_pattern_.clear();
		return true;
	}

	[[nodiscard]] int consume_sequence_action() noexcept {
		return pending_sequence_action_.exchange(0, std::memory_order_acq_rel);
	}

	[[nodiscard]] static constexpr uint32_t metric_name_to_id(std::string_view name) noexcept {
		if (name == "FlatMinkowski" || name == "Minkowski") return static_cast<uint32_t>(Relativistic::Render::MetricId::FlatMinkowski);
		if (name == "Schwarzschild") return static_cast<uint32_t>(Relativistic::Render::MetricId::Schwarzschild);
		if (name == "Kerr") return static_cast<uint32_t>(Relativistic::Render::MetricId::Kerr);
		if (name == "KerrSchild") return static_cast<uint32_t>(Relativistic::Render::MetricId::KerrSchild);
		if (name == "ReissnerNordstrom") return static_cast<uint32_t>(Relativistic::Render::MetricId::ReissnerNordstrom);
		if (name == "KerrNewman") return static_cast<uint32_t>(Relativistic::Render::MetricId::KerrNewman);
		if (name == "SchwarzschildDeSitter") return static_cast<uint32_t>(Relativistic::Render::MetricId::SchwarzschildDeSitter);
		if (name == "FLRW") return static_cast<uint32_t>(Relativistic::Render::MetricId::FLRW);
		if (name == "MorrisThorne") return static_cast<uint32_t>(Relativistic::Render::MetricId::MorrisThorne);
		if (name == "Alcubierre") return static_cast<uint32_t>(Relativistic::Render::MetricId::Alcubierre);
		if (name == "LemaitreTolmanBondi") return static_cast<uint32_t>(Relativistic::Render::MetricId::LemaitreTolmanBondi);
		if (name == "QuintessenceCosmology") return static_cast<uint32_t>(Relativistic::Render::MetricId::QuintessenceCosmology);
		if (name == "ChaplyginCosmology") return static_cast<uint32_t>(Relativistic::Render::MetricId::ChaplyginCosmology);
		if (name == "EvaporatingBlackHole") return static_cast<uint32_t>(Relativistic::Render::MetricId::EvaporatingBlackHole);
		if (name == "EddingtonFinkelstein") return static_cast<uint32_t>(Relativistic::Render::MetricId::EddingtonFinkelstein);
		if (name == "PainleveGullstrand") return static_cast<uint32_t>(Relativistic::Render::MetricId::PainleveGullstrand);
		if (name == "TeVeS") return static_cast<uint32_t>(Relativistic::Render::MetricId::TeVeS);
		if (name == "NullConeQuantum" || name == "Null-Cone Quantum Black Hole" || name == "NullConeQuantumBlackHole") return static_cast<uint32_t>(Relativistic::Render::MetricId::NullConeQuantum);
		const auto contains = [name](std::string_view token) constexpr noexcept -> bool {
			return name.find(token) != std::string_view::npos;
		};
		using Id = Relativistic::Render::MetricId;
		if (contains("Minkowski")) return static_cast<uint32_t>(Id::FlatMinkowski);
		if (contains("de Sitter") || contains("DeSitter")) return static_cast<uint32_t>(Id::SchwarzschildDeSitter);
		if (contains("KerrSchild")) return static_cast<uint32_t>(Id::KerrSchild);
		if (contains("Newman")) return static_cast<uint32_t>(Id::KerrNewman);
		if (contains("Kerr")) return static_cast<uint32_t>(Id::Kerr);
		if (contains("Reissner")) return static_cast<uint32_t>(Id::ReissnerNordstrom);
		if (contains("Schwarzschild")) return static_cast<uint32_t>(Id::Schwarzschild);
		if (contains("FLRW")) return static_cast<uint32_t>(Id::FLRW);
		if (contains("Morris") || contains("Wormhole")) return static_cast<uint32_t>(Id::MorrisThorne);
		if (contains("Alcubierre") || contains("Warp")) return static_cast<uint32_t>(Id::Alcubierre);
		if (contains("Lemaitre")) return static_cast<uint32_t>(Id::LemaitreTolmanBondi);
		if (contains("Quintessence")) return static_cast<uint32_t>(Id::QuintessenceCosmology);
		if (contains("Chaplygin")) return static_cast<uint32_t>(Id::ChaplyginCosmology);
		if (contains("Vaidya") || contains("Evaporating")) return static_cast<uint32_t>(Id::EvaporatingBlackHole);
		if (contains("Eddington")) return static_cast<uint32_t>(Id::EddingtonFinkelstein);
		if (contains("Painleve")) return static_cast<uint32_t>(Id::PainleveGullstrand);
		if (contains("TeVeS") || contains("Tensor-Vector")) return static_cast<uint32_t>(Id::TeVeS);
		if (contains("Null-Cone") || contains("Quantum Black Hole") || contains("NullCone")) return static_cast<uint32_t>(Id::NullConeQuantum);
		return static_cast<uint32_t>(Id::Schwarzschild);
	}

	void apply_primary_disk_constants(Relativistic::Render::GpuCameraPushConstants& push) const noexcept {
		push.primary_disk = params_.primary_disk.to_gpu_profile();
		push.primary_disk = Relativistic::Render::AccretionDiskModel::resolve_primary_profile(push);
		push.hydro_disk = params_.hydro_disk.to_gpu_profile();
		Relativistic::Render::HydroDiskShader::resolve_gpu_profile(push);
		const bool spin_metric = (push.metric_type == static_cast<uint32_t>(Relativistic::Render::MetricId::Kerr)
			|| push.metric_type == static_cast<uint32_t>(Relativistic::Render::MetricId::KerrSchild)
			|| push.metric_type == static_cast<uint32_t>(Relativistic::Render::MetricId::KerrNewman));
		push.jet = params_.jet.to_gpu_profile(params_.mass, spin_metric ? params_.spin : 0.0, constants_engine_.length_scale());
		if (!has_primary_black_hole()) {
			push.primary_disk.enabled = 0.0f;
			push.jet.enabled = 0.0f;
		}
	}

	[[nodiscard]] DarkMatter::ResolvedDarkMatterField resolve_dark_matter_field(double time) const {
		std::lock_guard<std::recursive_mutex> lock(nbody_system_.bodies_mutex());
		const auto bodies = nbody_system_.bodies();
		const auto resolver = [&bodies](uint32_t id, std::array<double, 3>& out) noexcept -> bool {
			for (const auto& body : bodies) {
				if (body.id == id && body.enabled) {
					out = body.position;
					return true;
				}
			}
			return false;
		};
		return params_.dark_matter.resolve(time, resolver);
	}

	void apply_dark_matter_constants(Relativistic::Render::GpuCameraPushConstants& push) const {
		push.dark_matter = resolve_dark_matter_field(push.time).gpu;
	}

	[[nodiscard]] Cosmology::ExpansionHistoryBuilder::Result cosmology_expansion(uint32_t metric_id) const {
		const auto& energy = params_.cosmology.dark_energy;
		const double hubble0 = std::max(std::sqrt(std::max(params_.cosmological_lambda, 0.0) / 2.1), 1.0e-3);
		std::lock_guard<std::mutex> lock(cosmology_cache_.mutex);
		if (!cosmology_cache_.valid || cosmology_cache_.metric != metric_id || cosmology_cache_.hubble0 != hubble0 || !(cosmology_cache_.key == energy)) {
			if (metric_id == static_cast<uint32_t>(Relativistic::Render::MetricId::ChaplyginCosmology)) {
				cosmology_cache_.result = Cosmology::ExpansionHistoryBuilder::build_chaplygin(energy, hubble0);
			} else if (metric_id == static_cast<uint32_t>(Relativistic::Render::MetricId::QuintessenceCosmology)) {
				cosmology_cache_.result = Cosmology::ExpansionHistoryBuilder::build_quintessence(energy, hubble0);
			} else {
				cosmology_cache_.result = Cosmology::ExpansionHistoryBuilder::build_lambda_cdm(energy, hubble0);
			}
			cosmology_cache_.key = energy;
			cosmology_cache_.metric = metric_id;
			cosmology_cache_.hubble0 = hubble0;
			cosmology_cache_.valid = true;
		}
		return cosmology_cache_.result;
	}

	[[nodiscard]] double evaporation_loss_coefficient() const noexcept {
		const auto& evaporation = params_.cosmology.evaporation;
		if (!evaporation.enabled || !has_primary_black_hole()) return 0.0;
		const double mass_scale = constants_engine_.mass_scale();
		const double time_scale = constants_engine_.time_scale();
		if (!(mass_scale > 0.0) || !(time_scale > 0.0)) return 0.0;
		if (params_.mass * mass_scale <= evaporation.minimum_mass_kg * (1.0 + 1.0e-9)) return 0.0;
		const double spin_star = std::clamp(params_.spin / params_.mass, -0.999, 0.999);
		const double rate_kg_per_s = Semiclassical::HawkingRadiation::mass_loss_rate(params_.mass * mass_scale, spin_star, evaporation);
		const double rate_simulation = rate_kg_per_s / mass_scale * time_scale * evaporation.time_acceleration;
		return -rate_simulation * params_.mass * params_.mass;
	}

	void apply_cosmology_constants(Relativistic::Render::GpuCameraPushConstants& push) const {
		const auto& settings = params_.cosmology;
		const uint32_t metric = push.metric_type;
		if (metric == static_cast<uint32_t>(Relativistic::Render::MetricId::QuintessenceCosmology) || metric == static_cast<uint32_t>(Relativistic::Render::MetricId::ChaplyginCosmology)) {
			push.cosmology = cosmology_expansion(metric).profile;
		} else {
			push.cosmology = Relativistic::Render::GpuCosmologyProfile{};
		}
		const Cosmology::LtbProfile ltb_profile(settings.ltb);
		push.cosmology.ltb_hubble0 = static_cast<float>(settings.ltb.hubble0);
		push.cosmology.ltb_void_radius = static_cast<float>(settings.ltb.void_radius);
		push.cosmology.ltb_void_width = static_cast<float>(settings.ltb.void_width);
		push.cosmology.ltb_omega_inner = static_cast<float>(settings.ltb.omega_inner);
		push.cosmology.ltb_omega_outer = static_cast<float>(settings.ltb.omega_outer);
		push.cosmology.ltb_present_time = static_cast<float>(ltb_profile.present_time());
		push.cosmology.evaporation_rate = static_cast<float>(evaporation_loss_coefficient());
	}

	void apply_lighting_constants(Relativistic::Render::GpuCameraPushConstants& push) const noexcept {
		constexpr double degrees_to_radians = std::numbers::pi_v<double> / 180.0;
		push.light_source_mode = std::min<uint32_t>(params_.light_source_mode, Relativistic::Render::kLightSourceModeCount - 1U);
		push.light_attenuation_mode = std::min<uint32_t>(params_.light_attenuation_mode, Relativistic::Render::kLightAttenuationModeCount - 1U);
		push.light_source_body_id = params_.light_source_body_id;
		push.body_emission_lighting_enabled = params_.body_emission_lighting_enabled ? 1U : 0U;
		const uint32_t lighting_detail = std::min<uint32_t>(params_.body_lighting_detail, Relativistic::Render::kBodyLightingDetailCount - 1U);
		const bool unrestricted_lighting = lighting_detail == static_cast<uint32_t>(Relativistic::Render::BodyLightingDetail::Full);
		push.body_lighting_detail = lighting_detail;
		push.body_shadow_caster_limit = unrestricted_lighting ? 512U : std::clamp<uint32_t>(params_.body_shadow_caster_limit, 1U, 512U);
		push.body_emission_source_limit = unrestricted_lighting ? 512U : std::clamp<uint32_t>(params_.body_emission_source_limit, 1U, 512U);
		push.light_intensity = static_cast<float>(params_.light_intensity);
		push.light_color_r = static_cast<float>(params_.light_color_r);
		push.light_color_g = static_cast<float>(params_.light_color_g);
		push.light_color_b = static_cast<float>(params_.light_color_b);
		push.light_ambient = static_cast<float>(params_.light_ambient);
		push.light_terminator_softness = static_cast<float>(params_.light_terminator_softness);
		push.light_specular_scale = static_cast<float>(params_.light_specular_scale);
		const double azimuth = params_.light_direction_azimuth_deg * degrees_to_radians;
		const double elevation = params_.light_direction_elevation_deg * degrees_to_radians;
		push.light_direction_x = static_cast<float>(std::cos(elevation) * std::cos(azimuth));
		push.light_direction_y = static_cast<float>(std::cos(elevation) * std::sin(azimuth));
		push.light_direction_z = static_cast<float>(std::sin(elevation));
		push.light_position_x = static_cast<float>(params_.light_position_x);
		push.light_position_y = static_cast<float>(params_.light_position_y);
		push.light_position_z = static_cast<float>(params_.light_position_z);
		push.light_reference_distance = static_cast<float>(params_.light_reference_distance);
		push.body_emission_lighting_gain = static_cast<float>(params_.body_emission_lighting_gain);
		push.body_emission_lighting_reference_distance = static_cast<float>(params_.body_emission_lighting_reference_distance);
	}

	[[nodiscard]] Relativistic::Render::GpuCameraPushConstants build_gpu_push_constants(
		uint32_t screen_width = 3840,
		uint32_t screen_height = 2160,
		double sim_time = 0.0
	) const noexcept {
		Relativistic::Render::GpuCameraPushConstants push{};
		const auto basis = camera_.orientation_basis();
		const auto spherical = camera_.spherical_coordinates();

		push.observer_position = {0.0, spherical[0], spherical[1], spherical[2]};
		push.tetrad_e0 = {1.0, 0.0, 0.0, 0.0};
		push.tetrad_e1 = {0.0, basis.forward[0], basis.forward[1], basis.forward[2]};
		push.tetrad_e2 = {0.0, basis.right[0], basis.right[1], basis.right[2]};
		push.tetrad_e3 = {0.0, basis.up[0], basis.up[1], basis.up[2]};

		push.field_of_view_rad = camera_.fov_deg * (std::numbers::pi_v<double> / 180.0);
		push.metric_type = metric_name_to_id(active_metric_name_);
		const bool primary_bh = has_primary_black_hole();
		if (!primary_bh && push.metric_type != 7U && push.metric_type != 8U && push.metric_type != 9U && push.metric_type != 10U && push.metric_type != 11U && push.metric_type != 12U) {
			push.metric_type = static_cast<uint32_t>(Relativistic::Render::MetricId::FlatMinkowski);
		}
		const bool spin_metric = (push.metric_type == static_cast<uint32_t>(Relativistic::Render::MetricId::Kerr)
			|| push.metric_type == static_cast<uint32_t>(Relativistic::Render::MetricId::KerrSchild)
			|| push.metric_type == static_cast<uint32_t>(Relativistic::Render::MetricId::KerrNewman));
		const bool charge_metric = (push.metric_type == static_cast<uint32_t>(Relativistic::Render::MetricId::ReissnerNordstrom)
			|| push.metric_type == static_cast<uint32_t>(Relativistic::Render::MetricId::KerrNewman));
		push.metric_mass = primary_bh ? params_.mass : 0.0;
		push.metric_spin = (primary_bh && spin_metric) ? params_.spin : 0.0;
		push.metric_charge = (primary_bh && charge_metric) ? params_.charge : 0.0;

		push.speed_of_light = constants_engine_.sim_speed_of_light();
		push.gravitational_constant = constants_engine_.sim_gravitational_constant();
		push.initial_step_size = params_.initial_step_size;
		push.min_step_size = params_.integration_min_step;

		push.max_step_size = params_.integration_max_step;
		push.step_size_factor = params_.integration_step_factor;
		const double r_g = push.metric_mass;
		const double a = spin_metric ? std::clamp(push.metric_spin, -0.9999 * push.metric_mass, 0.9999 * push.metric_mass) : 0.0;
		const double q = charge_metric ? push.metric_charge : 0.0;
		const double q_sq = q * q;
		if (!primary_bh) {
			push.horizon_radius = 0.0;
		} else if (push.metric_type == static_cast<uint32_t>(Relativistic::Render::MetricId::NullConeQuantum)) {
			const Metrics::NullConeQuantumMetric<double> qm(
				push.metric_mass,
				params_.quantum_gamma0,
				params_.quantum_alpha_loop,
				params_.quantum_chi_anom,
				params_.quantum_l_planck,
				constants_engine_.sim_speed_of_light(),
				constants_engine_.sim_gravitational_constant()
			);
			push.horizon_radius = qm.outer_horizon_radius();
		} else {
			push.horizon_radius = r_g + std::sqrt(std::max(r_g * r_g - a * a - q_sq, 0.0));
		}
		push.escape_radius = params_.escape_radius;
		push.cosmological_lambda = params_.cosmological_lambda;

		push.wormhole_throat = params_.wormhole_throat;
		push.warp_velocity = params_.warp_velocity;
		push.warp_bubble_radius = params_.warp_bubble_radius;
		push.warp_wall_sharpness = params_.warp_wall_sharpness;
		push.wormhole_tidal_potential = params_.wormhole_tidal_potential;
		push.teves_critical_acceleration = params_.teves_critical_acceleration;
		push.quantum_gamma0 = params_.quantum_gamma0;
		push.quantum_alpha_loop = params_.quantum_alpha_loop;
		push.quantum_chi_anom = params_.quantum_chi_anom;
		push.quantum_l_planck = params_.quantum_l_planck;
		push.camera_exposure = params_.camera_exposure;

		push.lod_distance_threshold = params_.lod_distance_scale;

		const auto& sky = params_.sky;
		push.sky = Relativistic::Render::GpuSkyProfile::from(sky);
		push.sky.time_seconds = sim_time;
		push.sky_rotation_rad = sky.orientation_yaw_deg * (std::numbers::pi / 180.0);
		push.sky_hue_shift_rad = sky.hue_shift_deg * (std::numbers::pi / 180.0);
		push.sky_saturation = sky.saturation;
		push.sky_procedural_seed = sky.seed;
		push.sky_background_source = params_.sky_background_source;
		push.sky_panorama_id = params_.sky_panorama_id;
		push.sky_panorama_quality = params_.sky_panorama_quality;

		const double master = std::max(sky.master_intensity, 0.0);
		if (!sky.enabled) {
			push.sky_star_density = 0.0;
			push.sky_star_brightness = 0.0;
			push.sky_nebula_intensity = 0.0;
			push.sky_grid_opacity = 0.0;
			push.sky_background_r = 0.0;
			push.sky_background_g = 0.0;
			push.sky_background_b = 0.0;
			push.sky_star_brightness_variation = 0.0;
			push.sky_star_size_variation = 0.0;
			push.sky_star_color_variation = 0.0;
			push.sky_star_temperature_bias = 0.0;
			push.sky_galaxy_density = 0.0;
			push.sky_galaxy_brightness = 0.0;
			push.sky_galaxy_size_scale = 0.0;
			push.sky_dust_density = 0.0;
			push.sky_dust_intensity = 0.0;
			push.sky_dust_scale = 0.0;
			push.sky_cluster_density = 0.0;
			push.sky_cluster_brightness = 0.0;
			push.sky_cluster_size_scale = 0.0;
		} else {
			push.sky_star_density = sky.stars_enabled ? (sky.star_density * sky.star_quality_factor) : 0.0;
			push.sky_star_brightness = sky.stars_enabled ? (sky.star_brightness * master) : 0.0;
			push.sky_nebula_intensity = sky.nebula_enabled ? (sky.nebula_intensity * master * sky.nebula_quality_factor) : 0.0;
			push.sky_grid_opacity = sky.grid_enabled ? (sky.grid_opacity * master) : 0.0;
			push.sky_background_r = static_cast<double>(sky.background_color[0]) * master;
			push.sky_background_g = static_cast<double>(sky.background_color[1]) * master;
			push.sky_background_b = static_cast<double>(sky.background_color[2]) * master;
			push.sky_star_brightness_variation = sky.star_brightness_variation;
			push.sky_star_size_variation = std::clamp((sky.star_size_max - sky.star_size_min) * 500.0, 0.0, 1.0);
			push.sky_star_color_variation = sky.star_color_variation;
			push.sky_star_temperature_bias = sky.star_temperature_bias;
			push.sky_galaxy_density = sky.galaxies_enabled ? sky.galaxy_density : 0.0;
			push.sky_galaxy_brightness = sky.galaxies_enabled ? (sky.galaxy_brightness * master) : 0.0;
			push.sky_galaxy_size_scale = sky.galaxy_size_scale;
			push.sky_dust_density = sky.dust_enabled ? (sky.dust_density * sky.dust_quality_factor) : 0.0;
			push.sky_dust_intensity = sky.dust_enabled ? (sky.dust_intensity * master * sky.dust_quality_factor) : 0.0;
			push.sky_dust_scale = sky.dust_scale;
			push.sky_cluster_density = sky.clusters_enabled ? (sky.cluster_density * sky.cluster_quality_factor) : 0.0;
			push.sky_cluster_brightness = sky.clusters_enabled ? (sky.cluster_brightness * master * sky.cluster_quality_factor) : 0.0;
			push.sky_cluster_size_scale = sky.cluster_size_scale;
		}

		push.space_skip_radius_scale = params_.space_skip_radius_scale;
		push.pole_guard_precision_scale = params_.pole_guard_precision_scale;
		push.far_field_step_scale = params_.far_field_step_scale;
		push.time = sim_time;
		push.body_atmosphere_global_intensity = params_.body_atmosphere_global_intensity;

		push.disk_temperature_scale_k = params_.disk_temperature_scale_k;
		push.disk_temperature_floor_k = params_.disk_temperature_floor_k;
		push.disk_doppler_beaming_exponent = params_.disk_doppler_beaming_exponent;
		push.disk_color_saturation = params_.disk_color_saturation;

		push.screen_width = screen_width;
		push.screen_height = screen_height;
		const int raw_precision = std::clamp(static_cast<int>(get_custom_param("precision_mode", 0.0) + 0.5), 0, 2);
		switch (raw_precision) {
			case 1:
				push.precision_mode = static_cast<uint32_t>(Relativistic::Render::PrecisionMode::DoubleSingleEmulation);
				break;
			case 2:
				push.precision_mode = static_cast<uint32_t>(Relativistic::Render::PrecisionMode::NativeFloat32);
				break;
			case 0:
			default:
				push.precision_mode = static_cast<uint32_t>(Relativistic::Render::PrecisionMode::NativeFloat64);
				break;
		}

		push.tonemapping_mode = params_.tonemapping_mode;

		push.max_integration_steps = params_.max_ray_steps;
		push.gpu_band_pipeline_depth = std::clamp(params_.gpu_band_pipeline_depth, 1U, 3U);
		push.spectral_lut_enabled = params_.spectral_lut_enabled ? 1U : 0U;
		push.spectral_lut_size = Render::AccretionDiskModel::sanitize_lut_size(params_.spectral_lut_size);
		push.prepass_distance_threshold_rh = static_cast<float>(std::clamp(params_.prepass_distance_threshold_rh, 20.0, 2000.0));
		push.prepass_impact_margin_rh = static_cast<float>(std::clamp(params_.prepass_impact_margin_rh, 20.0, 2000.0));
		push.body_bvh_enabled = params_.body_bvh_enabled ? 1U : 0U;
		push.body_bvh_min_bodies = std::clamp(params_.body_bvh_min_bodies, 2U, 64U);
		push.cpu_analytic_christoffel = params_.cpu_analytic_christoffel ? 1U : 0U;
		push.gpu_persistent_queue_enabled = params_.gpu_persistent_queue_enabled ? 1U : 0U;
		push.gpu_persistent_tile_size = (params_.gpu_persistent_tile_size == 8U) ? 8U : 16U;
		push.gpu_specialized_pipelines = params_.gpu_specialized_pipelines ? 1U : 0U;

		uint32_t flags = params_.visual_overlays_flags;
		if (params_.lod_enabled) flags |= Relativistic::Render::RenderFlags::USE_LOD_SYSTEM;
		if (params_.space_skipping_enabled) flags |= Relativistic::Render::RenderFlags::SPACE_SKIP_ENABLED;
		if (params_.adaptive_tile_prepass_enabled) flags |= Relativistic::Render::RenderFlags::ADAPTIVE_TILE_PREPASS;
		if (params_.body_shadows_enabled) flags |= Relativistic::Render::RenderFlags::ENABLE_BODY_SHADOWS;
		if (params_.bodies_only_render_mode) flags |= Relativistic::Render::RenderFlags::BODIES_ONLY_MODE;
		if (params_.body_disk_occlusion_enabled) flags |= Relativistic::Render::RenderFlags::ENABLE_BODY_DISK_OCCLUSION;
		if (sky.enabled && sky.grid_enabled && sky.grid_opacity > 0.0) flags |= Relativistic::Render::RenderFlags::USE_GRID_SKYBOX;
		if (params_.async_pbo_streaming_enabled && !params_.force_texture_reallocation) {
			flags |= Relativistic::Render::RenderFlags::ASYNC_PBO_STREAMING;
		} else {
			flags &= ~Relativistic::Render::RenderFlags::ASYNC_PBO_STREAMING;
		}
		if (params_.reconstruction_mode != 0U && !params_.interlace_rendering_enabled) {
			flags |= Relativistic::Render::RenderFlags::CHECKERBOARD_2X;
			if (params_.reconstruction_mode == 2U) {
				flags |= Relativistic::Render::RenderFlags::TEMPORAL_REPROJECTION;
			}
		}
		push.render_flags = flags;

		push.projection_mode = params_.projection_mode;
		push.interlace_mode = params_.interlace_rendering_enabled ? 1U : 0U;

		push.lod_reduced_steps = params_.lod_reduced_ray_steps;
		push.interlace_phase = 0;

		push.sky_procedural_seed = params_.sky_procedural_seed;
		push.sky_background_source = params_.sky_background_source;
		push.sky_panorama_id = params_.sky_panorama_id;
		push.sky_panorama_quality = params_.sky_panorama_quality;
		if (params_.sky_background_source != 0U) {
			const auto pano = Optics::SkyPanoramaLoader::instance().try_acquire(
				static_cast<Optics::SkyPanoramaId>(params_.sky_panorama_id),
				static_cast<Optics::SkyPanoramaQuality>(params_.sky_panorama_quality)
			);
			if (pano != nullptr && pano->is_valid()) {
				push.sky_panorama_width = pano->width;
				push.sky_panorama_height = pano->height;
			}
		}
		push.sky_cache_enabled = params_.sky_cache_enabled ? 1U : 0U;
		push.sky_cache_resolution = params_.sky_cache_resolution;

		push.body_render_lod_pixel_threshold = params_.body_render_lod_pixel_threshold;
		push.body_render_low_power_mode = params_.body_render_low_power_mode ? 1U : 0U;
		{
			std::lock_guard<std::recursive_mutex> bodies_lock(nbody_system_.bodies_mutex());
			push.body_count = static_cast<uint32_t>(nbody_system_.bodies().size());
		}
		push.body_noise_octaves = params_.body_noise_octaves;
		push.body_render_point_pixel_threshold = params_.body_render_point_pixel_threshold;

		apply_lighting_constants(push);
		apply_primary_disk_constants(push);
		apply_dark_matter_constants(push);
		apply_cosmology_constants(push);

		if (params_.motion_quality_mode == static_cast<uint32_t>(MotionQualityMode::IntelligentAdaptive)) {
			const auto now = std::chrono::steady_clock::now();
			const bool moved = detect_camera_pose_changed() || motion_move_pending_;
			motion_move_pending_ = false;
			double dt_s = 0.05;
			if (motion_last_tick_tp_ != std::chrono::steady_clock::time_point{}) {
				dt_s = std::clamp(std::chrono::duration<double>(now - motion_last_tick_tp_).count(), 0.001, 0.25);
			}
			motion_last_tick_tp_ = now;
			const auto motion_out = evaluate_motion_quality(moved, motion_last_frame_ms_, dt_s);
			Render::CameraMotionController::apply_to_push_constants(push, motion_out, screen_width, screen_height);
		}

		return push;
	}

	void sync_from_gpu_push_constants(const Relativistic::Render::GpuCameraPushConstants& push) noexcept {
		params_.mass = push.metric_mass;
		params_.spin = push.metric_spin;
		params_.charge = push.metric_charge;
		params_.cosmological_lambda = push.cosmological_lambda;
		params_.wormhole_throat = push.wormhole_throat;
		params_.warp_velocity = push.warp_velocity;
		params_.quantum_gamma0 = push.quantum_gamma0;
		params_.quantum_alpha_loop = push.quantum_alpha_loop;
		params_.quantum_chi_anom = push.quantum_chi_anom;
		params_.quantum_l_planck = push.quantum_l_planck;
		params_.camera_exposure = push.camera_exposure;
		double synced_precision = 0.0;
		if (push.precision_mode == static_cast<uint32_t>(Relativistic::Render::PrecisionMode::DoubleSingleEmulation)) {
			synced_precision = 1.0;
		} else if (push.precision_mode == static_cast<uint32_t>(Relativistic::Render::PrecisionMode::NativeFloat32)) {
			synced_precision = 2.0;
		}
		set_physical_param(
			ParameterType::Custom,
			synced_precision,
			"precision_mode"
		);
		params_.tonemapping_mode = push.tonemapping_mode;
		params_.initial_step_size = push.initial_step_size;
		params_.integration_min_step = push.min_step_size;
		params_.integration_max_step = push.max_step_size;
		params_.integration_step_factor = push.step_size_factor;
		params_.escape_radius = push.escape_radius;
		params_.max_ray_steps = push.max_integration_steps;
		if (push.gpu_band_pipeline_depth >= 1U) {
			params_.gpu_band_pipeline_depth = std::clamp(push.gpu_band_pipeline_depth, 1U, 3U);
		}
		params_.spectral_lut_enabled = (push.spectral_lut_enabled != 0U);
		params_.spectral_lut_size = Render::AccretionDiskModel::sanitize_lut_size(push.spectral_lut_size);
		params_.prepass_distance_threshold_rh = std::clamp(static_cast<double>(push.prepass_distance_threshold_rh), 20.0, 2000.0);
		params_.prepass_impact_margin_rh = std::clamp(static_cast<double>(push.prepass_impact_margin_rh), 20.0, 2000.0);
		params_.body_bvh_enabled = (push.body_bvh_enabled != 0U);
		params_.body_bvh_min_bodies = std::clamp(push.body_bvh_min_bodies, 2U, 64U);
		params_.cpu_analytic_christoffel = (push.cpu_analytic_christoffel != 0U);
		params_.gpu_persistent_queue_enabled = (push.gpu_persistent_queue_enabled != 0U);
		params_.gpu_persistent_tile_size = (push.gpu_persistent_tile_size == 8U) ? 8U : 16U;
		params_.gpu_specialized_pipelines = (push.gpu_specialized_pipelines != 0U);
		params_.projection_mode = push.projection_mode;
		params_.lod_distance_scale = push.lod_distance_threshold;
		params_.lod_reduced_ray_steps = push.lod_reduced_steps;
		constexpr double rad_to_deg = 180.0 / std::numbers::pi_v<double>;
		params_.sky = push.sky.to_settings();
		params_.sky_rotation_deg = push.sky_rotation_rad * rad_to_deg;
		params_.sky_hue_shift_deg = push.sky_hue_shift_rad * rad_to_deg;
		params_.sky_saturation = push.sky_saturation;
		params_.sky.orientation_yaw_deg = params_.sky_rotation_deg;
		params_.sky.hue_shift_deg = params_.sky_hue_shift_deg;
		params_.sky.saturation = params_.sky_saturation;
		params_.sky_star_density = push.sky_star_density;
		params_.sky_star_brightness = push.sky_star_brightness;
		params_.sky_nebula_intensity = push.sky_nebula_intensity;
		params_.sky_grid_opacity = push.sky_grid_opacity;
		params_.sky_background_r = push.sky_background_r;
		params_.sky_background_g = push.sky_background_g;
		params_.sky_background_b = push.sky_background_b;
		params_.sky_star_brightness_variation = push.sky_star_brightness_variation;
		params_.sky_star_size_variation = push.sky_star_size_variation;
		params_.sky_star_color_variation = push.sky_star_color_variation;
		params_.sky_star_temperature_bias = push.sky_star_temperature_bias;
		params_.sky_procedural_seed = push.sky_procedural_seed;
		params_.sky_background_source = push.sky_background_source;
		params_.sky_panorama_id = push.sky_panorama_id;
		params_.sky_panorama_quality = push.sky_panorama_quality;
		params_.sky_cache_enabled = (push.sky_cache_enabled != 0U);
		params_.sky_cache_resolution = std::min(push.sky_cache_resolution, 3U);
		params_.sky_galaxy_density = push.sky_galaxy_density;
		params_.sky_galaxy_brightness = push.sky_galaxy_brightness;
		params_.sky_galaxy_size_scale = push.sky_galaxy_size_scale;
		params_.sky_dust_density = push.sky_dust_density;
		params_.sky_dust_intensity = push.sky_dust_intensity;
		params_.sky_dust_scale = push.sky_dust_scale;
		params_.sky_cluster_density = push.sky_cluster_density;
		params_.sky_cluster_brightness = push.sky_cluster_brightness;
		params_.sky_cluster_size_scale = push.sky_cluster_size_scale;
		params_.space_skip_radius_scale = push.space_skip_radius_scale;
		params_.pole_guard_precision_scale = push.pole_guard_precision_scale;
		params_.far_field_step_scale = push.far_field_step_scale;
		params_.body_atmosphere_global_intensity = push.body_atmosphere_global_intensity;
		params_.disk_temperature_scale_k = push.disk_temperature_scale_k;
		params_.disk_temperature_floor_k = push.disk_temperature_floor_k;
		params_.disk_doppler_beaming_exponent = push.disk_doppler_beaming_exponent;
		params_.disk_color_saturation = push.disk_color_saturation;
		params_.primary_disk.peak_temperature_k = static_cast<float>(push.disk_temperature_scale_k);
		params_.primary_disk.floor_temperature_k = static_cast<float>(push.disk_temperature_floor_k);
		params_.primary_disk.extra_beaming_exponent = static_cast<float>(push.disk_doppler_beaming_exponent);
		params_.primary_disk.color_saturation = static_cast<float>(push.disk_color_saturation);
		params_.body_render_lod_pixel_threshold = push.body_render_lod_pixel_threshold;
		params_.body_render_low_power_mode = (push.body_render_low_power_mode != 0U);
		params_.body_noise_octaves = push.body_noise_octaves;
		params_.body_render_point_pixel_threshold = push.body_render_point_pixel_threshold;

		const double r = push.observer_position[1];
		const double theta = push.observer_position[2];
		const double phi = push.observer_position[3];
		if (std::isfinite(r) && std::isfinite(theta) && std::isfinite(phi) && r > 1e-9) {
			const double sin_theta = std::sin(theta);
			camera_.position = {
				r * sin_theta * std::cos(phi),
				r * sin_theta * std::sin(phi),
				r * std::cos(theta)
			};
			sync_camera_spherical_from_cartesian();
			camera_.orbit_distance = camera_.radius;
		}
		if (push.field_of_view_rad > 0.05) {
			camera_.fov_deg = push.field_of_view_rad * (180.0 / std::numbers::pi_v<double>);
			params_.camera_fov_deg = camera_.fov_deg;
		}

		state_version_.fetch_add(1, std::memory_order_release);
	}

	[[nodiscard]] std::vector<Relativistic::Render::GpuBodyGpuLayout> build_gpu_body_layouts() const {
		std::lock_guard<std::recursive_mutex> bodies_lock(nbody_system_.bodies_mutex());
		const auto& bodies = nbody_system_.bodies();
		std::vector<Relativistic::Render::GpuBodyGpuLayout> layouts;
		layouts.reserve(bodies.size());

		uint32_t complex_cursor = 0U;
		for (const auto& b : bodies) {
			if (!b.enabled) continue;
			layouts.push_back(Relativistic::Render::GpuBodyGpuLayout::from(make_gpu_body_data(b, complex_cursor)));
		}
		return layouts;
	}
};

}
