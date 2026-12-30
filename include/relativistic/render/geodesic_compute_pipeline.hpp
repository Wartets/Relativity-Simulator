#pragma once

#include "relativistic/core/engine_log.hpp"
#include "relativistic/core/thread_pool.hpp"
#include "relativistic/observer/direction_projection.hpp"
#include "relativistic/render/bodies/body_render_guard.hpp"
#include "relativistic/render/camera_motion_controller.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/skybox/skybox_cache.hpp"
#include "relativistic/render/render_diagnostics.hpp"
#include "relativistic/render/software_compute_engine.hpp"
#include "relativistic/render/vulkan/vulkan_compute_executor.hpp"
#include "relativistic/render/vulkan/vulkan_context.hpp"
#include <vector>
#include <span>
#include <memory>
#include <chrono>
#include <cmath>
#include <mutex>
#include <condition_variable>
#include <array>
#include <atomic>
#include <thread>
#include <algorithm>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "relativistic/distributed/cluster_telemetry.hpp"

#include "relativistic/render/embedded_shaders.hpp"
#include "relativistic/render/vulkan/shader_catalog_manager.hpp"

#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
#include "relativistic/distributed/cluster_orchestrator.hpp"
#include "relativistic/distributed/gpu_nbody_executor.hpp"
#endif

namespace Relativistic::Distributed {

class ClusterOrchestrator;
class GpuNBodyExecutor;

}

namespace Relativistic::Render {

class DistributedComputeExtension {
private:
	std::atomic<Distributed::ClusterOrchestrator*> cluster_{nullptr};

public:
	void bind_cluster(Distributed::ClusterOrchestrator& cluster) noexcept {
		cluster_.store(&cluster, std::memory_order_release);
	}

	void unbind_cluster() noexcept {
		cluster_.store(nullptr, std::memory_order_release);
	}

	[[nodiscard]] bool is_cluster_bound() const noexcept {
		return cluster_.load(std::memory_order_acquire) != nullptr;
	}

	[[nodiscard]] bool interactive_routing_enabled() const noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		const auto* cluster = cluster_.load(std::memory_order_acquire);
		return cluster != nullptr && cluster->interactive_routing_enabled();
#else
		return false;
#endif
	}

	void set_interactive_routing(bool enabled) noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		if (auto* cluster = cluster_.load(std::memory_order_acquire)) {
			cluster->set_interactive_routing(enabled);
		}
#else
		static_cast<void>(enabled);
#endif
	}

	[[nodiscard]] bool exact_metrics_routing_enabled() const noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		const auto* cluster = cluster_.load(std::memory_order_acquire);
		return cluster != nullptr && cluster->exact_metrics_routing_enabled();
#else
		return false;
#endif
	}

	void set_exact_metrics_routing(bool enabled) noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		if (auto* cluster = cluster_.load(std::memory_order_acquire)) {
			cluster->set_exact_metrics_routing(enabled);
		}
#else
		static_cast<void>(enabled);
#endif
	}

	[[nodiscard]] bool offline_routing_enabled() const noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		const auto* cluster = cluster_.load(std::memory_order_acquire);
		return cluster != nullptr && cluster->offline_routing_enabled();
#else
		return false;
#endif
	}

	void set_offline_routing(bool enabled) noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		if (auto* cluster = cluster_.load(std::memory_order_acquire)) {
			cluster->set_offline_routing(enabled);
		}
#else
		static_cast<void>(enabled);
#endif
	}

	[[nodiscard]] bool nbody_routing_enabled() const noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		const auto* cluster = cluster_.load(std::memory_order_acquire);
		return cluster != nullptr && cluster->nbody_routing_enabled();
#else
		return false;
#endif
	}

	void set_nbody_routing(bool enabled) noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		if (auto* cluster = cluster_.load(std::memory_order_acquire)) {
			cluster->set_nbody_routing(enabled);
		}
#else
		static_cast<void>(enabled);
#endif
	}

	[[nodiscard]] bool monte_carlo_routing_enabled() const noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		const auto* cluster = cluster_.load(std::memory_order_acquire);
		return cluster != nullptr && cluster->monte_carlo_routing_enabled();
#else
		return false;
#endif
	}

	void set_monte_carlo_routing(bool enabled) noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		if (auto* cluster = cluster_.load(std::memory_order_acquire)) {
			cluster->set_monte_carlo_routing(enabled);
		}
#else
		static_cast<void>(enabled);
#endif
	}

	[[nodiscard]] uint32_t workers_active() const {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		const auto* cluster = cluster_.load(std::memory_order_acquire);
		if (cluster != nullptr) {
			return cluster->workers_active();
		}
#endif
		return 0U;
	}

	[[nodiscard]] Distributed::ClusterFrameTelemetry last_frame_telemetry() const {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		const auto* cluster = cluster_.load(std::memory_order_acquire);
		if (cluster != nullptr) {
			return cluster->last_frame_telemetry();
		}
#endif
		return Distributed::ClusterFrameTelemetry{};
	}

	void detach_local_renderer() noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		if (auto* cluster = cluster_.load(std::memory_order_acquire)) {
			cluster->clear_local_tile_renderer();
			cluster->clear_local_nbody_evaluator();
		}
#endif
	}

	[[nodiscard]] bool is_cluster_active() const noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		const auto* cluster = cluster_.load(std::memory_order_acquire);
		return cluster != nullptr && cluster->is_cluster_operational();
#else
		return false;
#endif
	}

	bool dispatch_distributed(
		const GpuCameraPushConstants& constants,
		std::span<GpuPixelOutput> framebuffer,
		std::span<const GpuBodyData> bodies,
		const std::atomic<bool>* cancel_flag
	) {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		auto* cluster = cluster_.load(std::memory_order_acquire);
		if (cluster == nullptr) {
			return false;
		}
		return cluster->dispatch_distributed(constants, framebuffer, bodies, cancel_flag);
#else
		static_cast<void>(constants);
		static_cast<void>(framebuffer);
		static_cast<void>(bodies);
		static_cast<void>(cancel_flag);
		return false;
#endif
	}

	#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
	[[nodiscard]] bool evaluate_nbody_accelerations(
		std::span<const Distributed::NBodyBodyState> bodies,
		const Distributed::NBodyEvaluationOptions& options,
		std::span<Distributed::NBodyRowResult> output,
		const std::atomic<bool>* cancel_flag = nullptr
	) {
		auto* cluster = cluster_.load(std::memory_order_acquire);
		if (cluster != nullptr && cluster->workers_active() > 0U) {
			return cluster->evaluate_nbody_accelerations(bodies, options, output, cancel_flag);
		}
		return Distributed::evaluate_nbody_accelerations_local(bodies, options, output);
	}

	[[nodiscard]] bool run_geodesic_ensemble(
		const Distributed::GeodesicEnsembleSpec& spec,
		uint32_t samples_per_unit,
		Distributed::GeodesicEnsemblePartial& result,
		const std::atomic<bool>* cancel_flag = nullptr
	) {
		auto* cluster = cluster_.load(std::memory_order_acquire);
		if (cluster != nullptr && cluster->workers_active() > 0U) {
			return cluster->run_geodesic_ensemble(spec, samples_per_unit, result, cancel_flag);
		}
		return Distributed::run_geodesic_ensemble_local(spec, samples_per_unit, result);
	}

	[[nodiscard]] bool evaluate_stochastic_pce_quadrature(
		const Distributed::StochasticEvaluationSpec& spec,
		uint32_t points_per_unit,
		std::span<Distributed::StochasticQuadratureResult> results,
		const std::atomic<bool>* cancel_flag = nullptr
	) {
		auto* cluster = cluster_.load(std::memory_order_acquire);
		if (cluster != nullptr && cluster->workers_active() > 0U) {
			return cluster->evaluate_stochastic_pce_quadrature(spec, points_per_unit, results, cancel_flag);
		}
		return Distributed::run_stochastic_pce_quadrature_local(spec, points_per_unit, results);
	}
#else
	[[nodiscard]] bool evaluate_nbody_accelerations(
		std::span<const void*> bodies,
		const void* options,
		std::span<void*> output,
		const std::atomic<bool>* cancel_flag = nullptr
	) noexcept {
		static_cast<void>(bodies);
		static_cast<void>(options);
		static_cast<void>(output);
		static_cast<void>(cancel_flag);
		return false;
	}

	[[nodiscard]] bool run_geodesic_ensemble(
		const void* spec,
		uint32_t samples_per_unit,
		void* result,
		const std::atomic<bool>* cancel_flag = nullptr
	) noexcept {
		static_cast<void>(spec);
		static_cast<void>(samples_per_unit);
		static_cast<void>(result);
		static_cast<void>(cancel_flag);
		return false;
	}

	[[nodiscard]] bool evaluate_stochastic_pce_quadrature(
		const void* spec,
		uint32_t points_per_unit,
		std::span<void*> results,
		const std::atomic<bool>* cancel_flag = nullptr
	) noexcept {
		static_cast<void>(spec);
		static_cast<void>(points_per_unit);
		static_cast<void>(results);
		static_cast<void>(cancel_flag);
		return false;
	}
#endif

	bool dispatch_capture(
		const GpuCameraPushConstants& constants,
		std::span<GpuPixelOutput> pixels,
		uint32_t first_row,
		uint32_t row_count,
		std::span<const GpuBodyData> bodies,
		const std::atomic<bool>* cancel_flag
	) {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		auto* cluster = cluster_.load(std::memory_order_acquire);
		if (cluster == nullptr) {
			return false;
		}
		const Distributed::FrameWindow window{pixels, constants.screen_width, constants.screen_height, first_row, row_count};
		return cluster->dispatch_frame(constants, window, bodies, Distributed::DispatchProfile::Offline, cancel_flag);
#else
		static_cast<void>(constants);
		static_cast<void>(pixels);
		static_cast<void>(first_row);
		static_cast<void>(row_count);
		static_cast<void>(bodies);
		static_cast<void>(cancel_flag);
		return false;
#endif
	}
};

struct GeodesicPipelineConfig {
	uint32_t width{3840};
	uint32_t height{2160};
	PrecisionMode precision{PrecisionMode::NativeFloat64};
	ShaderOptimizationLevel opt_level{ShaderOptimizationLevel::MaxPerformance};
	MetricId metric{MetricId::Schwarzschild};
	double field_of_view_deg{60.0};
	uint32_t max_steps{2048};
	double initial_step{-0.05};
	bool headless{true};
	bool auto_start_if_warm{false};
	std::string preferred_archive_id{};
	Observer::ProjectionMode projection_mode{Observer::ProjectionMode::Pinhole};
};

struct PrecisionCompilationStatus {
	bool active{false};
	bool indeterminate{false};
	float progress{0.0f};
	double elapsed_seconds{0.0};
	double cpu_seconds{0.0};
	double estimated_total_seconds{0.0};
	bool is_warm_cache{false};
	ShaderOptimizationLevel opt_level{ShaderOptimizationLevel::MaxPerformance};
	std::string shader_name{};
	std::string stage{};
};

struct PipelineExecutionTelemetry {
	double execution_time_ms{0.0};
	double frame_rate_fps{0.0};
	uint64_t total_pixels_processed{0};
	uint64_t horizon_pixels_absorbed{0};
	uint64_t celestial_pixels_hit{0};
	uint64_t accretion_disk_pixels_hit{0};
	uint64_t saturated_ray_pixels{0};
	double average_iterations_used{0.0};
	uint32_t min_iterations_used{0};
	uint32_t max_iterations_used{0};
	bool used_gpu_path{false};
	bool paused_for_gpu_compile{false};
	bool bodies_patched_over_gpu_background{false};
	bool bodies_rendered_on_gpu{false};
	uint32_t bodies_sent_this_frame{0};
	uint32_t bodies_total_enabled_this_frame{0};
	double tile_prepass_skip_ms{0.0};
	double full_raytrace_tiles_ms{0.0};
	uint64_t tile_prepass_skip_tile_count{0};
	uint64_t full_raytrace_tile_count{0};
	double pixel_classification_ms{0.0};
	uint64_t body_tile_count{0};
	uint64_t body_tile_total_count{0};
	bool used_cluster_path{false};
	bool used_multi_gpu_path{false};
	double multi_gpu_primary_ratio{0.5};
	double multi_gpu_primary_ms{0.0};
	double multi_gpu_secondary_ms{0.0};
	Distributed::ClusterFrameTelemetry cluster{};
};

class GeodesicComputePipeline {
private:
	GeodesicPipelineConfig config_;
	VulkanContext context_;
	std::vector<GpuPixelOutput> front_buffer_;
	std::vector<GpuPixelOutput> back_buffer_;
	GpuCameraPushConstants front_constants_{};
	std::vector<GpuPixelOutput> history_buffer_;
	uint32_t history_width_{0};
	uint32_t history_height_{0};
	GpuCameraPushConstants history_constants_{};
	bool history_valid_{false};
	uint32_t checkerboard_phase_{0};
	std::atomic<uint32_t> reconstruction_mode_{0};
	std::atomic<double> discontinuity_blend_threshold_{0.25};
	PipelineExecutionTelemetry telemetry_{};

	mutable std::mutex mutex_;
	std::condition_variable cv_;
	std::atomic<bool> is_running_{true};
	std::atomic<bool> request_pending_{false};
	std::atomic<bool> new_frame_ready_{false};
	std::atomic<bool> is_rendering_{false};
	std::atomic<bool> cancel_render_{false};
	uint32_t rendered_width_{3840};
	uint32_t rendered_height_{2160};

	GpuCameraPushConstants pending_constants_{};
	std::vector<GpuBodyData> pending_bodies_{};
	std::vector<GpuBodyData> scratch_guarded_bodies_{};
	ComplexSceneGpuData pending_complex_scene_{};
	ComplexSceneGpuData cached_complex_scene_{};
	uint64_t pending_complex_version_{0};
	bool pending_complex_dirty_{false};
	std::chrono::steady_clock::time_point last_diag_publish_tp_{};
	std::chrono::steady_clock::time_point last_pixel_classify_tp_{};
	uint64_t cached_absorbed_{0};
	uint64_t cached_celestial_{0};
	uint64_t cached_disk_hits_{0};
	uint64_t cached_saturated_{0};
	double cached_average_iterations_{0.0};
	uint32_t cached_min_iterations_{0};
	uint32_t cached_max_iterations_{0};
	double cached_classification_ms_{0.0};
	mutable std::mutex cached_complex_mutex_{};
	std::unique_ptr<Core::ThreadPool, void(*)(Core::ThreadPool*)> thread_pool_{nullptr, [](Core::ThreadPool*) noexcept {}};
	std::unique_ptr<VulkanComputeExecutor> gpu_executor_{};
	std::unique_ptr<VulkanComputeExecutor> ds_gpu_executor_{};
	std::unique_ptr<VulkanComputeExecutor> fp32_gpu_executor_{};
	std::unique_ptr<VulkanComputeExecutor> tile_executor_{};
	std::unique_ptr<VulkanComputeExecutor> ds_tile_executor_{};
	std::unique_ptr<VulkanComputeExecutor> fp32_tile_executor_{};
	VulkanContext secondary_context_{};
	std::unique_ptr<VulkanComputeExecutor> secondary_gpu_executor_{};
	std::unique_ptr<VulkanComputeExecutor> secondary_ds_gpu_executor_{};
	std::unique_ptr<VulkanComputeExecutor> secondary_fp32_gpu_executor_{};
#if defined(RELATIVISTIC_DISTRIBUTE_UNUSED)
#endif
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
	std::unique_ptr<Distributed::GpuNBodyExecutor> nbody_executor_{};
#endif
	std::atomic<bool> use_gpu_compute_{false};
	std::atomic<bool> multi_gpu_enabled_{false};
	std::atomic<double> multi_gpu_smoothing_{0.80};
	std::atomic<double> primary_gpu_row_ratio_{0.5};
	std::atomic<double> last_primary_band_ms_{0.0};
	std::atomic<double> last_secondary_band_ms_{0.0};
	std::atomic<bool> last_frame_used_multi_gpu_{false};
	std::recursive_mutex gpu_mutex_;
	std::recursive_mutex secondary_gpu_mutex_;
	std::mutex compile_mutex_;
	std::condition_variable compile_cv_;
	enum class ShaderVariant : uint8_t {
		Core = 0,
		Extended = 1,
		Complex = 2
	};

	std::atomic<PrecisionMode> precision_mode_{PrecisionMode::NativeFloat64};
	std::atomic<ShaderOptimizationLevel> opt_level_{ShaderOptimizationLevel::MaxPerformance};
	std::array<std::atomic<ShaderVariant>, 3> active_variant_by_precision_{ShaderVariant::Core, ShaderVariant::Core, ShaderVariant::Core};
	std::array<std::atomic<ShaderVariant>, 3> target_variant_by_precision_{ShaderVariant::Core, ShaderVariant::Core, ShaderVariant::Core};
	mutable std::mutex catalog_mutex_{};
	ShaderCatalogManager catalog_{};
	std::string active_archive_id_{};
	std::filesystem::path pending_archive_spirv_{};
	std::atomic<uint32_t> pending_total_enabled_bodies_{0};
	std::atomic<uint64_t> last_guard_signature_{0};
	std::atomic<int> last_render_route_{-1};
	mutable std::mutex fallback_reason_mutex_{};
	std::string last_gpu_fallback_reason_{};
	std::string last_logged_route_reason_{};
	std::atomic<bool> cpu_only_mode_{false};

	void set_gpu_fallback_reason(std::string_view reason) noexcept {
		try {
			std::lock_guard<std::mutex> lock(fallback_reason_mutex_);
			last_gpu_fallback_reason_.assign(reason);
		} catch (...) {
		}
	}
	std::atomic<bool> cpu_fallback_during_compile_{true};
	std::atomic<uint32_t> compiling_precision_mask_{0};
	std::atomic<uint32_t> failed_precision_mask_{0};
	std::atomic<uint32_t> requested_compile_mask_{0};
	std::atomic<uint32_t> secondary_compiling_precision_mask_{0};
	std::atomic<uint32_t> secondary_failed_precision_mask_{0};
	std::atomic<uint32_t> secondary_requested_compile_mask_{0};
	std::atomic<bool> compile_indeterminate_{false};
	std::atomic<float> compile_progress_{0.0f};
	std::atomic<double> compile_elapsed_seconds_{0.0};
	std::atomic<double> compile_cpu_seconds_{0.0};
	std::atomic<double> compile_estimated_seconds_{0.0};
	std::atomic<bool> compile_is_warm_{false};
	mutable std::mutex compile_status_mutex_{};
	std::string compile_stage_{};
	std::string compile_shader_name_{};
	bool has_startup_selection_{false};
	Startup::StartupShaderSelection startup_selection_{};
	std::jthread worker_thread_;
	std::jthread prewarm_thread_;
	static constexpr size_t kMaxGpuBackgroundBodies = 512;
	DistributedComputeExtension cluster_extension_{};

	[[nodiscard]] static constexpr uint32_t precision_mask_bit(PrecisionMode mode) noexcept {
		return 1U << static_cast<uint32_t>(mode);
	}

