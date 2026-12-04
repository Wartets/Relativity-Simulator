#pragma once

#include <imgui.h>
#include <implot.h>
#include "relativistic/orchestrator/performance_auto_tuner.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/render/geodesic_compute_pipeline.hpp"
#include "relativistic/ui/utils/numeric_slider_utils.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace Relativistic::UI {

namespace Detail {

inline void render_tuner_hardware_summary(const Orchestrator::HardwareCapabilities& hw) noexcept {
	ImGui::Text(
		"CPU Threads: %u | Vulkan Compute: %s%s | Viewport: %ux%u | Bodies: %zu",
		hw.logical_cpu_cores,
		hw.vulkan_compute_available ? (hw.gpu_supports_current_scene ? "Active" : "Unsupported Metric") : "Unavailable",
		hw.vulkan_compute_available ? (hw.vulkan_fp64_supported ? " (FP64)" : " (FP32)") : "",
		hw.viewport_width,
		hw.viewport_height,
		hw.active_body_count
	);
	if (!hw.gl_renderer.empty()) {
		ImGui::TextDisabled("Renderer: %s | Metric: %s", hw.gl_renderer.c_str(), hw.active_metric.c_str());
	}
}

inline void render_tuner_weight_sliders(Orchestrator::PerformanceAutoTuner& tuner, bool locked) noexcept {
	auto& w = tuner.weights();
	if (locked) {
		ImGui::BeginDisabled(true);
	}

	ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.65f, 1.0f), "Priority Profiles:");
	ImGui::SameLine();
	if (ImGui::SmallButton("Balanced")) { w = Orchestrator::OptimizationWeights::preset_balanced(); }
	ImGui::SameLine();
	if (ImGui::SmallButton("Max FPS")) { w = Orchestrator::OptimizationWeights::preset_max_fps(); }
	ImGui::SameLine();
	if (ImGui::SmallButton("Visual Quality")) { w = Orchestrator::OptimizationWeights::preset_visual_fidelity(); }
	ImGui::SameLine();
	if (ImGui::SmallButton("Scientific Accuracy")) { w = Orchestrator::OptimizationWeights::preset_scientific_accuracy(); }
	ImGui::SameLine();
	if (ImGui::SmallButton("Low Tick Latency")) { w = Orchestrator::OptimizationWeights::preset_low_tick_latency(); }

	float w_fps = static_cast<float>(w.fps);
	if (ImGui::SliderFloat("FPS Weight", &w_fps, 0.0f, 5.0f, "%.2f")) { w.fps = static_cast<double>(w_fps); }
	render_setting_tooltip("Importance of high rendering frame rate.");

	float w_stab = static_cast<float>(w.stability);
	if (ImGui::SliderFloat("Frame Stability Weight", &w_stab, 0.0f, 5.0f, "%.2f")) { w.stability = static_cast<double>(w_stab); }
	render_setting_tooltip("Penalizes frame-time jitter and stutters.");

	float w_tick = static_cast<float>(w.simulation_tick);
	if (ImGui::SliderFloat("Simulation Tick Time Weight", &w_tick, 0.0f, 5.0f, "%.2f")) { w.simulation_tick = static_cast<double>(w_tick); }
	render_setting_tooltip("Importance of fast logical physics tick and N-body solver evaluation.");

	float w_qual = static_cast<float>(w.render_quality);
	if (ImGui::SliderFloat("Render Quality Weight", &w_qual, 0.0f, 5.0f, "%.2f")) { w.render_quality = static_cast<double>(w_qual); }
	render_setting_tooltip("Importance of internal resolution scale, pixel filtering, surface detail, and GPU-measured visual fidelity.");

	float w_acc = static_cast<float>(w.calculation_accuracy);
	if (ImGui::SliderFloat("Calculation Accuracy Weight", &w_acc, 0.0f, 5.0f, "%.2f")) { w.calculation_accuracy = static_cast<double>(w_acc); }
	render_setting_tooltip("Importance of native IEEE-754 Float64 precision, sufficient geodesic step budget, tight ODE tolerances, and un-skipped integration.");

	float w_resp = static_cast<float>(w.responsiveness);
	if (ImGui::SliderFloat("Responsiveness Weight", &w_resp, 0.0f, 5.0f, "%.2f")) { w.responsiveness = static_cast<double>(w_resp); }
	render_setting_tooltip("Importance of live motion refresh, dynamic resolution adaptation, and low input-to-photon latency.");

	float w_eff = static_cast<float>(w.efficiency);
	if (ImGui::SliderFloat("Hardware Efficiency Weight", &w_eff, 0.0f, 5.0f, "%.2f")) { w.efficiency = static_cast<double>(w_eff); }
	render_setting_tooltip("Importance of GPU offload, tiled cache locality, persistent thread pooling, and weak-field optimizations.");

	float target_fps = static_cast<float>(w.target_fps);
	if (ImGui::SliderFloat("Target Frame Rate (FPS)", &target_fps, 24.0f, 240.0f, "%.0f FPS")) { w.target_fps = static_cast<double>(target_fps); }
	render_setting_tooltip("FPS goal where frame-rate gains saturate smoothly instead of sacrificing all quality above this target.");

	ImGui::Checkbox("Enforce Minimum Acceptable FPS", &w.enforce_minimum_fps);
	if (w.enforce_minimum_fps) {
		ImGui::SameLine();
		float min_fps = static_cast<float>(w.minimum_acceptable_fps);
		ImGui::SetNextItemWidth(160.0f);
		if (ImGui::SliderFloat("##MinAcceptFps", &min_fps, 5.0f, static_cast<float>(w.target_fps), "%.0f FPS")) {
			w.minimum_acceptable_fps = static_cast<double>(min_fps);
		}
	}

	const char* depth_names[] = {"Quick (~10 steps)", "Balanced (~22 steps)", "Thorough (~38 steps)"};
	int depth = static_cast<int>(w.search_depth);
	if (ImGui::Combo("Search Thoroughness", &depth, depth_names, IM_ARRAYSIZE(depth_names))) {
		w.search_depth = static_cast<uint32_t>(depth);
	}
	render_setting_tooltip("Controls how many architectural exploration and coordinate refinement steps are evaluated.");

	int samples = static_cast<int>(w.samples_per_candidate);
	if (ImGui::SliderInt("Samples Per Candidate", &samples, 2, 20)) {
		w.samples_per_candidate = static_cast<uint32_t>(samples);
	}

	float calm_s = static_cast<float>(w.calm_interval_seconds);
	if (ImGui::SliderFloat("Calm Step Pacing (s)", &calm_s, 0.0f, 0.50f, "%.2f s")) {
		w.calm_interval_seconds = static_cast<double>(calm_s);
	}
	render_setting_tooltip("Gentle pause between candidate steps so the search runs calmly without monopolizing the machine.");

	ImGui::Checkbox("Evaluate Visual Fidelity via GPU Shader", &w.evaluate_gpu_visual_fidelity);
	render_setting_tooltip("Captures a reference frame and runs an OpenGL fragment shader pass to measure SSIM, edge preservation, and PSNR on the GPU.");
	ImGui::SameLine();
	ImGui::Checkbox("Record Winner In Benchmark Runs", &w.capture_benchmark_on_finish);

	w.sanitize();

	if (locked) {
		ImGui::EndDisabled();
	}
}

