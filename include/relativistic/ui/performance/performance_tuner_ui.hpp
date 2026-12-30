#pragma once

#include <imgui.h>
#include <implot.h>
#include "relativistic/orchestrator/command.hpp"
#include "relativistic/orchestrator/performance/performance_auto_tuner.hpp"
#include "relativistic/orchestrator/performance/performance_profiler.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/render/geodesic_compute_pipeline.hpp"
#include "relativistic/ui/utils/panel_text_helpers.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Relativistic::UI {

namespace detail {

inline void apply_tuner_profile_to_engine(
	Orchestrator::SimulationOrchestrator<1024>& orchestrator,
	Render::GeodesicComputePipeline* render_pipeline,
	const Orchestrator::PerformanceProfileSettings& profile,
	uint32_t preset_code
) noexcept {
	orchestrator.apply_performance_profile(profile);
	orchestrator.parameters().performance_preset = preset_code;
	if (render_pipeline != nullptr) {
		const auto prec = (profile.precision_mode == 1U)
			? Render::PrecisionMode::DoubleSingleEmulation
			: ((profile.precision_mode == 2U) ? Render::PrecisionMode::NativeFloat32 : Render::PrecisionMode::NativeFloat64);
		render_pipeline->set_precision_mode(prec);
		render_pipeline->set_gpu_compute_enabled(profile.use_gpu_compute);
		render_pipeline->set_multi_gpu_enabled(profile.multi_gpu_enabled);
		render_pipeline->set_multi_gpu_load_balance_smoothing(profile.multi_gpu_load_balance_smoothing);
		render_pipeline->set_reconstruction_config(profile.reconstruction_mode, profile.discontinuity_blend_threshold);
		render_pipeline->set_cpu_fallback_during_compile(profile.cpu_fallback_during_gpu_compile);
	}
}

inline void render_tuner_control_buttons(
	Orchestrator::SimulationOrchestrator<1024>& orchestrator,
	const std::function<void()>& settings_persist_callback
) {
	auto& tuner = orchestrator.auto_tuner();
	const bool is_running = tuner.is_running();
	const bool is_paused = tuner.is_paused();
	const bool is_active = tuner.is_active();

	if (!is_active) {
		if (ImGui::Button("Start Auto-Tune Analysis", ImVec2(200.0f, 28.0f))) {
			tuner.start(orchestrator.capture_performance_profile());
		}
		render_setting_tooltip("Explores hardware execution paths and iteratively refines render parameters around the current scene.");
	} else {
		if (is_running) {
			if (ImGui::Button("Pause", ImVec2(100.0f, 28.0f))) {
				tuner.pause();
			}
		} else if (is_paused) {
			if (ImGui::Button("Resume", ImVec2(100.0f, 28.0f))) {
				tuner.resume();
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel & Restore", ImVec2(140.0f, 28.0f))) {
			tuner.cancel(true);
		}
		ImGui::SameLine();
		if (ImGui::Button("Stop & Keep Best", ImVec2(130.0f, 28.0f))) {
			const int best_idx = tuner.best_candidate_index();
			if (best_idx >= 0 && static_cast<size_t>(best_idx) < tuner.evaluated_candidates().size()) {
				tuner.promote_candidate_to_preset(static_cast<size_t>(best_idx));
			}
			tuner.cancel(false);
			if (settings_persist_callback) {
				settings_persist_callback();
			}
		}
	}
}

inline void render_tuner_progress_card(Orchestrator::PerformanceAutoTuner& tuner) {
	const auto phase = tuner.phase();
	if (phase == Orchestrator::AutoTunerPhase::Idle) {
		return;
	}
	const float frac = tuner.progress_fraction();
	char overlay[192];
	if (tuner.is_active()) {
		std::snprintf(
			overlay, sizeof(overlay),
			"%s | R%u | %zu/%u (%.0f%%) | %.1fs",
			Orchestrator::auto_tuner_phase_name(phase),
			tuner.refinement_round(),
			tuner.evaluated_candidates().size(),
			tuner.total_planned_steps(),
			static_cast<double>(frac) * 100.0,
			tuner.elapsed_seconds()
		);
	} else {
		std::snprintf(
			overlay, sizeof(overlay),
			"%s | %zu candidates in %.1fs",
			Orchestrator::auto_tuner_phase_name(phase),
			tuner.evaluated_candidates().size(),
			tuner.elapsed_seconds()
		);
	}
	ImGui::ProgressBar(frac, ImVec2(-1.0f, 20.0f), overlay);
	ImGui::TextWrapped("%s", tuner.status_message().c_str());
	if (!tuner.bottleneck_note().empty()) {
		ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.35f, 1.0f), "Bottleneck Advisory: %s", tuner.bottleneck_note().c_str());
	}
}

}

