#pragma once

#include "relativistic/capture/capture_coordinator.hpp"
#include "relativistic/interferometry/visibility_synthesis.hpp"
#include "relativistic/io/capture/screenshot_capture_settings.hpp"
#include "relativistic/io/capture/screenshot_exporter.hpp"
#include "relativistic/io/capture/video_capture_settings.hpp"
#include "relativistic/metrics/kerr_invariants.hpp"
#include "relativistic/metrics/kerr.hpp"
#include "relativistic/observer/camera_projections.hpp"
#include "relativistic/observer/observer_lapse.hpp"
#include "relativistic/optics/disk_thermal_profile.hpp"
#include "relativistic/optics/geodesic_ray_probe.hpp"
#include "relativistic/optics/textures/earth_texture_image.hpp"
#include "relativistic/orchestrator/performance_profiler.hpp"
#include "relativistic/orchestrator/scene_diagnostics.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/render/geodesic_compute_pipeline.hpp"
#include "relativistic/render/viewport_display_config.hpp"
#include "relativistic/ui/gpu_quality_evaluator.hpp"
#include "relativistic/ui/hud/hud_element_registry.hpp"
#include "relativistic/ui/hud/hud_layout_config.hpp"
#include "relativistic/ui/hud/hud_linked_readouts.hpp"
#include "relativistic/ui/input/input_actions.hpp"
#include "relativistic/ui/interactive_camera_controller.hpp"
#include "relativistic/ui/metric_catalog.hpp"
#include "relativistic/ui/schematic/schematic_primary_source_overlay.hpp"
#include "relativistic/ui/schematic/schematic_view_renderer.hpp"
#include "relativistic/ui/schematic/spatial_reference/spatial_reference_renderer.hpp"
#include "relativistic/ui/utils/coordinate_display.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include "relativistic/ui/viewport/viewport_display_resampler.hpp"
#include "relativistic/units/unit_system.hpp"
#include <imgui.h>
#include <GLFW/glfw3.h>
#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#else
#include <GL/gl.h>
#endif
#include <vector>
#include <string>
#include <cstdio>
#include <cmath>
#include <numbers>
#include <algorithm>
#include <chrono>
#include <functional>
#include <limits>
#include <thread>
#include <atomic>
#include <mutex>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

#ifndef GL_RGBA32F
#define GL_RGBA32F 0x8814
#endif

namespace Relativistic::UI {

class ViewportPrimaryWindow {
private:
	Orchestrator::SimulationOrchestrator<1024>& orchestrator_;
	InteractiveCameraController& camera_controller_;
	HudLayoutConfig& hud_layout_;
	SchematicViewConfig& schematic_cfg_;
	SpatialReferenceConfig& spatial_cfg_;
	Render::GeodesicComputePipeline pipeline_;
	ViewportDisplayResampler resampler_{};
	GpuQualityEvaluator quality_evaluator_{};
	double effective_fov_rad_{1.0471975511965976};
	bool effective_allsky_preserve_aspect_{true};
	SchematicViewRenderer schematic_renderer_{};
	SpatialReferenceRenderer spatial_renderer_{};
	uint32_t gl_texture_id_{0};
	uint32_t current_width_{1280};
	uint32_t current_height_{720};
	float resolution_scale_{1.0f};
	std::vector<float> color_upload_buffer_{};
	std::vector<Render::GpuPixelOutput> display_framebuffer_{};
	bool is_hovered_{false};
	bool is_focused_{false};
	double zoom_level_{1.0};
	bool window_visible_{true};
	uint32_t allocated_texture_w_{0};
	uint32_t allocated_texture_h_{0};
	Render::GpuCameraPushConstants last_camera_constants_{};
	Render::GpuCameraPushConstants presented_camera_constants_{};
	bool has_presented_constants_{false};
	double last_logical_time_{-1.0};
	double last_precision_selector_{-1.0};
	uint64_t last_synced_version_{0};
	uint64_t last_earth_texture_revision_{0};
	uint64_t last_complex_scene_version_{0};
	Render::ComplexSceneGpuData complex_scene_cache_{};
	double last_scene_snapshot_time_{-1.0};
	uint32_t proximity_body_id_{0};
	int proximity_state_{0};
	bool force_rerender_{true};
	bool has_received_frame_{false};
	uint32_t interlace_phase_{0};
	double last_dispatch_clock_{0.0};
	float dynamic_resolution_multiplier_{1.0f};
	std::vector<double> frame_times_history_{};
	double current_frame_time_ms_{0.0};
	double rolling_average_time_ms_{0.0};
	bool has_sufficient_rolling_frames_{false};
	std::function<void()> fullscreen_toggle_callback_{};
	std::function<void()> open_screenshot_settings_callback_{};
	using AuxiliaryBodyProvider = std::function<void(std::vector<Render::GpuBodyData>&, const std::array<double, 3>&)>;
	AuxiliaryBodyProvider auxiliary_body_provider_{};
	uint64_t last_auxiliary_signature_{0};
	std::unique_ptr<Capture::CaptureCoordinator> capture_coordinator_{};
	bool capture_constants_valid_{false};
	ImVec2 viewport_content_size_{0.0f, 0.0f};
	ImVec2 viewport_window_origin_{0.0f, 0.0f};
	ImVec2 viewport_window_extent_{0.0f, 0.0f};
	Optics::RayProbeResult ray_probe_result_{};
	Optics::RayProbeQuery ray_probe_query_{};
	bool ray_probe_has_query_{false};
	bool ray_probe_active_{false};
	bool ray_probe_frozen_{false};
	int ray_probe_source_{0};
	ImVec2 ray_probe_texture_position_{0.5f, 0.5f};
	uint32_t display_frame_width_{0};
	uint32_t display_frame_height_{0};
	HudLinkedReadouts linked_readouts_{};
	HudElementCache hud_cache_{};
	bool cursor_inside_{false};
	uint32_t cursor_pixel_x_{0};
	uint32_t cursor_pixel_y_{0};
	ImVec2 cursor_uv_{0.0f, 0.0f};
	ImVec2 cursor_viewport_position_{0.0f, 0.0f};
	Optics::RayProbeResult cursor_probe_result_{};
	Optics::RayProbeQuery cursor_probe_query_{};
	bool cursor_probe_has_query_{false};
	bool tuner_frame_dispatched_{false};
	std::function<void()> settings_persist_callback_{};

	struct DynamicLookAtTarget {
		std::string label;
		std::array<double, 3> position{0.0, 0.0, 0.0};
		double recommended_distance{25.0};
	};

	[[nodiscard]] static uint32_t get_metric_id_from_name(std::string_view name) noexcept {
		return Orchestrator::SimulationOrchestrator<1024>::metric_name_to_id(name);
	}

	void track_camera_body_proximity() noexcept {
		const auto& camera = orchestrator_.camera();
		const Dynamics::PostNewtonianBody* nearest = nullptr;
		double nearest_ratio = std::numeric_limits<double>::max();
		for (const auto& body : orchestrator_.nbody_system().bodies()) {
			if (!body.enabled) continue;
			const double dx = body.position[0] - camera.position[0];
			const double dy = body.position[1] - camera.position[1];
			const double dz = body.position[2] - camera.position[2];
			const double ratio = std::sqrt(dx * dx + dy * dy + dz * dz) / std::max(body.effective_radius(), 1e-9);
			if (ratio < nearest_ratio) {
				nearest_ratio = ratio;
				nearest = &body;
			}
		}
		int state = 0;
		if (nearest != nullptr) {
			state = (nearest_ratio < 1.0) ? 2 : ((nearest_ratio < 2.0) ? 1 : 0);
		}
		const uint32_t id = (state != 0 && nearest != nullptr) ? nearest->id : 0U;
		if (state == proximity_state_ && id == proximity_body_id_) {
			return;
		}
		try {
			if (state == 0) {
				Core::log_trace("Camera left the proximity of body #" + std::to_string(proximity_body_id_));
			} else {
				const std::string name = nearest->has_name() ? std::string(nearest->name_view()) : std::string("unnamed");
				Core::log_trace(std::string(state == 2 ? "Camera is inside body #" : "Camera is within two radii of body #") + std::to_string(id) + " (" + name + ") at " + std::to_string(nearest_ratio) + " radii");
			}
		} catch (...) {
		}
		proximity_state_ = state;
		proximity_body_id_ = id;
	}

	void publish_scene_diagnostics() noexcept {
		track_camera_body_proximity();
		const double now = ImGui::GetTime();
		if (last_scene_snapshot_time_ >= 0.0 && (now - last_scene_snapshot_time_) < 0.5) {
			return;
		}
		last_scene_snapshot_time_ = now;
		try {
			Orchestrator::SceneDiagnostics::publish(orchestrator_);
		} catch (...) {
		}
	}

	void init_gl_texture() noexcept {
		if (gl_texture_id_ == 0) {
			glGenTextures(1, &gl_texture_id_);
			glBindTexture(GL_TEXTURE_2D, gl_texture_id_);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		}
	}

	[[nodiscard]] static ImVec2 measure_hud_block(const HudElementStyle& style, const std::vector<HudTextLine>& lines) noexcept {
		const float font_size = ImGui::GetFontSize() * style.scale;
		const float line_height = font_size + 3.0f;
		constexpr float horizontal_gap = 18.0f;
		float max_width = 0.0f;
		float total_width = 0.0f;
		for (const auto& line : lines) {
			const ImVec2 sz = ImGui::CalcTextSize(line.text.c_str());
			max_width = std::max(max_width, sz.x * style.scale);
			total_width += sz.x * style.scale;
		}
		if (style.horizontal_layout && lines.size() > 1) {
			total_width += horizontal_gap * static_cast<float>(lines.size() - 1);
		}
		return style.horizontal_layout
			? ImVec2(total_width, line_height)
			: ImVec2(max_width, line_height * static_cast<float>(lines.size()));
	}

	static void draw_hud_block_at(ImDrawList* draw_list, const ImVec2& screen_pos, const HudElementStyle& style, const std::vector<HudTextLine>& lines) noexcept {
		if (lines.empty()) return;

		const float font_size = ImGui::GetFontSize() * style.scale;
		const float line_height = font_size + 3.0f;
		constexpr float horizontal_gap = 18.0f;
		const ImVec2 block_size = measure_hud_block(style, lines);

		std::vector<ImVec2> line_sizes;
		line_sizes.reserve(lines.size());
		for (const auto& line : lines) {
			const ImVec2 sz = ImGui::CalcTextSize(line.text.c_str());
			line_sizes.push_back(ImVec2(sz.x * style.scale, sz.y * style.scale));
		}

		if (style.show_background) {
			draw_list->AddRectFilled(
				ImVec2(screen_pos.x - 6.0f, screen_pos.y - 4.0f),
				ImVec2(screen_pos.x + block_size.x + 6.0f, screen_pos.y + block_size.y + 4.0f),
				IM_COL32(10, 12, 18, static_cast<int>(std::clamp(style.background_opacity, 0.0f, 1.0f) * 255.0f)),
				4.0f
			);
		}

		float cursor_x = screen_pos.x;
		for (size_t i = 0; i < lines.size(); ++i) {
			const ImU32 col = (lines[i].color != 0)
				? lines[i].color
				: ImGui::ColorConvertFloat4ToU32(ImVec4(style.text_color[0], style.text_color[1], style.text_color[2], style.text_color[3]));
			if (style.horizontal_layout) {
				const ImVec2 line_pos(cursor_x, screen_pos.y);
				draw_list->AddText(nullptr, font_size, line_pos, col, lines[i].text.c_str());
				cursor_x += line_sizes[i].x + horizontal_gap;
			} else {
				const ImVec2 line_pos(screen_pos.x, screen_pos.y + line_height * static_cast<float>(i));
				draw_list->AddText(nullptr, font_size, line_pos, col, lines[i].text.c_str());
			}
		}
	}

	[[nodiscard]] bool follows_moving_target() const noexcept {
		const uint32_t mode = orchestrator_.parameters().camera_mode;
		return mode == static_cast<uint32_t>(CameraNavigationMode::SurfaceWalk);
	}

public:
	ViewportPrimaryWindow(
		Orchestrator::SimulationOrchestrator<1024>& orchestrator,
		InteractiveCameraController& cam_ctrl,
		HudLayoutConfig& hud_layout,
		SchematicViewConfig& schematic_cfg,
		SpatialReferenceConfig& spatial_cfg
	) : orchestrator_(orchestrator),
		camera_controller_(cam_ctrl),
		hud_layout_(hud_layout),
		schematic_cfg_(schematic_cfg),
		spatial_cfg_(spatial_cfg),
		pipeline_(Render::GeodesicPipelineConfig{
			.width = 1280,
			.height = 720,
			.precision = Render::PrecisionMode::NativeFloat64,
			.metric = Render::MetricId::Schwarzschild,
			.field_of_view_deg = 60.0,
			.max_steps = 2048,
			.initial_step = -0.05,
			.headless = false,
			.projection_mode = Observer::ProjectionMode::Equirectangular360
		}) {
		init_gl_texture();
		capture_coordinator_ = std::make_unique<Capture::CaptureCoordinator>(orchestrator_, pipeline_);
		capture_coordinator_->bind_frame_sources(
			[this]() -> std::optional<Render::GpuCameraPushConstants> { return build_capture_constants(); },
			[this]() -> std::vector<Render::GpuBodyData> { return collect_capture_bodies(); }
		);
	}

	~ViewportPrimaryWindow() {
		capture_coordinator_.reset();
		quality_evaluator_.shutdown();
		resampler_.shutdown();
		if (gl_texture_id_ != 0) {
			glDeleteTextures(1, &gl_texture_id_);
			gl_texture_id_ = 0;
		}
	}

	void request_rerender() noexcept {
		force_rerender_ = true;
	}

	void set_path_preview(const Capture::PathPreview* preview) {
		if (preview != nullptr) {
			schematic_renderer_.set_path_preview(*preview);
		} else {
			schematic_renderer_.clear_path_preview();
		}
	}

	void set_fullscreen_toggle_callback(std::function<void()> callback) noexcept {
		fullscreen_toggle_callback_ = std::move(callback);
	}

	void set_open_screenshot_settings_callback(std::function<void()> callback) noexcept {
		open_screenshot_settings_callback_ = std::move(callback);
	}

	void set_settings_persist_callback(std::function<void()> callback) noexcept {
		settings_persist_callback_ = std::move(callback);
	}

	void set_auxiliary_body_provider(AuxiliaryBodyProvider provider) {
		auxiliary_body_provider_ = std::move(provider);
		last_auxiliary_signature_ = 0;
		force_rerender_ = true;
	}

	void handle_zoom_scroll(double yoffset) noexcept {
		const auto& zoom_cfg = camera_controller_.config().zoom;
		zoom_level_ = std::clamp(zoom_level_ + yoffset * zoom_cfg.zoom_scroll_sensitivity * zoom_level_, zoom_cfg.min_zoom, zoom_cfg.max_zoom);
	}

	[[nodiscard]] Capture::CaptureCoordinator& capture_coordinator() noexcept {
		return *capture_coordinator_;
	}

	[[nodiscard]] const Capture::CaptureCoordinator& capture_coordinator() const noexcept {
		return *capture_coordinator_;
	}

	[[nodiscard]] ImVec2 content_size() const noexcept {
		if (viewport_content_size_.x < 1.0f || viewport_content_size_.y < 1.0f) {
			return ImVec2(1280.0f, 720.0f);
		}
		return viewport_content_size_;
	}

	[[nodiscard]] ImVec2 window_center() const noexcept {
		if (viewport_window_extent_.x < 1.0f || viewport_window_extent_.y < 1.0f) {
			return ImGui::GetMainViewport()->GetCenter();
		}
		return ImVec2(viewport_window_origin_.x + viewport_window_extent_.x * 0.5f, viewport_window_origin_.y + viewport_window_extent_.y * 0.5f);
	}

	[[nodiscard]] std::optional<Render::GpuCameraPushConstants> build_capture_constants() const {
		Render::GpuCameraPushConstants constants = capture_constants_valid_
			? last_camera_constants_
			: orchestrator_.build_gpu_push_constants(current_width_, current_height_, orchestrator_.scheduler().snapshot().logical_time);
		const auto& params = orchestrator_.parameters();
		const auto& cam = orchestrator_.camera();
		const auto obs_sph = cam.spherical_coordinates();
		const auto orientation = cam.orientation_basis();

		constants.observer_position = {0.0, obs_sph[0], obs_sph[1], obs_sph[2]};
		constants.tetrad_e1 = {0.0, orientation.forward[0], orientation.forward[1], orientation.forward[2]};
		constants.tetrad_e2 = {0.0, orientation.right[0], orientation.right[1], orientation.right[2]};
		constants.tetrad_e3 = {0.0, orientation.up[0], orientation.up[1], orientation.up[2]};
		constants.field_of_view_rad = cam.fov_deg * (std::numbers::pi / 180.0);
		constants.camera_exposure = params.camera_exposure;
		const bool primary_bh = orchestrator_.has_primary_black_hole();
		if (!primary_bh && constants.metric_type != 7U && constants.metric_type != 8U && constants.metric_type != 9U && constants.metric_type != 10U && constants.metric_type != 11U && constants.metric_type != 12U) {
			constants.metric_type = static_cast<uint32_t>(Render::MetricId::FlatMinkowski);
		}
		constants.metric_mass = primary_bh ? params.mass : 0.0;
		constants.metric_spin = primary_bh ? params.spin : 0.0;
		constants.metric_charge = primary_bh ? params.charge : 0.0;
		constants.quantum_gamma0 = params.quantum_gamma0;
		constants.quantum_alpha_loop = params.quantum_alpha_loop;
		constants.quantum_chi_anom = params.quantum_chi_anom;
		constants.quantum_l_planck = params.quantum_l_planck;
		if (!primary_bh) {
			constants.horizon_radius = 0.0;
		} else if (constants.metric_type == static_cast<uint32_t>(Render::MetricId::NullConeQuantum)) {
			const Metrics::NullConeQuantumMetric<double> qm(
				constants.metric_mass,
				params.quantum_gamma0,
				params.quantum_alpha_loop,
				params.quantum_chi_anom,
				params.quantum_l_planck,
				orchestrator_.constants_engine().sim_speed_of_light(),
				orchestrator_.constants_engine().sim_gravitational_constant()
			);
			constants.horizon_radius = qm.outer_horizon_radius();
		} else {
			const double r_g = constants.metric_mass;
			const double a = std::clamp(constants.metric_spin, -0.9999 * constants.metric_mass, 0.9999 * constants.metric_mass);
			constants.horizon_radius = r_g + std::sqrt(std::max(r_g * r_g - a * a, 0.0));
		}
		constants.time = orchestrator_.scheduler().snapshot().logical_time;
		orchestrator_.apply_dark_matter_constants(constants);
		orchestrator_.apply_cosmology_constants(constants);
		constants.sky = Render::GpuSkyProfile::from(params.sky);
		constants.sky.time_seconds = constants.time;
		constants.disk_temperature_scale_k = params.disk_temperature_scale_k;
		constants.disk_temperature_floor_k = params.disk_temperature_floor_k;
		constants.disk_doppler_beaming_exponent = params.disk_doppler_beaming_exponent;
		constants.disk_color_saturation = params.disk_color_saturation;
		orchestrator_.apply_primary_disk_constants(constants);

		double source_mass_scale = 0.0;
		double source_extent = 0.0;
		if (!primary_bh) {
			std::lock_guard<std::recursive_mutex> lock(orchestrator_.nbody_system().bodies_mutex());
			for (const auto& b : orchestrator_.nbody_system().bodies()) {
				if (!b.enabled) continue;
				const double dist = std::sqrt(b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2]);
				const double extent = dist + std::max(b.effective_radius(), b.is_spacetime_source ? (static_cast<double>(b.accretion_disk.outer_radius_mass_units) * std::max(b.mass, 1e-6)) : 0.0);
				source_extent = std::max(source_extent, extent);
				if (b.is_spacetime_source) {
					source_mass_scale += b.mass;
				}
			}
		}

		constexpr double kUnboundedRenderDistance = 1.0e7;
		double configured_distance = kUnboundedRenderDistance;
		if (params.render_distance_scale > 0.0) {
			if (primary_bh) {
				configured_distance = params.render_distance_scale * params.mass;
			} else if (source_mass_scale > 0.0) {
				configured_distance = std::max(params.render_distance_scale * source_mass_scale, source_extent * 2.5);
			}
		}
		constants.escape_radius = std::max({configured_distance, obs_sph[0] * 2.0, source_extent * 2.0});
		return constants;
	}

