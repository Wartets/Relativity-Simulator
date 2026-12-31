#include "relativistic/distributed/tile_renderer.hpp"
#include "relativistic/core/engine_log.hpp"
#include "relativistic/distributed/session_protocol.hpp"
#include "relativistic/render/embedded_shaders.hpp"
#include "relativistic/render/geodesic_compute_pipeline.hpp"
#include <algorithm>
#include <chrono>
#include <exception>

namespace Relativistic::Distributed {

TileRenderer::TileRenderer(const TileRendererConfiguration& configuration)
	: configuration_(configuration) {}

TileRenderer::~TileRenderer() {
	std::lock_guard<std::mutex> lock(gpu_mutex_);
	nbody_executor_.reset();
	executor_ds_.reset();
	executor_fp32_.reset();
	executor_.reset();
	context_.reset();
}

bool TileRenderer::initialize(const InitProgressCallback& progress, const std::atomic<bool>* cancel) {
	const auto report = [&](float frac, std::string_view stage, std::string_view detail) {
		if (progress) {
			progress(frac, stage, detail);
		}
	};
	const auto cancelled = [&]() noexcept {
		return cancel != nullptr && cancel->load(std::memory_order_relaxed);
	};

	if (configuration_.backend == WorkerBackend::Cpu) {
		report(1.0f, "CPU compute backend", "Skipping Vulkan GPU initialization (CPU-only mode)");
		return true;
	}
	try {
		if (cancelled()) {
			return false;
		}
		report(0.10f, "Probing Vulkan GPU", "Enumerating physical devices and compute queues...");
		auto context = std::make_unique<Render::VulkanContext>();
		context->set_preferred_device_index(configuration_.vulkan_device);
		static_cast<void>(context->initialize(true, true));
		if (cancelled()) {
			return false;
		}
		if (!context->has_compute_device()) {
			Core::log_warning("No Vulkan compute device with FP64 support is available for the tile renderer; tiles will run on the CPU.");
			report(1.0f, "CPU fallback active", "No compatible Vulkan compute GPU found; using CPU SIMD");
			return true;
		}
		auto executor = std::make_unique<Render::VulkanComputeExecutor>();
		Render::VulkanComputeExecutor::ShaderSource source{};
		const bool has_fp64 = context->supports_fp64();
		source.file_name = has_fp64 ? "cluster_tile_tracer_fp64.comp.spv" : "cluster_tile_tracer_ds.comp.spv";
		source.embedded = !configuration_.embedded_shader.empty()
			? configuration_.embedded_shader
			: (has_fp64 ? Render::embedded_cluster_tile_tracer_fp64() : Render::embedded_cluster_tile_tracer_ds());
		source.tile_dispatch = true;
		report(0.35f, "Compiling tile compute shader", std::string("Building ") + std::string(source.file_name) + " on " + context->device_info().device_name + " (first-time driver PSO compile may take a few seconds)...");
		if (!executor->initialize(*context, source)) {
			Core::log_warning("The tile compute pipeline could not be initialized; tiles will run on the CPU.");
			report(1.0f, "CPU fallback active", "Tile compute pipeline failed to compile; using CPU SIMD");
			return true;
		}
		if (cancelled()) {
			return false;
		}
		report(0.75f, "Initializing N-Body GPU shader", "Building nbody_accel_fp64.comp.spv compute pipeline...");
		auto nbody_executor = std::make_unique<GpuNBodyExecutor>();
		if (nbody_executor->initialize(*context)) {
			nbody_executor_ = std::move(nbody_executor);
		}
		if (cancelled()) {
			return false;
		}
		context_ = std::move(context);
		executor_ = std::move(executor);
		gpu_ready_.store(true, std::memory_order_release);
		report(1.0f, "Vulkan GPU ready", context_->device_info().device_name);
	} catch (const std::exception& ex) {
		Core::log_error(std::string("Tile renderer GPU initialization failed, continuing on the CPU: ") + ex.what());
		nbody_executor_.reset();
		executor_.reset();
		context_.reset();
		gpu_ready_.store(false, std::memory_order_release);
	}
	return true;
}

LocalGpuInfo TileRenderer::gpu_info() const noexcept {
	LocalGpuInfo info{};
	if (!gpu_available() || context_ == nullptr) {
		return info;
	}
	const Render::VulkanDeviceInfo& device = context_->device_info();
	info.has_vulkan_compute = true;
	info.has_fp64_support = context_->supports_fp64();
	info.vulkan_api_version = device.api_version;
	info.vendor_id = device.vendor_id;
	info.device_id = device.device_id;
	return info;
}

std::string TileRenderer::gpu_description() const {
	if (!gpu_available() || context_ == nullptr) {
		return "none";
	}
	return context_->device_info().device_name;
}

bool TileRenderer::render_on_gpu(
	const Render::GpuCameraPushConstants& constants,
	std::span<const Render::GpuBodyData> bodies,
	std::span<Render::GpuPixelOutput> pixels,
	const std::atomic<bool>* cancel
) noexcept {
	if (!gpu_available()) {
		return false;
	}
	const bool supports_fp64 = (context_ != nullptr) && context_->supports_fp64();
	if (!Render::GeodesicComputePipeline::gpu_path_supported(constants, bodies.size(), supports_fp64)) {
		return false;
	}
	std::unique_lock<std::mutex> lock(gpu_mutex_, std::defer_lock);
	if (configuration_.backend == WorkerBackend::Auto) {
		if (!lock.try_lock()) {
			return false;
		}
	} else {
		lock.lock();
	}
	if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) {
		return false;
	}
	try {
		Render::VulkanComputeExecutor* active_executor = executor_.get();
		const auto prec = static_cast<Render::PrecisionMode>(constants.precision_mode);
		if (prec == Render::PrecisionMode::NativeFloat32) {
			if (executor_fp32_ == nullptr) {
				auto exec = std::make_unique<Render::VulkanComputeExecutor>();
				Render::VulkanComputeExecutor::ShaderSource src{};
				src.file_name = "cluster_tile_tracer_fp32.comp.spv";
				src.embedded = Render::embedded_cluster_tile_tracer_fp32();
				src.tile_dispatch = true;
				if (!src.embedded.empty() && exec->initialize(*context_, src)) {
					executor_fp32_ = std::move(exec);
				}
			}
			if (executor_fp32_ != nullptr && executor_fp32_->is_ready()) {
				active_executor = executor_fp32_.get();
			}
		} else if (prec == Render::PrecisionMode::DoubleSingleEmulation && supports_fp64) {
			if (executor_ds_ == nullptr) {
				auto exec = std::make_unique<Render::VulkanComputeExecutor>();
				Render::VulkanComputeExecutor::ShaderSource src{};
				src.file_name = "cluster_tile_tracer_ds.comp.spv";
				src.embedded = Render::embedded_cluster_tile_tracer_ds();
				src.tile_dispatch = true;
				if (!src.embedded.empty() && exec->initialize(*context_, src)) {
					executor_ds_ = std::move(exec);
				}
			}
			if (executor_ds_ != nullptr && executor_ds_->is_ready()) {
				active_executor = executor_ds_.get();
			}
		}
		if (active_executor == nullptr || !active_executor->is_ready()) {
			if (executor_ == nullptr || !executor_->is_ready()) {
				gpu_ready_.store(false, std::memory_order_release);
			}
			return false;
		}
		gpu_layouts_.clear();
		gpu_layouts_.reserve(bodies.size());
		for (const Render::GpuBodyData& body : bodies) {
			gpu_layouts_.push_back(Render::GpuBodyGpuLayout::from(body));
		}
		if (!active_executor->dispatch_tile_and_readback(constants, gpu_output_, gpu_layouts_)) {
			if (!active_executor->is_ready()) {
				gpu_ready_.store(false, std::memory_order_release);
				Core::log_error("The GPU device was lost while rendering a tile; the worker continues on the CPU.");
			}
			return false;
		}
		if (gpu_output_.size() < pixels.size()) {
			return false;
		}
		std::copy_n(gpu_output_.begin(), pixels.size(), pixels.begin());
		return true;
	} catch (const std::exception& ex) {
		Core::log_error(std::string("GPU tile dispatch threw an exception: ") + ex.what());
		return false;
	} catch (...) {
		return false;
	}
}

