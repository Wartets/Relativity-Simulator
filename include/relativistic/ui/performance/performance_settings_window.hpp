#pragma once

#include <imgui.h>
#include "relativistic/io/user_settings.hpp"
#include "relativistic/orchestrator/command.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/render/geodesic_compute_pipeline.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/skybox/skybox_cache.hpp"
#include "relativistic/ui/auto_tuner_panel.hpp"
#include "relativistic/ui/utils/compatibility_notes.hpp"
#include "relativistic/ui/utils/multi_row_tab_bar.hpp"
#include "relativistic/ui/utils/numeric_slider_utils.hpp"
#include "relativistic/ui/utils/panel_text_helpers.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include "relativistic/ui/viewport/viewport_display_editor.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace Relativistic::UI {

class PerformanceSettingsWindow {
private:
	bool is_open_{true};
	Orchestrator::SimulationOrchestrator<1024>& orchestrator_;
	Render::GeodesicComputePipeline* render_pipeline_{nullptr};
	bool* performance_analysis_open_state_{nullptr};
	IO::UserSettings* user_settings_{nullptr};

	MultiRowTabBar tab_bar_{};
	int active_tab_{0};
	int pending_scroll_restore_tab_{-1};
	int scroll_restore_frames_{0};
	std::array<float, 6> tab_scroll_y_{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};

	int preset_idx_{2};
	float res_scale_{1.0f};
	bool res_scale_log_mode_{false};
	int ray_steps_{2048};
	bool ray_steps_log_mode_{false};
	int precision_mode_{0};
	bool cpu_fallback_during_compile_{true};
	bool enable_dynamic_resolution_{false};
	float target_framerate_{60.0f};
	uint64_t last_synced_version_{0};
	int motion_quality_mode_{1};
	float motion_quality_scale_{0.65f};
	float motion_target_fps_{20.0f};
	float motion_min_scale_{0.25f};
	float motion_max_scale_{1.00f};
	float motion_stability_smoothing_{0.88f};
	float motion_step_budget_scale_{0.40f};
	float motion_settle_delay_ms_{250.0f};
	float motion_recovery_rate_{1.5f};
	bool motion_prefer_checkerboard_{true};
	int step_controller_mode_{1};
	float pole_guard_precision_{0.7f};
	float far_field_step_scale_{1.0f};
	bool space_skip_radius_log_mode_{false};
	bool render_distance_log_mode_{false};
	bool lod_distance_log_mode_{false};
	bool interlace_enabled_{false};
	int reconstruction_mode_{0};
	float discontinuity_blend_threshold_{0.25f};
	bool adaptive_tile_prepass_enabled_{false};
	float prepass_distance_threshold_rh_{160.0f};
	float prepass_impact_margin_rh_{150.0f};
	bool async_pbo_streaming_enabled_{true};
	int async_pbo_ring_depth_{2};
	int gpu_band_pipeline_depth_{2};
	bool multi_gpu_enabled_{false};
	float multi_gpu_load_balance_smoothing_{0.80f};
	bool spectral_lut_enabled_{true};
	int spectral_lut_size_{1024};
	bool async_ui_diagnostics_{true};
	float diagnostics_update_rate_hz_{10.0f};
	bool diagnostics_unlimited_rate_{false};
	bool body_bvh_enabled_{true};
	int body_bvh_min_bodies_{8};
	bool cpu_analytic_christoffel_{true};
	bool gpu_post_processing_enabled_{true};
	bool gpu_persistent_queue_enabled_{true};
	int gpu_persistent_tile_size_{16};
	bool gpu_specialized_pipelines_{true};
	int shader_opt_level_{2};
	int shader_retention_limit_{3};
	int shader_sort_mode_{0};
	int shader_precision_filter_{0};
	bool shader_compatible_only_{false};
	int rolling_average_frame_count_{10};
	bool* reload_performance_on_next_session_{nullptr};
	bool crash_profile_restored_this_session_{false};
	bool motion_settings_restored_{false};
	std::function<void()> settings_persist_callback_{};

	void initialize_tab_bar() noexcept {
		tab_bar_.clear();
		auto& cfg = tab_bar_.config();
		cfg.layout_mode = MultiRowLayoutMode::FixedRows;
		cfg.fit_mode = MultiRowLabelFitMode::SmartAdaptive;
		cfg.justify_rows = true;
		cfg.allow_reorder = true;
		cfg.swap_active_row_to_bottom = false;
		cfg.row_spacing = 3.0f;
		cfg.active_elevation = 2.0f;

		tab_bar_.add_tab(0, "Overview & Presets", "Preset profiles, active render backend summary, compatibility overview, and session recovery.")
			.set_medium("Overview & Presets")
			.set_short("Overview")
			.set_compact("OVR")
			.set_row(0);

		tab_bar_.add_tab(1, "Resolution & Rays", "Internal render scale, dynamic resolution, geodesic step budgets, arithmetic precision, and LOD.")
			.set_medium("Resolution & Rays")
			.set_short("Resolution")
			.set_compact("RES")
			.set_row(0);

		tab_bar_.add_tab(2, "GPU & Multi-GPU", "Vulkan compute offload, band pipeline depth, multi-GPU split rendering, and device status.")
			.set_medium("GPU & Multi-GPU")
			.set_short("GPU")
			.set_compact("GPU")
			.set_row(0);

		tab_bar_.add_tab(3, "Traversal & Acceleration", "Geodesic step controllers, space-skipping, tile prepass, spectral LUT, sky cache, and BVH.")
			.set_medium("Traversal & Accel.")
			.set_short("Traversal")
			.set_compact("TRV")
			.set_row(0);

		tab_bar_.add_tab(4, "Display & CPU", "Interlacing, checkerboard reconstruction, pixel filtering, PBO streaming, and CPU threading.")
			.set_medium("Display & CPU")
			.set_short("Display")
			.set_compact("DSP")
			.set_row(0);

		tab_bar_.add_tab(5, "Diagnostics & Auto-Tuner", "Async ray probe rates, rolling frame window, scheduler telemetry, and hardware auto-tuner.")
			.set_medium("Diag. & Auto-Tuner")
			.set_short("Diagnostics")
			.set_compact("TUN")
			.set_row(0);
	}

	void persist_motion_settings() noexcept {
		if (user_settings_ == nullptr) {
			return;
		}
		const auto& p = orchestrator_.parameters();
		auto& sv = user_settings_->session_values;
		sv["perf_motion_target_fps"] = std::to_string(p.motion_target_fps);
		sv["perf_motion_min_scale"] = std::to_string(p.motion_min_scale);
		sv["perf_motion_max_scale"] = std::to_string(p.motion_max_scale);
		sv["perf_motion_stability_smoothing"] = std::to_string(p.motion_stability_smoothing);
		sv["perf_motion_step_budget_scale"] = std::to_string(p.motion_step_budget_scale);
		sv["perf_motion_settle_delay_ms"] = std::to_string(p.motion_settle_delay_ms);
		sv["perf_motion_recovery_rate"] = std::to_string(p.motion_recovery_rate);
		sv["perf_motion_prefer_checkerboard"] = p.motion_prefer_checkerboard ? "1" : "0";
	}

	void try_restore_motion_settings() noexcept {
		if (motion_settings_restored_ || user_settings_ == nullptr || reload_performance_on_next_session_ == nullptr) {
			return;
		}
		motion_settings_restored_ = true;
		if (!*reload_performance_on_next_session_ || user_settings_->previous_session_crashed_at_load) {
			return;
		}
		const auto& sv = user_settings_->session_values;
		auto& p = orchestrator_.parameters();
		const auto read_real = [&](const char* key, double lo, double hi, double& target) noexcept {
			if (const auto it = sv.find(key); it != sv.end()) {
				const double v = std::strtod(it->second.c_str(), nullptr);
				if (std::isfinite(v)) {
					target = std::clamp(v, lo, hi);
				}
			}
		};
		read_real("perf_motion_target_fps", 15.0, 240.0, p.motion_target_fps);
		read_real("perf_motion_min_scale", 0.10, 1.0, p.motion_min_scale);
		read_real("perf_motion_max_scale", 0.25, 1.0, p.motion_max_scale);
		if (p.motion_max_scale < p.motion_min_scale) {
			p.motion_max_scale = p.motion_min_scale;
		}
		read_real("perf_motion_stability_smoothing", 0.0, 0.98, p.motion_stability_smoothing);
		read_real("perf_motion_step_budget_scale", 0.20, 1.0, p.motion_step_budget_scale);
		read_real("perf_motion_settle_delay_ms", 0.0, 1000.0, p.motion_settle_delay_ms);
		read_real("perf_motion_recovery_rate", 0.5, 10.0, p.motion_recovery_rate);
		if (const auto it = sv.find("perf_motion_prefer_checkerboard"); it != sv.end()) {
			p.motion_prefer_checkerboard = (it->second == "1" || it->second == "true");
		}
		sync_from_orchestrator();
	}

	void persist_ui_state() noexcept {
		if (user_settings_ == nullptr) {
			return;
		}
		auto& sv = user_settings_->session_values;
		sv["ui_perf_active_tab"] = std::to_string(active_tab_);
		std::string order_str;
		const auto& order = tab_bar_.tab_order();
		for (size_t i = 0; i < order.size(); ++i) {
			if (i > 0) order_str.push_back(',');
			order_str += std::to_string(order[i]);
		}
		sv["ui_perf_tab_order"] = std::move(order_str);
		sv["ui_perf_log_res_scale"] = res_scale_log_mode_ ? "1" : "0";
		sv["ui_perf_log_ray_steps"] = ray_steps_log_mode_ ? "1" : "0";
		sv["ui_perf_log_space_skip"] = space_skip_radius_log_mode_ ? "1" : "0";
		sv["ui_perf_log_render_dist"] = render_distance_log_mode_ ? "1" : "0";
		sv["ui_perf_log_lod_dist"] = lod_distance_log_mode_ ? "1" : "0";
		for (size_t i = 0; i < tab_scroll_y_.size(); ++i) {
			sv["ui_perf_scroll_tab_" + std::to_string(i)] = std::to_string(tab_scroll_y_[i]);
		}
	}

	void restore_ui_state() noexcept {
		if (user_settings_ == nullptr) {
			return;
		}
		const auto& sv = user_settings_->session_values;
		if (const auto it = sv.find("ui_perf_active_tab"); it != sv.end()) {
			active_tab_ = std::clamp(static_cast<int>(std::strtol(it->second.c_str(), nullptr, 10)), 0, 5);
		}
		if (const auto it = sv.find("ui_perf_tab_order"); it != sv.end() && !it->second.empty()) {
			std::vector<int> order;
			size_t pos = 0;
			while (pos < it->second.size()) {
				const size_t comma = it->second.find(',', pos);
				const std::string token = (comma == std::string::npos) ? it->second.substr(pos) : it->second.substr(pos, comma - pos);
				if (!token.empty()) {
					order.push_back(static_cast<int>(std::strtol(token.c_str(), nullptr, 10)));
				}
				if (comma == std::string::npos) break;
				pos = comma + 1;
			}
			if (!order.empty()) {
				tab_bar_.set_tab_order(order);
			}
		}
		const auto read_flag = [&](const char* key, bool fallback) noexcept -> bool {
			if (const auto it = sv.find(key); it != sv.end()) {
				return it->second == "1" || it->second == "true";
			}
			return fallback;
		};
		res_scale_log_mode_ = read_flag("ui_perf_log_res_scale", false);
		ray_steps_log_mode_ = read_flag("ui_perf_log_ray_steps", false);
		space_skip_radius_log_mode_ = read_flag("ui_perf_log_space_skip", false);
		render_distance_log_mode_ = read_flag("ui_perf_log_render_dist", false);
		lod_distance_log_mode_ = read_flag("ui_perf_log_lod_dist", false);
		for (size_t i = 0; i < tab_scroll_y_.size(); ++i) {
			if (const auto it = sv.find("ui_perf_scroll_tab_" + std::to_string(i)); it != sv.end()) {
				tab_scroll_y_[i] = std::max(0.0f, static_cast<float>(std::strtod(it->second.c_str(), nullptr)));
			}
		}
		pending_scroll_restore_tab_ = active_tab_;
		scroll_restore_frames_ = 3;
	}

public:
	explicit PerformanceSettingsWindow(Orchestrator::SimulationOrchestrator<1024>& orchestrator)
		: orchestrator_(orchestrator) {
		initialize_tab_bar();
		sync_from_orchestrator();
	}

	void attach_user_settings(IO::UserSettings& user_settings) noexcept {
		user_settings_ = &user_settings;
		restore_ui_state();
		try_restore_motion_settings();
	}

	[[nodiscard]] bool& open_state() noexcept {
		return is_open_;
	}

	void attach_render_pipeline(Render::GeodesicComputePipeline& pipeline) noexcept {
		render_pipeline_ = &pipeline;
		if (pipeline.has_startup_selection()) {
			const auto& sel = pipeline.startup_selection();
			orchestrator_.set_physical_param(Orchestrator::ParameterType::UseGpuCompute, sel.use_cpu_only ? 0.0 : 1.0);
			orchestrator_.set_physical_param(Orchestrator::ParameterType::PrecisionMode, static_cast<double>(sel.precision_mode));
			orchestrator_.set_physical_param(Orchestrator::ParameterType::Custom, static_cast<double>(sel.opt_level), "shader_optimization_level");
			orchestrator_.notify_state_changed();
			sync_from_orchestrator();
		}
		render_pipeline_->set_cpu_fallback_during_compile(cpu_fallback_during_compile_);
	}

	void attach_performance_analysis_window(bool& open_state_ref) noexcept {
		performance_analysis_open_state_ = &open_state_ref;
	}

	void attach_reload_performance_flag(bool& flag) noexcept {
		reload_performance_on_next_session_ = &flag;
		try_restore_motion_settings();
	}

	void set_settings_persist_callback(std::function<void()> callback) noexcept {
		settings_persist_callback_ = std::move(callback);
	}

