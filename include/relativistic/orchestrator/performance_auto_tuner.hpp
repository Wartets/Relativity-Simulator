#pragma once

#include "relativistic/render/viewport_display_config.hpp"
#include "relativistic/render/gpu_types.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <limits>
#include <numeric>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace Relativistic::Orchestrator {

struct OptimizationWeights {
	double fps{1.0};
	double stability{0.45};
	double simulation_tick{0.40};
	double render_quality{0.85};
	double calculation_accuracy{0.75};
	double responsiveness{0.35};
	double efficiency{0.25};
	double target_fps{60.0};
	double minimum_acceptable_fps{20.0};
	bool enforce_minimum_fps{true};
	uint32_t search_depth{1};
	uint32_t samples_per_candidate{5};
	uint32_t warmup_frames{2};
	double calm_interval_seconds{0.10};
	bool evaluate_gpu_visual_fidelity{true};
	bool capture_benchmark_on_finish{true};

	void sanitize() noexcept {
		fps = std::clamp(fps, 0.0, 10.0);
		stability = std::clamp(stability, 0.0, 10.0);
		simulation_tick = std::clamp(simulation_tick, 0.0, 10.0);
		render_quality = std::clamp(render_quality, 0.0, 10.0);
		calculation_accuracy = std::clamp(calculation_accuracy, 0.0, 10.0);
		responsiveness = std::clamp(responsiveness, 0.0, 10.0);
		efficiency = std::clamp(efficiency, 0.0, 10.0);
		target_fps = std::clamp(target_fps, 15.0, 240.0);
		minimum_acceptable_fps = std::clamp(minimum_acceptable_fps, 5.0, target_fps);
		search_depth = std::min(search_depth, 2U);
		samples_per_candidate = std::clamp(samples_per_candidate, 2U, 30U);
		warmup_frames = std::clamp(warmup_frames, 1U, 6U);
		calm_interval_seconds = std::clamp(calm_interval_seconds, 0.0, 1.0);
	}

	[[nodiscard]] static OptimizationWeights preset_balanced() noexcept {
		return OptimizationWeights{};
	}

	[[nodiscard]] static OptimizationWeights preset_max_fps() noexcept {
		OptimizationWeights w{};
		w.fps = 3.0;
		w.stability = 1.5;
		w.simulation_tick = 1.0;
		w.render_quality = 0.4;
		w.calculation_accuracy = 0.35;
		w.responsiveness = 1.2;
		w.efficiency = 1.0;
		w.target_fps = 120.0;
		w.minimum_acceptable_fps = 45.0;
		return w;
	}

	[[nodiscard]] static OptimizationWeights preset_visual_fidelity() noexcept {
		OptimizationWeights w{};
		w.fps = 0.7;
		w.stability = 0.5;
		w.simulation_tick = 0.25;
		w.render_quality = 3.0;
		w.calculation_accuracy = 1.6;
		w.responsiveness = 0.3;
		w.efficiency = 0.1;
		w.target_fps = 45.0;
		w.minimum_acceptable_fps = 20.0;
		return w;
	}

	[[nodiscard]] static OptimizationWeights preset_scientific_accuracy() noexcept {
		OptimizationWeights w{};
		w.fps = 0.5;
		w.stability = 0.4;
		w.simulation_tick = 0.6;
		w.render_quality = 1.4;
		w.calculation_accuracy = 3.2;
		w.responsiveness = 0.2;
		w.efficiency = 0.1;
		w.target_fps = 30.0;
		w.minimum_acceptable_fps = 12.0;
		return w;
	}

	[[nodiscard]] static OptimizationWeights preset_low_tick_latency() noexcept {
		OptimizationWeights w{};
		w.fps = 1.2;
		w.stability = 1.0;
		w.simulation_tick = 3.0;
		w.render_quality = 0.6;
		w.calculation_accuracy = 0.8;
		w.responsiveness = 1.0;
		w.efficiency = 1.2;
		w.target_fps = 60.0;
		w.minimum_acceptable_fps = 30.0;
		return w;
	}
};

struct PerformanceProfileSettings {
	double resolution_scale{1.0};
	uint32_t max_ray_steps{4096};
	uint32_t precision_mode{0};
	Render::ViewportPixelFilterMode pixel_filter{Render::ViewportPixelFilterMode::Bilinear};
	bool simd_pipeline{true};
	bool persistent_thread_pool{true};
	bool tiled_distribution{true};
	double render_distance_scale{470.0};
	bool lod_enabled{false};
	double lod_distance_scale{1000.0};
	uint32_t lod_reduced_ray_steps{256};
	bool space_skipping_enabled{false};
	double space_skip_radius_scale{140.0};
	double pole_guard_precision_scale{4.0};
	double far_field_step_scale{4.0};
	bool force_texture_reallocation{false};
	bool dynamic_resolution_enabled{false};
	double dynamic_resolution_target_fps{60.0};
	bool adaptive_tile_prepass_enabled{false};
	bool interlace_rendering_enabled{false};
	bool use_gpu_compute{true};
	uint32_t motion_quality_mode{1};
	double motion_quality_scale{0.65};
	bool camera_motion_live_refresh{true};
	uint32_t step_controller_mode{1};
	double integration_rtol{1.0e-8};
	double integration_atol{1.0e-12};
	uint32_t body_render_lod_pixel_threshold{10};
	uint32_t body_render_point_pixel_threshold{2};
	uint32_t body_noise_octaves{4};
	bool body_render_low_power_mode{false};
	bool body_shadows_enabled{true};
	bool body_disk_occlusion_enabled{true};
	double body_atmosphere_global_intensity{1.0};
	uint32_t body_lighting_detail{2};
	uint32_t body_shadow_caster_limit{32};
	uint32_t body_emission_source_limit{8};

	[[nodiscard]] bool operator==(const PerformanceProfileSettings&) const noexcept = default;