inline void render_auto_tuner_settings_section(
	Orchestrator::SimulationOrchestrator<1024>& orchestrator,
	Render::GeodesicComputePipeline* render_pipeline,
	bool* performance_analysis_open_state,
	const std::function<void()>& settings_persist_callback
) {
	auto& tuner = orchestrator.auto_tuner();
	auto& w = tuner.weights();

	const char* goal_labels[] = {
		"Balanced (Default)",
		"Max FPS & Responsiveness",
		"Visual Fidelity",
		"Scientific Accuracy",
		"Low Simulation Tick Latency"
	};
	static int goal_idx = 0;
	ImGui::SetNextItemWidth(240.0f);
	if (ImGui::Combo("Optimization Goal", &goal_idx, goal_labels, IM_ARRAYSIZE(goal_labels))) {
		switch (goal_idx) {
			case 0: w = Orchestrator::OptimizationWeights::preset_balanced(); break;
			case 1: w = Orchestrator::OptimizationWeights::preset_max_fps(); break;
			case 2: w = Orchestrator::OptimizationWeights::preset_visual_fidelity(); break;
			case 3: w = Orchestrator::OptimizationWeights::preset_scientific_accuracy(); break;
			case 4: w = Orchestrator::OptimizationWeights::preset_low_tick_latency(); break;
			default: break;
		}
	}
	render_setting_tooltip("Selects the objective weighting profile used to rank hardware configurations.");

	ImGui::SameLine();
	if (performance_analysis_open_state != nullptr) {
		if (ImGui::Button("Open Full Tuner & Profiler", ImVec2(190.0f, 22.0f))) {
			*performance_analysis_open_state = true;
		}
	}

	const char* depth_labels[] = {
		"Quick (~12 candidates)",
		"Standard (~26 candidates)",
		"Deep (~40 candidates)",
		"Exhaustive (~65 candidates)",
		"Ultra-Exhaustive (~95 candidates)"
	};
	int depth_i = static_cast<int>(std::min(w.search_depth, 4U));
	ImGui::SetNextItemWidth(240.0f);
	if (ImGui::Combo("Search Depth", &depth_i, depth_labels, IM_ARRAYSIZE(depth_labels))) {
		w.search_depth = static_cast<uint32_t>(depth_i);
	}
	ImGui::SameLine();
	int passes_i = static_cast<int>(std::clamp(w.refinement_passes, 1U, 5U));
	ImGui::SetNextItemWidth(120.0f);
	if (ImGui::SliderInt("Passes", &passes_i, 1, 5)) {
		w.refinement_passes = static_cast<uint32_t>(passes_i);
	}
	render_setting_tooltip("Number of iterative refinement rounds executed around the winning configuration.");

	detail::render_tuner_control_buttons(orchestrator, settings_persist_callback);
	detail::render_tuner_progress_card(tuner);

	if (tuner.has_saved_preset()) {
		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), "Saved Optimal Preset (Score %.1f / 100): %s", tuner.saved_preset_score(), tuner.saved_preset_summary().c_str());
		if (!tuner.saved_preset_timestamp().empty()) {
			ImGui::TextDisabled("Recorded: %s", tuner.saved_preset_timestamp().c_str());
		}
		if (ImGui::Button("Apply Saved Optimal Preset", ImVec2(210.0f, 24.0f))) {
			detail::apply_tuner_profile_to_engine(
				orchestrator, render_pipeline, tuner.saved_preset(),
				Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET
			);
		}
		ImGui::SameLine();
		if (ImGui::Button("Capture Benchmark Run", ImVec2(170.0f, 24.0f))) {
			detail::apply_tuner_profile_to_engine(
				orchestrator, render_pipeline, tuner.saved_preset(),
				Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET
			);
			if (!orchestrator.profiler().is_capturing()) {
				orchestrator.profiler().start_capture("Auto-Tuned Preset", std::nullopt, size_t{90}, ImGui::GetTime());
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Clear Preset", ImVec2(100.0f, 24.0f))) {
			tuner.clear_saved_preset();
			if (settings_persist_callback) {
				settings_persist_callback();
			}
		}
	}
}