	[[nodiscard]] std::vector<Render::GpuBodyData> collect_capture_bodies() const {
		std::vector<Render::GpuBodyData> bodies;
		std::lock_guard<std::recursive_mutex> body_lock(orchestrator_.nbody_system().bodies_mutex());
		const auto& nbody_sys = orchestrator_.nbody_system().bodies();
		bodies.reserve(nbody_sys.size());
		uint32_t complex_cursor = 0U;
		for (const auto& b : nbody_sys) {
			if (b.enabled) {
				bodies.push_back(orchestrator_.make_gpu_body_data(b, complex_cursor));
			}
		}
		if (auxiliary_body_provider_) {
			auxiliary_body_provider_(bodies, orchestrator_.camera().position);
		}
		return bodies;
	}

	void render_capture_overlay(const ImVec2& avail) noexcept {
		const auto& progress = capture_coordinator_->progress();
		const float panel_w = std::min(360.0f, std::max(avail.x - 40.0f, 120.0f));
		const float panel_h = 22.0f;
		const ImVec2 window_pos = ImGui::GetWindowPos();
		const ImVec2 top_left(window_pos.x + (avail.x - panel_w) * 0.5f, window_pos.y + avail.y - panel_h - 16.0f);
		const float fraction = std::clamp(static_cast<float>(progress.fraction()), 0.0f, 1.0f);
		ImDrawList* draw_list = ImGui::GetWindowDrawList();
		draw_list->AddRectFilled(top_left, ImVec2(top_left.x + panel_w, top_left.y + panel_h), IM_COL32(15, 15, 25, 210), 5.0f);
		draw_list->AddRectFilled(top_left, ImVec2(top_left.x + panel_w * fraction, top_left.y + panel_h), IM_COL32(60, 170, 255, 200), 5.0f);
		char text[96];
		std::snprintf(text, sizeof(text), "%s  %.0f%%", Capture::capture_phase_name(progress.phase()), static_cast<double>(fraction) * 100.0);
		draw_list->AddText(ImVec2(top_left.x + 8.0f, top_left.y + 3.0f), IM_COL32(235, 245, 255, 255), text);
	}

	[[nodiscard]] bool is_hovered() const noexcept {
		return is_hovered_;
	}

	[[nodiscard]] Render::GeodesicComputePipeline& pipeline_ref() noexcept {
		return pipeline_;
	}

	void configure_ray_probe(bool active, int source, bool frozen) noexcept {
		ray_probe_active_ = active;
		ray_probe_source_ = source;
		ray_probe_frozen_ = frozen;
	}

	[[nodiscard]] const Optics::RayProbeResult& ray_probe_result() const noexcept {
		return ray_probe_result_;
	}

	void set_linked_readouts(const HudLinkedReadouts& readouts) noexcept {
		linked_readouts_ = readouts;
	}

	[[nodiscard]] bool capture_intensity_image(Interferometry::IntensityImage& image, uint32_t size) const {
		const uint32_t frame_w = display_frame_width_;
		const uint32_t frame_h = display_frame_height_;
		if (size < 8U || frame_w == 0U || frame_h == 0U || display_framebuffer_.size() < static_cast<size_t>(frame_w) * static_cast<size_t>(frame_h)) {
			return false;
		}
		static const std::array<double, 4096> decode_table = [] {
			std::array<double, 4096> table{};
			for (size_t i = 0; i < table.size(); ++i) {
				const double encoded = static_cast<double>(i) / 4095.0;
				table[i] = (encoded <= 0.04045) ? (encoded / 12.92) : std::pow((encoded + 0.055) / 1.055, 2.4);
			}
			return table;
		}();
		const auto linearize = [](float value) noexcept -> size_t {
			return static_cast<size_t>(std::clamp(value, 0.0f, 1.0f) * 4095.0f + 0.5f);
		};

		const uint32_t side = std::min(frame_w, frame_h);
		const uint32_t origin_x = (frame_w - side) / 2U;
		const uint32_t origin_y = (frame_h - side) / 2U;
		image.size = size;
		image.pixels.assign(static_cast<size_t>(size) * size, 0.0);
		for (uint32_t j = 0; j < size; ++j) {
			const uint32_t y_begin = origin_y + static_cast<uint32_t>(static_cast<uint64_t>(j) * side / size);
			const uint32_t y_end = std::min(origin_y + side, std::max(y_begin + 1U, origin_y + static_cast<uint32_t>(static_cast<uint64_t>(j + 1U) * side / size)));
			for (uint32_t i = 0; i < size; ++i) {
				const uint32_t x_begin = origin_x + static_cast<uint32_t>(static_cast<uint64_t>(i) * side / size);
				const uint32_t x_end = std::min(origin_x + side, std::max(x_begin + 1U, origin_x + static_cast<uint32_t>(static_cast<uint64_t>(i + 1U) * side / size)));
				double sum = 0.0;
				uint32_t samples = 0;
				for (uint32_t y = y_begin; y < y_end; ++y) {
					for (uint32_t x = x_begin; x < x_end; ++x) {
						const auto& px = display_framebuffer_[static_cast<size_t>(y) * frame_w + x];
						sum += 0.2126 * decode_table[linearize(px.r)] + 0.7152 * decode_table[linearize(px.g)] + 0.0722 * decode_table[linearize(px.b)];
						++samples;
					}
				}
				image.pixels[static_cast<size_t>(j) * size + i] = (samples > 0U) ? (sum / static_cast<double>(samples)) : 0.0;
			}
		}

		const auto& cam = orchestrator_.camera();
		const auto& params = orchestrator_.parameters();
		const double mass = std::max(params.mass, 1e-9);
		const double fov_rad = cam.fov_deg * (std::numbers::pi / 180.0);
		const double vertical_extent = (params.projection_mode <= 1U) ? (2.0 * std::tan(0.5 * fov_rad)) : fov_rad;
		const double extent = vertical_extent * static_cast<double>(side) / static_cast<double>(frame_h);
		image.observer_radius = cam.radius;
		image.simulation_pixel_scale_rad = cam.radius * extent / mass / static_cast<double>(size);
		return true;
	}

	[[nodiscard]] Optics::RayProbeQuery build_ray_probe_query(uint32_t pixel_x, uint32_t pixel_y, uint32_t frame_w, uint32_t frame_h, double escape_radius, const Render::GpuDiskProfile& disk_profile) const {
		constexpr uint32_t kProbeMaxSteps = 16384U;
		const auto& params = orchestrator_.parameters();
		const auto& cam = orchestrator_.camera();
		const auto spherical = cam.spherical_coordinates();
		const auto basis = cam.orientation_basis();
		const double aspect = static_cast<double>(frame_w) / static_cast<double>(frame_h);
		const double v_raw = 1.0 - (static_cast<double>(pixel_y) + 0.5) / static_cast<double>(frame_h) * 2.0;
		const double u_raw = (static_cast<double>(pixel_x) + 0.5) / static_cast<double>(frame_w) * 2.0 - 1.0;
		const bool all_sky = (params.projection_mode == 3U || params.projection_mode == 7U);
		const bool preserve_allsky = all_sky && effective_allsky_preserve_aspect_;
		const double u_coord = all_sky ? ((preserve_allsky && aspect < 2.0) ? (u_raw * aspect * 0.5) : u_raw) : (u_raw * aspect);
		const double v_norm = (preserve_allsky && aspect > 2.0) ? (v_raw * (2.0 / aspect)) : v_raw;
		const auto n_local = Observer::CameraProjector<double>::compute_ray_direction(
			static_cast<Observer::ProjectionMode>(params.projection_mode),
			u_coord, v_norm, effective_fov_rad_
		);

		Optics::RayProbeQuery query;
		query.metric_type = get_metric_id_from_name(orchestrator_.active_metric_name());
		query.mass = params.mass;
		query.spin = params.spin;
		query.charge = params.charge;
		query.cosmological_lambda = params.cosmological_lambda;
		query.observer_radius = spherical[0];
		query.observer_theta = spherical[1];
		query.observer_phi = spherical[2];
		for (size_t i = 0; i < 3; ++i) {
			query.direction[i] = n_local[0] * basis.forward[i] + n_local[2] * basis.right[i] + n_local[1] * basis.up[i];
		}
		query.escape_radius = escape_radius;
		query.max_steps = std::min(params.max_ray_steps, kProbeMaxSteps);
		query.step_size_factor = params.integration_step_factor;
		query.min_step_size = params.integration_min_step;
		query.max_step_size = params.integration_max_step;
		query.far_field_step_scale = params.far_field_step_scale;
		query.pole_guard_precision_scale = params.pole_guard_precision_scale;
		query.disk_enabled = disk_profile.enabled > 0.5f;
		query.disk_inner_radius_scale = static_cast<double>(disk_profile.inner_radius_scale);
		query.disk_outer_radius_mass_units = static_cast<double>(disk_profile.outer_radius_mass_units);
		query.disk_peak_temperature_k = static_cast<double>(disk_profile.peak_temperature_k);
		query.disk_floor_temperature_k = static_cast<double>(disk_profile.floor_temperature_k);
		query.disk_temperature_exponent = static_cast<double>(disk_profile.temperature_exponent);
		query.disk_zero_torque_strength = static_cast<double>(disk_profile.zero_torque_strength);
		query.disk_temperature_normalization = static_cast<double>(disk_profile.temperature_normalization);
		query.pixel_x = pixel_x;
		query.pixel_y = pixel_y;
		return query;
	}

	void update_cursor_state(bool image_hovered, const ImVec2& image_pos, const ImVec2& avail, const ImVec2& uv0, const ImVec2& uv1, double escape_radius, const Render::GpuDiskProfile& disk_profile) {
		cursor_inside_ = false;
		const auto& style = hud_layout_.element(HudElementId::CursorReadout);
		if (!image_hovered || !hud_layout_.master_enabled || !style.enabled || avail.x < 1.0f || avail.y < 1.0f) {
			return;
		}
		const uint32_t frame_w = (display_frame_width_ > 0U) ? display_frame_width_ : current_width_;
		const uint32_t frame_h = (display_frame_height_ > 0U) ? display_frame_height_ : current_height_;
		if (frame_w == 0U || frame_h == 0U) {
			return;
		}
		const ImVec2 mouse = ImGui::GetMousePos();
		const float fx = std::clamp((mouse.x - image_pos.x) / avail.x, 0.0f, 1.0f);
		const float fy = std::clamp((mouse.y - image_pos.y) / avail.y, 0.0f, 1.0f);
		cursor_viewport_position_ = ImVec2(mouse.x - image_pos.x, mouse.y - image_pos.y);
		cursor_uv_ = ImVec2(uv0.x + fx * (uv1.x - uv0.x), uv0.y + fy * (uv1.y - uv0.y));
		cursor_pixel_x_ = std::min(frame_w - 1U, static_cast<uint32_t>(std::clamp(cursor_uv_.x, 0.0f, 1.0f) * static_cast<float>(frame_w)));
		cursor_pixel_y_ = std::min(frame_h - 1U, static_cast<uint32_t>(std::clamp(cursor_uv_.y, 0.0f, 1.0f) * static_cast<float>(frame_h)));
		cursor_inside_ = true;

		const Optics::RayProbeQuery query = build_ray_probe_query(cursor_pixel_x_, cursor_pixel_y_, frame_w, frame_h, escape_radius, disk_profile);
		if (cursor_probe_has_query_ && query == cursor_probe_query_) {
			return;
		}
		cursor_probe_query_ = query;
		cursor_probe_has_query_ = true;
		cursor_probe_result_ = Optics::GeodesicRayProbe::trace(query);
	}

	void update_ray_probe(bool image_hovered, const ImVec2& image_pos, const ImVec2& avail, const ImVec2& uv0, const ImVec2& uv1, double escape_radius, const Render::GpuDiskProfile& disk_profile) {
		if (!ray_probe_active_ || ray_probe_frozen_ || avail.x < 1.0f || avail.y < 1.0f) {
			return;
		}
		if (ray_probe_source_ == 1) {
			ray_probe_texture_position_ = ImVec2(0.5f * (uv0.x + uv1.x), 0.5f * (uv0.y + uv1.y));
		} else if (image_hovered) {
			const ImVec2 mouse = ImGui::GetMousePos();
			const float fx = std::clamp((mouse.x - image_pos.x) / avail.x, 0.0f, 1.0f);
			const float fy = std::clamp((mouse.y - image_pos.y) / avail.y, 0.0f, 1.0f);
			ray_probe_texture_position_ = ImVec2(uv0.x + fx * (uv1.x - uv0.x), uv0.y + fy * (uv1.y - uv0.y));
		} else if (ray_probe_has_query_) {
			return;
		} else {
			ray_probe_texture_position_ = ImVec2(0.5f * (uv0.x + uv1.x), 0.5f * (uv0.y + uv1.y));
		}

		const uint32_t frame_w = (display_frame_width_ > 0U) ? display_frame_width_ : current_width_;
		const uint32_t frame_h = (display_frame_height_ > 0U) ? display_frame_height_ : current_height_;
		if (frame_w == 0U || frame_h == 0U) {
			return;
		}
		const uint32_t pixel_x = std::min(frame_w - 1U, static_cast<uint32_t>(std::clamp(ray_probe_texture_position_.x, 0.0f, 1.0f) * static_cast<float>(frame_w)));
		const uint32_t pixel_y = std::min(frame_h - 1U, static_cast<uint32_t>(std::clamp(ray_probe_texture_position_.y, 0.0f, 1.0f) * static_cast<float>(frame_h)));

		const Optics::RayProbeQuery query = build_ray_probe_query(pixel_x, pixel_y, frame_w, frame_h, escape_radius, disk_profile);

		if (ray_probe_has_query_ && query == ray_probe_query_) {
			return;
		}
		ray_probe_query_ = query;
		ray_probe_has_query_ = true;
		ray_probe_result_ = Optics::GeodesicRayProbe::trace(query);
	}

	void draw_ray_probe_marker(ImDrawList* draw_list, const ImVec2& image_pos, const ImVec2& avail, const ImVec2& uv0, const ImVec2& uv1) const {
		if (!ray_probe_active_ || !ray_probe_result_.valid) {
			return;
		}
		const float span_x = uv1.x - uv0.x;
		const float span_y = uv1.y - uv0.y;
		if (span_x <= 0.0f || span_y <= 0.0f) {
			return;
		}
		const float fx = (ray_probe_texture_position_.x - uv0.x) / span_x;
		const float fy = (ray_probe_texture_position_.y - uv0.y) / span_y;
		if (fx < 0.0f || fx > 1.0f || fy < 0.0f || fy > 1.0f) {
			return;
		}
		const ImVec2 center(image_pos.x + fx * avail.x, image_pos.y + fy * avail.y);
		ImU32 color = IM_COL32(120, 220, 255, 235);
		if (ray_probe_result_.disk_hit) color = IM_COL32(255, 180, 60, 235);
		else if (ray_probe_result_.termination == Optics::RayTermination::HorizonAbsorbed) color = IM_COL32(255, 80, 70, 235);
		draw_list->AddCircle(center, 9.0f, color, 24, 1.8f);
		draw_list->AddLine(ImVec2(center.x - 15.0f, center.y), ImVec2(center.x - 5.0f, center.y), color, 1.6f);
		draw_list->AddLine(ImVec2(center.x + 5.0f, center.y), ImVec2(center.x + 15.0f, center.y), color, 1.6f);
		draw_list->AddLine(ImVec2(center.x, center.y - 15.0f), ImVec2(center.x, center.y - 5.0f), color, 1.6f);
		draw_list->AddLine(ImVec2(center.x, center.y + 5.0f), ImVec2(center.x, center.y + 15.0f), color, 1.6f);
		char label[64];
		std::snprintf(label, sizeof(label), "g=%.4f%s", ray_probe_result_.spectral_shift_g, ray_probe_frozen_ ? " [frozen]" : "");
		draw_list->AddText(ImVec2(center.x + 14.0f, center.y + 10.0f), color, label);
	}

	void render(GLFWwindow* window, double dt, bool fullscreen_bg) {
		const auto frame_render_start_ = std::chrono::steady_clock::now();
		if (fullscreen_bg) {
			ImGui::SetNextWindowPos(ImGui::GetMainViewport()->WorkPos);
			ImGui::SetNextWindowSize(ImGui::GetMainViewport()->WorkSize);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
			window_visible_ = ImGui::Begin("Primary Relativistic Viewport", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
		} else {
			ImGui::SetNextWindowPos(ImVec2(340.0f, 35.0f), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowSize(ImVec2(1130.0f, 705.0f), ImGuiCond_FirstUseEver);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
			window_visible_ = ImGui::Begin("Primary Relativistic Viewport", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		}

		if (!window_visible_) {
			ImGui::End();
			if (fullscreen_bg) {
				ImGui::PopStyleVar(2);
			} else {
				ImGui::PopStyleVar(1);
			}
			return;
		}

		is_hovered_ = ImGui::IsWindowHovered();
		is_focused_ = ImGui::IsWindowFocused();
		viewport_window_origin_ = ImGui::GetWindowPos();
		viewport_window_extent_ = ImGui::GetWindowSize();

		{
			auto& tuner = orchestrator_.auto_tuner();
			auto& hw = tuner.hardware();
			hw.logical_cpu_cores = std::max(1U, std::thread::hardware_concurrency());
			hw.vulkan_compute_available = pipeline_.gpu_compute_available();
			hw.vulkan_fp64_supported = pipeline_.context().supports_fp64();
			const auto& dev_info = pipeline_.context().device_info();
			hw.vulkan_api_version = dev_info.api_version;
			hw.vulkan_vendor_id = dev_info.vendor_id;
			hw.vulkan_device_id = dev_info.device_id;
			if (hw.gl_renderer.empty()) {
				const char* gl_v = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
				const char* gl_r = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
				hw.gl_vendor = (gl_v != nullptr) ? gl_v : "";
				hw.gl_renderer = (gl_r != nullptr) ? gl_r : "";
			}
			hw.viewport_width = current_width_;
			hw.viewport_height = current_height_;
			hw.active_metric = orchestrator_.active_metric_name();
			hw.active_integrator = orchestrator_.active_integrator_name();
			hw.active_body_count = orchestrator_.nbody_system().body_count();
			hw.gpu_supports_current_scene = pipeline_.gpu_path_supported(last_camera_constants_, hw.active_body_count);
			const auto active_prec_mode = static_cast<Render::PrecisionMode>(
				std::clamp(static_cast<int>(orchestrator_.get_custom_param("precision_mode", 0.0) + 0.5), 0, 2)
			);
			hw.compatible_gpu_count = pipeline_.compatible_gpu_count(active_prec_mode);
			hw.multi_gpu_available = pipeline_.multi_gpu_available(active_prec_mode);
			{
				const auto& p_hw = orchestrator_.parameters();
				hw.sky_enabled = p_hw.sky.enabled;
				hw.sky_cache_eligible = p_hw.sky.enabled && (p_hw.sky_background_source == 0U) && !p_hw.sky.dynamic_motion;
				hw.primary_disk_enabled = p_hw.primary_disk.enabled;
				hw.has_primary_black_hole = orchestrator_.has_primary_black_hole();
			}

			if (tuner.is_running() && !capture_coordinator_->suppresses_live_render()) {
				tuner.advance_timer(dt);
				if (tuner.has_pending_profile_apply() && !pipeline_.is_rendering()) {
					orchestrator_.apply_performance_profile(tuner.consume_pending_profile());
					orchestrator_.parameters().performance_preset = Orchestrator::SimulationOrchestrator<1024>::CUSTOM_PERFORMANCE_PRESET;
					force_rerender_ = true;
					tuner_frame_dispatched_ = false;
				} else if (tuner.wants_rerender_dispatch() && !pipeline_.is_rendering()) {
					force_rerender_ = true;
				}
			}

			if (tuner.consume_restore_request()) {
				orchestrator_.apply_performance_profile(tuner.backup_profile());
				orchestrator_.parameters().performance_preset = Orchestrator::SimulationOrchestrator<1024>::CUSTOM_PERFORMANCE_PRESET;
				force_rerender_ = true;
				tuner_frame_dispatched_ = false;
			}

			if (tuner.consume_completion_notification()) {
				orchestrator_.apply_performance_preset(Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET);
				force_rerender_ = true;
				tuner_frame_dispatched_ = false;
				if (tuner.consume_benchmark_capture_request() && !orchestrator_.profiler().is_capturing()) {
					orchestrator_.profiler().start_capture("Auto-Tuned Optimal", std::nullopt, size_t{60}, ImGui::GetTime());
				}
				if (settings_persist_callback_) {
					settings_persist_callback_();
				}
			}
		}

			const auto& params = orchestrator_.parameters();
			resolution_scale_ = static_cast<float>(params.resolution_scale);
			if (params.use_gpu_compute && !pipeline_.gpu_compute_available()) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::UseGpuCompute, 0.0)));
			}
			pipeline_.set_gpu_compute_enabled(params.use_gpu_compute);
			pipeline_.set_multi_gpu_enabled(params.multi_gpu_enabled);
			pipeline_.set_multi_gpu_load_balance_smoothing(params.multi_gpu_load_balance_smoothing);
			pipeline_.set_reconstruction_config(params.reconstruction_mode, params.discontinuity_blend_threshold);
			pipeline_.set_cpu_fallback_during_compile(params.cpu_fallback_during_gpu_compile);

