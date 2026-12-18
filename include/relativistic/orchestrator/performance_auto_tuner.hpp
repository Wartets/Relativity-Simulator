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
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace Relativistic::Orchestrator {

enum class TunerOptimizationAlgorithm : uint32_t {
	CoordinateDescent = 0,
	SimulatedAnnealing = 1,
	EvolutionarySearch = 2,
	RandomSobolSearch = 3,
	BayesianSurrogate = 4
};

inline constexpr uint32_t kTunerOptimizationAlgorithmCount = 5;

[[nodiscard]] inline const char* tuner_algorithm_name(TunerOptimizationAlgorithm alg) noexcept {
	switch (alg) {
		case TunerOptimizationAlgorithm::CoordinateDescent: return "Coordinate Descent & Synergy";
		case TunerOptimizationAlgorithm::SimulatedAnnealing: return "Simulated Annealing";
		case TunerOptimizationAlgorithm::EvolutionarySearch: return "Evolutionary Search";
		case TunerOptimizationAlgorithm::RandomSobolSearch: return "Quasi-Random Sobol + Polish";
		case TunerOptimizationAlgorithm::BayesianSurrogate: return "Bayesian Surrogate (UCB)";
	}
	return "Coordinate Descent & Synergy";
}

[[nodiscard]] inline const char* tuner_algorithm_description(TunerOptimizationAlgorithm alg) noexcept {
	switch (alg) {
		case TunerOptimizationAlgorithm::CoordinateDescent: return "Explores hardware paths then iteratively optimizes each parameter axis and top parameter synergies.";
		case TunerOptimizationAlgorithm::SimulatedAnnealing: return "Stochastic perturbations with cooling acceptance probability to escape local optima across coupled settings.";
		case TunerOptimizationAlgorithm::EvolutionarySearch: return "Maintains a population of top-scoring profiles, applying crossover and mutation over generations.";
		case TunerOptimizationAlgorithm::RandomSobolSearch: return "Low-discrepancy Halton/Sobol coverage of the feasible constrained space followed by local coordinate polish.";
		case TunerOptimizationAlgorithm::BayesianSurrogate: return "Fits an inverse-distance surrogate model over evaluated profiles and selects high-UCB candidates.";
	}
	return "";
}

struct PipelineSearchMask {
	bool allow_gpu_fp64{true};
	bool allow_gpu_ds{true};
	bool allow_gpu_fp32{true};
	bool allow_multi_gpu{true};
	bool allow_cpu_fp64{true};
	bool allow_cpu_ds{true};
	bool allow_cpu_fp32{true};

	[[nodiscard]] bool allows(bool use_gpu, uint32_t precision_mode, bool multi_gpu = false) const noexcept {
		if (use_gpu) {
			if (multi_gpu && !allow_multi_gpu) return false;
			if (precision_mode == 0U) return allow_gpu_fp64;
			if (precision_mode == 1U) return allow_gpu_ds;
			return allow_gpu_fp32;
		}
		if (precision_mode == 0U) return allow_cpu_fp64;
		if (precision_mode == 1U) return allow_cpu_ds;
		return allow_cpu_fp32;
	}

	[[nodiscard]] bool any_allowed() const noexcept {
		return allow_gpu_fp64 || allow_gpu_ds || allow_gpu_fp32 || allow_cpu_fp64 || allow_cpu_ds || allow_cpu_fp32;
	}

	void ensure_at_least_one(bool gpu_available, bool fp64_supported) noexcept {
		if (gpu_available) {
			if ((fp64_supported && allow_gpu_fp64) || allow_gpu_ds || allow_gpu_fp32) return;
		}
		if (allow_cpu_fp64 || allow_cpu_ds || allow_cpu_fp32) return;
		if (gpu_available) {
			if (fp64_supported) allow_gpu_fp64 = true;
			else allow_gpu_ds = true;
		} else {
			allow_cpu_fp64 = true;
		}
	}
};

enum class ConstraintMode : uint32_t {
	Free = 0,
	Fixed = 1,
	Range = 2
};

struct DoubleConstraint {
	ConstraintMode mode{ConstraintMode::Free};
	double fixed_value{1.0};
	double min_value{0.0};
	double max_value{1.0};

	void sanitize(double abs_min, double abs_max) noexcept {
		fixed_value = std::clamp(fixed_value, abs_min, abs_max);
		min_value = std::clamp(min_value, abs_min, abs_max);
		max_value = std::clamp(max_value, abs_min, abs_max);
		if (min_value > max_value) std::swap(min_value, max_value);
	}

	[[nodiscard]] double apply(double v, double abs_min, double abs_max) const noexcept {
		if (mode == ConstraintMode::Fixed) return std::clamp(fixed_value, abs_min, abs_max);
		if (mode == ConstraintMode::Range) return std::clamp(v, std::max(abs_min, min_value), std::min(abs_max, max_value));
		return std::clamp(v, abs_min, abs_max);
	}
};

struct UintConstraint {
	ConstraintMode mode{ConstraintMode::Free};
	uint32_t fixed_value{0};
	uint32_t min_value{0};
	uint32_t max_value{1};

	void sanitize(uint32_t abs_min, uint32_t abs_max) noexcept {
		fixed_value = std::clamp(fixed_value, abs_min, abs_max);
		min_value = std::clamp(min_value, abs_min, abs_max);
		max_value = std::clamp(max_value, abs_min, abs_max);
		if (min_value > max_value) std::swap(min_value, max_value);
	}

	[[nodiscard]] uint32_t apply(uint32_t v, uint32_t abs_min, uint32_t abs_max) const noexcept {
		if (mode == ConstraintMode::Fixed) return std::clamp(fixed_value, abs_min, abs_max);
		if (mode == ConstraintMode::Range) return std::clamp(v, std::max(abs_min, min_value), std::min(abs_max, max_value));
		return std::clamp(v, abs_min, abs_max);
	}
};

struct BoolConstraint {
	ConstraintMode mode{ConstraintMode::Free};
	bool fixed_value{false};

	[[nodiscard]] bool apply(bool v) const noexcept {
		return (mode == ConstraintMode::Fixed) ? fixed_value : v;
	}
};

struct ParameterConstraintSet {
	DoubleConstraint resolution_scale{ConstraintMode::Free, 1.0, 0.25, 1.50};
	UintConstraint max_ray_steps{ConstraintMode::Free, 4096U, 512U, 16384U};
	DoubleConstraint far_field_step_scale{ConstraintMode::Free, 4.0, 1.0, 12.0};
	DoubleConstraint pole_guard_precision_scale{ConstraintMode::Free, 4.0, 0.5, 8.0};
	BoolConstraint space_skipping_enabled{ConstraintMode::Free, false};
	DoubleConstraint space_skip_radius_scale{ConstraintMode::Free, 140.0, 20.0, 500.0};
	BoolConstraint lod_enabled{ConstraintMode::Free, false};
	DoubleConstraint lod_distance_scale{ConstraintMode::Free, 1000.0, 100.0, 5000.0};
	UintConstraint lod_reduced_ray_steps{ConstraintMode::Free, 256U, 64U, 2048U};
	UintConstraint reconstruction_mode{ConstraintMode::Free, 0U, 0U, 2U};
	BoolConstraint spectral_lut_enabled{ConstraintMode::Free, true};
	UintConstraint spectral_lut_size{ConstraintMode::Free, 1024U, 128U, 4096U};
	BoolConstraint sky_cache_enabled{ConstraintMode::Free, false};
	UintConstraint sky_cache_resolution{ConstraintMode::Free, 1U, 0U, 2U};
	UintConstraint gpu_band_pipeline_depth{ConstraintMode::Free, 2U, 1U, 3U};
	BoolConstraint async_pbo_streaming_enabled{ConstraintMode::Free, true};
	BoolConstraint gpu_post_processing_enabled{ConstraintMode::Free, true};
	BoolConstraint dynamic_resolution_enabled{ConstraintMode::Free, false};
	BoolConstraint interlace_rendering_enabled{ConstraintMode::Free, false};
	BoolConstraint adaptive_tile_prepass_enabled{ConstraintMode::Free, false};
	BoolConstraint body_bvh_enabled{ConstraintMode::Free, true};
	UintConstraint body_lighting_detail{ConstraintMode::Free, 2U, 0U, 2U};
	UintConstraint step_controller_mode{ConstraintMode::Free, 1U, 0U, 2U};
	UintConstraint pixel_filter{ConstraintMode::Free, 1U, 0U, 15U};
	BoolConstraint cpu_analytic_christoffel{ConstraintMode::Free, true};

	void sanitize() noexcept {
		resolution_scale.sanitize(0.15, 2.0);
		max_ray_steps.sanitize(128U, 32768U);
		far_field_step_scale.sanitize(1.0, 15.0);
		pole_guard_precision_scale.sanitize(0.05, 10.0);
		space_skip_radius_scale.sanitize(5.0, 1000.0);
		lod_distance_scale.sanitize(10.0, 50000.0);
		lod_reduced_ray_steps.sanitize(16U, 4096U);
		reconstruction_mode.sanitize(0U, 2U);
		spectral_lut_size.sanitize(128U, 4096U);
		sky_cache_resolution.sanitize(0U, 3U);
		gpu_band_pipeline_depth.sanitize(1U, 3U);
		body_lighting_detail.sanitize(0U, 2U);
		step_controller_mode.sanitize(0U, 2U);
		pixel_filter.sanitize(0U, static_cast<uint32_t>(Render::kViewportPixelFilterModeCount - 1));
	}

	void reset_all() noexcept {
		*this = ParameterConstraintSet{};
	}
};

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
	uint32_t refinement_passes{2};
	uint32_t samples_per_candidate{5};
	uint32_t warmup_frames{2};
	double calm_interval_seconds{0.10};
	double convergence_threshold{0.15};
	double max_duration_seconds{0.0};
	bool joint_interaction_search{true};
	bool live_ui_sync{true};
	bool evaluate_gpu_visual_fidelity{true};
	bool capture_benchmark_on_finish{true};
	TunerOptimizationAlgorithm algorithm{TunerOptimizationAlgorithm::CoordinateDescent};
	PipelineSearchMask pipeline_mask{};
	ParameterConstraintSet constraints{};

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
		search_depth = std::min(search_depth, 4U);
		refinement_passes = std::clamp(refinement_passes, 1U, 5U);
		samples_per_candidate = std::clamp(samples_per_candidate, 2U, 60U);
		warmup_frames = std::clamp(warmup_frames, 1U, 12U);
		calm_interval_seconds = std::clamp(calm_interval_seconds, 0.0, 2.0);
		convergence_threshold = std::clamp(convergence_threshold, 0.01, 2.0);
		max_duration_seconds = std::clamp(max_duration_seconds, 0.0, 3600.0);
		if (static_cast<uint32_t>(algorithm) >= kTunerOptimizationAlgorithmCount) {
			algorithm = TunerOptimizationAlgorithm::CoordinateDescent;
		}
		constraints.sanitize();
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
	bool async_pbo_streaming_enabled{true};
	uint32_t async_pbo_ring_depth{2};
	uint32_t gpu_band_pipeline_depth{2};
	bool multi_gpu_enabled{false};
	double multi_gpu_load_balance_smoothing{0.80};
	uint32_t reconstruction_mode{0};
	double discontinuity_blend_threshold{0.25};
	bool spectral_lut_enabled{true};
	uint32_t spectral_lut_size{1024};
	bool sky_cache_enabled{false};
	uint32_t sky_cache_resolution{1};
	double prepass_distance_threshold_rh{160.0};
	double prepass_impact_margin_rh{150.0};
	bool async_ui_diagnostics{true};
	double diagnostics_update_rate_hz{10.0};
	bool body_bvh_enabled{true};
	uint32_t body_bvh_min_bodies{8};
	bool cpu_analytic_christoffel{true};
	bool gpu_post_processing_enabled{true};
	bool cpu_fallback_during_gpu_compile{true};
	uint32_t rolling_average_frame_count{10};
	uint32_t complex_render_mode{0};
	uint32_t complex_normal_quality{1};
	uint32_t complex_max_raymarch_steps{24};
	double complex_step_relaxation{0.75};
	double complex_hit_epsilon{0.002};
	uint32_t complex_lod_full_pixel_threshold{24};
	uint32_t complex_lod_proxy_pixel_threshold{6};
	bool complex_cast_shadows{true};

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
		mix_u64(async_pbo_streaming_enabled ? 1ULL : 0ULL);
		mix_u64(async_pbo_ring_depth);
		mix_u64(gpu_band_pipeline_depth);
		mix_u64(multi_gpu_enabled ? 1ULL : 0ULL);
		mix_dbl(multi_gpu_load_balance_smoothing, 100.0);
		mix_u64(reconstruction_mode);
		mix_dbl(discontinuity_blend_threshold, 100.0);
		mix_u64(spectral_lut_enabled ? 1ULL : 0ULL);
		mix_u64(spectral_lut_size);
		mix_u64(sky_cache_enabled ? 1ULL : 0ULL);
		mix_u64(sky_cache_resolution);
		mix_dbl(prepass_distance_threshold_rh, 10.0);
		mix_dbl(prepass_impact_margin_rh, 10.0);
		mix_u64(async_ui_diagnostics ? 1ULL : 0ULL);
		mix_dbl(diagnostics_update_rate_hz, 10.0);
		mix_u64(body_bvh_enabled ? 1ULL : 0ULL);
		mix_u64(body_bvh_min_bodies);
		mix_u64(cpu_analytic_christoffel ? 1ULL : 0ULL);
		mix_u64(gpu_post_processing_enabled ? 1ULL : 0ULL);
		mix_u64(cpu_fallback_during_gpu_compile ? 1ULL : 0ULL);
		mix_u64(rolling_average_frame_count);
		mix_u64(complex_render_mode);
		mix_u64(complex_normal_quality);
		mix_u64(complex_max_raymarch_steps);
		mix_dbl(complex_step_relaxation, 100.0);
		mix_dbl(complex_hit_epsilon, 10000.0);
		mix_u64(complex_lod_full_pixel_threshold);
		mix_u64(complex_lod_proxy_pixel_threshold);
		mix_u64(complex_cast_shadows ? 1ULL : 0ULL);
		return h;
	}

	[[nodiscard]] std::string describe_short() const {
		const char* prec_str = (precision_mode == 0U) ? "FP64" : (precision_mode == 1U ? "DS" : "FP32");
		const char* backend_str = use_gpu_compute
			? (multi_gpu_enabled ? "Multi-GPU" : "GPU")
			: (simd_pipeline ? "CPU-SIMD" : "CPU-Scalar");
		const char* sub_str = interlace_rendering_enabled
			? " | Interlaced"
			: (reconstruction_mode == 1U ? " | CB-2x" : (reconstruction_mode == 2U ? " | Temporal-CB" : ""));
		char buf[224];
		std::snprintf(
			buf, sizeof(buf),
			"%s | %.2fx | %u steps | %s | %s%s%s",
			backend_str,
			resolution_scale,
			max_ray_steps,
			prec_str,
			space_skipping_enabled ? "SpaceSkip" : "FullStep",
			sub_str,
			sky_cache_enabled ? " | SkyCache" : ""
		);
		return std::string(buf);
	}
};