	[[nodiscard]] RenderTelemetrySnapshot build_render_telemetry_snapshot(const GpuCameraPushConstants& job, const PipelineExecutionTelemetry* frame_tel) const noexcept {
		RenderTelemetrySnapshot snap{};
		const PrecisionMode active = resolve_precision_mode(job);
		snap.gpu_compute_enabled = use_gpu_compute_.load(std::memory_order_relaxed);
		snap.gpu_compute_available = gpu_compute_available();
		snap.startup_gpu_skipped = cpu_only_mode_.load(std::memory_order_acquire);
		snap.cpu_fallback_during_compile = cpu_fallback_during_compile_.load(std::memory_order_acquire);
		snap.compiling_active_precision = is_compiling_precision(active);
		snap.failed_active_precision = is_precision_failed(active);
		snap.cluster_active = cluster_extension_.is_cluster_active();
		snap.cluster_workers_active = cluster_extension_.workers_active();
		snap.reconstruction_mode = reconstruction_mode_.load(std::memory_order_relaxed);
		snap.discontinuity_blend_threshold = discontinuity_blend_threshold_.load(std::memory_order_relaxed);
		snap.gpu_fallback_reason = last_gpu_fallback_reason();
		if (frame_tel != nullptr) {
			snap.has_frame_stats = true;
			snap.total_pixels_processed = frame_tel->total_pixels_processed;
			snap.horizon_pixels_absorbed = frame_tel->horizon_pixels_absorbed;
			snap.celestial_pixels_hit = frame_tel->celestial_pixels_hit;
			snap.accretion_disk_pixels_hit = frame_tel->accretion_disk_pixels_hit;
			snap.saturated_ray_pixels = frame_tel->saturated_ray_pixels;
			snap.average_iterations_used = frame_tel->average_iterations_used;
			snap.min_iterations_used = frame_tel->min_iterations_used;
			snap.max_iterations_used = frame_tel->max_iterations_used;
			snap.used_gpu_path = frame_tel->used_gpu_path;
			snap.paused_for_gpu_compile = frame_tel->paused_for_gpu_compile;
			snap.bodies_patched_over_gpu_background = frame_tel->bodies_patched_over_gpu_background;
			snap.bodies_rendered_on_gpu = frame_tel->bodies_rendered_on_gpu;
			snap.bodies_sent_this_frame = frame_tel->bodies_sent_this_frame;
			snap.bodies_total_enabled_this_frame = frame_tel->bodies_total_enabled_this_frame;
			snap.tile_prepass_skip_ms = frame_tel->tile_prepass_skip_ms;
			snap.full_raytrace_tiles_ms = frame_tel->full_raytrace_tiles_ms;
			snap.tile_prepass_skip_tile_count = frame_tel->tile_prepass_skip_tile_count;
			snap.full_raytrace_tile_count = frame_tel->full_raytrace_tile_count;
			snap.pixel_classification_ms = frame_tel->pixel_classification_ms;
			snap.body_tile_count = frame_tel->body_tile_count;
			snap.body_tile_total_count = frame_tel->body_tile_total_count;
			snap.used_cluster_path = frame_tel->used_cluster_path;
		}
		return snap;
	}

	void sanitize_bodies_into(std::span<const GpuBodyData> source, std::vector<GpuBodyData>& out) {
		out.clear();
		if (source.empty()) {
			last_guard_signature_.store(0, std::memory_order_release);
			return;
		}
		out.reserve(source.size());
		BodyGuardReport report;
		for (const GpuBodyData& body : source) {
			++report.inspected;
			GpuBodyData copy = body;
			bool repaired = false;
			if (!BodyRenderGuard::sanitize(copy, &repaired)) {
				++report.discarded;
				continue;
			}
			if (repaired) {
				++report.repaired;
			}
			out.push_back(copy);
		}
		if (report.clean()) {
			last_guard_signature_.store(0, std::memory_order_release);
			return;
		}
		const uint64_t signature = (static_cast<uint64_t>(report.repaired) << 32U) ^ static_cast<uint64_t>(report.discarded) ^ 0x8000000000000000ULL;
		if (last_guard_signature_.exchange(signature, std::memory_order_acq_rel) != signature) {
			try {
				Core::log_warning("Body render guard: " + std::to_string(report.repaired) + " of " + std::to_string(report.inspected) + " bodies had invalid values repaired, " + std::to_string(report.discarded) + " were discarded.");
			} catch (...) {
			}
		}
	}

	[[nodiscard]] std::vector<GpuBodyData> guarded_bodies(std::span<const GpuBodyData> bodies) {
		std::vector<GpuBodyData> safe;
		sanitize_bodies_into(bodies, safe);
		return safe;
	}

	void note_render_route(int route, std::string_view reason = {}) noexcept {
		const int prev = last_render_route_.exchange(route, std::memory_order_acq_rel);
		try {
			bool reason_changed = false;
			if (route == 0 && !reason.empty()) {
				std::lock_guard<std::mutex> lock(fallback_reason_mutex_);
				if (last_logged_route_reason_ != reason) {
					last_logged_route_reason_.assign(reason);
					reason_changed = true;
				}
			}
			if (prev == route && !reason_changed) {
				return;
			}
			if (route == 3) {
				Core::log_info("Rendering paused while GPU compute shader compiles (CPU fallback disabled).");
			} else if (route == 2) {
				Core::log_info("Render path changed to the distributed cluster compute dispatch.");
			} else if (route == 1) {
				Core::log_info("Render path changed to the Vulkan compute dispatch.");
			} else if (!reason.empty()) {
				Core::log_info(std::string("Render path changed to the CPU software renderer (") + std::string(reason) + ").");
			} else {
				Core::log_info("Render path changed to the CPU software renderer.");
			}
		} catch (...) {
		}
	}

	[[nodiscard]] std::string describe_cpu_route_reason(const GpuCameraPushConstants& params, std::span<const GpuBodyData> bodies) const noexcept {
		if (cpu_only_mode_.load(std::memory_order_acquire)) {
			return "CPU-only mode was selected at startup";
		}
		if (!context_.has_compute_device()) {
			return "no Vulkan compute-capable device detected";
		}
		if (!use_gpu_compute_.load(std::memory_order_relaxed)) {
			const std::string recorded = last_gpu_fallback_reason();
			return recorded.empty() ? std::string("GPU compute offload is disabled in settings") : recorded;
		}
		if (params.interlace_mode != 0U) {
			return "interlaced rendering requires the CPU renderer";
		}
		if (bodies.size() > kMaxGpuBackgroundBodies) {
			return "body count exceeds the GPU limit of 512";
		}
		if (params.jet.enabled > 0.5f && params.jet.emission_model > 0.5f) {
			return "non-thermal/hybrid relativistic jet emission model requires CPU";
		}
		if (!gpu_path_supported(params, bodies, context_.supports_fp64(), false)) {
			return "active metric or subsidiary source configuration is not supported on GPU";
		}
		const PrecisionMode active = resolve_precision_mode(params);
		if (is_precision_failed(active)) {
			const std::string recorded = last_gpu_fallback_reason();
			return recorded.empty() ? std::string("GPU compute shader failed or device was lost for active precision") : recorded;
		}
		if (is_compiling_precision(active)) {
			return "GPU compute shader for active precision is compiling";
		}
		const std::string recorded = last_gpu_fallback_reason();
		return recorded.empty() ? std::string("GPU compute executor is not ready") : recorded;
	}

	[[nodiscard]] static bool is_metric_gpu_accelerable(const GpuCameraPushConstants& params) noexcept {
		switch (params.metric_type) {
			case 0U: case 1U: case 2U: case 3U: case 4U: case 5U: case 6U: case 7U: case 8U: case 9U:
			case 10U: case 11U: case 12U: case 13U: case 14U: case 15U: case 16U: case 17U:
				return true;
			default:
				return false;
		}
	}

	enum class ExecutionRoute : uint8_t {
		Software = 0,
		VulkanGpu = 1,
		DistributedCluster = 2,
		SkippedForGpuCompile = 3
	};

	struct FrameExecutionResult {
		ExecutionRoute route{ExecutionRoute::Software};
		PrecisionMode precision{PrecisionMode::NativeFloat64};
		bool completed{false};
	};

	[[nodiscard]] PrecisionMode resolve_precision_mode(const GpuCameraPushConstants& constants) const noexcept {
		if (constants.precision_mode == static_cast<uint32_t>(PrecisionMode::DoubleSingleEmulation)) {
			return PrecisionMode::DoubleSingleEmulation;
		}
		if (constants.precision_mode == static_cast<uint32_t>(PrecisionMode::NativeFloat32)) {
			return PrecisionMode::NativeFloat32;
		}
		return precision_mode_.load(std::memory_order_relaxed);
	}

	[[nodiscard]] static PrecisionMode effective_gpu_precision(PrecisionMode requested, bool supports_fp64) noexcept {
		if (requested == PrecisionMode::NativeFloat64 && !supports_fp64) {
			return PrecisionMode::DoubleSingleEmulation;
		}
		return requested;
	}

	[[nodiscard]] static ShaderVariant required_shader_variant(const GpuCameraPushConstants& params, const ComplexSceneGpuData* complex_scene) noexcept {
		if (complex_scene != nullptr && !complex_scene->empty()) {
			return ShaderVariant::Complex;
		}
		if (params.metric_type >= 7U) {
			return ShaderVariant::Extended;
		}
		return ShaderVariant::Core;
	}

	[[nodiscard]] static std::pair<std::string_view, std::span<const uint32_t>> resolve_variant_shader(PrecisionMode mode, ShaderVariant variant) noexcept {
		if (variant == ShaderVariant::Complex) {
			if (mode == PrecisionMode::NativeFloat64) return {"geodesic_complex_fp64.comp.spv", embedded_geodesic_complex_fp64()};
			if (mode == PrecisionMode::NativeFloat32) return {"geodesic_complex_fp32.comp.spv", embedded_geodesic_complex_fp32()};
			return {"geodesic_complex_ds.comp.spv", embedded_geodesic_complex_ds()};
		}
		if (variant == ShaderVariant::Extended) {
			if (mode == PrecisionMode::NativeFloat64) return {"geodesic_extended_fp64.comp.spv", embedded_geodesic_extended_fp64()};
			if (mode == PrecisionMode::NativeFloat32) return {"geodesic_extended_fp32.comp.spv", embedded_geodesic_extended_fp32()};
			return {"geodesic_extended_ds.comp.spv", embedded_geodesic_extended_ds()};
		}
		if (mode == PrecisionMode::NativeFloat64) return {"geodesic_core_fp64.comp.spv", embedded_geodesic_core_fp64()};
		if (mode == PrecisionMode::NativeFloat32) return {"geodesic_core_fp32.comp.spv", embedded_geodesic_core_fp32()};
		return {"geodesic_core_ds.comp.spv", embedded_geodesic_core_ds()};
	}

	[[nodiscard]] static std::vector<GpuBodyGpuLayout> build_gpu_body_layouts(std::span<const GpuBodyData> bodies) {
		std::vector<GpuBodyGpuLayout> layouts;
		layouts.reserve(bodies.size());
		for (const auto& body : bodies) {
			if (!std::isfinite(body.position[0]) || !std::isfinite(body.position[1]) || !std::isfinite(body.position[2]) || !std::isfinite(body.radius) || !std::isfinite(body.mass)) {
				continue;
			}
			layouts.push_back(GpuBodyGpuLayout::from(body));
		}
		return layouts;
	}

	void dispatch_software(
		const GpuCameraPushConstants& constants,
		std::vector<GpuPixelOutput>& output,
		std::span<const GpuBodyData> bodies,
		Core::ThreadPool* pool,
		const std::atomic<bool>* cancel,
		SoftwareComputeEngine::RenderStageStats* stats,
		const ComplexSceneGpuData* complex_scene = nullptr
	) const {
		const PrecisionMode mode = resolve_precision_mode(constants);
		if (mode == PrecisionMode::DoubleSingleEmulation) {
			SoftwareComputeEngine::dispatch_double_single(constants, output, bodies, pool, cancel, stats, complex_scene);
		} else if (mode == PrecisionMode::NativeFloat32) {
			SoftwareComputeEngine::dispatch_fp32(constants, output, bodies, pool, cancel, stats, complex_scene);
		} else {
			SoftwareComputeEngine::dispatch_fp64(constants, output, bodies, pool, cancel, stats, complex_scene);
		}
	}

	void await_earth_textures(std::span<const GpuBodyData> bodies) noexcept {
		const auto requirements = EarthTextureRequirements::gather(bodies);
		if (!requirements.any()) {
			return;
		}
		constexpr std::chrono::seconds timeout{30};
		try {
			auto& loader = Optics::EarthTextureLoader::instance();
			if (requirements.day) {
				static_cast<void>(loader.await(Optics::EarthMapKind::Day, requirements.quality, timeout));
			}
			if (requirements.night) {
				static_cast<void>(loader.await(Optics::EarthMapKind::Night, requirements.quality, timeout));
			}
			for (size_t i = 1; i < Optics::kBodyTextureIdCount; ++i) {
				if (requirements.textures[i]) {
					static_cast<void>(loader.await_texture(static_cast<Optics::BodyTextureId>(i), requirements.quality, timeout));
				}
			}
			if (use_gpu_compute_.load(std::memory_order_relaxed)) {
				{
					std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
					if (gpu_executor_ != nullptr && gpu_executor_->is_ready()) {
						static_cast<void>(gpu_executor_->await_earth_textures(requirements, std::chrono::milliseconds(50)));
					}
					if (ds_gpu_executor_ != nullptr && ds_gpu_executor_->is_ready()) {
						static_cast<void>(ds_gpu_executor_->await_earth_textures(requirements, std::chrono::milliseconds(50)));
					}
					if (fp32_gpu_executor_ != nullptr && fp32_gpu_executor_->is_ready()) {
						static_cast<void>(fp32_gpu_executor_->await_earth_textures(requirements, std::chrono::milliseconds(50)));
					}
				}
				if (multi_gpu_enabled_.load(std::memory_order_relaxed) && secondary_context_.has_compute_device()) {
					std::lock_guard<std::recursive_mutex> sec_lock(secondary_gpu_mutex_);
					if (secondary_gpu_executor_ != nullptr && secondary_gpu_executor_->is_ready()) {
						static_cast<void>(secondary_gpu_executor_->await_earth_textures(requirements, std::chrono::milliseconds(50)));
					}
					if (secondary_ds_gpu_executor_ != nullptr && secondary_ds_gpu_executor_->is_ready()) {
						static_cast<void>(secondary_ds_gpu_executor_->await_earth_textures(requirements, std::chrono::milliseconds(50)));
					}
					if (secondary_fp32_gpu_executor_ != nullptr && secondary_fp32_gpu_executor_->is_ready()) {
						static_cast<void>(secondary_fp32_gpu_executor_->await_earth_textures(requirements, std::chrono::milliseconds(50)));
					}
				}
			}
		} catch (...) {
			Core::log_error("Waiting for the celestial body textures failed; the capture continues with the fallback surface color.");
		}
	}

	[[nodiscard]] static bool has_unsupported_subsidiary_sources(const GpuCameraPushConstants& params, std::span<const GpuBodyData> bodies, bool supports_multi_source) noexcept {
		if (params.metric_type != 0U && params.metric_mass > 0.0) {
			return false;
		}
		if (supports_multi_source && params.metric_type <= 3U) {
			return false;
		}
		for (const auto& body : bodies) {
			if (body.preset_3d == 8U) {
				return true;
			}
		}
		return false;
	}

	bool ensure_executor_slot(
		std::unique_ptr<VulkanComputeExecutor>& slot,
		std::string_view file_name,
		std::span<const uint32_t> embedded,
		bool tile_dispatch,
		std::string_view failure_warning,
		bool report_startup_progress = true,
		std::string* out_error = nullptr
	) noexcept {
		if (!context_.has_compute_device()) {
			if (out_error != nullptr) {
				*out_error = "No Vulkan compute device available.";
			}
			return false;
		}
		if (slot != nullptr && slot->is_ready()) {
			return true;
		}
		try {
			auto candidate = std::make_unique<VulkanComputeExecutor>();
			VulkanComputeExecutor::ShaderSource source{};
			source.file_name = file_name;
			source.embedded = embedded;
			source.tile_dispatch = tile_dispatch;
			source.report_startup_progress = report_startup_progress;
			source.opt_level = opt_level_.load(std::memory_order_acquire);
			if (report_startup_progress && Startup::active_progress() != nullptr) {
				source.progress_callback = [](const VulkanPipelineCache::CompileProgress&) noexcept {};
			}
			{
				std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
				if (!tile_dispatch && !pending_archive_spirv_.empty() && !active_archive_id_.empty()) {
					if (const auto entry = catalog_.find_by_id(active_archive_id_); entry.has_value()) {
						const bool is_ds_target = (file_name.find("_ds") != std::string_view::npos);
						const bool is_fp32_target = (file_name.find("fp32") != std::string_view::npos);
						const bool is_fp64_target = (file_name.find("fp64") != std::string_view::npos);
						const bool matches_precision =
							(entry->precision == PrecisionMode::DoubleSingleEmulation && is_ds_target)
							|| (entry->precision == PrecisionMode::NativeFloat32 && is_fp32_target)
							|| (entry->precision == PrecisionMode::NativeFloat64 && is_fp64_target);
						if (matches_precision) {
							source.spirv_override_path = pending_archive_spirv_;
						}
					}
				}
			}
			if (candidate->initialize(context_, source)) {
				slot = std::move(candidate);
				return true;
			}
			const std::string detail = candidate->last_error_message();
			if (out_error != nullptr) {
				*out_error = detail.empty() ? ("Failed to initialize " + std::string(file_name)) : detail;
			}
			if (!failure_warning.empty()) {
				Core::log_warning(detail.empty() ? std::string(failure_warning) : (std::string(failure_warning) + " (" + detail + ")"));
			}
			return false;
		} catch (const std::exception& ex) {
			if (out_error != nullptr) {
				*out_error = ex.what();
			}
			Core::log_error(std::string("GPU compute pipeline initialization failed: ") + ex.what());
			slot.reset();
			return false;
		} catch (...) {
			if (out_error != nullptr) {
				*out_error = "Unknown GPU compute pipeline initialization error.";
			}
			slot.reset();
			return false;
		}
	}

	void request_precision_compile(PrecisionMode mode, ShaderVariant variant = ShaderVariant::Core) noexcept {
		if (!context_.has_compute_device()) {
			return;
		}
		if (mode == PrecisionMode::NativeFloat64 && !context_.supports_fp64()) {
			mode = PrecisionMode::DoubleSingleEmulation;
		}
		const size_t idx = std::min<size_t>(static_cast<size_t>(mode), 2U);
		ShaderVariant current_target = target_variant_by_precision_[idx].load(std::memory_order_acquire);
		while (static_cast<uint8_t>(variant) > static_cast<uint8_t>(current_target)
			&& !target_variant_by_precision_[idx].compare_exchange_weak(current_target, variant, std::memory_order_acq_rel)) {
		}
		const uint32_t bit = precision_mask_bit(mode);
		if ((failed_precision_mask_.load(std::memory_order_acquire) & bit) != 0U) {
			return;
		}
		if ((compiling_precision_mask_.load(std::memory_order_acquire) & bit) != 0U) {
			return;
		}
		requested_compile_mask_.fetch_or(bit, std::memory_order_release);
		compile_cv_.notify_one();
	}