			const auto& active_keybinds = camera_controller_.config().keybinds;
			const bool is_navigating = (is_hovered_ || is_focused_) && (
				camera_controller_.is_in_motion() ||
				active_keybinds.is_pressed(InputAction::MoveForward, window) ||
				active_keybinds.is_pressed(InputAction::MoveBackward, window) ||
				active_keybinds.is_pressed(InputAction::MoveLeft, window) ||
				active_keybinds.is_pressed(InputAction::MoveRight, window)
			);

			float active_scale = resolution_scale_;
			if (is_navigating) {
				switch (static_cast<Orchestrator::MotionQualityMode>(params.motion_quality_mode)) {
					case Orchestrator::MotionQualityMode::Disabled:
						active_scale = resolution_scale_;
						break;
					case Orchestrator::MotionQualityMode::Fixed:
						active_scale = static_cast<float>(params.motion_quality_scale);
						break;
					case Orchestrator::MotionQualityMode::Automatic:
					default:
						active_scale = std::clamp(resolution_scale_ * 0.65f, 0.1f, resolution_scale_);
						break;
				}
				active_scale = std::clamp(active_scale, 0.01f, 2.0f);
			}

			if (params.dynamic_resolution_enabled) {
				const double target_frame_ms = 1000.0 / std::max(params.dynamic_resolution_target_fps, 1.0);
				const double last_frame_ms = pipeline_.telemetry().execution_time_ms;
				if (last_frame_ms > target_frame_ms * 1.08) {
					dynamic_resolution_multiplier_ = std::max(dynamic_resolution_multiplier_ * 0.94f, 0.25f);
				} else if (last_frame_ms > 0.0 && last_frame_ms < target_frame_ms * 0.82) {
					dynamic_resolution_multiplier_ = std::min(dynamic_resolution_multiplier_ * 1.03f, 1.0f);
				}
			} else {
				dynamic_resolution_multiplier_ = 1.0f;
			}
			active_scale = std::clamp(active_scale * dynamic_resolution_multiplier_, 0.01f, 2.0f);
			if (capture_coordinator_->locks_live_resolution()) {
				active_scale = std::clamp(resolution_scale_ * capture_coordinator_->live_resolution_multiplier(), 0.01f, 4.0f);
			}

			const ImVec2 avail = ImGui::GetContentRegionAvail();
			viewport_content_size_ = avail;
			const ImVec2 fb_scale = ImGui::GetIO().DisplayFramebufferScale;
			const auto vp_layout = Render::compute_viewport_layout(
				avail.x, avail.y, fb_scale.x, fb_scale.y, active_scale,
				orchestrator_.camera().fov_deg * (std::numbers::pi / 180.0),
				params.projection_mode, params.viewport_display
			);
			effective_fov_rad_ = vp_layout.effective_fov_rad;
			effective_allsky_preserve_aspect_ = vp_layout.allsky_preserve_aspect;
			const uint32_t target_w = vp_layout.render_w;
			const uint32_t target_h = vp_layout.render_h;

			if (target_w != current_width_ || target_h != current_height_) {
				current_width_ = target_w;
				current_height_ = target_h;
				pipeline_.resize(current_width_, current_height_);
				color_upload_buffer_.assign(static_cast<size_t>(current_width_) * static_cast<size_t>(current_height_) * 4, 0.0f);
				force_rerender_ = true;
			}

			std::unique_lock<std::recursive_mutex> body_snapshot_lock(orchestrator_.nbody_system().bodies_mutex());
			if (!capture_coordinator_->drives_camera()) {
				if (is_hovered_ || is_focused_) {
					const auto camera_update_stage_timer = orchestrator_.profiler().scoped_stage(Orchestrator::ProfilerTaskStage::CameraUpdate);
					camera_controller_.update(window, dt, is_hovered_);
				} else {
					camera_controller_.follow_active_target(dt);
				}
			} else {
				camera_controller_.reset_follow_state();
			}

			const auto& cam = orchestrator_.camera();
			const auto obs_sph = cam.spherical_coordinates();
			publish_scene_diagnostics();

			if (params.schematic_mode_enabled) {
				cursor_inside_ = false;
				const ImVec2 schematic_origin = ImGui::GetCursorScreenPos();
				const ImVec2 schematic_pos(schematic_origin.x + vp_layout.display_pos_offset_x, schematic_origin.y + vp_layout.display_pos_offset_y);
				const ImVec2 schematic_size(vp_layout.display_size_x, vp_layout.display_size_y);
				if (vp_layout.has_bars) {
					const auto& bar_col = params.viewport_display.letterbox_color;
					ImGui::GetWindowDrawList()->AddRectFilled(
						schematic_origin,
						ImVec2(schematic_origin.x + avail.x, schematic_origin.y + avail.y),
						ImGui::ColorConvertFloat4ToU32(ImVec4(bar_col[0], bar_col[1], bar_col[2], 1.0f))
					);
				}
				const auto schematic_projection_mode = schematic_cfg_.human_perspective_mode
					? Observer::ProjectionMode::Pinhole
					: schematic_cfg_.projection_mode;
				{
					const auto schematic_stage_timer = orchestrator_.profiler().scoped_stage(Orchestrator::ProfilerTaskStage::SchematicOverlay);
					const double primary_horizon = Observer::CameraCollisionField::primary_horizon_radius(params, orchestrator_.active_metric_name());
					schematic_renderer_.configure(cam, schematic_projection_mode, vp_layout.effective_fov_rad, schematic_pos, schematic_size, 0.0, false, primary_horizon, vp_layout.allsky_preserve_aspect);
					schematic_renderer_.render(ImGui::GetWindowDrawList(), orchestrator_, schematic_cfg_, &spatial_cfg_);
				}
				ImGui::Dummy(avail);

				if (hud_layout_.element(HudElementId::ViewportToolbar).enabled) {
					render_viewport_toolbar(avail);
				}
				render_hud_overlay(avail, window);
				render_loading_indicator(avail);
				if (capture_coordinator_->is_busy()) {
					render_capture_overlay(avail);
				}

				ImGui::End();
				if (fullscreen_bg) {
					ImGui::PopStyleVar(2);
				} else {
					ImGui::PopStyleVar(1);
				}
				return;
			}

			Render::GpuCameraPushConstants cam_consts{};
			{
			const auto camera_constants_stage_timer = orchestrator_.profiler().scoped_stage(Orchestrator::ProfilerTaskStage::CameraConstantsBuild);
			cam_consts.screen_width = current_width_;
			cam_consts.screen_height = current_height_;
			cam_consts.field_of_view_rad = vp_layout.effective_fov_rad;
			const bool primary_bh = orchestrator_.has_primary_black_hole();
			cam_consts.metric_type = get_metric_id_from_name(orchestrator_.active_metric_name());
			if (!primary_bh && cam_consts.metric_type != 7U && cam_consts.metric_type != 8U && cam_consts.metric_type != 9U && cam_consts.metric_type != 10U && cam_consts.metric_type != 11U && cam_consts.metric_type != 12U) {
				cam_consts.metric_type = static_cast<uint32_t>(Render::MetricId::FlatMinkowski);
			}
			cam_consts.metric_mass = primary_bh ? params.mass : 0.0;
			cam_consts.metric_spin = primary_bh ? params.spin : 0.0;
			cam_consts.metric_charge = primary_bh ? params.charge : 0.0;
			cam_consts.cosmological_lambda = params.cosmological_lambda;
			cam_consts.wormhole_throat = params.wormhole_throat;
			cam_consts.warp_velocity = params.warp_velocity;
			cam_consts.warp_bubble_radius = params.warp_bubble_radius;
			cam_consts.warp_wall_sharpness = params.warp_wall_sharpness;
			cam_consts.wormhole_tidal_potential = params.wormhole_tidal_potential;
			cam_consts.teves_critical_acceleration = params.teves_critical_acceleration;
			cam_consts.quantum_gamma0 = params.quantum_gamma0;
			cam_consts.quantum_alpha_loop = params.quantum_alpha_loop;
			cam_consts.quantum_chi_anom = params.quantum_chi_anom;
			cam_consts.quantum_l_planck = params.quantum_l_planck;
			cam_consts.camera_exposure = params.camera_exposure;
			cam_consts.tonemapping_mode = params.tonemapping_mode;
			if (!primary_bh) {
				cam_consts.horizon_radius = 0.0;
			} else if (cam_consts.metric_type == static_cast<uint32_t>(Render::MetricId::NullConeQuantum)) {
				const Metrics::NullConeQuantumMetric<double> qm(
					cam_consts.metric_mass,
					params.quantum_gamma0,
					params.quantum_alpha_loop,
					params.quantum_chi_anom,
					params.quantum_l_planck,
					orchestrator_.constants_engine().sim_speed_of_light(),
					orchestrator_.constants_engine().sim_gravitational_constant()
				);
				cam_consts.horizon_radius = qm.outer_horizon_radius();
			} else {
				const double r_g = cam_consts.metric_mass;
				const double a = std::clamp(cam_consts.metric_spin, -0.9999 * cam_consts.metric_mass, 0.9999 * cam_consts.metric_mass);
				cam_consts.horizon_radius = r_g + std::sqrt(std::max(r_g * r_g - a * a, 0.0));
			}
			double live_source_mass_scale = 0.0;
			double live_source_extent = 0.0;
			if (!primary_bh) {
				for (const auto& b : orchestrator_.nbody_system().bodies()) {
					if (!b.enabled) continue;
					const double dist = std::sqrt(b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2]);
					const double extent = dist + std::max(b.effective_radius(), b.is_spacetime_source ? (static_cast<double>(b.accretion_disk.outer_radius_mass_units) * std::max(b.mass, 1e-6)) : 0.0);
					live_source_extent = std::max(live_source_extent, extent);
					if (b.is_spacetime_source) {
						live_source_mass_scale += b.mass;
					}
				}
			}
			{
				constexpr double kUnboundedRenderDistance = 1.0e7;
				double configured_distance = kUnboundedRenderDistance;
				if (params.render_distance_scale > 0.0) {
					if (primary_bh) {
						configured_distance = params.render_distance_scale * params.mass;
					} else if (live_source_mass_scale > 0.0) {
						configured_distance = std::max(params.render_distance_scale * live_source_mass_scale, live_source_extent * 2.5);
					}
				}
				cam_consts.escape_radius = std::max({configured_distance, obs_sph[0] * 2.0, live_source_extent * 2.0});
			}
			cam_consts.projection_mode = params.projection_mode;
			cam_consts.max_integration_steps = params.max_ray_steps;
			cam_consts.gpu_persistent_queue_enabled = params.gpu_persistent_queue_enabled ? 1U : 0U;
			cam_consts.gpu_persistent_tile_size = (params.gpu_persistent_tile_size == 8U) ? 8U : 16U;
			cam_consts.gpu_specialized_pipelines = params.gpu_specialized_pipelines ? 1U : 0U;
			cam_consts.step_size_factor = params.integration_step_factor;
			cam_consts.max_step_size = params.integration_max_step;
			cam_consts.min_step_size = std::min(params.integration_min_step, params.integration_max_step);
			cam_consts.render_flags = params.visual_overlays_flags;
			if (params.lod_enabled) {
				cam_consts.render_flags |= Render::RenderFlags::USE_LOD_SYSTEM;
			}
			if (params.adaptive_tile_prepass_enabled) {
				cam_consts.render_flags |= Render::RenderFlags::ADAPTIVE_TILE_PREPASS;
			}
			cam_consts.lod_distance_threshold = params.lod_distance_scale * (primary_bh ? params.mass : std::max(live_source_mass_scale, 1.0));
			cam_consts.lod_reduced_steps = params.lod_reduced_ray_steps;
			if (params.space_skipping_enabled) {
				cam_consts.render_flags |= Render::RenderFlags::SPACE_SKIP_ENABLED;
			}
			cam_consts.space_skip_radius_scale = params.space_skip_radius_scale;
			cam_consts.pole_guard_precision_scale = params.pole_guard_precision_scale;
			cam_consts.far_field_step_scale = params.far_field_step_scale;
			cam_consts.body_atmosphere_global_intensity = params.body_atmosphere_global_intensity;
			cam_consts.body_render_lod_pixel_threshold = params.body_render_lod_pixel_threshold;
			cam_consts.body_render_low_power_mode = params.body_render_low_power_mode ? 1U : 0U;
			cam_consts.body_noise_octaves = params.body_noise_octaves;
			cam_consts.body_render_point_pixel_threshold = params.body_render_point_pixel_threshold;
			if (params.body_shadows_enabled) {
				cam_consts.render_flags |= Render::RenderFlags::ENABLE_BODY_SHADOWS;
			}
			if (params.bodies_only_render_mode) {
				cam_consts.render_flags |= Render::RenderFlags::BODIES_ONLY_MODE;
			}
			if (params.body_disk_occlusion_enabled) {
				cam_consts.render_flags |= Render::RenderFlags::ENABLE_BODY_DISK_OCCLUSION;
			}
			if (vp_layout.allsky_preserve_aspect) {
				cam_consts.render_flags |= Render::RenderFlags::ALLSKY_PRESERVE_ASPECT;
			}
			const auto& sky = params.sky;
			cam_consts.sky = Render::GpuSkyProfile::from(sky);
			const auto snap = orchestrator_.scheduler().snapshot();
			cam_consts.sky.time_seconds = snap.logical_time;
			cam_consts.interlace_mode = params.interlace_rendering_enabled ? 1U : 0U;
			cam_consts.interlace_phase = interlace_phase_;
			cam_consts.sky_rotation_rad = sky.orientation_yaw_deg * (std::numbers::pi / 180.0);
			cam_consts.sky_hue_shift_rad = sky.hue_shift_deg * (std::numbers::pi / 180.0);
			cam_consts.sky_saturation = sky.saturation;
			cam_consts.sky_procedural_seed = sky.seed;
			cam_consts.sky_background_source = params.sky_background_source;
			cam_consts.sky_panorama_id = params.sky_panorama_id;
			cam_consts.sky_panorama_quality = params.sky_panorama_quality;

			const double master = std::max(sky.master_intensity, 0.0);
			if (!sky.enabled) {
				cam_consts.sky_star_density = 0.0;
				cam_consts.sky_star_brightness = 0.0;
				cam_consts.sky_nebula_intensity = 0.0;
				cam_consts.sky_grid_opacity = 0.0;
				cam_consts.sky_background_r = 0.0;
				cam_consts.sky_background_g = 0.0;
				cam_consts.sky_background_b = 0.0;
				cam_consts.sky_star_brightness_variation = 0.0;
				cam_consts.sky_star_size_variation = 0.0;
				cam_consts.sky_star_color_variation = 0.0;
				cam_consts.sky_star_temperature_bias = 0.0;
				cam_consts.sky_galaxy_density = 0.0;
				cam_consts.sky_galaxy_brightness = 0.0;
				cam_consts.sky_galaxy_size_scale = 0.0;
				cam_consts.sky_dust_density = 0.0;
				cam_consts.sky_dust_intensity = 0.0;
				cam_consts.sky_dust_scale = 0.0;
				cam_consts.sky_cluster_density = 0.0;
				cam_consts.sky_cluster_brightness = 0.0;
				cam_consts.sky_cluster_size_scale = 0.0;
			} else {
				cam_consts.sky_star_density = sky.stars_enabled ? (sky.star_density * sky.star_quality_factor) : 0.0;
				cam_consts.sky_star_brightness = sky.stars_enabled ? (sky.star_brightness * master) : 0.0;
				cam_consts.sky_nebula_intensity = sky.nebula_enabled ? (sky.nebula_intensity * master * sky.nebula_quality_factor) : 0.0;
				cam_consts.sky_grid_opacity = sky.grid_enabled ? (sky.grid_opacity * master) : 0.0;
				cam_consts.sky_background_r = static_cast<double>(sky.background_color[0]) * master;
				cam_consts.sky_background_g = static_cast<double>(sky.background_color[1]) * master;
				cam_consts.sky_background_b = static_cast<double>(sky.background_color[2]) * master;
				cam_consts.sky_star_brightness_variation = sky.star_brightness_variation;
				cam_consts.sky_star_size_variation = std::clamp((sky.star_size_max - sky.star_size_min) * 500.0, 0.0, 1.0);
				cam_consts.sky_star_color_variation = sky.star_color_variation;
				cam_consts.sky_star_temperature_bias = sky.star_temperature_bias;
				cam_consts.sky_galaxy_density = sky.galaxies_enabled ? sky.galaxy_density : 0.0;
				cam_consts.sky_galaxy_brightness = sky.galaxies_enabled ? (sky.galaxy_brightness * master) : 0.0;
				cam_consts.sky_galaxy_size_scale = sky.galaxy_size_scale;
				cam_consts.sky_dust_density = sky.dust_enabled ? (sky.dust_density * sky.dust_quality_factor) : 0.0;
				cam_consts.sky_dust_intensity = sky.dust_enabled ? (sky.dust_intensity * master * sky.dust_quality_factor) : 0.0;
				cam_consts.sky_dust_scale = sky.dust_scale;
				cam_consts.sky_cluster_density = sky.clusters_enabled ? (sky.cluster_density * sky.cluster_quality_factor) : 0.0;
				cam_consts.sky_cluster_brightness = sky.clusters_enabled ? (sky.cluster_brightness * master * sky.cluster_quality_factor) : 0.0;
				cam_consts.sky_cluster_size_scale = sky.cluster_size_scale;
			}
			if (sky.enabled && sky.grid_enabled && sky.grid_opacity > 0.0) {
				cam_consts.render_flags |= Render::RenderFlags::USE_GRID_SKYBOX;
			}
			cam_consts.disk_temperature_scale_k = params.disk_temperature_scale_k;
			cam_consts.disk_temperature_floor_k = params.disk_temperature_floor_k;
			cam_consts.disk_doppler_beaming_exponent = params.disk_doppler_beaming_exponent;
			cam_consts.disk_color_saturation = params.disk_color_saturation;
			cam_consts.observer_position = {0.0, obs_sph[0], obs_sph[1], obs_sph[2]};
			orchestrator_.apply_lighting_constants(cam_consts);
			orchestrator_.apply_primary_disk_constants(cam_consts);

			const auto orientation = cam.orientation_basis();