	void sync_from_orchestrator() noexcept {
		const auto& p = orchestrator_.parameters();
		preset_idx_ = static_cast<int>(p.performance_preset);
		res_scale_ = static_cast<float>(p.resolution_scale);
		ray_steps_ = static_cast<int>(p.max_ray_steps);
		precision_mode_ = std::clamp(static_cast<int>(orchestrator_.get_custom_param("precision_mode", 0.0) + 0.5), 0, 2);
		cpu_fallback_during_compile_ = orchestrator_.get_custom_param("cpu_fallback_during_gpu_compile", 1.0) > 0.5;
		if (render_pipeline_ != nullptr) {
			render_pipeline_->set_cpu_fallback_during_compile(cpu_fallback_during_compile_);
			render_pipeline_->set_precision_mode(active_precision_enum());
		}
		motion_quality_mode_ = static_cast<int>(std::min(p.motion_quality_mode, 4U));
		motion_quality_scale_ = static_cast<float>(p.motion_quality_scale);
		motion_target_fps_ = static_cast<float>(p.motion_target_fps);
		motion_min_scale_ = static_cast<float>(p.motion_min_scale);
		motion_max_scale_ = static_cast<float>(p.motion_max_scale);
		motion_stability_smoothing_ = static_cast<float>(p.motion_stability_smoothing);
		motion_step_budget_scale_ = static_cast<float>(p.motion_step_budget_scale);
		motion_settle_delay_ms_ = static_cast<float>(p.motion_settle_delay_ms);
		motion_recovery_rate_ = static_cast<float>(p.motion_recovery_rate);
		motion_prefer_checkerboard_ = p.motion_prefer_checkerboard;
		step_controller_mode_ = static_cast<int>(p.step_controller_mode);
		pole_guard_precision_ = static_cast<float>(p.pole_guard_precision_scale);
		far_field_step_scale_ = static_cast<float>(p.far_field_step_scale);
		interlace_enabled_ = p.interlace_rendering_enabled;
		reconstruction_mode_ = std::clamp(static_cast<int>(p.reconstruction_mode), 0, 2);
		discontinuity_blend_threshold_ = std::clamp(static_cast<float>(p.discontinuity_blend_threshold), 0.01f, 2.0f);
		if (render_pipeline_ != nullptr) {
			render_pipeline_->set_reconstruction_config(static_cast<uint32_t>(reconstruction_mode_), static_cast<double>(discontinuity_blend_threshold_));
		}
		enable_dynamic_resolution_ = p.dynamic_resolution_enabled;
		target_framerate_ = static_cast<float>(p.dynamic_resolution_target_fps);
		adaptive_tile_prepass_enabled_ = p.adaptive_tile_prepass_enabled;
		prepass_distance_threshold_rh_ = std::clamp(static_cast<float>(p.prepass_distance_threshold_rh), 20.0f, 2000.0f);
		prepass_impact_margin_rh_ = std::clamp(static_cast<float>(p.prepass_impact_margin_rh), 20.0f, 2000.0f);
		async_pbo_streaming_enabled_ = p.async_pbo_streaming_enabled;
		async_pbo_ring_depth_ = std::clamp(static_cast<int>(p.async_pbo_ring_depth), 2, 3);
		gpu_band_pipeline_depth_ = std::clamp(static_cast<int>(p.gpu_band_pipeline_depth), 1, 3);
		multi_gpu_enabled_ = p.multi_gpu_enabled;
		multi_gpu_load_balance_smoothing_ = std::clamp(static_cast<float>(p.multi_gpu_load_balance_smoothing), 0.0f, 0.95f);
		if (render_pipeline_ != nullptr) {
			render_pipeline_->set_multi_gpu_enabled(multi_gpu_enabled_);
			render_pipeline_->set_multi_gpu_load_balance_smoothing(static_cast<double>(multi_gpu_load_balance_smoothing_));
		}
		spectral_lut_enabled_ = p.spectral_lut_enabled;
		spectral_lut_size_ = static_cast<int>(Render::AccretionDiskModel::sanitize_lut_size(p.spectral_lut_size));
		async_ui_diagnostics_ = p.async_ui_diagnostics;
		diagnostics_unlimited_rate_ = (p.diagnostics_update_rate_hz <= 0.0);
		diagnostics_update_rate_hz_ = diagnostics_unlimited_rate_ ? 60.0f : std::clamp(static_cast<float>(p.diagnostics_update_rate_hz), 1.0f, 60.0f);
		body_bvh_enabled_ = p.body_bvh_enabled;
		body_bvh_min_bodies_ = std::clamp(static_cast<int>(p.body_bvh_min_bodies), 2, 64);
		cpu_analytic_christoffel_ = p.cpu_analytic_christoffel;
		gpu_post_processing_enabled_ = p.gpu_post_processing_enabled;
		gpu_persistent_queue_enabled_ = p.gpu_persistent_queue_enabled;
		gpu_persistent_tile_size_ = (p.gpu_persistent_tile_size == 8U) ? 8 : 16;
		gpu_specialized_pipelines_ = p.gpu_specialized_pipelines;
		shader_opt_level_ = std::clamp(static_cast<int>(p.shader_optimization_level), 0, 2);
		shader_retention_limit_ = std::clamp(static_cast<int>(p.shader_max_archived_per_precision), 1, 20);
		rolling_average_frame_count_ = std::clamp(static_cast<int>(p.rolling_average_frame_count), 2, 120);
	}

	void render() {
		if (!is_open_) return;

		if (render_pipeline_ != nullptr) {
			orchestrator_.report_render_frame_time_ms(render_pipeline_->telemetry().execution_time_ms);
		}
		const uint64_t current_ver = orchestrator_.state_version();
		if (current_ver != last_synced_version_) {
			sync_from_orchestrator();
			last_synced_version_ = current_ver;
		} else if (!ImGui::IsAnyItemActive()) {
			sync_from_orchestrator();
		}

		const ImGuiViewport* vp = ImGui::GetMainViewport();
		constexpr float vert_ratio = 0.30f;
		const float init_w = std::min(950.0f, std::max(vp->WorkSize.x - 56.0f, 320.0f));
		const float init_x = vp->WorkPos.x + vp->WorkSize.x - init_w - 28.0f;
		const float init_y = vp->WorkPos.y + vp->WorkSize.y * vert_ratio;
		const float max_h = std::max(vp->WorkSize.y - (init_y - vp->WorkPos.y) - 28.0f, 200.0f);
		const float init_h = std::min(960.0f, max_h);
		ImGui::SetNextWindowPos(ImVec2(init_x, init_y), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(init_w, init_h), ImGuiCond_FirstUseEver);

		if (ImGui::Begin("Performance & Engine Optimization", &is_open_)) {
			if (tab_bar_.render(active_tab_)) {
				pending_scroll_restore_tab_ = active_tab_;
				scroll_restore_frames_ = 2;
				persist_ui_state();
			}

			char child_id[32];
			std::snprintf(child_id, sizeof(child_id), "##PerfTabBody_%d", active_tab_);
			if (ImGui::BeginChild(child_id, ImVec2(0.0f, 0.0f), false)) {
				if (pending_scroll_restore_tab_ == active_tab_ && scroll_restore_frames_ > 0) {
					const float target_y = tab_scroll_y_[static_cast<size_t>(active_tab_)];
					if (target_y > 0.0f) {
						ImGui::SetScrollY(std::min(target_y, ImGui::GetScrollMaxY()));
					}
					--scroll_restore_frames_;
					if (scroll_restore_frames_ == 0) {
						pending_scroll_restore_tab_ = -1;
					}
				}

				switch (active_tab_) {
					case 0: render_overview_tab(); break;
					case 1: render_resolution_rays_tab(); break;
					case 2: render_gpu_tab(); break;
					case 3: render_traversal_tab(); break;
					case 4: render_display_cpu_tab(); break;
					case 5: render_diagnostics_tuner_tab(); break;
					default: break;
				}

				if (scroll_restore_frames_ == 0) {
					const float current_scroll = ImGui::GetScrollY();
					const size_t tab_idx = static_cast<size_t>(std::clamp(active_tab_, 0, 5));
					if (std::abs(current_scroll - tab_scroll_y_[tab_idx]) > 0.5f) {
						tab_scroll_y_[tab_idx] = current_scroll;
						persist_ui_state();
					}
				}
			}
			ImGui::EndChild();
		}
		ImGui::End();
	}

private:
	[[nodiscard]] bool is_gpu_platform_supported() const noexcept {
		return (render_pipeline_ != nullptr) && render_pipeline_->context().has_compute_device();
	}

	[[nodiscard]] bool is_startup_gpu_skipped() const noexcept {
		return (render_pipeline_ != nullptr) && render_pipeline_->was_startup_gpu_skipped();
	}

	[[nodiscard]] Render::PrecisionMode active_precision_enum() const noexcept {
		return (precision_mode_ == 1)
			? Render::PrecisionMode::DoubleSingleEmulation
			: ((precision_mode_ == 2) ? Render::PrecisionMode::NativeFloat32 : Render::PrecisionMode::NativeFloat64);
	}