	void prewarm_precision_executor(
		PrecisionMode mode,
		std::string_view file_name,
		std::span<const uint32_t> embedded
	) noexcept {
		if (!context_.has_compute_device()) {
			return;
		}
		const uint32_t bit = precision_mask_bit(mode);
		const size_t prec_idx = std::min<size_t>(static_cast<size_t>(mode), 2U);
		const ShaderVariant target_var = target_variant_by_precision_[prec_idx].load(std::memory_order_acquire);
		const bool upgrading_variant = static_cast<uint8_t>(target_var) > static_cast<uint8_t>(active_variant_by_precision_[prec_idx].load(std::memory_order_acquire));
		{
			std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
			const auto& target_slot = (mode == PrecisionMode::NativeFloat64)
				? gpu_executor_
				: ((mode == PrecisionMode::NativeFloat32) ? fp32_gpu_executor_ : ds_gpu_executor_);
			if (target_slot != nullptr && !upgrading_variant) {
				return;
			}
		}
		std::filesystem::path archive_override;
		{
			std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
			if (!pending_archive_spirv_.empty() && !active_archive_id_.empty()) {
				if (const auto entry = catalog_.find_by_id(active_archive_id_); entry.has_value() && entry->precision == mode) {
					archive_override = pending_archive_spirv_;
				}
			}
		}
		if (archive_override.empty()) {
			const auto resolved = resolve_variant_shader(mode, target_var);
			file_name = resolved.first;
			embedded = resolved.second;
		}
		const ShaderOptimizationLevel current_opt = opt_level_.load(std::memory_order_acquire);
		const std::filesystem::path expected_cache = VulkanPipelineCache::cache_file_path(file_name, current_opt);
		std::error_code cache_ec;
		const bool likely_warm = std::filesystem::exists(expected_cache, cache_ec);
		const auto timing_rec = VulkanPipelineCache::read_timing_file(file_name, current_opt);
		const double est_sec = likely_warm
			? ((timing_rec.warm_mean_seconds > 0.0) ? timing_rec.warm_mean_seconds : timing_rec.warm_seconds)
			: ((timing_rec.cold_mean_seconds > 0.0) ? timing_rec.cold_mean_seconds : timing_rec.cold_seconds);
		compile_indeterminate_.store(true, std::memory_order_release);
		compile_progress_.store(0.0f, std::memory_order_release);
		compile_elapsed_seconds_.store(0.0, std::memory_order_release);
		compile_cpu_seconds_.store(0.0, std::memory_order_release);
		compile_estimated_seconds_.store(est_sec, std::memory_order_release);
		compile_is_warm_.store(likely_warm, std::memory_order_release);
		{
			std::lock_guard<std::mutex> status_lock(compile_status_mutex_);
			compile_shader_name_.assign(file_name);
			compile_stage_ = "Initializing shader compilation";
		}
		compiling_precision_mask_.fetch_or(bit, std::memory_order_release);
		bool ok = false;
		try {
			auto candidate = std::make_unique<VulkanComputeExecutor>();
			VulkanComputeExecutor::ShaderSource source{};
			source.file_name = file_name;
			source.embedded = embedded;
			source.tile_dispatch = false;
			source.report_startup_progress = false;
			source.opt_level = opt_level_.load(std::memory_order_acquire);
			source.abort_flag = &is_running_;
			source.progress_callback = [this](const VulkanPipelineCache::CompileProgress& p) noexcept {
				compile_indeterminate_.store(p.indeterminate, std::memory_order_release);
				compile_progress_.store(p.fraction, std::memory_order_release);
				compile_elapsed_seconds_.store(p.elapsed_seconds, std::memory_order_release);
				compile_cpu_seconds_.store(p.cpu_seconds, std::memory_order_release);
				try {
					std::lock_guard<std::mutex> status_lock(compile_status_mutex_);
					compile_stage_.assign(p.stage);
				} catch (...) {
				}
			};
			if (candidate->initialize(context_, source, &gpu_mutex_)) {
				std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
				auto& target_slot = (mode == PrecisionMode::NativeFloat64)
					? gpu_executor_
					: ((mode == PrecisionMode::NativeFloat32) ? fp32_gpu_executor_ : ds_gpu_executor_);
				target_slot = std::move(candidate);
				active_variant_by_precision_[prec_idx].store(target_var, std::memory_order_release);
				ok = true;
			}
		} catch (...) {
			ok = false;
		}
		if (!ok) {
			failed_precision_mask_.fetch_or(bit, std::memory_order_release);
			set_gpu_fallback_reason(std::string("GPU shader compilation failed for ") + std::string(file_name));
		}
		compiling_precision_mask_.fetch_and(~bit, std::memory_order_release);
		refresh_shader_catalog();
		if (!config_.headless && is_running_.load(std::memory_order_acquire) && (ok || last_render_route_.load(std::memory_order_acquire) == static_cast<int>(ExecutionRoute::SkippedForGpuCompile))) {
			const PrecisionMode effective_active = effective_gpu_precision(precision_mode_.load(std::memory_order_acquire), context_.supports_fp64());
			if (effective_active == mode || last_render_route_.load(std::memory_order_acquire) == static_cast<int>(ExecutionRoute::SkippedForGpuCompile)) {
				{
					std::lock_guard<std::mutex> lock(mutex_);
					request_pending_.store(true, std::memory_order_release);
				}
				cv_.notify_one();
			}
		}
	}

	void ensure_secondary_executor_slot(
		std::unique_ptr<VulkanComputeExecutor>& slot,
		std::string_view file_name,
		std::span<const uint32_t> embedded
	) noexcept {
		if (slot != nullptr || !secondary_context_.has_compute_device()) {
			return;
		}
		try {
			auto candidate = std::make_unique<VulkanComputeExecutor>();
			VulkanComputeExecutor::ShaderSource source{};
			source.file_name = file_name;
			source.embedded = embedded;
			source.tile_dispatch = false;
			source.report_startup_progress = false;
			if (candidate->initialize(secondary_context_, source)) {
				slot = std::move(candidate);
			}
		} catch (...) {
			slot.reset();
		}
	}

	void request_secondary_precision_compile(PrecisionMode mode) noexcept {
		if (!secondary_context_.has_compute_device()) {
			return;
		}
		if (mode == PrecisionMode::NativeFloat64 && !secondary_context_.supports_fp64()) {
			return;
		}
		const uint32_t bit = precision_mask_bit(mode);
		if ((secondary_failed_precision_mask_.load(std::memory_order_acquire) & bit) != 0U) {
			return;
		}
		if ((secondary_compiling_precision_mask_.load(std::memory_order_acquire) & bit) != 0U) {
			return;
		}
		secondary_requested_compile_mask_.fetch_or(bit, std::memory_order_release);
		compile_cv_.notify_one();
	}

	void prewarm_secondary_precision_executor(
		PrecisionMode mode,
		std::string_view file_name,
		std::span<const uint32_t> embedded
	) noexcept {
		if (!secondary_context_.has_compute_device()) {
			return;
		}
		const uint32_t bit = precision_mask_bit(mode);
		{
			std::lock_guard<std::recursive_mutex> gpu_lock(secondary_gpu_mutex_);
			const auto& target_slot = (mode == PrecisionMode::NativeFloat64)
				? secondary_gpu_executor_
				: ((mode == PrecisionMode::NativeFloat32) ? secondary_fp32_gpu_executor_ : secondary_ds_gpu_executor_);
			if (target_slot != nullptr) {
				return;
			}
		}
		secondary_compiling_precision_mask_.fetch_or(bit, std::memory_order_release);
		bool ok = false;
		try {
			auto candidate = std::make_unique<VulkanComputeExecutor>();
			VulkanComputeExecutor::ShaderSource source{};
			source.file_name = file_name;
			source.embedded = embedded;
			source.tile_dispatch = false;
			source.report_startup_progress = false;
			source.opt_level = opt_level_.load(std::memory_order_acquire);
			source.abort_flag = &is_running_;
			if (candidate->initialize(secondary_context_, source, &secondary_gpu_mutex_)) {
				std::lock_guard<std::recursive_mutex> gpu_lock(secondary_gpu_mutex_);
				auto& target_slot = (mode == PrecisionMode::NativeFloat64)
					? secondary_gpu_executor_
					: ((mode == PrecisionMode::NativeFloat32) ? secondary_fp32_gpu_executor_ : secondary_ds_gpu_executor_);
				if (target_slot == nullptr) {
					target_slot = std::move(candidate);
				}
				ok = true;
			}
		} catch (...) {
			ok = false;
		}
		if (!ok) {
			secondary_failed_precision_mask_.fetch_or(bit, std::memory_order_release);
		}
		secondary_compiling_precision_mask_.fetch_and(~bit, std::memory_order_release);
	}

	void prewarm_gpu_executors(std::stop_token st) noexcept {
		Core::Diagnostics::set_thread_name("gpu-prewarm");
		while (!st.stop_requested() && is_running_.load(std::memory_order_acquire)) {
			uint32_t pending = 0U;
			uint32_t sec_pending = 0U;
			{
				std::unique_lock<std::mutex> lock(compile_mutex_);
				compile_cv_.wait(lock, [&]() {
					return st.stop_requested()
						|| !is_running_.load(std::memory_order_acquire)
						|| requested_compile_mask_.load(std::memory_order_acquire) != 0U
						|| secondary_requested_compile_mask_.load(std::memory_order_acquire) != 0U;
				});
				if (st.stop_requested() || !is_running_.load(std::memory_order_acquire)) {
					break;
				}
				pending = requested_compile_mask_.load(std::memory_order_acquire);
				sec_pending = secondary_requested_compile_mask_.load(std::memory_order_acquire);
			}
			const PrecisionMode active = precision_mode_.load(std::memory_order_acquire);
			const uint32_t fp64_bit = precision_mask_bit(PrecisionMode::NativeFloat64);
			const uint32_t fp32_bit = precision_mask_bit(PrecisionMode::NativeFloat32);
			const uint32_t ds_bit = precision_mask_bit(PrecisionMode::DoubleSingleEmulation);

			if (pending != 0U) {
				PrecisionMode next_mode = PrecisionMode::NativeFloat64;
				bool has_next = false;
				if (active == PrecisionMode::NativeFloat64 && (pending & fp64_bit) != 0U) {
					next_mode = PrecisionMode::NativeFloat64;
					has_next = true;
				} else if (active == PrecisionMode::DoubleSingleEmulation && (pending & ds_bit) != 0U) {
					next_mode = PrecisionMode::DoubleSingleEmulation;
					has_next = true;
				} else if (active == PrecisionMode::NativeFloat32 && (pending & fp32_bit) != 0U) {
					next_mode = PrecisionMode::NativeFloat32;
					has_next = true;
				} else if ((pending & fp64_bit) != 0U) {
					next_mode = PrecisionMode::NativeFloat64;
					has_next = true;
				} else if ((pending & fp32_bit) != 0U) {
					next_mode = PrecisionMode::NativeFloat32;
					has_next = true;
				} else if ((pending & ds_bit) != 0U) {
					next_mode = PrecisionMode::DoubleSingleEmulation;
					has_next = true;
				}
				if (has_next && next_mode == PrecisionMode::NativeFloat64) {
					requested_compile_mask_.fetch_and(~fp64_bit, std::memory_order_release);
					prewarm_precision_executor(PrecisionMode::NativeFloat64, "geodesic_tracer_fp64.comp.spv", embedded_geodesic_tracer_fp64());
				} else if (has_next && next_mode == PrecisionMode::NativeFloat32) {
					requested_compile_mask_.fetch_and(~fp32_bit, std::memory_order_release);
					prewarm_precision_executor(PrecisionMode::NativeFloat32, "geodesic_tracer_fp32.comp.spv", embedded_geodesic_tracer_fp32());
				} else if (has_next && next_mode == PrecisionMode::DoubleSingleEmulation) {
					requested_compile_mask_.fetch_and(~ds_bit, std::memory_order_release);
					prewarm_precision_executor(PrecisionMode::DoubleSingleEmulation, "geodesic_tracer_ds.comp.spv", embedded_geodesic_tracer_ds());
				}
			} else if (sec_pending != 0U) {
				PrecisionMode next_mode = PrecisionMode::DoubleSingleEmulation;
				bool has_next = false;
				if (active == PrecisionMode::NativeFloat64 && (sec_pending & fp64_bit) != 0U) {
					next_mode = PrecisionMode::NativeFloat64;
					has_next = true;
				} else if (active == PrecisionMode::DoubleSingleEmulation && (sec_pending & ds_bit) != 0U) {
					next_mode = PrecisionMode::DoubleSingleEmulation;
					has_next = true;
				} else if (active == PrecisionMode::NativeFloat32 && (sec_pending & fp32_bit) != 0U) {
					next_mode = PrecisionMode::NativeFloat32;
					has_next = true;
				} else if ((sec_pending & fp64_bit) != 0U) {
					next_mode = PrecisionMode::NativeFloat64;
					has_next = true;
				} else if ((sec_pending & ds_bit) != 0U) {
					next_mode = PrecisionMode::DoubleSingleEmulation;
					has_next = true;
				} else if ((sec_pending & fp32_bit) != 0U) {
					next_mode = PrecisionMode::NativeFloat32;
					has_next = true;
				}
				if (has_next && next_mode == PrecisionMode::NativeFloat64) {
					secondary_requested_compile_mask_.fetch_and(~fp64_bit, std::memory_order_release);
					prewarm_secondary_precision_executor(PrecisionMode::NativeFloat64, "geodesic_tracer_fp64.comp.spv", embedded_geodesic_tracer_fp64());
				} else if (has_next && next_mode == PrecisionMode::NativeFloat32) {
					secondary_requested_compile_mask_.fetch_and(~fp32_bit, std::memory_order_release);
					prewarm_secondary_precision_executor(PrecisionMode::NativeFloat32, "geodesic_tracer_fp32.comp.spv", embedded_geodesic_tracer_fp32());
				} else if (has_next && next_mode == PrecisionMode::DoubleSingleEmulation) {
					secondary_requested_compile_mask_.fetch_and(~ds_bit, std::memory_order_release);
					prewarm_secondary_precision_executor(PrecisionMode::DoubleSingleEmulation, "geodesic_tracer_ds.comp.spv", embedded_geodesic_tracer_ds());
				}
			}
		}
	}

	[[nodiscard]] VulkanComputeExecutor* select_gpu_executor(
		PrecisionMode requested_mode,
		bool tile_dispatch,
		PrecisionMode& out_dispatched_mode
	) noexcept {
		if (!context_.has_compute_device()) {
			return nullptr;
		}
		const PrecisionMode effective_mode = effective_gpu_precision(requested_mode, context_.supports_fp64());
		out_dispatched_mode = effective_mode;

		if (effective_mode == PrecisionMode::NativeFloat32) {
			if (tile_dispatch) {
				ensure_executor_slot(fp32_tile_executor_, "cluster_tile_tracer_fp32.comp.spv", embedded_cluster_tile_tracer_fp32(), true, "The FP32 GPU tile pipeline could not be initialized; local cluster tiles will run on the CPU.");
				return (fp32_tile_executor_ != nullptr && fp32_tile_executor_->is_ready()) ? fp32_tile_executor_.get() : nullptr;
			}
			if ((failed_precision_mask_.load(std::memory_order_acquire) & precision_mask_bit(PrecisionMode::NativeFloat32)) != 0U) {
				return nullptr;
			}
			if (fp32_gpu_executor_ == nullptr && config_.headless) {
				ensure_executor_slot(fp32_gpu_executor_, "geodesic_tracer_fp32.comp.spv", embedded_geodesic_tracer_fp32(), false, "FP32 GPU compute pipeline could not be initialized; FP32 frames will use CPU rendering.");
				if (fp32_gpu_executor_ != nullptr && fp32_gpu_executor_->is_ready()) {
					active_variant_by_precision_[static_cast<size_t>(PrecisionMode::NativeFloat32)].store(ShaderVariant::Complex, std::memory_order_release);
					target_variant_by_precision_[static_cast<size_t>(PrecisionMode::NativeFloat32)].store(ShaderVariant::Complex, std::memory_order_release);
				}
			}
			return (fp32_gpu_executor_ != nullptr && fp32_gpu_executor_->is_ready()) ? fp32_gpu_executor_.get() : nullptr;
		}

		if (effective_mode == PrecisionMode::DoubleSingleEmulation) {
			if (tile_dispatch) {
				ensure_executor_slot(ds_tile_executor_, "cluster_tile_tracer_ds.comp.spv", embedded_cluster_tile_tracer_ds(), true, "");
				if (ds_tile_executor_ != nullptr && ds_tile_executor_->is_ready()) {
					return ds_tile_executor_.get();
				}
				if (!context_.supports_fp64()) {
					out_dispatched_mode = PrecisionMode::NativeFloat32;
					ensure_executor_slot(fp32_tile_executor_, "cluster_tile_tracer_fp32.comp.spv", embedded_cluster_tile_tracer_fp32(), true, "The FP32 GPU tile pipeline could not be initialized; local cluster tiles will run on the CPU.");
					return (fp32_tile_executor_ != nullptr && fp32_tile_executor_->is_ready()) ? fp32_tile_executor_.get() : nullptr;
				}
				return nullptr;
			}
			if ((failed_precision_mask_.load(std::memory_order_acquire) & precision_mask_bit(PrecisionMode::DoubleSingleEmulation)) == 0U) {
				if (ds_gpu_executor_ == nullptr && (config_.headless || !context_.supports_fp64())) {
					ensure_executor_slot(ds_gpu_executor_, "geodesic_tracer_ds.comp.spv", embedded_geodesic_tracer_ds(), false, "Double-single GPU compute pipeline could not be initialized; double-single frames will use CPU emulation.");
					if (ds_gpu_executor_ != nullptr && ds_gpu_executor_->is_ready()) {
						active_variant_by_precision_[static_cast<size_t>(PrecisionMode::DoubleSingleEmulation)].store(ShaderVariant::Complex, std::memory_order_release);
						target_variant_by_precision_[static_cast<size_t>(PrecisionMode::DoubleSingleEmulation)].store(ShaderVariant::Complex, std::memory_order_release);
					}
				}
				if (ds_gpu_executor_ != nullptr && ds_gpu_executor_->is_ready()) {
					return ds_gpu_executor_.get();
				}
			}
			if (!context_.supports_fp64() && (failed_precision_mask_.load(std::memory_order_acquire) & precision_mask_bit(PrecisionMode::NativeFloat32)) == 0U) {
				out_dispatched_mode = PrecisionMode::NativeFloat32;
				if (fp32_gpu_executor_ == nullptr && config_.headless) {
					ensure_executor_slot(fp32_gpu_executor_, "geodesic_tracer_fp32.comp.spv", embedded_geodesic_tracer_fp32(), false, "FP32 GPU compute pipeline could not be initialized; FP32 frames will use CPU rendering.");
					if (fp32_gpu_executor_ != nullptr && fp32_gpu_executor_->is_ready()) {
						active_variant_by_precision_[static_cast<size_t>(PrecisionMode::NativeFloat32)].store(ShaderVariant::Complex, std::memory_order_release);
						target_variant_by_precision_[static_cast<size_t>(PrecisionMode::NativeFloat32)].store(ShaderVariant::Complex, std::memory_order_release);
					}
				}
				return (fp32_gpu_executor_ != nullptr && fp32_gpu_executor_->is_ready()) ? fp32_gpu_executor_.get() : nullptr;
			}
			return nullptr;
		}

		if (tile_dispatch) {
			ensure_executor_slot(tile_executor_, "cluster_tile_tracer_fp64.comp.spv", embedded_cluster_tile_tracer_fp64(), true, "The GPU tile pipeline could not be initialized; local cluster tiles will run on the CPU.");
			return (tile_executor_ != nullptr && tile_executor_->is_ready()) ? tile_executor_.get() : nullptr;
		}
		if ((failed_precision_mask_.load(std::memory_order_acquire) & precision_mask_bit(PrecisionMode::NativeFloat64)) != 0U) {
			return nullptr;
		}
		if (gpu_executor_ == nullptr && config_.headless) {
			ensure_executor_slot(gpu_executor_, "geodesic_tracer_fp64.comp.spv", embedded_geodesic_tracer_fp64(), false, "Vulkan compute device detected but pipeline initialization failed; falling back to CPU rendering.");
			if (gpu_executor_ != nullptr && gpu_executor_->is_ready()) {
				active_variant_by_precision_[static_cast<size_t>(PrecisionMode::NativeFloat64)].store(ShaderVariant::Complex, std::memory_order_release);
				target_variant_by_precision_[static_cast<size_t>(PrecisionMode::NativeFloat64)].store(ShaderVariant::Complex, std::memory_order_release);
			}
		}
		return (gpu_executor_ != nullptr && gpu_executor_->is_ready()) ? gpu_executor_.get() : nullptr;
	}

	[[nodiscard]] VulkanComputeExecutor* select_secondary_gpu_executor(PrecisionMode requested_mode) noexcept {
		if (!secondary_context_.has_compute_device()) {
			return nullptr;
		}
		const PrecisionMode effective_mode = effective_gpu_precision(requested_mode, secondary_context_.supports_fp64());
		if (effective_mode != requested_mode && requested_mode == PrecisionMode::NativeFloat64) {
			return nullptr;
		}
		const uint32_t bit = precision_mask_bit(effective_mode);
		if ((secondary_failed_precision_mask_.load(std::memory_order_acquire) & bit) != 0U) {
			return nullptr;
		}
		if (effective_mode == PrecisionMode::NativeFloat32) {
			if (secondary_fp32_gpu_executor_ == nullptr && config_.headless) {
				ensure_secondary_executor_slot(secondary_fp32_gpu_executor_, "geodesic_tracer_fp32.comp.spv", embedded_geodesic_tracer_fp32());
			}
			return (secondary_fp32_gpu_executor_ != nullptr && secondary_fp32_gpu_executor_->is_ready()) ? secondary_fp32_gpu_executor_.get() : nullptr;
		}
		if (effective_mode == PrecisionMode::DoubleSingleEmulation) {
			if (secondary_ds_gpu_executor_ == nullptr && config_.headless) {
				ensure_secondary_executor_slot(secondary_ds_gpu_executor_, "geodesic_tracer_ds.comp.spv", embedded_geodesic_tracer_ds());
			}
			return (secondary_ds_gpu_executor_ != nullptr && secondary_ds_gpu_executor_->is_ready()) ? secondary_ds_gpu_executor_.get() : nullptr;
		}
		if (secondary_gpu_executor_ == nullptr && config_.headless) {
			ensure_secondary_executor_slot(secondary_gpu_executor_, "geodesic_tracer_fp64.comp.spv", embedded_geodesic_tracer_fp64());
		}
		return (secondary_gpu_executor_ != nullptr && secondary_gpu_executor_->is_ready()) ? secondary_gpu_executor_.get() : nullptr;
	}

