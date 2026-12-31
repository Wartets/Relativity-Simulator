#pragma once

#include "relativistic/core/engine_log.hpp"
#include "relativistic/core/system_console.hpp"
#include "relativistic/dynamics/bulk_body_actions.hpp"
#include "relativistic/io/capture/screenshot_capture_settings.hpp"
#include "relativistic/io/capture/screenshot_exporter.hpp"
#include "relativistic/io/capture/video_capture_settings.hpp"
#include "relativistic/io/scenario/scenario_locator.hpp"
#include "relativistic/io/user_settings.hpp"
#include "relativistic/orchestrator/session_state.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/startup/startup_progress.hpp"
#include "relativistic/startup/window_icon.hpp"
#include "relativistic/ui/body_manager/body_manager_window.hpp"
#include "relativistic/ui/capture_studio_window.hpp"
#include "relativistic/ui/constants_window.hpp"
#include "relativistic/ui/control_panel_window.hpp"
#include "relativistic/ui/hud/hud_manager_window.hpp"
#include "relativistic/ui/input/input_actions.hpp"
#include "relativistic/ui/input/keybind_settings_window.hpp"
#include "relativistic/ui/interactive_camera_controller.hpp"
#include "relativistic/ui/log_console_window.hpp"
#include "relativistic/ui/metric_catalog.hpp"
#include "relativistic/ui/performance/performance_analysis_window.hpp"
#include "relativistic/ui/performance/performance_settings_window.hpp"
#include "relativistic/ui/scenario_selector_window.hpp"
#include "relativistic/ui/skybox_editor.hpp"
#include "relativistic/ui/spectrograph_window.hpp"
#include "relativistic/ui/telemetry_window.hpp"
#include "relativistic/ui/utils/window_chrome.hpp"
#include "relativistic/ui/viewport/secondary_view_window.hpp"
#include "relativistic/ui/viewport/secondary_viewport_manager.hpp"
#include "relativistic/ui/viewport/viewport_primary_window.hpp"
#include "relativistic/ui/visual_diagnostics_window.hpp"
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
#include "relativistic/distributed/cluster_master_service.hpp"
#endif

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <implot.h>
#include <GLFW/glfw3.h>

#include <vector>
#include <memory>
#include <string>
#include <chrono>
#include <stdexcept>
#include <exception>
#include <algorithm>
#include <optional>
#include <cstring>
#include <atomic>
#include <thread>
#include <string_view>
#include <filesystem>
#include <system_error>

namespace Relativistic::UI {

enum class UiLayoutPreset : uint32_t {
	MultiWindowDetached = 0,
	DockedWorkspace = 1,
	ViewportFocused = 2,
	DeepAnalysis = 3
};

class UiManager {
private:
	GLFWwindow* main_window_{nullptr};
	Orchestrator::SimulationOrchestrator<1024>& orchestrator_;
	IO::UserSettings& user_settings_;
	WindowChromeController window_chrome_;
	InteractiveCameraController camera_controller_;
	KeybindSettingsWindow keybind_window_;
	HudManagerWindow hud_manager_window_;
	ActionEdgeTracker global_action_tracker_{};

	std::unique_ptr<ViewportPrimaryWindow> viewport_window_;
	std::unique_ptr<CaptureStudioWindow> capture_studio_window_;
	std::unique_ptr<ScenarioSelectorWindow> scenario_window_;
	TelemetryWindow telemetry_window_;
	SpectrographWindow spectrograph_window_;
	ControlPanelWindow control_panel_window_;
	PerformanceSettingsWindow performance_window_;
	PerformanceAnalysisWindow performance_analysis_window_;
	VisualDiagnosticsWindow diagnostics_window_;
	BodyManagerWindow body_manager_window_;
	ConstantsWindow constants_window_;
	LogConsoleWindow log_console_window_;
	std::unique_ptr<SecondaryViewportManager> secondary_viewport_manager_;
	bool secondary_viewport_manager_panel_open_{false};
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
	std::unique_ptr<Distributed::ClusterMasterService> cluster_master_;
#endif

	std::string imgui_ini_path_{};
	bool glfw_initialized_{false};
	bool imgui_context_created_{false};
	bool platform_backends_ready_{false};
	bool show_viewport_{true};
	bool multi_window_mode_{true};
	bool pending_layout_reset_{false};
	bool window_skybox_editor_open_{false};
	UiLayoutPreset current_layout_{UiLayoutPreset::MultiWindowDetached};
	std::string last_active_window_{"Master Simulation Controls"};
	int focus_restore_frames_{5};

	std::chrono::steady_clock::time_point last_frame_time_;
	double autosave_elapsed_seconds_{0.0};
	static constexpr double kAutosaveIntervalSeconds = 20.0;
	bool session_state_loaded_from_disk_{false};
	uint64_t last_saved_session_state_version_{0};

public:
	explicit UiManager(Orchestrator::SimulationOrchestrator<1024>& orchestrator, IO::UserSettings& user_settings)
		: orchestrator_(orchestrator),
		  user_settings_(user_settings),
		  window_chrome_(user_settings.window_chrome),
		  camera_controller_(orchestrator),
		  keybind_window_(camera_controller_.config()),
		  hud_manager_window_(user_settings_.hud_layout),
		  control_panel_window_(orchestrator, camera_controller_, user_settings_.hud_layout, user_settings_.schematic_view, user_settings_.spatial_reference, hud_manager_window_.open_state(), keybind_window_.open_state(), &user_settings_),
		  performance_window_(orchestrator),
		  performance_analysis_window_(orchestrator),
		  diagnostics_window_(orchestrator),
		  body_manager_window_(orchestrator),
		  constants_window_(orchestrator),
		  secondary_viewport_manager_(std::make_unique<SecondaryViewportManager>(orchestrator)) {
		body_manager_window_.attach_persisted_settings(user_settings_);
		performance_window_.attach_user_settings(user_settings_);
	}

	~UiManager() {
		shutdown();
	}

	void initialize() {
		report_startup(Startup::StartupStage::WindowSystem, 0.0f, "Creating window system", "Initializing GLFW...");
		if (!glfwInit()) {
			throw std::runtime_error("Failed to initialize GLFW");
		}
		glfw_initialized_ = true;
		report_startup(Startup::StartupStage::WindowSystem, 0.4f, "Creating window system", std::string("GLFW ready: ") + glfwGetVersionString());

		glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
		glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
		glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if defined(__APPLE__)
		glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
		glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);
		glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
		report_startup(Startup::StartupStage::WindowSystem, 0.7f, "Creating window system", "Creating the main window (hidden until startup completes)...");

		main_window_ = glfwCreateWindow(1920, 1080, "Relativistic Engine - Primary Simulation Host", nullptr, nullptr);
		if (!main_window_) {
			const char* description = nullptr;
			glfwGetError(&description);
			throw std::runtime_error(std::string("Failed to create the main window: ") + ((description != nullptr) ? description : "unknown error"));
		}

		Startup::apply_glfw_window_icon(main_window_);
		glfwMakeContextCurrent(main_window_);
		glfwSwapInterval(1);
		const char* renderer_name = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
		report_startup(Startup::StartupStage::GraphicsContext, 0.0f, "Initializing graphics", std::string("OpenGL context ready: ") + ((renderer_name != nullptr) ? renderer_name : "unknown renderer"));

		glfwSetWindowUserPointer(main_window_, this);
		glfwSetScrollCallback(main_window_, [](GLFWwindow* win, double, double yoffset) noexcept {
			try {
				auto* self = static_cast<UiManager*>(glfwGetWindowUserPointer(win));
				if (self && self->viewport_window_ && self->viewport_window_->is_hovered()) {
					if (self->camera_controller_.config().keybinds.is_active(InputAction::ZoomModifier, win)) {
						self->viewport_window_->handle_zoom_scroll(yoffset);
					} else {
						self->camera_controller_.handle_scroll(yoffset);
					}
				}
			} catch (const std::exception& ex) {
				Core::log_error(std::string("Scroll callback failed and was ignored: ") + ex.what());
			} catch (...) {
				Core::log_error("Scroll callback failed with an unknown error and was ignored.");
			}
		});

		report_startup(Startup::StartupStage::GraphicsContext, 0.3f, "Initializing graphics", "Creating the Dear ImGui and ImPlot contexts...");
		IMGUI_CHECKVERSION();
		ImGui::CreateContext();
		ImPlot::CreateContext();
		imgui_context_created_ = true;
		ImGuiIO& io = ImGui::GetIO();
		configure_imgui_ini_path(io);
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
		io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

		ImGui::StyleColorsDark();

		ImGuiStyle& style = ImGui::GetStyle();
		style.WindowRounding = 6.0f;
		style.ChildRounding = 4.0f;
		style.FrameRounding = 4.0f;
		style.PopupRounding = 4.0f;
		style.ScrollbarRounding = 4.0f;
		style.GrabRounding = 4.0f;
		style.TabRounding = 4.0f;
		style.WindowMenuButtonPosition = ImGuiDir_Right;
		style.Colors[ImGuiCol_WindowBg].w = 0.96f;
		style.Colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.04f, 0.04f, 0.07f, 1.0f);

		report_startup(Startup::StartupStage::GraphicsContext, 0.7f, "Initializing graphics", "Initializing the GLFW and OpenGL 3.3 platform backends...");
		ImGui_ImplGlfw_InitForOpenGL(main_window_, true);
		ImGui_ImplOpenGL3_Init("#version 330");
		platform_backends_ready_ = true;
		publish_graphics_environment();
		report_startup(Startup::StartupStage::GraphicsContext, 1.0f, "Initializing graphics", "Graphics context ready");