	[[nodiscard]] uint64_t structural_hash() const noexcept {
		uint64_t h = 1469598103934665603ULL;
		auto mix_u64 = [&h](uint64_t v) noexcept {
			h ^= v;
			h *= 1099511628211ULL;
		};
		auto mix_dbl = [&mix_u64](double v, double scale) noexcept {
			mix_u64(static_cast<uint64_t>(std::llround(v * scale)));
		};
		mix_dbl(resolution_scale, 1000.0);
		mix_u64(max_ray_steps);
		mix_u64(precision_mode);
		mix_u64(static_cast<uint64_t>(pixel_filter));
		mix_u64(simd_pipeline ? 1ULL : 0ULL);
		mix_u64(persistent_thread_pool ? 1ULL : 0ULL);
		mix_u64(tiled_distribution ? 1ULL : 0ULL);
		mix_dbl(render_distance_scale, 10.0);
		mix_u64(lod_enabled ? 1ULL : 0ULL);
		mix_dbl(lod_distance_scale, 10.0);
		mix_u64(lod_reduced_ray_steps);
		mix_u64(space_skipping_enabled ? 1ULL : 0ULL);
		mix_dbl(space_skip_radius_scale, 10.0);
		mix_dbl(pole_guard_precision_scale, 100.0);
		mix_dbl(far_field_step_scale, 100.0);
		mix_u64(force_texture_reallocation ? 1ULL : 0ULL);
		mix_u64(dynamic_resolution_enabled ? 1ULL : 0ULL);
		mix_dbl(dynamic_resolution_target_fps, 10.0);
		mix_u64(adaptive_tile_prepass_enabled ? 1ULL : 0ULL);
		mix_u64(interlace_rendering_enabled ? 1ULL : 0ULL);
		mix_u64(use_gpu_compute ? 1ULL : 0ULL);
		mix_u64(motion_quality_mode);
		mix_dbl(motion_quality_scale, 100.0);
		mix_u64(camera_motion_live_refresh ? 1ULL : 0ULL);
		mix_u64(step_controller_mode);
		mix_dbl(std::log10(std::max(integration_rtol, 1.0e-18)), 100.0);
		mix_dbl(std::log10(std::max(integration_atol, 1.0e-22)), 100.0);
		mix_u64(body_render_lod_pixel_threshold);
		mix_u64(body_render_point_pixel_threshold);
		mix_u64(body_noise_octaves);
		mix_u64(body_render_low_power_mode ? 1ULL : 0ULL);
		mix_u64(body_shadows_enabled ? 1ULL : 0ULL);
		mix_u64(body_disk_occlusion_enabled ? 1ULL : 0ULL);
		mix_dbl(body_atmosphere_global_intensity, 100.0);
		mix_u64(body_lighting_detail);
		mix_u64(body_shadow_caster_limit);
		mix_u64(body_emission_source_limit);
		return h;
	}

	[[nodiscard]] std::string describe_short() const {
		char buf[192];
		std::snprintf(
			buf, sizeof(buf),
			"%s | %.2fx | %u steps | %s | %s%s",
			use_gpu_compute ? "GPU" : (simd_pipeline ? "CPU-SIMD" : "CPU-Scalar"),
			resolution_scale,
			max_ray_steps,
			precision_mode == 0U ? "FP64" : "DS",
			space_skipping_enabled ? "SpaceSkip" : "FullStep",
			interlace_rendering_enabled ? " | Interlaced" : ""
		);
		return std::string(buf);
	}
};

struct HardwareCapabilities {
	uint32_t logical_cpu_cores{1};
	bool vulkan_compute_available{false};
	bool vulkan_fp64_supported{false};
	uint32_t vulkan_api_version{0};
	uint32_t vulkan_vendor_id{0};
	uint32_t vulkan_device_id{0};
	std::string gl_vendor{};
	std::string gl_renderer{};
	uint32_t viewport_width{1280};
	uint32_t viewport_height{720};
	std::string active_metric{};
	std::string active_integrator{};
	size_t active_body_count{0};
	bool gpu_supports_current_scene{false};
};

struct VisualQualityMeasurement {
	bool valid{false};
	double psnr_db{0.0};
	double ssim{1.0};
	double edge_preservation{1.0};
	double gpu_fidelity{1.0};
};

struct CandidateEvaluation {
	uint32_t candidate_index{0};
	std::string label{};
	std::string stage_origin{};
	PerformanceProfileSettings settings{};
	bool aborted_early{false};
	bool used_gpu_path{false};
	uint32_t samples_collected{0};
	double mean_frame_time_ms{0.0};
	double median_frame_time_ms{0.0};
	double p95_frame_time_ms{0.0};
	double p99_frame_time_ms{0.0};
	double std_dev_frame_time_ms{0.0};
	double mean_fps{0.0};
	double throughput_mpx_s{0.0};
	double mean_sim_tick_ms{0.0};
	double mean_render_dispatch_ms{0.0};
	double mean_texture_upload_ms{0.0};
	double mean_iterations{0.0};
	double ray_saturation_ratio{0.0};
	VisualQualityMeasurement visual{};
	double score_fps{0.0};
	double score_stability{0.0};
	double score_sim_tick{0.0};
	double score_render_quality{0.0};
	double score_accuracy{0.0};
	double score_responsiveness{0.0};
	double score_efficiency{0.0};
	double composite_score{0.0};
};

struct ParameterSensitivityEntry {
	std::string parameter_name{};
	std::string best_value_label{};
	double score_gain{0.0};
	double fps_delta{0.0};
};

struct TunerSampleTelemetry {
	double dispatch_ms{0.0};
	double frame_fps{0.0};
	bool used_gpu_path{false};
	double average_iterations{0.0};
	double ray_saturation_ratio{0.0};
	uint64_t total_pixels{0};
	double sim_tick_ms{0.0};
	double texture_upload_ms{0.0};
	double tile_prepass_ms{0.0};
	bool bottleneck_ray_saturated{false};
	bool bottleneck_gpu_underutilized{false};
	bool bottleneck_upload_heavy{false};
	bool bottleneck_sim_heavy{false};
	std::string bottleneck_summary{};
};

enum class AutoTunerPhase : uint32_t {
	Idle = 0,
	CapturingReference = 1,
	ExploringArchitecture = 2,
	RefiningParameters = 3,
	VerifyingWinner = 4,
	Paused = 5,
	Completed = 6,
	Cancelled = 7
};

[[nodiscard]] inline const char* auto_tuner_phase_name(AutoTunerPhase phase) noexcept {
	switch (phase) {
		case AutoTunerPhase::Idle: return "Idle";
		case AutoTunerPhase::CapturingReference: return "Capturing GPU Reference";
		case AutoTunerPhase::ExploringArchitecture: return "Exploring Hardware Paths";
		case AutoTunerPhase::RefiningParameters: return "Refining Parameters";
		case AutoTunerPhase::VerifyingWinner: return "Verifying Optimal Preset";
		case AutoTunerPhase::Paused: return "Paused";
		case AutoTunerPhase::Completed: return "Completed";
		case AutoTunerPhase::Cancelled: return "Cancelled";
	}
	return "Unknown";
}

class PerformanceAutoTuner {
private:
	struct PendingCandidate {
		std::string label{};
		std::string stage{};
		std::string axis_name{};
		std::string value_label{};
		PerformanceProfileSettings settings{};
	};

	OptimizationWeights weights_{};
	HardwareCapabilities hardware_{};

	bool has_saved_preset_{false};
	PerformanceProfileSettings saved_preset_{};
	double saved_preset_score_{0.0};
	std::string saved_preset_summary_{};
	std::string saved_preset_timestamp_{};

	AutoTunerPhase phase_{AutoTunerPhase::Idle};
	AutoTunerPhase paused_from_phase_{AutoTunerPhase::ExploringArchitecture};
	PerformanceProfileSettings restore_backup_{};
	PerformanceProfileSettings reference_settings_{};

	std::vector<CandidateEvaluation> evaluated_{};
	std::vector<ParameterSensitivityEntry> sensitivities_{};
	int best_candidate_idx_{-1};

	std::vector<PendingCandidate> pending_queue_{};
	std::vector<uint64_t> visited_hashes_{};