	[[nodiscard]] bool try_multi_gpu_dispatch(
		const GpuCameraPushConstants& params,
		std::vector<GpuPixelOutput>& output,
		std::span<const GpuBodyData> bodies,
		const std::atomic<bool>* cancel = nullptr,
		const ComplexSceneGpuData* complex_scene = nullptr
	) noexcept {
		if (!multi_gpu_enabled_.load(std::memory_order_relaxed) || cpu_only_mode_.load(std::memory_order_acquire)) {
			return false;
		}
		const PrecisionMode requested_mode = resolve_precision_mode(params);
		if (!multi_gpu_available(requested_mode)) {
			return false;
		}
		GpuCameraPushConstants gpu_params = params;
		gpu_params.precision_mode = static_cast<uint32_t>(requested_mode);
		if ((gpu_params.render_flags & RenderFlags::CHECKERBOARD_2X) != 0U) {
			gpu_params.interlace_phase = ((gpu_params.render_flags & RenderFlags::CHECKERBOARD_PHASE) != 0U) ? 1U : 0U;
		}
		if (!gpu_path_supported(gpu_params, bodies, context_.supports_fp64(), false)
			|| !gpu_path_supported(gpu_params, bodies, secondary_context_.supports_fp64(), false)) {
			return false;
		}

		const uint32_t mode_bit = precision_mask_bit(requested_mode);
		if ((failed_precision_mask_.load(std::memory_order_acquire) & mode_bit) != 0U
			|| (secondary_failed_precision_mask_.load(std::memory_order_acquire) & mode_bit) != 0U
			|| (compiling_precision_mask_.load(std::memory_order_acquire) & mode_bit) != 0U
			|| (secondary_compiling_precision_mask_.load(std::memory_order_acquire) & mode_bit) != 0U) {
			return false;
		}

		const uint32_t width = gpu_params.screen_width;
		const uint32_t height = gpu_params.screen_height;
		if (width == 0U || height == 0U) {
			return false;
		}
		const uint32_t window_first = std::min(gpu_params.dispatch_row_offset, height);
		const uint32_t window_rows = (gpu_params.dispatch_row_count == 0U)
			? (height - window_first)
			: std::min(gpu_params.dispatch_row_count, height - window_first);
		if (window_rows < 64U) {
			return false;
		}

		VulkanComputeExecutor* primary_executor = nullptr;
		VulkanComputeExecutor* secondary_executor = nullptr;
		PrecisionMode primary_dispatched_mode = requested_mode;
		const ShaderVariant needed_variant = required_shader_variant(gpu_params, complex_scene);
		const size_t eff_idx = std::min<size_t>(static_cast<size_t>(effective_gpu_precision(requested_mode, context_.supports_fp64())), 2U);
		{
			std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
			if (static_cast<uint8_t>(needed_variant) > static_cast<uint8_t>(active_variant_by_precision_[eff_idx].load(std::memory_order_acquire))) {
				if (!config_.headless) {
					request_precision_compile(effective_gpu_precision(requested_mode, context_.supports_fp64()), needed_variant);
				}
				return false;
			}
			primary_executor = select_gpu_executor(requested_mode, false, primary_dispatched_mode);
			if (primary_executor == nullptr && !config_.headless) {
				request_precision_compile(effective_gpu_precision(requested_mode, context_.supports_fp64()), needed_variant);
			}
		}
		{
			std::lock_guard<std::recursive_mutex> sec_lock(secondary_gpu_mutex_);
			secondary_executor = select_secondary_gpu_executor(requested_mode);
			if (secondary_executor == nullptr && !config_.headless) {
				request_secondary_precision_compile(requested_mode);
			}
		}
		if (primary_executor == nullptr || secondary_executor == nullptr || primary_dispatched_mode != requested_mode) {
			return false;
		}

		const double ratio = std::clamp(primary_gpu_row_ratio_.load(std::memory_order_relaxed), 0.10, 0.90);
		const uint32_t raw_primary = static_cast<uint32_t>(std::llround(static_cast<double>(window_rows) * ratio));
		const uint32_t primary_rows = std::clamp(((raw_primary + 8U) / 16U) * 16U, 16U, window_rows - 16U);
		const uint32_t secondary_rows = window_rows - primary_rows;

		GpuCameraPushConstants primary_params = gpu_params;
		primary_params.dispatch_row_offset = window_first;
		primary_params.dispatch_row_count = primary_rows;
		primary_params.render_flags |= RenderFlags::MULTI_GPU_SPLIT;

		GpuCameraPushConstants secondary_params = gpu_params;
		secondary_params.dispatch_row_offset = window_first + primary_rows;
		secondary_params.dispatch_row_count = secondary_rows;
		secondary_params.render_flags |= RenderFlags::MULTI_GPU_SPLIT;

		std::vector<GpuBodyGpuLayout> gpu_bodies_layout;
		BodyRaytracer::BodyBvh bvh;
		try {
			gpu_bodies_layout = build_gpu_body_layouts(bodies);
			if (gpu_params.body_bvh_enabled != 0U && bodies.size() >= gpu_params.body_bvh_min_bodies) {
				bvh = BodyRaytracer::build_bvh(bodies, complex_scene);
				primary_params.body_radial_min = static_cast<float>(bvh.radial_min);
				primary_params.body_radial_max = static_cast<float>(bvh.radial_max);
				primary_params.body_bvh_node_count = static_cast<uint32_t>(bvh.nodes.size());
				secondary_params.body_radial_min = primary_params.body_radial_min;
				secondary_params.body_radial_max = primary_params.body_radial_max;
				secondary_params.body_bvh_node_count = primary_params.body_bvh_node_count;
			} else {
				primary_params.body_bvh_node_count = 0U;
				secondary_params.body_bvh_node_count = 0U;
			}
		} catch (...) {
			return false;
		}

		thread_local std::vector<GpuPixelOutput> primary_band_buf;
		std::vector<GpuPixelOutput> secondary_band_buf;
		bool primary_ok = false;
		bool secondary_ok = false;
		double primary_ms = 0.0;
		double secondary_ms = 0.0;

		{
			std::jthread secondary_thread([&]() noexcept {
				const auto t0 = std::chrono::steady_clock::now();
				try {
					std::lock_guard<std::recursive_mutex> sec_lock(secondary_gpu_mutex_);
					secondary_ok = secondary_executor->dispatch_and_readback(secondary_params, secondary_band_buf, gpu_bodies_layout, cancel, bvh.nodes, complex_scene);
				} catch (...) {
					secondary_ok = false;
				}
				secondary_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
			});

			const auto t0 = std::chrono::steady_clock::now();
			try {
				std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
				primary_ok = primary_executor->dispatch_and_readback(primary_params, primary_band_buf, gpu_bodies_layout, cancel, bvh.nodes, complex_scene);
			} catch (...) {
				primary_ok = false;
			}
			primary_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		}

		if (!primary_executor->is_ready()) {
			failed_precision_mask_.fetch_or(precision_mask_bit(primary_dispatched_mode), std::memory_order_release);
			if (primary_executor->is_hard_device_lost()) {
				use_gpu_compute_.store(false, std::memory_order_relaxed);
			}
		}
		if (!secondary_executor->is_ready()) {
			secondary_failed_precision_mask_.fetch_or(mode_bit, std::memory_order_release);
		}

		if (!primary_ok || !secondary_ok || (cancel != nullptr && cancel->load(std::memory_order_relaxed))) {
			return false;
		}

		const size_t primary_px = static_cast<size_t>(width) * static_cast<size_t>(primary_rows);
		const size_t secondary_px = static_cast<size_t>(width) * static_cast<size_t>(secondary_rows);
		if (primary_band_buf.size() < primary_px || secondary_band_buf.size() < secondary_px) {
			return false;
		}
		try {
			if (output.size() != primary_px + secondary_px) {
				output.resize(primary_px + secondary_px);
			}
			std::copy_n(primary_band_buf.data(), primary_px, output.data());
			std::copy_n(secondary_band_buf.data(), secondary_px, output.data() + primary_px);
		} catch (...) {
			return false;
		}

		const double ms_per_row_1 = std::max(primary_ms, 0.01) / static_cast<double>(primary_rows);
		const double ms_per_row_2 = std::max(secondary_ms, 0.01) / static_cast<double>(secondary_rows);
		const double thr_1 = 1.0 / ms_per_row_1;
		const double thr_2 = 1.0 / ms_per_row_2;
		const double target_ratio = std::clamp(thr_1 / (thr_1 + thr_2), 0.10, 0.90);
		const double smoothing = std::clamp(multi_gpu_smoothing_.load(std::memory_order_relaxed), 0.0, 0.95);
		const double next_ratio = std::clamp(smoothing * ratio + (1.0 - smoothing) * target_ratio, 0.10, 0.90);
		primary_gpu_row_ratio_.store(next_ratio, std::memory_order_relaxed);
		last_primary_band_ms_.store(primary_ms, std::memory_order_relaxed);
		last_secondary_band_ms_.store(secondary_ms, std::memory_order_relaxed);
		last_frame_used_multi_gpu_.store(true, std::memory_order_relaxed);
		return true;
	}

	[[nodiscard]] bool try_gpu_dispatch(const GpuCameraPushConstants& params, std::vector<GpuPixelOutput>& output, std::span<const GpuBodyData> bodies, const std::atomic<bool>* cancel = nullptr, const ComplexSceneGpuData* complex_scene = nullptr) noexcept {
		if (cpu_only_mode_.load(std::memory_order_acquire)) {
			return false;
		}
		const PrecisionMode requested_mode = resolve_precision_mode(params);
		GpuCameraPushConstants gpu_params = params;
		gpu_params.precision_mode = static_cast<uint32_t>(requested_mode);
		if ((gpu_params.render_flags & RenderFlags::CHECKERBOARD_2X) != 0U) {
			gpu_params.interlace_phase = ((gpu_params.render_flags & RenderFlags::CHECKERBOARD_PHASE) != 0U) ? 1U : 0U;
		}
		if (!gpu_path_supported(gpu_params, bodies, context_.supports_fp64(), false)) {
			return false;
		}

		const PrecisionMode effective_mode = effective_gpu_precision(requested_mode, context_.supports_fp64());
		const uint32_t effective_bit = precision_mask_bit(effective_mode);
		if ((failed_precision_mask_.load(std::memory_order_acquire) & effective_bit) != 0U) {
			return false;
		}
		if ((compiling_precision_mask_.load(std::memory_order_acquire) & effective_bit) != 0U) {
			return false;
		}

		std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
		const ShaderVariant needed_variant = required_shader_variant(gpu_params, complex_scene);
		const size_t eff_idx = std::min<size_t>(static_cast<size_t>(effective_mode), 2U);
		bool has_archive_override = false;
		{
			std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
			if (!pending_archive_spirv_.empty() && !active_archive_id_.empty()) {
				if (const auto entry = catalog_.find_by_id(active_archive_id_); entry.has_value()) {
					has_archive_override = (entry->precision == effective_mode);
				}
			}
		}
		if (!has_archive_override && static_cast<uint8_t>(needed_variant) > static_cast<uint8_t>(active_variant_by_precision_[eff_idx].load(std::memory_order_acquire))) {
			if (!config_.headless) {
				request_precision_compile(effective_mode, needed_variant);
				return false;
			}
			const auto resolved = resolve_variant_shader(effective_mode, needed_variant);
			auto& target_slot = (effective_mode == PrecisionMode::NativeFloat64)
				? gpu_executor_
				: ((effective_mode == PrecisionMode::NativeFloat32) ? fp32_gpu_executor_ : ds_gpu_executor_);
			target_slot.reset();
			ensure_executor_slot(target_slot, resolved.first, resolved.second, false, "", false);
			if (target_slot == nullptr || !target_slot->is_ready()) {
				return false;
			}
			active_variant_by_precision_[eff_idx].store(needed_variant, std::memory_order_release);
			target_variant_by_precision_[eff_idx].store(needed_variant, std::memory_order_release);
		}
		PrecisionMode dispatched_mode = requested_mode;
		VulkanComputeExecutor* active_executor = select_gpu_executor(requested_mode, false, dispatched_mode);
		if (active_executor == nullptr) {
			if (!config_.headless) {
				request_precision_compile(effective_mode, needed_variant);
			}
			return false;
		}

		gpu_params.precision_mode = static_cast<uint32_t>(dispatched_mode);
		bool dispatched = false;
		try {
			thread_local std::vector<GpuBodyGpuLayout> gpu_bodies_layout;
			gpu_bodies_layout.clear();
			if (!bodies.empty()) {
				gpu_bodies_layout.reserve(bodies.size());
				for (const auto& body : bodies) {
					if (!std::isfinite(body.position[0]) || !std::isfinite(body.position[1]) || !std::isfinite(body.position[2]) || !std::isfinite(body.radius) || !std::isfinite(body.mass)) {
						continue;
					}
					gpu_bodies_layout.push_back(GpuBodyGpuLayout::from(body));
				}
			}
			BodyRaytracer::BodyBvh bvh;
			if (gpu_params.body_bvh_enabled != 0U && bodies.size() >= gpu_params.body_bvh_min_bodies) {
				bvh = BodyRaytracer::build_bvh(bodies, complex_scene);
				gpu_params.body_radial_min = static_cast<float>(bvh.radial_min);
				gpu_params.body_radial_max = static_cast<float>(bvh.radial_max);
				gpu_params.body_bvh_node_count = static_cast<uint32_t>(bvh.nodes.size());
			} else {
				gpu_params.body_bvh_node_count = 0U;
			}
			dispatched = active_executor->dispatch_and_readback(gpu_params, output, gpu_bodies_layout, cancel, bvh.nodes, complex_scene);
		} catch (const std::exception& ex) {
			Core::log_error(std::string("GPU dispatch threw an exception and was aborted: ") + ex.what());
		} catch (...) {
			Core::log_error("GPU dispatch threw an unknown exception and was aborted.");
		}
		if (!dispatched && !active_executor->is_ready()) {
			failed_precision_mask_.fetch_or(precision_mask_bit(dispatched_mode), std::memory_order_release);
			if (!active_executor->last_error_message().empty()) {
				set_gpu_fallback_reason(active_executor->last_error_message());
			} else {
				set_gpu_fallback_reason("GPU compute executor became not ready");
			}
			if (active_executor->is_hard_device_lost()) {
				Core::log_error("GPU compute dispatch timed out or the device was lost; falling back to the CPU renderer for subsequent frames.");
				use_gpu_compute_.store(false, std::memory_order_relaxed);
			}
		} else if (dispatched) {
			set_gpu_fallback_reason("");
		}
		return dispatched;
	}