		if (Startup::StartupProgress* prog = Startup::active_progress()) {
			prog->set_auto_start_if_warm(user_settings_.startup_shader_auto_apply);
			Startup::StartupShaderSelection def_sel{};
			def_sel.use_cpu_only = !user_settings_.default_use_gpu_compute;
			def_sel.opt_level = std::min(user_settings_.shader_optimization_level, 2U);
			def_sel.precision_mode = static_cast<uint32_t>(std::clamp(static_cast<int>(orchestrator_.get_custom_param("precision_mode", 0.0) + 0.5), 0, 2));
			def_sel.archived_entry_id = user_settings_.preferred_shader_archive_by_precision[std::min<size_t>(def_sel.precision_mode, 2U)];
			prog->set_default_shader_selection(def_sel);
		}
		report_startup(Startup::StartupStage::RenderBackend, 0.0f, "Starting render backend", "Creating the ray-tracing viewport and GPU compute pipeline...");
		viewport_window_ = std::make_unique<ViewportPrimaryWindow>(orchestrator_, camera_controller_, user_settings_.hud_layout, user_settings_.schematic_view, user_settings_.spatial_reference);
		user_settings_.shader_optimization_level = static_cast<uint32_t>(viewport_window_->pipeline_ref().active_optimization_level());
		report_startup(
			Startup::StartupStage::RenderBackend, 1.0f, "Starting render backend",
			viewport_window_->pipeline_ref().gpu_compute_available() ? std::string("Vulkan compute offload ready") : std::string("Vulkan compute unavailable, CPU SIMD renderer active")
		);
		Core::Diagnostics::set_environment("render.gpu.compute.available", viewport_window_->pipeline_ref().gpu_compute_available() ? "yes" : "no");
		Core::Diagnostics::set_environment("render.precision", (viewport_window_->pipeline_ref().config().precision == Render::PrecisionMode::NativeFloat64) ? "native float64" : "double-single emulation");
		Core::Diagnostics::record_milestone("render backend ready");
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		{
			Render::GeodesicComputePipeline* cluster_pipeline = &viewport_window_->pipeline_ref();
			cluster_master_ = std::make_unique<Distributed::ClusterMasterService>(
				[cluster_pipeline](Distributed::ClusterOrchestrator& orchestrator) { cluster_pipeline->bind_cluster(orchestrator); },
				[cluster_pipeline]() { cluster_pipeline->unbind_cluster(); }
			);
			if (!cluster_master_->start()) {
				Core::log_warning("The cluster master service could not start: " + cluster_master_->last_error());
			}
			cluster_pipeline->cluster_extension().set_interactive_routing(user_settings_.cluster_route_interactive_viewport);
			cluster_pipeline->cluster_extension().set_offline_routing(user_settings_.cluster_route_capture_studio);
			cluster_pipeline->cluster_extension().set_nbody_routing(user_settings_.cluster_route_nbody_interactions);
			cluster_pipeline->cluster_extension().set_monte_carlo_routing(user_settings_.cluster_route_monte_carlo_ensembles);
			cluster_pipeline->cluster_extension().set_exact_metrics_routing(user_settings_.cluster_route_exact_spacetime_metrics);
			Core::Diagnostics::set_environment("cluster.master.operational", cluster_master_->is_operational() ? "yes" : "no");
			control_panel_window_.attach_cluster_controls(
				[this]() { reload_cluster_configuration(); },
				[this]() { return cluster_master_ ? cluster_master_->status() : Distributed::ClusterStatus{}; },
				[this](uint32_t node_id) { return cluster_master_ ? cluster_master_->ping_node(node_id) : false; }
			);
			orchestrator_.nbody_system().set_acceleration_evaluator([this](
				std::span<const Dynamics::PostNewtonianBody> bodies,
				const Dynamics::PNOrderConfig& config,
				std::span<Dynamics::PostNewtonianAccelerations> out_accelerations
			) -> bool {
				if (!viewport_window_) {
					return false;
				}
				const size_t count = bodies.size();
				if (count < 2U || out_accelerations.size() < count) {
					return false;
				}
				if (count < 64U && !viewport_window_->pipeline_ref().cluster_extension().is_cluster_active()) {
					return false;
				}
				const bool has_higher_pn = config.enable_2pn
					|| config.enable_2_5pn
					|| config.enable_spin_orbit
					|| config.enable_spin_spin
					|| config.enable_spherical_harmonics;
				if (has_higher_pn) {
					return false;
				}
				for (size_t i = 0; i < count; ++i) {
					if (bodies[i].quadrupole_moment != 0.0 || bodies[i].j2 != 0.0 || bodies[i].j3 != 0.0 || bodies[i].j4 != 0.0) {
						return false;
					}
				}
				std::vector<Distributed::NBodyBodyState> states(count);
				for (size_t i = 0; i < count; ++i) {
					states[i].position[0] = bodies[i].position[0];
					states[i].position[1] = bodies[i].position[1];
					states[i].position[2] = bodies[i].position[2];
					states[i].velocity[0] = bodies[i].velocity[0];
					states[i].velocity[1] = bodies[i].velocity[1];
					states[i].velocity[2] = bodies[i].velocity[2];
					states[i].mass = bodies[i].mass;
					states[i].acceleration[0] = bodies[i].acceleration[0];
					states[i].acceleration[1] = bodies[i].acceleration[1];
					states[i].acceleration[2] = bodies[i].acceleration[2];
					states[i].potential = 0.0;
				}
				Distributed::NBodyEvaluationOptions options{};
				options.gravitational_constant = config.gravitational_constant;
				options.speed_of_light = config.speed_of_light;
				options.post_newtonian = false;
				options.rows_per_unit = 256U;

				std::vector<Distributed::NBodyRowResult> newton_results(count);
				if (!viewport_window_->pipeline_ref().cluster_extension().evaluate_nbody_accelerations(states, options, newton_results)) {
					return false;
				}
				if (!config.enable_1pn) {
					for (size_t i = 0; i < count; ++i) {
						out_accelerations[i] = Dynamics::PostNewtonianAccelerations{};
						out_accelerations[i].a_newton = {newton_results[i].acceleration[0], newton_results[i].acceleration[1], newton_results[i].acceleration[2]};
						out_accelerations[i].a_total = out_accelerations[i].a_newton;
					}
					return true;
				}
				for (size_t i = 0; i < count; ++i) {
					states[i].acceleration[0] = newton_results[i].acceleration[0];
					states[i].acceleration[1] = newton_results[i].acceleration[1];
					states[i].acceleration[2] = newton_results[i].acceleration[2];
					states[i].potential = newton_results[i].potential;
				}
				options.post_newtonian = true;
				std::vector<Distributed::NBodyRowResult> pn_results(count);
				if (!viewport_window_->pipeline_ref().cluster_extension().evaluate_nbody_accelerations(states, options, pn_results)) {
					return false;
				}
				for (size_t i = 0; i < count; ++i) {
					out_accelerations[i] = Dynamics::PostNewtonianAccelerations{};
					out_accelerations[i].a_newton = {newton_results[i].acceleration[0], newton_results[i].acceleration[1], newton_results[i].acceleration[2]};
					out_accelerations[i].a_total = {pn_results[i].acceleration[0], pn_results[i].acceleration[1], pn_results[i].acceleration[2]};
					out_accelerations[i].a_1pn = {
						out_accelerations[i].a_total[0] - out_accelerations[i].a_newton[0],
						out_accelerations[i].a_total[1] - out_accelerations[i].a_newton[1],
						out_accelerations[i].a_total[2] - out_accelerations[i].a_newton[2]
					};
				}
				return true;
			});
		}
#endif
		report_startup(Startup::StartupStage::Interface, 0.05f, "Building interface", "Initializing cluster compute bridge and N-body evaluator...");
		report_startup(Startup::StartupStage::Interface, 0.15f, "Building interface", "Creating the capture studio and video encoder...");
		capture_studio_window_ = std::make_unique<CaptureStudioWindow>(orchestrator_, *viewport_window_, user_settings_);
		viewport_window_->set_fullscreen_toggle_callback([this]() { multi_window_mode_ = !multi_window_mode_; });
		viewport_window_->set_open_screenshot_settings_callback([this]() { toggle_capture_studio(); });
		viewport_window_->set_auxiliary_body_provider([this](std::vector<Render::GpuBodyData>& bodies, const std::array<double, 3>& viewer) {
			if (secondary_viewport_manager_) {
				secondary_viewport_manager_->append_beacon_bodies(bodies, viewer);
			}
		});
		report_startup(Startup::StartupStage::Interface, 0.30f, "Building interface", "Creating the scenario manager and preset library...");
		scenario_window_ = std::make_unique<ScenarioSelectorWindow>(orchestrator_, user_settings_, &camera_controller_);
		auto persist_settings = [this]() {
			export_runtime_settings();
			user_settings_.save();
		};
		scenario_window_->set_settings_persist_callback(persist_settings);
		viewport_window_->set_settings_persist_callback(persist_settings);
		performance_window_.set_settings_persist_callback(persist_settings);
		performance_analysis_window_.set_settings_persist_callback(persist_settings);
		performance_window_.attach_render_pipeline(viewport_window_->pipeline_ref());
		performance_window_.attach_performance_analysis_window(performance_analysis_window_.open_state());
		performance_window_.attach_reload_performance_flag(user_settings_.reload_performance_on_next_session);
		control_panel_window_.attach_render_pipeline(viewport_window_->pipeline_ref());
		performance_analysis_window_.attach_render_pipeline(viewport_window_->pipeline_ref());
		spectrograph_window_.attach_ray_probe(&viewport_window_->ray_probe_result());
		spectrograph_window_.set_intensity_provider([this](Interferometry::IntensityImage& image, uint32_t size) {
			return viewport_window_ != nullptr && viewport_window_->capture_intensity_image(image, size);
		});
		last_frame_time_ = std::chrono::steady_clock::now();

		report_startup(Startup::StartupStage::Interface, 0.45f, "Building interface", "Restoring window layout and panel visibility...");
		telemetry_window_.open_state() = user_settings_.window_telemetry_open;
		spectrograph_window_.open_state() = user_settings_.window_spectrograph_open;
		diagnostics_window_.open_state() = user_settings_.window_diagnostics_open;
		performance_analysis_window_.open_state() = user_settings_.window_performance_analysis_open;
		control_panel_window_.open_state() = user_settings_.window_control_panel_open;
		performance_window_.open_state() = user_settings_.window_performance_open;
		scenario_window_->open_state() = user_settings_.window_scenario_open;
		body_manager_window_.open_state() = user_settings_.window_body_manager_open;
		hud_manager_window_.open_state() = user_settings_.window_hud_manager_open;
		keybind_window_.open_state() = user_settings_.window_keybind_settings_open;
		constants_window_.open_state() = user_settings_.window_constants_open;
		capture_studio_window_->open_state() = user_settings_.window_capture_studio_open;
		log_console_window_.open_state() = user_settings_.window_log_console_open;
		log_console_window_.attach_system_console_flag(user_settings_.show_system_console);

		last_active_window_ = user_settings_.last_active_window;
		if (last_active_window_.empty()) {
			last_active_window_ = "Master Simulation Controls";
		}
		focus_restore_frames_ = 5;

		if (last_active_window_ == "Scenario Manager & Presets" && scenario_window_) scenario_window_->open_state() = true;
		else if (last_active_window_ == "Master Simulation Controls") control_panel_window_.open_state() = true;
		else if (last_active_window_ == "Performance & Engine Optimization") performance_window_.open_state() = true;
		else if (last_active_window_ == "Celestial Body & N-Body Manager") body_manager_window_.open_state() = true;
		else if (last_active_window_ == "Curvature Diagnostics & Tensor Inspector") diagnostics_window_.open_state() = true;
		else if (last_active_window_ == "Telemetry & Invariants") telemetry_window_.open_state() = true;
		else if (last_active_window_ == "Radiative Transfer & Spectrograph Monitor") spectrograph_window_.open_state() = true;
		else if (last_active_window_ == "Performance Analysis & Profiling") performance_analysis_window_.open_state() = true;
		else if (last_active_window_ == "HUD Manager") hud_manager_window_.open_state() = true;
		else if (last_active_window_ == "Keybind Settings") keybind_window_.open_state() = true;
		else if (last_active_window_ == "Physical Constants Engine") constants_window_.open_state() = true;
		else if (last_active_window_ == "Capture Studio" && capture_studio_window_) capture_studio_window_->open_state() = true;
		else if (last_active_window_ == "Engine Log Console") log_console_window_.open_state() = true;

		report_startup(Startup::StartupStage::Interface, 0.6f, "Building interface", "Applying unit system and coordinate preferences...");
		orchestrator_.unit_preferences() = user_settings_.unit_preferences;
		orchestrator_.coordinate_preferences() = user_settings_.coordinate_preferences;
		orchestrator_.auto_tuner().weights() = user_settings_.auto_tuner_weights;
		if (!user_settings_.auto_tuner_preset_history.empty()) {
			orchestrator_.auto_tuner().set_saved_presets(user_settings_.auto_tuner_preset_history, user_settings_.auto_tuner_active_preset_index);
		} else if (user_settings_.auto_tuner_has_preset) {
			orchestrator_.auto_tuner().set_saved_preset(
				user_settings_.auto_tuner_preset,
				user_settings_.auto_tuner_preset_score,
				user_settings_.auto_tuner_preset_summary,
				user_settings_.auto_tuner_preset_timestamp
			);
		}
		if (orchestrator_.auto_tuner().has_saved_preset() && user_settings_.default_performance_preset == Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET) {
			orchestrator_.apply_performance_preset(Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET);
		}
		orchestrator_.parameters().use_gpu_compute = user_settings_.default_use_gpu_compute;
		if (user_settings_.reload_performance_on_next_session && !IO::UserSettings::previous_session_crashed()) {
			orchestrator_.apply_performance_profile(user_settings_.session_performance_profile);
			orchestrator_.parameters().performance_preset = Orchestrator::SimulationOrchestrator<1024>::CUSTOM_PERFORMANCE_PRESET;
		}
		{
			auto& p = orchestrator_.parameters();
			p.async_pbo_streaming_enabled = user_settings_.async_pbo_streaming_enabled;
			if (p.async_pbo_streaming_enabled) {
				p.visual_overlays_flags |= Render::RenderFlags::ASYNC_PBO_STREAMING;
			} else {
				p.visual_overlays_flags &= ~Render::RenderFlags::ASYNC_PBO_STREAMING;
			}
			p.async_pbo_ring_depth = std::clamp(user_settings_.async_pbo_ring_depth, 2U, 3U);
			p.gpu_band_pipeline_depth = std::clamp(user_settings_.gpu_band_pipeline_depth, 1U, 3U);
			p.multi_gpu_enabled = user_settings_.multi_gpu_enabled;
			p.multi_gpu_load_balance_smoothing = std::clamp(user_settings_.multi_gpu_load_balance_smoothing, 0.0, 0.95);
			p.reconstruction_mode = std::min(user_settings_.reconstruction_mode, 2U);
			if (p.reconstruction_mode != 0U) {
				p.interlace_rendering_enabled = false;
			}
			p.discontinuity_blend_threshold = std::clamp(user_settings_.discontinuity_blend_threshold, 0.01, 2.0);
			p.spectral_lut_enabled = user_settings_.spectral_lut_enabled;
			p.spectral_lut_size = Render::AccretionDiskModel::sanitize_lut_size(user_settings_.spectral_lut_size);
			p.prepass_distance_threshold_rh = std::clamp(user_settings_.prepass_distance_threshold_rh, 20.0, 2000.0);
			p.prepass_impact_margin_rh = std::clamp(user_settings_.prepass_impact_margin_rh, 20.0, 2000.0);
			p.async_ui_diagnostics = user_settings_.async_ui_diagnostics;
			p.diagnostics_update_rate_hz = std::clamp(user_settings_.diagnostics_update_rate_hz, 0.0, 60.0);
			p.body_bvh_enabled = user_settings_.body_bvh_enabled;
			p.body_bvh_min_bodies = std::clamp(user_settings_.body_bvh_min_bodies, 2U, 64U);
			p.cpu_analytic_christoffel = user_settings_.cpu_analytic_christoffel;
			p.gpu_post_processing_enabled = user_settings_.gpu_post_processing_enabled;
			p.sky_cache_enabled = user_settings_.sky_cache_enabled;
			p.sky_cache_resolution = std::min(user_settings_.sky_cache_resolution, 3U);
			p.rolling_average_frame_count = std::clamp(user_settings_.rolling_average_frame_count, 2U, 120U);
			p.shader_optimization_level = std::min(user_settings_.shader_optimization_level, 2U);
			p.shader_max_archived_per_precision = std::clamp(user_settings_.shader_max_archived_per_precision, 1U, 20U);
			orchestrator_.set_physical_param(Orchestrator::ParameterType::CpuFallbackDuringGpuCompile, user_settings_.cpu_fallback_during_gpu_compile ? 1.0 : 0.0);
			if (viewport_window_) {
				viewport_window_->pipeline_ref().set_multi_gpu_enabled(p.multi_gpu_enabled);
				viewport_window_->pipeline_ref().set_multi_gpu_load_balance_smoothing(p.multi_gpu_load_balance_smoothing);
				viewport_window_->pipeline_ref().set_reconstruction_config(p.reconstruction_mode, p.discontinuity_blend_threshold);
				viewport_window_->pipeline_ref().set_cpu_fallback_during_compile(p.cpu_fallback_during_gpu_compile);
				const auto opt = static_cast<Render::ShaderOptimizationLevel>(p.shader_optimization_level);
				const auto active_prec = viewport_window_->pipeline_ref().config().precision;
				const auto& arch_pref = user_settings_.preferred_shader_archive_by_precision[static_cast<size_t>(active_prec)];
				std::optional<std::string> arch_opt = arch_pref.empty() ? std::nullopt : std::optional<std::string>(arch_pref);
				viewport_window_->pipeline_ref().switch_shader_pipeline(active_prec, opt, arch_opt);
			}
		}