inline void render_auto_tuner_analysis_tab(
	Orchestrator::SimulationOrchestrator<1024>& orchestrator,
	Render::GeodesicComputePipeline* render_pipeline,
	const std::function<void()>& settings_persist_callback
) {
	auto& tuner = orchestrator.auto_tuner();
	auto& w = tuner.weights();
	const auto& hw = tuner.hardware();

	if (ImGui::CollapsingHeader("Hardware & Scene Capabilities", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::Columns(3, nullptr, false);
		ImGui::Text("CPU Logical Cores: %u", hw.logical_cpu_cores);
		ImGui::Text("Vulkan Compute: %s", hw.vulkan_compute_available ? "Available" : "Unavailable");
		ImGui::Text("Vulkan FP64: %s", hw.vulkan_fp64_supported ? "Supported" : "Emulated (DS/FP32)");
		ImGui::NextColumn();
		ImGui::Text("Multi-GPU Split: %s (%u GPUs)", hw.multi_gpu_available ? "Ready" : "Unavailable", hw.compatible_gpu_count);
		ImGui::Text("Scene GPU Eligible: %s", hw.gpu_supports_current_scene ? "Yes" : "No (CPU fallback)");
		ImGui::Text("Viewport: %ux%u | Bodies: %zu", hw.viewport_width, hw.viewport_height, hw.active_body_count);
		ImGui::NextColumn();
		ImGui::Text("Sky Cache Eligible: %s", hw.sky_cache_eligible ? "Yes" : "No");
		ImGui::Text("Tile Prepass Eligible: %s", (hw.has_primary_black_hole && hw.primary_disk_enabled) ? "No (Disk Active)" : "Yes");
		ImGui::Text("Metric: %s", hw.active_metric.c_str());
		ImGui::Columns(1);
	}

	if (ImGui::CollapsingHeader("Objective Weights & Search Configuration", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::TextDisabled("Quick Objective Presets:");
		ImGui::SameLine();
		bool weights_edited = false;
		if (ImGui::SmallButton("Balanced")) { w = Orchestrator::OptimizationWeights::preset_balanced(); weights_edited = true; }
		ImGui::SameLine();
		if (ImGui::SmallButton("Max FPS")) { w = Orchestrator::OptimizationWeights::preset_max_fps(); weights_edited = true; }
		ImGui::SameLine();
		if (ImGui::SmallButton("Visual Fidelity")) { w = Orchestrator::OptimizationWeights::preset_visual_fidelity(); weights_edited = true; }
		ImGui::SameLine();
		if (ImGui::SmallButton("Scientific Accuracy")) { w = Orchestrator::OptimizationWeights::preset_scientific_accuracy(); weights_edited = true; }
		ImGui::SameLine();
		if (ImGui::SmallButton("Low Tick Latency")) { w = Orchestrator::OptimizationWeights::preset_low_tick_latency(); weights_edited = true; }

		ImGui::Columns(2, nullptr, false);
		float w_fps = static_cast<float>(w.fps);
		float w_stab = static_cast<float>(w.stability);
		float w_tick = static_cast<float>(w.simulation_tick);
		float w_qual = static_cast<float>(w.render_quality);
		float w_acc = static_cast<float>(w.calculation_accuracy);
		float w_resp = static_cast<float>(w.responsiveness);
		float w_eff = static_cast<float>(w.efficiency);

		if (ImGui::SliderFloat("FPS Weight", &w_fps, 0.0f, 5.0f, "%.2f")) { w.fps = static_cast<double>(w_fps); weights_edited = true; }
		if (ImGui::SliderFloat("Stability Weight", &w_stab, 0.0f, 5.0f, "%.2f")) { w.stability = static_cast<double>(w_stab); weights_edited = true; }
		if (ImGui::SliderFloat("Sim Tick Weight", &w_tick, 0.0f, 5.0f, "%.2f")) { w.simulation_tick = static_cast<double>(w_tick); weights_edited = true; }
		if (ImGui::SliderFloat("Render Quality Weight", &w_qual, 0.0f, 5.0f, "%.2f")) { w.render_quality = static_cast<double>(w_qual); weights_edited = true; }
		if (ImGui::SliderFloat("Accuracy Weight", &w_acc, 0.0f, 5.0f, "%.2f")) { w.calculation_accuracy = static_cast<double>(w_acc); weights_edited = true; }
		if (ImGui::SliderFloat("Responsiveness Weight", &w_resp, 0.0f, 5.0f, "%.2f")) { w.responsiveness = static_cast<double>(w_resp); weights_edited = true; }
		if (ImGui::SliderFloat("Efficiency Weight", &w_eff, 0.0f, 5.0f, "%.2f")) { w.efficiency = static_cast<double>(w_eff); weights_edited = true; }

		ImGui::NextColumn();
		float tgt_fps = static_cast<float>(w.target_fps);
		float min_fps = static_cast<float>(w.minimum_acceptable_fps);
		if (ImGui::SliderFloat("Target FPS", &tgt_fps, 15.0f, 240.0f, "%.0f FPS")) { w.target_fps = static_cast<double>(tgt_fps); weights_edited = true; }
		if (ImGui::SliderFloat("Minimum Acceptable FPS", &min_fps, 5.0f, tgt_fps, "%.0f FPS")) { w.minimum_acceptable_fps = static_cast<double>(min_fps); weights_edited = true; }
		if (ImGui::Checkbox("Enforce Minimum FPS Floor", &w.enforce_minimum_fps)) { weights_edited = true; }

		const char* depth_labels[] = {
			"Quick (~12 candidates)",
			"Standard (~26 candidates)",
			"Deep (~40 candidates)",
			"Exhaustive (~65 candidates)",
			"Ultra-Exhaustive (~95 candidates)"
		};
		int depth_i = static_cast<int>(std::min(w.search_depth, 4U));
		if (ImGui::Combo("Search Depth", &depth_i, depth_labels, IM_ARRAYSIZE(depth_labels))) {
			w.search_depth = static_cast<uint32_t>(depth_i);
		}
		int passes_i = static_cast<int>(w.refinement_passes);
		if (ImGui::SliderInt("Refinement Passes", &passes_i, 1, 5)) {
			w.refinement_passes = static_cast<uint32_t>(passes_i);
		}
		int samples_i = static_cast<int>(w.samples_per_candidate);
		if (ImGui::SliderInt("Samples / Candidate", &samples_i, 2, 60)) {
			w.samples_per_candidate = static_cast<uint32_t>(samples_i);
		}
		int warmup_i = static_cast<int>(w.warmup_frames);
		if (ImGui::SliderInt("Warmup Frames", &warmup_i, 1, 12)) {
			w.warmup_frames = static_cast<uint32_t>(warmup_i);
		}
		float calm_s = static_cast<float>(w.calm_interval_seconds);
		if (ImGui::SliderFloat("Calm Interval (s)", &calm_s, 0.0f, 2.0f, "%.2f s")) {
			w.calm_interval_seconds = static_cast<double>(calm_s);
		}
		float conv_thr = static_cast<float>(w.convergence_threshold);
		if (ImGui::SliderFloat("Convergence Threshold", &conv_thr, 0.01f, 2.0f, "%.2f pts")) {
			w.convergence_threshold = static_cast<double>(conv_thr);
		}
		float max_dur = static_cast<float>(w.max_duration_seconds);
		if (ImGui::SliderFloat("Time Budget (0=Unlimited)", &max_dur, 0.0f, 1800.0f, "%.0f s")) {
			w.max_duration_seconds = static_cast<double>(max_dur);
		}
		ImGui::Checkbox("Joint Synergy Search", &w.joint_interaction_search);
		ImGui::SameLine();
		ImGui::Checkbox("GPU Visual Fidelity", &w.evaluate_gpu_visual_fidelity);
		ImGui::Checkbox("Auto-Capture Benchmark Run on Finish", &w.capture_benchmark_on_finish);
		ImGui::SameLine();
		ImGui::Checkbox("Live UI Sync", &w.live_ui_sync);
		ImGui::Columns(1);

		if (weights_edited && !tuner.evaluated_candidates().empty()) {
			tuner.rescore_evaluated_candidates();
		}
	}

	ImGui::Separator();
	detail::render_tuner_control_buttons(orchestrator, settings_persist_callback);
	detail::render_tuner_progress_card(tuner);

	if (tuner.has_saved_preset()) {
		ImGui::Spacing();
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.18f, 0.12f, 0.85f));
		if (ImGui::BeginChild("##SavedOptimalPresetCard", ImVec2(0.0f, 68.0f), true)) {
			ImGui::TextColored(ImVec4(0.40f, 0.98f, 0.55f, 1.0f), "Saved Optimal Preset (Score %.1f / 100): %s", tuner.saved_preset_score(), tuner.saved_preset_summary().c_str());
			if (!tuner.saved_preset_timestamp().empty()) {
				ImGui::SameLine();
				ImGui::TextDisabled("[%s]", tuner.saved_preset_timestamp().c_str());
			}
			if (ImGui::Button("Apply Optimal Preset", ImVec2(170.0f, 24.0f))) {
				detail::apply_tuner_profile_to_engine(
					orchestrator, render_pipeline, tuner.saved_preset(),
					Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET
				);
			}
			ImGui::SameLine();
			if (ImGui::Button("Record Benchmark Run", ImVec2(175.0f, 24.0f))) {
				detail::apply_tuner_profile_to_engine(
					orchestrator, render_pipeline, tuner.saved_preset(),
					Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET
				);
				if (!orchestrator.profiler().is_capturing()) {
					orchestrator.profiler().start_capture("Auto-Tuned Preset", std::nullopt, size_t{90}, ImGui::GetTime());
				}
			}
			ImGui::SameLine();
			if (ImGui::Button("Clear Preset", ImVec2(110.0f, 24.0f))) {
				tuner.clear_saved_preset();
				if (settings_persist_callback) {
					settings_persist_callback();
				}
			}
		}
		ImGui::EndChild();
		ImGui::PopStyleColor();
	}

	const auto& candidates = tuner.evaluated_candidates();
	if (candidates.empty()) {
		ImGui::TextDisabled("No candidates evaluated yet. Click 'Start Auto-Tune Analysis' to begin.");
		return;
	}

	static int selected_candidate_idx = -1;
	if (selected_candidate_idx < 0 || selected_candidate_idx >= static_cast<int>(candidates.size())) {
		selected_candidate_idx = tuner.best_candidate_index();
	}

	if (ImGui::CollapsingHeader("Evaluated Candidates", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::BeginTable("##AutoTunerCandidatesTable", 11, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Sortable, ImVec2(0.0f, 240.0f))) {
			ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 32.0f);
			ImGui::TableSetupColumn("Candidate", ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupColumn("Stage", ImGuiTableColumnFlags_WidthFixed, 95.0f);
			ImGui::TableSetupColumn("Path", ImGuiTableColumnFlags_WidthFixed, 72.0f);
			ImGui::TableSetupColumn("FPS", ImGuiTableColumnFlags_WidthFixed, 58.0f);
			ImGui::TableSetupColumn("Frame (ms)", ImGuiTableColumnFlags_WidthFixed, 74.0f);
			ImGui::TableSetupColumn("P95 (ms)", ImGuiTableColumnFlags_WidthFixed, 68.0f);
			ImGui::TableSetupColumn("Quality", ImGuiTableColumnFlags_WidthFixed, 58.0f);
			ImGui::TableSetupColumn("Accuracy", ImGuiTableColumnFlags_WidthFixed, 62.0f);
			ImGui::TableSetupColumn("Score", ImGuiTableColumnFlags_WidthFixed, 62.0f);
			ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoSort, 130.0f);
			ImGui::TableHeadersRow();

			std::vector<size_t> order(candidates.size());
			for (size_t i = 0; i < candidates.size(); ++i) order[i] = i;
			std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
				return candidates[a].composite_score > candidates[b].composite_score;
			});

			const int best_idx = tuner.best_candidate_index();
			for (const size_t idx : order) {
				const auto& c = candidates[idx];
				const bool is_best = (static_cast<int>(idx) == best_idx);
				const bool is_sel = (static_cast<int>(idx) == selected_candidate_idx);
				ImGui::TableNextRow();
				if (is_best) {
					ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(30, 85, 45, 90));
				} else if (is_sel) {
					ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(35, 60, 95, 80));
				}
				ImGui::PushID(static_cast<int>(idx));

				ImGui::TableSetColumnIndex(0);
				ImGui::Text("%u", c.candidate_index);

				ImGui::TableSetColumnIndex(1);
				if (ImGui::Selectable(c.label.c_str(), is_sel, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) {
					selected_candidate_idx = static_cast<int>(idx);
				}

				ImGui::TableSetColumnIndex(2);
				ImGui::TextUnformatted(c.stage_origin.c_str());

				ImGui::TableSetColumnIndex(3);
				ImGui::TextUnformatted(c.used_gpu_path ? (c.settings.multi_gpu_enabled ? "MultiGPU" : "GPU") : "CPU");

				ImGui::TableSetColumnIndex(4);
				ImGui::Text("%.1f", c.mean_fps);

				ImGui::TableSetColumnIndex(5);
				ImGui::Text("%.2f", c.mean_frame_time_ms);

				ImGui::TableSetColumnIndex(6);
				ImGui::Text("%.2f", c.p95_frame_time_ms);

				ImGui::TableSetColumnIndex(7);
				ImGui::Text("%.0f%%", c.score_render_quality * 100.0);

				ImGui::TableSetColumnIndex(8);
				ImGui::Text("%.0f%%", c.score_accuracy * 100.0);

				ImGui::TableSetColumnIndex(9);
				ImGui::TextColored(is_best ? ImVec4(0.4f, 1.0f, 0.5f, 1.0f) : ImVec4(0.9f, 0.9f, 0.9f, 1.0f), "%.1f", c.composite_score);

				ImGui::TableSetColumnIndex(10);
				if (ImGui::SmallButton("Apply")) {
					detail::apply_tuner_profile_to_engine(
						orchestrator, render_pipeline, c.settings,
						Orchestrator::SimulationOrchestrator<1024>::CUSTOM_PERFORMANCE_PRESET
					);
				}
				ImGui::SameLine();
				if (ImGui::SmallButton("Promote")) {
					tuner.promote_candidate_to_preset(idx);
					detail::apply_tuner_profile_to_engine(
						orchestrator, render_pipeline, c.settings,
						Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET
					);
					if (settings_persist_callback) {
						settings_persist_callback();
					}
				}
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
	}

	if (selected_candidate_idx >= 0 && selected_candidate_idx < static_cast<int>(candidates.size())) {
		const auto& sel = candidates[static_cast<size_t>(selected_candidate_idx)];
		if (ImGui::CollapsingHeader("Selected Candidate Inspector & Profiler Breakdown")) {
			ImGui::Text("Profile: %s", sel.settings.describe_short().c_str());
			ImGui::Text("Mean FPS: %.1f | Frame Time: %.2f ms (Median %.2f, P95 %.2f, P99 %.2f, StdDev %.2f) | Throughput: %.2f MPx/s",
				sel.mean_fps, sel.mean_frame_time_ms, sel.median_frame_time_ms, sel.p95_frame_time_ms, sel.p99_frame_time_ms, sel.std_dev_frame_time_ms, sel.throughput_mpx_s);
			ImGui::Text("Avg Iterations: %.1f | Ray Saturation: %.2f%% | Sim Tick: %.2f ms | Upload: %.2f ms",
				sel.mean_iterations, sel.ray_saturation_ratio * 100.0, sel.mean_sim_tick_ms, sel.mean_texture_upload_ms);
			if (sel.visual.valid) {
				ImGui::Text("GPU Visual Fidelity: %.2f%% (PSNR %.1f dB, SSIM %.4f, Edge %.4f)",
					sel.visual.gpu_fidelity * 100.0, sel.visual.psnr_db, sel.visual.ssim, sel.visual.edge_preservation);
			}
			ImGui::Text("Scores -> FPS: %.0f%% | Stability: %.0f%% | Sim: %.0f%% | Quality: %.0f%% | Accuracy: %.0f%% | Resp: %.0f%% | Eff: %.0f%%",
				sel.score_fps * 100.0, sel.score_stability * 100.0, sel.score_sim_tick * 100.0,
				sel.score_render_quality * 100.0, sel.score_accuracy * 100.0, sel.score_responsiveness * 100.0, sel.score_efficiency * 100.0);
			if (ImGui::Button("Apply & Capture 90-Frame Profiler Benchmark", ImVec2(320.0f, 24.0f))) {
				detail::apply_tuner_profile_to_engine(
					orchestrator, render_pipeline, sel.settings,
					Orchestrator::SimulationOrchestrator<1024>::CUSTOM_PERFORMANCE_PRESET
				);
				if (!orchestrator.profiler().is_capturing()) {
					orchestrator.profiler().start_capture(sel.label, std::nullopt, size_t{90}, ImGui::GetTime());
				}
			}
		}
	}

	const auto& sens = tuner.sensitivities();
	if (!sens.empty() && ImGui::CollapsingHeader("Parameter Sensitivity & Impact Ranking")) {
		std::vector<Orchestrator::ParameterSensitivityEntry> sorted_sens = sens;
		std::sort(sorted_sens.begin(), sorted_sens.end(), [](const auto& a, const auto& b) {
			return a.score_gain > b.score_gain;
		});
		if (ImGui::BeginTable("##TunerSensitivityTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
			ImGui::TableSetupColumn("Parameter Axis");
			ImGui::TableSetupColumn("Best Value");
			ImGui::TableSetupColumn("Score Delta");
			ImGui::TableSetupColumn("FPS Delta");
			ImGui::TableHeadersRow();
			for (const auto& entry : sorted_sens) {
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(entry.parameter_name.c_str());
				ImGui::TableSetColumnIndex(1); ImGui::TextUnformatted(entry.best_value_label.c_str());
				ImGui::TableSetColumnIndex(2); ImGui::TextColored(entry.score_gain >= 0.0 ? ImVec4(0.4f, 0.95f, 0.5f, 1.0f) : ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%+.2f", entry.score_gain);
				ImGui::TableSetColumnIndex(3); ImGui::Text("%+.1f FPS", entry.fps_delta);
			}
			ImGui::EndTable();
		}
	}

	if (candidates.size() >= 2U && ImGui::CollapsingHeader("Top Candidates Score & FPS Comparison")) {
		const size_t plot_n = std::min<size_t>(candidates.size(), 12U);
		std::vector<size_t> top_order(candidates.size());
		for (size_t i = 0; i < candidates.size(); ++i) top_order[i] = i;
		std::sort(top_order.begin(), top_order.end(), [&](size_t a, size_t b) {
			return candidates[a].composite_score > candidates[b].composite_score;
		});
		top_order.resize(plot_n);

		std::vector<double> xs_left(plot_n), xs_right(plot_n), scores(plot_n), fpss(plot_n);
		for (size_t i = 0; i < plot_n; ++i) {
			xs_left[i] = static_cast<double>(i) - 0.18;
			xs_right[i] = static_cast<double>(i) + 0.18;
			scores[i] = candidates[top_order[i]].composite_score;
			fpss[i] = candidates[top_order[i]].mean_fps;
		}
		if (ImPlot::BeginPlot("Top Candidates (Composite Score vs Mean FPS)", ImVec2(-1, 200))) {
			ImPlot::SetupAxes("Rank", "Value", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
			ImPlot::PlotBars("Composite Score", xs_left.data(), scores.data(), static_cast<int>(plot_n), 0.34);
			ImPlot::PlotBars("Mean FPS", xs_right.data(), fpss.data(), static_cast<int>(plot_n), 0.34);
			ImPlot::EndPlot();
		}
	}
}

}