struct SavedTunerPreset {
	std::string name{};
	PerformanceProfileSettings settings{};
	double score{0.0};
	double mean_fps{0.0};
	std::string summary{};
	std::string timestamp{};
	std::string algorithm_name{};
	std::string metric_name{};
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
	uint32_t compatible_gpu_count{1};
	bool multi_gpu_available{false};
	bool sky_enabled{true};
	bool sky_cache_eligible{false};
	bool primary_disk_enabled{true};
	bool has_primary_black_hole{true};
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
	std::vector<SavedTunerPreset> saved_presets_{};
	int active_preset_index_{-1};
	uint32_t failed_pipeline_mask_{0};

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
	double round_start_best_score_{0.0};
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

	[[nodiscard]] static constexpr uint32_t pipeline_bit(bool use_gpu, uint32_t precision_mode) noexcept {
		return 1U << ((use_gpu ? 3U : 0U) + std::min(precision_mode, 2U));
	}

	[[nodiscard]] bool is_pipeline_allowed_and_supported(bool use_gpu, uint32_t precision_mode, bool multi_gpu = false) const noexcept {
		if ((failed_pipeline_mask_ & pipeline_bit(use_gpu, precision_mode)) != 0U) return false;
		if (!weights_.pipeline_mask.allows(use_gpu, precision_mode, multi_gpu)) return false;
		if (use_gpu) {
			if (!hardware_.vulkan_compute_available || !hardware_.gpu_supports_current_scene) return false;
			if (precision_mode == 0U && !hardware_.vulkan_fp64_supported) return false;
			if (multi_gpu && !hardware_.multi_gpu_available) return false;
		}
		return true;
	}

	[[nodiscard]] std::pair<bool, uint32_t> resolve_allowed_pipeline(bool want_gpu, uint32_t want_prec) const noexcept {
		if (is_pipeline_allowed_and_supported(want_gpu, want_prec, false)) {
			return {want_gpu, want_prec};
		}
		const std::array<std::pair<bool, uint32_t>, 6> fallback_order{{
			{true, 0U}, {true, 1U}, {true, 2U},
			{false, 0U}, {false, 1U}, {false, 2U}
		}};
		for (const auto& [g, p] : fallback_order) {
			if (is_pipeline_allowed_and_supported(g, p, false)) {
				return {g, p};
			}
		}
		return {hardware_.vulkan_compute_available && hardware_.gpu_supports_current_scene, hardware_.vulkan_fp64_supported ? 0U : 1U};
	}

