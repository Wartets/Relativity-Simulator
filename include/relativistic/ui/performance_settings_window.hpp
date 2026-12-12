#pragma once

#include <imgui.h>
#include "relativistic/orchestrator/command.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/render/geodesic_compute_pipeline.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/skybox/skybox_cache.hpp"
#include "relativistic/ui/performance_tuner_ui.hpp"
#include "relativistic/ui/utils/compatibility_notes.hpp"
#include "relativistic/ui/utils/numeric_slider_utils.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include "relativistic/ui/viewport/viewport_display_editor.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>

namespace Relativistic::UI {

class PerformanceSettingsWindow {
private:
	bool is_open_{true};
	Orchestrator::SimulationOrchestrator<1024>& orchestrator_;
	Render::GeodesicComputePipeline* render_pipeline_{nullptr};
	bool* performance_analysis_open_state_{nullptr};

	int preset_idx_{2};
	float res_scale_{1.0f};
	int ray_steps_{2048};
	bool ray_steps_log_mode_{false};
	int precision_mode_{0};
	bool cpu_fallback_during_compile_{true};
	bool enable_dynamic_resolution_{false};
	float target_framerate_{60.0f};
	uint64_t last_synced_version_{0};
	int motion_quality_mode_{1};
	float motion_quality_scale_{0.65f};
	int step_controller_mode_{1};
	float pole_guard_precision_{0.7f};
	float far_field_step_scale_{1.0f};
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
	bool* reload_performance_on_next_session_{nullptr};
	std::function<void()> settings_persist_callback_{};

public:
	explicit PerformanceSettingsWindow(Orchestrator::SimulationOrchestrator<1024>& orchestrator)
		: orchestrator_(orchestrator) {
		sync_from_orchestrator();
	}

	[[nodiscard]] bool& open_state() noexcept {
		return is_open_;
	}

	void attach_render_pipeline(Render::GeodesicComputePipeline& pipeline) noexcept {
		render_pipeline_ = &pipeline;
		render_pipeline_->set_cpu_fallback_during_compile(cpu_fallback_during_compile_);
	}

	void attach_performance_analysis_window(bool& open_state_ref) noexcept {
		performance_analysis_open_state_ = &open_state_ref;
	}

	void attach_reload_performance_flag(bool& flag) noexcept {
		reload_performance_on_next_session_ = &flag;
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
		}
		motion_quality_mode_ = static_cast<int>(p.motion_quality_mode);
		motion_quality_scale_ = static_cast<float>(p.motion_quality_scale);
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
	}