	PendingCandidate active_candidate_{};
	bool has_pending_profile_{false};
	PerformanceProfileSettings pending_profile_{};
	bool awaiting_reference_frame_{false};
	bool reference_captured_{false};
	uint32_t reference_warmup_remaining_{0};
	uint32_t warmup_remaining_{0};
	uint32_t samples_target_{5};
	double cooldown_remaining_s_{0.0};
	bool wants_rerender_{false};
	bool restore_requested_{false};
	bool benchmark_capture_requested_{false};
	bool completion_notified_{false};

	std::vector<double> sample_frame_times_{};
	std::vector<double> sample_fps_values_{};
	std::vector<double> sample_sim_times_{};
	std::vector<double> sample_dispatch_times_{};
	std::vector<double> sample_upload_times_{};
	std::vector<double> sample_iterations_{};
	std::vector<double> sample_saturation_{};
	uint32_t sample_gpu_hits_{0};
	uint64_t sample_total_pixels_{0};
	VisualQualityMeasurement latest_visual_{};

	uint32_t total_planned_steps_{0};
	uint32_t refinement_round_{0};
	std::chrono::steady_clock::time_point search_start_time_{};
	double elapsed_seconds_{0.0};
	std::string status_message_{"Ready to analyze hardware and tune settings."};
	std::string bottleneck_note_{};

	[[nodiscard]] static std::string current_timestamp_string() {
		const std::time_t now = std::time(nullptr);
		std::tm local_tm{};
#if defined(_WIN32)
		localtime_s(&local_tm, &now);
#else
		localtime_r(&now, &local_tm);
#endif
		char buf[32];
		std::snprintf(
			buf, sizeof(buf),
			"%04d-%02d-%02d %02d:%02d:%02d",
			local_tm.tm_year + 1900, local_tm.tm_mon + 1, local_tm.tm_mday,
			local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec
		);
		return std::string(buf);
	}

	[[nodiscard]] bool mark_visited(const PerformanceProfileSettings& s) {
		const uint64_t h = s.structural_hash();
		if (std::find(visited_hashes_.begin(), visited_hashes_.end(), h) != visited_hashes_.end()) {
			return false;
		}
		visited_hashes_.push_back(h);
		return true;
	}

	void enqueue_unique(std::string label, std::string stage, PerformanceProfileSettings s, std::string axis_name = {}, std::string value_label = {}) {
		if (!hardware_.vulkan_compute_available || !hardware_.gpu_supports_current_scene) {
			s.use_gpu_compute = false;
		}
		if (s.use_gpu_compute) {
			s.interlace_rendering_enabled = false;
		}
		s.resolution_scale = std::clamp(s.resolution_scale, 0.15, 2.0);
		s.max_ray_steps = std::clamp(s.max_ray_steps, 128U, 32768U);
		if (!mark_visited(s)) {
			return;
		}
		pending_queue_.push_back(PendingCandidate{std::move(label), std::move(stage), std::move(axis_name), std::move(value_label), s});
	}

	[[nodiscard]] PerformanceProfileSettings build_reference_profile(const PerformanceProfileSettings& base) const noexcept {
		PerformanceProfileSettings ref = base;
		ref.resolution_scale = 1.0;
		ref.max_ray_steps = std::max(base.max_ray_steps, 8192U);
		ref.precision_mode = 0U;
		ref.pixel_filter = Render::ViewportPixelFilterMode::Lanczos;
		ref.interlace_rendering_enabled = false;
		ref.dynamic_resolution_enabled = false;
		ref.lod_enabled = false;
		ref.space_skipping_enabled = false;
		ref.adaptive_tile_prepass_enabled = false;
		ref.far_field_step_scale = 1.0;
		ref.pole_guard_precision_scale = std::max(base.pole_guard_precision_scale, 4.0);
		ref.body_render_low_power_mode = false;
		ref.body_noise_octaves = std::max(base.body_noise_octaves, 4U);
		ref.body_shadows_enabled = true;
		ref.body_disk_occlusion_enabled = true;
		ref.body_lighting_detail = 2U;
		ref.use_gpu_compute = hardware_.vulkan_compute_available && hardware_.gpu_supports_current_scene && hardware_.vulkan_fp64_supported;
		return ref;
	}

	void build_architectural_queue(const PerformanceProfileSettings& current) {
		pending_queue_.clear();
		visited_hashes_.clear();

		const bool gpu_ok = hardware_.vulkan_compute_available && hardware_.gpu_supports_current_scene;
		const double w_fps = weights_.fps + weights_.responsiveness * 0.5;
		const double w_qual = weights_.render_quality + weights_.calculation_accuracy;

		enqueue_unique("Baseline (Current)", "Architecture", current);

		if (gpu_ok) {
			PerformanceProfileSettings gpu_bal = current;
			gpu_bal.use_gpu_compute = true;
			gpu_bal.precision_mode = 0U;
			gpu_bal.interlace_rendering_enabled = false;
			gpu_bal.resolution_scale = 1.0;
			gpu_bal.max_ray_steps = 4096U;
			gpu_bal.far_field_step_scale = 3.5;
			gpu_bal.space_skipping_enabled = false;
			enqueue_unique("GPU Balanced (1.0x / 4096)", "Architecture", gpu_bal);

			PerformanceProfileSettings gpu_fast = gpu_bal;
			gpu_fast.resolution_scale = 0.75;
			gpu_fast.max_ray_steps = 2048U;
			gpu_fast.space_skipping_enabled = true;
			gpu_fast.space_skip_radius_scale = 140.0;
			gpu_fast.far_field_step_scale = 6.0;
			gpu_fast.body_lighting_detail = 1U;
			gpu_fast.body_noise_octaves = 3U;
			enqueue_unique("GPU Speed (0.75x / Skip)", "Architecture", gpu_fast);

			if (w_fps > w_qual * 0.9 || weights_.target_fps >= 90.0) {
				PerformanceProfileSettings gpu_turbo = gpu_fast;
				gpu_turbo.resolution_scale = 0.50;
				gpu_turbo.max_ray_steps = 1536U;
				gpu_turbo.far_field_step_scale = 7.5;
				gpu_turbo.lod_enabled = true;
				gpu_turbo.lod_distance_scale = 600.0;
				gpu_turbo.lod_reduced_ray_steps = 512U;
				gpu_turbo.body_noise_octaves = 2U;
				gpu_turbo.body_shadows_enabled = false;
				enqueue_unique("GPU Max FPS (0.50x / LOD)", "Architecture", gpu_turbo);
			}

			if (w_qual >= w_fps * 0.6) {
				PerformanceProfileSettings gpu_hq = gpu_bal;
				gpu_hq.resolution_scale = 1.25;
				gpu_hq.max_ray_steps = 8192U;
				gpu_hq.far_field_step_scale = 1.5;
				gpu_hq.pixel_filter = Render::ViewportPixelFilterMode::Lanczos;
				gpu_hq.body_noise_octaves = 5U;
				gpu_hq.body_lighting_detail = 2U;
				gpu_hq.body_shadows_enabled = true;
				enqueue_unique("GPU High Quality (1.25x / 8192)", "Architecture", gpu_hq);

				if (weights_.search_depth >= 1U) {
					PerformanceProfileSettings gpu_ultra = gpu_hq;
					gpu_ultra.resolution_scale = 1.50;
					gpu_ultra.max_ray_steps = 12288U;
					gpu_ultra.far_field_step_scale = 1.0;
					enqueue_unique("GPU Ultra (1.50x / 12288)", "Architecture", gpu_ultra);
				}
			}

			if (weights_.search_depth >= 2U) {
				PerformanceProfileSettings cpu_ref = current;
				cpu_ref.use_gpu_compute = false;
				cpu_ref.simd_pipeline = true;
				cpu_ref.tiled_distribution = true;
				cpu_ref.persistent_thread_pool = true;
				cpu_ref.resolution_scale = 0.75;
				cpu_ref.max_ray_steps = 2048U;
				enqueue_unique("CPU SIMD Comparison", "Architecture", cpu_ref);
			}
		} else {
			PerformanceProfileSettings cpu_simd = current;
			cpu_simd.use_gpu_compute = false;
			cpu_simd.simd_pipeline = true;
			cpu_simd.tiled_distribution = true;
			cpu_simd.persistent_thread_pool = true;
			cpu_simd.resolution_scale = 0.75;
			cpu_simd.max_ray_steps = 2048U;
			cpu_simd.space_skipping_enabled = true;
			cpu_simd.far_field_step_scale = 4.5;
			enqueue_unique("CPU SIMD Tiled (0.75x)", "Architecture", cpu_simd);

			PerformanceProfileSettings cpu_ds = cpu_simd;
			cpu_ds.precision_mode = 1U;
			cpu_ds.resolution_scale = 0.65;
			cpu_ds.adaptive_tile_prepass_enabled = true;
			enqueue_unique("CPU Double-Single + Prepass", "Architecture", cpu_ds);

			PerformanceProfileSettings cpu_interlaced = cpu_simd;
			cpu_interlaced.interlace_rendering_enabled = true;
			cpu_interlaced.resolution_scale = 1.0;
			enqueue_unique("CPU Interlaced (1.0x)", "Architecture", cpu_interlaced);

			if (w_qual >= w_fps * 0.7) {
				PerformanceProfileSettings cpu_hq = cpu_simd;
				cpu_hq.resolution_scale = 1.0;
				cpu_hq.max_ray_steps = 4096U;
				cpu_hq.precision_mode = 0U;
				cpu_hq.far_field_step_scale = 2.0;
				cpu_hq.space_skipping_enabled = false;
				enqueue_unique("CPU FP64 High Quality (1.0x)", "Architecture", cpu_hq);
			}
		}

		total_planned_steps_ = static_cast<uint32_t>(pending_queue_.size()) + (weights_.search_depth == 0U ? 5U : (weights_.search_depth == 1U ? 12U : 22U));
	}

