#pragma once

#include <imgui.h>
#include <implot.h>
#include "relativistic/orchestrator/command.hpp"
#include "relativistic/orchestrator/performance_auto_tuner.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/render/geodesic_compute_pipeline.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace Relativistic::UI {

namespace AutoTunerDetail {

inline void draw_process_stepper(const Orchestrator::PerformanceAutoTuner& tuner) noexcept {
	const auto phase = tuner.phase();
	const auto& w = tuner.weights();

	struct StepInfo {
		const char* title;
		int state;
	};

	const bool use_ref = w.evaluate_gpu_visual_fidelity;
	int s_ref = !use_ref ? 3 : (phase == Orchestrator::AutoTunerPhase::CapturingReference ? 1 : (tuner.has_reference_captured() || phase > Orchestrator::AutoTunerPhase::CapturingReference ? 2 : 0));
	int s_arch = (phase == Orchestrator::AutoTunerPhase::ExploringArchitecture) ? 1 : (phase == Orchestrator::AutoTunerPhase::RefiningParameters || phase == Orchestrator::AutoTunerPhase::VerifyingWinner || phase == Orchestrator::AutoTunerPhase::Completed ? 2 : 0);
	int s_refn = (phase == Orchestrator::AutoTunerPhase::RefiningParameters) ? 1 : (phase == Orchestrator::AutoTunerPhase::VerifyingWinner || phase == Orchestrator::AutoTunerPhase::Completed ? 2 : 0);
	int s_ver = (phase == Orchestrator::AutoTunerPhase::VerifyingWinner) ? 1 : (phase == Orchestrator::AutoTunerPhase::Completed ? 2 : 0);

	if (phase == Orchestrator::AutoTunerPhase::Paused) {
		if (!tuner.evaluated_candidates().empty()) s_arch = 1;
	}

	const std::array<StepInfo, 4> steps{{
		{"1. GPU Reference", s_ref},
		{"2. Pipeline & Arch", s_arch},
		{"3. Optimization", s_refn},
		{"4. Verification", s_ver}
	}};

	if (ImGui::BeginTable("##TunerStepper", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame)) {
		ImGui::TableNextRow();
		for (size_t i = 0; i < steps.size(); ++i) {
			ImGui::TableSetColumnIndex(static_cast<int>(i));
			const int st = steps[i].state;
			ImVec4 col(0.55f, 0.58f, 0.65f, 1.0f);
			const char* badge = "[Pending]";
			if (st == 1) {
				col = ImVec4(0.35f, 0.85f, 1.0f, 1.0f);
				badge = "[Active]";
			} else if (st == 2) {
				col = ImVec4(0.35f, 0.95f, 0.55f, 1.0f);
				badge = "[Done]";
			} else if (st == 3) {
				col = ImVec4(0.60f, 0.60f, 0.60f, 1.0f);
				badge = "[Skipped]";
			}
			ImGui::TextColored(col, "%s %s", steps[i].title, badge);
		}
		ImGui::EndTable();
	}
}

inline void draw_detailed_progress_bar(const Orchestrator::PerformanceAutoTuner& tuner) noexcept {
	const auto phase = tuner.phase();
	const float frac = tuner.progress_fraction();
	const double elapsed = tuner.elapsed_seconds();
	const double eta = tuner.estimated_remaining_seconds();

	char bar_text[192];
	if (phase == Orchestrator::AutoTunerPhase::CapturingReference) {
		std::snprintf(bar_text, sizeof(bar_text), "Capturing Reference Frame... (%.0f%% | %.1fs)", static_cast<double>(frac * 100.0f), elapsed);
	} else if (tuner.is_running()) {
		const char* sub_state = tuner.is_in_cooldown()
			? "Cooldown"
			: (tuner.warmup_remaining() > 0U ? "Warmup" : "Sampling");
		std::snprintf(
			bar_text, sizeof(bar_text),
			"%s | %s | Eval %zu/%u | %s %u/%u | %.1fs (ETA %.1fs)",
			Orchestrator::auto_tuner_phase_name(phase),
			tuner.active_candidate_label().c_str(),
			tuner.evaluated_candidates().size() + 1U,
			std::max(tuner.total_planned_steps(), 1U),
			sub_state,
			tuner.is_in_cooldown() ? 0U : (tuner.warmup_remaining() > 0U ? (tuner.warmup_total() - tuner.warmup_remaining()) : tuner.current_sample_index()),
			tuner.is_in_cooldown() ? 1U : (tuner.warmup_remaining() > 0U ? tuner.warmup_total() : tuner.target_sample_count()),
			elapsed,
			eta
		);
	} else if (phase == Orchestrator::AutoTunerPhase::Paused) {
		std::snprintf(bar_text, sizeof(bar_text), "Paused at %.0f%% (%zu evaluated, %.1fs elapsed)", static_cast<double>(frac * 100.0f), tuner.evaluated_candidates().size(), elapsed);
	} else if (phase == Orchestrator::AutoTunerPhase::Completed) {
		std::snprintf(bar_text, sizeof(bar_text), "Completed in %.1fs (%zu candidates evaluated)", elapsed, tuner.evaluated_candidates().size());
	} else if (phase == Orchestrator::AutoTunerPhase::Cancelled) {
		std::snprintf(bar_text, sizeof(bar_text), "Cancelled at %.1fs (%zu candidates evaluated)", elapsed, tuner.evaluated_candidates().size());
	} else {
		std::snprintf(bar_text, sizeof(bar_text), "Idle - Ready to optimize");
	}

	ImGui::ProgressBar(frac, ImVec2(-1.0f, 22.0f), bar_text);
	if (!tuner.status_message().empty()) {
		ImGui::TextDisabled("%s", tuner.status_message().c_str());
	}
}

inline void draw_double_constraint_row(const char* label, Orchestrator::DoubleConstraint& c, double abs_min, double abs_max, const char* fmt, double current_val) noexcept {
	ImGui::PushID(label);
	ImGui::TableNextRow();
	ImGui::TableSetColumnIndex(0);
	ImGui::TextUnformatted(label);

	ImGui::TableSetColumnIndex(1);
	const char* modes[] = {"Free", "Fixed", "Range"};
	int m = static_cast<int>(c.mode);
	ImGui::SetNextItemWidth(-1.0f);
	if (ImGui::Combo("##mode", &m, modes, 3)) {
		c.mode = static_cast<Orchestrator::ConstraintMode>(m);
		if (c.mode == Orchestrator::ConstraintMode::Fixed) {
			c.fixed_value = std::clamp(current_val, abs_min, abs_max);
		}
	}

	ImGui::TableSetColumnIndex(2);
	if (c.mode == Orchestrator::ConstraintMode::Fixed) {
		float v = static_cast<float>(c.fixed_value);
		ImGui::SetNextItemWidth(-1.0f);
		if (ImGui::DragFloat("##fixed", &v, static_cast<float>((abs_max - abs_min) * 0.005), static_cast<float>(abs_min), static_cast<float>(abs_max), fmt)) {
			c.fixed_value = std::clamp(static_cast<double>(v), abs_min, abs_max);
		}
	} else if (c.mode == Orchestrator::ConstraintMode::Range) {
		float lo = static_cast<float>(c.min_value);
		float hi = static_cast<float>(c.max_value);
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.48f);
		if (ImGui::DragFloat("##min", &lo, static_cast<float>((abs_max - abs_min) * 0.005), static_cast<float>(abs_min), static_cast<float>(abs_max), fmt)) {
			c.min_value = std::clamp(static_cast<double>(lo), abs_min, c.max_value);
		}
		ImGui::SameLine();
		ImGui::SetNextItemWidth(-1.0f);
		if (ImGui::DragFloat("##max", &hi, static_cast<float>((abs_max - abs_min) * 0.005), static_cast<float>(abs_min), static_cast<float>(abs_max), fmt)) {
			c.max_value = std::clamp(static_cast<double>(hi), c.min_value, abs_max);
		}
	} else {
		ImGui::TextDisabled("Unconstrained [%.4g .. %.4g]", abs_min, abs_max);
	}
	ImGui::PopID();
}