inline void render_tuner_action_bar(
	Orchestrator::SimulationOrchestrator<1024>& orchestrator,
	const std::function<void()>& on_preset_changed
) noexcept {
	auto& tuner = orchestrator.auto_tuner();
	const bool running = tuner.is_running();
	const bool paused = tuner.is_paused();
	const bool schematic_blocked = orchestrator.parameters().schematic_mode_enabled;

	if (!tuner.is_active()) {
		if (schematic_blocked) {
			ImGui::BeginDisabled(true);
		}
		if (ImGui::Button("Start Intelligent Analysis", ImVec2(220.0f, 28.0f))) {
			tuner.start(orchestrator.capture_performance_profile());
		}
		if (schematic_blocked) {
			ImGui::EndDisabled();
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.3f, 1.0f), "Disable Schematic Mode before tuning raytracing.");
		}
	} else {
		if (running) {
			if (ImGui::Button("Pause Analysis", ImVec2(130.0f, 26.0f))) {
				tuner.pause();
			}
		} else if (paused) {
			if (ImGui::Button("Resume Analysis", ImVec2(130.0f, 26.0f))) {
				tuner.resume();
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel & Restore", ImVec2(140.0f, 26.0f))) {
			tuner.cancel(true);
		}
		ImGui::SameLine();
		if (ImGui::Button("Stop (Keep Current)", ImVec2(145.0f, 26.0f))) {
			tuner.cancel(false);
		}
	}

	if (tuner.is_active() || tuner.phase() == Orchestrator::AutoTunerPhase::Completed || tuner.phase() == Orchestrator::AutoTunerPhase::Cancelled) {
		ImGui::ProgressBar(tuner.progress_fraction(), ImVec2(-1.0f, 0.0f), tuner.status_message().c_str());
		ImGui::TextDisabled(
			"Phase: %s | Candidates Evaluated: %zu | Elapsed: %.1f s",
			Orchestrator::auto_tuner_phase_name(tuner.phase()),
			tuner.evaluated_candidates().size(),
			tuner.elapsed_seconds()
		);
	}

	if (tuner.has_saved_preset()) {
		ImGui::Spacing();
		ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), "Saved Auto-Tuned Preset (Score %.1f / 100 | %s)", tuner.saved_preset_score(), tuner.saved_preset_timestamp().c_str());
		ImGui::TextDisabled("%s", tuner.saved_preset_summary().c_str());
		if (ImGui::Button("Apply Auto-Tuned Preset", ImVec2(190.0f, 24.0f))) {
			static_cast<void>(orchestrator.enqueue_command(Orchestrator::Command::make_set_performance_preset(Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET)));
		}
		ImGui::SameLine();
		if (ImGui::Button("Clear Saved Preset", ImVec2(150.0f, 24.0f))) {
			tuner.clear_saved_preset();
			if (orchestrator.parameters().performance_preset == Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET) {
				orchestrator.parameters().performance_preset = Orchestrator::SimulationOrchestrator<1024>::CUSTOM_PERFORMANCE_PRESET;
				orchestrator.notify_state_changed();
			}
			if (on_preset_changed) {
				on_preset_changed();
			}
		}
	}
}

}