	void render_compilation_progress_panel() const noexcept {
		if (render_pipeline_ == nullptr) {
			return;
		}
		const auto active_precision = active_precision_enum();
		auto comp_status = render_pipeline_->precision_compilation_status(active_precision);
		if (!comp_status.active) {
			comp_status = render_pipeline_->any_compilation_status();
		}
		if (comp_status.active) {
			const auto format_compile_duration = [](double seconds, char* buf, size_t buf_size) {
				if (seconds >= 60.0) {
					const int mins = static_cast<int>(seconds / 60.0);
					const double rem = seconds - 60.0 * static_cast<double>(mins);
					std::snprintf(buf, buf_size, "%d m %04.1f s", mins, rem);
				} else {
					std::snprintf(buf, buf_size, "%.1f s", seconds);
				}
			};
			char elapsed_buf[32];
			char cpu_buf[32];
			char est_buf[32];
			format_compile_duration(comp_status.elapsed_seconds, elapsed_buf, sizeof(elapsed_buf));
			format_compile_duration(comp_status.cpu_seconds, cpu_buf, sizeof(cpu_buf));

			const char* shader_str = comp_status.shader_name.empty() ? "GPU Compute Shader" : comp_status.shader_name.c_str();
			const char* opt_str = Render::shader_optimization_level_label(comp_status.opt_level);
			const char* cache_mode = comp_status.is_warm_cache ? "Warm Cache Load" : "Cold Driver Compile";
			const char* stage_str = comp_status.stage.empty() ? "Compiling GPU compute shader" : comp_status.stage.c_str();
			const char* mode_note = cpu_fallback_during_compile_ ? "CPU fallback active" : "viewport rendering paused";

			ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.14f, 0.19f, 0.92f));
			if (ImGui::BeginChild("##ShaderCompileProgressPanel", ImVec2(0.0f, 76.0f), true)) {
				ImGui::TextColored(ImVec4(0.45f, 0.85f, 1.0f, 1.0f), "Shader Pipeline Compiler: %s [%s] (%s)", shader_str, opt_str, cache_mode);
				if (comp_status.estimated_total_seconds > 0.05) {
					format_compile_duration(comp_status.estimated_total_seconds, est_buf, sizeof(est_buf));
					ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.25f, 1.0f), "%s (%s) — Elapsed %s / ~%s · CPU %s", stage_str, mode_note, elapsed_buf, est_buf, cpu_buf);
				} else {
					ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.25f, 1.0f), "%s (%s) — Elapsed %s · CPU %s", stage_str, mode_note, elapsed_buf, cpu_buf);
				}
				if (comp_status.indeterminate) {
					const float pulse = static_cast<float>(std::fmod(ImGui::GetTime() * 0.75, 2.0));
					const float pos = (pulse <= 1.0f) ? pulse : (2.0f - pulse);
					const float avail_w = ImGui::GetContentRegionAvail().x;
					const ImVec2 bar_pos = ImGui::GetCursorScreenPos();
					const float bar_h = 8.0f;
					ImDrawList* draw_list = ImGui::GetWindowDrawList();
					draw_list->AddRectFilled(bar_pos, ImVec2(bar_pos.x + avail_w, bar_pos.y + bar_h), ImGui::GetColorU32(ImGuiCol_FrameBg), 2.0f);
					const float seg_w = std::max(avail_w * 0.25f, 20.0f);
					const float seg_x = bar_pos.x + pos * std::max(avail_w - seg_w, 0.0f);
					draw_list->AddRectFilled(ImVec2(seg_x, bar_pos.y), ImVec2(std::min(bar_pos.x + avail_w, seg_x + seg_w), bar_pos.y + bar_h), ImGui::GetColorU32(ImGuiCol_PlotHistogram), 2.0f);
					ImGui::Dummy(ImVec2(avail_w, bar_h));
				} else {
					char overlay[32];
					std::snprintf(overlay, sizeof(overlay), "%.0f%%", static_cast<double>(comp_status.progress * 100.0f));
					ImGui::ProgressBar(comp_status.progress, ImVec2(-1.0f, 12.0f), overlay);
				}
			}
			ImGui::EndChild();
			ImGui::PopStyleColor();
		} else if (render_pipeline_->is_precision_failed(active_precision)) {
			const std::string err = render_pipeline_->last_gpu_fallback_reason();
			ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "GPU compute shader failed for selected precision (%s); using CPU fallback.", err.empty() ? "compilation or device error" : err.c_str());
		}
	}

	void render_overview_tab() noexcept {
		const auto& p = orchestrator_.parameters();
		const bool has_tuned_preset = orchestrator_.auto_tuner().has_saved_preset();
		const char* presets[] = {
			"Potato (0.25x scale, 768 steps)",
			"Performance (0.5x scale, 2048 steps)",
			"Balanced (1.0x scale, 6144 steps)",
			"Quality High (1.25x scale, 10240 steps)",
			"Ultra Fidelity (1.5x scale, 16384 steps)",
			"Scientific Extreme (2.0x scale, 24576 steps)",
			"Custom (User Defined)",
			"Auto-Tuned (Hardware Optimal)"
		};
		const int visible_preset_count = has_tuned_preset ? 8 : 7;
		if (preset_idx_ >= visible_preset_count) {
			preset_idx_ = 6;
		}

		if (orchestrator_.auto_tuner().is_active()) {
			const auto& tuner = orchestrator_.auto_tuner();
			ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.10f, 0.16f, 0.24f, 0.90f));
			if (ImGui::BeginChild("##PerfSettingsAutoTunerBanner", ImVec2(0.0f, 52.0f), true)) {
				ImGui::TextColored(ImVec4(0.35f, 0.90f, 1.0f, 1.0f), "Auto-Tuner Active: %s (Round %u)", Orchestrator::auto_tuner_phase_name(tuner.phase()), tuner.refinement_round());
				ImGui::ProgressBar(tuner.progress_fraction(), ImVec2(-1.0f, 14.0f), tuner.active_candidate_label().c_str());
			}
			ImGui::EndChild();
			ImGui::PopStyleColor();
			ImGui::Spacing();
		}

		ImGui::TextColored(ImVec4(0.2f, 0.8f, 1.0f, 1.0f), "Quality Profile & Live Execution Summary");
		if (ImGui::Combo("Preset Profile", &preset_idx_, presets, visible_preset_count)) {
			if (preset_idx_ < 6 || (preset_idx_ == 7 && has_tuned_preset)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_performance_preset(static_cast<uint32_t>(preset_idx_))));
				if (preset_idx_ < 6 && render_pipeline_ != nullptr) {
					render_pipeline_->set_precision_mode(Render::PrecisionMode::NativeFloat64);
				}
				sync_from_orchestrator();
			}
		}
		render_setting_tooltip("Applies a coordinated baseline for render scale, geodesic step budget, integration tolerances, and body shading detail.");
		if (has_tuned_preset && !orchestrator_.auto_tuner().saved_presets().empty()) {
			auto& tuner_ref = orchestrator_.auto_tuner();
			const auto& saved_list = tuner_ref.saved_presets();
			int active_saved_idx = std::clamp(tuner_ref.active_preset_index(), 0, static_cast<int>(saved_list.size()) - 1);
			std::vector<const char*> saved_labels;
			saved_labels.reserve(saved_list.size());
			for (const auto& sp : saved_list) {
				saved_labels.push_back(sp.name.c_str());
			}
			if (ImGui::Combo("Active Auto-Tuned Preset", &active_saved_idx, saved_labels.data(), static_cast<int>(saved_labels.size()))) {
				tuner_ref.select_saved_preset(static_cast<size_t>(active_saved_idx));
				if (preset_idx_ == 7) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_performance_preset(7U)));
					sync_from_orchestrator();
				}
				if (settings_persist_callback_) settings_persist_callback_();
			}
			render_setting_tooltip("Choose which saved Hardware Auto-Tuner result is used when the Auto-Tuned preset profile is active.");
		}
		render_hint_text(
			"Potato / Performance prioritize high interactivity and low load. Balanced (1.0x scale, 6144 steps) suits most scenes.\n"
			"Quality High, Ultra, and Scientific Extreme enable supersampling (>1.0x) and deep step budgets for photon-ring zoom or captures.\n"
			"Auto-Tuned applies the selected Hardware Auto-Tuner profile. Editing individual render settings switches the profile to Custom."
		);

		const bool gpu_platform_supported = is_gpu_platform_supported();
		const bool startup_gpu_skipped = is_startup_gpu_skipped();
		const auto active_precision = active_precision_enum();
		const bool pipeline_gpu_enabled = (render_pipeline_ == nullptr) || render_pipeline_->gpu_compute_enabled();
		const bool pipeline_prec_failed = (render_pipeline_ != nullptr) && render_pipeline_->is_precision_failed(active_precision);
		const bool use_gpu = p.use_gpu_compute && !startup_gpu_skipped && pipeline_gpu_enabled && !pipeline_prec_failed;
		const std::string fallback_reason = (render_pipeline_ != nullptr) ? render_pipeline_->last_gpu_fallback_reason() : std::string{};

		if (render_pipeline_ != nullptr) {
			const auto last_tel = render_pipeline_->telemetry();
			const char* route_text = last_tel.paused_for_gpu_compile
				? "Paused (Compiling GPU Shader)"
				: (last_tel.used_cluster_path
					? "Distributed Cluster"
					: (last_tel.used_multi_gpu_path
						? "Multi-GPU Vulkan Split"
						: (last_tel.used_gpu_path ? "GPU Vulkan Compute" : "CPU SIMD / Scalar")));
			const char* prec_short = (precision_mode_ == 1) ? "Double-Single" : ((precision_mode_ == 2) ? "FP32" : "FP64");
			ImGui::TextColored(ImVec4(0.75f, 0.90f, 1.0f, 1.0f), "Active Path: %s | Precision: %s | Last Frame: %.2f ms (%.1f FPS)", route_text, prec_short, last_tel.execution_time_ms, last_tel.frame_rate_fps);
			if (!last_tel.used_gpu_path && !last_tel.used_cluster_path && !fallback_reason.empty()) {
				ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.35f, 1.0f), "CPU Fallback Reason: %s", fallback_reason.c_str());
			}
			ImGui::TextDisabled("Effective Frame: %u px avg iterations: %.1f (min %u / max %u) | Saturated Rays: %llu",
				static_cast<unsigned>(last_tel.total_pixels_processed),
				last_tel.average_iterations_used,
				last_tel.min_iterations_used,
				last_tel.max_iterations_used,
				static_cast<unsigned long long>(last_tel.saturated_ray_pixels));
		}

		ImGui::Spacing();
		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.6f, 0.85f, 1.0f, 1.0f), "Active Compatibility & Route Advisories");
		bool any_advisory = false;
		if (!gpu_platform_supported) {
			any_advisory = true;
			ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.4f, 1.0f), "- No Vulkan compute device detected: rendering runs exclusively on CPU.");
		} else if (startup_gpu_skipped) {
			any_advisory = true;
			ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.35f, 1.0f), "- GPU shader initialization was skipped at startup; enable Vulkan Compute in the GPU tab to compile and activate it.");
		} else if (p.use_gpu_compute && (!pipeline_gpu_enabled || pipeline_prec_failed)) {
			any_advisory = true;
			ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "- GPU compute fell back to CPU: %s", fallback_reason.empty() ? "device lost or shader failure" : fallback_reason.c_str());
		} else if (!p.use_gpu_compute) {
			any_advisory = true;
			ImGui::TextColored(ImVec4(0.85f, 0.85f, 0.55f, 1.0f), "- GPU compute offload is disabled in settings; rendering runs on CPU.");
		} else if (use_gpu && interlace_enabled_) {
			any_advisory = true;
			ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.35f, 1.0f), "- Interlaced Rendering is active: Vulkan GPU compute is bypassed in favor of CPU scanline interlacing.");
		} else if (use_gpu && render_pipeline_ != nullptr && !render_pipeline_->gpu_path_supported(orchestrator_.build_gpu_push_constants(), orchestrator_.nbody_system().body_count())) {
			any_advisory = true;
			ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.35f, 1.0f), "- Active metric, body count (>512), or jet emission model is unsupported on GPU: bypassed to CPU.");
		}
		if (const auto lod_warn = render_distance_lod_incompatibility(p.render_distance_scale, p.lod_enabled, p.lod_distance_scale); !lod_warn.empty()) {
			any_advisory = true;
			ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "- %.*s", static_cast<int>(lod_warn.size()), lod_warn.data());
		}
		if (orchestrator_.has_primary_black_hole() && p.primary_disk.enabled && p.adaptive_tile_prepass_enabled) {
			any_advisory = true;
			ImGui::TextColored(ImVec4(0.85f, 0.85f, 0.55f, 1.0f), "- Adaptive Tile Sky Prepass is temporarily inactive because the primary accretion disk is enabled.");
		}
		if (!any_advisory) {
			ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.45f, 1.0f), "No active configuration conflicts detected.");
		}

		ImGui::Spacing();
		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.85f, 0.75f, 1.0f, 1.0f), "Session Persistence & Crash Recovery");
		if (reload_performance_on_next_session_ != nullptr) {
			if (ImGui::Checkbox("Reload performance & render settings on next session", reload_performance_on_next_session_)) {
				if (settings_persist_callback_) {
					settings_persist_callback_();
				}
			}
			render_setting_tooltip(
				"When enabled, the current session performance profile is saved and automatically restored on the next launch.\n"
				"If the application crashes or exits abnormally, this option is automatically unchecked on the following startup to prevent crash loops."
			);

			const bool crashed_prev = (user_settings_ != nullptr) && user_settings_->previous_session_crashed_at_load;
			const bool has_saved_prof = (user_settings_ != nullptr) && user_settings_->has_saved_session_performance_profile;
			if (crashed_prev) {
				ImGui::Spacing();
				ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "Warning: The previous session ended unexpectedly. Automatic performance profile reload was disabled to avoid a repeat crash.");
				if (!has_saved_prof) {
					ImGui::BeginDisabled(true);
				}
				if (ImGui::Button("Restore Previous Session Performance Profile", ImVec2(320.0f, 26.0f)) && user_settings_ != nullptr) {
					orchestrator_.apply_performance_profile(user_settings_->session_performance_profile);
					orchestrator_.parameters().performance_preset = Orchestrator::SimulationOrchestrator<1024>::CUSTOM_PERFORMANCE_PRESET;
					sync_from_orchestrator();
					crash_profile_restored_this_session_ = true;
				}
				if (!has_saved_prof) {
					ImGui::EndDisabled();
					render_setting_tooltip("No saved session performance profile was found in config/preferences/performance.cfg.");
				} else {
					render_setting_tooltip_warning(
						"Applies the performance profile recorded before the previous session ended.",
						"Warning: If the previous crash was caused by an aggressive GPU dispatch, extreme resolution scale, or high ray step budget, restoring those exact settings may trigger another crash or driver timeout."
					);
				}
				if (crash_profile_restored_this_session_) {
					ImGui::SameLine();
					ImGui::TextColored(ImVec4(0.4f, 0.95f, 0.5f, 1.0f), "Restored.");
				}
			}
		}
	}

	void render_resolution_rays_tab() noexcept {
		const auto& p = orchestrator_.parameters();
		const bool gpu_platform_supported = is_gpu_platform_supported();
		const bool startup_gpu_skipped = is_startup_gpu_skipped();
		const bool use_gpu = p.use_gpu_compute && !startup_gpu_skipped;

		if (ImGui::CollapsingHeader("Resolution & Dynamic Scaling", ImGuiTreeNodeFlags_DefaultOpen)) {
			if (slider_float_with_input("Internal Render Scale", &res_scale_, 0.01f, 2.00f, "%.3f", &res_scale_log_mode_, 0.01f, 2.00f)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_resolution_scale(static_cast<double>(res_scale_))));
				persist_ui_state();
			} else if (ImGui::IsItemDeactivatedAfterEdit()) {
				persist_ui_state();
			}
			render_setting_tooltip("Multiplier relative to viewport pixel dimensions [0.01 .. 2.00]. Enable Log for fine control at ultra-low scales.");
			render_hint_text("Total ray count scales quadratically (scale^2): 0.50x traces 25% of native rays, 0.10x traces 1%, and 2.00x traces 400% (supersampled). Use 0.50-1.00 for exploration and 1.25-2.00 for sharp photon rings.");

			if (ImGui::Checkbox("Enable Dynamic Resolution Throttling", &enable_dynamic_resolution_)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::DynamicResolutionEnabled, enable_dynamic_resolution_ ? 1.0 : 0.0)));
			}
			render_setting_tooltip(
				"Automatically scales render resolution between 0.25x and 1.00x of Internal Render Scale each frame to maintain the target frame rate.\n"
				"Disable when consistent pixel resolution is required (for example, during visual comparisons)."
			);

			if (!enable_dynamic_resolution_) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::SliderFloat("Target Frame Rate", &target_framerate_, 15.0f, 240.0f, "%.0f FPS")) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::DynamicResolutionTargetFps, static_cast<double>(target_framerate_))));
			}
			if (!enable_dynamic_resolution_) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because 'Enable Dynamic Resolution Throttling' is off. Enable dynamic resolution above to set the target frame rate.");
			} else {
				render_setting_tooltip("Target frame rate for dynamic resolution scaling. Resolution drops when frame time exceeds 108% of budget and recovers below 82%.");
			}
		}

		if (ImGui::CollapsingHeader("Geodesic Step Budget & Arithmetic Precision", ImGuiTreeNodeFlags_DefaultOpen)) {
			if (slider_int_with_input("Max Geodesic Steps", &ray_steps_, 16, 65536, &ray_steps_log_mode_, 16, 65536)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_render_steps(static_cast<uint64_t>(ray_steps_))));
				persist_ui_state();
			} else if (ImGui::IsItemDeactivatedAfterEdit()) {
				persist_ui_state();
			}
			render_setting_tooltip("Upper limit on integration steps per ray [16 .. 65536]. Rays near the photon sphere consume the most steps; escaping rays exit early.");
			render_hint_text("Near-horizon frame time scales with this limit. Values below 128 can truncate curved rays; 2048-6144 suits interactive viewing, and 10240+ targets deep zoom on photon rings.");

			const char* precisions[] = {
				"IEEE 754 Float64 (Hardware Native)",
				"Double-Single Emulation (fp32/fp32 Pair)",
				"IEEE 754 Float32 (Fast Single Precision)"
			};
			const bool gpu_active_for_fp64 = gpu_platform_supported && use_gpu;
			const bool fp64_supported = !gpu_active_for_fp64 || render_pipeline_->context().supports_fp64();

			if (!fp64_supported && precision_mode_ == 0) {
				precision_mode_ = 1;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::PrecisionMode, 1.0)));
				render_pipeline_->set_precision_mode(Render::PrecisionMode::DoubleSingleEmulation);
			}

			if (ImGui::BeginCombo("Arithmetic Precision", precisions[std::clamp(precision_mode_, 0, 2)])) {
				for (int i = 0; i < IM_ARRAYSIZE(precisions); ++i) {
					const bool item_disabled = (i == 0 && !fp64_supported);
					if (item_disabled) {
						ImGui::BeginDisabled(true);
					}
					const bool is_selected = (precision_mode_ == i);
					if (ImGui::Selectable(precisions[i], is_selected) && !item_disabled) {
						preset_idx_ = 6;
						precision_mode_ = i;
						static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::PrecisionMode, static_cast<double>(precision_mode_))));
						if (render_pipeline_ != nullptr) {
							render_pipeline_->set_precision_mode(active_precision_enum());
						}
					}
					if (is_selected && !item_disabled) {
						ImGui::SetItemDefaultFocus();
					}
					if (item_disabled) {
						ImGui::EndDisabled();
					}
				}
				ImGui::EndCombo();
			}
			render_setting_tooltip("Selects floating-point arithmetic precision across GPU compute shaders and CPU renderers.");
			render_hint_text("Float64 gives ~53-bit precision for close-horizon accuracy (slower on consumer GPUs). Double-Single emulates ~48-bit precision via paired Float32 ops when native FP64 is unavailable. Float32 maximizes throughput with minor loss near the photon sphere.");
			if (!fp64_supported) {
				ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "Native Float64 is disabled because the active Vulkan GPU does not support shaderFloat64.");
			}

			const bool compile_controls_disabled = !gpu_platform_supported || !use_gpu;
			if (!compile_controls_disabled) {
				render_compilation_progress_panel();
			}

			if (compile_controls_disabled) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Fallback to CPU Rendering During Shader Compilation", &cpu_fallback_during_compile_)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::CpuFallbackDuringGpuCompile, cpu_fallback_during_compile_ ? 1.0 : 0.0)));
				if (render_pipeline_ != nullptr) {
					render_pipeline_->set_cpu_fallback_during_compile(cpu_fallback_during_compile_);
				}
			}
			if (compile_controls_disabled) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because Vulkan GPU compute is unavailable or turned off. Only applies while a GPU shader pipeline is compiling.");
			} else {
				render_setting_tooltip("When enabled, the CPU renderer keeps the viewport interactive while a GPU shader compiles. Disable to pause viewport rendering during compilation and avoid CPU contention.");
			}
		}

		if (ImGui::CollapsingHeader("Render Distance & Level of Detail", ImGuiTreeNodeFlags_DefaultOpen)) {
			float render_distance = static_cast<float>(p.render_distance_scale);
			if (slider_float_with_input("Render Distance (M units, 0 = unbounded)", &render_distance, 0.0f, 50000.0f, "%.0f", &render_distance_log_mode_, 10.0f, 50000.0f)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::RenderDistanceScale, static_cast<double>(render_distance))));
				persist_ui_state();
			} else if (ImGui::IsItemDeactivatedAfterEdit()) {
				persist_ui_state();
			}
			render_setting_tooltip("Maximum radial escape distance in central mass units M [0 .. 50000]. Set to 0 for unbounded escape distance; enable Log for [10 .. 50000].");
			render_hint_text("Smaller finite cutoffs terminate distant rays sooner and cull far bodies, which reduces iterations but can clip distant orbits or wide accretion structures.");

			bool lod_enabled = p.lod_enabled;
			if (ImGui::Checkbox("Enable Distance-Based Level of Detail", &lod_enabled)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::LodEnabled, lod_enabled ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Switches to a reduced geodesic step budget when the observer is farther than the LOD Threshold Distance. Saves integration work in far-field camera views.");

			if (!lod_enabled) {
				ImGui::BeginDisabled(true);
			}
			float lod_threshold = static_cast<float>(p.lod_distance_scale);
			if (slider_float_with_input("LOD Threshold Distance (M units)", &lod_threshold, 1.0f, 50000.0f, "%.0f", &lod_distance_log_mode_, 1.0f, 50000.0f)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::LodDistanceThreshold, static_cast<double>(lod_threshold))));
				persist_ui_state();
			} else if (ImGui::IsItemDeactivatedAfterEdit()) {
				persist_ui_state();
			}
			{
				const auto lod_warn = render_distance_lod_incompatibility(p.render_distance_scale, lod_enabled, static_cast<double>(lod_threshold));
				if (!lod_enabled) {
					render_setting_tooltip("Disabled because 'Enable Distance-Based Level of Detail' is off.");
				} else if (!lod_warn.empty()) {
					render_setting_tooltip_warning("Observer radial distance (in M units) beyond which the reduced step budget activates.", std::string(lod_warn).c_str());
				} else {
					render_setting_tooltip("Observer radial distance (in M units) beyond which the reduced step budget activates.");
				}
			}

			int lod_steps = static_cast<int>(p.lod_reduced_ray_steps);
			if (slider_int_with_input("LOD Reduced Step Budget", &lod_steps, 16, 4096)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::LodReducedSteps, static_cast<double>(lod_steps))));
			}
			if (!lod_enabled) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because 'Enable Distance-Based Level of Detail' is off.");
			} else {
				render_setting_tooltip("Maximum integration steps per ray when the observer is beyond the LOD threshold distance.");
			}
		}
	}

	void render_gpu_tab() noexcept {
		const auto& p = orchestrator_.parameters();
		const bool gpu_platform_supported = is_gpu_platform_supported();
		const bool startup_gpu_skipped = is_startup_gpu_skipped();
		const auto active_precision = active_precision_enum();
		const bool pipeline_gpu_enabled = (render_pipeline_ == nullptr) || render_pipeline_->gpu_compute_enabled();
		const bool pipeline_prec_failed = (render_pipeline_ != nullptr) && render_pipeline_->is_precision_failed(active_precision);
		const std::string fallback_reason = (render_pipeline_ != nullptr) ? render_pipeline_->last_gpu_fallback_reason() : std::string{};
		bool use_gpu_setting = p.use_gpu_compute && !startup_gpu_skipped && pipeline_gpu_enabled;
		const bool use_gpu = use_gpu_setting && !pipeline_prec_failed;

		if (ImGui::CollapsingHeader("Vulkan Compute Offload", ImGuiTreeNodeFlags_DefaultOpen)) {
			if (!gpu_platform_supported) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Enable Native GPU Ray Tracing (Vulkan Compute Dispatch)", &use_gpu_setting)) {
				if (use_gpu_setting && render_pipeline_ != nullptr) {
					render_pipeline_->clear_startup_gpu_skip();
				}
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::UseGpuCompute, use_gpu_setting ? 1.0 : 0.0)));
				if (render_pipeline_ != nullptr) {
					render_pipeline_->set_gpu_compute_enabled(use_gpu_setting);
				}
			}
			if (!gpu_platform_supported) {
				ImGui::EndDisabled();
			}
			{
				const auto gpu_warning = precision_gpu_incompatibility(use_gpu_setting, precision_mode_);
				if (!gpu_platform_supported) {
					render_setting_tooltip("Unavailable because no Vulkan device with a compute queue and scalar block layout was detected.");
				} else if (!gpu_warning.empty()) {
					render_setting_tooltip_warning("Dispatches null-geodesic integration on a Vulkan compute GPU. Automatically falls back to CPU for interlaced rendering, >512 bodies, non-thermal jets, or unsupported metric/body combinations.", std::string(gpu_warning).c_str());
				} else {
					render_setting_tooltip("Dispatches null-geodesic integration on a Vulkan compute GPU. Automatically falls back to CPU for interlaced rendering, >512 bodies, non-thermal jets, or unsupported metric/body combinations.");
				}
			}

			if (!gpu_platform_supported) {
				ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "GPU compute unavailable: no Vulkan device with compute queue and scalar block layout detected.");
			} else if (startup_gpu_skipped && !use_gpu_setting) {
				ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.35f, 1.0f), "GPU shader initialization was skipped at startup; enable the checkbox above to compile and use Vulkan compute.");
			} else if (p.use_gpu_compute && (!pipeline_gpu_enabled || pipeline_prec_failed)) {
				ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "GPU compute fell back to CPU: %s", fallback_reason.empty() ? "device lost or shader failure" : fallback_reason.c_str());
			} else if (!use_gpu_setting) {
				ImGui::TextDisabled("GPU compute offload is disabled; all frames are routed to the CPU renderer.");
			} else if (interlace_enabled_) {
				ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.35f, 1.0f), "Interlaced Rendering is active; GPU compute is bypassed in favor of CPU scanline interlacing.");
			} else if (render_pipeline_ != nullptr && !render_pipeline_->gpu_path_supported(orchestrator_.build_gpu_push_constants(), orchestrator_.nbody_system().body_count())) {
				ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.35f, 1.0f), "Active metric, body count (>512), or jet emission model is unsupported on GPU; using CPU renderer.");
			}

			const bool disable_band_depth = !gpu_platform_supported || !use_gpu;
			if (disable_band_depth) {
				ImGui::BeginDisabled(true);
			}
			const char* band_depths[] = {
				"1 (Synchronous)",
				"2 (Double Buffered)",
				"3 (Triple Buffered)"
			};
			int band_depth_idx = std::clamp(gpu_band_pipeline_depth_ - 1, 0, 2);
			if (ImGui::Combo("GPU Band Pipeline Depth", &band_depth_idx, band_depths, IM_ARRAYSIZE(band_depths))) {
				preset_idx_ = 6;
				gpu_band_pipeline_depth_ = band_depth_idx + 1;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::GpuBandPipelineDepth, static_cast<double>(gpu_band_pipeline_depth_))));
			}
			if (disable_band_depth) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because Vulkan GPU compute is unavailable or turned off.");
			} else {
				render_setting_tooltip("Number of rotating Vulkan command/buffer slots overlapping GPU band execution with host staging readback.");
			}
			render_hint_text("Depth 1 minimizes VRAM usage and input latency; depth 2-3 hides PCIe staging copy stalls on high-resolution frames.");

			const bool cluster_active = (render_pipeline_ != nullptr) && render_pipeline_->is_cluster_active();
			const bool disable_persistent_queue = disable_band_depth || cluster_active;
			if (disable_persistent_queue) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("GPU Persistent Work Queue", &gpu_persistent_queue_enabled_)) {
				preset_idx_ = 6;
				Orchestrator::Command cmd{};
				cmd.type = Orchestrator::CommandType::SetParam;
				cmd.param_type = Orchestrator::ParameterType::Custom;
				cmd.numeric_value = gpu_persistent_queue_enabled_ ? 1.0 : 0.0;
				std::snprintf(cmd.custom_param_name, sizeof(cmd.custom_param_name), "gpu_persistent_queue_enabled");
				static_cast<void>(orchestrator_.enqueue_command(cmd));
			}
			if (disable_persistent_queue) {
				ImGui::EndDisabled();
				render_setting_tooltip(cluster_active ? "Disabled while distributed cluster tile rendering is active." : "Disabled because Vulkan GPU compute is unavailable or turned off.");
			} else {
				render_setting_tooltip("Launches a fixed grid of persistent GPU workgroups that dynamically consume 2D pixel chunks via an atomic work queue, reducing subgroup idle time on divergent photon-sphere and disk rays.");
			}

			const bool disable_tile_dim = disable_persistent_queue || !gpu_persistent_queue_enabled_;
			if (disable_tile_dim) {
				ImGui::BeginDisabled(true);
			}
			const char* tile_dims[] = {
				"8x8 Pixels",
				"16x16 Pixels"
			};
			int tile_dim_idx = (gpu_persistent_tile_size_ == 8) ? 0 : 1;
			if (ImGui::Combo("Tile Chunk Dimension", &tile_dim_idx, tile_dims, IM_ARRAYSIZE(tile_dims))) {
				preset_idx_ = 6;
				gpu_persistent_tile_size_ = (tile_dim_idx == 0) ? 8 : 16;
				Orchestrator::Command cmd{};
				cmd.type = Orchestrator::CommandType::SetParam;
				cmd.param_type = Orchestrator::ParameterType::Custom;
				cmd.numeric_value = static_cast<double>(gpu_persistent_tile_size_);
				std::snprintf(cmd.custom_param_name, sizeof(cmd.custom_param_name), "gpu_persistent_tile_size");
				static_cast<void>(orchestrator_.enqueue_command(cmd));
			}
			if (disable_tile_dim) {
				ImGui::EndDisabled();
				render_setting_tooltip(disable_persistent_queue ? "Disabled because GPU Persistent Work Queue is unavailable." : "Disabled because GPU Persistent Work Queue is turned off.");
			} else {
				render_setting_tooltip("Pixel block size consumed per atomic queue fetch. 8x8 increases load-balancing granularity near sharp horizons; 16x16 reduces atomic contention.");
			}

			const bool is_prewarming = (render_pipeline_ != nullptr) && render_pipeline_->is_compiling_precision(active_precision);
			const bool disable_specialized = disable_band_depth || is_prewarming;
			if (disable_specialized) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Specialized Metric Pipelines", &gpu_specialized_pipelines_)) {
				preset_idx_ = 6;
				Orchestrator::Command cmd{};
				cmd.type = Orchestrator::CommandType::SetParam;
				cmd.param_type = Orchestrator::ParameterType::Custom;
				cmd.numeric_value = gpu_specialized_pipelines_ ? 1.0 : 0.0;
				std::snprintf(cmd.custom_param_name, sizeof(cmd.custom_param_name), "gpu_specialized_pipelines");
				static_cast<void>(orchestrator_.enqueue_command(cmd));
			}
			if (disable_specialized) {
				ImGui::EndDisabled();
				render_setting_tooltip(is_prewarming ? "Disabled while the base GPU shader pipeline is compiling." : "Disabled because Vulkan GPU compute is unavailable or turned off.");
			} else {
				render_setting_tooltip("Compiles and caches metric- and feature-specialized Vulkan compute pipelines using VkSpecializationConstant, eliminating unused branches and reducing register pressure in FP64 and Double-Single modes.");
			}
			if (render_pipeline_ != nullptr && use_gpu && gpu_platform_supported) {
				const auto spec_state = render_pipeline_->specialization_state(active_precision);
				const uint32_t spec_count = render_pipeline_->specialized_pipeline_count(active_precision);
				const char* state_label = "Generic";
				ImVec4 state_color(0.75f, 0.80f, 0.85f, 1.0f);
				if (spec_state == Render::VulkanComputeExecutor::SpecializationState::SpecializedCached) {
					state_label = "Specialized (Cached)";
					state_color = ImVec4(0.35f, 0.95f, 0.45f, 1.0f);
				} else if (spec_state == Render::VulkanComputeExecutor::SpecializationState::Compiling) {
					state_label = "Compiling specialized pipeline (using generic fallback)";
					state_color = ImVec4(1.0f, 0.80f, 0.25f, 1.0f);
				} else if (spec_state == Render::VulkanComputeExecutor::SpecializationState::Failed) {
					state_label = "Specialization failed (using generic fallback)";
					state_color = ImVec4(1.0f, 0.50f, 0.40f, 1.0f);
				} else if (spec_state == Render::VulkanComputeExecutor::SpecializationState::Disabled) {
					state_label = "Generic (Specialization disabled)";
				}
				ImGui::TextColored(state_color, "Pipeline Specialization: %s (%u cached)", state_label, spec_count);
			}
		}

		if (ImGui::CollapsingHeader("Shader Optimization & Pipeline Catalog", ImGuiTreeNodeFlags_DefaultOpen)) {
			const char* opt_levels[] = {
				"Dev Fast Compile (VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT)",
				"Balanced (Driver Optimized, No Auto-Specialization)",
				"Max Performance (Full Driver Optimization + Specialization)"
			};
			if (ImGui::Combo("Shader Optimization Level", &shader_opt_level_, opt_levels, IM_ARRAYSIZE(opt_levels))) {
				preset_idx_ = 6;
				Orchestrator::Command cmd{};
				cmd.type = Orchestrator::CommandType::SetParam;
				cmd.param_type = Orchestrator::ParameterType::Custom;
				cmd.numeric_value = static_cast<double>(shader_opt_level_);
				std::snprintf(cmd.custom_param_name, sizeof(cmd.custom_param_name), "shader_optimization_level");
				static_cast<void>(orchestrator_.enqueue_command(cmd));
				if (render_pipeline_ != nullptr) {
					render_pipeline_->switch_shader_pipeline(active_precision, static_cast<Render::ShaderOptimizationLevel>(shader_opt_level_));
				}
				if (settings_persist_callback_) settings_persist_callback_();
			}
			render_setting_tooltip("Controls driver SPIR-V optimization and specialization caching. Each optimization level maintains its own isolated .cache and .timing files.");

			if (user_settings_ != nullptr) {
				if (ImGui::Checkbox("Auto-start with cached shader at launch", &user_settings_->startup_shader_auto_apply)) {
					if (settings_persist_callback_) settings_persist_callback_();
				}
				render_setting_tooltip("Skips the startup shader selection prompt when the preferred shader already has a valid warm cache and matching ABI hash.");
			}

			if (ImGui::SliderInt("Max Archived Versions per Precision", &shader_retention_limit_, 1, 20)) {
				Orchestrator::Command cmd{};
				cmd.type = Orchestrator::CommandType::SetParam;
				cmd.param_type = Orchestrator::ParameterType::Custom;
				cmd.numeric_value = static_cast<double>(shader_retention_limit_);
				std::snprintf(cmd.custom_param_name, sizeof(cmd.custom_param_name), "shader_max_archived_per_precision");
				static_cast<void>(orchestrator_.enqueue_command(cmd));
				if (render_pipeline_ != nullptr) {
					render_pipeline_->enforce_shader_retention(static_cast<uint32_t>(shader_retention_limit_));
				}
				if (settings_persist_callback_) settings_persist_callback_();
			}
			render_setting_tooltip("Maximum number of non-pinned archived shader versions kept per precision category (FP64, Double-Single, FP32).");

			if (render_pipeline_ != nullptr) {
				const std::string active_arch = render_pipeline_->active_archive_id();
				const char* active_prec_str = Render::ShaderCatalogManager::precision_label(render_pipeline_->config().precision);
				const char* active_opt_str = Render::shader_optimization_level_label(render_pipeline_->active_optimization_level());
				if (startup_gpu_skipped || !use_gpu_setting) {
					ImGui::TextColored(ImVec4(0.85f, 0.85f, 0.55f, 1.0f), "Active Render Mode: CPU-Only (No GPU shader pipeline active)");
				} else {
					ImGui::TextColored(ImVec4(0.45f, 0.90f, 1.0f, 1.0f), "Active Shader: %s | %s | %s",
						active_prec_str,
						active_opt_str,
						active_arch.empty() ? "Current Build" : active_arch.c_str());
				}
				render_compilation_progress_panel();

				const char* prec_filters[] = {"All Precisions", "FP64 Native", "Double-Single", "FP32 Fast"};
				ImGui::SetNextItemWidth(150.0f);
				ImGui::Combo("##ShaderPrecFilter", &shader_precision_filter_, prec_filters, IM_ARRAYSIZE(prec_filters));
				ImGui::SameLine();
				const char* sort_modes[] = {"Date (Newest)", "Precision", "Compile Time", "Disk Size", "Status"};
				ImGui::SetNextItemWidth(145.0f);
				ImGui::Combo("##ShaderSortMode", &shader_sort_mode_, sort_modes, IM_ARRAYSIZE(sort_modes));
				ImGui::SameLine();
				ImGui::Checkbox("Compatible Only", &shader_compatible_only_);
				ImGui::SameLine();
				if (ImGui::Button("Refresh")) {
					render_pipeline_->refresh_shader_catalog();
				}
				render_setting_tooltip("Rescan disk shader caches and archived versions.");
				ImGui::SameLine();
				if (ImGui::Button("Purge Obsolete")) {
					static_cast<void>(render_pipeline_->purge_obsolete_shaders());
				}
				render_setting_tooltip("Removes unpinned archived entries and caches marked ABI-incompatible, device-incompatible, or corrupted.");

				std::optional<Render::PrecisionMode> filter_opt;
				if (shader_precision_filter_ == 1) filter_opt = Render::PrecisionMode::NativeFloat64;
				else if (shader_precision_filter_ == 2) filter_opt = Render::PrecisionMode::DoubleSingleEmulation;
				else if (shader_precision_filter_ == 3) filter_opt = Render::PrecisionMode::NativeFloat32;

				const auto entries = render_pipeline_->catalog_entries_snapshot(
					filter_opt,
					shader_compatible_only_,
					static_cast<Render::ShaderSortMode>(std::clamp(shader_sort_mode_, 0, 4))
				);

				if (ImGui::BeginTable("##ShaderCatalogTable", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY | ImGuiTableFlags_PadOuterX, ImVec2(0.0f, 220.0f))) {
					ImGui::TableSetupScrollFreeze(0, 1);
					ImGui::TableSetupColumn("Pipeline / Source", ImGuiTableColumnFlags_WidthStretch, 2.0f);
					ImGui::TableSetupColumn("Precision", ImGuiTableColumnFlags_WidthFixed, 106.0f);
					ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, 140.0f);
					ImGui::TableSetupColumn("Est. Time", ImGuiTableColumnFlags_WidthFixed, 84.0f);
					ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 74.0f);
					ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthFixed, 188.0f);
					ImGui::TableHeadersRow();

					for (const auto& entry : entries) {
						ImGui::TableNextRow();
						ImGui::PushID(entry.entry_id.c_str());

						const bool is_failed_entry = (entry.origin == Render::ShaderOrigin::CurrentBuild)
							&& (entry.opt_level == render_pipeline_->active_optimization_level())
							&& render_pipeline_->is_precision_failed(entry.precision);
						const bool is_compiling_this = (entry.origin == Render::ShaderOrigin::CurrentBuild)
							&& (entry.opt_level == render_pipeline_->active_optimization_level())
							&& render_pipeline_->is_compiling_precision(entry.precision);
						const bool is_unavailable = is_failed_entry
							|| entry.status == Render::ShaderCacheStatus::AbiIncompatible
							|| entry.status == Render::ShaderCacheStatus::DeviceIncompatible
							|| entry.status == Render::ShaderCacheStatus::Corrupted
							|| entry.status == Render::ShaderCacheStatus::MissingBinary;

						if (is_unavailable) {
							ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.55f);
						}

						ImGui::TableSetColumnIndex(0);
						if (entry.active) {
							ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.45f, 1.0f), "[ACTIVE]");
							ImGui::SameLine();
						}
						if (entry.origin == Render::ShaderOrigin::CurrentBuild) {
							ImGui::TextUnformatted(Render::shader_optimization_level_label(entry.opt_level));
						} else {
							ImGui::Text("[Archive] %s", entry.label.c_str());
						}
						if (entry.pinned) {
							ImGui::SameLine();
							ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.35f, 1.0f), "[Pinned]");
						}
						if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
							ImGui::SetTooltip("Shader: %s\nOptimization: %s\nSource: %s",
								entry.shader_name.c_str(),
								Render::shader_optimization_level_label(entry.opt_level),
								entry.origin == Render::ShaderOrigin::CurrentBuild ? "Current Build SPIR-V" : entry.entry_id.c_str());
						}

						ImGui::TableSetColumnIndex(1);
						const char* short_prec = (entry.precision == Render::PrecisionMode::NativeFloat64)
							? "FP64 Native"
							: ((entry.precision == Render::PrecisionMode::DoubleSingleEmulation) ? "Double-Single" : "FP32 Fast");
						ImGui::TextUnformatted(short_prec);

						ImGui::TableSetColumnIndex(2);
						ImVec4 st_col(0.8f, 0.8f, 0.8f, 1.0f);
						const char* status_text = Render::ShaderCatalogManager::status_label(entry.status);
						if (is_failed_entry) {
							status_text = "Compilation Failed";
							st_col = ImVec4(1.0f, 0.40f, 0.35f, 1.0f);
						} else if (is_compiling_this) {
							status_text = "Compiling...";
							st_col = ImVec4(1.0f, 0.85f, 0.25f, 1.0f);
						} else if (entry.status == Render::ShaderCacheStatus::WarmCacheReady) {
							status_text = "Warm Cache";
							st_col = ImVec4(0.35f, 0.95f, 0.45f, 1.0f);
						} else if (entry.status == Render::ShaderCacheStatus::ColdCompileRequired) {
							status_text = "Cold Compile";
							st_col = ImVec4(1.0f, 0.80f, 0.30f, 1.0f);
						} else if (is_unavailable) {
							st_col = ImVec4(1.0f, 0.40f, 0.35f, 1.0f);
						}
						ImGui::TextColored(st_col, "%s", status_text);
						if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
							if (is_failed_entry && !fallback_reason.empty()) {
								ImGui::SetTooltip("%s", fallback_reason.c_str());
							} else if (!entry.status_reason.empty()) {
								ImGui::SetTooltip("%s", entry.status_reason.c_str());
							}
						}

						ImGui::TableSetColumnIndex(3);
						if (entry.status == Render::ShaderCacheStatus::WarmCacheReady && entry.warm_load_seconds > 0.0) {
							ImGui::Text("%.2fs warm", entry.warm_load_seconds);
							if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
								ImGui::SetTooltip("Measured warm cache load: %.2f +/- %.2f s (%u runs)",
									entry.warm_load_seconds, entry.warm_uncertainty_seconds, entry.warm_sample_count);
							}
						} else if (entry.cold_compile_seconds > 0.0) {
							ImGui::Text("%.1fs cold", entry.cold_compile_seconds);
							if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
								ImGui::SetTooltip("Measured cold driver compile: %.1f +/- %.1f s (%u runs)",
									entry.cold_compile_seconds, entry.cold_uncertainty_seconds, entry.cold_sample_count);
							}
						} else {
							ImGui::TextDisabled("-");
						}

						ImGui::TableSetColumnIndex(4);
						const uint64_t total_kb = (entry.spirv_bytes + entry.cache_bytes) / 1024ULL;
						if (total_kb >= 1024ULL) {
							ImGui::Text("%.1f MiB", static_cast<double>(total_kb) / 1024.0);
						} else {
							ImGui::Text("%llu KiB", static_cast<unsigned long long>(total_kb));
						}
						if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
							ImGui::SetTooltip("SPIR-V: %llu KiB\nDriver PSO Cache: %llu KiB",
								static_cast<unsigned long long>(entry.spirv_bytes / 1024ULL),
								static_cast<unsigned long long>(entry.cache_bytes / 1024ULL));
						}

						if (is_unavailable) {
							ImGui::PopStyleVar();
						}

						ImGui::TableSetColumnIndex(5);
						const bool can_activate = !is_unavailable && !is_compiling_this && !entry.active;
						if (!can_activate) ImGui::BeginDisabled(true);
						if (ImGui::SmallButton(entry.active ? "Active" : "Activate")) {
							precision_mode_ = static_cast<int>(entry.precision);
							shader_opt_level_ = static_cast<int>(entry.opt_level);
							static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::UseGpuCompute, 1.0)));
							static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::PrecisionMode, static_cast<double>(precision_mode_))));
							std::optional<std::string> arch_opt = (entry.origin == Render::ShaderOrigin::ArchivedVersion) ? std::optional<std::string>(entry.entry_id) : std::nullopt;
							render_pipeline_->switch_shader_pipeline(entry.precision, entry.opt_level, arch_opt);
							if (settings_persist_callback_) settings_persist_callback_();
						}
						if (!can_activate) ImGui::EndDisabled();
						if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
							if (entry.active) ImGui::SetTooltip("This pipeline is currently active.");
							else if (is_compiling_this) ImGui::SetTooltip("Compilation is already in progress.");
							else if (is_unavailable) ImGui::SetTooltip("%s", is_failed_entry ? (fallback_reason.empty() ? "Compilation failed." : fallback_reason.c_str()) : entry.status_reason.c_str());
							else ImGui::SetTooltip("Switch the GPU renderer to this shader pipeline (compiles in background if cold, using CPU fallback meanwhile).");
						}

						if (entry.origin == Render::ShaderOrigin::ArchivedVersion) {
							ImGui::SameLine();
							if (ImGui::SmallButton(entry.pinned ? "Unpin" : "Pin")) {
								static_cast<void>(render_pipeline_->pin_archived_shader(entry.entry_id, !entry.pinned));
							}
							if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
								ImGui::SetTooltip(entry.pinned ? "Unpin this archive so retention cleanup may prune it." : "Pin this archive to protect it from automatic retention cleanup.");
							}
						}

						if (!is_unavailable && entry.origin == Render::ShaderOrigin::CurrentBuild && entry.status == Render::ShaderCacheStatus::WarmCacheReady) {
							ImGui::SameLine();
							if (ImGui::SmallButton("Archive")) {
								static_cast<void>(render_pipeline_->archive_current_shader(entry.precision, entry.opt_level));
								static_cast<void>(render_pipeline_->enforce_shader_retention(static_cast<uint32_t>(shader_retention_limit_)));
							}
							if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
								ImGui::SetTooltip("Save a versioned snapshot of this SPIR-V and warm driver PSO cache.");
							}
						}

						if (!is_unavailable && entry.origin == Render::ShaderOrigin::CurrentBuild && entry.status == Render::ShaderCacheStatus::ColdCompileRequired && entry.opt_level == static_cast<Render::ShaderOptimizationLevel>(shader_opt_level_)) {
							ImGui::SameLine();
							if (is_compiling_this) ImGui::BeginDisabled(true);
							if (ImGui::SmallButton("Precompile")) {
								render_pipeline_->precompile_precision_background(entry.precision);
							}
							if (is_compiling_this) ImGui::EndDisabled();
							if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
								ImGui::SetTooltip(is_compiling_this ? "Compilation already in progress." : "Compile this shader pipeline in the background to warm the driver cache.");
							}
						}

						if (!entry.active && (entry.origin == Render::ShaderOrigin::ArchivedVersion || entry.cache_bytes > 0U)) {
							ImGui::SameLine();
							if (ImGui::SmallButton("Delete")) {
								static_cast<void>(render_pipeline_->delete_catalog_entry(entry.entry_id));
							}
							if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
								ImGui::SetTooltip(entry.origin == Render::ShaderOrigin::ArchivedVersion ? "Delete this archived shader version from disk." : "Delete the cached driver PSO file for this pipeline.");
							}
						}

						ImGui::PopID();
					}
					ImGui::EndTable();
				}
			}
		}

		if (ImGui::CollapsingHeader("Multi-GPU Split Rendering", ImGuiTreeNodeFlags_DefaultOpen)) {
			const uint32_t compat_gpus = (render_pipeline_ != nullptr) ? render_pipeline_->compatible_gpu_count(active_precision) : 0U;
			const bool disable_multi_gpu = !use_gpu || (compat_gpus < 2U);
			if (disable_multi_gpu) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Enable Multi-GPU Split Rendering", &multi_gpu_enabled_)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::MultiGpuEnabled, multi_gpu_enabled_ ? 1.0 : 0.0)));
				if (render_pipeline_ != nullptr) {
					render_pipeline_->set_multi_gpu_enabled(multi_gpu_enabled_);
				}
			}
			if (disable_multi_gpu) {
				ImGui::EndDisabled();
				if (!use_gpu) {
					render_setting_tooltip("Disabled because GPU compute offload is turned off. Requires two compatible Vulkan compute GPUs.");
				} else {
					render_setting_tooltip("Disabled because fewer than 2 Vulkan compute devices supporting the active arithmetic precision were detected.");
				}
			} else {
				render_setting_tooltip("Distributes horizontal frame bands across two Vulkan GPUs in parallel and dynamically balances the row split based on measured per-band execution times.");
			}

			const bool disable_smoothing = disable_multi_gpu || !multi_gpu_enabled_;
			if (disable_smoothing) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::SliderFloat("Load Balance Smoothing", &multi_gpu_load_balance_smoothing_, 0.0f, 0.95f, "%.2f")) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::MultiGpuLoadBalanceSmoothing, static_cast<double>(multi_gpu_load_balance_smoothing_))));
				if (render_pipeline_ != nullptr) {
					render_pipeline_->set_multi_gpu_load_balance_smoothing(static_cast<double>(multi_gpu_load_balance_smoothing_));
				}
			}
			if (disable_smoothing) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because Multi-GPU Split Rendering is inactive or unavailable.");
			} else {
				render_setting_tooltip("Exponential moving average factor for the primary/secondary GPU row split. Lower values react faster to camera changes; 0.75-0.85 avoids frame-to-frame split oscillation.");
			}

			if (render_pipeline_ != nullptr) {
				const bool gpu_ready = render_pipeline_->gpu_compute_available();
				const auto last_tel = render_pipeline_->telemetry();
				ImGui::Separator();
				ImGui::TextColored(gpu_ready ? ImVec4(0.3f, 1.0f, 0.4f, 1.0f) : ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "Primary Compute Device: %s (%u compatible for active precision)", gpu_ready ? "Ready" : "Unavailable", compat_gpus);
				if (last_tel.used_multi_gpu_path) {
					ImGui::TextColored(ImVec4(0.6f, 0.9f, 1.0f, 0.95f), "Multi-GPU Split: %.0f%% / %.0f%% (%.1f ms / %.1f ms)", last_tel.multi_gpu_primary_ratio * 100.0, (1.0 - last_tel.multi_gpu_primary_ratio) * 100.0, last_tel.multi_gpu_primary_ms, last_tel.multi_gpu_secondary_ms);
				}
				if (last_tel.body_tile_total_count > 0) {
					const double coverage_pct = 100.0 * static_cast<double>(last_tel.body_tile_count) / static_cast<double>(last_tel.body_tile_total_count);
					ImGui::TextColored(ImVec4(0.7f, 0.9f, 1.0f, 1.0f), "Body-Covered Screen Tiles: %llu / %llu (%.1f%%)", static_cast<unsigned long long>(last_tel.body_tile_count), static_cast<unsigned long long>(last_tel.body_tile_total_count), coverage_pct);
				}
			}
		}
	}

	void render_traversal_tab() noexcept {
		const auto& p = orchestrator_.parameters();
		const bool gpu_platform_supported = is_gpu_platform_supported();
		const bool startup_gpu_skipped = is_startup_gpu_skipped();
		const bool use_gpu = p.use_gpu_compute && !startup_gpu_skipped;

		if (ImGui::CollapsingHeader("Geodesic Step Control & Space-Skipping", ImGuiTreeNodeFlags_DefaultOpen)) {
			const char* step_controllers[] = {
				"Standard (Classic Integral Controller)",
				"PI-30 (Proportional-Integral, Stabilized)",
				"PID-42 (Proportional-Integral-Derivative)"
			};
			if (ImGui::Combo("Geodesic Step Controller", &step_controller_mode_, step_controllers, IM_ARRAYSIZE(step_controllers))) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::StepControllerMode, static_cast<double>(step_controller_mode_))));
			}
			render_setting_tooltip("Adaptive step-size regulation strategy for RK45, Cash-Karp, and Vernier 9(8) integrators. PI-30 and PID-42 damp step oscillations near steep curvature gradients, reducing rejected steps.");

			if (slider_float_with_input("Far-Field Step Multiplier", &far_field_step_scale_, 1.0f, 15.0f, "%.2fx")) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::FarFieldStepScale, static_cast<double>(far_field_step_scale_))));
			}
			render_setting_tooltip("Progressively enlarges integration steps beyond ~20 Schwarzschild radii where curvature is weak [1.0x .. 15.0x].");
			render_hint_text("1.00x disables far-field acceleration. Higher multipliers (4x-15x) substantially reduce iteration counts on escaping rays with negligible weak-field error.");

			if (slider_float_with_input("Polar Step Damping Strength", &pole_guard_precision_, 0.01f, 10.0f, "%.2f")) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::PoleGuardPrecisionScale, static_cast<double>(pole_guard_precision_))));
			}
			render_setting_tooltip(
				"Adjusts step-size damping near coordinate poles (theta near 0 or pi) for rotating and charged metrics [0.01 .. 10.0].\n"
				"Lower values tighten steps near the polar axis to eliminate pole-crossing artifacts; higher values relax damping for speed when the camera is not looking along the spin axis."
			);

			bool space_skip_enabled_ui = p.space_skipping_enabled;
			if (ImGui::Checkbox("Enable Adaptive Space-Skipping", &space_skip_enabled_ui)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SpaceSkippingEnabled, space_skip_enabled_ui ? 1.0 : 0.0)));
			}
			render_setting_tooltip(
				"Analytically leaps rays across the weak-field outer zone using ray-sphere geometry plus first-order gravitational deflection instead of stepping the ODE integrator.\n"
				"Automatically bypassed when subsidiary black holes or dark matter lensing are active."
			);

			const double m = std::max(p.mass, 1e-4);
			const bool has_disk = orchestrator_.has_primary_black_hole() && p.primary_disk.enabled;
			const double disk_outer_m = has_disk ? std::max(static_cast<double>(p.primary_disk.outer_radius_mass_units), 1.05) : 0.0;
			const double effective_floor_m = has_disk ? (disk_outer_m * 1.05) : 4.0;
			float space_skip_radius_ui = static_cast<float>(p.space_skip_radius_scale);

			if (!space_skip_enabled_ui) {
				ImGui::BeginDisabled(true);
			}
			if (slider_float_with_input("Space Skip Radius (M units)", &space_skip_radius_ui, 5.0f, 1000.0f, "%.1f M", &space_skip_radius_log_mode_, 5.0f, 1000.0f)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SpaceSkipRadiusScale, static_cast<double>(space_skip_radius_ui))));
				persist_ui_state();
			} else if (ImGui::IsItemDeactivatedAfterEdit()) {
				persist_ui_state();
			}
			if (!space_skip_enabled_ui) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because 'Enable Adaptive Space-Skipping' is off. Enable space-skipping above to configure the boundary radius.");
			} else {
				render_setting_tooltip("Outer boundary radius in central mass units M beyond which rays leap analytically [5.0 .. 1000.0 M].");
			}
			const double effective_radius_m = std::max(static_cast<double>(space_skip_radius_ui), effective_floor_m);
			ImGui::TextDisabled("Effective Skip Boundary: %.1f M (%.2f sim units; %s floor: %.1f M)", effective_radius_m, effective_radius_m * m, has_disk ? "disk" : "horizon", effective_floor_m);
			render_hint_text("The engine clamps the active boundary above 1.05x the accretion disk outer edge or 2x the horizon radius so visible structures are never skipped. Values around 80-200 M balance strong-field accuracy and outer-zone speedup.");
		}

		if (ImGui::CollapsingHeader("Tile & Spectral Precomputation", ImGuiTreeNodeFlags_DefaultOpen)) {
			const bool prepass_disk_active = orchestrator_.has_primary_black_hole() && p.primary_disk.enabled;
			if (prepass_disk_active) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Adaptive Tile Sky Prepass", &adaptive_tile_prepass_enabled_)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::AdaptiveTilePrepassEnabled, adaptive_tile_prepass_enabled_ ? 1.0 : 0.0)));
			}
			if (prepass_disk_active) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled while the primary accretion disk is active. Classifies 32x32 tiles via corner and center rays, filling pure far-field sky tiles with analytic weak-field deflection.");
			} else {
				render_setting_tooltip("Classifies 32x32 tiles via corner and center rays across CPU and Vulkan GPU pipelines, filling pure far-field sky tiles with first-order analytic weak-field deflection instead of running full geodesic integration.");
			}

			const bool disable_prepass_params = prepass_disk_active || !adaptive_tile_prepass_enabled_;
			if (disable_prepass_params) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::SliderFloat("Prepass Distance Threshold (r_h)", &prepass_distance_threshold_rh_, 20.0f, 2000.0f, "%.0f r_h")) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::PrepassDistanceThresholdRh, static_cast<double>(prepass_distance_threshold_rh_))));
			}
			if (disable_prepass_params) {
				render_setting_tooltip(prepass_disk_active ? "Disabled while the primary accretion disk is active." : "Disabled because 'Adaptive Tile Sky Prepass' is off.");
			} else {
				render_setting_tooltip("Minimum observer radial distance (in horizon radii r_h) required before tile prepass skipping activates.");
			}

			if (ImGui::SliderFloat("Prepass Impact Margin (r_h)", &prepass_impact_margin_rh_, 20.0f, 2000.0f, "%.0f r_h")) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::PrepassImpactMarginRh, static_cast<double>(prepass_impact_margin_rh_))));
			}
			if (disable_prepass_params) {
				ImGui::EndDisabled();
				render_setting_tooltip(prepass_disk_active ? "Disabled while the primary accretion disk is active." : "Disabled because 'Adaptive Tile Sky Prepass' is off.");
			} else {
				render_setting_tooltip("Minimum impact parameter (in r_h) across all four tile corners and center required to classify a tile as pure far-field sky. Higher values keep more tiles around the shadow on full integration.");
			}

			if (ImGui::Checkbox("Enable Blackbody Spectral LUT", &spectral_lut_enabled_)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SpectralLutEnabled, spectral_lut_enabled_ ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Precomputes a logarithmically indexed CIE 1931 blackbody RGB lookup table over [300 K, 400000 K], replacing 33-wavelength Planck integration with 2-point linear interpolation on CPU and GPU.");

			if (!spectral_lut_enabled_) {
				ImGui::BeginDisabled(true);
			}
			const char* lut_sizes[] = {
				"128 Entries (2 KiB)",
				"256 Entries (4 KiB)",
				"512 Entries (8 KiB)",
				"1024 Entries (16 KiB)",
				"2048 Entries (32 KiB)",
				"4096 Entries (64 KiB)"
			};
			int lut_idx = 3;
			for (size_t i = 0; i < Render::AccretionDiskModel::kSpectralLutSizes.size(); ++i) {
				if (static_cast<int>(Render::AccretionDiskModel::kSpectralLutSizes[i]) == spectral_lut_size_) {
					lut_idx = static_cast<int>(i);
					break;
				}
			}
			if (ImGui::Combo("Spectral LUT Resolution", &lut_idx, lut_sizes, IM_ARRAYSIZE(lut_sizes))) {
				preset_idx_ = 6;
				spectral_lut_size_ = static_cast<int>(Render::AccretionDiskModel::kSpectralLutSizes[static_cast<size_t>(std::clamp(lut_idx, 0, 5))]);
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SpectralLutSize, static_cast<double>(spectral_lut_size_))));
			}
			if (!spectral_lut_enabled_) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because 'Enable Blackbody Spectral LUT' is off.");
			} else {
				render_setting_tooltip("Number of logarithmically spaced temperature entries in the blackbody lookup table. 1024 entries (16 KiB) balances spectral accuracy and L1 cache footprint.");
			}

			const bool sky_cache_disabled = !p.sky.enabled || p.sky_background_source != 0U || p.sky.dynamic_motion;
			if (sky_cache_disabled) {
				ImGui::BeginDisabled(true);
			}
			bool sky_cache_enabled_ui = p.sky_cache_enabled;
			if (ImGui::Checkbox("Enable Procedural Sky Cache", &sky_cache_enabled_ui)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SkyCacheEnabled, sky_cache_enabled_ui ? 1.0 : 0.0)));
			}
			if (sky_cache_disabled) {
				ImGui::EndDisabled();
			}
			if (!p.sky.enabled) {
				render_setting_tooltip("Disabled because skybox rendering is turned off.");
			} else if (p.sky_background_source != 0U) {
				render_setting_tooltip("Disabled because an external sky panorama is active instead of the procedural sky.");
			} else if (p.sky.dynamic_motion) {
				render_setting_tooltip("Disabled because Dynamic Stellar & Nebular Micro-Motion is enabled, which changes the sky every frame.");
			} else {
				render_setting_tooltip("Pre-bakes static procedural sky layers into an HDR RGBA16F equirectangular texture whenever sky parameters or seed change, replacing per-ray procedural evaluation with bilinear sampling across CPU and GPU.");
			}

			const bool disable_sky_cache_res = sky_cache_disabled || !sky_cache_enabled_ui;
			if (disable_sky_cache_res) {
				ImGui::BeginDisabled(true);
			}
			const char* sky_cache_resolutions[] = {
				"1K (1024x512, 4 MiB)",
				"2K (2048x1024, 16 MiB)",
				"4K (4096x2048, 64 MiB)",
				"8K (8192x4096, 256 MiB)"
			};
			int sky_cache_res_idx = static_cast<int>(std::min(p.sky_cache_resolution, 3U));
			if (ImGui::Combo("Sky Cache Resolution", &sky_cache_res_idx, sky_cache_resolutions, IM_ARRAYSIZE(sky_cache_resolutions))) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SkyCacheResolution, static_cast<double>(sky_cache_res_idx))));
			}
			if (disable_sky_cache_res) {
				ImGui::EndDisabled();
				render_setting_tooltip(sky_cache_disabled ? "Disabled because the Procedural Sky Cache is unavailable for the current sky configuration." : "Disabled because 'Enable Procedural Sky Cache' is off.");
			} else {
				render_setting_tooltip("Resolution of the pre-baked HDR equirectangular sky texture. Higher resolutions keep stars sharper at narrow FOV at the cost of bake time and VRAM/RAM.");
			}
			if (!sky_cache_disabled && sky_cache_enabled_ui && Render::ProceduralSkyCache::instance().is_baking()) {
				ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "Baking procedural sky cache...");
			}
		}

		if (ImGui::CollapsingHeader("3D Body & Metric Solvers", ImGuiTreeNodeFlags_DefaultOpen)) {
			const bool body_raytracing_active = ((p.visual_overlays_flags & Render::RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U)
				&& (orchestrator_.nbody_system().body_count() > 0U);
			if (!body_raytracing_active) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Enable 3D Body Spatial BVH", &body_bvh_enabled_)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::BodyBvhEnabled, body_bvh_enabled_ ? 1.0 : 0.0)));
			}
			if (!body_raytracing_active) {
				render_setting_tooltip("Disabled because 3D body raytracing is turned off or the body catalog is empty.");
			} else {
				render_setting_tooltip("Constructs a flat binary AABB BVH and radial shell bounds for 3D body intersections and shadow rays across CPU and Vulkan GPU pipelines.");
			}

			const bool disable_bvh_min = !body_raytracing_active || !body_bvh_enabled_;
			if (disable_bvh_min && body_raytracing_active) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::SliderInt("BVH Minimum Body Count", &body_bvh_min_bodies_, 4, 64)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::BodyBvhMinBodies, static_cast<double>(body_bvh_min_bodies_))));
			}
			if (!body_raytracing_active || disable_bvh_min) {
				ImGui::EndDisabled();
				render_setting_tooltip(!body_raytracing_active ? "Disabled because 3D body raytracing is turned off or the body catalog is empty." : "Disabled because 'Enable 3D Body Spatial BVH' is off.");
			} else {
				render_setting_tooltip("Body count threshold above which a flat binary AABB BVH is built. Below this count, direct linear iteration is faster than BVH traversal.");
			}

			const auto active_precision = active_precision_enum();
			const bool gpu_analytic_active = (render_pipeline_ != nullptr)
				&& use_gpu
				&& gpu_platform_supported
				&& render_pipeline_->gpu_compute_enabled()
				&& !render_pipeline_->is_precision_failed(active_precision)
				&& render_pipeline_->gpu_compute_available()
				&& render_pipeline_->gpu_path_supported(orchestrator_.build_gpu_push_constants(), orchestrator_.nbody_system().body_count());
			if (gpu_analytic_active) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Analytic Christoffel Solvers (CPU)", &cpu_analytic_christoffel_)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::CpuAnalyticChristoffel, cpu_analytic_christoffel_ ? 1.0 : 0.0)));
			}
			if (gpu_analytic_active) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because Vulkan GPU compute is currently handling the scene (GPU shaders always use analytic derivatives).");
			} else {
				render_setting_tooltip("Uses closed-form analytic Christoffel connections on CPU for Kerr-Newman and spherical spacetimes (LTB, Vaidya, Eddington-Finkelstein, Painleve-Gullstrand, TeVeS) instead of 8th-order finite differences.");
			}
		}

		if (ImGui::CollapsingHeader("Complex 3D Geometry Rendering", ImGuiTreeNodeFlags_DefaultOpen)) {
			const char* complex_modes[] = {
				"Auto LOD (Distance Adaptive)",
				"Full Detail Raymarch / BVH",
				"Fast Proxy",
				"Bounding Ellipsoid"
			};
			int c_mode = static_cast<int>(std::min(p.complex_render_mode, 3U));
			if (ImGui::Combo("Complex Render Mode", &c_mode, complex_modes, IM_ARRAYSIZE(complex_modes))) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ComplexRenderMode, static_cast<double>(c_mode))));
			}
			render_setting_tooltip("Global rendering mode for all complex 3D bodies. Auto LOD switches between full detail, fast proxy, and bounding ellipsoid based on screen pixel coverage.");

			const char* normal_qualities[] = {
				"High (Central Differences)",
				"Medium (Tetrahedral)",
				"Low (Radial Analytic)"
			};
			int n_qual = static_cast<int>(std::min(p.complex_normal_quality, 2U));
			if (ImGui::Combo("Complex Normal Quality", &n_qual, normal_qualities, IM_ARRAYSIZE(normal_qualities))) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ComplexNormalQuality, static_cast<double>(n_qual))));
			}
			render_setting_tooltip("Surface normal evaluation quality for procedural complex 3D bodies.");

			int c_steps = static_cast<int>(std::clamp(p.complex_max_raymarch_steps, 8U, 32U));
			if (ImGui::SliderInt("Complex Max Raymarch Steps", &c_steps, 8, 32)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ComplexMaxRaymarchSteps, static_cast<double>(c_steps))));
			}
			render_setting_tooltip("Maximum sphere-tracing iterations per ray for procedural complex 3D bodies.");

			float c_relax = static_cast<float>(p.complex_step_relaxation);
			if (slider_float_with_input("Complex Step Relaxation", &c_relax, 0.2f, 1.0f, "%.2f")) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ComplexStepRelaxation, static_cast<double>(c_relax))));
			}
			render_setting_tooltip("Relaxation factor applied to SDF raymarch steps. Lower values prevent overstepping on steep displacements.");

			float c_eps = static_cast<float>(p.complex_hit_epsilon);
			if (slider_float_with_input("Complex Surface Hit Epsilon", &c_eps, 0.0002f, 0.02f, "%.4f")) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ComplexHitEpsilon, static_cast<double>(c_eps))));
			}
			render_setting_tooltip("Surface distance threshold for SDF raymarch termination.");

			if (c_mode == 0) {
				int full_px = static_cast<int>(p.complex_lod_full_pixel_threshold);
				if (ImGui::SliderInt("Complex Full-Detail LOD (px)", &full_px, 4, 128)) {
					preset_idx_ = 6;
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ComplexLodFullPixelThreshold, static_cast<double>(full_px))));
				}
				int proxy_px = static_cast<int>(p.complex_lod_proxy_pixel_threshold);
				if (ImGui::SliderInt("Complex Ellipsoid Fallback (px)", &proxy_px, 1, 48)) {
					preset_idx_ = 6;
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ComplexLodProxyPixelThreshold, static_cast<double>(proxy_px))));
				}
			}

			bool c_shadows = p.complex_cast_shadows;
			if (ImGui::Checkbox("Cast Complex Shadows", &c_shadows)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ComplexCastShadows, c_shadows ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Enables shadow casting for complex 3D bodies.");
		}
	}

	void render_display_cpu_tab() noexcept {
		const auto& p = orchestrator_.parameters();

		if (ImGui::CollapsingHeader("Sub-Sampled Rendering (Mutually Exclusive)", ImGuiTreeNodeFlags_DefaultOpen)) {
			const bool disable_interlace = (reconstruction_mode_ != 0);
			if (disable_interlace) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Enable Interlaced Rendering (Alternating Scanlines)", &interlace_enabled_)) {
				preset_idx_ = 6;
				if (interlace_enabled_) {
					reconstruction_mode_ = 0;
					if (render_pipeline_ != nullptr) {
						render_pipeline_->set_reconstruction_config(0U, static_cast<double>(discontinuity_blend_threshold_));
					}
				}
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::InterlaceRenderingEnabled, interlace_enabled_ ? 1.0 : 0.0)));
			}
			if (disable_interlace) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because Checkerboard Reconstruction is active. Disable Reconstruction Mode (set to Off) to use Interlaced Rendering.");
			} else {
				render_setting_tooltip("Traces only alternating scanlines per frame on CPU, roughly halving geodesic integration cost. Forces the CPU path because Vulkan GPU compute requires full-frame scanlines.");
			}

			const bool disable_reconstruction = interlace_enabled_;
			if (disable_reconstruction) {
				ImGui::BeginDisabled(true);
			}
			const char* reconstruction_modes[] = {
				"Off (Native 1:1)",
				"Checkerboard 2x (Alternating)",
				"Temporal Reprojection + Checkerboard"
			};
			if (ImGui::Combo("Reconstruction Mode", &reconstruction_mode_, reconstruction_modes, IM_ARRAYSIZE(reconstruction_modes))) {
				preset_idx_ = 6;
				if (reconstruction_mode_ != 0) {
					interlace_enabled_ = false;
				}
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ReconstructionMode, static_cast<double>(reconstruction_mode_))));
				if (render_pipeline_ != nullptr) {
					render_pipeline_->set_reconstruction_config(static_cast<uint32_t>(reconstruction_mode_), static_cast<double>(discontinuity_blend_threshold_));
				}
			}
			if (disable_reconstruction) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because Interlaced Rendering is active. Disable Interlaced Rendering above to use Checkerboard Reconstruction.");
			} else {
				render_setting_tooltip("Renders a 2x alternating checkerboard pattern and reconstructs missing pixels via edge-aware spatial interpolation or temporal camera reprojection across CPU and GPU pipelines. Automatically disabled during offline captures.");
			}

			const bool disable_threshold = disable_reconstruction || (reconstruction_mode_ == 0);
			if (disable_threshold) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::SliderFloat("Discontinuity Blend Threshold", &discontinuity_blend_threshold_, 0.01f, 2.0f, "%.2f")) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::DiscontinuityBlendThreshold, static_cast<double>(discontinuity_blend_threshold_))));
				if (render_pipeline_ != nullptr) {
					render_pipeline_->set_reconstruction_config(static_cast<uint32_t>(reconstruction_mode_), static_cast<double>(discontinuity_blend_threshold_));
				}
			}
			if (disable_threshold) {
				ImGui::EndDisabled();
				render_setting_tooltip(disable_reconstruction ? "Disabled while Interlaced Rendering is active." : "Disabled because Reconstruction Mode is set to Off (Native 1:1).");
			} else {
				render_setting_tooltip("Luminance difference threshold above which reconstruction favors edge-directed spatial interpolation over temporal blending. Lower values (0.05-0.15) suppress ghosting at sharp edges; higher values blend more smoothly.");
			}
		}

		if (ImGui::CollapsingHeader("Presentation, Filtering & Texture Upload", ImGuiTreeNodeFlags_DefaultOpen)) {
			render_pixel_filter_editor(orchestrator_);

			if (ImGui::Checkbox("GPU Presentation Color Grading", &gpu_post_processing_enabled_)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::GpuPostProcessingEnabled, gpu_post_processing_enabled_ ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Executes post-processing color grading (contrast, saturation, lift, gamma, gain, highlights, shadows, vignette) in the OpenGL presentation shader instead of on the CPU UI thread. Offline captures always use the deterministic CPU path.");

			bool force_tex_realloc = (p.visual_overlays_flags & Render::RenderFlags::FORCE_TEXTURE_REALLOCATION) != 0U;
			if (ImGui::Checkbox("Force GPU Texture Storage Reallocation (glTexImage2D)", &force_tex_realloc)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ForceTextureReallocation, force_tex_realloc ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Reallocates OpenGL texture storage each frame via glTexImage2D instead of in-place glTexSubImage2D updates. Useful only for diagnosing driver synchronization issues.");

			if (force_tex_realloc) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Async OpenGL PBO Streaming", &async_pbo_streaming_enabled_)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::AsyncPboStreamingEnabled, async_pbo_streaming_enabled_ ? 1.0 : 0.0)));
			}
			if (force_tex_realloc) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because 'Force GPU Texture Storage Reallocation' is enabled.");
			} else {
				render_setting_tooltip("Streams viewport texture uploads asynchronously through an OpenGL Pixel Buffer Object ring using non-blocking buffer mapping, reducing driver stalls during high-resolution refreshes.");
			}

			const bool disable_pbo_depth = force_tex_realloc || !async_pbo_streaming_enabled_;
			if (disable_pbo_depth) {
				ImGui::BeginDisabled(true);
			}
			const char* ring_depths[] = {
				"2 Buffers (Double Buffering)",
				"3 Buffers (Triple Buffering)"
			};
			int depth_idx = (async_pbo_ring_depth_ == 3) ? 1 : 0;
			if (ImGui::Combo("PBO Ring Depth", &depth_idx, ring_depths, IM_ARRAYSIZE(ring_depths))) {
				preset_idx_ = 6;
				async_pbo_ring_depth_ = (depth_idx == 1) ? 3 : 2;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::AsyncPboRingDepth, static_cast<double>(async_pbo_ring_depth_))));
			}
			if (disable_pbo_depth) {
				ImGui::EndDisabled();
				render_setting_tooltip(force_tex_realloc ? "Disabled because 'Force GPU Texture Storage Reallocation' is enabled." : "Disabled because 'Async OpenGL PBO Streaming' is off.");
			} else {
				render_setting_tooltip("Number of Pixel Buffer Objects in the DMA upload ring. Double buffering minimizes memory; triple buffering adds headroom against driver pipeline stalls.");
			}
		}

		if (ImGui::CollapsingHeader("CPU Execution & Motion Adaptation", ImGuiTreeNodeFlags_DefaultOpen)) {
			bool use_simd = !(p.visual_overlays_flags & Render::RenderFlags::USE_SCALAR_PIPELINE);
			if (ImGui::Checkbox("SIMD Vector Geodesic Bundles (4x Lanes)", &use_simd)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SimdPipelineEnabled, use_simd ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Executes null-geodesic RK4 integration across 4 parallel SIMD lanes per CPU thread for standard Schwarzschild and flat rays. Exact Kerr/charged metrics, subsidiary sources, dark matter lensing, jets, and HydroDisk automatically use the scalar pipeline.");

			bool use_pool = !(p.visual_overlays_flags & Render::RenderFlags::USE_PER_FRAME_THREADS);
			if (ImGui::Checkbox("Persistent Thread Pool Work Distribution", &use_pool)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::PersistentThreadPoolEnabled, use_pool ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Reuses a persistent worker thread pool across frames to eliminate per-frame OS thread creation overhead.");

			bool use_tiling = (p.visual_overlays_flags & Render::RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
			if (ImGui::Checkbox("Tiled Work Distribution (32x32 Tiles)", &use_tiling)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::WorkDistributionMode, use_tiling ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Partitions the CPU render into 32x32 pixel tiles for better cache locality and work-stealing load balance compared to horizontal scanline slices.");

			ImGui::Separator();
			const auto send_motion_custom = [this](const char* name, double value) noexcept {
				Orchestrator::Command cmd{};
				cmd.type = Orchestrator::CommandType::SetParam;
				cmd.param_type = Orchestrator::ParameterType::Custom;
				cmd.numeric_value = value;
				std::snprintf(cmd.custom_param_name, sizeof(cmd.custom_param_name), "%s", name);
				static_cast<void>(orchestrator_.enqueue_command(cmd));
				orchestrator_.set_physical_param(Orchestrator::ParameterType::Custom, value, name);
				persist_motion_settings();
			};

			const char* motion_modes[] = {
				"Disabled (Always Full Quality)",
				"Automatic (Scaled Relative to Base Quality)",
				"Fixed Value",
				"Schematic View During Motion",
				"Intelligent Adaptive (Fluid & Stable)"
			};
			if (ImGui::Combo("Camera Motion Quality Mode", &motion_quality_mode_, motion_modes, IM_ARRAYSIZE(motion_modes))) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::MotionQualityMode, static_cast<double>(motion_quality_mode_))));
			}
			render_setting_tooltip(
				"Controls rendering strategy while navigating the camera.\n"
				"Schematic View During Motion switches the viewport to the real-time schematic overlay while moving and restores raytracing when settled.\n"
				"Intelligent Adaptive regulates resolution, step budget, and checkerboard reconstruction with hysteresis smoothing to keep motion fluid without quality flicker."
			);

			if (motion_quality_mode_ == static_cast<int>(Orchestrator::MotionQualityMode::Fixed)) {
				if (ImGui::SliderFloat("Motion Render Scale", &motion_quality_scale_, 0.05f, 2.0f, "%.2fx")) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::MotionQualityScale, static_cast<double>(motion_quality_scale_))));
				}
				render_setting_tooltip("Fixed internal resolution scale multiplier used strictly during active camera movement.");
			} else if (motion_quality_mode_ == static_cast<int>(Orchestrator::MotionQualityMode::Schematic)) {
				if (ImGui::SliderFloat("Motion Settle Delay (ms)", &motion_settle_delay_ms_, 0.0f, 1000.0f, "%.0f ms")) {
					send_motion_custom("motion_settle_delay_ms", static_cast<double>(motion_settle_delay_ms_));
				}
				render_setting_tooltip("Hold duration after camera movement stops before restoring full raytraced rendering, preventing flicker between consecutive inputs.");
				const auto& m_out = orchestrator_.motion_controller().last_output();
				ImGui::TextColored(m_out.schematic_active ? ImVec4(0.45f, 0.85f, 1.0f, 1.0f) : ImVec4(0.65f, 0.85f, 0.65f, 1.0f),
					"Motion State: %s | Viewport Mode: %s",
					Render::camera_motion_phase_name(m_out.phase),
					m_out.schematic_active ? "Schematic Active" : "Raytraced");
			} else if (motion_quality_mode_ == static_cast<int>(Orchestrator::MotionQualityMode::IntelligentAdaptive)) {
				if (ImGui::SliderFloat("Motion Target Frame Rate", &motion_target_fps_, 15.0f, 240.0f, "%.0f FPS")) {
					send_motion_custom("motion_target_fps", static_cast<double>(motion_target_fps_));
				}
				render_setting_tooltip("Target frame rate during camera movement. The controller adapts quality only when smoothed frame time leaves the stability deadband around this target.");

				if (ImGui::SliderFloat("Minimum Relative Scale", &motion_min_scale_, 0.10f, 1.00f, "%.2fx")) {
					if (motion_max_scale_ < motion_min_scale_) {
						motion_max_scale_ = motion_min_scale_;
					}
					send_motion_custom("motion_min_scale", static_cast<double>(motion_min_scale_));
				}
				render_setting_tooltip("Lower bound on relative resolution scale during heavy motion. Higher floors (0.45-0.65) keep moving renders crisp and clean.");

				if (ImGui::SliderFloat("Maximum Relative Scale", &motion_max_scale_, 0.25f, 1.00f, "%.2fx")) {
					if (motion_min_scale_ > motion_max_scale_) {
						motion_min_scale_ = motion_max_scale_;
					}
					send_motion_custom("motion_max_scale", static_cast<double>(motion_max_scale_));
				}
				render_setting_tooltip("Upper bound on relative resolution scale during active motion.");

				if (ImGui::SliderFloat("Stability & Hysteresis Smoothing", &motion_stability_smoothing_, 0.00f, 0.98f, "%.2f")) {
					send_motion_custom("motion_stability_smoothing", static_cast<double>(motion_stability_smoothing_));
				}
				render_setting_tooltip("Controls temporal damping of frame-time measurements and scale transitions. Higher values (0.80-0.92) eliminate visible quality oscillation.");

				if (ImGui::SliderFloat("Motion Step Budget Scale", &motion_step_budget_scale_, 0.20f, 1.00f, "%.2fx")) {
					send_motion_custom("motion_step_budget_scale", static_cast<double>(motion_step_budget_scale_));
				}
				render_setting_tooltip("Minimum geodesic step-budget multiplier used during high-load camera motion to accelerate photon-sphere and disk rays while preserving spatial sharpness.");

				if (ImGui::SliderFloat("Motion Settle Delay (ms)", &motion_settle_delay_ms_, 0.0f, 1000.0f, "%.0f ms")) {
					send_motion_custom("motion_settle_delay_ms", static_cast<double>(motion_settle_delay_ms_));
				}
				render_setting_tooltip("Duration after camera movement stops before smoothly ramping quality back to full resolution.");

				if (ImGui::SliderFloat("Quality Recovery Speed", &motion_recovery_rate_, 0.5f, 10.0f, "%.1fx")) {
					send_motion_custom("motion_recovery_rate", static_cast<double>(motion_recovery_rate_));
				}
				render_setting_tooltip("Speed at which resolution and step budget ramp back to 1.00x after settling, avoiding jarring quality pops.");

				if (interlace_enabled_) {
					ImGui::BeginDisabled(true);
				}
				if (ImGui::Checkbox("Prefer Checkerboard 2x During Motion", &motion_prefer_checkerboard_)) {
					send_motion_custom("motion_prefer_checkerboard", motion_prefer_checkerboard_ ? 1.0 : 0.0);
				}
				if (interlace_enabled_) {
					ImGui::EndDisabled();
					render_setting_tooltip("Disabled because Interlaced Rendering is active.");
				} else {
					render_setting_tooltip("Engages 2x checkerboard temporal reconstruction under load before lowering spatial resolution, preserving sharp edges and clean silhouettes during motion.");
				}

				const auto& m_out = orchestrator_.motion_controller().last_output();
				ImGui::TextColored(ImVec4(0.45f, 0.90f, 1.0f, 1.0f),
					"Motion State: %s | Scale: %.2fx (%.0f%%) | Steps: %u | Smoothed: %.1f FPS",
					Render::camera_motion_phase_name(m_out.phase),
					m_out.effective_resolution_scale,
					m_out.relative_resolution_scale * 100.0,
					m_out.effective_max_ray_steps,
					m_out.smoothed_fps);
			}

			bool motion_live_refresh = p.camera_motion_live_refresh;
			if (ImGui::Checkbox("Live Refresh While Camera Moves", &motion_live_refresh)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::CameraMotionLiveRefresh, motion_live_refresh ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Allows the active render frame to finish before starting the latest camera pose instead of cancelling on every pose change, keeping motion visually continuous.");
		}
	}

	void render_diagnostics_tuner_tab() noexcept {
		if (ImGui::CollapsingHeader("UI Ray Probe & Diagnostics", ImGuiTreeNodeFlags_DefaultOpen)) {
			if (ImGui::Checkbox("Async Background Ray Probe & Diagnostics", &async_ui_diagnostics_)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::AsyncUiDiagnostics, async_ui_diagnostics_ ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Offloads UI geodesic ray probing and curvature invariant evaluations to a background worker thread so hovering the viewport never stalls the UI thread.");

			if (ImGui::Checkbox("Unlimited Diagnostics Update Rate", &diagnostics_unlimited_rate_)) {
				const double rate = diagnostics_unlimited_rate_ ? 0.0 : static_cast<double>(std::clamp(diagnostics_update_rate_hz_, 1.0f, 60.0f));
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::DiagnosticsUpdateRateHz, rate)));
			}
			render_setting_tooltip("Updates telemetry and curvature diagnostics on every UI frame without rate limiting.");

			if (diagnostics_unlimited_rate_) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::SliderFloat("Diagnostics Update Rate (Hz)", &diagnostics_update_rate_hz_, 1.0f, 60.0f, "%.0f Hz")) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::DiagnosticsUpdateRateHz, static_cast<double>(diagnostics_update_rate_hz_))));
			}
			if (diagnostics_unlimited_rate_) {
				ImGui::EndDisabled();
				render_setting_tooltip("Disabled because 'Unlimited Diagnostics Update Rate' is enabled.");
			} else {
				render_setting_tooltip("Maximum frequency at which Telemetry and Curvature Diagnostics recompute spacetime invariants and radial profiles.");
			}

			if (ImGui::SliderInt("Rolling Average Frame Window", &rolling_average_frame_count_, 2, 120, "%d frames")) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::RollingAverageFrameCount, static_cast<double>(rolling_average_frame_count_))));
			}
			render_setting_tooltip("Number of recent frame times averaged for the HUD Frame Time / FPS readout.");

			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1.0f), "Memory & Task Scheduler Telemetry:");
			ImGui::Text("Master Task Queue Capacity: 1024 commands");
			ImGui::Text("Commands Processed:         %llu", static_cast<unsigned long long>(orchestrator_.total_commands_processed()));
			ImGui::Text("Cache Line Alignment:       64 / 128 Bytes");
			ImGui::Text("Deterministic Seed Source:  PCG64 Explicit Engine");
		}

		if (ImGui::CollapsingHeader("Hardware Optimal Auto-Tuner", ImGuiTreeNodeFlags_DefaultOpen)) {
			render_auto_tuner_settings_section(orchestrator_, render_pipeline_, performance_analysis_open_state_, settings_persist_callback_);
		}
	}
};

}