inline void draw_uint_constraint_row(const char* label, Orchestrator::UintConstraint& c, uint32_t abs_min, uint32_t abs_max, uint32_t current_val) noexcept {
	ImGui::PushID(label);
	ImGui::TableNextRow();
	ImGui::TableSetColumnIndex(0);
	ImGui::TextUnformatted(label);

	ImGui::TableSetColumnIndex(1);
	const char* modes[] = {"Free", "Fixed", "Range"};
	int m = static_cast<int>(c.mode);
	ImGui::SetNextItemWidth(-1.0f);
	if (ImGui::Combo("##mode", &m, modes, 3)) {
		c.mode = static_cast<Orchestrator::ConstraintMode>(m);
		if (c.mode == Orchestrator::ConstraintMode::Fixed) {
			c.fixed_value = std::clamp(current_val, abs_min, abs_max);
		}
	}

	ImGui::TableSetColumnIndex(2);
	if (c.mode == Orchestrator::ConstraintMode::Fixed) {
		int v = static_cast<int>(c.fixed_value);
		ImGui::SetNextItemWidth(-1.0f);
		if (ImGui::DragInt("##fixed", &v, 1.0f, static_cast<int>(abs_min), static_cast<int>(abs_max))) {
			c.fixed_value = static_cast<uint32_t>(std::clamp(v, static_cast<int>(abs_min), static_cast<int>(abs_max)));
		}
	} else if (c.mode == Orchestrator::ConstraintMode::Range) {
		int lo = static_cast<int>(c.min_value);
		int hi = static_cast<int>(c.max_value);
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.48f);
		if (ImGui::DragInt("##min", &lo, 1.0f, static_cast<int>(abs_min), static_cast<int>(abs_max))) {
			c.min_value = static_cast<uint32_t>(std::clamp(lo, static_cast<int>(abs_min), static_cast<int>(c.max_value)));
		}
		ImGui::SameLine();
		ImGui::SetNextItemWidth(-1.0f);
		if (ImGui::DragInt("##max", &hi, 1.0f, static_cast<int>(abs_min), static_cast<int>(abs_max))) {
			c.max_value = static_cast<uint32_t>(std::clamp(hi, static_cast<int>(c.min_value), static_cast<int>(abs_max)));
		}
	} else {
		ImGui::TextDisabled("Unconstrained [%u .. %u]", abs_min, abs_max);
	}
	ImGui::PopID();
}