			cam_consts.tetrad_e0 = {1.0, 0.0, 0.0, 0.0};
			cam_consts.tetrad_e1 = {0.0, orientation.forward[0], orientation.forward[1], orientation.forward[2]};
			cam_consts.tetrad_e2 = {0.0, orientation.right[0], orientation.right[1], orientation.right[2]};
			cam_consts.tetrad_e3 = {0.0, orientation.up[0], orientation.up[1], orientation.up[2]};
			cam_consts.time = orchestrator_.scheduler().snapshot().logical_time;
			orchestrator_.apply_dark_matter_constants(cam_consts);
			orchestrator_.apply_cosmology_constants(cam_consts);
			}

			uint32_t total_enabled_bodies_this_frame = 0;
			std::vector<Render::GpuBodyData> gpu_bodies;
			if ((params.visual_overlays_flags & Render::RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) {
				const auto& nbody_sys = orchestrator_.nbody_system().bodies();
				gpu_bodies.reserve(nbody_sys.size());
				bool has_subsidiary_sources = false;
				for (const auto& b : nbody_sys) {
					if (b.enabled && b.is_spacetime_source) {
						has_subsidiary_sources = true;
						break;
					}
				}
				const bool lensing_present = (orchestrator_.has_primary_black_hole() && cam_consts.metric_type != 0U) || has_subsidiary_sources;
				const bool perspective_view = (params.projection_mode == 0U || params.projection_mode == 1U);
				const bool lighting_needs_all_bodies = params.body_shadows_enabled
					|| params.body_emission_lighting_enabled
					|| params.light_source_mode == static_cast<uint32_t>(Render::LightSourceMode::NearestEmissiveBody)
					|| params.light_source_mode == static_cast<uint32_t>(Render::LightSourceMode::SpecificBody);
				const bool cone_culling_enabled = perspective_view && !lensing_present && !lighting_needs_all_bodies;
				const double frame_aspect = static_cast<double>(current_width_) / static_cast<double>(std::max(current_height_, 1U));
				const double frustum_half_angle = std::atan(std::tan(cam_consts.field_of_view_rad * 0.5) * std::sqrt(1.0 + frame_aspect * frame_aspect));
				uint32_t complex_cursor = 0U;
				for (const auto& b : nbody_sys) {
					if (!b.enabled) continue;
					++total_enabled_bodies_this_frame;
					const bool has_complex = orchestrator_.complex_bodies().get(b.id).enabled;
					const uint32_t assigned_complex_idx = has_complex ? complex_cursor++ : 0xFFFFFFFFU;
					const double dx = b.position[0] - cam.position[0];
					const double dy = b.position[1] - cam.position[1];
					const double dz = b.position[2] - cam.position[2];
					const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
					if (dist > cam_consts.escape_radius) continue;
					if (cone_culling_enabled && dist > 1e-9) {
						const double cos_angle = std::clamp((dx * cam_consts.tetrad_e1[1] + dy * cam_consts.tetrad_e1[2] + dz * cam_consts.tetrad_e1[3]) / dist, -1.0, 1.0);
						const double angular_radius = std::asin(std::clamp((has_complex ? b.radius * 2.5 : b.radius) / dist, 0.0, 1.0));
						if (std::acos(cos_angle) > frustum_half_angle + angular_radius) continue;
					}
					Render::GpuBodyData bdata = orchestrator_.make_gpu_body_data(b);
					if (has_complex) {
						bdata.complex_shape_index = assigned_complex_idx;
						bdata.complex_render_flags = 1U;
					}
					gpu_bodies.push_back(bdata);
				}
			}
			if (auxiliary_body_provider_) {
				const size_t native_body_total = gpu_bodies.size();
				auxiliary_body_provider_(gpu_bodies, cam.position);
				uint64_t auxiliary_signature = 0;
				if (gpu_bodies.size() > native_body_total) {
					cam_consts.render_flags |= Render::RenderFlags::ENABLE_3D_BODY_RAYTRACING;
					auxiliary_signature = 1469598103934665603ULL;
					for (size_t i = native_body_total; i < gpu_bodies.size(); ++i) {
						const auto& beacon = gpu_bodies[i];
						for (size_t c = 0; c < 3; ++c) {
							auxiliary_signature = (auxiliary_signature ^ std::hash<double>{}(beacon.position[c])) * 1099511628211ULL;
						}
						auxiliary_signature = (auxiliary_signature ^ std::hash<double>{}(beacon.radius)) * 1099511628211ULL;
					}
				}
				if (auxiliary_signature != last_auxiliary_signature_) {
					force_rerender_ = true;
					last_auxiliary_signature_ = auxiliary_signature;
				}
			}
			cam_consts.body_count = static_cast<uint32_t>(gpu_bodies.size());

			const bool is_surface_walking_motion = (params.camera_mode == static_cast<uint32_t>(CameraNavigationMode::SurfaceWalk)) && camera_controller_.is_in_motion();
			const bool walk_refresh_suppressed = is_surface_walking_motion && !params.camera_motion_live_refresh;

			const double precision_selector = orchestrator_.get_custom_param("precision_mode", 0.0);
			const bool precision_changed = (precision_selector != last_precision_selector_);

			const uint64_t current_ver = orchestrator_.state_version();
			if (current_ver != last_synced_version_) {
				if (!walk_refresh_suppressed) {
					force_rerender_ = true;
				}
				last_synced_version_ = current_ver;
			}
			const uint64_t earth_texture_revision = Optics::EarthTextureLoader::instance().revision();
			if (earth_texture_revision != last_earth_texture_revision_) {
				force_rerender_ = true;
				last_earth_texture_revision_ = earth_texture_revision;
			}
			const auto snap = orchestrator_.scheduler().snapshot();
			const bool is_time_progressing = !snap.is_paused || snap.remaining_steps > 0;
			const bool time_changed = (snap.logical_time != last_logical_time_);
			Render::GpuCameraPushConstants comparable_consts = cam_consts;
			comparable_consts.time = last_camera_constants_.time;
			const bool params_changed = !(comparable_consts == last_camera_constants_);
			const double dispatch_clock = ImGui::GetTime();
			const double minimum_time_interval = std::clamp(pipeline_.telemetry().execution_time_ms * 0.0012, 1.0 / 60.0, 0.25);
			const bool time_refresh_due = is_time_progressing && time_changed && (is_navigating || !pipeline_.is_rendering()) && (dispatch_clock - last_dispatch_clock_) >= minimum_time_interval;
			const bool camera_pose_changed = comparable_consts.observer_position != last_camera_constants_.observer_position
				|| comparable_consts.tetrad_e1 != last_camera_constants_.tetrad_e1
				|| comparable_consts.tetrad_e2 != last_camera_constants_.tetrad_e2
				|| comparable_consts.tetrad_e3 != last_camera_constants_.tetrad_e3
				|| comparable_consts.field_of_view_rad != last_camera_constants_.field_of_view_rad;
			const bool preserve_in_flight_render = params.camera_motion_live_refresh
				&& (is_navigating || camera_pose_changed || camera_controller_.is_in_motion());
			const bool is_dirty = (!walk_refresh_suppressed && (force_rerender_ || params_changed)) || precision_changed || time_refresh_due;

			const uint64_t complex_ver = orchestrator_.complex_bodies().version();
			if (complex_ver != last_complex_scene_version_) {
				complex_scene_cache_ = orchestrator_.build_gpu_complex_scene();
				last_complex_scene_version_ = complex_ver;
				force_rerender_ = true;
			}

			if (is_dirty && !capture_coordinator_->suppresses_live_render()) {
				const auto selected_precision = (precision_selector > 1.5)
					? Render::PrecisionMode::NativeFloat32
					: ((precision_selector > 0.5) ? Render::PrecisionMode::DoubleSingleEmulation : Render::PrecisionMode::NativeFloat64);
				pipeline_.set_precision_mode(selected_precision);
				pipeline_.set_projection_mode(static_cast<Observer::ProjectionMode>(params.projection_mode));
				pipeline_.dispatch(cam_consts, gpu_bodies, total_enabled_bodies_this_frame, preserve_in_flight_render, &complex_scene_cache_);
				if (orchestrator_.auto_tuner().is_awaiting_frame()) {
					tuner_frame_dispatched_ = true;
				}
				last_camera_constants_ = cam_consts;
				last_dispatch_clock_ = dispatch_clock;
				capture_constants_valid_ = true;
				last_logical_time_ = snap.logical_time;
				last_precision_selector_ = precision_selector;
				force_rerender_ = false;
				if (params.interlace_rendering_enabled) {
					interlace_phase_ ^= 1U;
				}
			}

			uint32_t fb_w = 0, fb_h = 0;
			bool got_new_frame = false;
			{
				const auto framebuffer_readback_stage_timer = orchestrator_.profiler().scoped_stage(Orchestrator::ProfilerTaskStage::FramebufferReadback);
				got_new_frame = pipeline_.swap_display_framebuffer(display_framebuffer_, fb_w, fb_h, &presented_camera_constants_);
				if (got_new_frame) {
					has_presented_constants_ = true;
				}
			}
			if (got_new_frame) {
				const auto& fb = display_framebuffer_;
				display_frame_width_ = fb_w;
				display_frame_height_ = fb_h;
				const size_t pixel_count = static_cast<size_t>(fb_w) * static_cast<size_t>(fb_h);
				if (pixel_count > 0 && fb.size() >= pixel_count) {
					const auto post_processing_stage_timer = orchestrator_.profiler().scoped_stage(Orchestrator::ProfilerTaskStage::PostProcessing);
					if (color_upload_buffer_.size() < pixel_count * 4) {
						color_upload_buffer_.assign(pixel_count * 4, 0.0f);
					}
					const auto& grading = orchestrator_.parameters();
					const float grade_contrast = static_cast<float>(grading.post_contrast);
					const float grade_saturation = static_cast<float>(grading.post_saturation);
					const float grade_lift = static_cast<float>(grading.post_lift);
					const float grade_inv_gamma = 1.0f / static_cast<float>(std::max(grading.post_gamma, 0.01));
					const float grade_gain = static_cast<float>(grading.post_gain);
					const float grade_highlights = static_cast<float>(grading.post_highlights);
					const float grade_shadows = static_cast<float>(grading.post_shadows);
					const float grade_vignette = static_cast<float>(grading.post_vignette_strength);
					const bool use_gpu_grading = grading.gpu_post_processing_enabled && !resampler_.has_failed();
					const bool needs_grading = !use_gpu_grading && ((grade_contrast != 1.0f) || (grade_saturation != 1.0f) || (grade_lift != 0.0f) || (grade_inv_gamma != 1.0f) || (grade_gain != 1.0f) || (grade_highlights != 0.0f) || (grade_shadows != 0.0f) || (grade_vignette > 0.0f));
					if (!needs_grading) {
						for (size_t i = 0; i < pixel_count; ++i) {
							color_upload_buffer_[i * 4 + 0] = fb[i].r;
							color_upload_buffer_[i * 4 + 1] = fb[i].g;
							color_upload_buffer_[i * 4 + 2] = fb[i].b;
							color_upload_buffer_[i * 4 + 3] = fb[i].a;
						}
					} else {
						const float grade_inv_w = (fb_w > 0) ? (1.0f / static_cast<float>(fb_w)) : 0.0f;
						const float grade_inv_h = (fb_h > 0) ? (1.0f / static_cast<float>(fb_h)) : 0.0f;
						auto grade_channel = [&](float c) noexcept -> float {
							c = std::clamp(c + grade_lift * (1.0f - c), 0.0f, 4.0f);
							c = (c - 0.5f) * grade_contrast + 0.5f;
							c = std::max(c, 0.0f);
							c = std::pow(c, grade_inv_gamma) * grade_gain;
							if (grade_highlights != 0.0f) {
								const float w = std::clamp((c - 0.6f) / 0.4f, 0.0f, 1.0f);
								c += grade_highlights * w * (1.0f - c) * 0.5f;
							}
							if (grade_shadows != 0.0f) {
								const float w = std::clamp(1.0f - c / 0.4f, 0.0f, 1.0f);
								c += grade_shadows * w * c * 0.5f;
							}
							return std::clamp(c, 0.0f, 1.0f);
						};
						for (size_t y = 0; y < fb_h; ++y) {
							const float py = (static_cast<float>(y) + 0.5f) * grade_inv_h - 0.5f;
							const float py2 = py * py;
							const size_t row_offset = y * fb_w;
							for (size_t x = 0; x < fb_w; ++x) {
								const size_t i = row_offset + x;
								float gr = grade_channel(fb[i].r);
								float gg = grade_channel(fb[i].g);
								float gb = grade_channel(fb[i].b);
								const float luma = 0.2126f * gr + 0.7152f * gg + 0.0722f * gb;
								gr = std::clamp(luma + (gr - luma) * grade_saturation, 0.0f, 1.0f);
								gg = std::clamp(luma + (gg - luma) * grade_saturation, 0.0f, 1.0f);
								gb = std::clamp(luma + (gb - luma) * grade_saturation, 0.0f, 1.0f);
								if (grade_vignette > 0.0f) {
									const float px = (static_cast<float>(x) + 0.5f) * grade_inv_w - 0.5f;
									const float dist_sq = std::min((px * px + py2) * 2.0f, 1.0f);
									const float falloff = 1.0f - grade_vignette * dist_sq;
									gr *= falloff;
									gg *= falloff;
									gb *= falloff;
								}
								color_upload_buffer_[i * 4 + 0] = gr;
								color_upload_buffer_[i * 4 + 1] = gg;
								color_upload_buffer_[i * 4 + 2] = gb;
								color_upload_buffer_[i * 4 + 3] = fb[i].a;
							}
						}
					}
					has_received_frame_ = true;
					const auto texture_upload_stage_timer = orchestrator_.profiler().scoped_stage(Orchestrator::ProfilerTaskStage::TextureUpload);
					const bool force_realloc = (params.visual_overlays_flags & Render::RenderFlags::FORCE_TEXTURE_REALLOCATION) != 0U;
					glBindTexture(GL_TEXTURE_2D, gl_texture_id_);
					if (force_realloc || fb_w != allocated_texture_w_ || fb_h != allocated_texture_h_) {
						glTexImage2D(
							GL_TEXTURE_2D, 0, GL_RGBA32F,
							static_cast<GLsizei>(fb_w), static_cast<GLsizei>(fb_h),
							0, GL_RGBA, GL_FLOAT, color_upload_buffer_.data()
						);
						allocated_texture_w_ = fb_w;
						allocated_texture_h_ = fb_h;
					} else {
						glTexSubImage2D(
							GL_TEXTURE_2D, 0, 0, 0,
							static_cast<GLsizei>(fb_w), static_cast<GLsizei>(fb_h),
							GL_RGBA, GL_FLOAT, color_upload_buffer_.data()
						);
					}

					auto& tuner = orchestrator_.auto_tuner();
					const auto active_prec_for_tuner = static_cast<Render::PrecisionMode>(
						std::clamp(static_cast<int>(orchestrator_.get_custom_param("precision_mode", 0.0) + 0.5), 0, 2)
					);
					const bool compiling_tuner_shader = params.use_gpu_compute && pipeline_.is_compiling_precision(active_prec_for_tuner);
					const bool failed_tuner_shader = params.use_gpu_compute && pipeline_.is_precision_failed(active_prec_for_tuner);
					if (failed_tuner_shader && tuner.is_running()) {
						tuner.mark_pipeline_failed(true, static_cast<uint32_t>(active_prec_for_tuner));
					}
					if (tuner.is_running() && tuner_frame_dispatched_ && !pipeline_.is_rendering() && !compiling_tuner_shader && !pipeline_.telemetry().paused_for_gpu_compile) {
						tuner_frame_dispatched_ = false;
						if (tuner.phase() == Orchestrator::AutoTunerPhase::CapturingReference) {
							if (tuner.wants_reference_capture()) {
								const bool captured = quality_evaluator_.capture_reference(gl_texture_id_, allocated_texture_w_, allocated_texture_h_);
								tuner.notify_reference_captured(captured);
							} else {
								tuner.on_reference_warmup_frame();
							}
						} else if (tuner.wants_sample()) {
							Orchestrator::VisualQualityMeasurement visual{};
							if (tuner.wants_visual_evaluation()) {
								visual = quality_evaluator_.evaluate(gl_texture_id_);
							}
							const auto& tel = pipeline_.telemetry();
							const auto& prof = orchestrator_.profiler();
							const uint64_t total_px = std::max<uint64_t>(tel.total_pixels_processed, uint64_t{1});
							const auto sim_summary = prof.stage_summary(Orchestrator::ProfilerTaskStage::SimulationTotal, 1);
							const auto upload_summary = prof.stage_summary(Orchestrator::ProfilerTaskStage::TextureUpload, 1);
							const auto bn = prof.analyze_bottleneck(60);

							Orchestrator::TunerSampleTelemetry sample{};
							sample.dispatch_ms = tel.execution_time_ms;
							sample.frame_fps = tel.frame_rate_fps;
							sample.used_gpu_path = tel.used_gpu_path;
							sample.average_iterations = tel.average_iterations_used;
							sample.ray_saturation_ratio = static_cast<double>(tel.saturated_ray_pixels) / static_cast<double>(total_px);
							sample.total_pixels = total_px;
							sample.sim_tick_ms = sim_summary.mean;
							sample.texture_upload_ms = upload_summary.mean;
							sample.tile_prepass_ms = tel.tile_prepass_skip_ms;
							sample.bottleneck_ray_saturated = bn.ray_step_saturated;
							sample.bottleneck_gpu_underutilized = bn.gpu_underutilized;
							sample.bottleneck_upload_heavy = (bn.dominant_stage == Orchestrator::ProfilerTaskStage::TextureUpload);
							sample.bottleneck_sim_heavy = (bn.dominant_stage == Orchestrator::ProfilerTaskStage::SimulationTotal);
							sample.bottleneck_summary = bn.summary;
							tuner.submit_sample(sample, visual);
						}
						if (tuner.wants_rerender_dispatch()) {
							force_rerender_ = true;
						}
					}
				}
			}

			const ImVec2 viewport_cursor_local = ImGui::GetCursorPos();
			const ImVec2 viewport_region_pos = ImGui::GetCursorScreenPos();
			const ImVec2 display_size(vp_layout.display_size_x, vp_layout.display_size_y);
			const ImVec2 viewport_image_pos(viewport_region_pos.x + vp_layout.display_pos_offset_x, viewport_region_pos.y + vp_layout.display_pos_offset_y);
			if (vp_layout.has_bars) {
				const auto& bar_col = params.viewport_display.letterbox_color;
				ImGui::GetWindowDrawList()->AddRectFilled(
					viewport_region_pos,
					ImVec2(viewport_region_pos.x + avail.x, viewport_region_pos.y + avail.y),
					ImGui::ColorConvertFloat4ToU32(ImVec4(bar_col[0], bar_col[1], bar_col[2], 1.0f))
				);
			}

			const bool zoom_key_down = (window != nullptr) && (is_hovered_ || is_focused_) && camera_controller_.config().keybinds.is_active(InputAction::ZoomModifier, window);
			if (!zoom_key_down) {
				zoom_level_ = 1.0;
			}
			float stale_u0 = 0.0f;
			float stale_v0 = 0.0f;
			float stale_u1 = 1.0f;
			float stale_v1 = 1.0f;
			const bool preserve_stale = params.viewport_display.preserve_aspect_during_drag
				&& params.viewport_display.resize_mode != Render::ViewportResizeMode::LegacyStretch;
			Render::compute_stale_aspect_uvs(
				display_frame_width_, display_frame_height_,
				display_size.x, display_size.y, preserve_stale,
				stale_u0, stale_v0, stale_u1, stale_v1
			);

			ImVec2 zoom_uv0(stale_u0, stale_v0);
			ImVec2 zoom_uv1(stale_u1, stale_v1);
			if (zoom_level_ > 1.0001) {
				const auto& zoom_cfg = camera_controller_.config().zoom;
				ImVec2 zoom_focus(0.5f, 0.5f);
				if (zoom_cfg.zoom_center_on_cursor && display_size.x > 0.0f && display_size.y > 0.0f) {
					const ImVec2 mouse_pos = ImGui::GetMousePos();
					zoom_focus.x = (mouse_pos.x - viewport_image_pos.x) / display_size.x;
					zoom_focus.y = (mouse_pos.y - viewport_image_pos.y) / display_size.y;
				}
				const float half_w = static_cast<float>(0.5 / zoom_level_);
				const float half_h = static_cast<float>(0.5 / zoom_level_);
				zoom_focus.x = std::clamp(zoom_focus.x, half_w, 1.0f - half_w);
				zoom_focus.y = std::clamp(zoom_focus.y, half_h, 1.0f - half_h);
				const float span_u = stale_u1 - stale_u0;
				const float span_v = stale_v1 - stale_v0;
				zoom_uv0 = ImVec2(stale_u0 + (zoom_focus.x - half_w) * span_u, stale_v0 + (zoom_focus.y - half_h) * span_v);
				zoom_uv1 = ImVec2(stale_u0 + (zoom_focus.x + half_w) * span_u, stale_v0 + (zoom_focus.y + half_h) * span_v);
			}

			const uint32_t out_px_w = std::max(1U, static_cast<uint32_t>(std::lround(static_cast<double>(display_size.x) * static_cast<double>(fb_scale.x))));
			const uint32_t out_px_h = std::max(1U, static_cast<uint32_t>(std::lround(static_cast<double>(display_size.y) * static_cast<double>(fb_scale.y))));
			Render::ViewportColorGradingConfig grading_cfg{};
			grading_cfg.enabled = params.gpu_post_processing_enabled && !resampler_.has_failed();
			grading_cfg.contrast = static_cast<float>(params.post_contrast);
			grading_cfg.saturation = static_cast<float>(params.post_saturation);
			grading_cfg.lift = static_cast<float>(params.post_lift);
			grading_cfg.gamma = static_cast<float>(params.post_gamma);
			grading_cfg.gain = static_cast<float>(params.post_gain);
			grading_cfg.vignette_strength = static_cast<float>(params.post_vignette_strength);
			grading_cfg.highlights = static_cast<float>(params.post_highlights);
			grading_cfg.shadows = static_cast<float>(params.post_shadows);

			const auto presented = resampler_.present(
				gl_texture_id_, display_frame_width_, display_frame_height_,
				out_px_w, out_px_h, zoom_uv0.x, zoom_uv0.y, zoom_uv1.x, zoom_uv1.y,
				params.viewport_display,
				grading_cfg
			);

			ImGui::SetCursorPos(ImVec2(viewport_cursor_local.x + vp_layout.display_pos_offset_x, viewport_cursor_local.y + vp_layout.display_pos_offset_y));
			ImGui::Image(
				reinterpret_cast<void*>(static_cast<intptr_t>(presented.texture_id)),
				display_size,
				ImVec2(presented.uv0_x, presented.uv0_y),
				ImVec2(presented.uv1_x, presented.uv1_y)
			);
			const bool probe_image_hovered = ImGui::IsItemHovered();
			update_ray_probe(probe_image_hovered, viewport_image_pos, display_size, zoom_uv0, zoom_uv1, cam_consts.escape_radius, cam_consts.primary_disk);
			draw_ray_probe_marker(ImGui::GetWindowDrawList(), viewport_image_pos, display_size, zoom_uv0, zoom_uv1);
			update_cursor_state(probe_image_hovered, viewport_image_pos, display_size, zoom_uv0, zoom_uv1, cam_consts.escape_radius, cam_consts.primary_disk);

			const double primary_horizon_rt = Observer::CameraCollisionField::primary_horizon_radius(params, orchestrator_.active_metric_name());
			if (schematic_cfg_.show_overlay_in_raytraced_view) {
				const auto schematic_stage_timer = orchestrator_.profiler().scoped_stage(Orchestrator::ProfilerTaskStage::SchematicOverlay);
				if (has_presented_constants_) {
					const double r_p = presented_camera_constants_.observer_position[1];
					const double th_p = presented_camera_constants_.observer_position[2];
					const double ph_p = presented_camera_constants_.observer_position[3];
					const std::array<double, 3> pos_p{
						r_p * std::sin(th_p) * std::cos(ph_p),
						r_p * std::sin(th_p) * std::sin(ph_p),
						r_p * std::cos(th_p)
					};
					schematic_renderer_.configure_from_basis(
						pos_p,
						{presented_camera_constants_.tetrad_e1[1], presented_camera_constants_.tetrad_e1[2], presented_camera_constants_.tetrad_e1[3]},
						{presented_camera_constants_.tetrad_e2[1], presented_camera_constants_.tetrad_e2[2], presented_camera_constants_.tetrad_e2[3]},
						{presented_camera_constants_.tetrad_e3[1], presented_camera_constants_.tetrad_e3[2], presented_camera_constants_.tetrad_e3[3]},
						static_cast<Observer::ProjectionMode>(presented_camera_constants_.projection_mode),
						presented_camera_constants_.field_of_view_rad,
						(presented_camera_constants_.render_flags & Render::RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U,
						viewport_image_pos, display_size,
						presented_camera_constants_.metric_mass,
						schematic_cfg_.lens_body_overlays_in_raytraced_view,
						presented_camera_constants_.horizon_radius
					);
				} else {
					schematic_renderer_.configure(
						cam, static_cast<Observer::ProjectionMode>(params.projection_mode), vp_layout.effective_fov_rad,
						viewport_image_pos, display_size, params.mass, schematic_cfg_.lens_body_overlays_in_raytraced_view,
						primary_horizon_rt, vp_layout.allsky_preserve_aspect
					);
				}
				schematic_renderer_.render_overlay(ImGui::GetWindowDrawList(), orchestrator_, schematic_cfg_, &spatial_cfg_);
			}

			if (hud_layout_.element(HudElementId::ViewportToolbar).enabled) {
				render_viewport_toolbar(avail);
			}
			if (!schematic_cfg_.show_overlay_in_raytraced_view && schematic_renderer_.has_path_preview()) {
				const auto preview_projection = static_cast<Observer::ProjectionMode>(params.projection_mode);
				schematic_renderer_.configure(
					cam, preview_projection, vp_layout.effective_fov_rad, viewport_image_pos, display_size,
					params.mass, schematic_cfg_.lens_body_overlays_in_raytraced_view, primary_horizon_rt
				);
				schematic_renderer_.render_path_preview_only(ImGui::GetWindowDrawList());
			}
			{
				const auto hud_overlay_stage_timer = orchestrator_.profiler().scoped_stage(Orchestrator::ProfilerTaskStage::HudOverlay);
				render_hud_overlay(avail, window);
				render_loading_indicator(avail);
			}

			{
				const auto& tel = pipeline_.telemetry();
				const uint64_t total_pixels_for_ratio = std::max<uint64_t>(tel.total_pixels_processed, uint64_t{1});
				Orchestrator::FrameSampleInput frame_input;
				frame_input.timestamp_seconds = ImGui::GetTime();
				frame_input.frame_time_ms = tel.execution_time_ms;
				frame_input.fps = tel.frame_rate_fps;
				frame_input.used_gpu_path = tel.used_gpu_path;
				frame_input.screen_width = current_width_;
				frame_input.screen_height = current_height_;
				frame_input.horizon_pixels = tel.horizon_pixels_absorbed;
				frame_input.celestial_pixels = tel.celestial_pixels_hit;
				frame_input.disk_pixels = tel.accretion_disk_pixels_hit;
				frame_input.average_iterations = tel.average_iterations_used;
				frame_input.max_iteration_ratio = static_cast<double>(tel.saturated_ray_pixels) / static_cast<double>(total_pixels_for_ratio);
				frame_input.resolution_scale = params.resolution_scale;
				frame_input.max_ray_steps = params.max_ray_steps;
				frame_input.precision_mode = static_cast<uint32_t>(orchestrator_.get_custom_param("precision_mode", 0.0));
				frame_input.performance_preset = params.performance_preset;
				frame_input.tiled_distribution = (params.visual_overlays_flags & Render::RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
				frame_input.simd_pipeline = (params.visual_overlays_flags & Render::RenderFlags::USE_SCALAR_PIPELINE) == 0U;
				frame_input.gpu_compute_enabled = params.use_gpu_compute;
				frame_input.step_controller_mode = params.step_controller_mode;
				frame_input.motion_quality_mode = params.motion_quality_mode;
				frame_input.motion_quality_scale = params.motion_quality_scale;
				frame_input.space_skipping_enabled = params.space_skipping_enabled;
				frame_input.space_skip_radius_scale = params.space_skip_radius_scale;
				frame_input.pole_guard_precision_scale = params.pole_guard_precision_scale;
				frame_input.far_field_step_scale = params.far_field_step_scale;
				frame_input.lod_enabled = params.lod_enabled;
				frame_input.lod_distance_scale = params.lod_distance_scale;
				frame_input.lod_reduced_ray_steps = params.lod_reduced_ray_steps;
				frame_input.render_distance_scale = params.render_distance_scale;
				frame_input.interlace_rendering_enabled = params.interlace_rendering_enabled;
				frame_input.dynamic_resolution_enabled = params.dynamic_resolution_enabled;
				frame_input.dynamic_resolution_target_fps = params.dynamic_resolution_target_fps;
				frame_input.adaptive_tile_prepass_enabled = params.adaptive_tile_prepass_enabled;
				frame_input.rolling_average_frame_count = params.rolling_average_frame_count;
				frame_input.integration_rtol = params.integration_rtol;
				frame_input.integration_atol = params.integration_atol;
				frame_input.metric_name = orchestrator_.active_metric_name();
				frame_input.integrator_name = orchestrator_.active_integrator_name();

				const auto frame_render_end = std::chrono::steady_clock::now();
				const double frame_total_ms = std::chrono::duration<double, std::milli>(frame_render_end - frame_render_start_).count();
				orchestrator_.profiler().record_stage_duration(Orchestrator::ProfilerTaskStage::FrameTotal, frame_total_ms);
				orchestrator_.profiler().record_stage_duration(Orchestrator::ProfilerTaskStage::RenderDispatch, tel.execution_time_ms);
				orchestrator_.profiler().record_stage_duration(tel.used_gpu_path ? Orchestrator::ProfilerTaskStage::GpuDispatchExecution : Orchestrator::ProfilerTaskStage::CpuDispatchExecution, tel.execution_time_ms);
				orchestrator_.profiler().record_stage_duration(Orchestrator::ProfilerTaskStage::AdaptiveTilePrepassSky, tel.tile_prepass_skip_ms);
				orchestrator_.profiler().record_stage_duration(Orchestrator::ProfilerTaskStage::PixelClassification, tel.pixel_classification_ms);
				if (tel.used_cluster_path) {
					orchestrator_.profiler().record_stage_duration(Orchestrator::ProfilerTaskStage::ClusterNetworkDispatch, tel.cluster.dispatch_ms);
					orchestrator_.profiler().record_stage_duration(Orchestrator::ProfilerTaskStage::ClusterTileDecompress, tel.cluster.decode_ms);
				}
				orchestrator_.profiler().record_frame(frame_input);
			}

			if (capture_coordinator_->is_busy()) {
				render_capture_overlay(avail);
			}

		ImGui::End();
		if (fullscreen_bg) {
			ImGui::PopStyleVar(2);
		} else {
			ImGui::PopStyleVar(1);
		}
	}

	[[nodiscard]] std::vector<DynamicLookAtTarget> build_dynamic_look_at_targets() const noexcept {
		std::vector<DynamicLookAtTarget> targets;
		const auto& p = orchestrator_.parameters();
		const double m = std::max(p.mass, 1e-4);
		const double a = p.spin;
		const std::string& metric = orchestrator_.active_metric_name();
		const auto& cam_pos = orchestrator_.camera().position;
		const auto& unit_prefs = orchestrator_.unit_preferences();
		const double meters_per_geo = orchestrator_.constants_engine().length_scale();

		auto format_tgt_distance = [&](const std::array<double, 3>& pos) noexcept -> std::string {
			const double dx = pos[0] - cam_pos[0];
			const double dy = pos[1] - cam_pos[1];
			const double dz = pos[2] - cam_pos[2];
			const double dist_geo = std::sqrt(dx * dx + dy * dy + dz * dz);
			return Units::format_distance(dist_geo * meters_per_geo, unit_prefs.distance, 2);
		};

		auto add_target = [&](std::string name, std::array<double, 3> pos, double rec_dist) {
			const std::string dist_label = format_tgt_distance(pos);
			targets.push_back(DynamicLookAtTarget{std::move(name) + " [" + dist_label + "]", pos, rec_dist});
		};

		add_target("Spacetime Origin (r=0)", {0.0, 0.0, 0.0}, 25.0 * m);
		const double r_h = (std::abs(a) > 1e-6) ? (m + std::sqrt(std::max(m * m - a * a, 0.0))) : (2.0 * m);

		if (metric.find("Morris") != std::string::npos || metric.find("Wormhole") != std::string::npos) {
			const double b0 = std::max(p.wormhole_throat, 0.1);
			add_target("Wormhole Throat", {0.0, b0, 0.0}, b0 * 2.5);
			add_target("Alternate Universe Mouth (+l)", {0.0, b0 * 2.0, 0.0}, b0 * 3.5);
		} else if (metric.find("Alcubierre") != std::string::npos) {
			add_target("Warp Bubble Center", {0.0, 0.0, 0.0}, 30.0);
			add_target("Forward Contraction Boundary", {15.0, 0.0, 0.0}, 25.0);
			add_target("Rear Expansion Boundary", {-15.0, 0.0, 0.0}, 25.0);
		} else if (metric.find("Null-Cone") != std::string::npos || metric.find("Quantum") != std::string::npos) {
			const double r0 = std::sqrt(std::max(2.0 * p.quantum_gamma0, 1.0e-6)) * std::max(p.quantum_l_planck, 1.0e-8);
			add_target("Quantum Regular Core (r0)", {0.0, r0 * 1.1, 0.0}, r0 * 4.0);
			const double r0_3 = r0 * r0 * r0;
			const double rs_3 = 8.0 * m * m * m;
			if (4.0 * rs_3 > 27.0 * r0_3) {
				const double phi_q = std::acos(std::clamp(1.0 - (27.0 * r0_3) / (2.0 * rs_3), -1.0, 1.0));
				const double r_h_q = (2.0 * m / 3.0) * (1.0 + 2.0 * std::cos(phi_q / 3.0));
				add_target("Quantum Trapping Horizon", {0.0, r_h_q * 1.05, 0.0}, r_h_q * 2.2);
			}
		} else if (orchestrator_.has_primary_black_hole()) {
			add_target("Event Horizon", {0.0, r_h * 1.05, 0.0}, r_h * 2.2);
		}

		if (orchestrator_.has_primary_black_hole()) {
			const double r_ph = (std::abs(a) > 1e-6) ? (2.0 * m * (1.0 + std::cos(2.0 / 3.0 * std::acos(-std::clamp(a / m, -1.0, 1.0))))) : (3.0 * m);
			add_target("Photon Sphere", {0.0, r_ph, 0.0}, r_ph * 2.0);

			const double r_isco = (std::abs(a) > 1e-6) ? std::max(r_h * 1.05, 6.0 * m - 4.0 * a) : (6.0 * m);
			add_target("Accretion ISCO", {0.0, r_isco, 0.0}, r_isco * 1.8);

			add_target("Accretion Outer Edge", {0.0, 24.0 * m, 0.0}, 35.0 * m);
		}
		add_target("North Polar Axis (+Z)", {0.0, 0.001, 20.0 * m}, 30.0 * m);
		add_target("South Polar Axis (-Z)", {0.0, 0.001, -20.0 * m}, 30.0 * m);

		std::lock_guard<std::recursive_mutex> lock(orchestrator_.nbody_system().bodies_mutex());
		for (const auto& b : orchestrator_.nbody_system().bodies()) {
			if (!b.enabled) continue;
			std::string exact_name;
			if (b.has_name()) {
				exact_name = std::string(b.name_view());
			} else if (b.is_spacetime_source) {
				exact_name = "Black Hole #" + std::to_string(b.id);
			} else {
				exact_name = "Celestial Body #" + std::to_string(b.id);
			}
			add_target(exact_name, b.position, std::max(b.effective_radius() * 4.0, 10.0));
		}

		return targets;
	}

	void render_spatial_reference(const ImVec2& origin, const ImVec2& size, Observer::ProjectionMode projection, double lensing_mass) {
		if (!spatial_cfg_.enabled) {
			return;
		}
		const auto& camera = orchestrator_.camera();
		const auto basis = camera.orientation_basis();
		const double horizon = Observer::CameraCollisionField::primary_horizon_radius(orchestrator_.parameters(), orchestrator_.active_metric_name());

		SpatialReferenceView view;
		view.camera_position = camera.position;
		view.forward = basis.forward;
		view.right = basis.right;
		view.up = basis.up;
		view.projection_mode = projection;
		view.fov_rad = camera.fov_deg * (std::numbers::pi / 180.0);
		view.rect_min = origin;
		view.rect_size = size;
		view.horizon_radius = horizon;
		view.lensing_mass = (horizon > 0.0) ? lensing_mass : 0.0;
		view.length_scale_meters = orchestrator_.constants_engine().length_scale();
		view.distance_unit = orchestrator_.unit_preferences().distance;

		if (spatial_cfg_.center_mode == SpatialCenterMode::Body) {
			std::lock_guard<std::recursive_mutex> lock(orchestrator_.nbody_system().bodies_mutex());
			for (const auto& body : orchestrator_.nbody_system().bodies()) {
				if (body.enabled && body.id == spatial_cfg_.center_body_id) {
					view.body_center = body.position;
					break;
				}
			}
		}
		spatial_renderer_.render(ImGui::GetWindowDrawList(), spatial_cfg_, view);
	}

	void render_viewport_toolbar(const ImVec2& avail) noexcept {
		const auto& style = hud_layout_.element(HudElementId::ViewportToolbar);
		if (!style.enabled || !hud_layout_.master_enabled) return;

		const auto& tb = hud_layout_.toolbar_buttons;
		const auto& params = orchestrator_.parameters();
		const bool schematic_locked = params.schematic_mode_enabled && !params.schematic_allow_simulation;

		const ImVec2 estimated_size(900.0f, 34.0f);
		const ImVec2 pos = hud_anchor_resolve(style.anchor, avail, estimated_size, style.offset_x, style.offset_y);
		ImGui::SetCursorPos(pos);
		const float toolbar_pad_scale = std::clamp(hud_layout_.toolbar_padding_scale, 0.4f, 3.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f * toolbar_pad_scale, 4.0f * toolbar_pad_scale));
		ImGui::BeginGroup();
		ImGui::Dummy(ImVec2(0.0f, 0.0f));
		ImGui::SameLine(0.0f, 0.0f);

		const auto& toolbar_keybinds = camera_controller_.config().keybinds;
		auto toolbar_key_hint = [&](InputAction action) noexcept -> std::string {
			const auto& b = toolbar_keybinds.get(action);
			return (b.primary_key != GLFW_KEY_UNKNOWN) ? glfw_key_display_name(b.primary_key) : std::string(glfw_key_display_name(b.secondary_key));
		};

		if (tb.play_pause) {
			if (schematic_locked) ImGui::BeginDisabled(true);
			if (orchestrator_.scheduler().is_paused()) {
				const std::string label = "Play (" + toolbar_key_hint(InputAction::TogglePausePlay) + ")";
				if (ImGui::Button(label.c_str(), ImVec2(75.0f, 24.0f))) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_resume()));
				}
				render_setting_tooltip("Resumes simulation clock progression.");
			} else {
				const std::string label = "Pause (" + toolbar_key_hint(InputAction::TogglePausePlay) + ")";
				if (ImGui::Button(label.c_str(), ImVec2(75.0f, 24.0f))) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_pause()));
				}
				render_setting_tooltip("Pauses simulation clock progression.");
			}
			if (schematic_locked) {
				ImGui::EndDisabled();
				render_setting_tooltip_warning("Simulation playback controls.", "Disabled while Schematic Orbital View is active. Enable 'Allow Simulation Clock To Run In Schematic View' in the Schematic View tab to unlock.");
			}
			ImGui::SameLine();
		}

		if (tb.step) {
			if (schematic_locked) ImGui::BeginDisabled(true);
			const std::string step_label = "Step (" + toolbar_key_hint(InputAction::SingleStepTick) + ")";
			if (ImGui::Button(step_label.c_str(), ImVec2(68.0f, 24.0f))) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_step(1)));
			}
			render_setting_tooltip("Advances logical simulation state by exactly 1 tick.");
			if (schematic_locked) {
				ImGui::EndDisabled();
				render_setting_tooltip_warning("Advance the simulation by one tick.", "Disabled while Schematic Orbital View is active. Enable 'Allow Simulation Clock To Run In Schematic View' in the Schematic View tab to unlock.");
			}
			ImGui::SameLine();
		}

		if (tb.reset_view) {
			if (ImGui::Button("Reset View", ImVec2(78.0f, 24.0f))) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_camera_reset()));
			}
			render_setting_tooltip("Resets camera coordinates and orientation to default front view.");
			ImGui::SameLine();
		}

		const auto dynamic_targets = build_dynamic_look_at_targets();
		static int selected_target_idx = 0;
		if (selected_target_idx >= static_cast<int>(dynamic_targets.size())) {
			selected_target_idx = 0;
		}

		std::vector<const char*> target_labels;
		target_labels.reserve(dynamic_targets.size());
		for (const auto& t : dynamic_targets) {
			target_labels.push_back(t.label.c_str());
		}

		if (tb.look_at_target_combo || tb.jump_to_target) {
			ImGui::SetNextItemWidth(210.0f);
			if (ImGui::Combo("##AimTargetCombo", &selected_target_idx, target_labels.data(), static_cast<int>(target_labels.size()))) {
			}
			render_setting_tooltip("Select a physical landmark or orbiting celestial body to look at or jump toward.");
			ImGui::SameLine();
		}

		if (tb.look_at_target_combo) {
			if (ImGui::Button("Look At Object", ImVec2(105.0f, 24.0f)) && selected_target_idx >= 0 && static_cast<size_t>(selected_target_idx) < dynamic_targets.size()) {
				camera_controller_.look_at_target(dynamic_targets[static_cast<size_t>(selected_target_idx)].position);
			}
			render_setting_tooltip("Reorients camera gaze vector directly toward the selected target.");
			ImGui::SameLine();
		}

		if (tb.jump_to_target) {
			if (ImGui::Button("Jump to Target", ImVec2(100.0f, 24.0f)) && selected_target_idx >= 0 && static_cast<size_t>(selected_target_idx) < dynamic_targets.size()) {
				const auto& tgt = dynamic_targets[static_cast<size_t>(selected_target_idx)];
				auto& c = orchestrator_.camera();
				c.position = {tgt.position[0], tgt.position[1] + tgt.recommended_distance, tgt.position[2]};
				c.orbit_distance = tgt.recommended_distance;
				c.synchronize_spherical();
				camera_controller_.look_at_target(tgt.position);
			}
			render_setting_tooltip("Teleports observer to a safe framing distance and looks at target.");
			ImGui::SameLine();
		}

		if (tb.camera_mode_combo) {
			struct ToolbarModeItem {
				uint32_t mode{0};
				const char* label{nullptr};
			};
			std::vector<ToolbarModeItem> tb_modes;
			tb_modes.push_back({0, "Free Fly"});
			tb_modes.push_back({1, "Orbit Center"});
			tb_modes.push_back({2, "Spherical"});
			tb_modes.push_back({3, "Rocket"});
			if (orchestrator_.has_walkable_bodies()) {
				tb_modes.push_back({4, "Surface Walk"});
				tb_modes.push_back({5, "Planet Orbit"});
			}
			int cur_mode_idx = 0;
			std::vector<const char*> tb_labels;
			tb_labels.reserve(tb_modes.size());
			for (size_t i = 0; i < tb_modes.size(); ++i) {
				tb_labels.push_back(tb_modes[i].label);
				if (tb_modes[i].mode == orchestrator_.parameters().camera_mode) {
					cur_mode_idx = static_cast<int>(i);
				}
			}
			ImGui::SetNextItemWidth(115.0f);
			if (ImGui::Combo("##CamModeCombo", &cur_mode_idx, tb_labels.data(), static_cast<int>(tb_labels.size()))) {
				const uint32_t selected_mode = tb_modes[static_cast<size_t>(cur_mode_idx)].mode;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_camera_mode(selected_mode)));
			}
			render_setting_tooltip("Switches observer navigation model between available camera modes.");
			ImGui::SameLine();
		}

		if (tb.hud_master_toggle) {
			ImGui::Checkbox("HUD", &hud_layout_.master_enabled);
			render_setting_tooltip("Toggles master visibility for all viewport overlay readouts and panels.");
		}

		if (tb.screenshot) {
			ImGui::SameLine();
			if (ImGui::Button("Capture", ImVec2(70.0f, 24.0f)) && open_screenshot_settings_callback_) {
				open_screenshot_settings_callback_();
			}
			render_setting_tooltip("Toggles the Capture Studio window to configure and record screenshots, video sequences and telemetry.");
		}

		if (tb.fullscreen_toggle) {
			ImGui::SameLine();
			if (ImGui::Button("Fullscreen", ImVec2(86.0f, 24.0f)) && fullscreen_toggle_callback_) {
				fullscreen_toggle_callback_();
			}
			render_setting_tooltip("Toggles fullscreen borderless presentation for the primary viewport.");
		}

		if (tb.gpu_compute_toggle) {
			ImGui::SameLine();
			bool gpu_on = orchestrator_.parameters().use_gpu_compute;
			if (ImGui::Checkbox("GPU", &gpu_on)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::UseGpuCompute, gpu_on ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Toggles Vulkan GPU compute dispatch offload.");
		}

		if (tb.space_skip_toggle) {
			ImGui::SameLine();
			bool skip_on = orchestrator_.parameters().space_skipping_enabled;
			if (ImGui::Checkbox("Skip", &skip_on)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SpaceSkippingEnabled, skip_on ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Toggles asymptotic space-skipping for weak-field rays.");
		}

		if (tb.lod_toggle) {
			ImGui::SameLine();
			bool lod_on = orchestrator_.parameters().lod_enabled;
			if (ImGui::Checkbox("LOD", &lod_on)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::LodEnabled, lod_on ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Toggles distance-based level of detail step budget reduction.");
		}

		if (tb.exposure_controls) {
			ImGui::SameLine();
			if (ImGui::Button("EV-", ImVec2(34.0f, 24.0f))) {
				const double next_exposure = std::clamp(orchestrator_.parameters().camera_exposure - 0.25, -6.0, 6.0);
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::CameraExposure, next_exposure)));
			}
			render_setting_tooltip("Decreases optical exposure compensation by 0.25 EV.");
			ImGui::SameLine();
			if (ImGui::Button("EV+", ImVec2(34.0f, 24.0f))) {
				const double next_exposure = std::clamp(orchestrator_.parameters().camera_exposure + 0.25, -6.0, 6.0);
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::CameraExposure, next_exposure)));
			}
			render_setting_tooltip("Increases optical exposure compensation by 0.25 EV.");
		}

		if (tb.warp_controls) {
			ImGui::SameLine();
			if (ImGui::Button("Warp-", ImVec2(50.0f, 24.0f))) {
				const double next_warp = std::max(orchestrator_.scheduler().warp_factor() / 1.5, 0.05);
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_warp(next_warp)));
			}
			render_setting_tooltip("Slows simulation time warp rate by 1.5x.");
			ImGui::SameLine();
			if (ImGui::Button("Warp+", ImVec2(50.0f, 24.0f))) {
				const double next_warp = orchestrator_.scheduler().warp_factor() * 1.5;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_warp(next_warp)));
			}
			render_setting_tooltip("Accelerates simulation time warp rate by 1.5x.");
		}

		if (tb.tonemapper_cycle) {
			ImGui::SameLine();
			if (ImGui::Button("Tonemap", ImVec2(78.0f, 24.0f))) {
				const uint32_t next_mode = (orchestrator_.parameters().tonemapping_mode + 1) % 4;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::TonemappingMode, static_cast<double>(next_mode))));
			}
			render_setting_tooltip("Cycles through Linear, ACES Filmic, Logarithmic, and Reinhard HDR tonemappers.");
		}

		if (tb.projection_cycle) {
			ImGui::SameLine();
			if (ImGui::Button("Projection", ImVec2(86.0f, 24.0f))) {
				const uint32_t next_mode = (orchestrator_.parameters().projection_mode + 1) % 8;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ProjectionMode, static_cast<double>(next_mode))));
			}
			render_setting_tooltip("Cycles camera projection geometry (Pinhole, Fisheye, 360, Panini, Hammer-Aitoff).");
		}

		if (tb.skybox_cycle) {
			ImGui::SameLine();
			if (ImGui::Button("Sky", ImVec2(66.0f, 24.0f))) {
				auto& sky_ref = orchestrator_.parameters().sky;
				sky_ref.enabled = !sky_ref.enabled;
				orchestrator_.notify_state_changed();
			}
			render_setting_tooltip("Toggles celestial sky rendering on and off.");
		}

		if (tb.metric_cycle) {
			ImGui::SameLine();
			if (ImGui::Button("Metric", ImVec2(64.0f, 24.0f))) {
				const auto& kToolbarMetricCycle = kMetricCatalog;
				constexpr int metric_count = static_cast<int>(sizeof(kToolbarMetricCycle) / sizeof(kToolbarMetricCycle[0]));
				int current_idx = 0;
				for (int i = 0; i < metric_count; ++i) {
					if (orchestrator_.active_metric_name() == kToolbarMetricCycle[i]) {
						current_idx = i;
						break;
					}
				}
				const int next_idx = (current_idx + 1) % metric_count;
				orchestrator_.set_active_metric_name(kToolbarMetricCycle[next_idx]);
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_metric(kToolbarMetricCycle[next_idx])));
			}
			render_setting_tooltip("Cycles sequentially through all available spacetime solutions.");
		}

		if (tb.integrator_cycle) {
			ImGui::SameLine();
			if (ImGui::Button("Integrator", ImVec2(80.0f, 24.0f))) {
				static constexpr const char* kToolbarIntegratorCycle[] = {
					"Dormand-Prince RK45 (Adaptive)", "Cash-Karp 5(4) (Adaptive)", "Vernier 9(8) High-Order",
					"Symplectic Gauss-Legendre 4th", "Symplectic Gauss-Legendre 6th", "Hermite 4th-Order (Aarseth)"
				};
				constexpr int integrator_count = static_cast<int>(sizeof(kToolbarIntegratorCycle) / sizeof(kToolbarIntegratorCycle[0]));
				int current_idx = 0;
				for (int i = 0; i < integrator_count; ++i) {
					if (orchestrator_.active_integrator_name() == kToolbarIntegratorCycle[i]) {
						current_idx = i;
						break;
					}
				}
				const int next_idx = (current_idx + 1) % integrator_count;
				orchestrator_.set_active_integrator_name(kToolbarIntegratorCycle[next_idx]);
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_integrator(kToolbarIntegratorCycle[next_idx])));
			}
			render_setting_tooltip("Cycles through numerical differential equation integration schemes.");
		}

		if (tb.performance_preset_combo) {
			ImGui::SameLine();
			const bool has_tuned = orchestrator_.auto_tuner().has_saved_preset();
			const char* toolbar_presets[] = {"Potato", "Perf", "Balanced", "High", "Ultra", "Extreme", "Custom", "Auto"};
			const int preset_count = has_tuned ? 8 : 7;
			int preset_idx = static_cast<int>(std::min<uint32_t>(orchestrator_.parameters().performance_preset, static_cast<uint32_t>(preset_count - 1)));
			ImGui::SetNextItemWidth(90.0f);
			if (ImGui::Combo("##ToolbarPresetCombo", &preset_idx, toolbar_presets, preset_count) && (preset_idx < 6 || (preset_idx == 7 && has_tuned))) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_performance_preset(static_cast<uint32_t>(preset_idx))));
			}
			render_setting_tooltip("Quickly applies a performance preset profile.");
		}

		if (tb.quicksave_quickload) {
			ImGui::SameLine();
			if (ImGui::Button("QSave", ImVec2(56.0f, 24.0f))) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_save_scenario("scenarios/quicksave.yaml")));
			}
			render_setting_tooltip("Quick-saves the active simulation state to scenarios/quicksave.yaml.");
			ImGui::SameLine();
			if (ImGui::Button("QLoad", ImVec2(56.0f, 24.0f))) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_load_scenario("scenarios/quicksave.yaml")));
			}
			render_setting_tooltip("Quick-loads the simulation state from scenarios/quicksave.yaml.");
		}

		if (tb.step_controller_cycle) {
			ImGui::SameLine();
			if (ImGui::Button("StepCtrl", ImVec2(74.0f, 24.0f))) {
				const uint32_t next_mode = (orchestrator_.parameters().step_controller_mode + 1) % 3;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::StepControllerMode, static_cast<double>(next_mode))));
			}
			render_setting_tooltip("Cycles adaptive step-size controller strategy (Standard, PI-30, PID-42).");
		}

		if (tb.render_distance_toggle) {
			ImGui::SameLine();
			const bool unbounded = orchestrator_.parameters().render_distance_scale <= 0.0;
			if (ImGui::Button(unbounded ? "Dist: Inf" : "Dist: 100M", ImVec2(84.0f, 24.0f))) {
				const double next_distance = unbounded ? 100.0 : 0.0;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::RenderDistanceScale, next_distance)));
			}
			render_setting_tooltip("Toggles between unbounded render distance and 100 M cutoff radius.");
		}

		if (tb.pole_precision_nudge) {
			ImGui::SameLine();
			if (ImGui::Button("Pole-", ImVec2(48.0f, 24.0f))) {
				const double next_val = std::clamp(orchestrator_.parameters().pole_guard_precision_scale - 0.25, 0.05, 8.0);
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::PoleGuardPrecisionScale, next_val)));
			}
			render_setting_tooltip("Reduces polar region integration damping precision scale.");
			ImGui::SameLine();
			if (ImGui::Button("Pole+", ImVec2(48.0f, 24.0f))) {
				const double next_val = std::clamp(orchestrator_.parameters().pole_guard_precision_scale + 0.25, 0.05, 8.0);
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::PoleGuardPrecisionScale, next_val)));
			}
			render_setting_tooltip("Increases polar region integration damping precision scale to eliminate axis artifacts.");
		}

		if (tb.arrow_keys_mode_toggle) {
			ImGui::SameLine();
			const auto current_am = camera_controller_.config().arrow_keys_mode;
			const char* am_label = (current_am == ArrowKeysMode::Movement) ? "Arrows: Move" :
								   (current_am == ArrowKeysMode::LookPitchYaw) ? "Arrows: Look (P/Y)" :
								   (current_am == ArrowKeysMode::LookPitchRoll) ? "Arrows: Look (P/R)" : "Arrows: Look (R/Y)";
			if (ImGui::Button(am_label, ImVec2(0.0f, 24.0f))) {
				const uint32_t next = (static_cast<uint32_t>(current_am) + 1U) % 4U;
				camera_controller_.config().arrow_keys_mode = static_cast<ArrowKeysMode>(next);
			}
			render_setting_tooltip("Cycles arrow keys behavior between translational movement and camera inclination look modes.");
		}

		if (tb.coordinate_cycle) {
			ImGui::SameLine();
			auto& display = hud_layout_.coordinates;
			const uint32_t system_total = static_cast<uint32_t>(Observer::kCoordinateSystemCount);
			const uint32_t primary_index = static_cast<uint32_t>(display.primary);
			const std::string primary_label = "Coord 1: " + std::string(Observer::kCoordinateSystemTitles[primary_index]);
			if (ImGui::Button(primary_label.c_str(), ImVec2(0.0f, 24.0f))) {
				display.primary = Observer::coordinate_system_from_index((primary_index + 1U) % system_total);
			}
			render_setting_tooltip("Cycles the primary coordinate system used by the coordinate readouts of the overlay.");
			ImGui::SameLine();
			const std::string secondary_label = display.secondary_enabled
				? ("Coord 2: " + std::string(Observer::kCoordinateSystemTitles[static_cast<uint32_t>(display.secondary)]))
				: std::string("Coord 2: Off");
			if (ImGui::Button(secondary_label.c_str(), ImVec2(0.0f, 24.0f))) {
				uint32_t next_index = display.secondary_enabled ? (static_cast<uint32_t>(display.secondary) + 1U) : 0U;
				if (next_index == static_cast<uint32_t>(display.primary)) {
					++next_index;
				}
				if (next_index >= system_total) {
					display.secondary_enabled = false;
				} else {
					display.secondary_enabled = true;
					display.secondary = Observer::coordinate_system_from_index(next_index);
				}
			}
			render_setting_tooltip("Cycles the secondary coordinate system shown beside the primary one, or switches it off.");
		}

		ImGui::EndGroup();
		ImGui::PopStyleVar();
	}

	void render_loading_indicator(const ImVec2& avail) noexcept {
		const auto& style = hud_layout_.element(HudElementId::LoadingIndicator);
		if (!hud_layout_.master_enabled || !style.enabled) return;
		if (capture_coordinator_ && capture_coordinator_->is_busy()) return;

		const bool is_loading = pipeline_.is_rendering() || !has_received_frame_;
		if (!is_loading) return;

		const auto& li = hud_layout_.loading_indicator;
		if (!li.show_spinner && !style.show_label) return;

		const float scale = std::clamp(style.scale, 0.5f, 3.0f);
		const float radius = li.show_spinner ? (li.spinner_radius * scale) : 0.0f;
		const float spinner_diameter = radius * 2.0f;
		const char* label = style.show_label ? "Calculating Geodesics..." : "";
		const float font_size = ImGui::GetFontSize() * scale;
		const ImVec2 raw_text_size = style.show_label ? ImGui::CalcTextSize(label) : ImVec2(0.0f, 0.0f);
		const ImVec2 text_size(raw_text_size.x * scale, raw_text_size.y * scale);
		const float gap = (li.show_spinner && style.show_label) ? (10.0f * scale) : 0.0f;
		const float padding = 10.0f * scale;
		const float content_h = std::max(spinner_diameter, text_size.y);
		const float panel_w = spinner_diameter + gap + text_size.x + padding * 2.0f;
		const float panel_h = content_h + padding * 2.0f;

		const ImVec2 panel_top_left = hud_anchor_resolve(style.anchor, avail, ImVec2(panel_w, panel_h), style.offset_x + style.nudge_x, style.offset_y + style.nudge_y);
		const ImVec2 window_pos = ImGui::GetWindowPos();
		const ImVec2 draw_top_left(window_pos.x + panel_top_left.x, window_pos.y + panel_top_left.y);

		ImDrawList* draw_list = ImGui::GetWindowDrawList();
		if (style.show_background) {
			draw_list->AddRectFilled(
				draw_top_left,
				ImVec2(draw_top_left.x + panel_w, draw_top_left.y + panel_h),
				IM_COL32(15, 15, 25, static_cast<int>(std::clamp(style.background_opacity, 0.0f, 1.0f) * 255.0f)),
				6.0f
			);
		}

		if (li.show_spinner) {
			const ImVec2 spinner_center(
				draw_top_left.x + padding + radius,
				draw_top_left.y + padding + content_h * 0.5f
			);
			const float start_angle = static_cast<float>(ImGui::GetTime() * 8.0);
			const float arc_len = static_cast<float>(std::numbers::pi * 1.3);
			const ImU32 accent_col = ImGui::ColorConvertFloat4ToU32(ImVec4(li.accent_color[0], li.accent_color[1], li.accent_color[2], li.accent_color[3]));
			draw_list->PathArcTo(spinner_center, radius, start_angle, start_angle + arc_len, 16);
			draw_list->PathStroke(accent_col, 0, std::max(2.0f * scale, 1.5f));
		}

		if (style.show_label) {
			const ImVec2 text_pos(
				draw_top_left.x + padding + spinner_diameter + gap,
				draw_top_left.y + padding + (content_h - text_size.y) * 0.5f
			);
			const ImU32 text_col = ImGui::ColorConvertFloat4ToU32(ImVec4(style.text_color[0], style.text_color[1], style.text_color[2], style.text_color[3]));
			draw_list->AddText(nullptr, font_size, text_pos, text_col, label);
		}
	}

