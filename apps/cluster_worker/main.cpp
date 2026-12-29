#include "relativistic/core/engine_log.hpp"
#include "relativistic/distributed/cluster_config.hpp"
#include "relativistic/distributed/cluster_orchestrator.hpp"
#include "relativistic/distributed/slurm_interface.hpp"
#include "relativistic/distributed/tile_renderer.hpp"
#include "relativistic/distributed/worker_options.hpp"
#include "relativistic/distributed/worker_service.hpp"
#include "relativistic/render/geodesic_compute_pipeline.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/vulkan/vulkan_compute_executor.hpp"
#include "relativistic/render/vulkan/vulkan_context.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

#include "relativistic/render/embedded_shaders.hpp"

namespace {
	std::atomic<bool> global_stop_flag{false};

	void handle_signal(int signal_code) {
		if (signal_code == SIGINT || signal_code == SIGTERM) {
			global_stop_flag.store(true, std::memory_order_relaxed);
		}
	}
}

int main(int argc, char** argv) {
	using namespace Relativistic::Distributed;
	WorkerOptions options{};
	std::string error_message;

	if (!parse_worker_options(argc, argv, options, error_message)) {
		std::cerr << "Error: " << error_message << "\n";
		print_worker_usage(std::cerr);
		return 1;
	}

	if (options.show_help) {
		print_worker_usage(std::cout);
		return 0;
	}
	if (options.show_version) {
		std::cout << "Relativistic Engine Cluster Worker - Version 1.0.0\n";
		return 0;
	}

{
		Relativistic::Render::VulkanContext probe_ctx;
		probe_ctx.set_preferred_device_index(options.vulkan_device);
		if (probe_ctx.initialize(true, true) && probe_ctx.has_compute_device()) {
			if (probe_ctx.supports_fp64()) {
				options.embedded_tile_shader = Relativistic::Render::embedded_cluster_tile_tracer_fp64();
			}
			if (options.embedded_tile_shader.empty()) {
				options.embedded_tile_shader = Relativistic::Render::embedded_cluster_tile_tracer_ds();
			}
			probe_ctx.shutdown();
		}
		if (options.embedded_tile_shader.empty()) {
			options.embedded_tile_shader = Relativistic::Render::embedded_cluster_tile_tracer_ds();
			if (options.embedded_tile_shader.empty()) {
				options.embedded_tile_shader = Relativistic::Render::embedded_cluster_tile_tracer_fp64();
			}
		}
	}

	std::signal(SIGINT, handle_signal);
	std::signal(SIGTERM, handle_signal);

	if (options.slurm_mode && options.slurm_rank == 0U) {
		ClusterConfiguration config{};
		if (!options.cluster_config_path.empty()) {
			config.load_from_file(options.cluster_config_path);
		}
		config.cluster.enabled = true;
		config.cluster.node_role = ClusterNodeRole::Master;
		config.cluster.listen_port = options.listen_port;
		if (options.has_auth_token) {
			config.security.cluster_shared_token = options.auth_token;
			config.security.has_shared_token = true;
		}
		std::string slurm_err;
		static_cast<void>(SlurmInterface::populate_master_configuration(config, slurm_err));
		ClusterOrchestrator master(config);
		TileRendererConfiguration tile_config{};
		tile_config.backend = options.backend;
		tile_config.vulkan_device = options.vulkan_device;
		tile_config.embedded_shader = options.embedded_tile_shader;
		auto local_renderer = std::make_unique<TileRenderer>(tile_config);
		auto batch_ctx = std::make_unique<Relativistic::Render::VulkanContext>();
		auto batch_exec = std::make_unique<Relativistic::Render::VulkanComputeExecutor>();
		auto batch_mutex = std::make_shared<std::mutex>();
		bool batch_gpu_ready = false;
		if (options.backend != WorkerBackend::Cpu) {
			batch_ctx->set_preferred_device_index(options.vulkan_device);
			if (batch_ctx->initialize(true, true) && batch_ctx->has_compute_device()) {
				Relativistic::Render::VulkanComputeExecutor::ShaderSource src{};
				src.file_name = batch_ctx->supports_fp64() ? "cluster_tile_tracer_fp64.comp.spv" : "cluster_tile_tracer_ds.comp.spv";
				src.embedded = batch_ctx->supports_fp64() ? Relativistic::Render::embedded_cluster_tile_tracer_fp64() : Relativistic::Render::embedded_cluster_tile_tracer_ds();
				src.tile_dispatch = true;
				batch_gpu_ready = batch_exec->initialize(*batch_ctx, src);
			}
		}
		if (local_renderer->initialize()) {
			master.set_local_gpu_info(local_renderer->gpu_info());
			auto* renderer_ptr = local_renderer.get();
			auto* ctx_ptr = batch_ctx.get();
			auto* exec_ptr = batch_exec.get();
			master.set_local_tile_renderer([renderer_ptr, ctx_ptr, exec_ptr, batch_gpu_ready, batch_mutex](
				const Relativistic::Render::GpuCameraPushConstants& constants,
				std::span<const uint32_t> tiles,
				std::span<const Relativistic::Render::GpuBodyData> bodies,
				const TileCompletionSink& sink,
				const std::atomic<bool>* cancel
			) -> bool {
				if (tiles.empty()) {
					return true;
				}
				std::vector<uint32_t> sorted(tiles.begin(), tiles.end());
				std::sort(sorted.begin(), sorted.end());
				std::vector<uint32_t> fallback_tiles;
				const bool gpu_eligible = batch_gpu_ready
					&& exec_ptr->is_ready()
					&& Relativistic::Render::GeodesicComputePipeline::gpu_path_supported(constants, bodies.size(), ctx_ptr->supports_fp64());
				if (gpu_eligible) {
					std::vector<Relativistic::Render::GpuBodyGpuLayout> layouts;
					layouts.reserve(bodies.size());
					for (const auto& body : bodies) {
						if (std::isfinite(body.position[0]) && std::isfinite(body.position[1]) && std::isfinite(body.position[2]) && std::isfinite(body.radius) && std::isfinite(body.mass)) {
							layouts.push_back(Relativistic::Render::GpuBodyGpuLayout::from(body));
						}
					}
					const uint32_t columns = tile_grid_columns(constants.screen_width);
					std::vector<Relativistic::Render::GpuPixelOutput> rectangle;
					std::array<Relativistic::Render::GpuPixelOutput, kTilePixelCapacity> tile_pixels;
					size_t index = 0;
					while (index < sorted.size()) {
						if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) {
							return false;
						}
						size_t end = index + 1;
						while (end < sorted.size() && sorted[end] == sorted[end - 1] + 1U && (sorted[end] % columns) != 0U) {
							++end;
						}
						const std::span<const uint32_t> run(sorted.data() + index, end - index);
						bool dispatched = false;
						if (run.size() >= 3U) {
							std::lock_guard<std::mutex> lock(*batch_mutex);
							if (exec_ptr->is_ready()) {
								Relativistic::Render::GpuCameraPushConstants params = constants;
								params.interlace_mode = 0U;
								params.interlace_phase = 0U;
								params.dispatch_row_offset = 0U;
								params.dispatch_row_count = 0U;
								params.tile_origin_x = (run.front() % columns) * kTileEdgePixels;
								params.tile_origin_y = (run.front() / columns) * kTileEdgePixels;
								params.tile_extent_x = static_cast<uint32_t>(std::min<size_t>(run.size() * static_cast<size_t>(kTileEdgePixels), static_cast<size_t>(constants.screen_width - params.tile_origin_x)));
								params.tile_extent_y = std::min(kTileEdgePixels, constants.screen_height - params.tile_origin_y);
								if (exec_ptr->dispatch_tile_and_readback(params, rectangle, layouts)) {
									for (const uint32_t tile : run) {
										const auto geom = resolve_tile_geometry(tile, constants.screen_width, constants.screen_height);
										if (!geom.has_value()) {
											return false;
										}
										const uint32_t col_off = geom->origin_x - params.tile_origin_x;
										for (uint32_t row = 0; row < geom->height; ++row) {
											std::copy_n(rectangle.data() + static_cast<size_t>(row) * static_cast<size_t>(params.tile_extent_x) + col_off, geom->width, tile_pixels.data() + static_cast<size_t>(row) * static_cast<size_t>(geom->width));
										}
										sink(tile, std::span<const Relativistic::Render::GpuPixelOutput>(tile_pixels.data(), geom->pixel_count()));
									}
									dispatched = true;
								}
							}
						}
						if (!dispatched) {
							fallback_tiles.insert(fallback_tiles.end(), run.begin(), run.end());
						}
						index = end;
					}
				} else {
					fallback_tiles = std::move(sorted);
				}
				std::vector<Relativistic::Render::GpuPixelOutput> pixels;
				for (uint32_t tile : fallback_tiles) {
					if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) return false;
					const auto geom = resolve_tile_geometry(tile, constants.screen_width, constants.screen_height);
					if (!geom.has_value()) return false;
					const auto header = make_render_tile_task_header(tile, constants.screen_width, constants.screen_height, 0U, 0U, TileCompressionMode::DirectRaw);
					if (!header.has_value()) return false;
					RenderTileTaskPayload task{};
					task.camera_constants = constants;
					task.header = *header;
					pixels.resize(geom->pixel_count());
					auto outcome = renderer_ptr->render(task, bodies, pixels, cancel);
					if (!outcome.completed) {
						return false;
					}
					sink(tile, pixels);
				}
				return true;
			});
			master.set_local_nbody_evaluator([renderer_ptr](
				std::span<const NBodyBodyState> bodies,
				uint32_t first_row,
				uint32_t row_count,
				uint32_t phase,
				double g,
				double c,
				std::span<NBodyRowResult> output
			) -> bool {
				return renderer_ptr->evaluate_nbody_rows(bodies, first_row, row_count, phase, g, c, output);
			});
		}
		if (!master.start()) {
			std::cerr << "Fatal: Failed to start cluster master on rank 0: " << master.last_error() << "\n";
			return 1;
		}
		std::cout << "Relativistic Engine Cluster Master operational on Slurm rank 0.\n";
		while (!global_stop_flag.load(std::memory_order_relaxed)) {
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		}
		master.clear_local_tile_renderer();
		master.clear_local_nbody_evaluator();
		master.shutdown();
		std::cout << "\nCluster Master stopped gracefully.\n";
		return 0;
	}

	ClusterWorkerService worker(options);
	worker.bind_stop_flag(&global_stop_flag);

	if (!worker.start()) {
		std::cerr << "Fatal: Failed to start the cluster worker service.\n";
		std::cerr << "Reason: " << worker.last_error() << "\n";
		return 1;
	}

	std::cout << "Relativistic Engine Cluster Worker operational.\n"
	          << "  Node name:      " << (options.node_name.empty() ? "(default)" : options.node_name) << "\n"
	          << "  Cluster name:   " << options.cluster_name << "\n"
	          << "  Threads:        " << (options.thread_count == 0U ? std::thread::hardware_concurrency() : options.thread_count) << "\n"
	          << "  Backend:        " << (options.backend == WorkerBackend::Gpu ? "GPU" : (options.backend == WorkerBackend::Cpu ? "CPU" : "Auto")) << "\n"
	          << "  Listening port: " << (options.listen_enabled ? std::to_string(options.listen_port) : "Disabled") << "\n"
	          << "  Master target:  " << (options.has_master() ? (options.master_host + ":" + std::to_string(options.master_port)) : "Listening for inbound master connections") << "\n"
	          << "  Discovery:      " << (options.discovery_enabled ? "Enabled" : "Disabled") << "\n\n";

	worker.run();

	const WorkerStatistics stats = worker.statistics();
	std::cout << "\nWorker stopped gracefully.\n"
	          << "Sessions served: " << stats.sessions_accepted << "\n"
	          << "Tiles completed: " << stats.tiles_completed << " (GPU: " << stats.tiles_on_gpu << ", CPU: " << stats.tiles_on_cpu << ")\n"
	          << "Tiles cancelled: " << stats.tiles_cancelled << "\n";

	return 0;
}