		report_startup(
			Startup::StartupStage::Interface, 0.7f, "Configuring physics",
			std::string("Configuring the physical constants engine (") + (user_settings_.constants_preset == 0U ? "SI" : (user_settings_.constants_preset == 1U ? "Planck" : "Custom")) + " preset)..."
		);
		orchestrator_.constants_engine().apply_preset_by_index(user_settings_.constants_preset);
		if (user_settings_.constants_preset == 2) {
			orchestrator_.constants_engine().set_speed_of_light(user_settings_.constants_c);
			orchestrator_.constants_engine().set_gravitational_constant(user_settings_.constants_g);
			orchestrator_.constants_engine().set_planck_constant(user_settings_.constants_h);
			orchestrator_.constants_engine().set_boltzmann_constant(user_settings_.constants_kb);
			orchestrator_.constants_engine().set_avogadro_constant(user_settings_.constants_na);
			orchestrator_.constants_engine().set_coulomb_constant(user_settings_.constants_ke);
			orchestrator_.constants_engine().set_luminous_efficacy(user_settings_.constants_kcd);
		}

		Core::Diagnostics::set_environment("constants.preset", (user_settings_.constants_preset == 0U) ? "SI" : ((user_settings_.constants_preset == 1U) ? "Planck" : "Custom"));
		Core::Diagnostics::set_environment("constants.c", std::to_string(orchestrator_.constants_engine().sim_speed_of_light()));
		Core::Diagnostics::set_environment("constants.g", std::to_string(orchestrator_.constants_engine().sim_gravitational_constant()));
		Core::Diagnostics::set_environment("units.length.scale.m", std::to_string(orchestrator_.constants_engine().length_scale()));
		report_startup(Startup::StartupStage::Interface, 0.8f, "Configuring physics", "Applying camera, keybind and HUD configuration...");
		camera_controller_.config() = user_settings_.camera_controls;
		keybind_window_.attach_hud_layout(user_settings_.hud_layout);
		hud_manager_window_.attach_context(orchestrator_, camera_controller_.config().keybinds, camera_controller_.config().gamepad);
		report_startup(Startup::StartupStage::Interface, 0.9f, "Configuring physics", "Configuring electromagnetic, collision, thermodynamic and fragmentation models...");

		{
			auto& ic = orchestrator_.interaction_config();
			ic.electromagnetic.electricity_enabled = user_settings_.interaction_electricity_enabled;
			ic.electromagnetic.magnetism_enabled = user_settings_.interaction_magnetism_enabled;
			if (user_settings_.constants_preset == static_cast<uint32_t>(Core::ConstantsPreset::Custom)) {
				ic.electromagnetic.vacuum_permittivity = user_settings_.interaction_vacuum_permittivity;
				ic.electromagnetic.vacuum_permeability = user_settings_.interaction_vacuum_permeability;
			} else {
				ic.electromagnetic.vacuum_permittivity = orchestrator_.constants_engine().sim_vacuum_permittivity();
				ic.electromagnetic.vacuum_permeability = orchestrator_.constants_engine().sim_vacuum_permeability();
			}
			ic.collisions.enabled = user_settings_.interaction_collisions_enabled;
			ic.collisions.response_model = static_cast<Dynamics::CollisionResponseModel>(user_settings_.interaction_collision_response_model);
			ic.collisions.consider_rotation = user_settings_.interaction_collision_consider_rotation;
			ic.collisions.consider_friction = user_settings_.interaction_collision_consider_friction;
			ic.collisions.restitution_multiplier = user_settings_.interaction_collision_restitution_multiplier;
			ic.thermodynamics.enabled = user_settings_.interaction_thermodynamics_enabled;
			ic.thermodynamics.ambient_temperature_kelvin = user_settings_.interaction_ambient_temperature;
			ic.thermodynamics.radiative_coupling_scale = user_settings_.interaction_radiative_coupling_scale;
			ic.fragmentation.enabled = user_settings_.interaction_fragmentation_enabled;
			ic.fragmentation.minimum_fragment_mass = user_settings_.interaction_minimum_fragment_mass;
			ic.fragmentation.max_fragments_per_event = user_settings_.interaction_fragmentation_max_fragments;
			ic.fragmentation.collision_energy_to_integrity_loss = user_settings_.interaction_collision_energy_to_integrity_loss;
			ic.annihilation.enabled = user_settings_.interaction_annihilation_enabled;
			ic.annihilation.contact_distance_scale = user_settings_.interaction_annihilation_contact_scale;
			ic.annihilation.require_opposite_charge = user_settings_.interaction_annihilation_require_opposite_charge;
			ic.collisions.contact_stiffness_scale = user_settings_.interaction_collision_stiffness_scale;
			ic.collisions.position_correction_factor = user_settings_.interaction_collision_position_correction_factor;
			ic.fragmentation.enable_tidal_stress = user_settings_.interaction_fragmentation_tidal_stress_enabled;
			ic.fragmentation.tidal_stress_to_integrity_loss = user_settings_.interaction_fragmentation_tidal_stress_to_integrity_loss;
		}
		multi_window_mode_ = user_settings_.multi_window_mode;
		orchestrator_.parameters().viewport_display = user_settings_.viewport_display;
		orchestrator_.parameters().viewport_display.sanitize();
		orchestrator_.parameters().sky = user_settings_.sky;
		orchestrator_.parameters().sky.enabled = user_settings_.sky_rendering_enabled;
		orchestrator_.parameters().sky.seed_locked = user_settings_.sky_seed_locked;
		orchestrator_.parameters().sky_background_source = user_settings_.sky_background_source;
		orchestrator_.parameters().sky_panorama_id = user_settings_.sky_panorama_id;
		orchestrator_.parameters().sky_panorama_quality = user_settings_.sky_panorama_quality;
		if (!user_settings_.sky_seed_locked) {
			const uint32_t random_seed = static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count() & 0xFFFFFFFFU);
			orchestrator_.parameters().sky.seed = random_seed;
			orchestrator_.parameters().sky_procedural_seed = random_seed;
		} else {
			orchestrator_.parameters().sky_procedural_seed = orchestrator_.parameters().sky.seed;
		}
		orchestrator_.parameters().sync_sky_fields();
		static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_camera_mode(user_settings_.default_camera_mode)));

		report_startup(Startup::StartupStage::Content, 0.0f, "Loading content", "Resolving the startup scenario or saved session...");
		std::error_code session_file_ec;
		const std::filesystem::path session_state_file = IO::UserSettings::settings_file_path().parent_path() / "session_state.yaml";
		session_state_loaded_from_disk_ = (user_settings_.load_policy == IO::SettingsLoadPolicy::RestorePreviousSession)
			&& std::filesystem::exists(session_state_file, session_file_ec);
		if (session_state_loaded_from_disk_) {
			orchestrator_.queue_post_command_action([path = session_state_file.generic_string()](Orchestrator::SimulationOrchestrator<1024>& orchestrator) {
				Orchestrator::CommandResult res{};
				orchestrator.load_scenario_file(path.c_str(), res, true);
				if (res.success) {
					Core::Diagnostics::record_milestone("session state file loaded: " + path);
				} else {
					Core::log_warning(std::string("Failed to restore saved session file: ") + res.message);
				}
			});
		} else {
			queue_startup_scenario();
		}
		report_startup(Startup::StartupStage::Content, 0.3f, "Loading content", "Queueing session state restoration...");
		queue_session_restore();

		if (secondary_viewport_manager_) {
			secondary_viewport_manager_->restore_manager_state(user_settings_.session_values);
			size_t saved_slot = 0;
			for (const auto& saved : user_settings_.secondary_views) {
				const size_t slot_index = saved_slot++;
				if (!saved.active) continue;
				report_startup(Startup::StartupStage::Content, 0.4f, "Loading content", "Restoring secondary observer viewport '" + saved.name + "'...");
				auto& view = secondary_viewport_manager_->add_view_with_state(saved.name, saved.open);
				view.apply_saved_state(saved.radius, saved.theta, saved.phi, saved.fov_deg, saved.exposure, saved.tonemapping_mode, saved.projection_mode, saved.max_steps, saved.resolution_scale, saved.follow_primary, saved.follow_offset_theta, saved.follow_offset_phi);
				view.restore_extended_state(user_settings_.session_values, secondary_view_state_prefix(slot_index));
			}
		}

		current_layout_ = static_cast<UiLayoutPreset>(std::min(user_settings_.last_window_layout, static_cast<uint32_t>(UiLayoutPreset::DeepAnalysis)));
		std::error_code ini_ec;
		const bool ini_exists = std::filesystem::exists(imgui_ini_path_, ini_ec);
		if (!ini_exists || user_settings_.window_chrome.geometries.empty()) {
			pending_layout_reset_ = true;
			user_settings_.window_chrome.geometries.clear();
		}
		report_startup(Startup::StartupStage::Content, 0.6f, "Loading content", "Applying the startup scenario and restoring the session state...");
		await_startup_content();
		last_saved_session_state_version_ = orchestrator_.state_version();
		report_startup(Startup::StartupStage::Content, 0.85f, "Loading content", "Verifying N-body accelerations and camera basis...");
		Core::log_info(
			"Startup content synchronized (scenario='" + orchestrator_.active_scenario_name()
			+ "', metric='" + orchestrator_.active_metric_name()
			+ "', bodies=" + std::to_string(orchestrator_.nbody_system().body_count()) + ")"
		);
		report_startup(Startup::StartupStage::Content, 1.0f, "Loading content", "Simulation state synchronized");
	}

	void add_secondary_view(const std::string& name) {
		if (secondary_viewport_manager_) {
			secondary_viewport_manager_->add_view(name);
		}
	}

	void trigger_screenshot_capture(std::string_view pattern_override = {}) noexcept {
		if (!capture_studio_window_) {
			return;
		}
		try {
			capture_studio_window_->capture_screenshot_now(pattern_override);
		} catch (const std::exception& ex) {
			Core::log_error(std::string("Quick screenshot failed: ") + ex.what());
		} catch (...) {
			Core::log_error("Quick screenshot failed with an unknown error.");
		}
	}

	void reload_cluster_configuration() noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		if (!cluster_master_) {
			return;
		}
		cluster_master_->restart_async();
		if (viewport_window_) {
			Distributed::ClusterConfiguration cfg{};
			if (cfg.load_from_file(Distributed::ClusterMasterService::configuration_path().string())) {
				auto& ext = viewport_window_->pipeline_ref().cluster_extension();
				ext.set_interactive_routing(cfg.task_routing.route_interactive_viewport);
				ext.set_offline_routing(cfg.task_routing.route_capture_studio);
				ext.set_nbody_routing(cfg.task_routing.route_nbody_interactions);
				ext.set_monte_carlo_routing(cfg.task_routing.route_monte_carlo_ensembles);
				ext.set_exact_metrics_routing(cfg.task_routing.route_exact_spacetime_metrics);
				viewport_window_->request_rerender();
			}
		}