	void build_refinement_queue(const CandidateEvaluation& best) {
		pending_queue_.clear();
		const PerformanceProfileSettings base = best.settings;
		const bool gpu_ok = base.use_gpu_compute && hardware_.vulkan_compute_available && hardware_.gpu_supports_current_scene;

		const std::array<double, 4> res_candidates = (best.mean_fps < weights_.target_fps * 0.85)
			? std::array<double, 4>{std::max(0.25, base.resolution_scale - 0.25), std::max(0.25, base.resolution_scale - 0.10), std::min(2.0, base.resolution_scale + 0.10), 0.50}
			: std::array<double, 4>{std::max(0.25, base.resolution_scale - 0.15), std::min(2.0, base.resolution_scale + 0.15), std::min(2.0, base.resolution_scale + 0.30), 1.0};

		for (const double r : res_candidates) {
			PerformanceProfileSettings s = base;
			s.resolution_scale = std::clamp(std::round(r * 20.0) * 0.05, 0.20, 2.0);
			char lbl[64];
			std::snprintf(lbl, sizeof(lbl), "Refine Scale %.2fx", s.resolution_scale);
			char val[24];
			std::snprintf(val, sizeof(val), "%.2fx", s.resolution_scale);
			enqueue_unique(lbl, "Refinement", s, "Internal Render Scale", val);
		}

		if (best.ray_saturation_ratio > 0.02 || bottleneck_note_.find("saturation") != std::string::npos) {
			for (const uint32_t steps : {4096U, 8192U, 12288U}) {
				if (steps > base.max_ray_steps) {
					PerformanceProfileSettings s = base;
					s.max_ray_steps = steps;
					enqueue_unique("Refine Steps " + std::to_string(steps), "Refinement", s, "Max Geodesic Steps", std::to_string(steps));
				}
			}
		} else {
			for (const uint32_t steps : {1536U, 3072U, 6144U}) {
				PerformanceProfileSettings s = base;
				s.max_ray_steps = steps;
				enqueue_unique("Refine Steps " + std::to_string(steps), "Refinement", s, "Max Geodesic Steps", std::to_string(steps));
			}
		}

		if (!gpu_ok) {
			for (const uint32_t prec : {0U, 1U}) {
				PerformanceProfileSettings s = base;
				s.precision_mode = prec;
				enqueue_unique(prec == 0U ? "Refine Precision FP64" : "Refine Precision Double-Single", "Refinement", s, "Arithmetic Precision", prec == 0U ? "FP64" : "Double-Single");
			}
		}

		for (const auto filter : {Render::ViewportPixelFilterMode::NearestNeighbor, Render::ViewportPixelFilterMode::Bilinear, Render::ViewportPixelFilterMode::Bicubic, Render::ViewportPixelFilterMode::Lanczos}) {
			PerformanceProfileSettings s = base;
			s.pixel_filter = filter;
			const size_t idx = std::min<size_t>(static_cast<size_t>(filter), Render::kViewportPixelFilterModeCount - 1);
			enqueue_unique(std::string("Refine Filter ") + Render::kViewportPixelFilterModeNames[idx], "Refinement", s, "Pixel Filter", Render::kViewportPixelFilterModeNames[idx]);
		}

		{
			PerformanceProfileSettings s_skip = base;
			s_skip.space_skipping_enabled = !base.space_skipping_enabled;
			enqueue_unique(s_skip.space_skipping_enabled ? "Refine Space-Skip On" : "Refine Space-Skip Off", "Refinement", s_skip, "Space-Skipping", s_skip.space_skipping_enabled ? "Enabled" : "Disabled");
		}

		for (const double ff : {1.0, 2.5, 5.0, 7.5}) {
			PerformanceProfileSettings s = base;
			s.far_field_step_scale = ff;
			char lbl[48];
			std::snprintf(lbl, sizeof(lbl), "Refine Far-Field %.1fx", ff);
			char val[24];
			std::snprintf(val, sizeof(val), "%.1fx", ff);
			enqueue_unique(lbl, "Refinement", s, "Far-Field Multiplier", val);
		}

		if (weights_.search_depth >= 1U) {
			{
				PerformanceProfileSettings s_lod = base;
				s_lod.lod_enabled = !base.lod_enabled;
				s_lod.lod_distance_scale = 800.0;
				s_lod.lod_reduced_ray_steps = 512U;
				enqueue_unique(s_lod.lod_enabled ? "Refine LOD On" : "Refine LOD Off", "Refinement", s_lod, "Distance LOD", s_lod.lod_enabled ? "Enabled" : "Disabled");
			}

			if (!gpu_ok) {
				PerformanceProfileSettings s_pre = base;
				s_pre.adaptive_tile_prepass_enabled = !base.adaptive_tile_prepass_enabled;
				enqueue_unique(s_pre.adaptive_tile_prepass_enabled ? "Refine Tile Prepass On" : "Refine Tile Prepass Off", "Refinement", s_pre, "Adaptive Tile Prepass", s_pre.adaptive_tile_prepass_enabled ? "Enabled" : "Disabled");

				PerformanceProfileSettings s_il = base;
				s_il.interlace_rendering_enabled = !base.interlace_rendering_enabled;
				enqueue_unique(s_il.interlace_rendering_enabled ? "Refine Interlace On" : "Refine Interlace Off", "Refinement", s_il, "Interlaced Ray Tracing", s_il.interlace_rendering_enabled ? "Enabled" : "Disabled");
			}

			if (hardware_.active_body_count > 0) {
				for (const uint32_t detail : {0U, 1U, 2U}) {
					PerformanceProfileSettings s = base;
					s.body_lighting_detail = detail;
					s.body_noise_octaves = (detail == 0U) ? 2U : (detail == 1U ? 3U : 5U);
					s.body_shadows_enabled = (detail == 2U);
					enqueue_unique(detail == 0U ? "Refine Bodies Minimal" : (detail == 1U ? "Refine Bodies Reduced" : "Refine Bodies Full"), "Refinement", s, "Body Detail", detail == 0U ? "Minimal" : (detail == 1U ? "Reduced" : "Full"));
				}
			}
		}

		if (weights_.search_depth >= 2U) {
			for (const uint32_t ctrl : {0U, 1U, 2U}) {
				PerformanceProfileSettings s = base;
				s.step_controller_mode = ctrl;
				s.integration_rtol = (ctrl == 0U) ? 1.0e-6 : (ctrl == 1U ? 1.0e-8 : 1.0e-10);
				s.integration_atol = s.integration_rtol * 1.0e-4;
				enqueue_unique(ctrl == 0U ? "Refine Solver Fast" : (ctrl == 1U ? "Refine Solver PI-30" : "Refine Solver PID-42"), "Refinement", s, "Step Controller", ctrl == 0U ? "Standard" : (ctrl == 1U ? "PI-30" : "PID-42"));
			}

			{
				PerformanceProfileSettings s_dyn = base;
				s_dyn.dynamic_resolution_enabled = !base.dynamic_resolution_enabled;
				s_dyn.dynamic_resolution_target_fps = weights_.target_fps;
				enqueue_unique(s_dyn.dynamic_resolution_enabled ? "Refine Dynamic Res On" : "Refine Dynamic Res Off", "Refinement", s_dyn, "Dynamic Resolution", s_dyn.dynamic_resolution_enabled ? "Enabled" : "Disabled");
			}
		}

		const size_t max_refine_candidates = (weights_.search_depth == 0U) ? 6U : (weights_.search_depth == 1U ? 14U : 28U);
		if (pending_queue_.size() > max_refine_candidates) {
			pending_queue_.resize(max_refine_candidates);
		}
		total_planned_steps_ = static_cast<uint32_t>(evaluated_.size() + pending_queue_.size() + 1U);
	}

