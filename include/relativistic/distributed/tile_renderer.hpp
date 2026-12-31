#pragma once

#include "relativistic/distributed/cluster_node.hpp"
#include "relativistic/distributed/task_payloads.hpp"
#include "relativistic/distributed/worker_options.hpp"
#include "relativistic/distributed/compute_payloads.hpp"
#include "relativistic/distributed/gpu_nbody_executor.hpp"
#include "relativistic/render/gpu_types.hpp"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Relativistic::Render {

class VulkanContext;
class VulkanComputeExecutor;

}

namespace Relativistic::Distributed {

struct TileRendererConfiguration {
	WorkerBackend backend{WorkerBackend::Auto};
	int vulkan_device{-1};
	std::span<const uint32_t> embedded_shader{};
};

struct TileRenderOutcome {
	bool completed{false};
	bool cancelled{false};
	bool used_gpu{false};
	uint32_t execution_time_us{0};
	size_t pixel_count{0};
};

class TileRenderer {
private:
	TileRendererConfiguration configuration_;
	std::unique_ptr<Render::VulkanContext> context_;
	std::unique_ptr<Render::VulkanComputeExecutor> executor_;
	std::unique_ptr<Render::VulkanComputeExecutor> executor_fp32_;
	std::unique_ptr<Render::VulkanComputeExecutor> executor_ds_;
	std::unique_ptr<GpuNBodyExecutor> nbody_executor_{};
	std::atomic<bool> gpu_ready_{false};
	std::mutex gpu_mutex_;
	std::vector<Render::GpuBodyGpuLayout> gpu_layouts_;
	std::vector<Render::GpuPixelOutput> gpu_output_;

	[[nodiscard]] bool render_on_gpu(
		const Render::GpuCameraPushConstants& constants,
		std::span<const Render::GpuBodyData> bodies,
		std::span<Render::GpuPixelOutput> pixels,
		const std::atomic<bool>* cancel
	) noexcept;

public:
	explicit TileRenderer(const TileRendererConfiguration& configuration);
	~TileRenderer();

	TileRenderer(const TileRenderer&) = delete;
	TileRenderer& operator=(const TileRenderer&) = delete;
	TileRenderer(TileRenderer&&) = delete;
	TileRenderer& operator=(TileRenderer&&) = delete;

	using InitProgressCallback = std::function<void(float, std::string_view, std::string_view)>;

	[[nodiscard]] bool initialize(const InitProgressCallback& progress = {}, const std::atomic<bool>* cancel = nullptr);

	[[nodiscard]] bool gpu_available() const noexcept {
		return gpu_ready_.load(std::memory_order_acquire);
	}

	[[nodiscard]] LocalGpuInfo gpu_info() const noexcept;

	[[nodiscard]] std::string gpu_description() const;

	[[nodiscard]] TileRenderOutcome render(
		const RenderTileTaskPayload& task,
		std::span<const Render::GpuBodyData> bodies,
		std::span<Render::GpuPixelOutput> pixels,
		const std::atomic<bool>* cancel
	) noexcept;

	[[nodiscard]] bool evaluate_nbody_rows(
		std::span<const NBodyBodyState> bodies,
		uint32_t first_row,
		uint32_t row_count,
		uint32_t phase,
		double gravitational_constant,
		double speed_of_light,
		std::span<NBodyRowResult> output
	) noexcept;
};

}