#endif
	}

	void toggle_capture_studio() noexcept {
		if (capture_studio_window_) {
			capture_studio_window_->open_state() = !capture_studio_window_->open_state();
		}
	}

	void trigger_sequence_start() noexcept {
		if (!capture_studio_window_) {
			return;
		}
		try {
			capture_studio_window_->start_sequence();
		} catch (const std::exception& ex) {
			Core::log_error(std::string("Sequence start failed: ") + ex.what());
		} catch (...) {
			Core::log_error("Sequence start failed with an unknown error.");
		}
	}

	void open_capture_studio() noexcept {
		if (capture_studio_window_) {
			capture_studio_window_->open_state() = true;
		}
	}

	void export_runtime_settings() noexcept {
		if (capture_studio_window_) {
			capture_studio_window_->save_settings();
		}
		user_settings_.camera_controls = camera_controller_.config();
		user_settings_.sky = orchestrator_.parameters().sky;
		user_settings_.sky_rendering_enabled = orchestrator_.parameters().sky.enabled;
		user_settings_.sky_seed_locked = orchestrator_.parameters().sky.seed_locked;
		user_settings_.sky_background_source = orchestrator_.parameters().sky_background_source;
		user_settings_.sky_panorama_id = orchestrator_.parameters().sky_panorama_id;
		user_settings_.sky_panorama_quality = orchestrator_.parameters().sky_panorama_quality;
		user_settings_.unit_preferences = orchestrator_.unit_preferences();
		user_settings_.coordinate_preferences = orchestrator_.coordinate_preferences();
		user_settings_.viewport_display = orchestrator_.parameters().viewport_display;
		user_settings_.multi_window_mode = multi_window_mode_;
		user_settings_.last_window_layout = static_cast<uint32_t>(current_layout_);
		user_settings_.default_camera_mode = orchestrator_.parameters().camera_mode;
		user_settings_.default_performance_preset = orchestrator_.parameters().performance_preset;
		user_settings_.auto_tuner_weights = orchestrator_.auto_tuner().weights();
		user_settings_.auto_tuner_preset_history = orchestrator_.auto_tuner().saved_presets();
		user_settings_.auto_tuner_active_preset_index = orchestrator_.auto_tuner().active_preset_index();
		user_settings_.auto_tuner_has_preset = orchestrator_.auto_tuner().has_saved_preset();
		if (user_settings_.auto_tuner_has_preset) {
			user_settings_.auto_tuner_preset = orchestrator_.auto_tuner().saved_preset();
			user_settings_.auto_tuner_preset_score = orchestrator_.auto_tuner().saved_preset_score();
			user_settings_.auto_tuner_preset_summary = orchestrator_.auto_tuner().saved_preset_summary();
			user_settings_.auto_tuner_preset_timestamp = orchestrator_.auto_tuner().saved_preset_timestamp();
		} else {
			user_settings_.auto_tuner_preset = Orchestrator::PerformanceProfileSettings{};
			user_settings_.auto_tuner_preset_score = 0.0;
			user_settings_.auto_tuner_preset_summary.clear();
			user_settings_.auto_tuner_preset_timestamp.clear();
		}
		if (!last_active_window_.empty()) {
			user_settings_.last_active_window = last_active_window_;
		}
		user_settings_.session_performance_profile = orchestrator_.capture_performance_profile();
		{
			const auto& p = orchestrator_.parameters();
			if (viewport_window_ == nullptr || !viewport_window_->pipeline_ref().was_startup_gpu_skipped()) {
				user_settings_.default_use_gpu_compute = p.use_gpu_compute;
			}
			user_settings_.async_pbo_streaming_enabled = p.async_pbo_streaming_enabled;
			user_settings_.async_pbo_ring_depth = std::clamp(p.async_pbo_ring_depth, 2U, 3U);
			user_settings_.gpu_band_pipeline_depth = std::clamp(p.gpu_band_pipeline_depth, 1U, 3U);
			user_settings_.multi_gpu_enabled = p.multi_gpu_enabled;
			user_settings_.multi_gpu_load_balance_smoothing = std::clamp(p.multi_gpu_load_balance_smoothing, 0.0, 0.95);
			user_settings_.reconstruction_mode = std::min(p.reconstruction_mode, 2U);
			user_settings_.discontinuity_blend_threshold = std::clamp(p.discontinuity_blend_threshold, 0.01, 2.0);
			user_settings_.spectral_lut_enabled = p.spectral_lut_enabled;
			user_settings_.spectral_lut_size = Render::AccretionDiskModel::sanitize_lut_size(p.spectral_lut_size);
			user_settings_.prepass_distance_threshold_rh = std::clamp(p.prepass_distance_threshold_rh, 20.0, 2000.0);
			user_settings_.prepass_impact_margin_rh = std::clamp(p.prepass_impact_margin_rh, 20.0, 2000.0);
			user_settings_.async_ui_diagnostics = p.async_ui_diagnostics;
			user_settings_.diagnostics_update_rate_hz = std::clamp(p.diagnostics_update_rate_hz, 0.0, 60.0);
			user_settings_.body_bvh_enabled = p.body_bvh_enabled;
			user_settings_.body_bvh_min_bodies = std::clamp(p.body_bvh_min_bodies, 2U, 64U);
			user_settings_.cpu_analytic_christoffel = p.cpu_analytic_christoffel;
			user_settings_.gpu_post_processing_enabled = p.gpu_post_processing_enabled;
			user_settings_.cpu_fallback_during_gpu_compile = p.cpu_fallback_during_gpu_compile;
			user_settings_.sky_cache_enabled = p.sky_cache_enabled;
			user_settings_.sky_cache_resolution = std::min(p.sky_cache_resolution, 3U);
			user_settings_.rolling_average_frame_count = std::clamp(p.rolling_average_frame_count, 2U, 120U);
			user_settings_.shader_optimization_level = std::min(p.shader_optimization_level, 2U);
			user_settings_.shader_max_archived_per_precision = std::clamp(p.shader_max_archived_per_precision, 1U, 20U);
		}
		window_chrome_.capture_geometries();
		Orchestrator::SessionStateStore::capture(orchestrator_, user_settings_.session_values);
		if (user_settings_.load_policy == IO::SettingsLoadPolicy::RestorePreviousSession) {
			const uint64_t current_state_version = orchestrator_.state_version();
			if (current_state_version != last_saved_session_state_version_) {
				std::error_code ec;
				const std::filesystem::path session_path = IO::UserSettings::settings_file_path().parent_path() / "session_state.yaml";
				std::filesystem::create_directories(session_path.parent_path(), ec);
				Orchestrator::CommandResult save_res{};
				orchestrator_.save_scenario_file(session_path.generic_string().c_str(), save_res, "Unknown", "", "1.0.0", "", true, true, true, "./output", false);
				if (save_res.success) {
					last_saved_session_state_version_ = current_state_version;
				}
			}
		}
		user_settings_.window_control_panel_open = control_panel_window_.open_state();
		user_settings_.window_performance_open = performance_window_.open_state();
		user_settings_.window_scenario_open = scenario_window_ ? scenario_window_->open_state() : user_settings_.window_scenario_open;
		user_settings_.window_telemetry_open = telemetry_window_.open_state();
		user_settings_.window_spectrograph_open = spectrograph_window_.open_state();
		user_settings_.window_diagnostics_open = diagnostics_window_.open_state();
		user_settings_.window_body_manager_open = body_manager_window_.open_state();
		user_settings_.window_performance_analysis_open = performance_analysis_window_.open_state();
		user_settings_.window_hud_manager_open = hud_manager_window_.open_state();
		user_settings_.window_keybind_settings_open = keybind_window_.open_state();
		user_settings_.window_constants_open = constants_window_.open_state();
		user_settings_.window_capture_studio_open = capture_studio_window_ ? capture_studio_window_->open_state() : user_settings_.window_capture_studio_open;
		user_settings_.window_log_console_open = log_console_window_.open_state();
		user_settings_.constants_preset = static_cast<uint32_t>(orchestrator_.constants_engine().active_preset());
		user_settings_.constants_c = orchestrator_.constants_engine().sim_speed_of_light();
		user_settings_.constants_g = orchestrator_.constants_engine().sim_gravitational_constant();
		user_settings_.constants_h = orchestrator_.constants_engine().sim_planck_constant();
		user_settings_.constants_kb = orchestrator_.constants_engine().sim_boltzmann_constant();
		user_settings_.constants_na = orchestrator_.constants_engine().sim_avogadro_constant();
		user_settings_.constants_ke = orchestrator_.constants_engine().sim_coulomb_constant();
		user_settings_.constants_kcd = orchestrator_.constants_engine().sim_luminous_efficacy();

		{
			const auto& ic = orchestrator_.interaction_config();
			user_settings_.interaction_electricity_enabled = ic.electromagnetic.electricity_enabled;
			user_settings_.interaction_magnetism_enabled = ic.electromagnetic.magnetism_enabled;
			user_settings_.interaction_vacuum_permittivity = ic.electromagnetic.vacuum_permittivity;
			user_settings_.interaction_vacuum_permeability = ic.electromagnetic.vacuum_permeability;
			user_settings_.interaction_collisions_enabled = ic.collisions.enabled;
			user_settings_.interaction_collision_response_model = static_cast<uint32_t>(ic.collisions.response_model);
			user_settings_.interaction_collision_consider_rotation = ic.collisions.consider_rotation;
			user_settings_.interaction_collision_consider_friction = ic.collisions.consider_friction;
			user_settings_.interaction_collision_restitution_multiplier = ic.collisions.restitution_multiplier;
			user_settings_.interaction_thermodynamics_enabled = ic.thermodynamics.enabled;
			user_settings_.interaction_ambient_temperature = ic.thermodynamics.ambient_temperature_kelvin;
			user_settings_.interaction_radiative_coupling_scale = ic.thermodynamics.radiative_coupling_scale;
			user_settings_.interaction_fragmentation_enabled = ic.fragmentation.enabled;
			user_settings_.interaction_minimum_fragment_mass = ic.fragmentation.minimum_fragment_mass;
			user_settings_.interaction_fragmentation_max_fragments = ic.fragmentation.max_fragments_per_event;
			user_settings_.interaction_collision_energy_to_integrity_loss = ic.fragmentation.collision_energy_to_integrity_loss;
			user_settings_.interaction_annihilation_enabled = ic.annihilation.enabled;
			user_settings_.interaction_annihilation_contact_scale = ic.annihilation.contact_distance_scale;
			user_settings_.interaction_annihilation_require_opposite_charge = ic.annihilation.require_opposite_charge;
			user_settings_.interaction_collision_stiffness_scale = ic.collisions.contact_stiffness_scale;
			user_settings_.interaction_collision_position_correction_factor = ic.collisions.position_correction_factor;
			user_settings_.interaction_fragmentation_tidal_stress_enabled = ic.fragmentation.enable_tidal_stress;
			user_settings_.interaction_fragmentation_tidal_stress_to_integrity_loss = ic.fragmentation.tidal_stress_to_integrity_loss;
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		if (cluster_master_) {
			const auto status = cluster_master_->status();
			user_settings_.cluster_enabled = status.configured;
			if (viewport_window_) {
				const auto& ext = viewport_window_->pipeline_ref().cluster_extension();
				user_settings_.cluster_route_interactive_viewport = ext.interactive_routing_enabled();
				user_settings_.cluster_route_capture_studio = ext.offline_routing_enabled();
				user_settings_.cluster_route_nbody_interactions = ext.nbody_routing_enabled();
				user_settings_.cluster_route_monte_carlo_ensembles = ext.monte_carlo_routing_enabled();
				user_settings_.cluster_route_exact_spacetime_metrics = ext.exact_metrics_routing_enabled();
			}
		}
#endif
		}

		for (auto& slot : user_settings_.secondary_views) {
			slot = IO::SecondaryViewPersistedState{};
		}
		if (secondary_viewport_manager_) {
			secondary_viewport_manager_->store_manager_state(user_settings_.session_values);
			size_t slot_index = 0;
			for (auto& view_ptr : secondary_viewport_manager_->views()) {
				if (slot_index >= user_settings_.secondary_views.size()) break;
				auto& slot = user_settings_.secondary_views[slot_index++];
				slot.active = true;
				slot.open = view_ptr->open_state();
				slot.name = view_ptr->name();
				slot.radius = view_ptr->radius();
				slot.theta = view_ptr->theta();
				slot.phi = view_ptr->phi();
				slot.fov_deg = view_ptr->fov_deg();
				slot.exposure = view_ptr->exposure();
				slot.tonemapping_mode = view_ptr->tonemapping_mode();
				slot.projection_mode = view_ptr->projection_mode();
				slot.max_steps = view_ptr->max_steps();
				slot.resolution_scale = view_ptr->resolution_scale();
				slot.follow_primary = view_ptr->follow_primary_camera();
				slot.follow_offset_theta = view_ptr->follow_offset_theta();
				slot.follow_offset_phi = view_ptr->follow_offset_phi();
				view_ptr->store_extended_state(user_settings_.session_values, secondary_view_state_prefix(slot_index - 1));
			}
		}
	}

	void apply_multi_window_layout_preset(UiLayoutPreset preset) noexcept {
		current_layout_ = preset;
		Core::Diagnostics::record_milestone("window layout preset " + std::to_string(static_cast<uint32_t>(preset)) + " requested");
		pending_layout_reset_ = true;
	}

	void show_all_panels() noexcept {
		show_viewport_ = true;
		if (scenario_window_) scenario_window_->open_state() = true;
		control_panel_window_.open_state() = true;
		performance_window_.open_state() = true;
		body_manager_window_.open_state() = true;
		diagnostics_window_.open_state() = true;
		telemetry_window_.open_state() = true;
		spectrograph_window_.open_state() = true;
		performance_analysis_window_.open_state() = true;
		constants_window_.open_state() = true;
	}

	void render_frame() {
		const auto now = std::chrono::steady_clock::now();
		const double dt = std::chrono::duration<double>(now - last_frame_time_).count();
		last_frame_time_ = now;

		glfwPollEvents();
		process_gamepad_and_arrow_controls(dt);
		process_global_hotkeys();

		autosave_elapsed_seconds_ += dt;
		if (autosave_elapsed_seconds_ >= kAutosaveIntervalSeconds) {
			autosave_elapsed_seconds_ = 0.0;
			export_runtime_settings();
			user_settings_.save();
		}

		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();
		window_chrome_.begin_frame();

		render_main_menu_bar();

		if (!multi_window_mode_) {
			ImGuiID dockspace_id = ImGui::DockSpaceOverViewport(0U, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
			static_cast<void>(dockspace_id);
		}

		if (pending_layout_reset_) {
			const ImGuiViewport* main_vp = ImGui::GetMainViewport();
			if (main_vp->WorkSize.y > 200.0f) {
				dispatch_layout_reconfiguration();
				pending_layout_reset_ = false;
			}
		}

		show_viewport_ = true;
		if (viewport_window_) {
			try {
				synchronize_analysis_links();
				auto theme = window_chrome_.scope(WindowThemeId::Viewport);
				viewport_window_->render(main_window_, dt, multi_window_mode_);
			} catch (const std::exception& ex) {
				Core::log_error(std::string("Viewport render frame failed and was skipped: ") + ex.what());
			} catch (...) {
				Core::log_error("Viewport render frame failed with an unknown error and was skipped.");
			}
		}

		if (viewport_window_) {
			std::string requested_screenshot_pattern;
			if (orchestrator_.consume_screenshot_request(requested_screenshot_pattern)) {
				trigger_screenshot_capture(requested_screenshot_pattern);
			}
			const int seq_action = orchestrator_.consume_sequence_action();
			if (seq_action == 1) {
				trigger_sequence_start();
			} else if (seq_action == 2) {
				viewport_window_->capture_coordinator().stop_sequence();
			}
			viewport_window_->capture_coordinator().update(dt);
		}

		if (scenario_window_ && scenario_window_->open_state()) {
			auto theme = window_chrome_.scope(WindowThemeId::Scenarios);
			scenario_window_->render();
		}

		if (control_panel_window_.open_state()) {
			auto theme = window_chrome_.scope(WindowThemeId::Controls);
			control_panel_window_.render();
		}

		if (telemetry_window_.open_state()) {
			auto theme = window_chrome_.scope(WindowThemeId::Telemetry);
			telemetry_window_.render(orchestrator_);
		}

		if (spectrograph_window_.open_state()) {
			auto theme = window_chrome_.scope(WindowThemeId::Spectrograph);
			spectrograph_window_.render(orchestrator_);
		}

		if (performance_window_.open_state()) {
			auto theme = window_chrome_.scope(WindowThemeId::Performance);
			performance_window_.render();
		}

		if (performance_analysis_window_.open_state()) {
			auto theme = window_chrome_.scope(WindowThemeId::Analysis);
			performance_analysis_window_.render();
		}

		if (diagnostics_window_.open_state()) {
			auto theme = window_chrome_.scope(WindowThemeId::Diagnostics);
			diagnostics_window_.render();
		}

		if (body_manager_window_.open_state()) {
			auto theme = window_chrome_.scope(WindowThemeId::Bodies);
			body_manager_window_.render();
		}

		if (hud_manager_window_.open_state()) {
			hud_manager_window_.render();
		}

		if (keybind_window_.open_state()) {
			auto theme = window_chrome_.scope(WindowThemeId::Keybinds);
			keybind_window_.render(main_window_);
		}

		if (constants_window_.open_state()) {
			auto theme = window_chrome_.scope(WindowThemeId::Constants);
			constants_window_.render();
		}

		if (log_console_window_.open_state()) {
			auto theme = window_chrome_.scope(WindowThemeId::LogConsole);
			log_console_window_.render();
		}

		if (capture_studio_window_) {
			auto theme = window_chrome_.scope(WindowThemeId::CaptureStudio);
			capture_studio_window_->render();
		}

		if (window_skybox_editor_open_) {
			render_skybox_editor_window(window_skybox_editor_open_, orchestrator_, user_settings_);
		}

		if (secondary_viewport_manager_) {
			auto theme = window_chrome_.scope(WindowThemeId::SecondaryViews);
			secondary_viewport_manager_->render_all();
			secondary_viewport_manager_->render_management_panel(secondary_viewport_manager_panel_open_);
		}

		window_chrome_.process_context_requests();
		window_chrome_.render_popup();

		if (focus_restore_frames_ > 0) {
			for (const std::string& win_name : user_settings_.window_chrome.focus_order) {
				if (win_name != last_active_window_) {
					ImGui::SetWindowFocus(win_name.c_str());
				}
			}
			if (!last_active_window_.empty()) {
				ImGui::SetWindowFocus(last_active_window_.c_str());
			}
			--focus_restore_frames_;
		}

		ImGuiContext* active_ctx = ImGui::GetCurrentContext();
		if (active_ctx != nullptr && active_ctx->NavWindow != nullptr && active_ctx->NavWindow->Name != nullptr) {
			const std::string_view nav_win_name(active_ctx->NavWindow->Name);
			if (!nav_win_name.empty() && nav_win_name.rfind("##", 0) != 0 && nav_win_name != "##MainMenuBar") {
				last_active_window_ = std::string(nav_win_name);
				user_settings_.last_active_window = last_active_window_;
			}
		}

		ImGui::Render();

		int display_w = 0, display_h = 0;
		glfwGetFramebufferSize(main_window_, &display_w, &display_h);
		glViewport(0, 0, display_w, display_h);
		glClearColor(0.04f, 0.04f, 0.06f, 1.0f);
		glClear(static_cast<unsigned int>(GL_COLOR_BUFFER_BIT));

		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

		ImGuiIO& io = ImGui::GetIO();
		if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
			GLFWwindow* backup_current_context = glfwGetCurrentContext();
			ImGui::UpdatePlatformWindows();
			ImGui::RenderPlatformWindowsDefault();
			glfwMakeContextCurrent(backup_current_context);
		}

		glfwSwapBuffers(main_window_);
	}

	void reveal_window() noexcept {
		if (main_window_ == nullptr) {
			return;
		}
		glfwShowWindow(main_window_);
		glfwFocusWindow(main_window_);
		last_frame_time_ = std::chrono::steady_clock::now();
		autosave_elapsed_seconds_ = 0.0;
	}

	[[nodiscard]] bool should_close() const noexcept {
		return glfwWindowShouldClose(main_window_);
	}

	void shutdown() noexcept {
		Core::Diagnostics::record_milestone("interface shutdown started");
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		orchestrator_.nbody_system().clear_acceleration_evaluator();
		cluster_master_.reset();
#endif
		capture_studio_window_.reset();
		viewport_window_.reset();
		scenario_window_.reset();

		if (imgui_context_created_) {
			if (platform_backends_ready_) {
				ImGuiIO& io = ImGui::GetIO();
				if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
					ImGui::DestroyPlatformWindows();
				}
				ImGui_ImplOpenGL3_Shutdown();
				ImGui_ImplGlfw_Shutdown();
				platform_backends_ready_ = false;
			}
			ImPlot::DestroyContext();
			ImGui::DestroyContext();
			imgui_context_created_ = false;
		}
		if (main_window_) {
			glfwDestroyWindow(main_window_);
			main_window_ = nullptr;
		}
		if (glfw_initialized_) {
			glfwTerminate();
			glfw_initialized_ = false;
		}
	}