	void compute_scores(CandidateEvaluation& ev) const noexcept {
		const PerformanceProfileSettings& s = ev.settings;

		const double target = std::max(weights_.target_fps, 10.0);
		const double fps_ratio = ev.mean_fps / target;
		ev.score_fps = std::clamp(fps_ratio / (0.65 + 0.35 * fps_ratio), 0.0, 1.0);
		if (weights_.enforce_minimum_fps && ev.mean_fps < weights_.minimum_acceptable_fps) {
			const double deficit = (weights_.minimum_acceptable_fps - ev.mean_fps) / std::max(weights_.minimum_acceptable_fps, 1.0);
			ev.score_fps *= std::max(0.05, 1.0 - 1.5 * deficit);
		}
		if (ev.aborted_early) {
			ev.score_fps *= 0.25;
		}

		const double cv = (ev.mean_frame_time_ms > 1.0e-4) ? (ev.std_dev_frame_time_ms / ev.mean_frame_time_ms) : 0.0;
		ev.score_stability = std::clamp(1.0 / (1.0 + 3.0 * cv), 0.0, 1.0);

		const double theoretical_tick_cost =
			(s.step_controller_mode == 2U ? 1.25 : (s.step_controller_mode == 1U ? 1.05 : 0.85))
			* (1.0 + 0.08 * std::max(0.0, -std::log10(std::clamp(s.integration_rtol, 1.0e-16, 1.0e-1)) - 6.0));
		if (ev.mean_sim_tick_ms > 1.0e-5) {
			ev.score_sim_tick = std::clamp(1.0 / (1.0 + ev.mean_sim_tick_ms / 4.0), 0.0, 1.0);
		} else {
			ev.score_sim_tick = std::clamp(1.0 / (0.5 + 0.5 * theoretical_tick_cost), 0.0, 1.0);
		}

		double structural_quality = 0.0;
		structural_quality += 0.42 * std::clamp(s.resolution_scale / 1.5, 0.0, 1.0);
		structural_quality += s.interlace_rendering_enabled ? 0.0 : 0.14;
		structural_quality += s.lod_enabled ? (0.04 * std::clamp(static_cast<double>(s.lod_reduced_ray_steps) / 2048.0, 0.0, 1.0)) : 0.10;
		structural_quality += (s.pixel_filter == Render::ViewportPixelFilterMode::NearestNeighbor) ? 0.0 : (s.pixel_filter == Render::ViewportPixelFilterMode::Bilinear ? 0.06 : 0.10);
		structural_quality += 0.12 * std::clamp(static_cast<double>(s.body_noise_octaves) / 6.0, 0.0, 1.0);
		structural_quality += (s.body_shadows_enabled ? 0.06 : 0.0) + (s.body_disk_occlusion_enabled ? 0.03 : 0.0) + (static_cast<double>(s.body_lighting_detail) * 0.015);
		structural_quality = std::clamp(structural_quality, 0.0, 1.0);

		if (ev.visual.valid && weights_.evaluate_gpu_visual_fidelity) {
			ev.score_render_quality = std::clamp(0.55 * ev.visual.gpu_fidelity + 0.45 * structural_quality, 0.0, 1.0);
		} else {
			ev.score_render_quality = structural_quality;
		}

		double acc = 0.0;
		acc += (s.precision_mode == 0U) ? 0.28 : 0.12;
		acc += 0.24 * std::clamp(1.0 - ev.ray_saturation_ratio * 6.0, 0.0, 1.0);
		acc += 0.16 * std::clamp(std::log2(static_cast<double>(std::max(s.max_ray_steps, 64U))) / 14.0, 0.0, 1.0);
		acc += 0.12 * std::clamp((-std::log10(std::clamp(s.integration_rtol, 1.0e-16, 1.0e-1)) - 1.0) / 11.0, 0.0, 1.0);
		acc += s.space_skipping_enabled ? 0.03 : 0.08;
		acc += 0.07 * std::clamp(1.0 - (s.far_field_step_scale - 1.0) / 9.0, 0.0, 1.0);
		acc += (s.step_controller_mode == 2U ? 0.05 : (s.step_controller_mode == 1U ? 0.035 : 0.01));
		ev.score_accuracy = std::clamp(acc, 0.0, 1.0);

		double resp = 0.0;
		resp += s.camera_motion_live_refresh ? 0.30 : 0.05;
		resp += (s.motion_quality_mode != 0U) ? 0.25 : 0.10;
		resp += s.dynamic_resolution_enabled ? 0.15 : 0.05;
		resp += 0.30 * std::clamp(1.0 / (1.0 + ev.mean_frame_time_ms / 25.0), 0.0, 1.0);
		ev.score_responsiveness = std::clamp(resp, 0.0, 1.0);

		double eff = 0.0;
		eff += s.use_gpu_compute ? 0.25 : 0.10;
		eff += s.tiled_distribution ? 0.15 : 0.0;
		eff += s.persistent_thread_pool ? 0.15 : 0.0;
		eff += s.space_skipping_enabled ? 0.15 : 0.05;
		eff += (s.far_field_step_scale >= 3.0) ? 0.15 : 0.05;
		eff += s.force_texture_reallocation ? 0.0 : 0.10;
		eff += (s.adaptive_tile_prepass_enabled || s.lod_enabled) ? 0.05 : 0.0;
		ev.score_efficiency = std::clamp(eff, 0.0, 1.0);

		const double w_sum = weights_.fps + weights_.stability + weights_.simulation_tick + weights_.render_quality + weights_.calculation_accuracy + weights_.responsiveness + weights_.efficiency;
		const double denom = std::max(w_sum, 1.0e-6);
		double composite = (
			weights_.fps * ev.score_fps +
			weights_.stability * ev.score_stability +
			weights_.simulation_tick * ev.score_sim_tick +
			weights_.render_quality * ev.score_render_quality +
			weights_.calculation_accuracy * ev.score_accuracy +
			weights_.responsiveness * ev.score_responsiveness +
			weights_.efficiency * ev.score_efficiency
		) / denom;

		if (weights_.enforce_minimum_fps && ev.mean_fps < weights_.minimum_acceptable_fps) {
			composite *= 0.60;
		}
		ev.composite_score = std::clamp(composite * 100.0, 0.0, 100.0);
	}