	void apply_constraints_and_safety(PerformanceProfileSettings& s) const noexcept {
		const auto& c = weights_.constraints;
		const auto [resolved_gpu, resolved_prec] = resolve_allowed_pipeline(s.use_gpu_compute, s.precision_mode);
		s.use_gpu_compute = resolved_gpu;
		s.precision_mode = resolved_prec;

		if (!s.use_gpu_compute || !is_pipeline_allowed_and_supported(true, s.precision_mode, true)) {
			s.multi_gpu_enabled = false;
		}

		s.resolution_scale = c.resolution_scale.apply(s.resolution_scale, 0.15, 2.0);
		s.max_ray_steps = c.max_ray_steps.apply(s.max_ray_steps, 128U, 32768U);
		s.far_field_step_scale = c.far_field_step_scale.apply(s.far_field_step_scale, 1.0, 15.0);
		s.pole_guard_precision_scale = c.pole_guard_precision_scale.apply(s.pole_guard_precision_scale, 0.05, 10.0);
		s.space_skipping_enabled = c.space_skipping_enabled.apply(s.space_skipping_enabled);
		s.space_skip_radius_scale = c.space_skip_radius_scale.apply(s.space_skip_radius_scale, 5.0, 1000.0);
		s.lod_enabled = c.lod_enabled.apply(s.lod_enabled);
		s.lod_distance_scale = c.lod_distance_scale.apply(s.lod_distance_scale, 10.0, 50000.0);
		s.lod_reduced_ray_steps = c.lod_reduced_ray_steps.apply(s.lod_reduced_ray_steps, 16U, 4096U);
		s.spectral_lut_enabled = c.spectral_lut_enabled.apply(s.spectral_lut_enabled);
		s.spectral_lut_size = c.spectral_lut_size.apply(s.spectral_lut_size, 128U, 4096U);
		s.sky_cache_enabled = c.sky_cache_enabled.apply(s.sky_cache_enabled);
		s.sky_cache_resolution = c.sky_cache_resolution.apply(s.sky_cache_resolution, 0U, 2U);
		s.gpu_band_pipeline_depth = c.gpu_band_pipeline_depth.apply(s.gpu_band_pipeline_depth, 1U, 3U);
		s.async_pbo_streaming_enabled = c.async_pbo_streaming_enabled.apply(s.async_pbo_streaming_enabled);
		s.gpu_post_processing_enabled = c.gpu_post_processing_enabled.apply(s.gpu_post_processing_enabled);
		s.dynamic_resolution_enabled = c.dynamic_resolution_enabled.apply(s.dynamic_resolution_enabled);
		s.interlace_rendering_enabled = c.interlace_rendering_enabled.apply(s.interlace_rendering_enabled);
		s.adaptive_tile_prepass_enabled = c.adaptive_tile_prepass_enabled.apply(s.adaptive_tile_prepass_enabled);
		s.body_bvh_enabled = c.body_bvh_enabled.apply(s.body_bvh_enabled);
		s.body_lighting_detail = c.body_lighting_detail.apply(s.body_lighting_detail, 0U, 2U);
		s.step_controller_mode = c.step_controller_mode.apply(s.step_controller_mode, 0U, 2U);
		s.pixel_filter = static_cast<Render::ViewportPixelFilterMode>(c.pixel_filter.apply(static_cast<uint32_t>(s.pixel_filter), 0U, static_cast<uint32_t>(Render::kViewportPixelFilterModeCount - 1)));
		s.cpu_analytic_christoffel = c.cpu_analytic_christoffel.apply(s.cpu_analytic_christoffel);
		s.reconstruction_mode = c.reconstruction_mode.apply(s.reconstruction_mode, 0U, 2U);

		if (s.use_gpu_compute) {
			s.interlace_rendering_enabled = false;
			const uint64_t scaled_px = static_cast<uint64_t>(std::max(hardware_.viewport_width, 320U)) * static_cast<uint64_t>(std::max(hardware_.viewport_height, 240U));
			const double eff_px = static_cast<double>(scaled_px) * s.resolution_scale * s.resolution_scale;
			if (s.precision_mode == 0U && eff_px > 2.5e6 && s.max_ray_steps > 10240U) {
				s.max_ray_steps = 10240U;
			}
			if (eff_px > 6.0e6 && s.max_ray_steps > 8192U) {
				s.max_ray_steps = 8192U;
			}
		}
		if (s.interlace_rendering_enabled) {
			s.reconstruction_mode = 0U;
		}
		if (!hardware_.sky_cache_eligible) {
			s.sky_cache_enabled = false;
		}
		if (hardware_.has_primary_black_hole && hardware_.primary_disk_enabled) {
			s.adaptive_tile_prepass_enabled = false;
		}
		s.async_pbo_ring_depth = std::clamp(s.async_pbo_ring_depth, 2U, 3U);
		s.multi_gpu_load_balance_smoothing = std::clamp(s.multi_gpu_load_balance_smoothing, 0.0, 0.95);
		s.discontinuity_blend_threshold = std::clamp(s.discontinuity_blend_threshold, 0.01, 2.0);
		s.prepass_distance_threshold_rh = std::clamp(s.prepass_distance_threshold_rh, 20.0, 2000.0);
		s.prepass_impact_margin_rh = std::clamp(s.prepass_impact_margin_rh, 20.0, 2000.0);
		s.body_bvh_min_bodies = std::clamp(s.body_bvh_min_bodies, 2U, 64U);
	}

	void enqueue_unique(std::string label, std::string stage, PerformanceProfileSettings s, std::string axis_name = {}, std::string value_label = {}) {
		apply_constraints_and_safety(s);
		if (!mark_visited(s)) {
			return;
		}
		pending_queue_.push_back(PendingCandidate{std::move(label), std::move(stage), std::move(axis_name), std::move(value_label), s});
	}

	[[nodiscard]] PerformanceProfileSettings build_reference_profile(const PerformanceProfileSettings& base) const noexcept {
		PerformanceProfileSettings ref = base;
		ref.resolution_scale = std::clamp(base.resolution_scale, 0.75, 1.0);
		ref.max_ray_steps = std::clamp(std::max(base.max_ray_steps, 6144U), 2048U, 8192U);
		ref.precision_mode = hardware_.vulkan_fp64_supported ? 0U : 1U;
		ref.pixel_filter = Render::ViewportPixelFilterMode::Lanczos;
		ref.interlace_rendering_enabled = false;
		ref.reconstruction_mode = 0U;
		ref.dynamic_resolution_enabled = false;
		ref.lod_enabled = false;
		ref.space_skipping_enabled = false;
		ref.adaptive_tile_prepass_enabled = false;
		ref.sky_cache_enabled = false;
		ref.spectral_lut_enabled = false;
		ref.far_field_step_scale = 1.0;
		ref.pole_guard_precision_scale = std::max(base.pole_guard_precision_scale, 4.0);
		ref.body_render_low_power_mode = false;
		ref.body_noise_octaves = std::max(base.body_noise_octaves, 4U);
		ref.body_shadows_enabled = true;
		ref.body_disk_occlusion_enabled = true;
		ref.body_lighting_detail = 2U;
		ref.use_gpu_compute = hardware_.vulkan_compute_available && hardware_.gpu_supports_current_scene;
		return ref;
	}

	[[nodiscard]] static double halton_value(uint32_t index, uint32_t base) noexcept {
		double f = 1.0;
		double r = 0.0;
		while (index > 0U) {
			f /= static_cast<double>(base);
			r += f * static_cast<double>(index % base);
			index /= base;
		}
		return r;
	}

	[[nodiscard]] PerformanceProfileSettings sample_sobol_profile(uint32_t seq_idx, const PerformanceProfileSettings& anchor) const noexcept {
		PerformanceProfileSettings s = anchor;
		const std::array<std::pair<bool, uint32_t>, 6> all_pipelines{{
			{true, 0U}, {true, 1U}, {true, 2U},
			{false, 0U}, {false, 1U}, {false, 2U}
		}};
		std::vector<std::pair<bool, uint32_t>> allowed_pipes;
		for (const auto& [g, p] : all_pipelines) {
			if (is_pipeline_allowed_and_supported(g, p, false)) {
				allowed_pipes.emplace_back(g, p);
			}
		}
		if (!allowed_pipes.empty()) {
			const auto [g, p] = allowed_pipes[seq_idx % allowed_pipes.size()];
			s.use_gpu_compute = g;
			s.precision_mode = p;
		}
		s.resolution_scale = std::round((0.35 + halton_value(seq_idx + 1U, 2U) * 1.15) * 20.0) * 0.05;
		static constexpr uint32_t kStepTiers[] = {1024U, 1536U, 2048U, 4096U, 6144U, 8192U};
		s.max_ray_steps = kStepTiers[static_cast<size_t>(halton_value(seq_idx + 1U, 3U) * 6.0) % 6U];
		s.far_field_step_scale = 1.0 + halton_value(seq_idx + 1U, 5U) * 9.0;
		s.space_skipping_enabled = halton_value(seq_idx + 1U, 7U) > 0.45;
		s.space_skip_radius_scale = 60.0 + halton_value(seq_idx + 1U, 11U) * 240.0;
		s.reconstruction_mode = static_cast<uint32_t>(halton_value(seq_idx + 1U, 13U) * 3.0) % 3U;
		s.spectral_lut_enabled = halton_value(seq_idx + 1U, 17U) > 0.25;
		s.sky_cache_enabled = hardware_.sky_cache_eligible && (halton_value(seq_idx + 1U, 19U) > 0.5);
		s.lod_enabled = halton_value(seq_idx + 1U, 23U) > 0.65;
		s.gpu_band_pipeline_depth = 1U + (seq_idx % 3U);
		s.async_pbo_streaming_enabled = halton_value(seq_idx + 1U, 29U) > 0.2;
		s.gpu_post_processing_enabled = halton_value(seq_idx + 1U, 31U) > 0.2;
		apply_constraints_and_safety(s);
		return s;
	}