inline void render_auto_tuner_settings_section(
	Orchestrator::SimulationOrchestrator<1024>& orchestrator,
	Render::GeodesicComputePipeline* pipeline,
	bool* analysis_window_open_ptr,
	const std::function<void()>& on_preset_changed = {}
) noexcept {
	static_cast<void>(pipeline);
	auto& tuner = orchestrator.auto_tuner();

	Detail::render_tuner_hardware_summary(tuner.hardware());
	ImGui::Separator();
	Detail::render_tuner_weight_sliders(tuner, tuner.is_active());
	ImGui::Separator();
	Detail::render_tuner_action_bar(orchestrator, on_preset_changed);

	const int best_idx = tuner.best_candidate_index();
	if (best_idx >= 0 && static_cast<size_t>(best_idx) < tuner.evaluated_candidates().size()) {
		const auto& best = tuner.evaluated_candidates()[static_cast<size_t>(best_idx)];
		ImGui::Text(
			"Current Best: %s -> Score %.1f | %.1f FPS (%.2f ms) | Quality %.0f%% | Accuracy %.0f%%",
			best.label.c_str(),
			best.composite_score,
			best.mean_fps,
			best.mean_frame_time_ms,
			best.score_render_quality * 100.0,
			best.score_accuracy * 100.0
		);
	}

	if (analysis_window_open_ptr != nullptr) {
		ImGui::Spacing();
		if (ImGui::Button("Open Performance Analysis & Profiling (Live Search Data)", ImVec2(410.0f, 26.0f))) {
			*analysis_window_open_ptr = true;
			ImGui::SetWindowFocus("Performance Analysis & Profiling");
		}
		render_setting_tooltip("Opens the Performance Analysis & Profiling window to inspect live candidate progression charts, Pareto curves, parameter sensitivities, and bottleneck feedback.");
	}
}