	void render() {
		if (!is_open_) return;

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
			ImGui::TextColored(ImVec4(0.2f, 0.8f, 1.0f, 1.0f), "Hardware & Computation Profiles");
			ImGui::Separator();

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

			if (ImGui::Combo("Preset Profile", &preset_idx_, presets, visible_preset_count)) {
				if (preset_idx_ < 6 || (preset_idx_ == 7 && has_tuned_preset)) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_performance_preset(static_cast<uint32_t>(preset_idx_))));
					if (preset_idx_ < 6 && render_pipeline_ != nullptr) {
						render_pipeline_->set_precision_mode(Render::PrecisionMode::NativeFloat64);
					}
					sync_from_orchestrator();
				}
			}
			render_setting_tooltip("Quick preset configuring internal render scale, maximum geodesic integration steps, and tolerances.");

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "Rasterization & Ray Budget Configuration");

			if (slider_float_with_input("Internal Render Scale", &res_scale_, 0.10f, 2.00f, "%.2f")) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_resolution_scale(static_cast<double>(res_scale_))));
			}
			render_setting_tooltip("Resolution scaling factor relative to the viewport window size. Lower values improve rendering framerates.");

			if (slider_int_with_input("Max Geodesic Steps", &ray_steps_, 64, 65536, &ray_steps_log_mode_)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_render_steps(static_cast<uint64_t>(ray_steps_))));
			}
			render_setting_tooltip("Maximum numerical integration steps allowed per ray before terminating trajectory evaluation. Enable Log to move precisely between low and very high step budgets.");

			const char* precisions[] = {
				"IEEE 754 Float64 (Hardware Native)",
				"Double-Single Emulation (fp32/fp32 Pair)",
				"IEEE 754 Float32 (Fast Single Precision)"
			};

			const bool gpu_active_for_fp64 = (render_pipeline_ != nullptr)
				&& render_pipeline_->context().has_compute_device()
				&& orchestrator_.parameters().use_gpu_compute
				&& !render_pipeline_->was_startup_gpu_skipped();
			const bool fp64_supported = !gpu_active_for_fp64 || render_pipeline_->context().supports_fp64();

			if (!fp64_supported && precision_mode_ == 0) {
				precision_mode_ = 1;
				auto precision_cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, 1.0);
				std::copy_n("precision_mode", sizeof("precision_mode"), precision_cmd.custom_param_name);
				static_cast<void>(orchestrator_.enqueue_command(precision_cmd));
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
						auto precision_cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(precision_mode_));
						std::copy_n("precision_mode", sizeof("precision_mode"), precision_cmd.custom_param_name);
						static_cast<void>(orchestrator_.enqueue_command(precision_cmd));
						if (render_pipeline_ != nullptr) {
							const auto mode = (precision_mode_ == 1)
								? Render::PrecisionMode::DoubleSingleEmulation
								: ((precision_mode_ == 2) ? Render::PrecisionMode::NativeFloat32 : Render::PrecisionMode::NativeFloat64);
							render_pipeline_->set_precision_mode(mode);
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
			render_setting_tooltip("Select native 64-bit IEEE 754 floating point arithmetic, compensated double-single emulation, or fast 32-bit single-precision arithmetic across both the Vulkan compute shaders and the CPU renderer.");
			if (render_pipeline_ != nullptr && render_pipeline_->context().has_compute_device() && orchestrator_.parameters().use_gpu_compute && !render_pipeline_->was_startup_gpu_skipped()) {
				const auto active_mode = (precision_mode_ == 1)
					? Render::PrecisionMode::DoubleSingleEmulation
					: ((precision_mode_ == 2) ? Render::PrecisionMode::NativeFloat32 : Render::PrecisionMode::NativeFloat64);
				if (render_pipeline_->is_compiling_precision(active_mode)) {
					const auto comp_status = render_pipeline_->precision_compilation_status(active_mode);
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
					format_compile_duration(comp_status.elapsed_seconds, elapsed_buf, sizeof(elapsed_buf));
					format_compile_duration(comp_status.cpu_seconds, cpu_buf, sizeof(cpu_buf));
					const char* stage_str = comp_status.stage.empty() ? "Compiling GPU compute shader" : comp_status.stage.c_str();
					const char* mode_note = cpu_fallback_during_compile_ ? "CPU fallback active" : "rendering paused";
					if (comp_status.indeterminate) {
						ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "%s (%s) — %s · CPU %s", stage_str, mode_note, elapsed_buf, cpu_buf);
						const float pulse = static_cast<float>(std::fmod(ImGui::GetTime() * 0.75, 2.0));
						const float pos = (pulse <= 1.0f) ? pulse : (2.0f - pulse);
						const float avail_w = ImGui::GetContentRegionAvail().x;
						const ImVec2 bar_pos = ImGui::GetCursorScreenPos();
						const float bar_h = 4.0f;
						ImDrawList* draw_list = ImGui::GetWindowDrawList();
						draw_list->AddRectFilled(bar_pos, ImVec2(bar_pos.x + avail_w, bar_pos.y + bar_h), ImGui::GetColorU32(ImGuiCol_FrameBg), 2.0f);
						const float seg_w = std::max(avail_w * 0.25f, 16.0f);
						const float seg_x = bar_pos.x + pos * std::max(avail_w - seg_w, 0.0f);
						draw_list->AddRectFilled(ImVec2(seg_x, bar_pos.y), ImVec2(std::min(bar_pos.x + avail_w, seg_x + seg_w), bar_pos.y + bar_h), ImGui::GetColorU32(ImGuiCol_PlotHistogram), 2.0f);
						ImGui::Dummy(ImVec2(avail_w, bar_h));
					} else {
						ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "%s (%s) — %.0f%% · %s · CPU %s", stage_str, mode_note, static_cast<double>(comp_status.progress * 100.0f), elapsed_buf, cpu_buf);
						ImGui::ProgressBar(comp_status.progress, ImVec2(-1.0f, 4.0f), "");
					}
				} else if (render_pipeline_->is_precision_failed(active_mode)) {
					ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "GPU compute shader unavailable for selected precision; using CPU fallback.");
				}
				if (ImGui::Checkbox("Fallback to CPU Rendering During Shader Compilation", &cpu_fallback_during_compile_)) {
					auto fallback_cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, cpu_fallback_during_compile_ ? 1.0 : 0.0);
					std::copy_n("cpu_fallback_during_gpu_compile", sizeof("cpu_fallback_during_gpu_compile"), fallback_cmd.custom_param_name);
					static_cast<void>(orchestrator_.enqueue_command(fallback_cmd));
					render_pipeline_->set_cpu_fallback_during_compile(cpu_fallback_during_compile_);
				}
				render_setting_tooltip("When enabled, the CPU software renderer renders frames while a GPU shader is compiling. Disable to pause rendering (black viewport) during shader compilation and avoid CPU load.");
			}

			render_pixel_filter_editor(orchestrator_);

			if (ImGui::Checkbox("GPU Presentation Color Grading", &gpu_post_processing_enabled_)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::GpuPostProcessingEnabled, gpu_post_processing_enabled_ ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Executes post-processing color grading (contrast, saturation, lift, gamma, gain, highlights, shadows, vignette) in the OpenGL presentation shader instead of on the CPU UI thread. Offline captures always use the deterministic CPU path.");

			bool use_simd = !(orchestrator_.parameters().visual_overlays_flags & Render::RenderFlags::USE_SCALAR_PIPELINE);
			if (ImGui::Checkbox("SIMD Vector Geodesic Bundles (4x Lanes)", &use_simd)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_visual_overlay(Render::RenderFlags::USE_SCALAR_PIPELINE, !use_simd)));
			}
			render_setting_tooltip("Executes null-geodesic RK4 integration across 4 parallel SIMD lanes per CPU thread.");

			bool use_pool = !(orchestrator_.parameters().visual_overlays_flags & Render::RenderFlags::USE_PER_FRAME_THREADS);
			if (ImGui::Checkbox("Persistent Thread Pool Work Distribution", &use_pool)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_visual_overlay(Render::RenderFlags::USE_PER_FRAME_THREADS, !use_pool)));
			}
			render_setting_tooltip("Dispatches render tiles through a persistent thread pool to eliminate thread creation latency.");

			bool use_tiling = (orchestrator_.parameters().visual_overlays_flags & Render::RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
			if (ImGui::Checkbox("Tiled Work Distribution (32x32 Tiles)", &use_tiling)) {
				preset_idx_ = 6;
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::WorkDistributionMode, use_tiling ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Partitions screen into 32x32 pixel tiles for superior L1/L2 cache locality and load balancing.");

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.9f, 0.6f, 0.9f, 1.0f), "Render Distance & Level of Detail");

			float render_distance = static_cast<float>(orchestrator_.parameters().render_distance_scale);
			if (ImGui::SliderFloat("Render Distance (M units, 0 = unbounded)", &render_distance, 0.0f, 5000.0f, "%.0f")) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::RenderDistanceScale, static_cast<double>(render_distance))));
			}
			render_setting_tooltip("Maximum radial distance from the origin, in units of central mass M, beyond which geodesics are treated as escaped to the sky. Set to 0 to disable the cutoff entirely and render arbitrarily distant structures.");

			bool lod_enabled = orchestrator_.parameters().lod_enabled;
			if (ImGui::Checkbox("Enable Distance-Based Level of Detail", &lod_enabled)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::LodEnabled, lod_enabled ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Reduce geodesic integration step budget beyond the LOD threshold distance to save performance when observing very distant structures. Disabled by default.");

			if (lod_enabled) {
				float lod_threshold = static_cast<float>(orchestrator_.parameters().lod_distance_scale);
				if (ImGui::SliderFloat("LOD Threshold Distance (M units)", &lod_threshold, 1.0f, 5000.0f, "%.0f")) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::LodDistanceThreshold, static_cast<double>(lod_threshold))));
				}
				render_setting_tooltip("Observer radial distance beyond which the reduced ray step budget is enforced.");

				int lod_steps = static_cast<int>(orchestrator_.parameters().lod_reduced_ray_steps);
				if (ImGui::SliderInt("LOD Reduced Step Budget", &lod_steps, 16, 4096)) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::LodReducedSteps, static_cast<double>(lod_steps))));
				}
				render_setting_tooltip("Maximum integration steps allotted per ray when the observer is beyond the LOD threshold.");
			}

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.7f, 1.0f), "Adaptive Space-Skipping (Asymptotic Leap)");

			bool space_skip_enabled_ui = orchestrator_.parameters().space_skipping_enabled;
			if (ImGui::Checkbox("Enable Adaptive Space-Skipping", &space_skip_enabled_ui)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SpaceSkippingEnabled, space_skip_enabled_ui ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Analytically leaps rays across the weak-field region using straight-line ray-sphere geometry instead of stepping the geodesic integrator, skipping tens to hundreds of numerical steps for distant or escaping rays with no visible accuracy loss.");

			if (space_skip_enabled_ui) {
				float space_skip_radius_ui = static_cast<float>(orchestrator_.parameters().space_skip_radius_scale);
				if (ImGui::SliderFloat("Space Skip Radius (M units)", &space_skip_radius_ui, 40.0f, 300.0f, "%.0f M")) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SpaceSkipRadiusScale, static_cast<double>(space_skip_radius_ui))));
				}
				render_setting_tooltip("Radius, in units of central mass M, beyond which spacetime curvature is treated as negligible and rays are advanced analytically. Automatically clamped above the accretion disk outer edge to avoid skipping over visible structures. The leap direction is corrected for the first-order gravitational deflection expected over the skipped distance, so enabling or disabling this option no longer shifts the apparent position of the black hole.");
			}

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.9f, 0.55f, 0.85f, 1.0f), "Polar Region Integration Precision");
			if (slider_float_with_input("Polar Step Damping Strength", &pole_guard_precision_, 0.15f, 8.0f, "%.2f")) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::PoleGuardPrecisionScale, static_cast<double>(pole_guard_precision_))));
			}
			render_setting_tooltip("Strengthens the automatic step-size reduction applied near the coordinate poles (theta near 0 or pi) for rotating and charged metrics on both the CPU solver and the Vulkan GPU compute shader. The spherically symmetric tracer is integrated without a polar coordinate singularity and does not need this reduction.");

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.55f, 0.9f, 0.7f, 1.0f), "Far-Field Step Acceleration");
			if (slider_float_with_input("Far-Field Step Multiplier", &far_field_step_scale_, 1.0f, 8.0f, "%.2fx")) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::FarFieldStepScale, static_cast<double>(far_field_step_scale_))));
			}
			render_setting_tooltip("Progressively enlarges the geodesic integration step size for rays whose current radius exceeds roughly 20 Schwarzschild radii, where spacetime curvature is weak and large steps introduce negligible error. Values above 1x reduce the iteration count spent on rays escaping to the sky, cutting render cost with no visible impact near the black hole itself. Set to 1x to disable.");

			bool force_tex_realloc = (orchestrator_.parameters().visual_overlays_flags & Render::RenderFlags::FORCE_TEXTURE_REALLOCATION) != 0U;
			if (ImGui::Checkbox("Force GPU Texture Storage Reallocation (glTexImage2D)", &force_tex_realloc)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::ForceTextureReallocation, force_tex_realloc ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Force full OpenGL texture memory reallocation each frame instead of in-place sub-image updates.");

			if (force_tex_realloc) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Async OpenGL PBO Streaming", &async_pbo_streaming_enabled_)) {
				auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, async_pbo_streaming_enabled_ ? 1.0 : 0.0);
				std::copy_n("async_pbo_streaming_enabled", sizeof("async_pbo_streaming_enabled"), cmd.custom_param_name);
				static_cast<void>(orchestrator_.enqueue_command(cmd));
			}
			if (force_tex_realloc) {
				ImGui::EndDisabled();
				render_setting_tooltip("Streams viewport texture uploads asynchronously through an OpenGL Pixel Buffer Object ring. Unavailable while Force GPU Texture Storage Reallocation (glTexImage2D) is active.");
			} else {
				render_setting_tooltip("Streams viewport texture uploads asynchronously through an OpenGL Pixel Buffer Object ring using non-blocking buffer mapping, eliminating driver synchronization stalls during continuous high-resolution refreshes.");
			}
			if (!force_tex_realloc && async_pbo_streaming_enabled_) {
				const char* ring_depths[] = {
					"2 Buffers (Double Buffering)",
					"3 Buffers (Triple Buffering)"
				};
				int depth_idx = (async_pbo_ring_depth_ == 3) ? 1 : 0;
				if (ImGui::Combo("PBO Ring Depth", &depth_idx, ring_depths, IM_ARRAYSIZE(ring_depths))) {
					async_pbo_ring_depth_ = (depth_idx == 1) ? 3 : 2;
					auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(async_pbo_ring_depth_));
					std::copy_n("async_pbo_ring_depth", sizeof("async_pbo_ring_depth"), cmd.custom_param_name);
					static_cast<void>(orchestrator_.enqueue_command(cmd));
				}
				render_setting_tooltip("Number of Pixel Buffer Objects in the asynchronous DMA upload ring. Double buffering minimizes memory footprint; triple buffering provides extra headroom against driver pipeline stalls.");
			}

			if (ImGui::Checkbox("Enable Dynamic Resolution Throttling", &enable_dynamic_resolution_)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::DynamicResolutionEnabled, enable_dynamic_resolution_ ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Dynamically scales the render resolution every frame to hold a target framerate. The Internal Render Scale above acts as the upper bound it will never exceed.");
			if (enable_dynamic_resolution_) {
				if (ImGui::SliderFloat("Target Frame Rate", &target_framerate_, 30.0f, 144.0f, "%.0f FPS")) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::DynamicResolutionTargetFps, static_cast<double>(target_framerate_))));
				}
				render_setting_tooltip("Reduces resolution when the framerate drops below the target and increases it when the framerate exceeds the target.");
			}

			const bool prepass_disk_active = orchestrator_.has_primary_black_hole() && orchestrator_.parameters().primary_disk.enabled;
			if (prepass_disk_active) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Adaptive Tile Sky Prepass", &adaptive_tile_prepass_enabled_)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::AdaptiveTilePrepassEnabled, adaptive_tile_prepass_enabled_ ? 1.0 : 0.0)));
			}
			if (prepass_disk_active) {
				ImGui::EndDisabled();
				render_setting_tooltip("Classifies 32x32 tiles via corner and center rays across CPU (FP64, FP32, Double-Single) and Vulkan GPU pipelines, filling pure far-field sky tiles with first-order analytic weak-field deflection. Automatically inactive while the primary accretion disk is enabled.");
			} else {
				render_setting_tooltip("Classifies 32x32 tiles via corner and center rays across CPU (FP64, FP32, Double-Single) and Vulkan GPU pipelines, filling pure far-field sky tiles with first-order analytic weak-field deflection instead of running full geodesic integration.");
			}
			if (adaptive_tile_prepass_enabled_ && !prepass_disk_active) {
				if (ImGui::SliderFloat("Prepass Distance Threshold (r_h)", &prepass_distance_threshold_rh_, 20.0f, 2000.0f, "%.0f r_h")) {
					auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(prepass_distance_threshold_rh_));
					std::copy_n("prepass_distance_threshold_rh", sizeof("prepass_distance_threshold_rh"), cmd.custom_param_name);
					static_cast<void>(orchestrator_.enqueue_command(cmd));
				}
				render_setting_tooltip("Minimum observer radial distance (in horizon radii r_h) required before the tile prepass activates.");
				if (ImGui::SliderFloat("Prepass Impact Margin (r_h)", &prepass_impact_margin_rh_, 20.0f, 2000.0f, "%.0f r_h")) {
					auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(prepass_impact_margin_rh_));
					std::copy_n("prepass_impact_margin_rh", sizeof("prepass_impact_margin_rh"), cmd.custom_param_name);
					static_cast<void>(orchestrator_.enqueue_command(cmd));
				}
				render_setting_tooltip("Minimum ray impact parameter (in horizon radii r_h) across all four tile corners and center required to classify a tile as pure far-field sky.");
			}

			if (ImGui::Checkbox("Enable Blackbody Spectral LUT", &spectral_lut_enabled_)) {
				auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, spectral_lut_enabled_ ? 1.0 : 0.0);
				std::copy_n("spectral_lut_enabled", sizeof("spectral_lut_enabled"), cmd.custom_param_name);
				static_cast<void>(orchestrator_.enqueue_command(cmd));
			}
			render_setting_tooltip("Precomputes a logarithmically indexed CIE 1931 blackbody RGB lookup table over [300 K, 400000 K], replacing 33-wavelength Planck integration with 2-point linear interpolation on CPU and Vulkan GPU pipelines.");
			if (spectral_lut_enabled_) {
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
					spectral_lut_size_ = static_cast<int>(Render::AccretionDiskModel::kSpectralLutSizes[static_cast<size_t>(std::clamp(lut_idx, 0, 5))]);
					auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(spectral_lut_size_));
					std::copy_n("spectral_lut_size", sizeof("spectral_lut_size"), cmd.custom_param_name);
					static_cast<void>(orchestrator_.enqueue_command(cmd));
				}
				render_setting_tooltip("Number of logarithmically spaced temperature entries in the precomputed CIE 1931 blackbody lookup table.");
			}

			{
				const auto& sky_p = orchestrator_.parameters();
				const bool sky_cache_disabled = !sky_p.sky.enabled || sky_p.sky_background_source != 0U || sky_p.sky.dynamic_motion;
				if (sky_cache_disabled) {
					ImGui::BeginDisabled(true);
				}
				bool sky_cache_enabled_ui = sky_p.sky_cache_enabled;
				if (ImGui::Checkbox("Enable Procedural Sky Cache", &sky_cache_enabled_ui)) {
					auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, sky_cache_enabled_ui ? 1.0 : 0.0);
					std::copy_n("sky_cache_enabled", sizeof("sky_cache_enabled"), cmd.custom_param_name);
					static_cast<void>(orchestrator_.enqueue_command(cmd));
				}
				if (sky_cache_disabled) {
					ImGui::EndDisabled();
				}
				if (!sky_p.sky.enabled) {
					render_setting_tooltip("Pre-bakes static procedural sky layers into an HDR equirectangular texture. Unavailable while skybox rendering is disabled.");
				} else if (sky_p.sky_background_source != 0U) {
					render_setting_tooltip("Pre-bakes static procedural sky layers into an HDR equirectangular texture. Unavailable while an external sky panorama is selected.");
				} else if (sky_p.sky.dynamic_motion) {
					render_setting_tooltip("Pre-bakes static procedural sky layers into an HDR equirectangular texture. Unavailable while Dynamic Stellar & Nebular Micro-Motion is active.");
				} else {
					render_setting_tooltip("Pre-bakes static procedural sky layers into an HDR RGBA16F equirectangular texture whenever sky parameters or seed change, replacing per-ray procedural evaluation with bilinear sampling across CPU and GPU. Optimal when there are few camera movements or FOV changes and in video capture.");
				}
				if (!sky_cache_disabled && sky_cache_enabled_ui) {
					const char* sky_cache_resolutions[] = {
						"1K (1024x512, 4 MiB)",
						"2K (2048x1024, 16 MiB)",
						"4K (4096x2048, 64 MiB)",
						"8K (8192x4096, 256 MiB)"
					};
					int sky_cache_res_idx = static_cast<int>(std::min(sky_p.sky_cache_resolution, 3U));
					if (ImGui::Combo("Sky Cache Resolution", &sky_cache_res_idx, sky_cache_resolutions, IM_ARRAYSIZE(sky_cache_resolutions))) {
						auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(sky_cache_res_idx));
						std::copy_n("sky_cache_resolution", sizeof("sky_cache_resolution"), cmd.custom_param_name);
						static_cast<void>(orchestrator_.enqueue_command(cmd));
					}
					render_setting_tooltip("Resolution of the pre-baked HDR equirectangular sky texture.");
					if (Render::ProceduralSkyCache::instance().is_baking()) {
						ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "Baking procedural sky cache...");
					}
				}
			}

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.5f, 0.95f, 0.85f, 1.0f), "Interlaced Ray Tracing & Temporal Checkerboard");
			const bool disable_interlace = (reconstruction_mode_ != 0);
			if (disable_interlace) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Enable Interlaced Rendering (Alternating Scanlines)", &interlace_enabled_)) {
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
			}
			render_setting_tooltip("Traces only every other scanline each frame and keeps the previous frame's data for the untraced rows, roughly halving per-frame geodesic integration cost. Mutually exclusive with Checkerboard Reconstruction.");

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
				if (reconstruction_mode_ != 0) {
					interlace_enabled_ = false;
				}
				auto mode_cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(reconstruction_mode_));
				std::copy_n("reconstruction_mode", sizeof("reconstruction_mode"), mode_cmd.custom_param_name);
				static_cast<void>(orchestrator_.enqueue_command(mode_cmd));
				if (render_pipeline_ != nullptr) {
					render_pipeline_->set_reconstruction_config(static_cast<uint32_t>(reconstruction_mode_), static_cast<double>(discontinuity_blend_threshold_));
				}
			}
			if (disable_reconstruction) {
				ImGui::EndDisabled();
			}
			render_setting_tooltip("Renders a 2x alternating checkerboard pattern and reconstructs missing pixels via edge-aware spatial interpolation or temporal camera reprojection across CPU and GPU pipelines. Automatically disabled during offline captures. Mutually exclusive with Interlaced Rendering.");

			if (reconstruction_mode_ != 0) {
				if (ImGui::SliderFloat("Discontinuity Blend Threshold", &discontinuity_blend_threshold_, 0.01f, 2.0f, "%.2f")) {
					auto thresh_cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(discontinuity_blend_threshold_));
					std::copy_n("discontinuity_blend_threshold", sizeof("discontinuity_blend_threshold"), thresh_cmd.custom_param_name);
					static_cast<void>(orchestrator_.enqueue_command(thresh_cmd));
					if (render_pipeline_ != nullptr) {
						render_pipeline_->set_reconstruction_config(static_cast<uint32_t>(reconstruction_mode_), static_cast<double>(discontinuity_blend_threshold_));
					}
				}
				render_setting_tooltip("Luminance difference threshold above which checkerboard reconstruction favors edge-directed spatial interpolation over temporal blending to suppress ghosting at high-contrast boundaries.");
			}

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.0f, 1.0f), "GPU Compute Offload (Vulkan)");

			const bool gpu_platform_supported = (render_pipeline_ != nullptr) && render_pipeline_->context().has_compute_device();
			if (render_pipeline_ != nullptr && render_pipeline_->was_startup_gpu_skipped() && orchestrator_.parameters().use_gpu_compute) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::UseGpuCompute, 0.0)));
			}
			bool use_gpu = orchestrator_.parameters().use_gpu_compute && !(render_pipeline_ != nullptr && render_pipeline_->was_startup_gpu_skipped());

			if (!gpu_platform_supported) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Enable Native GPU Ray Tracing (Vulkan Compute Dispatch)", &use_gpu)) {
				if (use_gpu && render_pipeline_ != nullptr) {
					render_pipeline_->clear_startup_gpu_skip();
				}
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::UseGpuCompute, use_gpu ? 1.0 : 0.0)));
				if (render_pipeline_ != nullptr) {
					render_pipeline_->set_gpu_compute_enabled(use_gpu);
				}
			}
			if (!gpu_platform_supported) {
				ImGui::EndDisabled();
			}
			{
				const auto gpu_warning = precision_gpu_incompatibility(use_gpu, precision_mode_);
				if (!gpu_warning.empty()) {
					render_setting_tooltip_warning("Dispatches the null-geodesic integration directly on a Vulkan compute-capable GPU (FP64 or double-single compute shader) instead of the CPU solver. Automatically falls back to the CPU path for exact charged/Kerr-Newman geodesics combined with bodies, de Sitter metrics with a non-zero cosmological constant, non-thermal jets, and interlaced rendering.", std::string(gpu_warning).c_str());
				} else {
					render_setting_tooltip("Dispatches the null-geodesic integration directly on a Vulkan compute-capable GPU (FP64 or double-single compute shader) instead of the CPU solver. Automatically falls back to the CPU path for exact charged/Kerr-Newman geodesics combined with bodies, de Sitter metrics with a non-zero cosmological constant, non-thermal jets, and interlaced rendering.");
				}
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
				gpu_band_pipeline_depth_ = band_depth_idx + 1;
				auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(gpu_band_pipeline_depth_));
				std::copy_n("gpu_band_pipeline_depth", sizeof("gpu_band_pipeline_depth"), cmd.custom_param_name);
				static_cast<void>(orchestrator_.enqueue_command(cmd));
			}
			if (disable_band_depth) {
				ImGui::EndDisabled();
			}
			render_setting_tooltip("Number of rotating Vulkan command/buffer slots used to overlap GPU band execution with host staging readback and next-band submission.");

			const auto active_gpu_precision = (precision_mode_ == 1)
				? Render::PrecisionMode::DoubleSingleEmulation
				: ((precision_mode_ == 2) ? Render::PrecisionMode::NativeFloat32 : Render::PrecisionMode::NativeFloat64);
			const uint32_t compat_gpus = (render_pipeline_ != nullptr) ? render_pipeline_->compatible_gpu_count(active_gpu_precision) : 0U;
			const bool disable_multi_gpu = !use_gpu || (compat_gpus < 2U);
			if (disable_multi_gpu) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Multi-GPU Split Rendering", &multi_gpu_enabled_)) {
				auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, multi_gpu_enabled_ ? 1.0 : 0.0);
				std::copy_n("multi_gpu_enabled", sizeof("multi_gpu_enabled"), cmd.custom_param_name);
				static_cast<void>(orchestrator_.enqueue_command(cmd));
				if (render_pipeline_ != nullptr) {
					render_pipeline_->set_multi_gpu_enabled(multi_gpu_enabled_);
				}
			}
			if (disable_multi_gpu) {
				ImGui::EndDisabled();
			}
			if (!use_gpu) {
				render_setting_tooltip("Distributes horizontal frame bands across two Vulkan GPUs in parallel. Unavailable while GPU compute offload is disabled.");
			} else if (compat_gpus < 2U) {
				render_setting_tooltip("Distributes horizontal frame bands across two Vulkan GPUs in parallel. Requires at least two Vulkan compute devices supporting the active arithmetic precision.");
			} else {
				render_setting_tooltip("Distributes horizontal frame bands across two Vulkan GPUs in parallel and dynamically balances the row split based on measured per-band execution times.");
			}

			if (!disable_multi_gpu && multi_gpu_enabled_) {
				if (ImGui::SliderFloat("Load Balance Smoothing", &multi_gpu_load_balance_smoothing_, 0.0f, 0.95f, "%.2f")) {
					auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(multi_gpu_load_balance_smoothing_));
					std::copy_n("multi_gpu_load_balance_smoothing", sizeof("multi_gpu_load_balance_smoothing"), cmd.custom_param_name);
					static_cast<void>(orchestrator_.enqueue_command(cmd));
					if (render_pipeline_ != nullptr) {
						render_pipeline_->set_multi_gpu_load_balance_smoothing(static_cast<double>(multi_gpu_load_balance_smoothing_));
					}
				}
				render_setting_tooltip("Exponential moving average smoothing applied to the dynamic row split ratio between primary and secondary GPUs. Higher values reduce frame-to-frame split oscillation.");
			}

			if (!gpu_platform_supported) {
				ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "No Vulkan compute-capable device with double-precision shader and scalar block layout support was detected on this system.");
			} else if (render_pipeline_ != nullptr) {
				const bool gpu_ready = render_pipeline_->gpu_compute_available();
				const auto last_tel = render_pipeline_->telemetry();
				const char* route_text = last_tel.paused_for_gpu_compile
					? "Paused (Compiling GPU Shader)"
					: (last_tel.used_cluster_path
						? "Distributed Cluster"
						: (last_tel.used_multi_gpu_path
							? "Multi-GPU Vulkan Split"
							: (last_tel.used_gpu_path ? "GPU Vulkan Compute" : "CPU SIMD / Scalar")));
				ImGui::TextColored(gpu_ready ? ImVec4(0.3f, 1.0f, 0.4f, 1.0f) : ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "Compute Device Status: %s", gpu_ready ? "Ready" : "Unavailable");
				ImGui::TextColored(ImVec4(0.8f, 0.85f, 0.9f, 0.9f), "Active Render Path (Last Frame): %s", route_text);
				if (last_tel.used_multi_gpu_path) {
					ImGui::TextColored(ImVec4(0.6f, 0.9f, 1.0f, 0.95f), "Multi-GPU Split: %.0f%% / %.0f%% (%.1f ms / %.1f ms)", last_tel.multi_gpu_primary_ratio * 100.0, (1.0 - last_tel.multi_gpu_primary_ratio) * 100.0, last_tel.multi_gpu_primary_ms, last_tel.multi_gpu_secondary_ms);
				}
			}

			if (render_pipeline_ != nullptr) {
				const auto& body_tel = render_pipeline_->telemetry();
				if (body_tel.body_tile_total_count > 0) {
					const double coverage_pct = 100.0 * static_cast<double>(body_tel.body_tile_count) / static_cast<double>(body_tel.body_tile_total_count);
					ImGui::TextColored(ImVec4(0.7f, 0.9f, 1.0f, 1.0f), "Body-Covered Screen Tiles: %llu / %llu (%.1f%%)", static_cast<unsigned long long>(body_tel.body_tile_count), static_cast<unsigned long long>(body_tel.body_tile_total_count), coverage_pct);
				}
			}

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.55f, 0.9f, 0.95f, 1.0f), "3D Body Spatial Acceleration");
			const bool body_raytracing_active = ((orchestrator_.parameters().visual_overlays_flags & Render::RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U)
				&& (orchestrator_.nbody_system().body_count() > 0U);
			if (!body_raytracing_active) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Enable 3D Body Spatial BVH", &body_bvh_enabled_)) {
				auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, body_bvh_enabled_ ? 1.0 : 0.0);
				std::copy_n("body_bvh_enabled", sizeof("body_bvh_enabled"), cmd.custom_param_name);
				static_cast<void>(orchestrator_.enqueue_command(cmd));
			}
			if (body_bvh_enabled_) {
				if (ImGui::SliderInt("BVH Minimum Body Count", &body_bvh_min_bodies_, 4, 64)) {
					auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(body_bvh_min_bodies_));
					std::copy_n("body_bvh_min_bodies", sizeof("body_bvh_min_bodies"), cmd.custom_param_name);
					static_cast<void>(orchestrator_.enqueue_command(cmd));
				}
			}
			if (!body_raytracing_active) {
				ImGui::EndDisabled();
				render_setting_tooltip("Constructs a flat binary AABB BVH and radial shell bounds for 3D body intersections and shadow rays across CPU and Vulkan GPU pipelines. Unavailable while 3D body raytracing is disabled or the catalog is empty.");
			} else {
				render_setting_tooltip("Constructs a flat binary AABB BVH and radial shell bounds for 3D body intersections and shadow rays across CPU and Vulkan GPU pipelines.");
			}

			const bool gpu_analytic_active = (render_pipeline_ != nullptr)
				&& orchestrator_.parameters().use_gpu_compute
				&& !render_pipeline_->was_startup_gpu_skipped()
				&& render_pipeline_->gpu_compute_available()
				&& render_pipeline_->gpu_path_supported(orchestrator_.build_gpu_push_constants(), orchestrator_.nbody_system().body_count());
			if (gpu_analytic_active) {
				ImGui::BeginDisabled(true);
			}
			if (ImGui::Checkbox("Analytic Christoffel Solvers (CPU)", &cpu_analytic_christoffel_)) {
				auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, cpu_analytic_christoffel_ ? 1.0 : 0.0);
				std::copy_n("cpu_analytic_christoffel", sizeof("cpu_analytic_christoffel"), cmd.custom_param_name);
				static_cast<void>(orchestrator_.enqueue_command(cmd));
			}
			if (gpu_analytic_active) {
				ImGui::EndDisabled();
				render_setting_tooltip("Uses closed-form analytic Christoffel connections on CPU for Kerr-Newman and spherical spacetimes (LTB, Vaidya, Eddington-Finkelstein, Painleve-Gullstrand, TeVeS) instead of 8th-order finite differences. Unavailable while GPU compute is active because the GPU shaders always use analytic derivatives.");
			} else {
				render_setting_tooltip("Uses closed-form analytic Christoffel connections on CPU for Kerr-Newman and spherical spacetimes (LTB, Vaidya, Eddington-Finkelstein, Painleve-Gullstrand, TeVeS) instead of 8th-order finite differences.");
			}

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.3f, 1.0f), "Motion-Adaptive Render Quality");

			const char* motion_modes[] = {
				"Disabled (Always Full Quality)",
				"Automatic (Scaled Relative to Base Quality)",
				"Fixed Value"
			};
			if (ImGui::Combo("Camera Motion Quality Mode", &motion_quality_mode_, motion_modes, IM_ARRAYSIZE(motion_modes))) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::MotionQualityMode, static_cast<double>(motion_quality_mode_))));
			}
			render_setting_tooltip("Controls the render scale used while actively navigating the camera. Automatic reduces quality proportionally to the base render scale and never exceeds it; Fixed lets you set an explicit render scale used only during motion.");

			if (motion_quality_mode_ == static_cast<int>(Orchestrator::MotionQualityMode::Fixed)) {
				if (ImGui::SliderFloat("Motion Render Scale", &motion_quality_scale_, 0.05f, 2.0f, "%.2fx")) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::MotionQualityScale, static_cast<double>(motion_quality_scale_))));
				}
				render_setting_tooltip("Fixed internal resolution scale multiplier used strictly during active camera translation.");
			}

			bool motion_live_refresh = orchestrator_.parameters().camera_motion_live_refresh;
			if (ImGui::Checkbox("Live Refresh While Camera Moves", &motion_live_refresh)) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::CameraMotionLiveRefresh, motion_live_refresh ? 1.0 : 0.0)));
			}
			render_setting_tooltip("Keeps the frame being rendered instead of cancelling it whenever the camera moves or turns, so the image keeps updating during translation and rotation in every navigation mode. Only the newest pending camera pose is rendered after the current frame completes. Disable to restore the cancel-on-every-change behavior.");

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.6f, 0.85f, 1.0f, 1.0f), "Adaptive Step-Size Controller");

			const char* step_controllers[] = {
				"Standard (Classic Integral Controller)",
				"PI-30 (Proportional-Integral, Stabilized)",
				"PID-42 (Proportional-Integral-Derivative)"
			};
			if (ImGui::Combo("Geodesic Step Controller", &step_controller_mode_, step_controllers, IM_ARRAYSIZE(step_controllers))) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::StepControllerMode, static_cast<double>(step_controller_mode_))));
			}
			render_setting_tooltip("Selects the adaptive step-size regulation strategy for RK45, Cash-Karp, and Vernier 9(8) geodesic integrators. PI and PID controllers use recent error history to damp step-size oscillations near strong gravitational gradients, reducing rejected steps.");

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "UI Ray Probe & Diagnostics");

			if (ImGui::Checkbox("Async Background Ray Probe & Diagnostics", &async_ui_diagnostics_)) {
				auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, async_ui_diagnostics_ ? 1.0 : 0.0);
				std::copy_n("async_ui_diagnostics", sizeof("async_ui_diagnostics"), cmd.custom_param_name);
				static_cast<void>(orchestrator_.enqueue_command(cmd));
			}
			render_setting_tooltip("Offloads UI geodesic ray probing and heavy curvature invariant evaluations to a background worker thread so hovering the viewport or inspecting telemetry never stalls the ImGui thread.");

			if (ImGui::Checkbox("Unlimited Diagnostics Update Rate", &diagnostics_unlimited_rate_)) {
				const double rate = diagnostics_unlimited_rate_ ? 0.0 : static_cast<double>(std::clamp(diagnostics_update_rate_hz_, 1.0f, 60.0f));
				auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, rate);
				std::copy_n("diagnostics_update_rate_hz", sizeof("diagnostics_update_rate_hz"), cmd.custom_param_name);
				static_cast<void>(orchestrator_.enqueue_command(cmd));
			}
			render_setting_tooltip("Updates telemetry and curvature diagnostics on every UI frame without rate limiting.");

			if (!diagnostics_unlimited_rate_) {
				if (ImGui::SliderFloat("Diagnostics Update Rate (Hz)", &diagnostics_update_rate_hz_, 1.0f, 60.0f, "%.0f Hz")) {
					auto cmd = Orchestrator::Command::make_set_param(Orchestrator::ParameterType::Custom, static_cast<double>(diagnostics_update_rate_hz_));
					std::copy_n("diagnostics_update_rate_hz", sizeof("diagnostics_update_rate_hz"), cmd.custom_param_name);
					static_cast<void>(orchestrator_.enqueue_command(cmd));
				}
				render_setting_tooltip("Maximum frequency at which Telemetry and Curvature Diagnostics recompute spacetime invariants and radial profiles.");
			}

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1.0f), "Memory & Task Scheduler Telemetry");

			ImGui::Text("Master Task Queue Capacity: 1024 commands");
			ImGui::Text("Commands Processed:         %llu", static_cast<unsigned long long>(orchestrator_.total_commands_processed()));
			ImGui::Text("Cache Line Alignment:       64 / 128 Bytes");
			ImGui::Text("Deterministic Seed Source:  PCG64 Explicit Engine");

			ImGui::Spacing();
			ImGui::Separator();
			if (ImGui::CollapsingHeader("Auto-Tuning")) {
				render_auto_tuner_settings_section(orchestrator_, render_pipeline_, performance_analysis_open_state_, settings_persist_callback_);
			}

			if (reload_performance_on_next_session_ != nullptr) {
				ImGui::Spacing();
				ImGui::Separator();
				if (ImGui::Checkbox("Reload performance & render settings on next session", reload_performance_on_next_session_)) {
					if (settings_persist_callback_) {
						settings_persist_callback_();
					}
				}
				render_setting_tooltip("When enabled, the current performance and rendering quality settings are restored at the start of the next session. Automatically unchecked if the application crashes.");
			}
		}
		ImGui::End();
	}
};

}