	[[nodiscard]] PerformanceProfileSettings mutate_profile(const PerformanceProfileSettings& base, double temperature, uint32_t seed) const noexcept {
		std::mt19937 rng(seed);
		std::uniform_real_distribution<double> u01(0.0, 1.0);
		PerformanceProfileSettings s = base;
		const auto& c = weights_.constraints;

		if (c.resolution_scale.mode != ConstraintMode::Fixed && u01(rng) < 0.55) {
			const double delta = (u01(rng) - 0.5) * 0.6 * temperature;
			s.resolution_scale = std::round((s.resolution_scale + delta) * 20.0) * 0.05;
		}
		if (c.max_ray_steps.mode != ConstraintMode::Fixed && u01(rng) < 0.45) {
			const double mult = std::pow(2.0, (u01(rng) - 0.5) * 2.0 * temperature);
			s.max_ray_steps = static_cast<uint32_t>(std::clamp(static_cast<double>(s.max_ray_steps) * mult, 256.0, 16384.0));
		}
		if (c.far_field_step_scale.mode != ConstraintMode::Fixed && u01(rng) < 0.45) {
			s.far_field_step_scale += (u01(rng) - 0.5) * 6.0 * temperature;
		}
		if (c.space_skipping_enabled.mode != ConstraintMode::Fixed && u01(rng) < 0.30) {
			s.space_skipping_enabled = !s.space_skipping_enabled;
		}
		if (c.reconstruction_mode.mode != ConstraintMode::Fixed && u01(rng) < 0.30) {
			s.reconstruction_mode = static_cast<uint32_t>(rng() % 3U);
		}
		if (c.spectral_lut_enabled.mode != ConstraintMode::Fixed && u01(rng) < 0.25) {
			s.spectral_lut_enabled = !s.spectral_lut_enabled;
		}
		if (c.sky_cache_enabled.mode != ConstraintMode::Fixed && hardware_.sky_cache_eligible && u01(rng) < 0.25) {
			s.sky_cache_enabled = !s.sky_cache_enabled;
		}
		if (c.lod_enabled.mode != ConstraintMode::Fixed && u01(rng) < 0.25) {
			s.lod_enabled = !s.lod_enabled;
		}
		if (c.gpu_band_pipeline_depth.mode != ConstraintMode::Fixed && s.use_gpu_compute && u01(rng) < 0.30) {
			s.gpu_band_pipeline_depth = 1U + (rng() % 3U);
		}
		if (c.step_controller_mode.mode != ConstraintMode::Fixed && u01(rng) < 0.20) {
			s.step_controller_mode = rng() % 3U;
		}
		if (u01(rng) < 0.25 * temperature) {
			const std::array<std::pair<bool, uint32_t>, 6> all_pipes{{
				{true, 0U}, {true, 1U}, {true, 2U},
				{false, 0U}, {false, 1U}, {false, 2U}
			}};
			std::vector<std::pair<bool, uint32_t>> allowed;
			for (const auto& [g, p] : all_pipes) {
				if (is_pipeline_allowed_and_supported(g, p, false)) allowed.emplace_back(g, p);
			}
			if (!allowed.empty()) {
				const auto [g, p] = allowed[rng() % allowed.size()];
				s.use_gpu_compute = g;
				s.precision_mode = p;
			}
		}
		apply_constraints_and_safety(s);
		return s;
	}

	[[nodiscard]] PerformanceProfileSettings crossover_profiles(const PerformanceProfileSettings& a, const PerformanceProfileSettings& b, uint32_t seed) const noexcept {
		std::mt19937 rng(seed);
		PerformanceProfileSettings s = (rng() & 1U) ? a : b;
		if (rng() & 1U) s.resolution_scale = b.resolution_scale;
		if (rng() & 1U) s.max_ray_steps = b.max_ray_steps;
		if (rng() & 1U) s.far_field_step_scale = b.far_field_step_scale;
		if (rng() & 1U) s.space_skipping_enabled = b.space_skipping_enabled;
		if (rng() & 1U) s.reconstruction_mode = b.reconstruction_mode;
		if (rng() & 1U) s.spectral_lut_enabled = b.spectral_lut_enabled;
		if (rng() & 1U) s.sky_cache_enabled = b.sky_cache_enabled;
		if (rng() & 1U) s.lod_enabled = b.lod_enabled;
		if (rng() & 1U) s.gpu_band_pipeline_depth = b.gpu_band_pipeline_depth;
		if (rng() & 1U) s.async_pbo_streaming_enabled = b.async_pbo_streaming_enabled;
		if (rng() & 1U) s.gpu_post_processing_enabled = b.gpu_post_processing_enabled;
		apply_constraints_and_safety(s);
		return s;
	}

	[[nodiscard]] double normalized_profile_distance(const PerformanceProfileSettings& a, const PerformanceProfileSettings& b) const noexcept {
		double d = 0.0;
		d += (a.use_gpu_compute != b.use_gpu_compute) ? 2.0 : 0.0;
		d += (a.precision_mode != b.precision_mode) ? 1.5 : 0.0;
		d += std::abs(a.resolution_scale - b.resolution_scale) * 2.0;
		d += std::abs(std::log2(static_cast<double>(std::max(a.max_ray_steps, 128U))) - std::log2(static_cast<double>(std::max(b.max_ray_steps, 128U)))) * 0.5;
		d += std::abs(a.far_field_step_scale - b.far_field_step_scale) * 0.15;
		d += (a.space_skipping_enabled != b.space_skipping_enabled) ? 0.5 : 0.0;
		d += (a.reconstruction_mode != b.reconstruction_mode) ? 0.5 : 0.0;
		d += (a.sky_cache_enabled != b.sky_cache_enabled) ? 0.4 : 0.0;
		d += (a.lod_enabled != b.lod_enabled) ? 0.4 : 0.0;
		return d;
	}

	void build_architectural_queue(const PerformanceProfileSettings& current) {
		pending_queue_.clear();
		visited_hashes_.clear();

		const double w_fps = weights_.fps + weights_.responsiveness * 0.5;
		const double w_qual = weights_.render_quality + weights_.calculation_accuracy;

		enqueue_unique("Baseline (Current)", "Architecture", current);

		const std::array<uint32_t, 3> precisions{0U, 1U, 2U};
		const char* prec_names[] = {"FP64", "DS", "FP32"};

		for (const uint32_t prec : precisions) {
			if (!is_pipeline_allowed_and_supported(true, prec, false)) continue;

			PerformanceProfileSettings gpu_bal = current;
			gpu_bal.use_gpu_compute = true;
			gpu_bal.precision_mode = prec;
			gpu_bal.interlace_rendering_enabled = false;
			gpu_bal.reconstruction_mode = 0U;
			gpu_bal.resolution_scale = 1.0;
			gpu_bal.max_ray_steps = 4096U;
			gpu_bal.far_field_step_scale = 3.5;
			gpu_bal.space_skipping_enabled = false;
			gpu_bal.gpu_band_pipeline_depth = 2U;
			gpu_bal.async_pbo_streaming_enabled = true;
			gpu_bal.gpu_post_processing_enabled = true;
			gpu_bal.spectral_lut_enabled = true;
			enqueue_unique(std::string("GPU ") + prec_names[prec] + " Balanced (1.0x)", "Architecture", gpu_bal);

			PerformanceProfileSettings gpu_fast = gpu_bal;
			gpu_fast.resolution_scale = 0.75;
			gpu_fast.max_ray_steps = 2048U;
			gpu_fast.space_skipping_enabled = true;
			gpu_fast.space_skip_radius_scale = 140.0;
			gpu_fast.far_field_step_scale = 6.0;
			gpu_fast.gpu_band_pipeline_depth = 3U;
			gpu_fast.body_lighting_detail = 1U;
			gpu_fast.body_noise_octaves = 3U;
			gpu_fast.sky_cache_enabled = hardware_.sky_cache_eligible;
			gpu_fast.sky_cache_resolution = 1U;
			enqueue_unique(std::string("GPU ") + prec_names[prec] + " Speed (0.75x)", "Architecture", gpu_fast);

			if (is_pipeline_allowed_and_supported(true, prec, true)) {
				PerformanceProfileSettings mgpu = gpu_bal;
				mgpu.multi_gpu_enabled = true;
				mgpu.multi_gpu_load_balance_smoothing = 0.80;
				enqueue_unique(std::string("Multi-GPU ") + prec_names[prec] + " (1.0x)", "Architecture", mgpu);
			}

			if (w_fps > w_qual * 0.85 || weights_.target_fps >= 90.0 || weights_.search_depth >= 2U) {
				PerformanceProfileSettings gpu_turbo = gpu_fast;
				gpu_turbo.resolution_scale = 0.50;
				gpu_turbo.max_ray_steps = 1536U;
				gpu_turbo.far_field_step_scale = 8.0;
				gpu_turbo.lod_enabled = true;
				gpu_turbo.lod_distance_scale = 600.0;
				gpu_turbo.lod_reduced_ray_steps = 512U;
				gpu_turbo.body_noise_octaves = 2U;
				gpu_turbo.body_shadows_enabled = false;
				enqueue_unique(std::string("GPU ") + prec_names[prec] + " Max FPS (0.50x)", "Architecture", gpu_turbo);
			}

			if (w_qual >= w_fps * 0.55 || weights_.search_depth >= 2U) {
				PerformanceProfileSettings gpu_hq = gpu_bal;
				gpu_hq.resolution_scale = 1.25;
				gpu_hq.max_ray_steps = 8192U;
				gpu_hq.far_field_step_scale = 1.5;
				gpu_hq.pixel_filter = Render::ViewportPixelFilterMode::Lanczos;
				gpu_hq.body_noise_octaves = 5U;
				gpu_hq.body_lighting_detail = 2U;
				gpu_hq.body_shadows_enabled = true;
				enqueue_unique(std::string("GPU ") + prec_names[prec] + " High Quality (1.25x)", "Architecture", gpu_hq);
			}
		}

		for (const uint32_t prec : precisions) {
			if (!is_pipeline_allowed_and_supported(false, prec, false)) continue;

			PerformanceProfileSettings cpu_simd = current;
			cpu_simd.use_gpu_compute = false;
			cpu_simd.multi_gpu_enabled = false;
			cpu_simd.precision_mode = prec;
			cpu_simd.simd_pipeline = true;
			cpu_simd.tiled_distribution = true;
			cpu_simd.persistent_thread_pool = true;
			cpu_simd.cpu_analytic_christoffel = true;
			cpu_simd.spectral_lut_enabled = true;
			cpu_simd.resolution_scale = 0.75;
			cpu_simd.max_ray_steps = 2048U;
			cpu_simd.space_skipping_enabled = true;
			cpu_simd.far_field_step_scale = 4.5;
			enqueue_unique(std::string("CPU ") + prec_names[prec] + " SIMD (0.75x)", "Architecture", cpu_simd);

			if (prec == 0U && (w_qual >= w_fps * 0.65 || weights_.search_depth >= 2U)) {
				PerformanceProfileSettings cpu_hq = cpu_simd;
				cpu_hq.resolution_scale = 1.0;
				cpu_hq.max_ray_steps = 4096U;
				cpu_hq.far_field_step_scale = 2.0;
				cpu_hq.space_skipping_enabled = false;
				enqueue_unique("CPU FP64 High Quality (1.0x)", "Architecture", cpu_hq);
			}
		}

		const uint32_t per_round_est = (weights_.search_depth == 0U) ? 8U : (weights_.search_depth == 1U ? 18U : (weights_.search_depth == 2U ? 30U : (weights_.search_depth == 3U ? 48U : 72U)));
		total_planned_steps_ = static_cast<uint32_t>(pending_queue_.size()) + per_round_est + 1U;
	}