inline void render_auto_tuner_analysis_tab(
	Orchestrator::SimulationOrchestrator<1024>& orchestrator,
	Render::GeodesicComputePipeline* pipeline,
	const std::function<void()>& on_preset_changed = {}
) noexcept {
	static_cast<void>(pipeline);
	auto& tuner = orchestrator.auto_tuner();
	auto& profiler = orchestrator.profiler();

	ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.0f, 1.0f), "Detected Hardware & Active Workload");
	Detail::render_tuner_hardware_summary(tuner.hardware());

	const auto report = profiler.analyze_bottleneck(120);
	ImGui::TextWrapped(
		"Profiler Guidance: Dominant stage is %s (%.1f%%). %s%s",
		Orchestrator::profiler_stage_name(report.dominant_stage),
		report.dominant_share * 100.0,
		report.ray_step_saturated ? "Ray step saturation detected. " : "",
		report.gpu_underutilized ? "GPU compute underutilized. " : ""
	);

	ImGui::Separator();
	Detail::render_tuner_action_bar(orchestrator, on_preset_changed);

	if (ImGui::CollapsingHeader("Optimization Preference Weights")) {
		Detail::render_tuner_weight_sliders(tuner, tuner.is_active());
		if (!tuner.is_active() && !tuner.evaluated_candidates().empty()) {
			if (ImGui::Button("Re-Score Evaluated Candidates With Current Weights", ImVec2(360.0f, 24.0f))) {
				tuner.rescore_evaluated_candidates();
			}
		}
	}

	const auto& candidates = tuner.evaluated_candidates();
	if (candidates.empty()) {
		ImGui::Separator();
		ImGui::TextDisabled("Launch an intelligent analysis here or from Performance & Engine Optimization to inspect live optimization curves, Pareto trade-offs, and candidate measurements.");
		return;
	}

	ImGui::Separator();
	const size_t count = candidates.size();
	std::vector<double> xs(count);
	std::vector<double> scores(count);
	std::vector<double> fps_vals(count);
	std::vector<double> ft_vals(count);
	std::vector<double> qa_vals(count);
	for (size_t i = 0; i < count; ++i) {
		xs[i] = static_cast<double>(i + 1U);
		scores[i] = candidates[i].composite_score;
		fps_vals[i] = candidates[i].mean_fps;
		ft_vals[i] = candidates[i].mean_frame_time_ms;
		qa_vals[i] = 50.0 * (candidates[i].score_render_quality + candidates[i].score_accuracy);
	}

	if (ImPlot::BeginPlot("Step-by-Step Optimization Progression", ImVec2(-1.0f, 210.0f))) {
		ImPlot::SetupAxes("Candidate #", "Score (%) / FPS", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
		ImPlot::PlotLine("Composite Score (%)", xs.data(), scores.data(), static_cast<int>(count));
		ImPlot::PlotScatter("Composite Score (%)", xs.data(), scores.data(), static_cast<int>(count));
		ImPlot::PlotLine("Mean FPS", xs.data(), fps_vals.data(), static_cast<int>(count));
		ImPlot::EndPlot();
	}

	if (ImPlot::BeginPlot("Pareto Trade-Off (Frame Time vs Quality & Accuracy)", ImVec2(-1.0f, 210.0f))) {
		ImPlot::SetupAxes("Mean Frame Time (ms)", "Combined Quality & Accuracy (%)", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
		ImPlot::PlotScatter("Evaluated Candidates", ft_vals.data(), qa_vals.data(), static_cast<int>(count));
		const int best_idx = tuner.best_candidate_index();
		if (best_idx >= 0 && static_cast<size_t>(best_idx) < count) {
			const double win_x = ft_vals[static_cast<size_t>(best_idx)];
			const double win_y = qa_vals[static_cast<size_t>(best_idx)];
			ImPlot::PlotScatter("Selected Optimal", &win_x, &win_y, 1);
		}
		if (ImPlot::IsPlotHovered()) {
			const ImVec2 mouse = ImGui::GetMousePos();
			float best_dist = 14.0f;
			int hovered_idx = -1;
			for (size_t i = 0; i < count; ++i) {
				const ImVec2 pt = ImPlot::PlotToPixels(ft_vals[i], qa_vals[i]);
				const float d = std::hypot(pt.x - mouse.x, pt.y - mouse.y);
				if (d < best_dist) {
					best_dist = d;
					hovered_idx = static_cast<int>(i);
				}
			}
			if (hovered_idx >= 0) {
				const auto& c = candidates[static_cast<size_t>(hovered_idx)];
				ImGui::BeginTooltip();
				ImGui::Text("#%u: %s", c.candidate_index, c.label.c_str());
				ImGui::Text("Score: %.1f | %.1f FPS (%.2f ms)", c.composite_score, c.mean_fps, c.mean_frame_time_ms);
				ImGui::Text("Quality: %.0f%% | Accuracy: %.0f%% | GPU: %s", c.score_render_quality * 100.0, c.score_accuracy * 100.0, c.used_gpu_path ? "Yes" : "No");
				ImGui::EndTooltip();
			}
		}
		ImPlot::EndPlot();
	}

	const auto& sensitivities = tuner.sensitivities();
	if (!sensitivities.empty()) {
		ImGui::Spacing();
		ImGui::TextColored(ImVec4(0.85f, 0.85f, 0.3f, 1.0f), "Parameter Sensitivity Insights");
		if (ImGui::BeginTable("##TunerSensitivityTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
			ImGui::TableSetupColumn("Parameter");
			ImGui::TableSetupColumn("Best Setting");
			ImGui::TableSetupColumn("Score Delta vs Baseline");
			ImGui::TableSetupColumn("FPS Delta vs Baseline");
			ImGui::TableHeadersRow();
			for (const auto& s : sensitivities) {
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(s.parameter_name.c_str());
				ImGui::TableSetColumnIndex(1); ImGui::TextUnformatted(s.best_value_label.c_str());
				ImGui::TableSetColumnIndex(2); ImGui::Text("%+.2f", s.score_gain);
				ImGui::TableSetColumnIndex(3); ImGui::Text("%+.1f FPS", s.fps_delta);
			}
			ImGui::EndTable();
		}
	}

	ImGui::Spacing();
	ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.6f, 1.0f), "Evaluated Candidates");
	if (ImGui::BeginTable("##TunerCandidatesTable", 13, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY, ImVec2(0.0f, 240.0f))) {
		ImGui::TableSetupScrollFreeze(2, 1);
		ImGui::TableSetupColumn("#");
		ImGui::TableSetupColumn("Label");
		ImGui::TableSetupColumn("Score");
		ImGui::TableSetupColumn("FPS");
		ImGui::TableSetupColumn("Mean (ms)");
		ImGui::TableSetupColumn("P95 (ms)");
		ImGui::TableSetupColumn("Sim (ms)");
		ImGui::TableSetupColumn("GPU Fidelity");
		ImGui::TableSetupColumn("Accuracy");
		ImGui::TableSetupColumn("Path");
		ImGui::TableSetupColumn("Scale");
		ImGui::TableSetupColumn("Steps");
		ImGui::TableSetupColumn("Actions");
		ImGui::TableHeadersRow();

		const int best_idx = tuner.best_candidate_index();
		for (size_t i = 0; i < count; ++i) {
			const auto& c = candidates[i];
			const bool is_winner = (static_cast<int>(i) == best_idx);
			ImGui::TableNextRow();
			ImGui::PushID(static_cast<int>(i));

			ImGui::TableSetColumnIndex(0);
			if (is_winner) ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), "%u*", c.candidate_index);
			else ImGui::Text("%u", c.candidate_index);

			ImGui::TableSetColumnIndex(1);
			ImGui::TextUnformatted(c.label.c_str());

			ImGui::TableSetColumnIndex(2);
			if (is_winner) ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), "%.1f", c.composite_score);
			else ImGui::Text("%.1f", c.composite_score);

			ImGui::TableSetColumnIndex(3);
			ImGui::Text("%.1f", c.mean_fps);

			ImGui::TableSetColumnIndex(4);
			ImGui::Text("%.2f", c.mean_frame_time_ms);

			ImGui::TableSetColumnIndex(5);
			ImGui::Text("%.2f", c.p95_frame_time_ms);

			ImGui::TableSetColumnIndex(6);
			ImGui::Text("%.3f", c.mean_sim_tick_ms);

			ImGui::TableSetColumnIndex(7);
			if (c.visual.valid) ImGui::Text("%.1f%% (%.1f dB)", c.visual.gpu_fidelity * 100.0, c.visual.psnr_db);
			else ImGui::Text("%.0f%%", c.score_render_quality * 100.0);

			ImGui::TableSetColumnIndex(8);
			ImGui::Text("%.0f%%", c.score_accuracy * 100.0);

			ImGui::TableSetColumnIndex(9);
			ImGui::TextUnformatted(c.used_gpu_path ? "GPU" : "CPU");

			ImGui::TableSetColumnIndex(10);
			ImGui::Text("%.2fx", c.settings.resolution_scale);

			ImGui::TableSetColumnIndex(11);
			ImGui::Text("%u", c.settings.max_ray_steps);

			ImGui::TableSetColumnIndex(12);
			if (ImGui::SmallButton("Apply")) {
				orchestrator.apply_performance_profile(c.settings);
				orchestrator.parameters().performance_preset = Orchestrator::SimulationOrchestrator<1024>::CUSTOM_PERFORMANCE_PRESET;
				orchestrator.notify_state_changed();
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("Save As Preset")) {
				tuner.promote_candidate_to_preset(i);
				orchestrator.apply_performance_preset(Orchestrator::SimulationOrchestrator<1024>::AUTO_TUNED_PERFORMANCE_PRESET);
				if (on_preset_changed) {
					on_preset_changed();
				}
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
}

}