	void refresh_best_index() noexcept {
		best_candidate_idx_ = -1;
		double best_score = -1.0;
		for (size_t i = 0; i < evaluated_.size(); ++i) {
			if (evaluated_[i].composite_score > best_score) {
				best_score = evaluated_[i].composite_score;
				best_candidate_idx_ = static_cast<int>(i);
			}
		}
	}

	void start_next_pending_candidate() {
		if (pending_queue_.empty()) {
			if (phase_ == AutoTunerPhase::ExploringArchitecture && best_candidate_idx_ >= 0) {
				phase_ = AutoTunerPhase::RefiningParameters;
				refinement_round_ = 1U;
				build_refinement_queue(evaluated_[static_cast<size_t>(best_candidate_idx_)]);
				if (!pending_queue_.empty()) {
					start_next_pending_candidate();
					return;
				}
			}
			if (phase_ == AutoTunerPhase::RefiningParameters && best_candidate_idx_ >= 0) {
				phase_ = AutoTunerPhase::VerifyingWinner;
				const CandidateEvaluation& winner = evaluated_[static_cast<size_t>(best_candidate_idx_)];
				active_candidate_ = PendingCandidate{"Verify Winner (" + winner.label + ")", "Verification", {}, {}, winner.settings};
				begin_candidate_measurement(std::max(weights_.samples_per_candidate * 2U, 8U));
				return;
			}
			finalize_search();
			return;
		}

		active_candidate_ = pending_queue_.front();
		pending_queue_.erase(pending_queue_.begin());
		begin_candidate_measurement(weights_.samples_per_candidate);
	}

	void begin_candidate_measurement(uint32_t sample_count) {
		pending_profile_ = active_candidate_.settings;
		has_pending_profile_ = true;
		warmup_remaining_ = weights_.warmup_frames;
		samples_target_ = std::max(sample_count, 2U);
		cooldown_remaining_s_ = weights_.calm_interval_seconds;
		wants_rerender_ = true;

		sample_frame_times_.clear();
		sample_fps_values_.clear();
		sample_sim_times_.clear();
		sample_dispatch_times_.clear();
		sample_upload_times_.clear();
		sample_iterations_.clear();
		sample_saturation_.clear();
		sample_gpu_hits_ = 0U;
		sample_total_pixels_ = 0ULL;
		latest_visual_ = VisualQualityMeasurement{};

		status_message_ = std::string(auto_tuner_phase_name(phase_)) + ": " + active_candidate_.label;
	}

	void finalize_candidate(bool aborted_early) {
		if (sample_frame_times_.empty()) {
			return;
		}

		CandidateEvaluation ev;
		ev.candidate_index = static_cast<uint32_t>(evaluated_.size() + 1U);
		ev.label = active_candidate_.label;
		ev.stage_origin = active_candidate_.stage;
		ev.settings = active_candidate_.settings;
		ev.aborted_early = aborted_early;
		ev.samples_collected = static_cast<uint32_t>(sample_frame_times_.size());
		ev.used_gpu_path = (sample_gpu_hits_ * 2U >= ev.samples_collected);

		std::vector<double> sorted = sample_frame_times_;
		std::sort(sorted.begin(), sorted.end());
		const size_t n = sorted.size();
		const double sum_ft = std::accumulate(sorted.begin(), sorted.end(), 0.0);
		ev.mean_frame_time_ms = sum_ft / static_cast<double>(n);
		ev.median_frame_time_ms = (n % 2 == 1) ? sorted[n / 2] : 0.5 * (sorted[n / 2 - 1] + sorted[n / 2]);
		ev.p95_frame_time_ms = sorted[std::min(n - 1, static_cast<size_t>(std::floor(0.95 * static_cast<double>(n - 1))))];
		ev.p99_frame_time_ms = sorted[std::min(n - 1, static_cast<size_t>(std::floor(0.99 * static_cast<double>(n - 1))))];

		double var = 0.0;
		for (const double ft : sorted) {
			const double diff = ft - ev.mean_frame_time_ms;
			var += diff * diff;
		}
		ev.std_dev_frame_time_ms = std::sqrt(var / static_cast<double>(n));
		ev.mean_fps = (ev.mean_frame_time_ms > 1.0e-5) ? (1000.0 / ev.mean_frame_time_ms) : 0.0;

		const double mean_pixels = static_cast<double>(sample_total_pixels_) / static_cast<double>(n);
		ev.throughput_mpx_s = (ev.mean_frame_time_ms > 1.0e-5) ? ((mean_pixels / 1.0e6) / (ev.mean_frame_time_ms / 1000.0)) : 0.0;

		auto avg_vec = [](const std::vector<double>& v) noexcept -> double {
			if (v.empty()) return 0.0;
			return std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size());
		};
		ev.mean_sim_tick_ms = avg_vec(sample_sim_times_);
		ev.mean_render_dispatch_ms = avg_vec(sample_dispatch_times_);
		ev.mean_texture_upload_ms = avg_vec(sample_upload_times_);
		ev.mean_iterations = avg_vec(sample_iterations_);
		ev.ray_saturation_ratio = avg_vec(sample_saturation_);
		ev.visual = latest_visual_;