	void build_refinement_queue(const CandidateEvaluation& best, uint32_t round) {
		pending_queue_.clear();
		static constexpr std::array<size_t, 5> kRefineCaps{8U, 18U, 30U, 48U, 72U};
		const size_t max_refine_candidates = kRefineCaps[std::min<size_t>(weights_.search_depth, 4U)];
		const PerformanceProfileSettings base = best.settings;
		const bool gpu_ok = base.use_gpu_compute && hardware_.vulkan_compute_available && hardware_.gpu_supports_current_scene;
		const char* stage_label = (round <= 1U) ? "Refinement R1" : ((round == 2U) ? "Refinement R2" : "Refinement Deep");

		if (weights_.algorithm == TunerOptimizationAlgorithm::SimulatedAnnealing) {
			const double temp = std::max(0.20, 1.0 - 0.25 * static_cast<double>(round - 1U));
			const uint32_t seed_base = static_cast<uint32_t>(evaluated_.size() * 7919U + round * 104729U);
			for (size_t i = 0; i < max_refine_candidates; ++i) {
				PerformanceProfileSettings cand = mutate_profile(base, temp, seed_base + static_cast<uint32_t>(i * 31U));
				enqueue_unique("SA Sample #" + std::to_string(i + 1U), "Simulated Annealing", cand);
			}
			total_planned_steps_ = static_cast<uint32_t>(evaluated_.size() + pending_queue_.size() + 1U);
			return;
		}

		if (weights_.algorithm == TunerOptimizationAlgorithm::EvolutionarySearch) {
			std::vector<const CandidateEvaluation*> pop;
			pop.reserve(evaluated_.size());
			for (const auto& ev : evaluated_) pop.push_back(&ev);
			std::sort(pop.begin(), pop.end(), [](const auto* a, const auto* b) { return a->composite_score > b->composite_score; });
			const size_t elite_count = std::min<size_t>(pop.size(), 4U);
			const uint32_t seed_base = static_cast<uint32_t>(evaluated_.size() * 3571U + round * 99991U);
			for (size_t i = 0; i < max_refine_candidates && elite_count > 0U; ++i) {
				const auto& p1 = pop[i % elite_count]->settings;
				const auto& p2 = pop[(i + 1U) % elite_count]->settings;
				PerformanceProfileSettings child = crossover_profiles(p1, p2, seed_base + static_cast<uint32_t>(i * 17U));
				child = mutate_profile(child, 0.45 / static_cast<double>(round), seed_base + static_cast<uint32_t>(i * 53U + 7U));
				enqueue_unique("GA Gen" + std::to_string(round) + " #" + std::to_string(i + 1U), "Evolutionary Search", child);
			}
			total_planned_steps_ = static_cast<uint32_t>(evaluated_.size() + pending_queue_.size() + 1U);
			return;
		}

		if (weights_.algorithm == TunerOptimizationAlgorithm::RandomSobolSearch && round == 1U) {
			for (size_t i = 0; i < max_refine_candidates; ++i) {
				PerformanceProfileSettings cand = sample_sobol_profile(static_cast<uint32_t>(evaluated_.size() + i), base);
				enqueue_unique("Sobol #" + std::to_string(i + 1U), "Sobol Search", cand);
			}
			total_planned_steps_ = static_cast<uint32_t>(evaluated_.size() + pending_queue_.size() + 1U);
			return;
		}

		if (weights_.algorithm == TunerOptimizationAlgorithm::BayesianSurrogate) {
			const size_t pool_size = max_refine_candidates * 8U;
			std::vector<std::pair<double, PerformanceProfileSettings>> scored_pool;
			scored_pool.reserve(pool_size);
			const uint32_t seed_base = static_cast<uint32_t>(evaluated_.size() * 4999U + round * 65537U);
			for (size_t i = 0; i < pool_size; ++i) {
				PerformanceProfileSettings cand = (i % 2U == 0U)
					? mutate_profile(base, 0.65 / static_cast<double>(round), seed_base + static_cast<uint32_t>(i * 19U))
					: sample_sobol_profile(static_cast<uint32_t>(evaluated_.size() + i), base);
				double w_sum = 0.0;
				double score_est = 0.0;
				double min_dist = 1e9;
				for (const auto& ev : evaluated_) {
					const double d = normalized_profile_distance(cand, ev.settings);
					min_dist = std::min(min_dist, d);
					const double w = 1.0 / (0.15 + d * d);
					w_sum += w;
					score_est += w * ev.composite_score;
				}
				const double mean_pred = (w_sum > 1e-9) ? (score_est / w_sum) : 50.0;
				const double ucb = mean_pred + 12.0 * std::min(min_dist, 2.0);
				scored_pool.emplace_back(ucb, cand);
			}
			std::sort(scored_pool.begin(), scored_pool.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
			for (size_t i = 0; i < scored_pool.size() && pending_queue_.size() < max_refine_candidates; ++i) {
				enqueue_unique("Surrogate UCB #" + std::to_string(i + 1U), "Bayesian Surrogate", scored_pool[i].second);
			}
			total_planned_steps_ = static_cast<uint32_t>(evaluated_.size() + pending_queue_.size() + 1U);
			return;
		}

		if (round >= 2U && weights_.joint_interaction_search && !sensitivities_.empty()) {
			std::vector<ParameterSensitivityEntry> top_axes = sensitivities_;
			std::sort(top_axes.begin(), top_axes.end(), [](const auto& a, const auto& b) {
				return a.score_gain > b.score_gain;
			});
			PerformanceProfileSettings combo = base;
			int applied_axes = 0;
			for (const auto& ax : top_axes) {
				if (ax.score_gain <= 0.0) break;
				for (const auto& ev : evaluated_) {
					if (ev.composite_score > best.composite_score - 1.0) {
						if (ax.parameter_name == "Space-Skipping") combo.space_skipping_enabled = ev.settings.space_skipping_enabled;
						else if (ax.parameter_name == "Spectral LUT") combo.spectral_lut_enabled = ev.settings.spectral_lut_enabled;
						else if (ax.parameter_name == "Sky Cache") combo.sky_cache_enabled = ev.settings.sky_cache_enabled;
						else if (ax.parameter_name == "Async PBO") combo.async_pbo_streaming_enabled = ev.settings.async_pbo_streaming_enabled;
						else if (ax.parameter_name == "GPU Post-Processing") combo.gpu_post_processing_enabled = ev.settings.gpu_post_processing_enabled;
						else if (ax.parameter_name == "3D Body BVH") combo.body_bvh_enabled = ev.settings.body_bvh_enabled;
						break;
					}
				}
				++applied_axes;
				if (applied_axes >= 2 && applied_axes <= 4) {
					enqueue_unique("Joint Top-" + std::to_string(applied_axes) + " Synergy", "Joint Synergy", combo);
				}
				if (applied_axes >= 4) break;
			}
		}

		const std::array<double, 4> res_candidates = (round >= 2U)
			? std::array<double, 4>{
				std::max(0.20, base.resolution_scale - 0.10),
				std::max(0.20, base.resolution_scale - 0.05),
				std::min(2.00, base.resolution_scale + 0.05),
				std::min(2.00, base.resolution_scale + 0.10)
			}
			: ((best.mean_fps < weights_.target_fps * 0.85)
				? std::array<double, 4>{std::max(0.20, base.resolution_scale - 0.25), std::max(0.20, base.resolution_scale - 0.10), std::min(2.0, base.resolution_scale + 0.10), 0.50}
				: std::array<double, 4>{std::max(0.20, base.resolution_scale - 0.15), std::min(2.0, base.resolution_scale + 0.15), std::min(2.0, base.resolution_scale + 0.30), 1.0});

		for (const double r : res_candidates) {
			PerformanceProfileSettings s = base;
			s.resolution_scale = std::clamp(std::round(r * 20.0) * 0.05, 0.20, 2.0);
			char lbl[64];
			std::snprintf(lbl, sizeof(lbl), "Scale %.2fx", s.resolution_scale);
			char val[24];
			std::snprintf(val, sizeof(val), "%.2fx", s.resolution_scale);
			enqueue_unique(lbl, stage_label, s, "Internal Render Scale", val);
		}

		if (best.ray_saturation_ratio > 0.02 || bottleneck_note_.find("saturation") != std::string::npos) {
			for (const uint32_t steps : {4096U, 8192U, 12288U, 16384U}) {
				if (steps > base.max_ray_steps) {
					PerformanceProfileSettings s = base;
					s.max_ray_steps = steps;
					enqueue_unique("Steps " + std::to_string(steps), stage_label, s, "Max Geodesic Steps", std::to_string(steps));
				}
			}
		} else {
			for (const uint32_t steps : {1024U, 1536U, 3072U, 6144U}) {
				PerformanceProfileSettings s = base;
				s.max_ray_steps = steps;
				enqueue_unique("Steps " + std::to_string(steps), stage_label, s, "Max Geodesic Steps", std::to_string(steps));
			}
		}

		{
			const std::array<uint32_t, 3> precs = {0U, 1U, 2U};
			for (const uint32_t prec : precs) {
				if (gpu_ok && prec == 0U && !hardware_.vulkan_fp64_supported) continue;
				PerformanceProfileSettings s = base;
				s.precision_mode = prec;
				const char* p_lbl = (prec == 0U) ? "FP64" : (prec == 1U ? "Double-Single" : "FP32");
				enqueue_unique(std::string("Precision ") + p_lbl, stage_label, s, "Arithmetic Precision", p_lbl);
			}
		}

		{
			PerformanceProfileSettings s_skip = base;
			s_skip.space_skipping_enabled = !base.space_skipping_enabled;
			enqueue_unique(s_skip.space_skipping_enabled ? "Space-Skip On" : "Space-Skip Off", stage_label, s_skip, "Space-Skipping", s_skip.space_skipping_enabled ? "Enabled" : "Disabled");
			if (base.space_skipping_enabled && weights_.search_depth >= 1U) {
				for (const double rad : {75.0, 140.0, 280.0}) {
					PerformanceProfileSettings s_rad = base;
					s_rad.space_skip_radius_scale = rad;
					enqueue_unique("Space-Skip " + std::to_string(static_cast<int>(rad)) + "M", stage_label, s_rad, "Space-Skip Radius", std::to_string(static_cast<int>(rad)) + "M");
				}
			}
		}

		for (const double ff : {1.0, 2.5, 5.0, 8.0, 12.0}) {
			PerformanceProfileSettings s = base;
			s.far_field_step_scale = ff;
			char lbl[48];
			std::snprintf(lbl, sizeof(lbl), "Far-Field %.1fx", ff);
			char val[24];
			std::snprintf(val, sizeof(val), "%.1fx", ff);
			enqueue_unique(lbl, stage_label, s, "Far-Field Multiplier", val);
		}

		for (const uint32_t rec : {0U, 1U, 2U}) {
			PerformanceProfileSettings s = base;
			s.reconstruction_mode = rec;
			s.interlace_rendering_enabled = false;
			const char* rec_lbl = (rec == 0U) ? "Off" : (rec == 1U ? "Checkerboard 2x" : "Temporal CB");
			enqueue_unique(std::string("Reconstruct ") + rec_lbl, stage_label, s, "Reconstruction Mode", rec_lbl);
		}
		if (base.reconstruction_mode != 0U && weights_.search_depth >= 2U) {
			for (const double thr : {0.10, 0.25, 0.50}) {
				PerformanceProfileSettings s = base;
				s.discontinuity_blend_threshold = thr;
				char lbl[48];
				std::snprintf(lbl, sizeof(lbl), "Reconst Thr %.2f", thr);
				enqueue_unique(lbl, stage_label, s, "Discontinuity Threshold", lbl);
			}
		}

		{
			PerformanceProfileSettings s_lut = base;
			s_lut.spectral_lut_enabled = !base.spectral_lut_enabled;
			enqueue_unique(s_lut.spectral_lut_enabled ? "Spectral LUT On" : "Spectral LUT Off", stage_label, s_lut, "Spectral LUT", s_lut.spectral_lut_enabled ? "Enabled" : "Disabled");
			if (base.spectral_lut_enabled && weights_.search_depth >= 2U) {
				for (const uint32_t lsz : {256U, 1024U, 2048U}) {
					PerformanceProfileSettings s = base;
					s.spectral_lut_size = lsz;
					enqueue_unique("Spectral LUT " + std::to_string(lsz), stage_label, s, "Spectral LUT Size", std::to_string(lsz));
				}
			}
		}

		if (hardware_.sky_cache_eligible) {
			PerformanceProfileSettings s_sc = base;
			s_sc.sky_cache_enabled = !base.sky_cache_enabled;
			enqueue_unique(s_sc.sky_cache_enabled ? "Sky Cache On" : "Sky Cache Off", stage_label, s_sc, "Sky Cache", s_sc.sky_cache_enabled ? "Enabled" : "Disabled");
			if (base.sky_cache_enabled && weights_.search_depth >= 1U) {
				static constexpr const char* kResNames[] = {"1K", "2K", "4K", "8K"};
				for (const uint32_t r_idx : {0U, 1U, 2U}) {
					PerformanceProfileSettings s = base;
					s.sky_cache_resolution = r_idx;
					enqueue_unique(std::string("Sky Cache ") + kResNames[r_idx], stage_label, s, "Sky Cache Res", kResNames[r_idx]);
				}
			}
		}

		if (gpu_ok) {
			for (const uint32_t depth : {1U, 2U, 3U}) {
				PerformanceProfileSettings s = base;
				s.gpu_band_pipeline_depth = depth;
				enqueue_unique("GPU Band Depth " + std::to_string(depth), stage_label, s, "GPU Band Depth", std::to_string(depth));
			}
			if (hardware_.multi_gpu_available) {
				PerformanceProfileSettings s_mg = base;
				s_mg.multi_gpu_enabled = !base.multi_gpu_enabled;
				enqueue_unique(s_mg.multi_gpu_enabled ? "Multi-GPU On" : "Multi-GPU Off", stage_label, s_mg, "Multi-GPU Split", s_mg.multi_gpu_enabled ? "Enabled" : "Disabled");
				if (base.multi_gpu_enabled && weights_.search_depth >= 2U) {
					for (const double sm : {0.65, 0.80, 0.90}) {
						PerformanceProfileSettings s = base;
						s.multi_gpu_load_balance_smoothing = sm;
						char lbl[48];
						std::snprintf(lbl, sizeof(lbl), "Multi-GPU Smooth %.2f", sm);
						enqueue_unique(lbl, stage_label, s, "Multi-GPU Smoothing", lbl);
					}
				}
			}
		}

		{
			PerformanceProfileSettings s_pbo = base;
			s_pbo.async_pbo_streaming_enabled = !base.async_pbo_streaming_enabled;
			enqueue_unique(s_pbo.async_pbo_streaming_enabled ? "Async PBO On" : "Async PBO Off", stage_label, s_pbo, "Async PBO", s_pbo.async_pbo_streaming_enabled ? "Enabled" : "Disabled");
			if (base.async_pbo_streaming_enabled && weights_.search_depth >= 2U) {
				PerformanceProfileSettings s_r3 = base;
				s_r3.async_pbo_ring_depth = (base.async_pbo_ring_depth == 2U) ? 3U : 2U;
				enqueue_unique("PBO Ring " + std::to_string(s_r3.async_pbo_ring_depth), stage_label, s_r3, "PBO Ring Depth", std::to_string(s_r3.async_pbo_ring_depth));
			}
		}

		{
			PerformanceProfileSettings s_gpp = base;
			s_gpp.gpu_post_processing_enabled = !base.gpu_post_processing_enabled;
			enqueue_unique(s_gpp.gpu_post_processing_enabled ? "GPU Grading On" : "CPU Grading On", stage_label, s_gpp, "GPU Post-Processing", s_gpp.gpu_post_processing_enabled ? "GPU" : "CPU");
		}

		for (const auto filter : {Render::ViewportPixelFilterMode::NearestNeighbor, Render::ViewportPixelFilterMode::Bilinear, Render::ViewportPixelFilterMode::Bicubic, Render::ViewportPixelFilterMode::Lanczos}) {
			PerformanceProfileSettings s = base;
			s.pixel_filter = filter;
			const size_t idx = std::min<size_t>(static_cast<size_t>(filter), Render::kViewportPixelFilterModeCount - 1);
			enqueue_unique(std::string("Filter ") + Render::kViewportPixelFilterModeNames[idx], stage_label, s, "Pixel Filter", Render::kViewportPixelFilterModeNames[idx]);
		}

		if (weights_.search_depth >= 1U) {
			{
				PerformanceProfileSettings s_lod = base;
				s_lod.lod_enabled = !base.lod_enabled;
				s_lod.lod_distance_scale = 800.0;
				s_lod.lod_reduced_ray_steps = 512U;
				enqueue_unique(s_lod.lod_enabled ? "LOD On" : "LOD Off", stage_label, s_lod, "Distance LOD", s_lod.lod_enabled ? "Enabled" : "Disabled");
			}

			if (!(hardware_.has_primary_black_hole && hardware_.primary_disk_enabled)) {
				PerformanceProfileSettings s_pre = base;
				s_pre.adaptive_tile_prepass_enabled = !base.adaptive_tile_prepass_enabled;
				enqueue_unique(s_pre.adaptive_tile_prepass_enabled ? "Tile Prepass On" : "Tile Prepass Off", stage_label, s_pre, "Adaptive Tile Prepass", s_pre.adaptive_tile_prepass_enabled ? "Enabled" : "Disabled");
			}

			if (!gpu_ok) {
				PerformanceProfileSettings s_il = base;
				s_il.interlace_rendering_enabled = !base.interlace_rendering_enabled;
				enqueue_unique(s_il.interlace_rendering_enabled ? "Interlace On" : "Interlace Off", stage_label, s_il, "Interlaced Ray Tracing", s_il.interlace_rendering_enabled ? "Enabled" : "Disabled");

				PerformanceProfileSettings s_ac = base;
				s_ac.cpu_analytic_christoffel = !base.cpu_analytic_christoffel;
				enqueue_unique(s_ac.cpu_analytic_christoffel ? "Analytic Christoffel On" : "Analytic Christoffel Off", stage_label, s_ac, "Analytic Christoffel", s_ac.cpu_analytic_christoffel ? "Enabled" : "Disabled");
			}

			if (hardware_.active_body_count > 0) {
				PerformanceProfileSettings s_bvh = base;
				s_bvh.body_bvh_enabled = !base.body_bvh_enabled;
				enqueue_unique(s_bvh.body_bvh_enabled ? "Body BVH On" : "Body BVH Off", stage_label, s_bvh, "3D Body BVH", s_bvh.body_bvh_enabled ? "Enabled" : "Disabled");

				for (const uint32_t detail : {0U, 1U, 2U}) {
					PerformanceProfileSettings s = base;
					s.body_lighting_detail = detail;
					s.body_noise_octaves = (detail == 0U) ? 2U : (detail == 1U ? 3U : 5U);
					s.body_shadows_enabled = (detail == 2U);
					enqueue_unique(detail == 0U ? "Bodies Minimal" : (detail == 1U ? "Bodies Reduced" : "Bodies Full"), stage_label, s, "Body Detail", detail == 0U ? "Minimal" : (detail == 1U ? "Reduced" : "Full"));
				}
			}
		}

		if (weights_.search_depth >= 2U) {
			for (const uint32_t ctrl : {0U, 1U, 2U}) {
				PerformanceProfileSettings s = base;
				s.step_controller_mode = ctrl;
				s.integration_rtol = (ctrl == 0U) ? 1.0e-6 : (ctrl == 1U ? 1.0e-8 : 1.0e-10);
				s.integration_atol = s.integration_rtol * 1.0e-4;
				enqueue_unique(ctrl == 0U ? "Solver Fast" : (ctrl == 1U ? "Solver PI-30" : "Solver PID-42"), stage_label, s, "Step Controller", ctrl == 0U ? "Standard" : (ctrl == 1U ? "PI-30" : "PID-42"));
			}

			{
				PerformanceProfileSettings s_dyn = base;
				s_dyn.dynamic_resolution_enabled = !base.dynamic_resolution_enabled;
				s_dyn.dynamic_resolution_target_fps = weights_.target_fps;
				enqueue_unique(s_dyn.dynamic_resolution_enabled ? "Dynamic Res On" : "Dynamic Res Off", stage_label, s_dyn, "Dynamic Resolution", s_dyn.dynamic_resolution_enabled ? "Enabled" : "Disabled");
			}

			{
				PerformanceProfileSettings s_diag = base;
				s_diag.async_ui_diagnostics = !base.async_ui_diagnostics;
				enqueue_unique(s_diag.async_ui_diagnostics ? "Async Diag On" : "Async Diag Off", stage_label, s_diag, "Async Diagnostics", s_diag.async_ui_diagnostics ? "Enabled" : "Disabled");
			}
		}

		if (weights_.search_depth >= 3U) {
			for (const double pg : {1.5, 4.0, 7.5}) {
				PerformanceProfileSettings s = base;
				s.pole_guard_precision_scale = pg;
				char lbl[48];
				std::snprintf(lbl, sizeof(lbl), "Pole Guard %.1f", pg);
				enqueue_unique(lbl, stage_label, s, "Pole Guard", lbl);
			}
			for (const auto m_filter : {Render::ViewportPixelFilterMode::MitchellNetravali, Render::ViewportPixelFilterMode::CatmullRom}) {
				PerformanceProfileSettings s = base;
				s.pixel_filter = m_filter;
				const size_t idx = std::min<size_t>(static_cast<size_t>(m_filter), Render::kViewportPixelFilterModeCount - 1);
				enqueue_unique(std::string("Filter ") + Render::kViewportPixelFilterModeNames[idx], stage_label, s, "Pixel Filter", Render::kViewportPixelFilterModeNames[idx]);
			}
		}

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
		if (s.reconstruction_mode == 1U) structural_quality -= 0.05;
		else if (s.reconstruction_mode == 2U) structural_quality -= 0.02;
		structural_quality += s.lod_enabled ? (0.04 * std::clamp(static_cast<double>(s.lod_reduced_ray_steps) / 2048.0, 0.0, 1.0)) : 0.10;
		structural_quality += (s.pixel_filter == Render::ViewportPixelFilterMode::NearestNeighbor) ? 0.0 : (s.pixel_filter == Render::ViewportPixelFilterMode::Bilinear ? 0.06 : 0.10);
		structural_quality += 0.12 * std::clamp(static_cast<double>(s.body_noise_octaves) / 6.0, 0.0, 1.0);
		structural_quality += (s.body_shadows_enabled ? 0.06 : 0.0) + (s.body_disk_occlusion_enabled ? 0.03 : 0.0) + (static_cast<double>(s.body_lighting_detail) * 0.015);
		if (s.sky_cache_enabled && s.sky_cache_resolution == 0U) structural_quality -= 0.02;
		structural_quality = std::clamp(structural_quality, 0.0, 1.0);

		if (ev.visual.valid && weights_.evaluate_gpu_visual_fidelity) {
			ev.score_render_quality = std::clamp(0.55 * ev.visual.gpu_fidelity + 0.45 * structural_quality, 0.0, 1.0);
		} else {
			ev.score_render_quality = structural_quality;
		}

		double acc = 0.0;
		acc += (s.precision_mode == 0U) ? 0.28 : ((s.precision_mode == 1U) ? 0.19 : 0.08);
		acc += 0.24 * std::clamp(1.0 - ev.ray_saturation_ratio * 6.0, 0.0, 1.0);
		acc += 0.16 * std::clamp(std::log2(static_cast<double>(std::max(s.max_ray_steps, 64U))) / 14.0, 0.0, 1.0);
		acc += 0.12 * std::clamp((-std::log10(std::clamp(s.integration_rtol, 1.0e-16, 1.0e-1)) - 1.0) / 11.0, 0.0, 1.0);
		acc += s.space_skipping_enabled ? 0.03 : 0.08;
		acc += 0.07 * std::clamp(1.0 - (s.far_field_step_scale - 1.0) / 9.0, 0.0, 1.0);
		acc += (s.step_controller_mode == 2U ? 0.05 : (s.step_controller_mode == 1U ? 0.035 : 0.01));
		if (s.cpu_analytic_christoffel && !s.use_gpu_compute) acc += 0.02;
		ev.score_accuracy = std::clamp(acc, 0.0, 1.0);

		double resp = 0.0;
		resp += s.camera_motion_live_refresh ? 0.30 : 0.05;
		resp += (s.motion_quality_mode != 0U) ? 0.25 : 0.10;
		resp += s.dynamic_resolution_enabled ? 0.15 : 0.05;
		resp += 0.30 * std::clamp(1.0 / (1.0 + ev.mean_frame_time_ms / 25.0), 0.0, 1.0);
		ev.score_responsiveness = std::clamp(resp, 0.0, 1.0);

		double eff = 0.0;
		eff += s.use_gpu_compute ? 0.20 : 0.08;
		eff += s.multi_gpu_enabled ? 0.05 : 0.0;
		eff += s.tiled_distribution ? 0.10 : 0.0;
		eff += s.persistent_thread_pool ? 0.10 : 0.0;
		eff += s.space_skipping_enabled ? 0.10 : 0.03;
		eff += (s.far_field_step_scale >= 3.0) ? 0.10 : 0.03;
		eff += s.force_texture_reallocation ? 0.0 : 0.07;
		eff += s.async_pbo_streaming_enabled ? 0.06 : 0.0;
		eff += (s.gpu_band_pipeline_depth >= 2U && s.use_gpu_compute) ? 0.04 : 0.0;
		eff += s.spectral_lut_enabled ? 0.06 : 0.0;
		eff += s.sky_cache_enabled ? 0.05 : 0.0;
		eff += s.body_bvh_enabled ? 0.04 : 0.0;
		eff += s.gpu_post_processing_enabled ? 0.03 : 0.0;
		eff += (s.adaptive_tile_prepass_enabled || s.lod_enabled) ? 0.04 : 0.0;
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
		const bool time_budget_exceeded = (weights_.max_duration_seconds > 0.0) && (elapsed_seconds_ >= weights_.max_duration_seconds);
		if (time_budget_exceeded && phase_ != AutoTunerPhase::VerifyingWinner && best_candidate_idx_ >= 0) {
			pending_queue_.clear();
			phase_ = AutoTunerPhase::VerifyingWinner;
			const CandidateEvaluation& winner = evaluated_[static_cast<size_t>(best_candidate_idx_)];
			active_candidate_ = PendingCandidate{"Verify Winner (" + winner.label + ")", "Verification", {}, {}, winner.settings};
			begin_candidate_measurement(std::max(weights_.samples_per_candidate * 2U, 8U));
			return;
		}

		if (pending_queue_.empty()) {
			if (phase_ == AutoTunerPhase::ExploringArchitecture && best_candidate_idx_ >= 0) {
				phase_ = AutoTunerPhase::RefiningParameters;
				refinement_round_ = 1U;
				round_start_best_score_ = evaluated_[static_cast<size_t>(best_candidate_idx_)].composite_score;
				build_refinement_queue(evaluated_[static_cast<size_t>(best_candidate_idx_)], refinement_round_);
				if (!pending_queue_.empty()) {
					start_next_pending_candidate();
					return;
				}
			}
			if (phase_ == AutoTunerPhase::RefiningParameters && best_candidate_idx_ >= 0) {
				const double current_best_score = evaluated_[static_cast<size_t>(best_candidate_idx_)].composite_score;
				const bool improved = (current_best_score - round_start_best_score_) >= weights_.convergence_threshold;
				if (refinement_round_ < weights_.refinement_passes && (improved || refinement_round_ == 1U)) {
					++refinement_round_;
					round_start_best_score_ = current_best_score;
					build_refinement_queue(evaluated_[static_cast<size_t>(best_candidate_idx_)], refinement_round_);
					if (!pending_queue_.empty()) {
						start_next_pending_candidate();
						return;
					}
				}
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

	void record_preset_in_history(const PerformanceProfileSettings& s, double score, double mean_fps, std::string name, std::string summary, std::string timestamp) {
		SavedTunerPreset entry;
		entry.name = std::move(name);
		entry.settings = s;
		entry.score = score;
		entry.mean_fps = mean_fps;
		entry.summary = summary.empty() ? s.describe_short() : std::move(summary);
		entry.timestamp = timestamp.empty() ? current_timestamp_string() : std::move(timestamp);
		entry.algorithm_name = tuner_algorithm_name(weights_.algorithm);
		entry.metric_name = hardware_.active_metric;
		saved_presets_.push_back(std::move(entry));
		active_preset_index_ = static_cast<int>(saved_presets_.size()) - 1;
		saved_preset_ = saved_presets_.back().settings;
		has_saved_preset_ = true;
		saved_preset_score_ = saved_presets_.back().score;
		saved_preset_summary_ = saved_presets_.back().summary;
		saved_preset_timestamp_ = saved_presets_.back().timestamp;
	}

	void finalize_search() {
		refresh_best_index();
		if (best_candidate_idx_ >= 0 && static_cast<size_t>(best_candidate_idx_) < evaluated_.size()) {
			const auto& winner = evaluated_[static_cast<size_t>(best_candidate_idx_)];
			const std::string preset_name = "Run #" + std::to_string(saved_presets_.size() + 1U) + " (" + winner.label + ")";
			record_preset_in_history(winner.settings, winner.composite_score, winner.mean_fps, preset_name, winner.settings.describe_short(), current_timestamp_string());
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
		saved_presets_.clear();
		active_preset_index_ = -1;
	}

	[[nodiscard]] const std::vector<SavedTunerPreset>& saved_presets() const noexcept { return saved_presets_; }
	[[nodiscard]] int active_preset_index() const noexcept { return active_preset_index_; }

	void set_saved_presets(std::vector<SavedTunerPreset> presets, int active_idx) {
		saved_presets_ = std::move(presets);
		if (saved_presets_.empty()) {
			active_preset_index_ = -1;
			has_saved_preset_ = false;
			return;
		}
		active_preset_index_ = std::clamp(active_idx, 0, static_cast<int>(saved_presets_.size()) - 1);
		select_saved_preset(static_cast<size_t>(active_preset_index_));
	}

	void select_saved_preset(size_t index) {
		if (index >= saved_presets_.size()) return;
		active_preset_index_ = static_cast<int>(index);
		const auto& p = saved_presets_[index];
		saved_preset_ = p.settings;
		has_saved_preset_ = true;
		saved_preset_score_ = p.score;
		saved_preset_summary_ = p.summary;
		saved_preset_timestamp_ = p.timestamp;
	}

	void rename_saved_preset(size_t index, std::string_view new_name) {
		if (index >= saved_presets_.size() || new_name.empty()) return;
		saved_presets_[index].name = std::string(new_name);
	}

	void delete_saved_preset(size_t index) {
		if (index >= saved_presets_.size()) return;
		saved_presets_.erase(saved_presets_.begin() + static_cast<ptrdiff_t>(index));
		if (saved_presets_.empty()) {
			clear_saved_preset();
			return;
		}
		const size_t next_idx = std::min(index, saved_presets_.size() - 1U);
		select_saved_preset(next_idx);
	}

	void mark_pipeline_failed(bool use_gpu, uint32_t precision_mode) noexcept {
		failed_pipeline_mask_ |= pipeline_bit(use_gpu, precision_mode);
	}

	[[nodiscard]] uint32_t current_sample_index() const noexcept { return static_cast<uint32_t>(sample_frame_times_.size()); }
	[[nodiscard]] uint32_t target_sample_count() const noexcept { return samples_target_; }
	[[nodiscard]] uint32_t warmup_remaining() const noexcept { return warmup_remaining_; }
	[[nodiscard]] uint32_t warmup_total() const noexcept { return weights_.warmup_frames; }
	[[nodiscard]] bool is_in_cooldown() const noexcept { return cooldown_remaining_s_ > 0.0; }
	[[nodiscard]] double estimated_remaining_seconds() const noexcept {
		const float frac = progress_fraction();
		if (frac <= 0.02f || elapsed_seconds_ <= 0.1) return 0.0;
		return elapsed_seconds_ * static_cast<double>(1.0f - frac) / static_cast<double>(frac);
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
	[[nodiscard]] const std::string& active_candidate_label() const noexcept { return active_candidate_.label; }
	[[nodiscard]] const std::string& active_candidate_axis() const noexcept { return active_candidate_.axis_name; }
	[[nodiscard]] uint32_t refinement_round() const noexcept { return refinement_round_; }
	[[nodiscard]] uint32_t total_planned_steps() const noexcept { return total_planned_steps_; }
	[[nodiscard]] size_t remaining_candidates_count() const noexcept { return pending_queue_.size(); }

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
		weights_.pipeline_mask.ensure_at_least_one(hardware_.vulkan_compute_available && hardware_.gpu_supports_current_scene, hardware_.vulkan_fp64_supported);
		failed_pipeline_mask_ = 0U;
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
		const std::string preset_name = "Promoted (" + c.label + ")";
		record_preset_in_history(c.settings, c.composite_score, c.mean_fps, preset_name, c.settings.describe_short(), current_timestamp_string());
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