inline void draw_bool_constraint_row(const char* label, Orchestrator::BoolConstraint& c, bool current_val) noexcept {
	ImGui::PushID(label);
	ImGui::TableNextRow();
	ImGui::TableSetColumnIndex(0);
	ImGui::TextUnformatted(label);

	ImGui::TableSetColumnIndex(1);
	const char* modes[] = {"Free", "Fixed"};
	int m = (c.mode == Orchestrator::ConstraintMode::Fixed) ? 1 : 0;
	ImGui::SetNextItemWidth(-1.0f);
	if (ImGui::Combo("##mode", &m, modes, 2)) {
		c.mode = (m == 1) ? Orchestrator::ConstraintMode::Fixed : Orchestrator::ConstraintMode::Free;
		if (c.mode == Orchestrator::ConstraintMode::Fixed) {
			c.fixed_value = current_val;
		}
	}

	ImGui::TableSetColumnIndex(2);
	if (c.mode == Orchestrator::ConstraintMode::Fixed) {
		ImGui::Checkbox(c.fixed_value ? "Locked ON" : "Locked OFF", &c.fixed_value);
	} else {
		ImGui::TextDisabled("Tuner explores ON / OFF");
	}
	ImGui::PopID();
}

inline void draw_preset_history_section(
	Orchestrator::SimulationOrchestrator<1024>& orchestrator,
	const std::function<void()>& persist_cb
) noexcept {
	auto& tuner = orchestrator.auto_tuner();
	const auto& presets = tuner.saved_presets();
	static int rename_idx = -1;
	static char rename_buf[96]{};

	if (presets.empty() && !tuner.has_saved_preset()) {
		ImGui::TextDisabled("No Auto-Tuned presets saved yet. Run the optimizer to generate and save optimal presets.");
		return;
	}

	if (presets.empty() && tuner.has_saved_preset()) {
		ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), "Active Saved Preset (Score %.1f/100)", tuner.saved_preset_score());
		ImGui::TextWrapped("%s", tuner.saved_preset_summary().c_str());
		if (ImGui::Button("Apply Saved Preset")) {
			orchestrator.apply_performance_preset(Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET);
		}
		return;
	}

	if (ImGui::BeginTable("##SavedTunerPresets", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
		ImGui::TableSetupColumn("Active", ImGuiTableColumnFlags_WidthFixed, 54.0f);
		ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.4f);
		ImGui::TableSetupColumn("Score", ImGuiTableColumnFlags_WidthFixed, 64.0f);
		ImGui::TableSetupColumn("FPS", ImGuiTableColumnFlags_WidthFixed, 58.0f);
		ImGui::TableSetupColumn("Profile Summary", ImGuiTableColumnFlags_WidthStretch, 1.8f);
		ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthFixed, 170.0f);
		ImGui::TableHeadersRow();

		for (size_t i = 0; i < presets.size(); ++i) {
			const auto& p = presets[i];
			const bool is_active = (static_cast<int>(i) == tuner.active_preset_index());
			ImGui::TableNextRow();
			ImGui::PushID(static_cast<int>(i));

			ImGui::TableSetColumnIndex(0);
			if (ImGui::RadioButton("##act", is_active)) {
				tuner.select_saved_preset(i);
				if (persist_cb) persist_cb();
			}

			ImGui::TableSetColumnIndex(1);
			ImGui::TextUnformatted(p.name.c_str());
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
				ImGui::BeginTooltip();
				ImGui::Text("Timestamp: %s", p.timestamp.c_str());
				if (!p.algorithm_name.empty()) ImGui::Text("Algorithm: %s", p.algorithm_name.c_str());
				if (!p.metric_name.empty()) ImGui::Text("Metric: %s", p.metric_name.c_str());
				ImGui::EndTooltip();
			}

			ImGui::TableSetColumnIndex(2);
			ImGui::Text("%.1f", p.score);

			ImGui::TableSetColumnIndex(3);
			ImGui::Text("%.1f", p.mean_fps);

			ImGui::TableSetColumnIndex(4);
			ImGui::TextUnformatted(p.summary.c_str());

			ImGui::TableSetColumnIndex(5);
			if (ImGui::SmallButton("Apply")) {
				tuner.select_saved_preset(i);
				orchestrator.apply_performance_preset(Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET);
				if (persist_cb) persist_cb();
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("Rename")) {
				rename_idx = static_cast<int>(i);
				std::strncpy(rename_buf, p.name.c_str(), sizeof(rename_buf) - 1);
				rename_buf[sizeof(rename_buf) - 1] = '\0';
				ImGui::OpenPopup("RenamePresetPopup");
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("Del")) {
				tuner.delete_saved_preset(i);
				if (persist_cb) persist_cb();
				ImGui::PopID();
				break;
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	if (ImGui::BeginPopupModal("RenamePresetPopup", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::InputText("Preset Name", rename_buf, sizeof(rename_buf));
		if (ImGui::Button("Save", ImVec2(90.0f, 0.0f))) {
			if (rename_idx >= 0) {
				tuner.rename_saved_preset(static_cast<size_t>(rename_idx), rename_buf);
				if (persist_cb) persist_cb();
			}
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel", ImVec2(90.0f, 0.0f))) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

}

inline void render_auto_tuner_settings_section(
	Orchestrator::SimulationOrchestrator<1024>& orchestrator,
	Render::GeodesicComputePipeline* render_pipeline,
	bool* performance_analysis_open_state,
	const std::function<void()>& persist_cb
) noexcept {
	auto& tuner = orchestrator.auto_tuner();
	auto& w = tuner.weights();

	AutoTunerDetail::draw_detailed_progress_bar(tuner);
	ImGui::Spacing();

	if (!tuner.is_active()) {
		if (ImGui::Button("Start Auto-Tuner", ImVec2(150.0f, 26.0f))) {
			tuner.start(orchestrator.capture_performance_profile());
		}
	} else {
		if (tuner.is_paused()) {
			if (ImGui::Button("Resume", ImVec2(90.0f, 26.0f))) tuner.resume();
		} else {
			if (ImGui::Button("Pause", ImVec2(90.0f, 26.0f))) tuner.pause();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel & Restore", ImVec2(130.0f, 26.0f))) tuner.cancel(true);
	}

	if (performance_analysis_open_state != nullptr) {
		ImGui::SameLine();
		if (ImGui::Button("Open Full Auto-Tuner Studio...", ImVec2(210.0f, 26.0f))) {
			*performance_analysis_open_state = true;
		}
	}

	int alg_idx = static_cast<int>(w.algorithm);
	const char* alg_names[] = {
		"Coordinate Descent & Synergy",
		"Simulated Annealing",
		"Evolutionary Search",
		"Quasi-Random Sobol + Polish",
		"Bayesian Surrogate (UCB)"
	};
	ImGui::SetNextItemWidth(240.0f);
	if (ImGui::Combo("Optimization Algorithm", &alg_idx, alg_names, IM_ARRAYSIZE(alg_names))) {
		w.algorithm = static_cast<Orchestrator::TunerOptimizationAlgorithm>(alg_idx);
		if (persist_cb) persist_cb();
	}
	render_setting_tooltip(Orchestrator::tuner_algorithm_description(w.algorithm));

	if (tuner.has_saved_preset()) {
		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), "Saved Optimal Presets (%zu)", std::max<size_t>(tuner.saved_presets().size(), 1U));
		AutoTunerDetail::draw_preset_history_section(orchestrator, persist_cb);
	}
	static_cast<void>(render_pipeline);
}

inline void render_auto_tuner_analysis_tab(
	Orchestrator::SimulationOrchestrator<1024>& orchestrator,
	Render::GeodesicComputePipeline* render_pipeline,
	const std::function<void()>& persist_cb
) noexcept {
	auto& tuner = orchestrator.auto_tuner();
	auto& w = tuner.weights();
	const auto& hw = tuner.hardware();

	AutoTunerDetail::draw_process_stepper(tuner);
	ImGui::Spacing();
	AutoTunerDetail::draw_detailed_progress_bar(tuner);
	ImGui::Spacing();

	if (!tuner.is_active()) {
		if (ImGui::Button("Start Optimization", ImVec2(160.0f, 28.0f))) {
			tuner.start(orchestrator.capture_performance_profile());
		}
	} else {
		if (tuner.is_paused()) {
			if (ImGui::Button("Resume", ImVec2(100.0f, 28.0f))) tuner.resume();
		} else {
			if (ImGui::Button("Pause", ImVec2(100.0f, 28.0f))) tuner.pause();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel & Restore", ImVec2(140.0f, 28.0f))) tuner.cancel(true);
		ImGui::SameLine();
		if (ImGui::Button("Stop & Keep Best", ImVec2(140.0f, 28.0f))) tuner.cancel(false);
	}

	const int best_idx = tuner.best_candidate_index();
	const auto& evaluated = tuner.evaluated_candidates();
	if (best_idx >= 0 && static_cast<size_t>(best_idx) < evaluated.size()) {
		const auto& best = evaluated[static_cast<size_t>(best_idx)];
		ImGui::SameLine();
		if (ImGui::Button("Apply Best Now", ImVec2(130.0f, 28.0f))) {
			orchestrator.apply_performance_profile(best.settings);
			orchestrator.parameters().performance_preset = Orchestrator::SimulationOrchestrator<1024>::CUSTOM_PERFORMANCE_PRESET;
		}
		ImGui::SameLine();
		if (ImGui::Button("Save Best to Presets", ImVec2(150.0f, 28.0f))) {
			tuner.promote_candidate_to_preset(static_cast<size_t>(best_idx));
			if (persist_cb) persist_cb();
		}
		ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), "Current Best: %s | Score %.1f/100 | %.1f FPS (%.2f ms) | %s",
			best.label.c_str(), best.composite_score, best.mean_fps, best.mean_frame_time_ms, best.settings.describe_short().c_str());
	}

	ImGui::Spacing();
	if (ImGui::BeginTabBar("##AutoTunerSubTabs")) {
		if (ImGui::BeginTabItem("Algorithm & Pipelines")) {
			int alg_idx = static_cast<int>(w.algorithm);
			const char* alg_names[] = {
				"Coordinate Descent & Synergy",
				"Simulated Annealing",
				"Evolutionary Search",
				"Quasi-Random Sobol + Polish",
				"Bayesian Surrogate (UCB)"
			};
			ImGui::SetNextItemWidth(260.0f);
			if (ImGui::Combo("Optimization Algorithm", &alg_idx, alg_names, IM_ARRAYSIZE(alg_names))) {
				w.algorithm = static_cast<Orchestrator::TunerOptimizationAlgorithm>(alg_idx);
			}
			ImGui::TextWrapped("%s", Orchestrator::tuner_algorithm_description(w.algorithm));
			ImGui::Separator();

			ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Allowed Compute Pipelines & Precisions");
			render_setting_tooltip("Select which hardware backends and floating-point precision modes the auto-tuner is allowed to search.");
			const bool gpu_avail = hw.vulkan_compute_available && hw.gpu_supports_current_scene;
			const bool fp64_avail = gpu_avail && hw.vulkan_fp64_supported;
			const bool mgpu_avail = gpu_avail && hw.multi_gpu_available;

			ImGui::Columns(2, nullptr, false);
			if (!fp64_avail) ImGui::BeginDisabled(true);
			ImGui::Checkbox("GPU Vulkan FP64", &w.pipeline_mask.allow_gpu_fp64);
			if (!fp64_avail) ImGui::EndDisabled();

			if (!gpu_avail) ImGui::BeginDisabled(true);
			ImGui::Checkbox("GPU Vulkan Double-Single", &w.pipeline_mask.allow_gpu_ds);
			ImGui::Checkbox("GPU Vulkan FP32", &w.pipeline_mask.allow_gpu_fp32);
			if (!gpu_avail) ImGui::EndDisabled();

			if (!mgpu_avail) ImGui::BeginDisabled(true);
			ImGui::Checkbox("Multi-GPU Split", &w.pipeline_mask.allow_multi_gpu);
			if (!mgpu_avail) ImGui::EndDisabled();

			ImGui::NextColumn();
			ImGui::Checkbox("CPU SIMD/Scalar FP64", &w.pipeline_mask.allow_cpu_fp64);
			ImGui::Checkbox("CPU Double-Single", &w.pipeline_mask.allow_cpu_ds);
			ImGui::Checkbox("CPU SIMD/Scalar FP32", &w.pipeline_mask.allow_cpu_fp32);
			ImGui::Columns(1);

			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Search Budget & Sampling");
			int depth = static_cast<int>(w.search_depth);
			int passes = static_cast<int>(w.refinement_passes);
			int samples = static_cast<int>(w.samples_per_candidate);
			int warmup = static_cast<int>(w.warmup_frames);
			float max_dur = static_cast<float>(w.max_duration_seconds);
			if (ImGui::SliderInt("Search Depth", &depth, 0, 4)) w.search_depth = static_cast<uint32_t>(depth);
			if (ImGui::SliderInt("Refinement Passes", &passes, 1, 5)) w.refinement_passes = static_cast<uint32_t>(passes);
			if (ImGui::SliderInt("Samples Per Candidate", &samples, 2, 30)) w.samples_per_candidate = static_cast<uint32_t>(samples);
			if (ImGui::SliderInt("Warmup Frames", &warmup, 1, 8)) w.warmup_frames = static_cast<uint32_t>(warmup);
			if (ImGui::SliderFloat("Time Budget (s, 0=unlimited)", &max_dur, 0.0f, 300.0f, "%.0f s")) w.max_duration_seconds = static_cast<double>(max_dur);
			ImGui::Checkbox("Evaluate GPU Visual Fidelity (SSIM/PSNR)", &w.evaluate_gpu_visual_fidelity);
			ImGui::Checkbox("Capture Benchmark Run On Finish", &w.capture_benchmark_on_finish);
			ImGui::EndTabItem();
		}

		if (ImGui::BeginTabItem("Objective Weights")) {
			if (ImGui::Button("Balanced")) w = Orchestrator::OptimizationWeights::preset_balanced();
			ImGui::SameLine();
			if (ImGui::Button("Max FPS")) w = Orchestrator::OptimizationWeights::preset_max_fps();
			ImGui::SameLine();
			if (ImGui::Button("Visual Fidelity")) w = Orchestrator::OptimizationWeights::preset_visual_fidelity();
			ImGui::SameLine();
			if (ImGui::Button("Scientific Accuracy")) w = Orchestrator::OptimizationWeights::preset_scientific_accuracy();
			ImGui::SameLine();
			if (ImGui::Button("Low Tick Latency")) w = Orchestrator::OptimizationWeights::preset_low_tick_latency();

			float wf = static_cast<float>(w.fps);
			float ws = static_cast<float>(w.stability);
			float wt = static_cast<float>(w.simulation_tick);
			float wq = static_cast<float>(w.render_quality);
			float wa = static_cast<float>(w.calculation_accuracy);
			float wr = static_cast<float>(w.responsiveness);
			float we = static_cast<float>(w.efficiency);
			float tfps = static_cast<float>(w.target_fps);
			float mfps = static_cast<float>(w.minimum_acceptable_fps);

			bool changed = false;
			changed |= ImGui::SliderFloat("FPS Weight", &wf, 0.0f, 5.0f, "%.2f");
			changed |= ImGui::SliderFloat("Stability Weight", &ws, 0.0f, 5.0f, "%.2f");
			changed |= ImGui::SliderFloat("Simulation Tick Weight", &wt, 0.0f, 5.0f, "%.2f");
			changed |= ImGui::SliderFloat("Render Quality Weight", &wq, 0.0f, 5.0f, "%.2f");
			changed |= ImGui::SliderFloat("Accuracy Weight", &wa, 0.0f, 5.0f, "%.2f");
			changed |= ImGui::SliderFloat("Responsiveness Weight", &wr, 0.0f, 5.0f, "%.2f");
			changed |= ImGui::SliderFloat("Efficiency Weight", &we, 0.0f, 5.0f, "%.2f");
			changed |= ImGui::SliderFloat("Target FPS", &tfps, 15.0f, 240.0f, "%.0f FPS");
			changed |= ImGui::SliderFloat("Minimum Acceptable FPS", &mfps, 5.0f, 120.0f, "%.0f FPS");
			changed |= ImGui::Checkbox("Enforce Minimum FPS Floor", &w.enforce_minimum_fps);

			if (changed) {
				w.fps = static_cast<double>(wf); w.stability = static_cast<double>(ws); w.simulation_tick = static_cast<double>(wt);
				w.render_quality = static_cast<double>(wq); w.calculation_accuracy = static_cast<double>(wa);
				w.responsiveness = static_cast<double>(wr); w.efficiency = static_cast<double>(we);
				w.target_fps = static_cast<double>(tfps); w.minimum_acceptable_fps = static_cast<double>(mfps);
				tuner.rescore_evaluated_candidates();
			}
			ImGui::EndTabItem();
		}

		if (ImGui::BeginTabItem("Parameter Constraints")) {
			const auto cur = orchestrator.capture_performance_profile();
			if (ImGui::Button("Unlock All (Free)")) {
				w.constraints.reset_all();
			}
			ImGui::SameLine();
			if (ImGui::Button("Lock All to Current")) {
				auto& c = w.constraints;
				c.resolution_scale.mode = Orchestrator::ConstraintMode::Fixed; c.resolution_scale.fixed_value = cur.resolution_scale;
				c.max_ray_steps.mode = Orchestrator::ConstraintMode::Fixed; c.max_ray_steps.fixed_value = cur.max_ray_steps;
				c.far_field_step_scale.mode = Orchestrator::ConstraintMode::Fixed; c.far_field_step_scale.fixed_value = cur.far_field_step_scale;
				c.space_skipping_enabled.mode = Orchestrator::ConstraintMode::Fixed; c.space_skipping_enabled.fixed_value = cur.space_skipping_enabled;
				c.lod_enabled.mode = Orchestrator::ConstraintMode::Fixed; c.lod_enabled.fixed_value = cur.lod_enabled;
				c.reconstruction_mode.mode = Orchestrator::ConstraintMode::Fixed; c.reconstruction_mode.fixed_value = cur.reconstruction_mode;
				c.spectral_lut_enabled.mode = Orchestrator::ConstraintMode::Fixed; c.spectral_lut_enabled.fixed_value = cur.spectral_lut_enabled;
				c.sky_cache_enabled.mode = Orchestrator::ConstraintMode::Fixed; c.sky_cache_enabled.fixed_value = cur.sky_cache_enabled;
			}
			render_setting_tooltip("Fix specific parameters to an exact value or constrain them to a custom interval so the optimizer only tunes the remaining free parameters.");

			if (ImGui::BeginTable("##ConstraintsTable", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0.0f, 340.0f))) {
				ImGui::TableSetupColumn("Parameter", ImGuiTableColumnFlags_WidthFixed, 220.0f);
				ImGui::TableSetupColumn("Constraint", ImGuiTableColumnFlags_WidthFixed, 100.0f);
				ImGui::TableSetupColumn("Fixed Value / Interval [Min .. Max]", ImGuiTableColumnFlags_WidthStretch);
				ImGui::TableHeadersRow();

				auto& c = w.constraints;
				AutoTunerDetail::draw_double_constraint_row("Internal Render Scale", c.resolution_scale, 0.15, 2.0, "%.2f", cur.resolution_scale);
				AutoTunerDetail::draw_uint_constraint_row("Max Geodesic Steps", c.max_ray_steps, 128U, 32768U, cur.max_ray_steps);
				AutoTunerDetail::draw_double_constraint_row("Far-Field Step Multiplier", c.far_field_step_scale, 1.0, 15.0, "%.2f", cur.far_field_step_scale);
				AutoTunerDetail::draw_double_constraint_row("Polar Guard Precision", c.pole_guard_precision_scale, 0.05, 10.0, "%.2f", cur.pole_guard_precision_scale);
				AutoTunerDetail::draw_bool_constraint_row("Adaptive Space-Skipping", c.space_skipping_enabled, cur.space_skipping_enabled);
				AutoTunerDetail::draw_double_constraint_row("Space-Skip Radius (M)", c.space_skip_radius_scale, 5.0, 1000.0, "%.1f", cur.space_skip_radius_scale);
				AutoTunerDetail::draw_bool_constraint_row("Distance LOD", c.lod_enabled, cur.lod_enabled);
				AutoTunerDetail::draw_double_constraint_row("LOD Distance (M)", c.lod_distance_scale, 10.0, 50000.0, "%.0f", cur.lod_distance_scale);
				AutoTunerDetail::draw_uint_constraint_row("LOD Reduced Steps", c.lod_reduced_ray_steps, 16U, 4096U, cur.lod_reduced_ray_steps);
				AutoTunerDetail::draw_uint_constraint_row("Reconstruction Mode (0-2)", c.reconstruction_mode, 0U, 2U, cur.reconstruction_mode);
				AutoTunerDetail::draw_bool_constraint_row("Blackbody Spectral LUT", c.spectral_lut_enabled, cur.spectral_lut_enabled);
				AutoTunerDetail::draw_uint_constraint_row("Spectral LUT Size", c.spectral_lut_size, 128U, 4096U, cur.spectral_lut_size);
				AutoTunerDetail::draw_bool_constraint_row("Procedural Sky Cache", c.sky_cache_enabled, cur.sky_cache_enabled);
				AutoTunerDetail::draw_uint_constraint_row("Sky Cache Res (0-2)", c.sky_cache_resolution, 0U, 2U, cur.sky_cache_resolution);
				AutoTunerDetail::draw_uint_constraint_row("GPU Band Pipeline Depth", c.gpu_band_pipeline_depth, 1U, 3U, cur.gpu_band_pipeline_depth);
				AutoTunerDetail::draw_bool_constraint_row("Async PBO Streaming", c.async_pbo_streaming_enabled, cur.async_pbo_streaming_enabled);
				AutoTunerDetail::draw_bool_constraint_row("GPU Presentation Grading", c.gpu_post_processing_enabled, cur.gpu_post_processing_enabled);
				AutoTunerDetail::draw_bool_constraint_row("Dynamic Resolution", c.dynamic_resolution_enabled, cur.dynamic_resolution_enabled);
				AutoTunerDetail::draw_bool_constraint_row("Interlaced Rendering", c.interlace_rendering_enabled, cur.interlace_rendering_enabled);
				AutoTunerDetail::draw_bool_constraint_row("Adaptive Tile Prepass", c.adaptive_tile_prepass_enabled, cur.adaptive_tile_prepass_enabled);
				AutoTunerDetail::draw_bool_constraint_row("3D Body Spatial BVH", c.body_bvh_enabled, cur.body_bvh_enabled);
				AutoTunerDetail::draw_uint_constraint_row("Body Lighting Detail (0-2)", c.body_lighting_detail, 0U, 2U, cur.body_lighting_detail);
				AutoTunerDetail::draw_uint_constraint_row("Step Controller (0-2)", c.step_controller_mode, 0U, 2U, cur.step_controller_mode);
				AutoTunerDetail::draw_bool_constraint_row("CPU Analytic Christoffel", c.cpu_analytic_christoffel, cur.cpu_analytic_christoffel);
				ImGui::EndTable();
			}
			ImGui::EndTabItem();
		}

		if (ImGui::BeginTabItem("Results & Pareto Plot")) {
			if (evaluated.empty()) {
				ImGui::TextDisabled("No candidates evaluated yet.");
			} else {
				std::vector<double> xs, ys;
				xs.reserve(evaluated.size());
				ys.reserve(evaluated.size());
				double max_fps = 10.0;
				for (const auto& ev : evaluated) {
					xs.push_back(ev.mean_fps);
					ys.push_back(ev.composite_score);
					max_fps = std::max(max_fps, ev.mean_fps);
				}
				if (ImPlot::BeginPlot("Score vs FPS Frontier", ImVec2(-1.0f, 220.0f))) {
					ImPlot::SetupAxes("Mean FPS", "Composite Score (0-100)");
					ImPlot::SetupAxisLimits(ImAxis_X1, 0.0, max_fps * 1.1, ImPlotCond_Once);
					ImPlot::SetupAxisLimits(ImAxis_Y1, 0.0, 105.0, ImPlotCond_Once);
					ImPlot::PlotScatter("Evaluated Candidates", xs.data(), ys.data(), static_cast<int>(xs.size()));
					if (best_idx >= 0 && static_cast<size_t>(best_idx) < evaluated.size()) {
						double bx = evaluated[static_cast<size_t>(best_idx)].mean_fps;
						double by = evaluated[static_cast<size_t>(best_idx)].composite_score;
						ImPlot::PlotScatter("Winner", &bx, &by, 1);
					}
					ImPlot::EndPlot();
				}

				if (ImGui::BeginTable("##CandidateLeaderboard", 7, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0.0f, 220.0f))) {
					ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 30.0f);
					ImGui::TableSetupColumn("Candidate", ImGuiTableColumnFlags_WidthStretch, 1.3f);
					ImGui::TableSetupColumn("Score", ImGuiTableColumnFlags_WidthFixed, 60.0f);
					ImGui::TableSetupColumn("FPS", ImGuiTableColumnFlags_WidthFixed, 60.0f);
					ImGui::TableSetupColumn("Frame (ms)", ImGuiTableColumnFlags_WidthFixed, 76.0f);
					ImGui::TableSetupColumn("Path & Profile", ImGuiTableColumnFlags_WidthStretch, 1.5f);
					ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 120.0f);
					ImGui::TableHeadersRow();

					for (size_t i = 0; i < evaluated.size(); ++i) {
						const auto& ev = evaluated[i];
						ImGui::TableNextRow();
						ImGui::PushID(static_cast<int>(i));
						ImGui::TableSetColumnIndex(0); ImGui::Text("%u", ev.candidate_index);
						ImGui::TableSetColumnIndex(1);
						if (static_cast<int>(i) == best_idx) {
							ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), "%s *", ev.label.c_str());
						} else {
							ImGui::TextUnformatted(ev.label.c_str());
						}
						ImGui::TableSetColumnIndex(2); ImGui::Text("%.1f", ev.composite_score);
						ImGui::TableSetColumnIndex(3); ImGui::Text("%.1f", ev.mean_fps);
						ImGui::TableSetColumnIndex(4); ImGui::Text("%.2f", ev.mean_frame_time_ms);
						ImGui::TableSetColumnIndex(5); ImGui::TextUnformatted(ev.settings.describe_short().c_str());
						ImGui::TableSetColumnIndex(6);
						if (ImGui::SmallButton("Apply")) {
							orchestrator.apply_performance_profile(ev.settings);
							orchestrator.parameters().performance_preset = Orchestrator::SimulationOrchestrator<1024>::CUSTOM_PERFORMANCE_PRESET;
						}
						ImGui::SameLine();
						if (ImGui::SmallButton("Save")) {
							tuner.promote_candidate_to_preset(i);
							if (persist_cb) persist_cb();
						}
						ImGui::PopID();
					}
					ImGui::EndTable();
				}
			}
			ImGui::EndTabItem();
		}

		if (ImGui::BeginTabItem("Saved Presets History")) {
			AutoTunerDetail::draw_preset_history_section(orchestrator, persist_cb);
			ImGui::EndTabItem();
		}

		ImGui::EndTabBar();
	}
	static_cast<void>(render_pipeline);
}

}