		compute_scores(ev);

		if (phase_ == AutoTunerPhase::VerifyingWinner) {
			if (best_candidate_idx_ >= 0 && static_cast<size_t>(best_candidate_idx_) < evaluated_.size()) {
				const auto prev = evaluated_[static_cast<size_t>(best_candidate_idx_)];
				ev.candidate_index = prev.candidate_index;
				ev.label = prev.label + " [Verified]";
				evaluated_[static_cast<size_t>(best_candidate_idx_)] = ev;
			} else {
				evaluated_.push_back(ev);
				best_candidate_idx_ = static_cast<int>(evaluated_.size()) - 1;
			}
			finalize_search();
			return;
		}

		evaluated_.push_back(ev);
		refresh_best_index();

		if (!active_candidate_.axis_name.empty() && !evaluated_.empty()) {
			const auto& baseline_ev = evaluated_.front();
			ParameterSensitivityEntry sens;
			sens.parameter_name = active_candidate_.axis_name;
			sens.best_value_label = active_candidate_.value_label;
			sens.score_gain = ev.composite_score - baseline_ev.composite_score;
			sens.fps_delta = ev.mean_fps - baseline_ev.mean_fps;

			bool updated = false;
			for (auto& existing : sensitivities_) {
				if (existing.parameter_name == sens.parameter_name) {
					if (sens.score_gain > existing.score_gain) {
						existing = sens;
					}
					updated = true;
					break;
				}
			}
			if (!updated) {
				sensitivities_.push_back(std::move(sens));
			}
		}

		start_next_pending_candidate();
	}

	void finalize_search() {
		refresh_best_index();
		if (best_candidate_idx_ >= 0 && static_cast<size_t>(best_candidate_idx_) < evaluated_.size()) {
			const auto& winner = evaluated_[static_cast<size_t>(best_candidate_idx_)];
			saved_preset_ = winner.settings;
			has_saved_preset_ = true;
			saved_preset_score_ = winner.composite_score;
			saved_preset_summary_ = winner.settings.describe_short();
			saved_preset_timestamp_ = current_timestamp_string();
			pending_profile_ = saved_preset_;
			has_pending_profile_ = true;
			if (weights_.capture_benchmark_on_finish) {
				benchmark_capture_requested_ = true;
			}
			char msg[192];
			std::snprintf(msg, sizeof(msg), "Optimal preset saved (score %.1f/100, %.1f FPS): %s", winner.composite_score, winner.mean_fps, winner.label.c_str());
			status_message_ = msg;
		} else {
			status_message_ = "Analysis finished without a valid candidate.";
		}
		elapsed_seconds_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - search_start_time_).count();
		phase_ = AutoTunerPhase::Completed;
		completion_notified_ = false;
	}