private:
	void configure_imgui_ini_path(ImGuiIO& io) {
		namespace fs = std::filesystem;
		const fs::path settings_directory = IO::UserSettings::settings_file_path().parent_path();
		const fs::path target = settings_directory / "imgui.ini";
		const fs::path legacy = fs::path("imgui.ini");
		std::error_code ec;
		fs::create_directories(settings_directory, ec);
		ec.clear();
		const bool target_exists = fs::exists(target, ec);
		ec.clear();
		const bool legacy_exists = fs::exists(legacy, ec);
		ec.clear();
		if (legacy_exists) {
			if (!target_exists) {
				fs::rename(legacy, target, ec);
				if (ec) {
					ec.clear();
					fs::copy_file(legacy, target, fs::copy_options::skip_existing, ec);
					if (!ec) {
						fs::remove(legacy, ec);
					}
				}
			} else {
				fs::remove(legacy, ec);
			}
		}
		imgui_ini_path_ = target.generic_string();
		io.IniFilename = imgui_ini_path_.c_str();
		Core::log_info("Interface layout file: " + imgui_ini_path_);
	}

	void publish_graphics_environment() noexcept {
		try {
			using Core::Diagnostics::append_format;
			using Core::Diagnostics::set_environment;
			const auto gl_text = [](GLenum name) -> std::string {
				const char* value = reinterpret_cast<const char*>(glGetString(name));
				return (value != nullptr) ? std::string(value) : std::string("unavailable");
			};
			const std::string vendor = gl_text(GL_VENDOR);
			const std::string renderer = gl_text(GL_RENDERER);
			const std::string version = gl_text(GL_VERSION);
			const std::string glsl = gl_text(static_cast<GLenum>(0x8B8C));
			GLint texture_size = 0;
			glGetIntegerv(GL_MAX_TEXTURE_SIZE, &texture_size);
			GLint viewport_dimensions[2]{0, 0};
			glGetIntegerv(GL_MAX_VIEWPORT_DIMS, viewport_dimensions);

			std::string text;
			append_format(text, "  OpenGL vendor        %s\n  OpenGL renderer      %s\n  OpenGL version       %s\n  GLSL version         %s\n", vendor.c_str(), renderer.c_str(), version.c_str(), glsl.c_str());
			append_format(text, "  OpenGL limits        max texture %d, max viewport %dx%d\n", static_cast<int>(texture_size), static_cast<int>(viewport_dimensions[0]), static_cast<int>(viewport_dimensions[1]));
			append_format(text, "  GLFW                 %s\n", glfwGetVersionString());
			append_format(text, "  Dear ImGui           %s (docking, multi-viewport)\n", IMGUI_VERSION);
			append_format(text, "  GL context request   %d.%d core profile %d, forward compatible %d\n", glfwGetWindowAttrib(main_window_, GLFW_CONTEXT_VERSION_MAJOR), glfwGetWindowAttrib(main_window_, GLFW_CONTEXT_VERSION_MINOR), glfwGetWindowAttrib(main_window_, GLFW_OPENGL_PROFILE), glfwGetWindowAttrib(main_window_, GLFW_OPENGL_FORWARD_COMPAT));

			int window_width = 0;
			int window_height = 0;
			int framebuffer_width = 0;
			int framebuffer_height = 0;
			float scale_x = 1.0f;
			float scale_y = 1.0f;
			glfwGetWindowSize(main_window_, &window_width, &window_height);
			glfwGetFramebufferSize(main_window_, &framebuffer_width, &framebuffer_height);
			glfwGetWindowContentScale(main_window_, &scale_x, &scale_y);
			append_format(text, "  Main window          %dx%d, framebuffer %dx%d, content scale %.2fx%.2f, maximized %d\n", window_width, window_height, framebuffer_width, framebuffer_height, static_cast<double>(scale_x), static_cast<double>(scale_y), glfwGetWindowAttrib(main_window_, GLFW_MAXIMIZED));

			int monitor_count = 0;
			GLFWmonitor** monitors = glfwGetMonitors(&monitor_count);
			GLFWmonitor* primary = glfwGetPrimaryMonitor();
			for (int index = 0; index < monitor_count; ++index) {
				GLFWmonitor* monitor = monitors[index];
				const char* name = glfwGetMonitorName(monitor);
				const GLFWvidmode* mode = glfwGetVideoMode(monitor);
				int physical_width = 0;
				int physical_height = 0;
				glfwGetMonitorPhysicalSize(monitor, &physical_width, &physical_height);
				float monitor_scale_x = 1.0f;
				float monitor_scale_y = 1.0f;
				glfwGetMonitorContentScale(monitor, &monitor_scale_x, &monitor_scale_y);
				int work_x = 0;
				int work_y = 0;
				int work_width = 0;
				int work_height = 0;
				glfwGetMonitorWorkarea(monitor, &work_x, &work_y, &work_width, &work_height);
				append_format(text, "  Monitor %d%s          %s: %dx%d @ %d Hz, %d-bit, %dx%d mm, scale %.2fx%.2f, work area %dx%d at (%d,%d)\n", index, (monitor == primary) ? " (primary)" : "", (name != nullptr) ? name : "unnamed", (mode != nullptr) ? mode->width : 0, (mode != nullptr) ? mode->height : 0, (mode != nullptr) ? mode->refreshRate : 0, (mode != nullptr) ? (mode->redBits + mode->greenBits + mode->blueBits) : 0, physical_width, physical_height, static_cast<double>(monitor_scale_x), static_cast<double>(monitor_scale_y), work_width, work_height, work_x, work_y);
			}
			Core::Diagnostics::publish_opengl_snapshot(text);

			set_environment("gl.vendor", vendor);
			set_environment("gl.renderer", renderer);
			set_environment("gl.version", version);
			set_environment("gl.glsl.version", glsl);
			set_environment("gl.max.texture.size", std::to_string(texture_size));
			set_environment("glfw.version", glfwGetVersionString());
			set_environment("display.monitor.count", std::to_string(monitor_count));
			set_environment("window.main.size", std::to_string(window_width) + "x" + std::to_string(window_height) + " (framebuffer " + std::to_string(framebuffer_width) + "x" + std::to_string(framebuffer_height) + ")");
			Core::Diagnostics::record_milestone("graphics context described: " + renderer);
		} catch (...) {
		}
	}

	void synchronize_analysis_links() noexcept {
		if (!viewport_window_) {
			return;
		}
		const auto& hud = user_settings_.hud_layout;
		const bool hud_needs_probe = hud.master_enabled
			&& (hud.element(HudElementId::RayProbeReadout).enabled || hud.element(HudElementId::RayProbeEmissionReadout).enabled || hud.element(HudElementId::RayProbeGeometryReadout).enabled);
		viewport_window_->configure_ray_probe(
			spectrograph_window_.open_state() || hud_needs_probe,
			spectrograph_window_.ray_probe_source(),
			spectrograph_window_.ray_probe_frozen()
		);
		viewport_window_->set_linked_readouts(spectrograph_window_.linked_readouts());
	}

	void report_startup(Startup::StartupRange range, float local_fraction, std::string_view stage, std::string_view detail) const {
		Startup::StartupProgress* progress = Startup::active_progress();
		if (progress == nullptr) {
			return;
		}
		progress->report(range, local_fraction, stage, detail);
		progress->throw_if_cancelled();
	}

	void await_startup_content() {
		Startup::StartupProgress* progress = Startup::active_progress();
		const auto settled = std::make_shared<std::atomic<bool>>(false);
		orchestrator_.queue_post_command_action([settled](Orchestrator::SimulationOrchestrator<1024>&) {
			settled->store(true, std::memory_order_release);
		});
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
		while (!settled->load(std::memory_order_acquire)) {
			if (progress != nullptr) {
				progress->throw_if_cancelled();
			}
			if (std::chrono::steady_clock::now() >= deadline) {
				Core::log_warning("The simulation thread did not confirm the startup content within the expected time.");
				return;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
		}
	}

	void queue_session_restore() {
		Core::Diagnostics::set_environment("session.restore.entries", std::to_string(user_settings_.session_values.size()));
		if (user_settings_.session_values.empty() && !session_state_loaded_from_disk_) {
			return;
		}
		const bool preserve_scenario_camera = !session_state_loaded_from_disk_ && user_settings_.load_scenario_on_startup;
		const auto saved_sky = user_settings_.sky;
		const auto saved_sky_enabled = user_settings_.sky_rendering_enabled;
		const auto saved_sky_seed_locked = user_settings_.sky_seed_locked;
		const auto saved_sky_bg_src = user_settings_.sky_background_source;
		const auto saved_sky_pano_id = user_settings_.sky_panorama_id;
		const auto saved_sky_pano_qual = user_settings_.sky_panorama_quality;
		const auto saved_const_preset = user_settings_.constants_preset;
		const auto saved_c = user_settings_.constants_c;
		const auto saved_g = user_settings_.constants_g;
		const auto saved_h = user_settings_.constants_h;
		const auto saved_kb = user_settings_.constants_kb;
		const auto saved_na = user_settings_.constants_na;
		const auto saved_ke = user_settings_.constants_ke;
		const auto saved_kcd = user_settings_.constants_kcd;
		const auto saved_ic = orchestrator_.interaction_config();
		const auto restored_session = session_state_loaded_from_disk_;

		orchestrator_.queue_post_command_action([values = user_settings_.session_values, preserve_scenario_camera, restored_session, saved_sky, saved_sky_enabled, saved_sky_seed_locked, saved_sky_bg_src, saved_sky_pano_id, saved_sky_pano_qual, saved_const_preset, saved_c, saved_g, saved_h, saved_kb, saved_na, saved_ke, saved_kcd, saved_ic](Orchestrator::SimulationOrchestrator<1024>& orchestrator) {
			const auto scenario_camera = orchestrator.camera();
			if (!values.empty()) {
				Orchestrator::SessionStateStore::apply(orchestrator, values);
			}
			if (preserve_scenario_camera) {
				orchestrator.camera() = scenario_camera;
			}
			if (restored_session) {
				orchestrator.parameters().sky = saved_sky;
				orchestrator.parameters().sky.enabled = saved_sky_enabled;
				orchestrator.parameters().sky.seed_locked = saved_sky_seed_locked;
				orchestrator.parameters().sky_background_source = saved_sky_bg_src;
				orchestrator.parameters().sky_panorama_id = saved_sky_pano_id;
				orchestrator.parameters().sky_panorama_quality = saved_sky_pano_qual;
				orchestrator.parameters().sync_sky_fields();

				orchestrator.constants_engine().apply_preset_by_index(saved_const_preset);
				if (saved_const_preset == 2) {
					orchestrator.constants_engine().set_speed_of_light(saved_c);
					orchestrator.constants_engine().set_gravitational_constant(saved_g);
					orchestrator.constants_engine().set_planck_constant(saved_h);
					orchestrator.constants_engine().set_boltzmann_constant(saved_kb);
					orchestrator.constants_engine().set_avogadro_constant(saved_na);
					orchestrator.constants_engine().set_coulomb_constant(saved_ke);
					orchestrator.constants_engine().set_luminous_efficacy(saved_kcd);
				}
				orchestrator.interaction_config() = saved_ic;
				orchestrator.notify_state_changed();
			}
			Core::Diagnostics::record_milestone("session state restored (" + std::to_string(values.size()) + " entries)");
		});
	}

	void queue_startup_scenario() {
		if (!user_settings_.load_scenario_on_startup) {
			return;
		}

		const auto startup = IO::ScenarioLocator::resolve_startup_scenario(user_settings_.default_scenario_path);
		if (!startup.has_value()) {
			Core::log_error("No valid startup scenario could be located; the simulation starts empty.");
			Core::Diagnostics::set_environment("scenario.requested", "none located");
			return;
		}

		if (startup->used_fallback) {
			const std::string configured = user_settings_.default_scenario_path.empty() ? std::string("(none)") : user_settings_.default_scenario_path;
			Core::log_warning("Startup scenario '" + configured + "' is unavailable or invalid; falling back to '" + startup->path + "'.");
			user_settings_.default_scenario_path = std::string(IO::ScenarioLocator::kBuiltInStartupScenario);
		}

		Core::Diagnostics::set_environment("scenario.requested", startup->path);
		Core::Diagnostics::set_environment("scenario.requested.fallback", startup->used_fallback ? "yes" : "no");
		Core::Diagnostics::record_milestone("startup scenario queued: " + startup->path + (startup->used_fallback ? " (fallback)" : ""));
		report_startup(Startup::StartupStage::Content, 0.2f, "Loading content", "Loading scenario " + startup->path + "...");
		static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_load_scenario(startup->path)));
	}

	[[nodiscard]] std::string key_hint(InputAction action) const noexcept {
		const auto& b = camera_controller_.config().keybinds.get(action);
		if (b.primary_key == GLFW_KEY_UNKNOWN && b.secondary_key == GLFW_KEY_UNKNOWN) {
			return "";
		}
		return format_key_binding(b);
	}

	void process_gamepad_and_arrow_controls(double dt) noexcept {
		auto& cfg = camera_controller_.config();
		const double cur_time = ImGui::GetTime();

		if (cfg.gamepad.enabled) {
			static GamepadState gp_state{};
			gp_state.update(cfg.gamepad.selected_joystick, cfg.gamepad.axes, cur_time);

			if (gp_state.connected) {
				const auto deltas = gp_state.calculate_motion(cfg.gamepad.axes, static_cast<float>(dt));
				const auto cam_snapshot = orchestrator_.camera();

				if (std::abs(deltas.look_yaw_deg) > 1e-4f || std::abs(deltas.look_pitch_deg) > 1e-4f || std::abs(deltas.roll_deg) > 1e-4f) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_camera_rotate(
						static_cast<double>(deltas.look_pitch_deg),
						static_cast<double>(deltas.look_yaw_deg),
						static_cast<double>(deltas.roll_deg)
					)));
				}

				if (std::abs(deltas.move_forward) > 1e-4f || std::abs(deltas.move_right) > 1e-4f || std::abs(deltas.move_up) > 1e-4f) {
					const auto basis = cam_snapshot.orientation_basis();
					const double speed = cam_snapshot.speed * (deltas.sprint ? cfg.free_fly.sprint_multiplier : (deltas.crawl ? cfg.free_fly.crawl_multiplier : 1.0)) * dt;
					const double dx = (basis.forward[0] * static_cast<double>(deltas.move_forward) + basis.right[0] * static_cast<double>(deltas.move_right) + basis.up[0] * static_cast<double>(deltas.move_up)) * speed;
					const double dy = (basis.forward[1] * static_cast<double>(deltas.move_forward) + basis.right[1] * static_cast<double>(deltas.move_right) + basis.up[1] * static_cast<double>(deltas.move_up)) * speed;
					const double dz = (basis.forward[2] * static_cast<double>(deltas.move_forward) + basis.right[2] * static_cast<double>(deltas.move_right) + basis.up[2] * static_cast<double>(deltas.move_up)) * speed;
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_camera_move(dx, dy, dz)));
				}

				for (size_t i = 0; i < cfg.gamepad.bindings.size(); ++i) {
					if (cfg.gamepad.bindings[i].empty()) continue;
					if (gp_state.evaluate_action(i, cfg.gamepad.bindings[i], cur_time)) {
						execute_action_from_input(static_cast<InputAction>(i));
					}
				}
			}
		}

		if (cfg.arrow_keys_mode != ArrowKeysMode::Movement && main_window_ != nullptr) {
			const bool up = (glfwGetKey(main_window_, GLFW_KEY_UP) == GLFW_PRESS);
			const bool down = (glfwGetKey(main_window_, GLFW_KEY_DOWN) == GLFW_PRESS);
			const bool left = (glfwGetKey(main_window_, GLFW_KEY_LEFT) == GLFW_PRESS);
			const bool right = (glfwGetKey(main_window_, GLFW_KEY_RIGHT) == GLFW_PRESS);

			if (up || down || left || right) {
				const double pitch_speed = cfg.free_fly.pitch_speed_deg_s * cfg.arrow_look_sensitivity * dt;
				const double yaw_speed = cfg.free_fly.yaw_speed_deg_s * cfg.arrow_look_sensitivity * dt;
				const double roll_speed = cfg.free_fly.roll_speed_deg_s * cfg.arrow_look_sensitivity * dt;

				double vert_input = (up ? 1.0 : 0.0) - (down ? 1.0 : 0.0);
				double horiz_input = (right ? 1.0 : 0.0) - (left ? 1.0 : 0.0);

				if (cfg.arrow_look_invert_pitch) vert_input = -vert_input;
				if (cfg.arrow_look_invert_yaw) horiz_input = -horiz_input;

				double dpitch = 0.0;
				double dyaw = 0.0;
				double droll = 0.0;
				switch (cfg.arrow_keys_mode) {
					case ArrowKeysMode::LookPitchYaw:
						dpitch = vert_input * pitch_speed;
						dyaw = horiz_input * yaw_speed;
						break;
					case ArrowKeysMode::LookPitchRoll:
						dpitch = vert_input * pitch_speed;
						droll = horiz_input * roll_speed;
						break;
					case ArrowKeysMode::LookRollYaw:
						droll = vert_input * roll_speed;
						dyaw = horiz_input * yaw_speed;
						break;
					case ArrowKeysMode::Movement:
					default:
						break;
				}
				if (dpitch != 0.0 || dyaw != 0.0 || droll != 0.0) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_camera_rotate(dpitch, dyaw, droll)));
				}
			}
		}
	}

	void execute_action_from_input(InputAction action) noexcept {
		switch (action) {
			case InputAction::TogglePausePlay:
				if (orchestrator_.scheduler().is_paused()) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_resume()));
				} else {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_pause()));
				}
				break;
			case InputAction::SingleStepTick:
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_step(1)));
				break;
			case InputAction::ResetClock:
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_reset()));
				break;
			case InputAction::ToggleControlPanel:
				control_panel_window_.open_state() = !control_panel_window_.open_state();
				break;
			case InputAction::CycleCameraMode: {
				const uint32_t max_modes = orchestrator_.has_walkable_bodies() ? Observer::kCameraNavigationModeCount : 4U;
				const uint32_t next = (orchestrator_.parameters().camera_mode + 1U) % max_modes;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_camera_mode(next)));
				break;
			}
			case InputAction::CaptureScreenshot:
				open_capture_studio();
				break;
			case InputAction::ToggleArrowKeysMode: {
				auto& cfg = camera_controller_.config();
				const uint32_t next = (static_cast<uint32_t>(cfg.arrow_keys_mode) + 1U) % 4U;
				cfg.arrow_keys_mode = static_cast<ArrowKeysMode>(next);
				break;
			}
			case InputAction::LookAtOrigin:
				camera_controller_.look_at_target(std::array<double, 3>{0.0, 0.0, 0.0});
				break;
			case InputAction::ResetRoll:
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_camera_rotate(0.0, 0.0, -orchestrator_.camera().roll)));
				break;
			case InputAction::SnapIsco:
				camera_controller_.snap_to_isco();
				break;
			case InputAction::ToggleHudManager:
				user_settings_.hud_layout.master_enabled = !user_settings_.hud_layout.master_enabled;
				break;
			case InputAction::FovIncrease: {
				const double next_fov = std::clamp(orchestrator_.parameters().camera_fov_deg + 2.5, 5.0, 175.0);
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_camera_set_fov(next_fov)));
				break;
			}
			case InputAction::FovDecrease: {
				const double next_fov = std::clamp(orchestrator_.parameters().camera_fov_deg - 2.5, 5.0, 175.0);
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_camera_set_fov(next_fov)));
				break;
			}
			default:
				break;
		}
	}

	void process_global_hotkeys() noexcept {
		ImGuiIO& io = ImGui::GetIO();
		if (io.WantCaptureKeyboard) return;

		const auto& keybinds = camera_controller_.config().keybinds;

		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleControlPanel, main_window_)) {
			control_panel_window_.open_state() = !control_panel_window_.open_state();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::LayoutMultiWindow, main_window_)) {
			apply_multi_window_layout_preset(UiLayoutPreset::MultiWindowDetached);
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::LayoutDocked, main_window_)) {
			apply_multi_window_layout_preset(UiLayoutPreset::DockedWorkspace);
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::LayoutViewportFocus, main_window_)) {
			apply_multi_window_layout_preset(UiLayoutPreset::ViewportFocused);
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::TogglePausePlay, main_window_)) {
			if (orchestrator_.scheduler().is_paused()) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_resume()));
			} else {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_pause()));
			}
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::SingleStepTick, main_window_)) {
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_step(1)));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ResetClock, main_window_)) {
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_reset()));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleBodyManager, main_window_)) {
			body_manager_window_.open_state() = !body_manager_window_.open_state();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::CycleCameraMode, main_window_)) {
			const uint32_t max_modes = orchestrator_.has_walkable_bodies() ? Observer::kCameraNavigationModeCount : 4U;
			const uint32_t next_mode = (orchestrator_.parameters().camera_mode + 1U) % max_modes;
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_camera_mode(next_mode)));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleTelemetryWindow, main_window_)) {
			telemetry_window_.open_state() = !telemetry_window_.open_state();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::TogglePerformanceWindow, main_window_)) {
			performance_window_.open_state() = !performance_window_.open_state();
			diagnostics_window_.open_state() = !diagnostics_window_.open_state();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::CaptureScreenshot, main_window_)) {
			open_capture_studio();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleHudManager, main_window_)) {
			user_settings_.hud_layout.master_enabled = !user_settings_.hud_layout.master_enabled;
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleKeybindSettings, main_window_)) {
			keybind_window_.open_state() = !keybind_window_.open_state();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleConstantsWindow, main_window_)) {
			constants_window_.open_state() = !constants_window_.open_state();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleArrowKeysMode, main_window_)) {
			auto& cfg = camera_controller_.config();
			const uint32_t next = (static_cast<uint32_t>(cfg.arrow_keys_mode) + 1U) % 4U;
			cfg.arrow_keys_mode = static_cast<ArrowKeysMode>(next);
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleCaptureStudio, main_window_)) {
			toggle_capture_studio();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleScenarioWindow, main_window_)) {
			if (scenario_window_) scenario_window_->open_state() = !scenario_window_->open_state();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleDiagnosticsWindow, main_window_)) {
			diagnostics_window_.open_state() = !diagnostics_window_.open_state();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleSpectrographWindow, main_window_)) {
			spectrograph_window_.open_state() = !spectrograph_window_.open_state();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleRayProbeFreeze, main_window_)) {
			spectrograph_window_.toggle_ray_probe_freeze();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::TogglePerformanceAnalysisWindow, main_window_)) {
			performance_analysis_window_.open_state() = !performance_analysis_window_.open_state();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::StartStopBenchmarkCapture, main_window_)) {
			auto& profiler = orchestrator_.profiler();
			if (profiler.is_capturing()) {
				profiler.cancel_capture();
			} else {
				profiler.start_capture("Quick Capture", 10.0, std::nullopt, ImGui::GetTime());
			}
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::QuickSaveBenchmarkRun, main_window_)) {
			auto& profiler = orchestrator_.profiler();
			if (!profiler.is_capturing()) {
				profiler.start_capture("Quick Save", std::nullopt, size_t{60}, ImGui::GetTime());
			}
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleFullscreenViewport, main_window_)) {
			multi_window_mode_ = !multi_window_mode_;
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleGpuCompute, main_window_)) {
			const bool next_state = !orchestrator_.parameters().use_gpu_compute;
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::UseGpuCompute, next_state ? 1.0 : 0.0)));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleSpaceSkipping, main_window_)) {
			const bool next_state = !orchestrator_.parameters().space_skipping_enabled;
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SpaceSkippingEnabled, next_state ? 1.0 : 0.0)));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleLodSystem, main_window_)) {
			const bool next_state = !orchestrator_.parameters().lod_enabled;
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::LodEnabled, next_state ? 1.0 : 0.0)));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ToggleWorkDistributionTiling, main_window_)) {
			const bool next_state = (orchestrator_.parameters().visual_overlays_flags & Render::RenderFlags::USE_TILED_DISTRIBUTION) == 0U;
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::WorkDistributionMode, next_state ? 1.0 : 0.0)));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::CycleStepController, main_window_)) {
			const uint32_t next_mode = (orchestrator_.parameters().step_controller_mode + 1) % 3;
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::StepControllerMode, static_cast<double>(next_mode))));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::ResetToDefaultPerformance, main_window_)) {
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_performance_preset(2)));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::IncreaseExposure, main_window_)) {
			const double next_exposure = std::clamp(orchestrator_.parameters().camera_exposure + 0.25, -6.0, 6.0);
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::CameraExposure, next_exposure)));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::DecreaseExposure, main_window_)) {
			const double next_exposure = std::clamp(orchestrator_.parameters().camera_exposure - 0.25, -6.0, 6.0);
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::CameraExposure, next_exposure)));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::IncreaseTimeWarp, main_window_)) {
			const double next_warp = orchestrator_.scheduler().warp_factor() * 1.5;
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_warp(next_warp)));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::DecreaseTimeWarp, main_window_)) {
			const double next_warp = std::max(orchestrator_.scheduler().warp_factor() / 1.5, 0.05);
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_warp(next_warp)));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::QuickSaveScenario, main_window_)) {
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_save_scenario("scenarios/quicksave.yaml")));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::QuickLoadScenario, main_window_)) {
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_load_scenario("scenarios/quicksave.yaml")));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::CycleProjectionMode, main_window_)) {
			const uint32_t next_mode = (orchestrator_.parameters().projection_mode + 1) % 8;
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ProjectionMode, static_cast<double>(next_mode))));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::CycleTonemapper, main_window_)) {
			const uint32_t next_mode = (orchestrator_.parameters().tonemapping_mode + 1) % 4;
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::TonemappingMode, static_cast<double>(next_mode))));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::CycleSkyboxStyle, main_window_)) {
			auto& sky_ref = orchestrator_.parameters().sky;
			sky_ref.enabled = !sky_ref.enabled;
			orchestrator_.notify_state_changed();
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::CycleMetric, main_window_)) {
			const auto& kMetricCycle = kMetricCatalog;
			constexpr int metric_count = static_cast<int>(sizeof(kMetricCycle) / sizeof(kMetricCycle[0]));
			int current_idx = 0;
			for (int i = 0; i < metric_count; ++i) {
				if (orchestrator_.active_metric_name() == kMetricCycle[i]) {
					current_idx = i;
					break;
				}
			}
			const int next_idx = (current_idx + 1) % metric_count;
			orchestrator_.set_active_metric_name(kMetricCycle[next_idx]);
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_metric(kMetricCycle[next_idx])));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::CycleIntegrator, main_window_)) {
			static constexpr const char* kIntegratorCycle[] = {
				"Dormand-Prince RK45 (Adaptive)", "Cash-Karp 5(4) (Adaptive)", "Vernier 9(8) High-Order",
				"Symplectic Gauss-Legendre 4th", "Symplectic Gauss-Legendre 6th", "Hermite 4th-Order (Aarseth)"
			};
			constexpr int integrator_count = static_cast<int>(sizeof(kIntegratorCycle) / sizeof(kIntegratorCycle[0]));
			int current_idx = 0;
			for (int i = 0; i < integrator_count; ++i) {
				if (orchestrator_.active_integrator_name() == kIntegratorCycle[i]) {
					current_idx = i;
					break;
				}
			}
			const int next_idx = (current_idx + 1) % integrator_count;
			orchestrator_.set_active_integrator_name(kIntegratorCycle[next_idx]);
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_integrator(kIntegratorCycle[next_idx])));
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::BulkInvertAllVelocities, main_window_)) {
			Dynamics::BulkBodyActions::invert_all_velocities(orchestrator_.nbody_system());
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::BulkScatterBodyPositions, main_window_)) {
			Dynamics::BulkBodyActions::scatter_positions(orchestrator_.nbody_system());
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::BulkSnapBodiesToGrid, main_window_)) {
			Dynamics::BulkBodyActions::snap_to_grid(orchestrator_.nbody_system(), 1.0);
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::BulkCullBodiesOutsideView, main_window_)) {
			const auto& p = orchestrator_.parameters();
			const double limit = (p.render_distance_scale > 0.0) ? (p.render_distance_scale * std::max(p.mass, 1e-6)) : 1.0e7;
			Dynamics::BulkBodyActions::cull_outside_radius(orchestrator_.nbody_system(), limit);
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::BulkEqualizeBodyMasses, main_window_)) {
			Dynamics::BulkBodyActions::equalize_masses(orchestrator_.nbody_system());
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::BulkAverageBodyMasses, main_window_)) {
			Dynamics::BulkBodyActions::average_masses(orchestrator_.nbody_system());
		}
		if (global_action_tracker_.just_pressed(keybinds, InputAction::BulkZeroAllSpins, main_window_)) {
			Dynamics::BulkBodyActions::zero_all_spins(orchestrator_.nbody_system());
		}
	}

	void setup_default_control_cluster_docking(const ImVec2& cluster_pos, const ImVec2& cluster_size) noexcept {
		const ImGuiID dock_node_id = ImGui::GetID("MRT_PrimaryControlClusterDockNode");
		ImGui::DockBuilderRemoveNode(dock_node_id);
		ImGui::DockBuilderAddNode(dock_node_id, ImGuiDockNodeFlags_None);
		ImGui::DockBuilderSetNodePos(dock_node_id, cluster_pos);
		ImGui::DockBuilderSetNodeSize(dock_node_id, cluster_size);

		ImGui::DockBuilderDockWindow("Master Simulation Controls", dock_node_id);
		ImGui::DockBuilderDockWindow("Performance & Engine Optimization", dock_node_id);
		ImGui::DockBuilderDockWindow("Scenario Manager & Presets", dock_node_id);
		ImGui::DockBuilderDockWindow("Celestial Body & N-Body Manager", dock_node_id);
		ImGui::DockBuilderFinish(dock_node_id);

		control_panel_window_.open_state() = true;
		performance_window_.open_state() = true;
		if (scenario_window_) scenario_window_->open_state() = true;
		body_manager_window_.open_state() = true;
		last_active_window_ = "Master Simulation Controls";
		user_settings_.last_active_window = last_active_window_;
		focus_restore_frames_ = 5;
	}

	void dispatch_layout_reconfiguration() noexcept {
		const ImGuiViewport* main_vp = ImGui::GetMainViewport();
		const float screen_w = main_vp->WorkSize.x;
		const float screen_h = main_vp->WorkSize.y;
		const float offset_x = main_vp->WorkPos.x;
		const float offset_y = main_vp->WorkPos.y;

		if (current_layout_ == UiLayoutPreset::MultiWindowDetached) {
			multi_window_mode_ = true;

			const float side_margin = 28.0f;
			const float bottom_margin = 28.0f;
			constexpr float vertical_alignment_ratio = 0.30f;
			const float cluster_w = std::min(950.0f, std::max(screen_w - side_margin * 2.0f, 320.0f));
			const float raw_cluster_y = offset_y + screen_h * vertical_alignment_ratio;
			const float max_available_h = std::max(screen_h - (raw_cluster_y - offset_y) - bottom_margin, 200.0f);
			const float cluster_h = std::min(960.0f, max_available_h);
			const float cluster_x = offset_x + screen_w - cluster_w - side_margin;
			const float cluster_y = raw_cluster_y;
			const ImVec2 cluster_pos(cluster_x, cluster_y);
			const ImVec2 cluster_size(cluster_w, cluster_h);

			user_settings_.window_chrome.geometries.clear();
			window_chrome_.place("Master Simulation Controls", WindowGeometry{cluster_pos.x, cluster_pos.y, cluster_size.x, cluster_size.y});
			window_chrome_.place("Performance & Engine Optimization", WindowGeometry{cluster_pos.x, cluster_pos.y, cluster_size.x, cluster_size.y});
			window_chrome_.place("Scenario Manager & Presets", WindowGeometry{cluster_pos.x, cluster_pos.y, cluster_size.x, cluster_size.y});
			window_chrome_.place("Celestial Body & N-Body Manager", WindowGeometry{cluster_pos.x, cluster_pos.y, cluster_size.x, cluster_size.y});

			setup_default_control_cluster_docking(cluster_pos, cluster_size);

			auto set_window_rect = [this](const char* name, ImVec2 pos, ImVec2 size) {
				window_chrome_.place(name, WindowGeometry{pos.x, pos.y, size.x, size.y});
			};

			set_window_rect("Master Simulation Controls", cluster_pos, cluster_size);
			set_window_rect("Performance & Engine Optimization", cluster_pos, cluster_size);
			set_window_rect("Scenario Manager & Presets", cluster_pos, cluster_size);
			set_window_rect("Celestial Body & N-Body Manager", cluster_pos, cluster_size);

			const float aux_w = std::clamp(screen_w * 0.22f, 320.0f, 440.0f);
			const float aux_h = std::clamp(screen_h * 0.42f, 280.0f, 420.0f);
			const float left_x = offset_x + side_margin;
			const float top_margin = 28.0f;

			set_window_rect("Telemetry & Invariants", ImVec2(left_x, offset_y + top_margin), ImVec2(aux_w, aux_h));
			set_window_rect("Radiative Transfer & Spectrograph Monitor", ImVec2(left_x, offset_y + top_margin + aux_h + 12.0f), ImVec2(aux_w, aux_h));
			set_window_rect("Curvature Diagnostics & Tensor Inspector", ImVec2(left_x, offset_y + top_margin + aux_h * 0.5f), ImVec2(aux_w, aux_h));
		} else if (current_layout_ == UiLayoutPreset::ViewportFocused) {
			if (scenario_window_) scenario_window_->open_state() = false;
			telemetry_window_.open_state() = false;
			spectrograph_window_.open_state() = false;
			performance_window_.open_state() = false;
			diagnostics_window_.open_state() = false;
			body_manager_window_.open_state() = false;
		} else {
			multi_window_mode_ = false;
			show_viewport_ = true;
			if (scenario_window_) scenario_window_->open_state() = true;
			telemetry_window_.open_state() = true;
			spectrograph_window_.open_state() = true;
			control_panel_window_.open_state() = true;
			performance_window_.open_state() = true;
			diagnostics_window_.open_state() = true;
			body_manager_window_.open_state() = true;
		}
	}

	void render_main_menu_bar() noexcept {
		if (ImGui::BeginMainMenuBar()) {
			if (ImGui::BeginMenu("File")) {
				if (ImGui::MenuItem("Capture Studio...", key_hint(InputAction::CaptureScreenshot).c_str())) {
					open_capture_studio();
				}
				if (ImGui::MenuItem("Quick Screenshot (Current Studio Settings)")) {
					trigger_screenshot_capture();
				}
				if (ImGui::MenuItem("Save Snapshot Scenario...")) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_save_scenario("scenarios/snapshot.yaml")));
				}
				if (ImGui::MenuItem("Export FITS Spectral Cube")) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_trigger_export("fits")));
				}
				if (ImGui::MenuItem("Export HDF5 Trajectories")) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_trigger_export("hdf5")));
				}
				if (ImGui::MenuItem("Export VTK Horizons")) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_trigger_export("vtk")));
				}
				if (ImGui::MenuItem("Reload Cluster Configuration")) {
					reload_cluster_configuration();
				}
				ImGui::Separator();
				if (ImGui::MenuItem("Exit", "Alt+F4")) {
					orchestrator_.stop();
				}
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Simulation")) {
				if (ImGui::MenuItem("Pause / Resume", "P / F5")) {
					if (orchestrator_.scheduler().is_paused()) {
						static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_resume()));
					} else {
						static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_pause()));
					}
				}
				if (ImGui::MenuItem("Single Step Tick", "F6")) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_step(1)));
				}
				if (ImGui::MenuItem("Reset Clock & Orbit", "F7")) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_reset()));
				}
				ImGui::Separator();
				if (ImGui::MenuItem("Cycle Camera Navigation Mode", "F9")) {
					const uint32_t max_modes = orchestrator_.has_walkable_bodies() ? Observer::kCameraNavigationModeCount : 4U;
					const uint32_t next_mode = (orchestrator_.parameters().camera_mode + 1U) % max_modes;
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_camera_mode(next_mode)));
				}
				if (ImGui::MenuItem("Snap Camera to Equatorial (r=50)")) {
					camera_controller_.snap_to_equatorial_front(50.0);
				}
				if (ImGui::MenuItem("Snap Camera to ISCO Orbit")) {
					camera_controller_.snap_to_isco();
				}
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Capture")) {
				if (capture_studio_window_ && viewport_window_) {
					auto& coordinator = viewport_window_->capture_coordinator();
					const bool busy = coordinator.is_busy();
					const bool sequence_active = coordinator.is_sequence_active();
					ImGui::MenuItem("Capture Studio", key_hint(InputAction::ToggleCaptureStudio).c_str(), &capture_studio_window_->open_state());
					ImGui::Separator();
					if (ImGui::MenuItem("Screenshot Settings...")) {
						capture_studio_window_->open_tab(CaptureStudioWindow::StudioTab::Screenshot);
					}
					if (ImGui::MenuItem("Sequence Settings...")) {
						capture_studio_window_->open_tab(CaptureStudioWindow::StudioTab::Sequence);
					}
					if (ImGui::MenuItem("Motion Script Editor...")) {
						capture_studio_window_->open_tab(CaptureStudioWindow::StudioTab::Script);
					}
					if (ImGui::MenuItem("Data Recording...")) {
						capture_studio_window_->open_tab(CaptureStudioWindow::StudioTab::Recording);
					}
					if (ImGui::MenuItem("Video Encoding...")) {
						capture_studio_window_->open_tab(CaptureStudioWindow::StudioTab::Encoding);
					}
					ImGui::Separator();
					ImGui::BeginDisabled(busy);
					if (ImGui::MenuItem("Quick Screenshot", key_hint(InputAction::CaptureScreenshot).c_str())) {
						trigger_screenshot_capture();
					}
					if (ImGui::MenuItem("Start Sequence")) {
						trigger_sequence_start();
					}
					ImGui::EndDisabled();
					ImGui::BeginDisabled(!sequence_active);
					if (ImGui::MenuItem("Finish Sequence")) {
						coordinator.stop_sequence();
					}
					ImGui::EndDisabled();
					ImGui::BeginDisabled(!busy);
					if (ImGui::MenuItem("Cancel Capture")) {
						coordinator.cancel_all();
					}
					ImGui::EndDisabled();
				}
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Window Layouts")) {
				if (ImGui::MenuItem("Multi-Window Detached (Default)", "F2", current_layout_ == UiLayoutPreset::MultiWindowDetached)) {
					apply_multi_window_layout_preset(UiLayoutPreset::MultiWindowDetached);
				}
				if (ImGui::MenuItem("Docked Workspace Container", "F3", current_layout_ == UiLayoutPreset::DockedWorkspace)) {
					apply_multi_window_layout_preset(UiLayoutPreset::DockedWorkspace);
				}
				if (ImGui::MenuItem("Viewport Fullscreen Focus", "F4", current_layout_ == UiLayoutPreset::ViewportFocused)) {
					apply_multi_window_layout_preset(UiLayoutPreset::ViewportFocused);
				}
				ImGui::Separator();
				ImGui::Checkbox("Multi-Window Viewport Separation", &multi_window_mode_);
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("View Windows")) {
				ImGui::TextDisabled("Primary Relativistic Viewport is always visible");
				ImGui::Separator();
				if (scenario_window_) {
					ImGui::MenuItem("Scenario Manager & Presets", key_hint(InputAction::ToggleScenarioWindow).c_str(), &scenario_window_->open_state());
				}
				ImGui::MenuItem("Master Simulation Controls", key_hint(InputAction::ToggleControlPanel).c_str(), &control_panel_window_.open_state());
				ImGui::MenuItem("Performance & Engine Optimization", key_hint(InputAction::TogglePerformanceWindow).c_str(), &performance_window_.open_state());
				ImGui::MenuItem("Celestial Body & N-Body Manager", key_hint(InputAction::ToggleBodyManager).c_str(), &body_manager_window_.open_state());
				ImGui::MenuItem("Curvature Diagnostics & Tensor Inspector", key_hint(InputAction::ToggleDiagnosticsWindow).c_str(), &diagnostics_window_.open_state());
				ImGui::MenuItem("Telemetry & Invariants", key_hint(InputAction::ToggleTelemetryWindow).c_str(), &telemetry_window_.open_state());
				ImGui::MenuItem("Radiative Transfer & Spectrograph Monitor", key_hint(InputAction::ToggleSpectrographWindow).c_str(), &spectrograph_window_.open_state());
				ImGui::MenuItem("Keybind Settings", key_hint(InputAction::ToggleKeybindSettings).c_str(), &keybind_window_.open_state());
				ImGui::MenuItem("Physical Constants Engine", key_hint(InputAction::ToggleConstantsWindow).c_str(), &constants_window_.open_state());
				ImGui::MenuItem("Performance Analysis & Profiling", key_hint(InputAction::TogglePerformanceAnalysisWindow).c_str(), &performance_analysis_window_.open_state());
				ImGui::MenuItem("Engine Log Console", nullptr, &log_console_window_.open_state());
				if (capture_studio_window_) {
					ImGui::MenuItem("Capture Studio", key_hint(InputAction::ToggleCaptureStudio).c_str(), &capture_studio_window_->open_state());
				}
				ImGui::MenuItem("Skybox & Environment Editor", nullptr, &window_skybox_editor_open_);
				ImGui::Separator();
				if (ImGui::MenuItem("Show All Panels")) {
					show_all_panels();
				}
				if (ImGui::MenuItem("Focus Viewport Only")) {
					apply_multi_window_layout_preset(UiLayoutPreset::ViewportFocused);
				}
				if (ImGui::MenuItem("Force Viewport Refresh")) {
					if (viewport_window_) viewport_window_->request_rerender();
				}
				ImGui::Separator();
				ImGui::MenuItem("Secondary Viewports Manager", nullptr, &secondary_viewport_manager_panel_open_);
				if (ImGui::MenuItem("Add Secondary Viewport")) {
					if (secondary_viewport_manager_) secondary_viewport_manager_->add_view();
				}
				if (secondary_viewport_manager_ && !secondary_viewport_manager_->views().empty()) {
					ImGui::TextDisabled("Secondary Observer Viewports");
					for (auto& view : secondary_viewport_manager_->views()) {
						ImGui::MenuItem(view->name().c_str(), nullptr, &view->open_state());
					}
				}
				ImGui::EndMenu();
			}

			ImGui::EndMainMenuBar();
		}
	}
};

}
