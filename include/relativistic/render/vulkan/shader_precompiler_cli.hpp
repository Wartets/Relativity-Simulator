#pragma once

#include "relativistic/render/embedded_shaders.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/vulkan/shader_catalog_manager.hpp"
#include "relativistic/render/vulkan/vulkan_compute_executor.hpp"
#include "relativistic/render/vulkan/vulkan_context.hpp"
#include "relativistic/render/vulkan/vulkan_pipeline_cache.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <csignal>
#include <cstddef>
#include <span>
#include <utility>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Relativistic::Render {

class ShaderPrecompilerCli {
private:
	struct Options {
		std::string precision{"all"};
		std::string opt{"max"};
		bool include_tiles{false};
		bool include_nbody{false};
		std::string specialize{"none"};
		int device_index{-1};
		std::string archive_tag{};
		bool force{false};
		bool list_only{false};
		bool clean_only{false};
		bool show_help{false};
	};

	static std::atomic<bool>& abort_flag_slot() noexcept {
		static std::atomic<bool> flag{true};
		return flag;
	}

	static void signal_handler(int) noexcept {
		abort_flag_slot().store(false, std::memory_order_release);
	}

	static void print_help() {
		std::cout << "Shader Precompiler Options:\n"
		          << "  --precompile-shaders          Run headless Vulkan shader precompilation\n"
		          << "  --precision <fp64|ds|fp32|all> Target arithmetic precision (default: all)\n"
		          << "  --opt <dev|balanced|max|all>  Optimization level (default: max)\n"
		          << "  --include-tiles               Also compile cluster tile and prepass shaders\n"
		          << "  --include-nbody               Also compile nbody_accel_fp64\n"
		          << "  --specialize <none|preset|current> Specialization mode (default: none)\n"
		          << "  --device <index>              Target physical Vulkan device index\n"
		          << "  --archive-tag <tag>           Archive compiled shaders with tag\n"
		          << "  --force                       Overwrite existing archive tag\n"
		          << "  --list                        List shader catalog status without compiling\n"
		          << "  --clean                       Purge obsolete/corrupted caches and exit\n";
	}

	[[nodiscard]] static Options parse_options(int argc, char* const* argv) {
		Options o;
		for (int i = 1; i < argc; ++i) {
			const std::string_view arg(argv[i]);
			if (arg == "--precision" && i + 1 < argc) o.precision = argv[++i];
			else if (arg == "--opt" && i + 1 < argc) o.opt = argv[++i];
			else if (arg == "--include-tiles") o.include_tiles = true;
			else if (arg == "--include-nbody") o.include_nbody = true;
			else if (arg == "--specialize" && i + 1 < argc) o.specialize = argv[++i];
			else if (arg == "--device" && i + 1 < argc) o.device_index = static_cast<int>(std::strtol(argv[++i], nullptr, 10));
			else if (arg == "--archive-tag" && i + 1 < argc) o.archive_tag = argv[++i];
			else if (arg == "--force") o.force = true;
			else if (arg == "--list") o.list_only = true;
			else if (arg == "--clean") o.clean_only = true;
			else if (arg == "--help" || arg == "-?") o.show_help = true;
		}
		return o;
	}

	[[nodiscard]] static std::vector<PrecisionMode> resolve_precisions(std::string_view spec, const VulkanContext& ctx, bool& out_error) {
		out_error = false;
		std::vector<PrecisionMode> modes;
		if (spec == "fp64") {
			if (!ctx.supports_fp64()) {
				std::cerr << "[ERROR] Requested --precision fp64, but device '" << ctx.device_info().device_name << "' does not support shaderFloat64.\n";
				out_error = true;
				return modes;
			}
			modes.push_back(PrecisionMode::NativeFloat64);
		} else if (spec == "ds") {
			modes.push_back(PrecisionMode::DoubleSingleEmulation);
		} else if (spec == "fp32") {
			modes.push_back(PrecisionMode::NativeFloat32);
		} else if (spec == "all") {
			if (ctx.supports_fp64()) {
				modes.push_back(PrecisionMode::NativeFloat64);
			} else {
				std::cout << "[WARN] Device '" << ctx.device_info().device_name << "' lacks shaderFloat64; skipping FP64.\n";
			}
			modes.push_back(PrecisionMode::DoubleSingleEmulation);
			modes.push_back(PrecisionMode::NativeFloat32);
		} else {
			std::cerr << "[ERROR] Unknown --precision value: " << spec << "\n";
			out_error = true;
		}
		return modes;
	}