public:
	[[nodiscard]] OptimizationWeights& weights() noexcept { return weights_; }
	[[nodiscard]] const OptimizationWeights& weights() const noexcept { return weights_; }

	[[nodiscard]] HardwareCapabilities& hardware() noexcept { return hardware_; }
	[[nodiscard]] const HardwareCapabilities& hardware() const noexcept { return hardware_; }

	[[nodiscard]] bool has_saved_preset() const noexcept { return has_saved_preset_; }
	[[nodiscard]] const PerformanceProfileSettings& saved_preset() const noexcept { return saved_preset_; }
	[[nodiscard]] double saved_preset_score() const noexcept { return saved_preset_score_; }
	[[nodiscard]] const std::string& saved_preset_summary() const noexcept { return saved_preset_summary_; }
	[[nodiscard]] const std::string& saved_preset_timestamp() const noexcept { return saved_preset_timestamp_; }

	void set_saved_preset(const PerformanceProfileSettings& s, double score, std::string summary, std::string timestamp) {
		saved_preset_ = s;
		has_saved_preset_ = true;
		saved_preset_score_ = score;
		saved_preset_summary_ = summary.empty() ? s.describe_short() : std::move(summary);
		saved_preset_timestamp_ = timestamp.empty() ? current_timestamp_string() : std::move(timestamp);
	}

	void clear_saved_preset() noexcept {
		has_saved_preset_ = false;
		saved_preset_ = PerformanceProfileSettings{};
		saved_preset_score_ = 0.0;
		saved_preset_summary_.clear();
		saved_preset_timestamp_.clear();
	}

	[[nodiscard]] AutoTunerPhase phase() const noexcept { return phase_; }
	[[nodiscard]] bool is_running() const noexcept {
		return phase_ == AutoTunerPhase::CapturingReference
			|| phase_ == AutoTunerPhase::ExploringArchitecture
			|| phase_ == AutoTunerPhase::RefiningParameters
			|| phase_ == AutoTunerPhase::VerifyingWinner;
	}
	[[nodiscard]] bool is_paused() const noexcept { return phase_ == AutoTunerPhase::Paused; }
	[[nodiscard]] bool is_active() const noexcept { return is_running() || is_paused(); }

	[[nodiscard]] const std::string& status_message() const noexcept { return status_message_; }
	[[nodiscard]] const std::string& bottleneck_note() const noexcept { return bottleneck_note_; }
	[[nodiscard]] double elapsed_seconds() const noexcept { return elapsed_seconds_; }

	[[nodiscard]] float progress_fraction() const noexcept {
		if (phase_ == AutoTunerPhase::Idle) return 0.0f;
		if (phase_ == AutoTunerPhase::Completed) return 1.0f;
		if (total_planned_steps_ == 0U) return 0.0f;
		const float done = static_cast<float>(evaluated_.size());
		const float sub = (samples_target_ > 0U) ? (static_cast<float>(sample_frame_times_.size()) / static_cast<float>(samples_target_)) : 0.0f;
		return std::clamp((done + sub) / static_cast<float>(total_planned_steps_), 0.0f, 0.99f);
	}

	[[nodiscard]] const std::vector<CandidateEvaluation>& evaluated_candidates() const noexcept { return evaluated_; }
	[[nodiscard]] const std::vector<ParameterSensitivityEntry>& sensitivities() const noexcept { return sensitivities_; }
	[[nodiscard]] int best_candidate_index() const noexcept { return best_candidate_idx_; }
	[[nodiscard]] const PerformanceProfileSettings& backup_profile() const noexcept { return restore_backup_; }

	void start(const PerformanceProfileSettings& current_settings) {
		weights_.sanitize();
		restore_backup_ = current_settings;
		evaluated_.clear();
		sensitivities_.clear();
		best_candidate_idx_ = -1;
		pending_queue_.clear();
		visited_hashes_.clear();
		reference_captured_ = false;
		restore_requested_ = false;
		benchmark_capture_requested_ = false;
		completion_notified_ = false;
		elapsed_seconds_ = 0.0;
		search_start_time_ = std::chrono::steady_clock::now();
		bottleneck_note_.clear();

		build_architectural_queue(current_settings);

		if (weights_.evaluate_gpu_visual_fidelity) {
			phase_ = AutoTunerPhase::CapturingReference;
			reference_settings_ = build_reference_profile(current_settings);
			pending_profile_ = reference_settings_;
			has_pending_profile_ = true;
			awaiting_reference_frame_ = true;
			reference_warmup_remaining_ = 1U;
			wants_rerender_ = true;
			status_message_ = "Capturing high-accuracy GPU reference frame...";
		} else {
			phase_ = AutoTunerPhase::ExploringArchitecture;
			start_next_pending_candidate();
		}
	}

	void pause() noexcept {
		if (!is_running()) return;
		paused_from_phase_ = phase_;
		phase_ = AutoTunerPhase::Paused;
		status_message_ = "Analysis paused.";
	}

	void resume() noexcept {
		if (phase_ != AutoTunerPhase::Paused) return;
		phase_ = paused_from_phase_;
		wants_rerender_ = true;
		status_message_ = std::string(auto_tuner_phase_name(phase_)) + ": " + active_candidate_.label;
	}

	void cancel(bool restore_original) noexcept {
		if (!is_active()) return;
		restore_requested_ = restore_original;
		has_pending_profile_ = false;
		awaiting_reference_frame_ = false;
		wants_rerender_ = false;
		phase_ = AutoTunerPhase::Cancelled;
		elapsed_seconds_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - search_start_time_).count();
		status_message_ = restore_original ? "Analysis cancelled; restored initial settings." : "Analysis cancelled.";
	}

	void promote_candidate_to_preset(size_t index) {
		if (index >= evaluated_.size()) return;
		const auto& c = evaluated_[index];
		set_saved_preset(c.settings, c.composite_score, c.settings.describe_short(), current_timestamp_string());
	}

	void rescore_evaluated_candidates() noexcept {
		weights_.sanitize();
		for (auto& ev : evaluated_) {
			compute_scores(ev);
		}
		refresh_best_index();
		if (best_candidate_idx_ >= 0 && static_cast<size_t>(best_candidate_idx_) < evaluated_.size() && has_saved_preset_) {
			const auto& winner = evaluated_[static_cast<size_t>(best_candidate_idx_)];
			if (winner.settings == saved_preset_) {
				saved_preset_score_ = winner.composite_score;
			}
		}
	}

	void advance_timer(double dt) noexcept {
		if (!is_running()) return;
		elapsed_seconds_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - search_start_time_).count();
		if (cooldown_remaining_s_ > 0.0) {
			cooldown_remaining_s_ = std::max(0.0, cooldown_remaining_s_ - dt);
		}
	}

	[[nodiscard]] bool has_pending_profile_apply() const noexcept {
		return is_running() && has_pending_profile_ && cooldown_remaining_s_ <= 0.0;
	}

	[[nodiscard]] PerformanceProfileSettings consume_pending_profile() noexcept {
		has_pending_profile_ = false;
		wants_rerender_ = true;
		return pending_profile_;
	}

	[[nodiscard]] bool wants_rerender_dispatch() noexcept {
		if (!is_running() || cooldown_remaining_s_ > 0.0 || has_pending_profile_) {
			return false;
		}
		const bool r = wants_rerender_;
		wants_rerender_ = false;
		return r;
	}

	[[nodiscard]] bool is_awaiting_frame() const noexcept {
		return is_running() && !has_pending_profile_ && cooldown_remaining_s_ <= 0.0;
	}

	[[nodiscard]] bool wants_reference_capture() const noexcept {
		return phase_ == AutoTunerPhase::CapturingReference && awaiting_reference_frame_ && reference_warmup_remaining_ == 0U;
	}

	void on_reference_warmup_frame() noexcept {
		if (phase_ != AutoTunerPhase::CapturingReference) return;
		if (reference_warmup_remaining_ > 0U) {
			--reference_warmup_remaining_;
			wants_rerender_ = true;
		}
	}

	void notify_reference_captured(bool success) {
		if (phase_ != AutoTunerPhase::CapturingReference) return;
		reference_captured_ = success;
		awaiting_reference_frame_ = false;
		phase_ = AutoTunerPhase::ExploringArchitecture;
		start_next_pending_candidate();
	}

	[[nodiscard]] bool has_reference_captured() const noexcept {
		return reference_captured_;
	}

	[[nodiscard]] bool wants_sample() const noexcept {
		return (phase_ == AutoTunerPhase::ExploringArchitecture
			|| phase_ == AutoTunerPhase::RefiningParameters
			|| phase_ == AutoTunerPhase::VerifyingWinner)
			&& !has_pending_profile_ && cooldown_remaining_s_ <= 0.0;
	}

	[[nodiscard]] bool wants_visual_evaluation() const noexcept {
		return wants_sample() && reference_captured_ && weights_.evaluate_gpu_visual_fidelity && warmup_remaining_ == 0U && !latest_visual_.valid;
	}

	void submit_sample(const TunerSampleTelemetry& sample, const VisualQualityMeasurement& visual) {
		if (!wants_sample()) return;

		if (warmup_remaining_ > 0U) {
			--warmup_remaining_;
			wants_rerender_ = true;
			return;
		}

		if (visual.valid) {
			latest_visual_ = visual;
		}

		const double ft = std::max(sample.dispatch_ms, 0.01);
		sample_frame_times_.push_back(ft);
		sample_fps_values_.push_back(sample.frame_fps > 0.0 ? sample.frame_fps : (1000.0 / ft));
		sample_sim_times_.push_back(sample.sim_tick_ms);
		sample_dispatch_times_.push_back(sample.dispatch_ms);
		sample_upload_times_.push_back(sample.texture_upload_ms);
		sample_iterations_.push_back(sample.average_iterations);
		sample_saturation_.push_back(sample.ray_saturation_ratio);
		if (sample.used_gpu_path) {
			++sample_gpu_hits_;
		}
		sample_total_pixels_ += sample.total_pixels;

		if (!sample.bottleneck_summary.empty()) {
			bottleneck_note_ = sample.bottleneck_summary;
		}

		const bool catastrophically_slow = weights_.enforce_minimum_fps
			&& (weights_.fps >= weights_.render_quality)
			&& (sample_frame_times_.size() >= 2U)
			&& (ft > (1000.0 / std::max(weights_.minimum_acceptable_fps, 5.0)) * 2.5);

		if (catastrophically_slow) {
			finalize_candidate(true);
			return;
		}

		if (sample_frame_times_.size() >= samples_target_) {
			finalize_candidate(false);
			return;
		}

		wants_rerender_ = true;
	}

	[[nodiscard]] bool consume_completion_notification() noexcept {
		if (phase_ == AutoTunerPhase::Completed && !completion_notified_) {
			completion_notified_ = true;
			return true;
		}
		return false;
	}

	[[nodiscard]] bool consume_restore_request() noexcept {
		if (restore_requested_) {
			restore_requested_ = false;
			return true;
		}
		return false;
	}

	[[nodiscard]] bool consume_benchmark_capture_request() noexcept {
		if (benchmark_capture_requested_) {
			benchmark_capture_requested_ = false;
			return true;
		}
		return false;
	}
};

}