TileRenderOutcome TileRenderer::render(
	const RenderTileTaskPayload& task,
	std::span<const Render::GpuBodyData> bodies,
	std::span<Render::GpuPixelOutput> pixels,
	const std::atomic<bool>* cancel
) noexcept {
	TileRenderOutcome outcome{};
	try {
		const auto started = std::chrono::steady_clock::now();
		const Render::GpuCameraPushConstants& source = task.camera_constants;
		const auto geometry = resolve_tile_geometry(task.header.tile_index, source.screen_width, source.screen_height);
		if (!geometry.has_value() || pixels.size() < geometry->pixel_count()) {
			return outcome;
		}
		const std::span<Render::GpuPixelOutput> output = pixels.first(geometry->pixel_count());
		outcome.pixel_count = output.size();

		Render::GpuCameraPushConstants constants = source;
		constants.interlace_mode = 0U;
		constants.interlace_phase = 0U;
		constants.dispatch_row_offset = 0U;
		constants.dispatch_row_count = 0U;
		if (task.header.lod_reduced_steps != 0U) {
			constants.lod_reduced_steps = task.header.lod_reduced_steps;
		}
		constants.tile_origin_x = geometry->origin_x;
		constants.tile_origin_y = geometry->origin_y;
		constants.tile_extent_x = geometry->width;
		constants.tile_extent_y = geometry->height;

		const bool force_cpu = configuration_.backend == WorkerBackend::Cpu || (task.header.flags & kTileTaskFlagForceCpu) != 0U;
		bool rendered = false;
		if (!force_cpu) {
			rendered = render_on_gpu(constants, bodies, output, cancel);
			outcome.used_gpu = rendered;
		}
		if (!rendered && !(cancel != nullptr && cancel->load(std::memory_order_relaxed))) {
			const Render::SoftwareComputeEngine::TileRegion region{geometry->origin_x, geometry->origin_y, geometry->width, geometry->height};
			rendered = Render::SoftwareComputeEngine::dispatch_tile(constants, region, output, bodies, cancel);
		}

		outcome.cancelled = cancel != nullptr && cancel->load(std::memory_order_relaxed);
		outcome.completed = rendered && !outcome.cancelled;
		const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count();
		outcome.execution_time_us = static_cast<uint32_t>(std::clamp<int64_t>(elapsed, 1, 0xFFFFFFFFLL));
	} catch (...) {
		outcome.completed = false;
	}
	return outcome;
}

bool TileRenderer::evaluate_nbody_rows(
	std::span<const NBodyBodyState> bodies,
	uint32_t first_row,
	uint32_t row_count,
	uint32_t phase,
	double gravitational_constant,
	double speed_of_light,
	std::span<NBodyRowResult> output
) noexcept {
	if (!gpu_available() || configuration_.backend == WorkerBackend::Cpu) {
		return false;
	}
	std::lock_guard<std::mutex> lock(gpu_mutex_);
	if (nbody_executor_ == nullptr || !nbody_executor_->is_ready()) {
		return false;
	}
	return nbody_executor_->evaluate(bodies, first_row, row_count, phase, gravitational_constant, speed_of_light, output);
}

}