	[[nodiscard]] static std::vector<ShaderOptimizationLevel> resolve_opt_levels(std::string_view spec, bool& out_error) {
		out_error = false;
		std::vector<ShaderOptimizationLevel> levels;
		if (spec == "dev") levels.push_back(ShaderOptimizationLevel::DevFastCompile);
		else if (spec == "balanced") levels.push_back(ShaderOptimizationLevel::Balanced);
		else if (spec == "max") levels.push_back(ShaderOptimizationLevel::MaxPerformance);
		else if (spec == "all") {
			levels.push_back(ShaderOptimizationLevel::DevFastCompile);
			levels.push_back(ShaderOptimizationLevel::Balanced);
			levels.push_back(ShaderOptimizationLevel::MaxPerformance);
		} else {
			std::cerr << "[ERROR] Unknown --opt value: " << spec << "\n";
			out_error = true;
		}
		return levels;
	}

public:
	[[nodiscard]] static bool is_requested(int argc, char* const* argv) noexcept {
		for (int i = 1; i < argc; ++i) {
			if (std::string_view(argv[i]) == "--precompile-shaders") {
				return true;
			}
		}
		return false;
	}

	[[nodiscard]] static int run(int argc, char* const* argv) {
		const Options opts = parse_options(argc, argv);
		if (opts.show_help) {
			print_help();
			return 0;
		}

		abort_flag_slot().store(true, std::memory_order_release);
		std::signal(SIGINT, &ShaderPrecompilerCli::signal_handler);
		std::signal(SIGTERM, &ShaderPrecompilerCli::signal_handler);

		VulkanContext context;
		if (opts.device_index >= 0) {
			context.set_preferred_device_index(opts.device_index);
		}
		static_cast<void>(context.initialize(true, true, false));
		if (!context.has_compute_device()) {
			std::cerr << "[ERROR] No suitable Vulkan compute device found";
			if (opts.device_index >= 0) {
				std::cerr << " for --device " << opts.device_index;
			}
			std::cerr << ".\n";
			if (!context.probe_details().empty()) {
				std::cerr << "Detected devices:\n" << context.probe_details();
			}
			return EXIT_FAILURE;
		}

		std::cout << "Target Vulkan Device: " << context.device_info().device_name
		          << " (FP64: " << (context.supports_fp64() ? "yes" : "no") << ")\n";

		ShaderCatalogManager catalog;
		catalog.scan(&context, PrecisionMode::NativeFloat64, ShaderOptimizationLevel::MaxPerformance);

		if (opts.clean_only) {
			const size_t purged = catalog.purge_obsolete();
			const size_t trimmed = catalog.enforce_retention_limit(3U);
			std::cout << "Purged " << purged << " obsolete/corrupted entries and trimmed " << trimmed << " old archives.\n";
			return 0;
		}

		if (opts.list_only) {
			for (const auto& entry : catalog.entries()) {
				std::cout << "  [" << ShaderCatalogManager::precision_label(entry.precision)
				          << " | " << shader_optimization_level_label(entry.opt_level) << "] "
				          << entry.shader_name << " -> " << ShaderCatalogManager::status_label(entry.status)
				          << " (cold: " << entry.cold_compile_seconds << "s, warm: " << entry.warm_load_seconds << "s)\n";
			}
			return 0;
		}

		bool prec_err = false;
		bool opt_err = false;
		const auto precisions = resolve_precisions(opts.precision, context, prec_err);
		const auto opt_levels = resolve_opt_levels(opts.opt, opt_err);
		if (prec_err || opt_err) {
			return EXIT_FAILURE;
		}

		bool all_ok = true;
		for (PrecisionMode pm : precisions) {
			for (ShaderOptimizationLevel opt : opt_levels) {
				if (!abort_flag_slot().load(std::memory_order_acquire)) {
					std::cerr << "[WARN] Precompilation interrupted by signal.\n";
					return EXIT_FAILURE;
				}
				const std::string shader_name = ShaderCatalogManager::shader_name_for_precision(pm);
				std::span<const uint32_t> emb{};
				if (pm == PrecisionMode::NativeFloat64) emb = embedded_geodesic_tracer_fp64();
				else if (pm == PrecisionMode::DoubleSingleEmulation) emb = embedded_geodesic_tracer_ds();
				else emb = embedded_geodesic_tracer_fp32();

				std::cout << "Compiling " << shader_name << " [" << shader_optimization_level_label(opt) << "]...\n";
				VulkanComputeExecutor executor;
				VulkanComputeExecutor::ShaderSource src{};
				src.file_name = shader_name;
				src.embedded = emb;
				src.tile_dispatch = false;
				src.report_startup_progress = false;
				src.opt_level = opt;
				src.abort_flag = &abort_flag_slot();
				src.progress_callback = [](const VulkanPipelineCache::CompileProgress& p) {
					if (p.indeterminate) {
						std::cout << "\r  " << p.stage << " (" << p.elapsed_seconds << "s elapsed, " << p.cpu_seconds << "s CPU)   " << std::flush;
					} else {
						std::cout << "\r  " << static_cast<int>(p.fraction * 100.0f) << "% - " << p.stage << " (" << p.elapsed_seconds << "s)   " << std::flush;
					}
				};
				const bool ok = executor.initialize(context, src);
				std::cout << "\n";
				if (!ok) {
					std::cerr << "[ERROR] Failed to compile " << shader_name << ".\n";
					all_ok = false;
				} else {
					std::cout << "[OK] Compiled " << shader_name << ".\n";
					if (opts.specialize == "preset" || opts.specialize == "current") {
						const uint32_t spec_count = executor.precompile_specialization_presets(opts.specialize == "preset");
						std::cout << "  Precompiled " << spec_count << " specialized pipeline variant(s).\n";
					}
					if (pm == PrecisionMode::NativeFloat64 && abort_flag_slot().load(std::memory_order_acquire)) {
						const std::array<std::pair<const char*, std::span<const uint32_t>>, 3> variants{{
							{"geodesic_core_fp64.comp.spv", embedded_geodesic_core_fp64()},
							{"geodesic_extended_fp64.comp.spv", embedded_geodesic_extended_fp64()},
							{"geodesic_complex_fp64.comp.spv", embedded_geodesic_complex_fp64()}
						}};
						for (const auto& [var_name, var_emb] : variants) {
							if (!abort_flag_slot().load(std::memory_order_acquire)) break;
							VulkanComputeExecutor var_exec;
							VulkanComputeExecutor::ShaderSource var_src{};
							var_src.file_name = var_name;
							var_src.embedded = var_emb;
							var_src.tile_dispatch = false;
							var_src.report_startup_progress = false;
							var_src.opt_level = opt;
							var_src.abort_flag = &abort_flag_slot();
							if (var_exec.initialize(context, var_src)) {
								std::cout << "[OK] Compiled variant " << var_name << ".\n";
							} else {
								std::cerr << "[WARN] Variant " << var_name << " failed to compile.\n";
							}
						}
					} else if (pm == PrecisionMode::NativeFloat32 && abort_flag_slot().load(std::memory_order_acquire)) {
						const std::array<std::pair<const char*, std::span<const uint32_t>>, 3> variants{{
							{"geodesic_core_fp32.comp.spv", embedded_geodesic_core_fp32()},
							{"geodesic_extended_fp32.comp.spv", embedded_geodesic_extended_fp32()},
							{"geodesic_complex_fp32.comp.spv", embedded_geodesic_complex_fp32()}
						}};
						for (const auto& [var_name, var_emb] : variants) {
							if (!abort_flag_slot().load(std::memory_order_acquire)) break;
							VulkanComputeExecutor var_exec;
							VulkanComputeExecutor::ShaderSource var_src{};
							var_src.file_name = var_name;
							var_src.embedded = var_emb;
							var_src.tile_dispatch = false;
							var_src.report_startup_progress = false;
							var_src.opt_level = opt;
							var_src.abort_flag = &abort_flag_slot();
							if (var_exec.initialize(context, var_src)) {
								std::cout << "[OK] Compiled variant " << var_name << ".\n";
							} else {
								std::cerr << "[WARN] Variant " << var_name << " failed to compile.\n";
							}
						}
					} else if (pm == PrecisionMode::DoubleSingleEmulation && abort_flag_slot().load(std::memory_order_acquire)) {
						const std::array<std::pair<const char*, std::span<const uint32_t>>, 3> variants{{
							{"geodesic_core_ds.comp.spv", embedded_geodesic_core_ds()},
							{"geodesic_extended_ds.comp.spv", embedded_geodesic_extended_ds()},
							{"geodesic_complex_ds.comp.spv", embedded_geodesic_complex_ds()}
						}};
						for (const auto& [var_name, var_emb] : variants) {
							if (!abort_flag_slot().load(std::memory_order_acquire)) break;
							VulkanComputeExecutor var_exec;
							VulkanComputeExecutor::ShaderSource var_src{};
							var_src.file_name = var_name;
							var_src.embedded = var_emb;
							var_src.tile_dispatch = false;
							var_src.report_startup_progress = false;
							var_src.opt_level = opt;
							var_src.abort_flag = &abort_flag_slot();
							if (var_exec.initialize(context, var_src)) {
								std::cout << "[OK] Compiled variant " << var_name << ".\n";
							} else {
								std::cerr << "[WARN] Variant " << var_name << " failed to compile.\n";
							}
						}
					}
					if (!opts.archive_tag.empty()) {
						const auto archived = catalog.archive_current_shader(pm, opt, &context, opts.archive_tag, opts.force);
						if (archived.has_value()) {
							std::cout << "  Archived to " << archived->generic_string() << "\n";
						} else {
							std::cerr << "[WARN] Failed to archive " << shader_name << ".\n";
						}
					}
				}

				if (opts.include_tiles && abort_flag_slot().load(std::memory_order_acquire)) {
					const char* tile_name = (pm == PrecisionMode::NativeFloat64)
						? "cluster_tile_tracer_fp64.comp.spv"
						: ((pm == PrecisionMode::DoubleSingleEmulation) ? "cluster_tile_tracer_ds.comp.spv" : "cluster_tile_tracer_fp32.comp.spv");
					std::span<const uint32_t> tile_emb = (pm == PrecisionMode::NativeFloat64)
						? embedded_cluster_tile_tracer_fp64()
						: ((pm == PrecisionMode::DoubleSingleEmulation) ? embedded_cluster_tile_tracer_ds() : embedded_cluster_tile_tracer_fp32());
					VulkanComputeExecutor tile_exec;
					VulkanComputeExecutor::ShaderSource tile_src{};
					tile_src.file_name = tile_name;
					tile_src.embedded = tile_emb;
					tile_src.tile_dispatch = true;
					tile_src.report_startup_progress = false;
					tile_src.opt_level = opt;
					tile_src.abort_flag = &abort_flag_slot();
					if (!tile_exec.initialize(context, tile_src)) {
						std::cerr << "[WARN] Tile shader " << tile_name << " failed to compile.\n";
					} else {
						std::cout << "[OK] Compiled tile shader " << tile_name << ".\n";
					}
				}
			}
		}

		if (opts.include_tiles && abort_flag_slot().load(std::memory_order_acquire)) {
			if (const auto prepass_path = VulkanPipelineCache::find_named_spirv_path("tile_prepass.comp.spv")) {
				if (const auto prepass_spv = VulkanPipelineCache::load_spirv_bytecode(*prepass_path)) {
					std::cout << "[OK] Verified tile_prepass.comp.spv (" << prepass_spv->size() * sizeof(uint32_t) << " bytes).\n";
				}
			}
		}

		if (opts.include_nbody && abort_flag_slot().load(std::memory_order_acquire)) {
			const auto nbody_spv = embedded_nbody_accel_fp64();
			if (!nbody_spv.empty()) {
				std::cout << "[OK] Verified embedded nbody_accel_fp64 SPIR-V (" << nbody_spv.size() * sizeof(uint32_t) << " bytes).\n";
			}
		}

		if (!opts.archive_tag.empty()) {
			catalog.scan(&context, PrecisionMode::NativeFloat64, ShaderOptimizationLevel::MaxPerformance);
			static_cast<void>(catalog.enforce_retention_limit(3U));
		}

		context.shutdown();
		return all_ok ? 0 : EXIT_FAILURE;
	}
};

}