private:
	void render_hud_overlay(const ImVec2& avail, GLFWwindow* window) noexcept {
		if (!hud_layout_.master_enabled) return;

		const auto& cam = orchestrator_.camera();
		const auto& params = orchestrator_.parameters();
		const auto& tel = pipeline_.telemetry();
		const auto snap = orchestrator_.scheduler().snapshot();
		ImDrawList* draw_list = ImGui::GetWindowDrawList();
		const ImVec2 window_pos = ImGui::GetWindowPos();
		const Observer::CoordinateFrame coordinate_frame = make_coordinate_frame(orchestrator_);
		const double coordinate_length_scale = orchestrator_.constants_engine().length_scale();
		const HudCoordinateDisplay& coordinate_display = hud_layout_.coordinates;

		current_frame_time_ms_ = tel.execution_time_ms;
		if (current_frame_time_ms_ > 0.0) {
			frame_times_history_.push_back(current_frame_time_ms_);
		}
		const size_t target_samples = std::max(uint32_t{2}, params.rolling_average_frame_count);
		while (frame_times_history_.size() > target_samples) {
			frame_times_history_.erase(frame_times_history_.begin());
		}

		has_sufficient_rolling_frames_ = (frame_times_history_.size() >= target_samples);
		if (has_sufficient_rolling_frames_) {
			double sum = 0.0;
			for (double ft : frame_times_history_) sum += ft;
			rolling_average_time_ms_ = sum / static_cast<double>(frame_times_history_.size());
		}

		struct PendingHudBlock {
			const HudElementStyle* style;
			std::vector<HudTextLine> lines;
		};
		std::vector<PendingHudBlock> pending;
		pending.reserve(static_cast<size_t>(HudElementId::Count));

		const double hud_now = ImGui::GetTime();
		const auto& unit_prefs = orchestrator_.unit_preferences();
		const auto& kb = camera_controller_.config().keybinds;
		const auto& gpc = camera_controller_.config().gamepad;
		const int active_gamepad_jid = gpc.enabled ? resolve_active_gamepad_joystick(gpc.selected_joystick) : -1;
		const bool gamepad_connected = active_gamepad_jid >= 0;
		const GamepadModel active_gamepad_model = gamepad_connected ? detect_gamepad_model(active_gamepad_jid) : GamepadModel::Unknown;

		auto emit_hud_element = [&](HudElementId id, auto&& builder) {
			const auto& style = hud_layout_.element(id);
			if (!style.enabled) return;
			if (hud_cache_.should_recompute(id, style, hud_now)) {
				std::vector<HudTextLine> built = builder(style);
				hud_cache_.store(id, std::move(built), hud_now);
			}
			const auto& cached = hud_cache_.get(id);
			if (!cached.empty()) {
				pending.push_back(PendingHudBlock{&style, cached});
			}
		};

		auto base_color = [](const HudElementStyle& style) noexcept -> ImU32 {
			return ImGui::ColorConvertFloat4ToU32(ImVec4(style.text_color[0], style.text_color[1], style.text_color[2], style.text_color[3]));
		};

		emit_hud_element(HudElementId::FrameTimeReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			char buf[192];
			const double instant_fps = (current_frame_time_ms_ > 0.0) ? (1000.0 / current_frame_time_ms_) : 0.0;
			const double effective_fps = has_sufficient_rolling_frames_ ? (1000.0 / rolling_average_time_ms_) : instant_fps;
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			if (style.display_mode == HudDisplayMode::Compact || !style.show_label) {
				const std::string fps_display = Units::format_frame_time(has_sufficient_rolling_frames_ ? rolling_average_time_ms_ : current_frame_time_ms_, unit_prefs.frame_rate, prec);
				std::snprintf(buf, sizeof(buf), "%s", fps_display.c_str());
			} else if (style.display_mode == HudDisplayMode::Extended) {
				if (has_sufficient_rolling_frames_) {
					std::snprintf(buf, sizeof(buf), "Frame Time: %.*f ms | Instant: %.1f FPS | Avg[%u]: %.*f ms (%.1f FPS) | Samples: %zu", prec, current_frame_time_ms_, instant_fps, static_cast<unsigned int>(target_samples), prec, rolling_average_time_ms_, 1000.0 / rolling_average_time_ms_, frame_times_history_.size());
				} else {
					std::snprintf(buf, sizeof(buf), "Frame Time: %.*f ms | Instant: %.1f FPS | Avg: warming up %zu/%u", prec, current_frame_time_ms_, instant_fps, frame_times_history_.size(), static_cast<unsigned int>(target_samples));
				}
			} else {
				if (has_sufficient_rolling_frames_) {
					std::snprintf(buf, sizeof(buf), "Frame Time: %.*f ms (Avg[%u]: %.*f ms | %.1f FPS)", prec, current_frame_time_ms_, static_cast<unsigned int>(target_samples), prec, rolling_average_time_ms_, 1000.0 / rolling_average_time_ms_);
				} else {
					std::snprintf(buf, sizeof(buf), "Frame Time: %.*f ms (Avg: warming up %zu/%u...)", prec, current_frame_time_ms_, frame_times_history_.size(), static_cast<unsigned int>(target_samples));
				}
			}
			return {HudTextLine{buf, hud_resolve_dynamic_color(style, effective_fps, base_color(style))}};
		});

		emit_hud_element(HudElementId::CameraDistanceReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			char buf[160];
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const std::string radius_display = Units::format_distance(cam.radius * coordinate_length_scale, unit_prefs.distance, prec);
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s", radius_display.c_str());
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "r=%s", radius_display.c_str());
			} else if (style.display_mode == HudDisplayMode::Extended) {
				const std::string orbit_display = Units::format_distance(cam.orbit_distance * coordinate_length_scale, unit_prefs.distance, prec);
				std::snprintf(buf, sizeof(buf), "Camera Distance (r): %s | Orbit Distance: %s", radius_display.c_str(), orbit_display.c_str());
			} else {
				std::snprintf(buf, sizeof(buf), "Camera Distance (r): %s", radius_display.c_str());
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::CameraAnglesReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			char buf[176];
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const double theta_disp = Units::convert_angle_from_radians(cam.theta, unit_prefs.angle);
			const double phi_disp = Units::convert_angle_from_radians(cam.phi, unit_prefs.angle);
			const char* angle_suffix = Units::angle_unit_suffix(unit_prefs.angle);
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%.*f, %.*f %s", prec, theta_disp, prec, phi_disp, angle_suffix);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "(t,p)=(%.*f, %.*f) %s", prec, theta_disp, prec, phi_disp, angle_suffix);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Angles (theta, phi): (%.*f, %.*f) %s | (%.4f, %.4f) rad", prec, theta_disp, prec, phi_disp, angle_suffix, cam.theta, cam.phi);
			} else {
				std::snprintf(buf, sizeof(buf), "Angles (theta, phi): (%.*f, %.*f) %s", prec, theta_disp, prec, phi_disp, angle_suffix);
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::CameraOrientationReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			char buf[176];
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const double deg_to_rad = std::numbers::pi / 180.0;
			const double pitch_disp = Units::convert_angle_from_radians(cam.pitch * deg_to_rad, unit_prefs.angle);
			const double yaw_disp = Units::convert_angle_from_radians(cam.yaw * deg_to_rad, unit_prefs.angle);
			const double roll_disp = Units::convert_angle_from_radians(cam.roll * deg_to_rad, unit_prefs.angle);
			const char* angle_suffix = Units::angle_unit_suffix(unit_prefs.angle);
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%.*f, %.*f, %.*f %s", prec, pitch_disp, prec, yaw_disp, prec, roll_disp, angle_suffix);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "P/Y/R: %.*f/%.*f/%.*f %s", prec, pitch_disp, prec, yaw_disp, prec, roll_disp, angle_suffix);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Orientation (Pitch, Yaw, Roll): (%.*f, %.*f, %.*f) %s | FOV: %.*f deg", prec, pitch_disp, prec, yaw_disp, prec, roll_disp, angle_suffix, prec, cam.fov_deg);
			} else {
				std::snprintf(buf, sizeof(buf), "Orientation (Pitch, Yaw, Roll): (%.*f, %.*f, %.*f) %s", prec, pitch_disp, prec, yaw_disp, prec, roll_disp, angle_suffix);
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::MetricSummaryReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			char buf[192];
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const std::string mass_disp = Units::format_mass(params.mass, unit_prefs.mass, prec);
			const std::string charge_disp = Units::format_charge(params.charge, unit_prefs.charge, prec);
			if (style.display_mode == HudDisplayMode::Compact || !style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s", orchestrator_.active_metric_name().c_str());
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Metric: %s (Mass=%s, Spin=%.*f, Charge=%s) | Integrator: %s", orchestrator_.active_metric_name().c_str(), mass_disp.c_str(), prec, params.spin, charge_disp.c_str(), orchestrator_.active_integrator_name().c_str());
			} else {
				std::snprintf(buf, sizeof(buf), "Metric: %s (Mass=%s, Spin=%.*f, Charge=%s)", orchestrator_.active_metric_name().c_str(), mass_disp.c_str(), prec, params.spin, charge_disp.c_str());
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::RayStatisticsReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			char buf[160];
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%llu / %llu", static_cast<unsigned long long>(tel.horizon_pixels_absorbed), static_cast<unsigned long long>(tel.celestial_pixels_hit));
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "Abs %llu | Esc %llu", static_cast<unsigned long long>(tel.horizon_pixels_absorbed), static_cast<unsigned long long>(tel.celestial_pixels_hit));
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Absorbed Rays: %llu | Celestial Rays: %llu | Disk Hits: %llu | Avg Iterations: %.*f", static_cast<unsigned long long>(tel.horizon_pixels_absorbed), static_cast<unsigned long long>(tel.celestial_pixels_hit), static_cast<unsigned long long>(tel.accretion_disk_pixels_hit), prec, tel.average_iterations_used);
			} else {
				std::snprintf(buf, sizeof(buf), "Absorbed Rays: %llu | Celestial Rays: %llu", static_cast<unsigned long long>(tel.horizon_pixels_absorbed), static_cast<unsigned long long>(tel.celestial_pixels_hit));
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::SimulationClockReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			char buf[128];
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const std::string time_display = Units::format_time(snap.logical_time, unit_prefs.time, prec);
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s", time_display.c_str());
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "t=%s", time_display.c_str());
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Logical Time: %s | Tick #%llu | Rate: %.0f Hz", time_display.c_str(), static_cast<unsigned long long>(snap.tick_index), snap.tick_rate_hz);
			} else {
				std::snprintf(buf, sizeof(buf), "Logical Time: %s | Tick #%llu", time_display.c_str(), static_cast<unsigned long long>(snap.tick_index));
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::WarpFactorReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			char buf[128];
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			if (!style.show_label || style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "%.*fx", prec, snap.warp_factor);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Warp Factor: %.*fx | Paused: %s | Rate: %.0f Hz", prec, snap.warp_factor, snap.is_paused ? "Yes" : "No", snap.tick_rate_hz);
			} else {
				std::snprintf(buf, sizeof(buf), "Warp Factor: %.*fx", prec, snap.warp_factor);
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::PerformancePresetReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			char buf[160];
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			static constexpr const char* kPresetNames[] = {"Potato", "Performance", "Balanced", "High", "Ultra", "Extreme", "Custom", "Auto-Tuned"};
			const uint32_t preset_idx = std::min<uint32_t>(params.performance_preset, 7U);
			if (style.display_mode == HudDisplayMode::Compact || !style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s", kPresetNames[preset_idx]);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Performance Preset: %s | Scale: %.*fx | Steps: %u | GPU: %s", kPresetNames[preset_idx], prec, params.resolution_scale, params.max_ray_steps, params.use_gpu_compute ? "On" : "Off");
			} else {
				std::snprintf(buf, sizeof(buf), "Performance Preset: %s", kPresetNames[preset_idx]);
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::TelemetryQuickReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const double r_safe_link = std::max(cam.radius, 2.05 * params.mass);
			Metrics::KerrMetric<double> tel_metric(params.mass, params.spin, 1.0, 1.0);
			Core::FourVector<double> tel_pos(0.0, r_safe_link, cam.theta, cam.phi);
			const uint32_t tel_metric_id = get_metric_id_from_name(orchestrator_.active_metric_name());
			const double lapse = Observer::StaticObserverFrame::lapse(Observer::StaticObserverInputs{
				.metric_id = tel_metric_id,
				.mass = params.mass,
				.spin = params.spin,
				.charge = params.charge,
				.cosmological_lambda = params.cosmological_lambda,
				.wormhole_tidal_potential = params.wormhole_tidal_potential,
				.teves_critical_acceleration = params.teves_critical_acceleration,
				.radius = r_safe_link,
				.theta = cam.theta,
				.phi = cam.phi
			});
			char buf[160];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%.*f (%.*fx)", prec, lapse, prec, 1.0 / std::max(lapse, 1e-12));
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "alpha=%.*f", prec, lapse);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				const double omega_zamo = (std::abs(params.spin) > 1e-9 && Observer::StaticObserverFrame::has_frame_dragging(tel_metric_id)) ? Metrics::compute_zamo_angular_velocity(tel_metric, tel_pos) : 0.0;
				const std::string omega_str = Units::format_angular_velocity(omega_zamo, unit_prefs.angular_velocity, prec);
				std::snprintf(buf, sizeof(buf), "Lapse (alpha): %.*f | Time Dilation: %.*fx | ZAMO Omega: %s", prec, lapse, prec, 1.0 / std::max(lapse, 1e-12), omega_str.c_str());
			} else {
				std::snprintf(buf, sizeof(buf), "Lapse (alpha): %.*f | Time Dilation: %.*fx", prec, lapse, prec, 1.0 / std::max(lapse, 1e-12));
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::SpectrographQuickReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const bool on_disk = orchestrator_.has_primary_black_hole() && Optics::DiskThermalProfile::radius_within_disk(params.mass, params.spin, cam.radius);
			const double g_link = on_disk ? Optics::DiskThermalProfile::circular_orbit_redshift_factor(params.mass, cam.radius) : 1.0;
			char buf[144];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%.*f | %.*f EV", prec, g_link, prec, params.camera_exposure);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "g=%.*f", prec, g_link);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Doppler g: %.*f (%s) | Exposure: %.*f EV | Tonemap: %u", prec, g_link, on_disk ? "on disk band" : "off disk band", prec, params.camera_exposure, params.tonemapping_mode);
			} else {
				std::snprintf(buf, sizeof(buf), "Doppler g: %.*f | Exposure: %.*f EV", prec, g_link, prec, params.camera_exposure);
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::DiagnosticsQuickReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			char buf[192];
			if (style.display_mode == HudDisplayMode::Compact || !style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s", orchestrator_.active_metric_name().c_str());
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Metric: %s | Integrator: %s | rtol=%.1e | atol=%.1e", orchestrator_.active_metric_name().c_str(), orchestrator_.active_integrator_name().c_str(), params.integration_rtol, params.integration_atol);
			} else {
				std::snprintf(buf, sizeof(buf), "Metric: %s | Integrator: %s", orchestrator_.active_metric_name().c_str(), orchestrator_.active_integrator_name().c_str());
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::ProfilerFrameTimeReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto& profiler = orchestrator_.profiler();
			if (profiler.history().empty()) return {};
			const auto& latest = profiler.history().back();
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			char buf[176];
			if (style.display_mode == HudDisplayMode::Compact || !style.show_label) {
				std::snprintf(buf, sizeof(buf), "%.*f ms", prec, latest.frame_time_ms);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Frame: %.*f ms | Dispatch: %.*f ms | Upload: %.*f ms | HUD: %.*f ms", prec, latest.frame_time_ms, prec, latest.stage_time_ms[static_cast<size_t>(Orchestrator::ProfilerTaskStage::RenderDispatch)], prec, latest.stage_time_ms[static_cast<size_t>(Orchestrator::ProfilerTaskStage::TextureUpload)], prec, latest.stage_time_ms[static_cast<size_t>(Orchestrator::ProfilerTaskStage::HudOverlay)]);
			} else {
				std::snprintf(buf, sizeof(buf), "Frame: %.*f ms | Dispatch: %.*f ms | Upload: %.*f ms", prec, latest.frame_time_ms, prec, latest.stage_time_ms[static_cast<size_t>(Orchestrator::ProfilerTaskStage::RenderDispatch)], prec, latest.stage_time_ms[static_cast<size_t>(Orchestrator::ProfilerTaskStage::TextureUpload)]);
			}
			return {HudTextLine{buf, hud_resolve_dynamic_color(style, latest.frame_time_ms, base_color(style))}};
		});

		emit_hud_element(HudElementId::ProfilerBottleneckReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto report = orchestrator_.profiler().analyze_bottleneck(120);
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			char buf[176];
			if (style.display_mode == HudDisplayMode::Compact || !style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s", Orchestrator::profiler_stage_name(report.dominant_stage));
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Bottleneck: %s (%.*f%%)%s", Orchestrator::profiler_stage_name(report.dominant_stage), prec, report.dominant_share * 100.0, report.ray_step_saturated ? " | Step-Saturated" : "");
			} else {
				std::snprintf(buf, sizeof(buf), "Bottleneck: %s (%.*f%%)", Orchestrator::profiler_stage_name(report.dominant_stage), prec, report.dominant_share * 100.0);
			}
			return {HudTextLine{buf, hud_resolve_dynamic_color(style, report.dominant_share * 100.0, base_color(style))}};
		});

		emit_hud_element(HudElementId::ProfilerStageBreakdownReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto& profiler = orchestrator_.profiler();
			if (profiler.history().empty()) return {};
			const auto& latest = profiler.history().back();
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const double hud_ms = latest.stage_time_ms[static_cast<size_t>(Orchestrator::ProfilerTaskStage::HudOverlay)];
			const double cam_ms = latest.stage_time_ms[static_cast<size_t>(Orchestrator::ProfilerTaskStage::CameraUpdate)];
			const double schem_ms = latest.stage_time_ms[static_cast<size_t>(Orchestrator::ProfilerTaskStage::SchematicOverlay)];
			const double post_ms = latest.stage_time_ms[static_cast<size_t>(Orchestrator::ProfilerTaskStage::PostProcessing)];
			const double read_ms = latest.stage_time_ms[static_cast<size_t>(Orchestrator::ProfilerTaskStage::FramebufferReadback)];
			char buf[256];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%.*f / %.*f / %.*f / %.*f / %.*f ms", prec, hud_ms, prec, cam_ms, prec, schem_ms, prec, post_ms, prec, read_ms);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "HUD %.*f | Post %.*f | Read %.*f ms", prec, hud_ms, prec, post_ms, prec, read_ms);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				const double dispatch_ms = latest.stage_time_ms[static_cast<size_t>(Orchestrator::ProfilerTaskStage::RenderDispatch)];
				std::snprintf(buf, sizeof(buf), "Dispatch: %.*f | HUD: %.*f | Cam: %.*f | Schem: %.*f | Post: %.*f | Readback: %.*f ms", prec, dispatch_ms, prec, hud_ms, prec, cam_ms, prec, schem_ms, prec, post_ms, prec, read_ms);
			} else {
				std::snprintf(buf, sizeof(buf), "HUD Overlay: %.*f ms | Camera: %.*f ms | Schematic: %.*f ms | Post-Process: %.*f ms | Readback: %.*f ms", prec, hud_ms, prec, cam_ms, prec, schem_ms, prec, post_ms, prec, read_ms);
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::ProfilerGpuCpuSplitReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto& history = orchestrator_.profiler().history();
			if (history.empty()) return {};
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const size_t window_count = std::min<size_t>(history.size(), 120);
			size_t gpu_frames = 0;
			for (size_t i = history.size() - window_count; i < history.size(); ++i) {
				if (history[i].used_gpu_path) ++gpu_frames;
			}
			const double gpu_ratio = static_cast<double>(gpu_frames) / static_cast<double>(window_count) * 100.0;
			char buf[128];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%.*f%% / %.*f%%", prec, gpu_ratio, prec, 100.0 - gpu_ratio);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "GPU %.*f%%", prec, gpu_ratio);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "GPU Path: %.*f%% | CPU Path: %.*f%% (last %zu frames)", prec, gpu_ratio, prec, 100.0 - gpu_ratio, window_count);
			} else {
				std::snprintf(buf, sizeof(buf), "GPU Path: %.*f%% | CPU Path: %.*f%%", prec, gpu_ratio, prec, 100.0 - gpu_ratio);
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::ProfilerRayClassificationReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto& history = orchestrator_.profiler().history();
			if (history.empty()) return {};
			const auto& latest = history.back();
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const uint64_t total = std::max<uint64_t>(latest.horizon_pixels + latest.celestial_pixels + latest.disk_pixels, uint64_t{1});
			const double h_pct = static_cast<double>(latest.horizon_pixels) / static_cast<double>(total) * 100.0;
			const double c_pct = static_cast<double>(latest.celestial_pixels) / static_cast<double>(total) * 100.0;
			const double d_pct = static_cast<double>(latest.disk_pixels) / static_cast<double>(total) * 100.0;
			char buf[192];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%llu / %llu / %llu", static_cast<unsigned long long>(latest.horizon_pixels), static_cast<unsigned long long>(latest.celestial_pixels), static_cast<unsigned long long>(latest.disk_pixels));
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "H:%.*f%% C:%.*f%% D:%.*f%%", prec, h_pct, prec, c_pct, prec, d_pct);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Horizon: %llu (%.*f%%) | Celestial: %llu (%.*f%%) | Disk: %llu (%.*f%%)", static_cast<unsigned long long>(latest.horizon_pixels), prec, h_pct, static_cast<unsigned long long>(latest.celestial_pixels), prec, c_pct, static_cast<unsigned long long>(latest.disk_pixels), prec, d_pct);
			} else {
				std::snprintf(buf, sizeof(buf), "Horizon: %llu | Celestial: %llu | Disk: %llu", static_cast<unsigned long long>(latest.horizon_pixels), static_cast<unsigned long long>(latest.celestial_pixels), static_cast<unsigned long long>(latest.disk_pixels));
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::ProfilerIterationRangeReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			char buf[128];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%u - %u", tel.min_iterations_used, tel.max_iterations_used);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "Iter %u-%u", tel.min_iterations_used, tel.max_iterations_used);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Ray Iterations: %u - %u | Avg: %.*f", tel.min_iterations_used, tel.max_iterations_used, prec, tel.average_iterations_used);
			} else {
				std::snprintf(buf, sizeof(buf), "Ray Iterations: %u - %u", tel.min_iterations_used, tel.max_iterations_used);
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::BodyCountReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const size_t total_bodies = orchestrator_.nbody_system().body_count();
			char buf[96];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%zu", total_bodies);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "%zu bodies", total_bodies);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "N-Body Count: %zu total | Sent: %u / %u", total_bodies, tel.bodies_sent_this_frame, tel.bodies_total_enabled_this_frame);
			} else {
				std::snprintf(buf, sizeof(buf), "N-Body Count: %zu", total_bodies);
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::GpuComputeStatusReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			char buf[128];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s", tel.used_gpu_path ? "GPU" : "CPU");
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "GPU: %s", tel.used_gpu_path ? "Active" : "Idle");
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "GPU Path: %s | Enabled: %s | Available: %s", tel.used_gpu_path ? "Active" : "Idle", params.use_gpu_compute ? "Yes" : "No", pipeline_.gpu_compute_available() ? "Yes" : "No");
			} else {
				std::snprintf(buf, sizeof(buf), "GPU Path: %s", tel.used_gpu_path ? "Active" : "Idle");
			}
			std::vector<HudTextLine> lines{HudTextLine{buf}};
			if (pipeline_.cluster_extension().is_cluster_bound()) {
				char cluster_buf[192];
				const auto& cluster_frame = tel.cluster;
				if (style.display_mode == HudDisplayMode::Compact || !style.show_label) {
					std::snprintf(cluster_buf, sizeof(cluster_buf), "Cluster: %u workers", pipeline_.cluster_extension().workers_active());
				} else if (style.display_mode == HudDisplayMode::Extended) {
					std::snprintf(cluster_buf, sizeof(cluster_buf), "Cluster: %s | %u workers | Remote %u | Local %u | Reclaimed %u | Frame %.*f ms | Decode %.*f ms | RTT %.*f ms | %.*f MiB", tel.used_cluster_path ? "Active" : "Idle", pipeline_.cluster_extension().workers_active(), cluster_frame.tiles_remote, cluster_frame.tiles_local, cluster_frame.tiles_reclaimed, prec, cluster_frame.frame_ms, prec, cluster_frame.decode_ms, prec, cluster_frame.round_trip_mean_ms, prec, static_cast<double>(cluster_frame.bytes_received) / (1024.0 * 1024.0));
				} else {
					std::snprintf(cluster_buf, sizeof(cluster_buf), "Cluster: %s | %u workers | Remote %u / Local %u tiles", tel.used_cluster_path ? "Active" : "Idle", pipeline_.cluster_extension().workers_active(), cluster_frame.tiles_remote, cluster_frame.tiles_local);
				}
				lines.push_back(HudTextLine{cluster_buf});
			}
			return lines;
		});

		emit_hud_element(HudElementId::IntegratorStatsReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			char buf[160];
			if (style.display_mode == HudDisplayMode::Compact || !style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s", orchestrator_.active_integrator_name().c_str());
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Integrator: %s | rtol: %.1e | atol: %.1e | Max Steps: %u", orchestrator_.active_integrator_name().c_str(), params.integration_rtol, params.integration_atol, params.max_ray_steps);
			} else {
				std::snprintf(buf, sizeof(buf), "Integrator: %s", orchestrator_.active_integrator_name().c_str());
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::ConstantsQuickReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto& constants = orchestrator_.constants_engine();
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			static constexpr const char* kPresetLabels[] = {"SI", "Planck", "Custom"};
			const uint32_t preset_idx = std::min<uint32_t>(static_cast<uint32_t>(constants.active_preset()), 2U);
			char buf[192];
			if (style.display_mode == HudDisplayMode::Compact || !style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s", kPresetLabels[preset_idx]);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				const std::string c_disp = Units::format_velocity(constants.sim_speed_of_light(), unit_prefs.velocity, prec);
				const std::string l0_disp = Units::format_distance(constants.length_scale(), unit_prefs.distance, prec);
				std::snprintf(buf, sizeof(buf), "Constants: %s | c=%s | G=%.*e | L0=%s", kPresetLabels[preset_idx], c_disp.c_str(), prec, constants.sim_gravitational_constant(), l0_disp.c_str());
			} else {
				std::snprintf(buf, sizeof(buf), "Constants: %s Preset", kPresetLabels[preset_idx]);
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::RayProbeReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto& probe = ray_probe_result_;
			if (!probe.valid) return {};
			const double mass_scale = std::max(params.mass, 1e-9);
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const char* fate = probe.disk_hit ? "Disk" : Optics::ray_termination_name(probe.termination);
			char buf[224];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s | %.*f", fate, prec, probe.spectral_shift_g);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "%s | g=%.*f", fate, prec, probe.spectral_shift_g);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Probe (%u, %u): %s | g=%.*f | b=%.*f M | Q=%.*e | Iterations: %u", probe.pixel_x, probe.pixel_y, fate, prec, probe.spectral_shift_g, prec, probe.impact_parameter / mass_scale, prec, probe.carter_constant, probe.iterations);
			} else {
				std::snprintf(buf, sizeof(buf), "Probe: %s | g=%.*f | b=%.*f M", fate, prec, probe.spectral_shift_g, prec, probe.impact_parameter / mass_scale);
			}
			return {HudTextLine{buf, hud_resolve_dynamic_color(style, probe.spectral_shift_g, base_color(style))}};
		});

		emit_hud_element(HudElementId::RayProbeEmissionReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto& probe = ray_probe_result_;
			if (!probe.valid) return {};
			const double mass_scale = std::max(params.mass, 1e-9);
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const double emission_sin_theta = std::sin(probe.emission_theta);
			const Observer::CoordinateVector emission_cartesian{
				probe.emission_r * emission_sin_theta * std::cos(probe.emission_phi),
				probe.emission_r * emission_sin_theta * std::sin(probe.emission_phi),
				probe.emission_r * std::cos(probe.emission_theta)
			};
			const auto emission_lines = describe_position_lines(
				"Emission", emission_cartesian, coordinate_frame, coordinate_length_scale, unit_prefs,
				coordinate_display.primary, coordinate_display.secondary, coordinate_display.secondary_enabled,
				prec, style.display_mode == HudDisplayMode::Compact, coordinate_display.show_axis_labels
			);
			std::vector<HudTextLine> block;
			for (const auto& emission_line : emission_lines) {
				block.push_back(HudTextLine{emission_line});
			}
			if (style.display_mode == HudDisplayMode::Extended) {
				char buf[96];
				std::snprintf(buf, sizeof(buf), "Closest Approach: %.*f M | r_e=%.*f M", prec, probe.minimum_radius / mass_scale, prec, probe.emission_r / mass_scale);
				block.push_back(HudTextLine{buf});
			}
			return block;
		});

		emit_hud_element(HudElementId::RayProbeGeometryReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto& probe = ray_probe_result_;
			if (!probe.valid) return {};
			const double mass_scale = std::max(params.mass, 1e-9);
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const std::string deflection_text = Units::format_angle(probe.deflection_angle, unit_prefs.angle);
			char buf[256];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s | %.*f M", deflection_text.c_str(), prec, probe.minimum_radius / mass_scale);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "Deflection %s | Order %u", deflection_text.c_str(), probe.image_order);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				const std::string temperature_text = probe.disk_hit ? Units::format_temperature(probe.disk_observed_temperature_k, unit_prefs.temperature, prec) : std::string("n/a");
				std::snprintf(buf, sizeof(buf), "Deflection: %s | Disk Image Order: %u | Closest Approach: %.*f M | E=%.*f | Observed Disk Temperature: %s", deflection_text.c_str(), probe.image_order, prec, probe.minimum_radius / mass_scale, prec, probe.energy, temperature_text.c_str());
			} else {
				std::snprintf(buf, sizeof(buf), "Deflection: %s | Disk Crossings: %u | Closest Approach: %.*f M", deflection_text.c_str(), probe.disk_crossings, prec, probe.minimum_radius / mass_scale);
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::PolarizationQuickReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto& pol = linked_readouts_.polarization;
			if (!pol.valid) return {};
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			char buf[224];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%.*f%% | %.*f deg", prec, 100.0 * pol.dolp, prec, pol.evpa_deg);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "DoLP %.*f%% | EVPA %.*f deg", prec, 100.0 * pol.dolp, prec, pol.evpa_deg);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Polarization @ %.4g nm: DoLP %.*f%% | DoCP %.*f%% | EVPA %.*f deg | I=%.*e", pol.wavelength_nm, prec, 100.0 * pol.dolp, prec, 100.0 * pol.docp, prec, pol.evpa_deg, prec, pol.intensity);
			} else {
				std::snprintf(buf, sizeof(buf), "Polarization @ %.4g nm: DoLP %.*f%% | DoCP %.*f%% | EVPA %.*f deg", pol.wavelength_nm, prec, 100.0 * pol.dolp, prec, 100.0 * pol.docp, prec, pol.evpa_deg);
			}
			return {HudTextLine{buf, hud_resolve_dynamic_color(style, pol.dolp * 100.0, base_color(style))}};
		});

		emit_hud_element(HudElementId::InterferometryQuickReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto& vlbi = linked_readouts_.interferometry;
			if (!vlbi.valid) return {};
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			char buf[224];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%.*f uas", prec, vlbi.resolution_uas);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "VLBI %.*f uas", prec, vlbi.resolution_uas);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "VLBI: %zu visibilities | %zu closure phases | B_max %.*f Glambda | Resolution %.*f uas | Mean SNR %.*f", vlbi.visibility_count, vlbi.closure_count, prec, vlbi.maximum_baseline_glambda, prec, vlbi.resolution_uas, prec, vlbi.mean_snr);
			} else {
				std::snprintf(buf, sizeof(buf), "VLBI: %zu vis | B_max %.*f Glambda | Resolution %.*f uas", vlbi.visibility_count, prec, vlbi.maximum_baseline_glambda, prec, vlbi.resolution_uas);
			}
			return {HudTextLine{buf, hud_resolve_dynamic_color(style, vlbi.mean_snr, base_color(style))}};
		});

		emit_hud_element(HudElementId::DarkMatterQuickReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto& dm_field = params.dark_matter;
			if (!dm_field.enabled) return {};
			uint32_t active_halos = 0;
			for (uint32_t i = 0; i < dm_field.count; ++i) {
				if (dm_field.halos[i].enabled) ++active_halos;
			}
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const size_t mode_index = std::min<size_t>(dm_field.visualization_mode, DarkMatter::kDarkMatterVisualizationModeCount - 1);
			char buf[224];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%u/%u (%.*f M)", active_halos, dm_field.count, prec, dm_field.total_halo_mass());
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "DM %u/%u", active_halos, dm_field.count);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Dark Matter: %u/%u halos | Mass %.*f M | Lensing %s | Glow %s (%s) | N-Body %s", active_halos, dm_field.count, prec, dm_field.total_halo_mass(), dm_field.lensing_enabled ? "On" : "Off", dm_field.visualization_enabled ? "On" : "Off", DarkMatter::kDarkMatterVisualizationModeNames[mode_index], dm_field.affects_bodies ? "On" : "Off");
			} else {
				std::snprintf(buf, sizeof(buf), "Dark Matter: %u/%u halos | Mass %.*f M | Lensing %s", active_halos, dm_field.count, prec, dm_field.total_halo_mass(), dm_field.lensing_enabled ? "On" : "Off");
			}
			return {HudTextLine{buf}};
		});

		emit_hud_element(HudElementId::CameraPositionReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const auto position_lines = describe_position_lines(
				"Camera", cam.position, coordinate_frame, coordinate_length_scale, unit_prefs,
				coordinate_display.primary, coordinate_display.secondary, coordinate_display.secondary_enabled,
				prec, style.display_mode == HudDisplayMode::Compact || !style.show_label, coordinate_display.show_axis_labels
			);
			std::vector<HudTextLine> block;
			block.reserve(position_lines.size() + 1U);
			for (const auto& position_line : position_lines) {
				block.push_back(HudTextLine{position_line});
			}
			if (style.display_mode == HudDisplayMode::Extended) {
				const double speed_mps = std::sqrt(cam.velocity[0] * cam.velocity[0] + cam.velocity[1] * cam.velocity[1] + cam.velocity[2] * cam.velocity[2]) * orchestrator_.constants_engine().speed_scale();
				const std::string vel_disp = Units::format_velocity(speed_mps, unit_prefs.velocity, prec);
				const std::string r_disp = Units::format_distance(cam.radius * coordinate_length_scale, unit_prefs.distance, prec);
				char ext_buf[128];
				std::snprintf(ext_buf, sizeof(ext_buf), "r=%s | Speed=%s", r_disp.c_str(), vel_disp.c_str());
				block.push_back(HudTextLine{ext_buf});
			}
			return block;
		});

		emit_hud_element(HudElementId::CursorReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			if (!cursor_inside_) return {};
			const int prec = std::clamp(style.decimal_precision, 0, 6);
			const ImVec2 mouse_screen = ImGui::GetMousePos();
			const uint32_t cursor_frame_w = (display_frame_width_ > 0U) ? display_frame_width_ : current_width_;
			const uint32_t cursor_frame_h = (display_frame_height_ > 0U) ? display_frame_height_ : current_height_;
			std::vector<HudTextLine> cursor_block;
			char buf[256];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "(%u, %u)", cursor_pixel_x_, cursor_pixel_y_);
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "Cursor px (%u, %u)", cursor_pixel_x_, cursor_pixel_y_);
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Cursor: screen (%.0f, %.0f) | viewport (%.0f, %.0f) | pixel (%u, %u) / %ux%u | UV (%.*f, %.*f)", static_cast<double>(mouse_screen.x), static_cast<double>(mouse_screen.y), static_cast<double>(cursor_viewport_position_.x), static_cast<double>(cursor_viewport_position_.y), cursor_pixel_x_, cursor_pixel_y_, cursor_frame_w, cursor_frame_h, prec, static_cast<double>(cursor_uv_.x), prec, static_cast<double>(cursor_uv_.y));
			} else {
				std::snprintf(buf, sizeof(buf), "Cursor: screen (%.0f, %.0f) | pixel (%u, %u) / %ux%u", static_cast<double>(mouse_screen.x), static_cast<double>(mouse_screen.y), cursor_pixel_x_, cursor_pixel_y_, cursor_frame_w, cursor_frame_h);
			}
			cursor_block.push_back(HudTextLine{buf});

			const auto& cursor_probe = cursor_probe_result_;
			if (cursor_probe.valid && style.display_mode != HudDisplayMode::Compact) {
				const double cursor_mass_scale = std::max(params.mass, 1e-9);
				const char* cursor_fate = cursor_probe.disk_hit ? "Disk" : Optics::ray_termination_name(cursor_probe.termination);
				std::snprintf(buf, sizeof(buf), "Cursor Ray: %s | g=%.*f | b=%.*f M", cursor_fate, prec, cursor_probe.spectral_shift_g, prec, cursor_probe.impact_parameter / cursor_mass_scale);
				cursor_block.push_back(HudTextLine{buf});

				const double cursor_sin_theta = std::sin(cursor_probe.emission_theta);
				const Observer::CoordinateVector cursor_emission{
					cursor_probe.emission_r * cursor_sin_theta * std::cos(cursor_probe.emission_phi),
					cursor_probe.emission_r * cursor_sin_theta * std::sin(cursor_probe.emission_phi),
					cursor_probe.emission_r * std::cos(cursor_probe.emission_theta)
				};
				const auto cursor_lines = describe_position_lines(
					"Cursor Ray Emission", cursor_emission, coordinate_frame, coordinate_length_scale, unit_prefs,
					coordinate_display.primary, coordinate_display.secondary, coordinate_display.secondary_enabled,
					prec, false, coordinate_display.show_axis_labels
				);
				for (const auto& cursor_line : cursor_lines) {
					cursor_block.push_back(HudTextLine{cursor_line});
				}

				if (style.display_mode == HudDisplayMode::Extended) {
					const auto& direction = cursor_probe_query_.direction;
					const double direction_length = std::sqrt(direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2]);
					const double direction_theta = (direction_length > 1e-12) ? std::acos(std::clamp(direction[2] / direction_length, -1.0, 1.0)) : 0.0;
					const double direction_phi = std::atan2(direction[1], direction[0]);
					const char* angle_suffix = Units::angle_unit_suffix(unit_prefs.angle);
					std::snprintf(buf, sizeof(buf), "Ray Direction: theta=%.*f %s | phi=%.*f %s", prec, Units::convert_angle_from_radians(direction_theta, unit_prefs.angle), angle_suffix, prec, Units::convert_angle_from_radians(direction_phi, unit_prefs.angle), angle_suffix);
					cursor_block.push_back(HudTextLine{buf});
				}
			}
			return cursor_block;
		});

		emit_hud_element(HudElementId::ArrowKeysModeReadout, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			const auto am = camera_controller_.config().arrow_keys_mode;
			char buf[128];
			if (!style.show_label) {
				std::snprintf(buf, sizeof(buf), "%s", arrow_keys_mode_name(am));
			} else if (style.display_mode == HudDisplayMode::Compact) {
				std::snprintf(buf, sizeof(buf), "Arrows: %s", arrow_keys_mode_name(am));
			} else if (style.display_mode == HudDisplayMode::Extended) {
				std::snprintf(buf, sizeof(buf), "Arrow Keys Mode: %s (Sens %.2fx)", arrow_keys_mode_name(am), camera_controller_.config().arrow_look_sensitivity);
			} else {
				std::snprintf(buf, sizeof(buf), "Arrow Keys Mode: %s", arrow_keys_mode_name(am));
			}
			const ImU32 col = (am != ArrowKeysMode::Movement) ? IM_COL32(255, 215, 60, 240) : base_color(style);
			return {HudTextLine{buf, col}};
		});

		emit_hud_element(HudElementId::NavigationControlsPanel, [&](const HudElementStyle& style) -> std::vector<HudTextLine> {
			std::vector<HudTextLine> nav_lines;
			if (style.show_label) {
				nav_lines.push_back(HudTextLine{"Control Summary:", IM_COL32(102, 204, 255, 255)});
			}
			for (size_t i = 0; i < static_cast<size_t>(InputAction::Count); ++i) {
				const auto action = static_cast<InputAction>(i);
				const auto& b = kb.get(action);
				const bool kb_bound = (b.primary_key != GLFW_KEY_UNKNOWN) || (b.secondary_key != GLFW_KEY_UNKNOWN);
				const bool kb_visible = kb_bound && hud_layout_.keybind_summary_visible[i];

				bool gp_visible = false;
				std::string gp_str;
				if (gamepad_connected && hud_layout_.show_gamepad_in_summary && i < gpc.bindings.size()) {
					const auto& gpb = gpc.bindings[i];
					if (!gpb.empty() && hud_layout_.gamepad_summary_visible[i]) {
						gp_visible = true;
						gp_str = format_gamepad_binding(gpb, gpc.button_style, active_gamepad_model);
					}
				}

				if (!kb_visible && !gp_visible) {
					continue;
				}

				std::string combo_desc;
				if (kb_visible && gp_visible) {
					combo_desc = format_key_binding(b, kb.layout()) + " [GP: " + gp_str + "]";
				} else if (kb_visible) {
					combo_desc = format_key_binding(b, kb.layout());
				} else {
					combo_desc = "GP: " + gp_str;
				}

				const bool kb_active = (window != nullptr) && kb.is_pressed(action, window);
				const bool gp_active = gamepad_connected && (i < gpc.bindings.size()) && camera_controller_.is_gamepad_action_active(i);
				const bool active = kb_active || gp_active;
				const ImU32 col = active ? IM_COL32(255, 242, 51, 255) : base_color(style);
				std::string line_text;
				if (style.display_mode == HudDisplayMode::Compact) {
					line_text = combo_desc;
				} else if (style.display_mode == HudDisplayMode::Extended) {
					line_text = combo_desc + ": " + std::string(input_action_name(action)) + (active ? " [ACTIVE]" : "");
				} else {
					line_text = combo_desc + ": " + std::string(input_action_name(action));
				}
				nav_lines.push_back(HudTextLine{std::move(line_text), col});
			}
			if (nav_lines.size() <= (style.show_label ? 1U : 0U)) {
				return {};
			}
			return nav_lines;
		});

		std::stable_sort(pending.begin(), pending.end(), [](const PendingHudBlock& a, const PendingHudBlock& b) noexcept {
			return a.style->draw_priority > b.style->draw_priority;
		});

		HudAutoArranger arranger;
		if (hud_layout_.auto_arrange_enabled) {
			const auto& toolbar_style = hud_layout_.element(HudElementId::ViewportToolbar);
			if (toolbar_style.enabled) {
				arranger.reserve(toolbar_style.anchor, ImVec2(900.0f, 34.0f), hud_layout_.auto_arrange_spacing);
			}
		}
		for (const auto& block : pending) {
			const auto& style = *block.style;
			const ImVec2 block_size = measure_hud_block(style, block.lines);

			ImVec2 local_pos;
			if (hud_layout_.auto_arrange_enabled) {
				local_pos = arranger.place(style.anchor, avail, block_size, hud_layout_.auto_arrange_spacing);
				local_pos.x = std::max(local_pos.x + style.nudge_x, 0.0f);
				local_pos.y = std::max(local_pos.y + style.nudge_y, 0.0f);
			} else {
				local_pos = hud_anchor_resolve(style.anchor, avail, block_size, style.offset_x, style.offset_y);
			}

			const ImVec2 screen_pos(window_pos.x + local_pos.x, window_pos.y + local_pos.y);
			draw_hud_block_at(draw_list, screen_pos, style, block.lines);
		}
	}
};

}