	[[nodiscard]] bool try_gpu_tile_dispatch(
		const GpuCameraPushConstants& tile_params,
		std::span<const GpuBodyGpuLayout> layouts,
		std::vector<GpuPixelOutput>& output,
		const std::atomic<bool>* cancel = nullptr,
		std::span<const GpuBodyBvhNode> bvh_nodes = {},
		const ComplexSceneGpuData* complex_scene = nullptr
	) noexcept {
		try {
			std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
			if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) {
				return false;
			}
			const PrecisionMode requested_mode = resolve_precision_mode(tile_params);
			PrecisionMode dispatched_mode = requested_mode;
			VulkanComputeExecutor* executor = select_gpu_executor(requested_mode, true, dispatched_mode);
			if (executor == nullptr || !executor->is_ready()) {
				return false;
			}
			GpuCameraPushConstants gpu_params = tile_params;
			gpu_params.precision_mode = static_cast<uint32_t>(dispatched_mode);
			if (!executor->dispatch_tile_and_readback(gpu_params, output, layouts, bvh_nodes, complex_scene)) {
				if (!executor->is_ready()) {
					failed_precision_mask_.fetch_or(precision_mask_bit(dispatched_mode), std::memory_order_release);
					if (executor->is_hard_device_lost()) {
						use_gpu_compute_.store(false, std::memory_order_relaxed);
					}
				}
				return false;
			}
			return true;
		} catch (...) {
			return false;
		}
	}

	void reconstruct_checkerboard(
		const GpuCameraPushConstants& constants,
		std::vector<GpuPixelOutput>& output,
		Core::ThreadPool* pool
	) noexcept {
		const size_t width = constants.screen_width;
		const size_t height = constants.screen_height;
		if (width < 2 || height < 2 || output.size() < width * height) {
			return;
		}

		const size_t phase = (constants.render_flags & RenderFlags::CHECKERBOARD_PHASE) != 0U ? 1U : 0U;
		const bool use_temporal = ((constants.render_flags & RenderFlags::TEMPORAL_REPROJECTION) != 0U)
			&& history_valid_
			&& history_width_ == constants.screen_width
			&& history_height_ == constants.screen_height
			&& history_constants_.projection_mode == constants.projection_mode
			&& history_buffer_.size() == width * height;
		const float disc_threshold = static_cast<float>(std::clamp(discontinuity_blend_threshold_.load(std::memory_order_relaxed), 0.01, 2.0));

		const double aspect = static_cast<double>(width) / static_cast<double>(height);
		const auto proj_mode = static_cast<Observer::ProjectionMode>(constants.projection_mode);
		const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
		const bool preserve_allsky = is_allsky && ((constants.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
		const double fov_rad = constants.field_of_view_rad;
		const double prev_fov_rad = history_constants_.field_of_view_rad;

		const double fwd_x = constants.tetrad_e1[1], fwd_y = constants.tetrad_e1[2], fwd_z = constants.tetrad_e1[3];
		const double rgt_x = constants.tetrad_e2[1], rgt_y = constants.tetrad_e2[2], rgt_z = constants.tetrad_e2[3];
		const double up_x  = constants.tetrad_e3[1], up_y  = constants.tetrad_e3[2], up_z  = constants.tetrad_e3[3];

		const double prev_fwd_x = history_constants_.tetrad_e1[1], prev_fwd_y = history_constants_.tetrad_e1[2], prev_fwd_z = history_constants_.tetrad_e1[3];
		const double prev_rgt_x = history_constants_.tetrad_e2[1], prev_rgt_y = history_constants_.tetrad_e2[2], prev_rgt_z = history_constants_.tetrad_e2[3];
		const double prev_up_x  = history_constants_.tetrad_e3[1], prev_up_y  = history_constants_.tetrad_e3[2], prev_up_z  = history_constants_.tetrad_e3[3];

		const double r_curr = constants.observer_position[1];
		const double th_curr = constants.observer_position[2];
		const double ph_curr = constants.observer_position[3];
		const double r_prev = history_constants_.observer_position[1];
		const double th_prev = history_constants_.observer_position[2];
		const double ph_prev = history_constants_.observer_position[3];
		const double obs_dx = r_curr * std::sin(th_curr) * std::cos(ph_curr) - r_prev * std::sin(th_prev) * std::cos(ph_prev);
		const double obs_dy = r_curr * std::sin(th_curr) * std::sin(ph_curr) - r_prev * std::sin(th_prev) * std::sin(ph_prev);
		const double obs_dz = r_curr * std::cos(th_curr) - r_prev * std::cos(th_prev);
		const double parallax_scale = 1.0 / std::max(r_curr, 1.0);

		constexpr uint32_t kFlagMask = PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT | PixelFlags::ACCRETION_DISK_HIT | PixelFlags::BODY_SURFACE_HIT | PixelFlags::JET_EMISSION_HIT;
		const auto luma_of = [](const GpuPixelOutput& p) noexcept -> float {
			return 0.2126f * p.r + 0.7152f * p.g + 0.0722f * p.b;
		};

		auto process_rows = [&](size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				const size_t y_up = (y > 0) ? (y - 1) : 0;
				const size_t y_dn = (y + 1 < height) ? (y + 1) : (height - 1);
				const size_t start_x = (y + phase) & size_t{1} ? 0U : 1U;
				for (size_t x = start_x; x < width; x += 2) {
					const size_t x_lt = (x > 0) ? (x - 1) : 0;
					const size_t x_rt = (x + 1 < width) ? (x + 1) : (width - 1);

					const GpuPixelOutput& p_lt = output[y * width + x_lt];
					const GpuPixelOutput& p_rt = output[y * width + x_rt];
					const GpuPixelOutput& p_up = output[y_up * width + x];
					const GpuPixelOutput& p_dn = output[y_dn * width + x];

					const uint32_t f_lt = p_lt.status_flags & kFlagMask;
					const uint32_t f_rt = p_rt.status_flags & kFlagMask;
					const uint32_t f_up = p_up.status_flags & kFlagMask;
					const uint32_t f_dn = p_dn.status_flags & kFlagMask;
					const bool flag_discontinuity = (f_lt != f_rt) || (f_lt != f_up) || (f_lt != f_dn);

					const float l_lt = luma_of(p_lt);
					const float l_rt = luma_of(p_rt);
					const float l_up = luma_of(p_up);
					const float l_dn = luma_of(p_dn);
					const float max_l = std::max({l_lt, l_rt, l_up, l_dn});
					const float min_l = std::min({l_lt, l_rt, l_up, l_dn});
					const float luma_diff = max_l - min_l;

					const float grad_h = std::abs(l_lt - l_rt);
					const float grad_v = std::abs(l_up - l_dn);

					GpuPixelOutput spatial{};
					if (flag_discontinuity || luma_diff > disc_threshold) {
						if (grad_h < grad_v) {
							spatial.r = 0.5f * (p_lt.r + p_rt.r);
							spatial.g = 0.5f * (p_lt.g + p_rt.g);
							spatial.b = 0.5f * (p_lt.b + p_rt.b);
							spatial.redshift = 0.5f * (p_lt.redshift + p_rt.redshift);
							spatial.affine_parameter = 0.5f * (p_lt.affine_parameter + p_rt.affine_parameter);
							spatial.status_flags = p_lt.status_flags;
							spatial.iterations_used = (p_lt.iterations_used + p_rt.iterations_used) >> 1U;
						} else {
							spatial.r = 0.5f * (p_up.r + p_dn.r);
							spatial.g = 0.5f * (p_up.g + p_dn.g);
							spatial.b = 0.5f * (p_up.b + p_dn.b);
							spatial.redshift = 0.5f * (p_up.redshift + p_dn.redshift);
							spatial.affine_parameter = 0.5f * (p_up.affine_parameter + p_dn.affine_parameter);
							spatial.status_flags = p_up.status_flags;
							spatial.iterations_used = (p_up.iterations_used + p_dn.iterations_used) >> 1U;
						}
					} else {
						spatial.r = 0.25f * (p_lt.r + p_rt.r + p_up.r + p_dn.r);
						spatial.g = 0.25f * (p_lt.g + p_rt.g + p_up.g + p_dn.g);
						spatial.b = 0.25f * (p_lt.b + p_rt.b + p_up.b + p_dn.b);
						spatial.redshift = 0.25f * (p_lt.redshift + p_rt.redshift + p_up.redshift + p_dn.redshift);
						spatial.affine_parameter = 0.25f * (p_lt.affine_parameter + p_rt.affine_parameter + p_up.affine_parameter + p_dn.affine_parameter);
						spatial.status_flags = p_lt.status_flags;
						spatial.iterations_used = (p_lt.iterations_used + p_rt.iterations_used + p_up.iterations_used + p_dn.iterations_used) >> 2U;
					}
					spatial.a = 1.0f;

					if (use_temporal && !flag_discontinuity) {
						const double v_raw = 1.0 - (static_cast<double>(y) + 0.5) / static_cast<double>(height) * 2.0;
						const double v_norm = (preserve_allsky && aspect > 2.0) ? (v_raw * (2.0 / aspect)) : v_raw;
						const double u_base = (static_cast<double>(x) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
						const double u_norm = is_allsky
							? ((preserve_allsky && aspect < 2.0) ? (u_base * aspect * 0.5) : u_base)
							: (u_base * aspect);

						const auto n_local = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(proj_mode, u_norm, v_norm, fov_rad), constants.observer_boost);
						const double dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x + obs_dx * parallax_scale;
						const double dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y + obs_dy * parallax_scale;
						const double dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z + obs_dz * parallax_scale;

						const double prev_fwd = dir_x * prev_fwd_x + dir_y * prev_fwd_y + dir_z * prev_fwd_z;
						const double prev_rgt = dir_x * prev_rgt_x + dir_y * prev_rgt_y + dir_z * prev_rgt_z;
						const double prev_up  = dir_x * prev_up_x  + dir_y * prev_up_y  + dir_z * prev_up_z;

						if (const auto uv = Observer::direction_to_screen_uv(proj_mode, prev_fwd, prev_rgt, prev_up, prev_fov_rad)) {
							double u_screen = uv->first;
							double v_screen = uv->second;
							if (is_allsky) {
								if (preserve_allsky) {
									if (aspect < 2.0) u_screen /= std::max(aspect * 0.5, 1e-9);
									else if (aspect > 2.0) v_screen /= std::max(2.0 / aspect, 1e-9);
								}
							} else {
								u_screen /= std::max(aspect, 1e-9);
							}
							const double px = (u_screen * 0.5 + 0.5) * static_cast<double>(width) - 0.5;
							const double py = (1.0 - v_screen) * 0.5 * static_cast<double>(height) - 0.5;

							if (px >= 0.0 && px <= static_cast<double>(width - 1) && py >= 0.0 && py <= static_cast<double>(height - 1)) {
								const size_t x0 = static_cast<size_t>(px);
								const size_t y0 = static_cast<size_t>(py);
								const size_t x1 = std::min(x0 + 1, width - 1);
								const size_t y1 = std::min(y0 + 1, height - 1);
								const float fx = static_cast<float>(px - static_cast<double>(x0));
								const float fy = static_cast<float>(py - static_cast<double>(y0));

								const GpuPixelOutput& h00 = history_buffer_[y0 * width + x0];
								const GpuPixelOutput& h10 = history_buffer_[y0 * width + x1];
								const GpuPixelOutput& h01 = history_buffer_[y1 * width + x0];
								const GpuPixelOutput& h11 = history_buffer_[y1 * width + x1];

								if ((h00.status_flags & kFlagMask) == f_lt && (h10.status_flags & kFlagMask) == f_lt
									&& (h01.status_flags & kFlagMask) == f_lt && (h11.status_flags & kFlagMask) == f_lt) {
									const float w00 = (1.0f - fx) * (1.0f - fy);
									const float w10 = fx * (1.0f - fy);
									const float w01 = (1.0f - fx) * fy;
									const float w11 = fx * fy;

									float hr = h00.r * w00 + h10.r * w10 + h01.r * w01 + h11.r * w11;
									float hg = h00.g * w00 + h10.g * w10 + h01.g * w01 + h11.g * w11;
									float hb = h00.b * w00 + h10.b * w10 + h01.b * w01 + h11.b * w11;

									const float min_r = std::min({p_lt.r, p_rt.r, p_up.r, p_dn.r});
									const float max_r = std::max({p_lt.r, p_rt.r, p_up.r, p_dn.r});
									const float min_g = std::min({p_lt.g, p_rt.g, p_up.g, p_dn.g});
									const float max_g = std::max({p_lt.g, p_rt.g, p_up.g, p_dn.g});
									const float min_b = std::min({p_lt.b, p_rt.b, p_up.b, p_dn.b});
									const float max_b = std::max({p_lt.b, p_rt.b, p_up.b, p_dn.b});

									hr = std::clamp(hr, min_r, max_r);
									hg = std::clamp(hg, min_g, max_g);
									hb = std::clamp(hb, min_b, max_b);

									const float t_weight = (luma_diff > disc_threshold) ? 0.25f : 0.75f;
									spatial.r = hr * t_weight + spatial.r * (1.0f - t_weight);
									spatial.g = hg * t_weight + spatial.g * (1.0f - t_weight);
									spatial.b = hb * t_weight + spatial.b * (1.0f - t_weight);
								}
							}
						}
					}

					output[y * width + x] = spatial;
				}
			}
		};

		if (pool != nullptr) {
			pool->parallel_for(height, [&](size_t y_s, size_t y_e) noexcept {
				process_rows(y_s, y_e);
			});
		} else {
			process_rows(0, height);
		}
	}

	[[nodiscard]] FrameExecutionResult execute_frame(
		const GpuCameraPushConstants& base_constants,
		std::vector<GpuPixelOutput>& output,
		std::span<const GpuBodyData> bodies,
		bool offline_capture,
		uint32_t first_row,
		uint32_t row_count,
		Core::ThreadPool* pool,
		const std::atomic<bool>* cancel,
		SoftwareComputeEngine::RenderStageStats* stage_stats,
		const ComplexSceneGpuData* complex_scene = nullptr
	) {
		GpuCameraPushConstants effective_constants = base_constants;
		const PrecisionMode active_precision = resolve_precision_mode(effective_constants);
		precision_mode_.store(active_precision, std::memory_order_relaxed);
		effective_constants.precision_mode = static_cast<uint32_t>(active_precision);

		uint32_t mode = reconstruction_mode_.load(std::memory_order_relaxed);
		if (offline_capture || effective_constants.interlace_mode != 0U) {
			mode = 0U;
			effective_constants.render_flags &= ~(RenderFlags::CHECKERBOARD_2X | RenderFlags::TEMPORAL_REPROJECTION | RenderFlags::CHECKERBOARD_PHASE);
		} else if (mode > 0U) {
			effective_constants.render_flags |= RenderFlags::CHECKERBOARD_2X;
			if (mode == 2U) {
				effective_constants.render_flags |= RenderFlags::TEMPORAL_REPROJECTION;
			} else {
				effective_constants.render_flags &= ~RenderFlags::TEMPORAL_REPROJECTION;
			}
			if ((checkerboard_phase_ & 1U) != 0U) {
				effective_constants.render_flags |= RenderFlags::CHECKERBOARD_PHASE;
			} else {
				effective_constants.render_flags &= ~RenderFlags::CHECKERBOARD_PHASE;
			}
		} else if ((effective_constants.render_flags & RenderFlags::CHECKERBOARD_2X) != 0U) {
			mode = ((effective_constants.render_flags & RenderFlags::TEMPORAL_REPROJECTION) != 0U) ? 2U : 1U;
			if ((checkerboard_phase_ & 1U) != 0U) {
				effective_constants.render_flags |= RenderFlags::CHECKERBOARD_PHASE;
			} else {
				effective_constants.render_flags &= ~RenderFlags::CHECKERBOARD_PHASE;
			}
		}

		FrameExecutionResult result{ExecutionRoute::Software, active_precision, false};
		if (cluster_extension_.is_cluster_active() && cluster_extension_.workers_active() > 0U) {
			const bool cluster_ok = offline_capture
				? cluster_extension_.dispatch_capture(effective_constants, output, first_row, row_count, bodies, cancel)
				: cluster_extension_.dispatch_distributed(effective_constants, output, bodies, cancel);
			if (cluster_ok) {
				result.route = ExecutionRoute::DistributedCluster;
				result.completed = true;
			}
		}

		if (!result.completed && cancel != nullptr && cancel->load(std::memory_order_relaxed)) {
			return result;
		}

		const ComplexSceneGpuData* active_complex = (complex_scene != nullptr && !complex_scene->empty()) ? complex_scene : nullptr;
		last_frame_used_multi_gpu_.store(false, std::memory_order_relaxed);
		if (!result.completed && use_gpu_compute_.load(std::memory_order_relaxed)) {
			if (try_multi_gpu_dispatch(effective_constants, output, bodies, cancel, active_complex)) {
				if (output.size() == static_cast<size_t>(effective_constants.screen_width) * static_cast<size_t>(offline_capture ? row_count : effective_constants.screen_height)) {
					result.route = ExecutionRoute::VulkanGpu;
					result.completed = true;
				}
			} else if (try_gpu_dispatch(effective_constants, output, bodies, cancel, active_complex)) {
				if (output.size() == static_cast<size_t>(effective_constants.screen_width) * static_cast<size_t>(offline_capture ? row_count : effective_constants.screen_height)) {
					result.route = ExecutionRoute::VulkanGpu;
					result.completed = true;
				}
			} else if (!offline_capture
				&& !cpu_fallback_during_compile_.load(std::memory_order_acquire)
				&& gpu_path_supported(effective_constants, bodies, context_.supports_fp64(), false)
				&& is_compiling_precision(active_precision)
				&& !is_precision_failed(active_precision)) {
				std::fill(output.begin(), output.end(), GpuPixelOutput{});
				result.route = ExecutionRoute::SkippedForGpuCompile;
				result.completed = true;
				return result;
			}
		}

		if (!result.completed) {
			if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) {
				return result;
			}
			dispatch_software(effective_constants, output, bodies, pool, cancel, stage_stats, active_complex);
			result.route = ExecutionRoute::Software;
			result.completed = (cancel == nullptr) || !cancel->load(std::memory_order_relaxed);
		}

		if (result.completed && !offline_capture) {
			if (mode > 0U && effective_constants.interlace_mode == 0U) {
				reconstruct_checkerboard(effective_constants, output, pool);
				if (mode == 2U) {
					history_buffer_ = output;
					history_width_ = effective_constants.screen_width;
					history_height_ = effective_constants.screen_height;
					history_constants_ = effective_constants;
					history_valid_ = true;
				} else {
					history_valid_ = false;
				}
				checkerboard_phase_ ^= 1U;
			} else {
				history_valid_ = false;
			}
		}
		return result;
	}

	void worker_loop(std::stop_token st) noexcept {
		Core::Diagnostics::set_thread_name("render-worker");
		std::vector<GpuBodyData> current_bodies;
		ComplexSceneGpuData current_complex_scene;
		int prev_published_route = -1;
		while (!st.stop_requested() && is_running_.load(std::memory_order_relaxed)) {
			GpuCameraPushConstants current_job;
			PrecisionMode current_precision = PrecisionMode::NativeFloat64;
			{
				std::unique_lock<std::mutex> lock(mutex_);
				cv_.wait(lock, [&]() {
					return st.stop_requested() || !is_running_.load(std::memory_order_relaxed) || request_pending_.load(std::memory_order_relaxed);
				});

				if (st.stop_requested() || !is_running_.load(std::memory_order_relaxed)) {
					break;
				}

				current_job = pending_constants_;
				current_bodies.swap(pending_bodies_);
				if (pending_complex_dirty_) {
					current_complex_scene = pending_complex_scene_;
					pending_complex_dirty_ = false;
				}
				request_pending_.store(false, std::memory_order_relaxed);
				is_rendering_.store(true, std::memory_order_relaxed);
			}
			current_precision = resolve_precision_mode(current_job);
			current_job.precision_mode = static_cast<uint32_t>(current_precision);

			const size_t req_pixels = static_cast<size_t>(current_job.screen_width) * static_cast<size_t>(current_job.screen_height);
			bool frame_allocation_ok = true;
			try {
				if (current_job.interlace_mode != 0U) {
					if (back_buffer_.size() != req_pixels) {
						back_buffer_.assign(req_pixels, GpuPixelOutput{});
					}
				} else if (back_buffer_.size() != req_pixels) {
					back_buffer_.resize(req_pixels);
				}
			} catch (const std::exception& ex) {
				Core::log_error(std::string("Render frame buffer allocation failed, skipping frame: ") + ex.what());
				frame_allocation_ok = false;
			} catch (...) {
				Core::log_error("Render frame buffer allocation failed with an unknown error, skipping frame.");
				frame_allocation_ok = false;
			}

			if (!frame_allocation_ok) {
				is_rendering_.store(false, std::memory_order_relaxed);
				continue;
			}

			cancel_render_.store(false, std::memory_order_relaxed);
			const auto t_start = std::chrono::steady_clock::now();

			bool bodies_patched_on_top = false;
			SoftwareComputeEngine::RenderStageStats stage_stats{};
			const bool gpu_background_eligible = use_gpu_compute_.load(std::memory_order_relaxed) && gpu_path_supported(current_job, current_bodies, false);
			bool dispatch_failed = false;
			FrameExecutionResult exec_result{};
			Core::Diagnostics::set_activity("render worker: dispatching frame");
			if (last_diag_publish_tp_ == std::chrono::steady_clock::time_point{}
				|| std::chrono::duration<double, std::milli>(t_start - last_diag_publish_tp_).count() >= 250.0) {
				const RenderTelemetrySnapshot in_flight_snap = build_render_telemetry_snapshot(current_job, nullptr);
				RenderDiagnostics::publish(current_job, current_bodies, gpu_background_eligible ? "vulkan compute preferred" : "cpu software", DispatchState::InFlight, 0.0, &in_flight_snap);
			}
			try {
				exec_result = execute_frame(current_job, back_buffer_, current_bodies, false, 0U, 0U, thread_pool_.get(), &cancel_render_, &stage_stats, current_complex_scene.empty() ? nullptr : &current_complex_scene);
			} catch (const std::exception& ex) {
				Core::log_error(std::string("Render dispatch threw an exception, frame skipped: ") + ex.what());
				dispatch_failed = true;
			} catch (...) {
				Core::log_error("Render dispatch threw an unknown exception, frame skipped.");
				dispatch_failed = true;
			}

			if (dispatch_failed) {
				const RenderTelemetrySnapshot failed_snap = build_render_telemetry_snapshot(current_job, nullptr);
				RenderDiagnostics::publish(current_job, current_bodies, "dispatch threw an exception", DispatchState::Failed, 0.0, &failed_snap);
				last_diag_publish_tp_ = std::chrono::steady_clock::now();
				is_rendering_.store(false, std::memory_order_relaxed);
				continue;
			}
			const auto t_end = std::chrono::steady_clock::now();
			if (!exec_result.completed) {
				is_rendering_.store(false, std::memory_order_relaxed);
				continue;
			}
			const bool rendered_on_gpu = (exec_result.route == ExecutionRoute::VulkanGpu);
			const bool rendered_on_cluster_path = (exec_result.route == ExecutionRoute::DistributedCluster);
			const bool paused_for_compile = (exec_result.route == ExecutionRoute::SkippedForGpuCompile);
			const double duration_ms = std::chrono::duration<double, std::milli>(t_end - t_start).count();
			const std::string route_reason = (exec_result.route == ExecutionRoute::Software) ? describe_cpu_route_reason(current_job, current_bodies) : std::string{};
			if (!route_reason.empty() && last_gpu_fallback_reason().empty()) {
				set_gpu_fallback_reason(route_reason);
			}
			note_render_route(static_cast<int>(exec_result.route), route_reason);
			const char* route_label = paused_for_compile
				? "paused (compiling gpu shader)"
				: (rendered_on_cluster_path
					? "distributed cluster"
					: (rendered_on_gpu
						? "vulkan compute"
						: (exec_result.precision == PrecisionMode::NativeFloat64
							? "cpu fp64"
							: (exec_result.precision == PrecisionMode::NativeFloat32 ? "cpu fp32" : "cpu double-single"))));
			Core::Diagnostics::set_activity("render worker: finishing frame");

			const bool should_classify = (req_pixels <= 262144U)
				|| (last_pixel_classify_tp_ == std::chrono::steady_clock::time_point{})
				|| (std::chrono::duration<double, std::milli>(t_end - last_pixel_classify_tp_).count() >= 100.0);

			if (should_classify) {
				const auto classify_t0 = std::chrono::steady_clock::now();
				uint64_t absorbed = 0;
				uint64_t celestial = 0;
				uint64_t disk_hits = 0;
				uint64_t saturated = 0;
				double iteration_sum = 0.0;
				uint32_t iter_min = std::numeric_limits<uint32_t>::max();
				uint32_t iter_max = 0;
				for (const auto& px : back_buffer_) {
					if ((px.status_flags & PixelFlags::HORIZON_ABSORBED) != 0U) ++absorbed;
					else if ((px.status_flags & PixelFlags::CELESTIAL_HIT) != 0U) ++celestial;
					if ((px.status_flags & PixelFlags::ACCRETION_DISK_HIT) != 0U) ++disk_hits;
					if ((px.status_flags & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U) ++saturated;
					iteration_sum += static_cast<double>(px.iterations_used);
					iter_min = std::min(iter_min, px.iterations_used);
					iter_max = std::max(iter_max, px.iterations_used);
				}
				if (back_buffer_.empty()) {
					iter_min = 0;
				}
				const auto classify_t1 = std::chrono::steady_clock::now();
				cached_absorbed_ = absorbed;
				cached_celestial_ = celestial;
				cached_disk_hits_ = disk_hits;
				cached_saturated_ = saturated;
				cached_average_iterations_ = (req_pixels > 0U) ? (iteration_sum / static_cast<double>(req_pixels)) : 0.0;
				cached_min_iterations_ = iter_min;
				cached_max_iterations_ = iter_max;
				cached_classification_ms_ = std::chrono::duration<double, std::milli>(classify_t1 - classify_t0).count();
				last_pixel_classify_tp_ = classify_t1;
			}

			const bool route_changed = (prev_published_route != static_cast<int>(exec_result.route));
			const bool should_publish_diag = route_changed
				|| (last_diag_publish_tp_ == std::chrono::steady_clock::time_point{})
				|| (std::chrono::duration<double, std::milli>(t_end - last_diag_publish_tp_).count() >= 100.0);

			{
				std::lock_guard<std::mutex> lock(mutex_);
				std::swap(front_buffer_, back_buffer_);
				front_constants_ = current_job;
				rendered_width_ = current_job.screen_width;
				rendered_height_ = current_job.screen_height;
				telemetry_.execution_time_ms = duration_ms;
				telemetry_.frame_rate_fps = (duration_ms > 0.0) ? (1000.0 / duration_ms) : 0.0;
				telemetry_.total_pixels_processed = req_pixels;
				telemetry_.horizon_pixels_absorbed = cached_absorbed_;
				telemetry_.celestial_pixels_hit = cached_celestial_;
				telemetry_.used_gpu_path = rendered_on_gpu;
				telemetry_.paused_for_gpu_compile = paused_for_compile;
				telemetry_.bodies_patched_over_gpu_background = bodies_patched_on_top;
				telemetry_.accretion_disk_pixels_hit = cached_disk_hits_;
				telemetry_.saturated_ray_pixels = cached_saturated_;
				telemetry_.average_iterations_used = cached_average_iterations_;
				telemetry_.min_iterations_used = cached_min_iterations_;
				telemetry_.max_iterations_used = cached_max_iterations_;
				telemetry_.tile_prepass_skip_ms = static_cast<double>(stage_stats.tile_prepass_skip_ns.load(std::memory_order_relaxed)) / 1.0e6;
				telemetry_.full_raytrace_tiles_ms = static_cast<double>(stage_stats.full_trace_ns.load(std::memory_order_relaxed)) / 1.0e6;
				telemetry_.tile_prepass_skip_tile_count = stage_stats.tile_prepass_skip_count.load(std::memory_order_relaxed);
				telemetry_.full_raytrace_tile_count = stage_stats.full_trace_tile_count.load(std::memory_order_relaxed);
				telemetry_.pixel_classification_ms = cached_classification_ms_;
				telemetry_.body_tile_count = stage_stats.body_tile_count.load(std::memory_order_relaxed);
				telemetry_.body_tile_total_count = stage_stats.total_tile_count.load(std::memory_order_relaxed);
				telemetry_.bodies_rendered_on_gpu = rendered_on_gpu && !current_bodies.empty();
				telemetry_.used_cluster_path = rendered_on_cluster_path;
				telemetry_.used_multi_gpu_path = rendered_on_gpu && last_frame_used_multi_gpu_.load(std::memory_order_relaxed);
				telemetry_.multi_gpu_primary_ratio = primary_gpu_row_ratio_.load(std::memory_order_relaxed);
				telemetry_.multi_gpu_primary_ms = last_primary_band_ms_.load(std::memory_order_relaxed);
				telemetry_.multi_gpu_secondary_ms = last_secondary_band_ms_.load(std::memory_order_relaxed);
				telemetry_.cluster = cluster_extension_.last_frame_telemetry();
				telemetry_.bodies_sent_this_frame = static_cast<uint32_t>(current_bodies.size());
				telemetry_.bodies_total_enabled_this_frame = pending_total_enabled_bodies_.load(std::memory_order_relaxed);
				Core::Diagnostics::count_render_frame();
				if (should_publish_diag) {
					const RenderTelemetrySnapshot completed_snap = build_render_telemetry_snapshot(current_job, &telemetry_);
					RenderDiagnostics::publish(current_job, current_bodies, route_label, DispatchState::Completed, duration_ms, &completed_snap);
					last_diag_publish_tp_ = t_end;
					prev_published_route = static_cast<int>(exec_result.route);
				}
				new_frame_ready_.store(true, std::memory_order_release);
				is_rendering_.store(false, std::memory_order_relaxed);
			}
		}
	}

public:
	explicit GeodesicComputePipeline(const GeodesicPipelineConfig& config = {})
		: config_(config),
		  thread_pool_(&Core::global_render_thread_pool(), [](Core::ThreadPool*) noexcept {}) {
		precision_mode_.store(config_.precision, std::memory_order_relaxed);
		try {
			Startup::note("Allocating framebuffers (" + std::to_string(config_.width) + "x" + std::to_string(config_.height) + ")...");
			front_buffer_.resize(static_cast<size_t>(config_.width) * config_.height);
			back_buffer_.resize(static_cast<size_t>(config_.width) * config_.height);
		} catch (const std::exception& ex) {
			Core::log_error(std::string("Failed to allocate initial render framebuffers, retrying at reduced resolution: ") + ex.what());
			config_.width = std::min(config_.width, 1280U);
			config_.height = std::min(config_.height, 720U);
			front_buffer_.assign(static_cast<size_t>(config_.width) * config_.height, GpuPixelOutput{});
			back_buffer_.assign(static_cast<size_t>(config_.width) * config_.height, GpuPixelOutput{});
		}

		try {
			opt_level_.store(config_.opt_level, std::memory_order_relaxed);
			Startup::note("Initializing the Vulkan compute context...");
			static_cast<void>(context_.initialize(config_.headless, true));

			{
				std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
				catalog_.scan(&context_, config_.precision, config_.opt_level, config_.preferred_archive_id);
			}

			bool proceed_with_gpu = context_.has_compute_device();
			if (!config_.headless && Startup::active_progress() != nullptr) {
				Startup::StartupProgress* prog = Startup::active_progress();
				if (prog->auto_start_if_warm()) {
					config_.auto_start_if_warm = true;
				}
				const auto prog_def = prog->default_shader_selection();
				if (prog_def.opt_level <= 2U && prog_def.precision_mode <= 2U) {
					config_.precision = static_cast<PrecisionMode>(prog_def.precision_mode);
					config_.opt_level = static_cast<ShaderOptimizationLevel>(prog_def.opt_level);
					if (!prog_def.archived_entry_id.empty()) {
						config_.preferred_archive_id = prog_def.archived_entry_id;
					}
					precision_mode_.store(config_.precision, std::memory_order_relaxed);
					opt_level_.store(config_.opt_level, std::memory_order_relaxed);
				}

				Startup::StartupCatalogSummary summary = build_startup_catalog_summary();
				bool skip_selection = false;
				if (config_.auto_start_if_warm && proceed_with_gpu && !prog_def.use_cpu_only) {
					std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
					if (!config_.preferred_archive_id.empty()) {
						if (const auto arch = catalog_.find_by_id(config_.preferred_archive_id)) {
							if (arch->status == ShaderCacheStatus::WarmCacheReady && arch->abi_hash == kShaderAbiHash) {
								skip_selection = true;
								active_archive_id_ = arch->entry_id;
								pending_archive_spirv_ = arch->spirv_path;
							}
						}
					} else {
						for (const auto& entry : catalog_.entries()) {
							if (entry.origin == ShaderOrigin::CurrentBuild && entry.precision == config_.precision && entry.opt_level == config_.opt_level && entry.status == ShaderCacheStatus::WarmCacheReady && entry.abi_hash == kShaderAbiHash) {
								skip_selection = true;
								break;
							}
						}
					}
				}

				Startup::StartupShaderSelection initial_sel{};
				initial_sel.use_cpu_only = !proceed_with_gpu || prog_def.use_cpu_only;
				initial_sel.precision_mode = static_cast<uint32_t>(config_.precision);
				initial_sel.opt_level = static_cast<uint32_t>(config_.opt_level);
				initial_sel.archived_entry_id = config_.preferred_archive_id;
				prog->set_default_shader_selection(initial_sel);
				if (!skip_selection) {
					prog->set_catalog_summary(summary);
				}

				std::string accumulated_errors;
				for (;;) {
					prog->throw_if_cancelled();
					Startup::StartupShaderSelection chosen = skip_selection
						? initial_sel
						: prog->await_startup_shader_selection(prog->is_interactive_window_open());
					skip_selection = false;

					startup_selection_ = chosen;
					has_startup_selection_ = true;

					if (chosen.use_cpu_only || !context_.has_compute_device()) {
						proceed_with_gpu = false;
						cpu_only_mode_.store(true, std::memory_order_release);
						use_gpu_compute_.store(false, std::memory_order_relaxed);
						Core::log_info("Startup shader selection: CPU-only mode chosen; GPU compute skipped.");
						Core::Diagnostics::record_milestone("startup shader selection: CPU-only");
						break;
					}

					config_.precision = static_cast<PrecisionMode>(std::min<uint32_t>(chosen.precision_mode, 2U));
					config_.opt_level = static_cast<ShaderOptimizationLevel>(std::min<uint32_t>(chosen.opt_level, 2U));
					precision_mode_.store(config_.precision, std::memory_order_relaxed);
					opt_level_.store(config_.opt_level, std::memory_order_relaxed);
					active_archive_id_.clear();
					pending_archive_spirv_.clear();
					if (!chosen.archived_entry_id.empty()) {
						std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
						if (const auto arch = catalog_.find_by_id(chosen.archived_entry_id)) {
							if (arch->status != ShaderCacheStatus::AbiIncompatible && arch->status != ShaderCacheStatus::Corrupted) {
								active_archive_id_ = arch->entry_id;
								pending_archive_spirv_ = arch->spirv_path;
							}
						}
					}
					Core::log_info(std::string("Startup shader selection: ") + ShaderCatalogManager::precision_label(config_.precision) + " | " + shader_optimization_level_label(config_.opt_level) + (active_archive_id_.empty() ? std::string(" | Current Build") : (" | Archive: " + active_archive_id_)));
					Core::Diagnostics::record_milestone(std::string("startup shader selection: ") + ShaderCatalogManager::precision_label(config_.precision));

					Startup::note("Initializing the GPU compute executor...");
					std::vector<PrecisionMode> targets;
					if (chosen.compile_all_precisions) {
						if (context_.supports_fp64()) {
							targets.push_back(PrecisionMode::NativeFloat64);
						}
						targets.push_back(PrecisionMode::DoubleSingleEmulation);
						targets.push_back(PrecisionMode::NativeFloat32);
					} else {
						targets.push_back(effective_gpu_precision(config_.precision, context_.supports_fp64()));
					}

					bool all_targets_ok = true;
					std::string round_error;
					{
						std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
						for (size_t ti = 0; ti < targets.size(); ++ti) {
							prog->throw_if_cancelled();
							const PrecisionMode pm = targets[ti];
							const auto src = resolve_variant_shader(pm, ShaderVariant::Core);
							if (chosen.compile_all_precisions) {
								Startup::note("Compiling all precisions (" + std::to_string(ti + 1) + "/" + std::to_string(targets.size()) + "): " + std::string(ShaderCatalogManager::precision_label(pm)));
							}
							auto& slot = (pm == PrecisionMode::NativeFloat32)
								? fp32_gpu_executor_
								: ((pm == PrecisionMode::DoubleSingleEmulation) ? ds_gpu_executor_ : gpu_executor_);
							std::string slot_err;
							const bool ok = ensure_executor_slot(slot, src.first, src.second, false, "", true, &slot_err);
							if (ok) {
								const size_t idx = std::min<size_t>(static_cast<size_t>(pm), 2U);
								active_variant_by_precision_[idx].store(ShaderVariant::Core, std::memory_order_release);
								target_variant_by_precision_[idx].store(ShaderVariant::Core, std::memory_order_release);
							} else {
								all_targets_ok = false;
								failed_precision_mask_.fetch_or(precision_mask_bit(pm), std::memory_order_release);
								const uint32_t oi = std::min<uint32_t>(static_cast<uint32_t>(config_.opt_level), 2U);
								Startup::StartupPrecisionSummary* target_sum = (pm == PrecisionMode::NativeFloat64)
									? &summary.fp64[oi]
									: ((pm == PrecisionMode::DoubleSingleEmulation) ? &summary.ds[oi] : &summary.fp32[oi]);
								target_sum->supported = false;
								target_sum->reason = slot_err.empty() ? "Shader compilation failed." : slot_err;
								if (!active_archive_id_.empty()) {
									for (auto& arch_item : summary.archives) {
										if (arch_item.entry_id == active_archive_id_) {
											arch_item.compatible = false;
											arch_item.status_text = "Failed";
											arch_item.reason = target_sum->reason;
										}
									}
								}
								if (!round_error.empty()) round_error += " | ";
								round_error += std::string(ShaderCatalogManager::precision_label(pm)) + ": " + target_sum->reason;
							}
						}
					}

					prog->throw_if_cancelled();
					if (all_targets_ok) {
						PrecisionMode initial_dispatched = config_.precision;
						if (select_gpu_executor(config_.precision, false, initial_dispatched) != nullptr) {
							use_gpu_compute_.store(true, std::memory_order_relaxed);
							if (context_.enumerated_device_count() > 1U) {
								secondary_context_.set_excluded_device_index(context_.selected_device_index());
								static_cast<void>(secondary_context_.initialize(config_.headless, true, false));
							}
							break;
						}
						round_error = "Selected GPU compute executor is not ready after compilation.";
					}

					if (!accumulated_errors.empty()) accumulated_errors += "\n";
					accumulated_errors += round_error;
					set_gpu_fallback_reason(round_error);
					Core::log_error("Startup shader compilation failed: " + round_error);
					if (!prog->is_interactive_window_open()) {
						proceed_with_gpu = false;
						use_gpu_compute_.store(false, std::memory_order_relaxed);
						break;
					}
					prog->report_startup_shader_failure(summary, round_error);
				}
			} else if (proceed_with_gpu && context_.has_compute_device()) {
				Startup::note("Initializing the GPU compute executor...");
				std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
				const PrecisionMode initial_effective = effective_gpu_precision(config_.precision, context_.supports_fp64());
				const auto initial_src = resolve_variant_shader(initial_effective, ShaderVariant::Core);
				if (initial_effective == PrecisionMode::NativeFloat32) {
					static_cast<void>(ensure_executor_slot(fp32_gpu_executor_, initial_src.first, initial_src.second, false, "FP32 GPU compute pipeline could not be initialized; FP32 frames will use CPU rendering."));
				} else if (initial_effective == PrecisionMode::DoubleSingleEmulation) {
					static_cast<void>(ensure_executor_slot(ds_gpu_executor_, initial_src.first, initial_src.second, false, "Double-single GPU compute pipeline could not be initialized; double-single frames will use CPU emulation."));
				} else {
					static_cast<void>(ensure_executor_slot(gpu_executor_, initial_src.first, initial_src.second, false, "Vulkan compute device detected but pipeline initialization failed; falling back to CPU rendering."));
				}
				PrecisionMode initial_dispatched = config_.precision;
				if (select_gpu_executor(config_.precision, false, initial_dispatched) != nullptr) {
					use_gpu_compute_.store(true, std::memory_order_relaxed);
				}
				if (context_.enumerated_device_count() > 1U) {
					secondary_context_.set_excluded_device_index(context_.selected_device_index());
					static_cast<void>(secondary_context_.initialize(config_.headless, true, false));
				}
			} else if (!context_.has_compute_device()) {
				Core::log_warning("No Vulkan compute-capable device detected; GPU offload is unavailable for this session.");
			}
		} catch (const std::exception& ex) {
			Core::log_error(std::string("GPU compute initialization failed, continuing with CPU rendering only: ") + ex.what());
			gpu_executor_.reset();
		} catch (...) {
			Core::log_error("GPU compute initialization failed with an unknown error, continuing with CPU rendering only.");
			gpu_executor_.reset();
		}

		refresh_shader_catalog();

		if (!config_.headless) {
			if (context_.has_compute_device()) {
				prewarm_thread_ = std::jthread([this](std::stop_token st) {
					prewarm_gpu_executors(st);
				});
			}
			Startup::note("Starting the asynchronous render worker...");
			worker_thread_ = std::jthread([this](std::stop_token st) {
				worker_loop(st);
			});
		}
	}

	~GeodesicComputePipeline() noexcept {
		unbind_cluster();
		{
			std::lock_guard<std::mutex> lock(mutex_);
			is_running_.store(false, std::memory_order_release);
			cancel_render_.store(true, std::memory_order_release);
		}
		{
			std::lock_guard<std::mutex> lock(compile_mutex_);
			requested_compile_mask_.store(0U, std::memory_order_release);
			secondary_requested_compile_mask_.store(0U, std::memory_order_release);
		}
		prewarm_thread_.request_stop();
		compile_cv_.notify_all();
		if (prewarm_thread_.joinable()) {
			prewarm_thread_.join();
		}
		worker_thread_.request_stop();
		cv_.notify_all();
		if (worker_thread_.joinable()) {
			worker_thread_.join();
		}
		secondary_gpu_executor_.reset();
		secondary_ds_gpu_executor_.reset();
		secondary_fp32_gpu_executor_.reset();
		secondary_context_.shutdown();
	}

	void resize(uint32_t width, uint32_t height) {
		std::lock_guard<std::mutex> lock(mutex_);
		config_.width = std::clamp(width, 16U, 7680U);
		config_.height = std::clamp(height, 16U, 4320U);
		if (config_.headless) {
			const size_t pixels = static_cast<size_t>(config_.width) * static_cast<size_t>(config_.height);
			front_buffer_.assign(pixels, GpuPixelOutput{});
			back_buffer_.assign(pixels, GpuPixelOutput{});
			rendered_width_ = config_.width;
			rendered_height_ = config_.height;
		}
	}

	void set_precision_mode(PrecisionMode mode) noexcept {
		const bool changed = (precision_mode_.exchange(mode, std::memory_order_relaxed) != mode);
		config_.precision = mode;
		if (!config_.headless && use_gpu_compute_.load(std::memory_order_relaxed) && !cpu_only_mode_.load(std::memory_order_acquire)) {
			const PrecisionMode effective = effective_gpu_precision(mode, context_.supports_fp64());
			std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
			const auto& slot = (effective == PrecisionMode::NativeFloat64)
				? gpu_executor_
				: ((effective == PrecisionMode::NativeFloat32) ? fp32_gpu_executor_ : ds_gpu_executor_);
			if (slot == nullptr) {
				const size_t eff_idx = std::min<size_t>(static_cast<size_t>(effective), 2U);
				request_precision_compile(effective, target_variant_by_precision_[eff_idx].load(std::memory_order_acquire));
				if (!cpu_fallback_during_compile_.load(std::memory_order_acquire) && is_rendering_.load(std::memory_order_relaxed)) {
					cancel_render_.store(true, std::memory_order_relaxed);
				}
			}
			if (multi_gpu_enabled_.load(std::memory_order_relaxed) && multi_gpu_available(mode)) {
				request_secondary_precision_compile(mode);
			}
		}
		if (changed) {
			refresh_shader_catalog();
		}
	}

	void set_cpu_fallback_during_compile(bool enabled) noexcept {
		cpu_fallback_during_compile_.store(enabled, std::memory_order_release);
		if (!enabled && !config_.headless && is_rendering_.load(std::memory_order_relaxed)) {
			const PrecisionMode active = precision_mode_.load(std::memory_order_relaxed);
			if (use_gpu_compute_.load(std::memory_order_relaxed) && is_compiling_precision(active)) {
				cancel_render_.store(true, std::memory_order_relaxed);
			}
		}
	}

	[[nodiscard]] bool cpu_fallback_during_compile() const noexcept {
		return cpu_fallback_during_compile_.load(std::memory_order_acquire);
	}

	void set_projection_mode(Observer::ProjectionMode mode) noexcept {
		std::lock_guard<std::mutex> lock(mutex_);
		config_.projection_mode = mode;
	}

	void set_reconstruction_config(uint32_t mode, double discontinuity_threshold) noexcept {
		const uint32_t clamped = std::min(mode, 2U);
		reconstruction_mode_.store(clamped, std::memory_order_relaxed);
		discontinuity_blend_threshold_.store(std::clamp(discontinuity_threshold, 0.01, 2.0), std::memory_order_relaxed);
		if (clamped != 2U) {
			std::lock_guard<std::mutex> lock(mutex_);
			history_valid_ = false;
		}
	}

	static void apply_motion_quality_override(
		GpuCameraPushConstants& constants,
		const CameraMotionOutput& motion,
		uint32_t base_width,
		uint32_t base_height
	) noexcept {
		CameraMotionController::apply_to_push_constants(constants, motion, base_width, base_height);
	}

	private:
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
	static constexpr size_t kMinimumGpuTileRun = 3;

	[[nodiscard]] bool render_gpu_tile_run(
		const GpuCameraPushConstants& constants,
		std::span<const uint32_t> run,
		std::span<const GpuBodyGpuLayout> layouts,
		std::span<const GpuBodyBvhNode> bvh_nodes,
		const Distributed::TileCompletionSink& sink,
		const std::atomic<bool>* cancel
	) noexcept {
		if (run.empty()) {
			return true;
		}
		try {
			const uint32_t columns = Distributed::tile_grid_columns(constants.screen_width);
			const uint32_t edge = Distributed::kTileEdgePixels;
			GpuCameraPushConstants params = constants;
			params.interlace_mode = 0U;
			params.interlace_phase = 0U;
			params.render_flags &= ~(RenderFlags::CHECKERBOARD_2X | RenderFlags::TEMPORAL_REPROJECTION | RenderFlags::CHECKERBOARD_PHASE);
			params.gpu_persistent_queue_enabled = 0U;
			params.dispatch_row_offset = 0U;
			params.dispatch_row_count = 0U;
			params.tile_origin_x = (run.front() % columns) * edge;
			params.tile_origin_y = (run.front() / columns) * edge;
			params.tile_extent_x = static_cast<uint32_t>(std::min<size_t>(run.size() * static_cast<size_t>(edge), static_cast<size_t>(constants.screen_width - params.tile_origin_x)));
			params.tile_extent_y = std::min(edge, constants.screen_height - params.tile_origin_y);

			ComplexSceneGpuData local_complex;
			{
				std::lock_guard<std::mutex> cl_lock(cached_complex_mutex_);
				local_complex = cached_complex_scene_;
			}
			const ComplexSceneGpuData* complex_ptr = local_complex.empty() ? nullptr : &local_complex;
			thread_local std::vector<GpuPixelOutput> rectangle;
			if (!try_gpu_tile_dispatch(params, layouts, rectangle, cancel, bvh_nodes, complex_ptr)) {
				return false;
			}
			thread_local std::array<GpuPixelOutput, Distributed::kTilePixelCapacity> tile_pixels;
			for (const uint32_t tile : run) {
				const auto geometry = Distributed::resolve_tile_geometry(tile, constants.screen_width, constants.screen_height);
				if (!geometry.has_value()) {
					return false;
				}
				const uint32_t column_offset = geometry->origin_x - params.tile_origin_x;
				for (uint32_t row = 0; row < geometry->height; ++row) {
					std::copy_n(rectangle.data() + static_cast<size_t>(row) * static_cast<size_t>(params.tile_extent_x) + column_offset, geometry->width, tile_pixels.data() + static_cast<size_t>(row) * static_cast<size_t>(geometry->width));
				}
				sink(tile, std::span<const GpuPixelOutput>(tile_pixels.data(), geometry->pixel_count()));
			}
			return true;
		} catch (...) {
			return false;
		}
	}

	[[nodiscard]] bool render_cluster_tiles(
		const GpuCameraPushConstants& constants,
		std::span<const uint32_t> tiles,
		std::span<const GpuBodyData> bodies,
		const Distributed::TileCompletionSink& sink,
		const std::atomic<bool>* cancel
	) {
		std::vector<uint32_t> sorted(tiles.begin(), tiles.end());
		std::sort(sorted.begin(), sorted.end());
		GpuCameraPushConstants effective_constants = constants;
		effective_constants.precision_mode = static_cast<uint32_t>(resolve_precision_mode(effective_constants));
		const bool gpu_ready = use_gpu_compute_.load(std::memory_order_relaxed)
			&& gpu_path_supported(effective_constants, bodies, true);
		if (!gpu_ready) {
			return Distributed::ClusterOrchestrator::render_tiles_software(effective_constants, sorted, bodies, sink, cancel);
		}
		std::vector<uint32_t> software;
		const auto layouts = build_gpu_body_layouts(bodies);
		ComplexSceneGpuData local_complex;
		{
			std::lock_guard<std::mutex> cl_lock(cached_complex_mutex_);
			local_complex = cached_complex_scene_;
		}
		const ComplexSceneGpuData* complex_ptr = local_complex.empty() ? nullptr : &local_complex;
		BodyRaytracer::BodyBvh bvh;
		if (effective_constants.body_bvh_enabled != 0U && bodies.size() >= effective_constants.body_bvh_min_bodies) {
			bvh = BodyRaytracer::build_bvh(bodies, complex_ptr);
			effective_constants.body_radial_min = static_cast<float>(bvh.radial_min);
			effective_constants.body_radial_max = static_cast<float>(bvh.radial_max);
			effective_constants.body_bvh_node_count = static_cast<uint32_t>(bvh.nodes.size());
		} else {
			effective_constants.body_bvh_node_count = 0U;
		}
		const uint32_t columns = Distributed::tile_grid_columns(effective_constants.screen_width);
		size_t index = 0;
		while (index < sorted.size()) {
			size_t end = index + 1;
			while (end < sorted.size() && sorted[end] == sorted[end - 1] + 1U && (sorted[end] % columns) != 0U) {
				++end;
			}
			const std::span<const uint32_t> run(sorted.data() + index, end - index);
			if (run.size() < kMinimumGpuTileRun || !render_gpu_tile_run(effective_constants, run, layouts, bvh.nodes, sink, cancel)) {
				software.insert(software.end(), run.begin(), run.end());
			}
			index = end;
		}
		return Distributed::ClusterOrchestrator::render_tiles_software(effective_constants, software, bodies, sink, cancel);
	}
#endif

public:
	void bind_cluster(Distributed::ClusterOrchestrator& cluster) noexcept {
#if defined(RELATIVISTIC_DISTRIBUTED_COMPUTE) && RELATIVISTIC_DISTRIBUTED_COMPUTE
		if (use_gpu_compute_.load(std::memory_order_relaxed)) {
			std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
			PrecisionMode tile_dispatched = precision_mode_.load(std::memory_order_relaxed);
			static_cast<void>(select_gpu_executor(tile_dispatched, true, tile_dispatched));
		}
		if (nbody_executor_ == nullptr && context_.has_compute_device() && !cpu_only_mode_.load(std::memory_order_acquire)) {
			auto nbody = std::make_unique<Distributed::GpuNBodyExecutor>();
			if (nbody->initialize(context_)) {
				nbody_executor_ = std::move(nbody);
			}
		}
		Distributed::LocalGpuInfo info{};
		if ((tile_executor_ != nullptr && tile_executor_->is_ready())
			|| (ds_tile_executor_ != nullptr && ds_tile_executor_->is_ready())
			|| (fp32_tile_executor_ != nullptr && fp32_tile_executor_->is_ready())) {
			const VulkanDeviceInfo& device = context_.device_info();
			info.has_vulkan_compute = true;
			info.has_fp64_support = context_.supports_fp64();
			info.vulkan_api_version = device.api_version;
			info.vendor_id = device.vendor_id;
			info.device_id = device.device_id;
		}
		cluster.set_local_gpu_info(info);
		try {
			cluster.set_local_tile_renderer([this](
				const GpuCameraPushConstants& constants,
				std::span<const uint32_t> tiles,
				std::span<const GpuBodyData> bodies,
				const Distributed::TileCompletionSink& sink,
				const std::atomic<bool>* cancel
			) {
				return render_cluster_tiles(constants, tiles, bodies, sink, cancel);
			});
			cluster.set_local_nbody_evaluator([this](
				std::span<const Distributed::NBodyBodyState> bodies,
				uint32_t first_row,
				uint32_t row_count,
				uint32_t phase,
				double gravitational_constant,
				double speed_of_light,
				std::span<Distributed::NBodyRowResult> output
			) -> bool {
				if (use_gpu_compute_.load(std::memory_order_relaxed)) {
					std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
					if (nbody_executor_ != nullptr && nbody_executor_->is_ready()) {
						return nbody_executor_->evaluate(bodies, first_row, row_count, phase, gravitational_constant, speed_of_light, output);
					}
				}
				return false;
			});
		} catch (...) {
		}
#endif
		cluster_extension_.bind_cluster(cluster);
	}

	void unbind_cluster() noexcept {
		cluster_extension_.detach_local_renderer();
		cluster_extension_.unbind_cluster();
	}

	[[nodiscard]] bool is_cluster_active() const noexcept {
		return cluster_extension_.is_cluster_active();
	}

	[[nodiscard]] DistributedComputeExtension& cluster_extension() noexcept {
		return cluster_extension_;
	}

	[[nodiscard]] const DistributedComputeExtension& cluster_extension() const noexcept {
		return cluster_extension_;
	}

	[[nodiscard]] static bool gpu_path_supported(const GpuCameraPushConstants& params, size_t body_count, bool supports_fp64) noexcept {
		if (body_count > 0U && SoftwareComputeEngine::requires_exact_metric_path(params) && params.metric_type != 1U && params.metric_type != 2U && params.metric_type != 3U && params.metric_type != 4U && params.metric_type != 5U && params.metric_type != 6U && params.metric_type != 17U) {
			return false;
		}
		if (!is_metric_gpu_accelerable(params)) {
			return false;
		}
		if (!supports_fp64 && params.precision_mode == static_cast<uint32_t>(PrecisionMode::NativeFloat64) && embedded_geodesic_tracer_ds().empty() && embedded_geodesic_tracer_fp32().empty() && params.metric_type >= 6U) {
			return false;
		}
		if (params.interlace_mode != 0U) {
			return false;
		}
		if (body_count > kMaxGpuBackgroundBodies) {
			return false;
		}
		return !(params.jet.enabled > 0.5f && params.jet.emission_model > 0.5f);
	}

	[[nodiscard]] static bool gpu_path_supported(const GpuCameraPushConstants& params, std::span<const GpuBodyData> bodies, bool supports_fp64, bool tile_dispatch) noexcept {
		if (!gpu_path_supported(params, bodies.size(), supports_fp64)) {
			return false;
		}
		const PrecisionMode requested = static_cast<PrecisionMode>(params.precision_mode);
		const PrecisionMode effective = effective_gpu_precision(requested, supports_fp64);
		const bool multi_source_capable = supports_fp64
			|| (effective == PrecisionMode::DoubleSingleEmulation && !(tile_dispatch ? embedded_cluster_tile_tracer_ds() : embedded_geodesic_tracer_ds()).empty())
			|| !(tile_dispatch ? embedded_cluster_tile_tracer_fp32() : embedded_geodesic_tracer_fp32()).empty();
		return !has_unsupported_subsidiary_sources(params, bodies, multi_source_capable);
	}

	[[nodiscard]] bool gpu_path_supported(const GpuCameraPushConstants& params, size_t body_count) const noexcept {
		return gpu_path_supported(params, body_count, context_.supports_fp64());
	}

	[[nodiscard]] bool gpu_path_supported(const GpuCameraPushConstants& params, std::span<const GpuBodyData> bodies, bool tile_dispatch = false) const noexcept {
		return gpu_path_supported(params, bodies, context_.supports_fp64(), tile_dispatch);
	}

	[[nodiscard]] bool render_tile(
		const GpuCameraPushConstants& camera_constants,
		const SoftwareComputeEngine::TileRegion& region,
		std::span<const GpuBodyData> requested_bodies,
		std::span<GpuPixelOutput> output,
		const std::atomic<bool>* cancel = nullptr,
		const ComplexSceneGpuData* complex_scene = nullptr
	) {
		const std::vector<GpuBodyData> guarded_storage = guarded_bodies(requested_bodies);
		const std::span<const GpuBodyData> bodies(guarded_storage);
		GpuCameraPushConstants effective_constants = camera_constants;
		effective_constants.precision_mode = static_cast<uint32_t>(resolve_precision_mode(effective_constants));
		effective_constants.render_flags &= ~(RenderFlags::CHECKERBOARD_2X | RenderFlags::TEMPORAL_REPROJECTION | RenderFlags::CHECKERBOARD_PHASE);
		if (use_gpu_compute_.load(std::memory_order_relaxed) && gpu_path_supported(effective_constants, bodies, true)) {
			GpuCameraPushConstants tile_params = effective_constants;
			tile_params.interlace_mode = 0U;
			tile_params.interlace_phase = 0U;
			tile_params.dispatch_row_offset = 0U;
			tile_params.dispatch_row_count = 0U;
			tile_params.tile_origin_x = region.origin_x;
			tile_params.tile_origin_y = region.origin_y;
			tile_params.tile_extent_x = region.width;
			tile_params.tile_extent_y = region.height;
			const auto layouts = build_gpu_body_layouts(bodies);
			BodyRaytracer::BodyBvh bvh;
			if (tile_params.body_bvh_enabled != 0U && bodies.size() >= tile_params.body_bvh_min_bodies) {
				bvh = BodyRaytracer::build_bvh(bodies, complex_scene);
				tile_params.body_radial_min = static_cast<float>(bvh.radial_min);
				tile_params.body_radial_max = static_cast<float>(bvh.radial_max);
				tile_params.body_bvh_node_count = static_cast<uint32_t>(bvh.nodes.size());
			} else {
				tile_params.body_bvh_node_count = 0U;
			}
			std::vector<GpuPixelOutput> gpu_pixels;
			if (try_gpu_tile_dispatch(tile_params, layouts, gpu_pixels, cancel, bvh.nodes, complex_scene)) {
				const size_t copy_count = std::min(gpu_pixels.size(), output.size());
				std::copy_n(gpu_pixels.begin(), copy_count, output.begin());
				return true;
			}
		}
		return SoftwareComputeEngine::dispatch_tile(effective_constants, region, output, bodies, cancel, complex_scene);
	}

	[[nodiscard]] const GeodesicPipelineConfig& config() const noexcept {
		return config_;
	}

	[[nodiscard]] const VulkanContext& context() const noexcept {
		return context_;
	}

	[[nodiscard]] const VulkanContext& secondary_context() const noexcept {
		return secondary_context_;
	}

	[[nodiscard]] bool multi_gpu_available(PrecisionMode mode) const noexcept {
		if (!context_.has_compute_device() || !secondary_context_.has_compute_device()) {
			return false;
		}
		if (mode == PrecisionMode::NativeFloat64) {
			return context_.supports_fp64() && secondary_context_.supports_fp64();
		}
		return true;
	}

	[[nodiscard]] uint32_t compatible_gpu_count(PrecisionMode mode) const noexcept {
		uint32_t count = 0U;
		if (context_.has_compute_device() && (mode != PrecisionMode::NativeFloat64 || context_.supports_fp64())) {
			++count;
		}
		if (secondary_context_.has_compute_device() && (mode != PrecisionMode::NativeFloat64 || secondary_context_.supports_fp64())) {
			++count;
		}
		return count;
	}

	void set_multi_gpu_enabled(bool enabled) noexcept {
		multi_gpu_enabled_.store(enabled, std::memory_order_relaxed);
		if (enabled && !config_.headless && use_gpu_compute_.load(std::memory_order_relaxed) && !cpu_only_mode_.load(std::memory_order_acquire)) {
			const PrecisionMode active = precision_mode_.load(std::memory_order_relaxed);
			if (multi_gpu_available(active)) {
				request_secondary_precision_compile(active);
			}
		}
	}

	[[nodiscard]] bool multi_gpu_enabled() const noexcept {
		return multi_gpu_enabled_.load(std::memory_order_relaxed);
	}

	void set_multi_gpu_load_balance_smoothing(double smoothing) noexcept {
		multi_gpu_smoothing_.store(std::clamp(smoothing, 0.0, 0.95), std::memory_order_relaxed);
	}

	[[nodiscard]] double multi_gpu_load_balance_smoothing() const noexcept {
		return multi_gpu_smoothing_.load(std::memory_order_relaxed);
	}

	void copy_framebuffer(std::vector<GpuPixelOutput>& dst, uint32_t& out_w, uint32_t& out_h) const {
		std::lock_guard<std::mutex> lock(mutex_);
		dst = front_buffer_;
		out_w = rendered_width_;
		out_h = rendered_height_;
	}

	bool swap_display_framebuffer(std::vector<GpuPixelOutput>& consumer, uint32_t& out_w, uint32_t& out_h, GpuCameraPushConstants* out_constants = nullptr) noexcept {
		std::lock_guard<std::mutex> lock(mutex_);
		if (!new_frame_ready_.load(std::memory_order_relaxed)) {
			return false;
		}
		std::swap(consumer, front_buffer_);
		if (out_constants != nullptr) {
			*out_constants = front_constants_;
		}
		out_w = rendered_width_;
		out_h = rendered_height_;
		new_frame_ready_.store(false, std::memory_order_release);
		return true;
	}

	[[nodiscard]] std::span<const GpuPixelOutput> framebuffer() const noexcept {
		return front_buffer_;
	}

	[[nodiscard]] bool check_and_clear_new_frame() noexcept {
		return new_frame_ready_.exchange(false, std::memory_order_acq_rel);
	}

	[[nodiscard]] bool is_rendering() const noexcept {
		return is_rendering_.load(std::memory_order_relaxed);
	}

	[[nodiscard]] PipelineExecutionTelemetry telemetry() const noexcept {
		std::lock_guard<std::mutex> lock(mutex_);
		return telemetry_;
	}

	void set_gpu_compute_enabled(bool enabled) noexcept {
		if (enabled) {
			cpu_only_mode_.store(false, std::memory_order_release);
		}
		use_gpu_compute_.store(enabled, std::memory_order_relaxed);
		if (enabled && !config_.headless) {
			const PrecisionMode effective = effective_gpu_precision(precision_mode_.load(std::memory_order_relaxed), context_.supports_fp64());
			std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
			const auto& slot = (effective == PrecisionMode::NativeFloat64)
				? gpu_executor_
				: ((effective == PrecisionMode::NativeFloat32) ? fp32_gpu_executor_ : ds_gpu_executor_);
			if (slot == nullptr) {
				request_precision_compile(effective);
			}
			if (multi_gpu_enabled_.load(std::memory_order_relaxed) && multi_gpu_available(effective)) {
				request_secondary_precision_compile(effective);
			}
		}
		refresh_shader_catalog();
	}

	[[nodiscard]] bool was_startup_gpu_skipped() const noexcept {
		return cpu_only_mode_.load(std::memory_order_acquire);
	}

	void clear_startup_gpu_skip() noexcept {
		cpu_only_mode_.store(false, std::memory_order_release);
	}

	[[nodiscard]] bool has_startup_selection() const noexcept {
		return has_startup_selection_;
	}

	[[nodiscard]] const Startup::StartupShaderSelection& startup_selection() const noexcept {
		return startup_selection_;
	}

	[[nodiscard]] ShaderOptimizationLevel active_optimization_level() const noexcept {
		return opt_level_.load(std::memory_order_acquire);
	}

	[[nodiscard]] std::string active_archive_id() const {
		std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
		return active_archive_id_;
	}

	void switch_shader_pipeline(PrecisionMode mode, ShaderOptimizationLevel opt, std::optional<std::string> archive_id = std::nullopt) noexcept {
		const bool was_cpu_only = cpu_only_mode_.exchange(false, std::memory_order_release) || !use_gpu_compute_.load(std::memory_order_relaxed);
		if (context_.has_compute_device()) {
			use_gpu_compute_.store(true, std::memory_order_relaxed);
		}
		const bool opt_changed = (opt_level_.load(std::memory_order_acquire) != opt);
		std::string next_archive = archive_id.value_or(std::string{});
		std::filesystem::path next_spirv{};
		bool archive_changed = false;
		{
			std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
			if (!next_archive.empty()) {
				if (const auto entry = catalog_.find_by_id(next_archive)) {
					if (entry->status == ShaderCacheStatus::AbiIncompatible || entry->status == ShaderCacheStatus::Corrupted) {
						return;
					}
					next_spirv = entry->spirv_path;
				}
			}
			archive_changed = (active_archive_id_ != next_archive);
			active_archive_id_ = next_archive;
			pending_archive_spirv_ = next_spirv;
			if (!was_cpu_only && !opt_changed && !archive_changed && precision_mode_.load(std::memory_order_acquire) == mode) {
				return;
			}
		}
		opt_level_.store(opt, std::memory_order_release);
		precision_mode_.store(mode, std::memory_order_release);
		config_.precision = mode;
		config_.opt_level = opt;
		const PrecisionMode effective = effective_gpu_precision(mode, context_.supports_fp64());
		if (opt_changed || archive_changed) {
			std::lock_guard<std::recursive_mutex> gpu_lock(gpu_mutex_);
			if (effective == PrecisionMode::NativeFloat64) gpu_executor_.reset();
			else if (effective == PrecisionMode::NativeFloat32) fp32_gpu_executor_.reset();
			else ds_gpu_executor_.reset();
			const size_t eff_idx = std::min<size_t>(static_cast<size_t>(effective), 2U);
			active_variant_by_precision_[eff_idx].store(ShaderVariant::Core, std::memory_order_release);
			target_variant_by_precision_[eff_idx].store(ShaderVariant::Core, std::memory_order_release);
			failed_precision_mask_.fetch_and(~precision_mask_bit(effective), std::memory_order_release);
		}
		if (!config_.headless && use_gpu_compute_.load(std::memory_order_relaxed)) {
			request_precision_compile(effective);
		}
		refresh_shader_catalog();
	}

	void precompile_precision_background(PrecisionMode mode) noexcept {
		if (config_.headless || !context_.has_compute_device()) {
			return;
		}
		const PrecisionMode effective = effective_gpu_precision(mode, context_.supports_fp64());
		failed_precision_mask_.fetch_and(~precision_mask_bit(effective), std::memory_order_release);
		request_precision_compile(effective, ShaderVariant::Core);
	}

	void refresh_shader_catalog() {
		std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
		const bool gpu_active = use_gpu_compute_.load(std::memory_order_relaxed) && !cpu_only_mode_.load(std::memory_order_acquire);
		catalog_.scan(&context_, precision_mode_.load(std::memory_order_relaxed), opt_level_.load(std::memory_order_relaxed), active_archive_id_, gpu_active);
	}

	[[nodiscard]] std::vector<ShaderCatalogEntry> catalog_entries_snapshot(std::optional<PrecisionMode> prec_filter, bool compatible_only, ShaderSortMode sort_mode) {
		std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
		return catalog_.filtered_entries(prec_filter, compatible_only, sort_mode);
	}

	[[nodiscard]] bool pin_archived_shader(std::string_view entry_id, bool pinned) {
		std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
		return catalog_.set_pinned(entry_id, pinned);
	}

	[[nodiscard]] bool delete_catalog_entry(std::string_view entry_id) {
		std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
		return catalog_.remove_entry(entry_id);
	}

	size_t enforce_shader_retention(uint32_t max_per_precision) {
		std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
		return catalog_.enforce_retention_limit(max_per_precision);
	}

	size_t purge_obsolete_shaders() {
		std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
		return catalog_.purge_obsolete();
	}

	[[nodiscard]] bool archive_current_shader(PrecisionMode mode, ShaderOptimizationLevel opt, std::string_view tag = {}) {
		std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
		const auto res = catalog_.archive_current_shader(mode, opt, &context_, tag, false);
		catalog_.scan(&context_, precision_mode_.load(std::memory_order_relaxed), opt_level_.load(std::memory_order_relaxed), active_archive_id_);
		return res.has_value();
	}

	[[nodiscard]] Startup::StartupCatalogSummary build_startup_catalog_summary() const {
		std::lock_guard<std::mutex> cat_lock(catalog_mutex_);
		return catalog_.build_startup_summary(context_);
	}

	[[nodiscard]] bool gpu_compute_enabled() const noexcept {
		return use_gpu_compute_.load(std::memory_order_relaxed);
	}

	[[nodiscard]] std::string last_gpu_fallback_reason() const {
		std::lock_guard<std::mutex> lock(fallback_reason_mutex_);
		return last_gpu_fallback_reason_;
	}

	[[nodiscard]] bool gpu_compute_available() const noexcept {
		return (gpu_executor_ != nullptr && gpu_executor_->is_ready())
			|| (ds_gpu_executor_ != nullptr && ds_gpu_executor_->is_ready())
			|| (fp32_gpu_executor_ != nullptr && fp32_gpu_executor_->is_ready());
	}

	[[nodiscard]] bool is_compiling_precision(PrecisionMode mode) const noexcept {
		const PrecisionMode effective = effective_gpu_precision(mode, context_.supports_fp64());
		return ((compiling_precision_mask_.load(std::memory_order_acquire) | requested_compile_mask_.load(std::memory_order_acquire)) & precision_mask_bit(effective)) != 0U;
	}

	[[nodiscard]] PrecisionCompilationStatus precision_compilation_status(PrecisionMode mode) const noexcept {
		const PrecisionMode effective = effective_gpu_precision(mode, context_.supports_fp64());
		const uint32_t bit = precision_mask_bit(effective);
		PrecisionCompilationStatus status{};
		status.opt_level = opt_level_.load(std::memory_order_acquire);
		if ((compiling_precision_mask_.load(std::memory_order_acquire) & bit) != 0U) {
			status.active = true;
			status.indeterminate = compile_indeterminate_.load(std::memory_order_acquire);
			status.progress = compile_progress_.load(std::memory_order_acquire);
			status.elapsed_seconds = compile_elapsed_seconds_.load(std::memory_order_acquire);
			status.cpu_seconds = compile_cpu_seconds_.load(std::memory_order_acquire);
			status.estimated_total_seconds = compile_estimated_seconds_.load(std::memory_order_acquire);
			status.is_warm_cache = compile_is_warm_.load(std::memory_order_acquire);
			try {
				std::lock_guard<std::mutex> status_lock(compile_status_mutex_);
				status.stage = compile_stage_;
				status.shader_name = compile_shader_name_;
			} catch (...) {
			}
		} else if ((requested_compile_mask_.load(std::memory_order_acquire) & bit) != 0U) {
			status.active = true;
			status.indeterminate = true;
			status.progress = 0.0f;
			status.elapsed_seconds = 0.0;
			status.cpu_seconds = 0.0;
			status.shader_name = ShaderCatalogManager::shader_name_for_precision(effective);
			status.stage = "Queued for GPU shader compilation";
		}
		return status;
	}

	[[nodiscard]] PrecisionCompilationStatus any_compilation_status() const noexcept {
		for (PrecisionMode pm : {precision_mode_.load(std::memory_order_acquire), PrecisionMode::NativeFloat64, PrecisionMode::DoubleSingleEmulation, PrecisionMode::NativeFloat32}) {
			const auto s = precision_compilation_status(pm);
			if (s.active) {
				return s;
			}
		}
		return PrecisionCompilationStatus{};
	}

	[[nodiscard]] bool is_precision_failed(PrecisionMode mode) const noexcept {
		const PrecisionMode effective = effective_gpu_precision(mode, context_.supports_fp64());
		return (failed_precision_mask_.load(std::memory_order_acquire) & precision_mask_bit(effective)) != 0U;
	}

	[[nodiscard]] VulkanComputeExecutor::SpecializationState specialization_state(PrecisionMode mode) const noexcept {
		const PrecisionMode effective = effective_gpu_precision(mode, context_.supports_fp64());
		const VulkanComputeExecutor* slot = (effective == PrecisionMode::NativeFloat64)
			? gpu_executor_.get()
			: ((effective == PrecisionMode::NativeFloat32) ? fp32_gpu_executor_.get() : ds_gpu_executor_.get());
		if (slot == nullptr || !slot->is_ready()) {
			return VulkanComputeExecutor::SpecializationState::GenericFallback;
		}
		return slot->specialization_state();
	}

	[[nodiscard]] uint32_t specialized_pipeline_count(PrecisionMode mode) const noexcept {
		const PrecisionMode effective = effective_gpu_precision(mode, context_.supports_fp64());
		const VulkanComputeExecutor* slot = (effective == PrecisionMode::NativeFloat64)
			? gpu_executor_.get()
			: ((effective == PrecisionMode::NativeFloat32) ? fp32_gpu_executor_.get() : ds_gpu_executor_.get());
		if (slot == nullptr || !slot->is_ready()) {
			return 0U;
		}
		return slot->specialized_pipeline_count();
	}

	[[nodiscard]] bool render_capture(const GpuCameraPushConstants& camera_constants, std::span<const GpuBodyData> requested_bodies, std::vector<GpuPixelOutput>& output, const ComplexSceneGpuData* complex_scene = nullptr) {
		const std::vector<GpuBodyData> guarded_storage = guarded_bodies(requested_bodies);
		const std::span<const GpuBodyData> bodies(guarded_storage);
		const size_t pixel_count = static_cast<size_t>(camera_constants.screen_width) * static_cast<size_t>(camera_constants.screen_height);
		if (pixel_count == 0) {
			return false;
		}

		try {
			output.assign(pixel_count, GpuPixelOutput{});
		} catch (const std::exception& ex) {
			Core::log_error(std::string("Capture frame buffer allocation failed: ") + ex.what());
			return false;
		}

		ComplexSceneGpuData fallback_complex;
		const ComplexSceneGpuData* active_complex = complex_scene;
		if (active_complex != nullptr) {
			std::lock_guard<std::mutex> cl_lock(cached_complex_mutex_);
			cached_complex_scene_ = *active_complex;
		} else {
			std::lock_guard<std::mutex> cl_lock(cached_complex_mutex_);
			if (!cached_complex_scene_.empty()) {
				fallback_complex = cached_complex_scene_;
				active_complex = &fallback_complex;
			}
		}

		try {
			await_earth_textures(bodies);
			if (camera_constants.sky.enabled != 0U && camera_constants.sky_background_source == 0U && camera_constants.sky_cache_enabled != 0U && camera_constants.sky.dynamic_motion == 0U) {
				static_cast<void>(ProceduralSkyCache::instance().await(camera_constants.sky.to_settings(), camera_constants.sky_cache_resolution, std::chrono::seconds(30)));
			} else if (camera_constants.sky.enabled != 0U && camera_constants.sky_background_source != 0U) {
				static_cast<void>(Optics::SkyPanoramaLoader::instance().await(
					static_cast<Optics::SkyPanoramaId>(camera_constants.sky_panorama_id),
					static_cast<Optics::SkyPanoramaQuality>(camera_constants.sky_panorama_quality),
					std::chrono::seconds(30)
				));
			}
			return execute_frame(camera_constants, output, bodies, true, 0U, camera_constants.screen_height, nullptr, nullptr, nullptr, active_complex).completed;
		} catch (const std::exception& ex) {
			Core::log_error(std::string("Capture render failed: ") + ex.what());
		} catch (...) {
			Core::log_error("Capture render failed with an unknown error.");
		}
		return false;
	}

	[[nodiscard]] bool render_capture_band(
		const GpuCameraPushConstants& camera_constants,
		std::span<const GpuBodyData> requested_bodies,
		uint32_t first_row,
		uint32_t row_count,
		std::vector<GpuPixelOutput>& output,
		const std::atomic<bool>* cancel,
		const ComplexSceneGpuData* complex_scene = nullptr
	) {
		const std::vector<GpuBodyData> guarded_storage = guarded_bodies(requested_bodies);
		const std::span<const GpuBodyData> bodies(guarded_storage);
		const uint32_t width = camera_constants.screen_width;
		const uint32_t height = camera_constants.screen_height;
		if (width == 0U || height == 0U || row_count == 0U || first_row >= height) {
			return false;
		}
		const uint32_t rows = std::min(row_count, height - first_row);
		const size_t pixel_count = static_cast<size_t>(width) * static_cast<size_t>(rows);

		try {
			output.resize(pixel_count);
		} catch (const std::exception& ex) {
			Core::log_error(std::string("Capture band allocation failed: ") + ex.what());
			return false;
		}

		GpuCameraPushConstants band_constants = camera_constants;
		band_constants.dispatch_row_offset = first_row;
		band_constants.dispatch_row_count = rows;

		ComplexSceneGpuData fallback_complex;
		const ComplexSceneGpuData* active_complex = complex_scene;
		if (active_complex != nullptr) {
			std::lock_guard<std::mutex> cl_lock(cached_complex_mutex_);
			cached_complex_scene_ = *active_complex;
		} else {
			std::lock_guard<std::mutex> cl_lock(cached_complex_mutex_);
			if (!cached_complex_scene_.empty()) {
				fallback_complex = cached_complex_scene_;
				active_complex = &fallback_complex;
			}
		}

		try {
			await_earth_textures(bodies);
			if (band_constants.sky.enabled != 0U && band_constants.sky_background_source == 0U && band_constants.sky_cache_enabled != 0U && band_constants.sky.dynamic_motion == 0U) {
				static_cast<void>(ProceduralSkyCache::instance().await(band_constants.sky.to_settings(), band_constants.sky_cache_resolution, std::chrono::seconds(30)));
			} else if (band_constants.sky.enabled != 0U && band_constants.sky_background_source != 0U) {
				static_cast<void>(Optics::SkyPanoramaLoader::instance().await(
					static_cast<Optics::SkyPanoramaId>(band_constants.sky_panorama_id),
					static_cast<Optics::SkyPanoramaQuality>(band_constants.sky_panorama_quality),
					std::chrono::seconds(30)
				));
			}
			return execute_frame(band_constants, output, bodies, true, first_row, rows, nullptr, cancel, nullptr, active_complex).completed;
		} catch (const std::exception& ex) {
			Core::log_error(std::string("Capture band render failed: ") + ex.what());
		} catch (...) {
			Core::log_error("Capture band render failed with an unknown error.");
		}
		return false;
	}

	void dispatch(const GpuCameraPushConstants& camera_constants, std::span<const GpuBodyData> requested_bodies = {}, uint32_t total_enabled_bodies = 0, bool preserve_in_flight_render = false, const ComplexSceneGpuData* complex_scene = nullptr) {
		{
			std::lock_guard<std::mutex> cl_lock(cached_complex_mutex_);
			if (complex_scene != nullptr && !complex_scene->empty()) {
				if (cached_complex_scene_.empty() || cached_complex_scene_.version == 0U || cached_complex_scene_.version != complex_scene->version) {
					cached_complex_scene_ = *complex_scene;
				}
			} else if (!cached_complex_scene_.empty()) {
				cached_complex_scene_ = ComplexSceneGpuData{};
			}
		}
		if (config_.headless) {
			const std::vector<GpuBodyData> guarded_storage = guarded_bodies(requested_bodies);
			const std::span<const GpuBodyData> bodies(guarded_storage);
			GpuCameraPushConstants actual_constants = camera_constants;
			{
				std::lock_guard<std::mutex> lock(mutex_);
				actual_constants.projection_mode = static_cast<uint32_t>(config_.projection_mode);
			}

			const size_t total_pixels = static_cast<size_t>(actual_constants.screen_width) * static_cast<size_t>(actual_constants.screen_height);
			if (total_pixels == 0U) {
				return;
			}
			if (back_buffer_.size() != total_pixels) {
				back_buffer_.assign(total_pixels, GpuPixelOutput{});
			}

			bool bodies_patched_on_top = false;
			SoftwareComputeEngine::RenderStageStats headless_stage_stats{};
			FrameExecutionResult exec_result{};
			try {
				exec_result = execute_frame(actual_constants, back_buffer_, bodies, false, 0U, 0U, thread_pool_.get(), nullptr, &headless_stage_stats, complex_scene);
			} catch (const std::exception& ex) {
				Core::log_error(std::string("Headless render dispatch threw an exception, frame skipped: ") + ex.what());
				new_frame_ready_.store(true, std::memory_order_release);
				return;
			} catch (...) {
				Core::log_error("Headless render dispatch threw an unknown exception, frame skipped.");
				new_frame_ready_.store(true, std::memory_order_release);
				return;
			}
			const bool rendered_on_gpu = (exec_result.route == ExecutionRoute::VulkanGpu);
			const bool rendered_on_cluster = (exec_result.route == ExecutionRoute::DistributedCluster);
			const bool paused_for_compile = (exec_result.route == ExecutionRoute::SkippedForGpuCompile);
			uint64_t absorbed = 0;
			uint64_t celestial = 0;
			uint64_t disk_hits = 0;
			uint64_t saturated = 0;
			for (const auto& px : back_buffer_) {
				if ((px.status_flags & PixelFlags::HORIZON_ABSORBED) != 0U) ++absorbed;
				else if ((px.status_flags & PixelFlags::CELESTIAL_HIT) != 0U) ++celestial;
				if ((px.status_flags & PixelFlags::ACCRETION_DISK_HIT) != 0U) ++disk_hits;
				if ((px.status_flags & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U) ++saturated;
			}

			{
				std::lock_guard<std::mutex> lock(mutex_);
				std::swap(front_buffer_, back_buffer_);
				front_constants_ = actual_constants;
				rendered_width_ = actual_constants.screen_width;
				rendered_height_ = actual_constants.screen_height;
				telemetry_.total_pixels_processed = front_buffer_.size();
				telemetry_.horizon_pixels_absorbed = absorbed;
				telemetry_.celestial_pixels_hit = celestial;
				telemetry_.accretion_disk_pixels_hit = disk_hits;
				telemetry_.saturated_ray_pixels = saturated;
				telemetry_.used_gpu_path = rendered_on_gpu;
				telemetry_.paused_for_gpu_compile = paused_for_compile;
				telemetry_.bodies_patched_over_gpu_background = bodies_patched_on_top;
				telemetry_.bodies_rendered_on_gpu = rendered_on_gpu && !bodies.empty();
				telemetry_.used_cluster_path = rendered_on_cluster;
				telemetry_.used_multi_gpu_path = rendered_on_gpu && last_frame_used_multi_gpu_.load(std::memory_order_relaxed);
				telemetry_.multi_gpu_primary_ratio = primary_gpu_row_ratio_.load(std::memory_order_relaxed);
				telemetry_.multi_gpu_primary_ms = last_primary_band_ms_.load(std::memory_order_relaxed);
				telemetry_.multi_gpu_secondary_ms = last_secondary_band_ms_.load(std::memory_order_relaxed);
				telemetry_.cluster = cluster_extension_.last_frame_telemetry();
				telemetry_.bodies_sent_this_frame = static_cast<uint32_t>(bodies.size());
				telemetry_.bodies_total_enabled_this_frame = total_enabled_bodies;
				telemetry_.tile_prepass_skip_ms = static_cast<double>(headless_stage_stats.tile_prepass_skip_ns.load(std::memory_order_relaxed)) / 1.0e6;
				telemetry_.full_raytrace_tiles_ms = static_cast<double>(headless_stage_stats.full_trace_ns.load(std::memory_order_relaxed)) / 1.0e6;
				telemetry_.tile_prepass_skip_tile_count = headless_stage_stats.tile_prepass_skip_count.load(std::memory_order_relaxed);
				telemetry_.full_raytrace_tile_count = headless_stage_stats.full_trace_tile_count.load(std::memory_order_relaxed);
				telemetry_.body_tile_count = headless_stage_stats.body_tile_count.load(std::memory_order_relaxed);
				telemetry_.body_tile_total_count = headless_stage_stats.total_tile_count.load(std::memory_order_relaxed);
				const char* headless_route = paused_for_compile
					? "paused (compiling gpu shader)"
					: (rendered_on_cluster
						? "distributed cluster"
						: (rendered_on_gpu ? "vulkan compute" : "cpu headless"));
				const RenderTelemetrySnapshot headless_snap = build_render_telemetry_snapshot(actual_constants, &telemetry_);
				RenderDiagnostics::publish(actual_constants, bodies, headless_route, DispatchState::Completed, 0.0, &headless_snap);
				new_frame_ready_.store(true, std::memory_order_release);
			}
			return;
		}

		sanitize_bodies_into(requested_bodies, scratch_guarded_bodies_);
		{
			std::lock_guard<std::mutex> lock(mutex_);
			if (is_rendering_.load(std::memory_order_relaxed) && !preserve_in_flight_render) {
				cancel_render_.store(true, std::memory_order_relaxed);
			}
			pending_constants_ = camera_constants;
			pending_constants_.projection_mode = static_cast<uint32_t>(config_.projection_mode);
			pending_bodies_.swap(scratch_guarded_bodies_);
			if (complex_scene != nullptr && !complex_scene->empty()) {
				if (pending_complex_scene_.empty() || pending_complex_version_ == 0U || pending_complex_version_ != complex_scene->version) {
					pending_complex_scene_ = *complex_scene;
					pending_complex_version_ = complex_scene->version;
					pending_complex_dirty_ = true;
				}
			} else if (!pending_complex_scene_.empty()) {
				pending_complex_scene_ = ComplexSceneGpuData{};
				pending_complex_version_ = 0U;
				pending_complex_dirty_ = true;
			}
			pending_total_enabled_bodies_.store(total_enabled_bodies, std::memory_order_relaxed);
			request_pending_.store(true, std::memory_order_release);
		}
		cv_.notify_one();
	}
};

}
