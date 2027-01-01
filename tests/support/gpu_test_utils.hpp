#pragma once

#include "support/test_harness.hpp"
#include "relativistic/render/embedded_shaders.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/vulkan/shader_catalog_manager.hpp"
#include "relativistic/render/vulkan/vulkan_compute_executor.hpp"
#include "relativistic/render/vulkan/vulkan_context.hpp"
#include "relativistic/render/vulkan/vulkan_pipeline_cache.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Relativistic::Testing {

inline void log_gpu_progress(std::string_view message) {
	std::cout << "  [GPU] " << message << '\n' << std::flush;
}

[[nodiscard]] inline std::span<const uint32_t> embedded_shader_for(
	Render::PrecisionMode precision,
	bool tile_dispatch
) noexcept {
	if (tile_dispatch) {
		switch (precision) {
			case Render::PrecisionMode::NativeFloat64: return Render::embedded_cluster_tile_tracer_fp64();
			case Render::PrecisionMode::DoubleSingleEmulation: return Render::embedded_cluster_tile_tracer_ds();
			case Render::PrecisionMode::NativeFloat32: return Render::embedded_cluster_tile_tracer_fp32();
		}
		return {};
	}
	switch (precision) {
		case Render::PrecisionMode::NativeFloat64: return Render::embedded_geodesic_tracer_fp64();
		case Render::PrecisionMode::DoubleSingleEmulation: return Render::embedded_geodesic_tracer_ds();
		case Render::PrecisionMode::NativeFloat32: return Render::embedded_geodesic_tracer_fp32();
	}
	return {};
}

[[nodiscard]] inline std::string shader_filename_for(
	Render::PrecisionMode precision,
	bool tile_dispatch
) {
	if (!tile_dispatch) {
		return Render::ShaderCatalogManager::shader_name_for_precision(precision);
	}
	switch (precision) {
		case Render::PrecisionMode::NativeFloat64: return "cluster_tile_tracer_fp64.comp.spv";
		case Render::PrecisionMode::DoubleSingleEmulation: return "cluster_tile_tracer_ds.comp.spv";
		case Render::PrecisionMode::NativeFloat32: return "cluster_tile_tracer_fp32.comp.spv";
	}
	return "cluster_tile_tracer_fp64.comp.spv";
}

[[nodiscard]] inline bool is_shader_pso_cached(
	const Render::VulkanContext& context,
	std::string_view shader_name,
	Render::ShaderOptimizationLevel opt_level
) {
	if (!context.has_compute_device()) {
		return false;
	}
	return Render::VulkanPipelineCache::has_valid_cache(context.physical_device(), shader_name, opt_level);
}

inline void prepare_gpu_shader_cache(
	TestSuite& suite,
	const Render::VulkanContext& context,
	std::span<const Render::PrecisionMode> precisions,
	bool include_tiles,
	Render::ShaderOptimizationLevel opt_level = Render::ShaderOptimizationLevel::MaxPerformance
) {
	Render::VulkanPipelineCache::set_console_progress(true);
	if (!context.has_compute_device()) {
		log_gpu_progress("No Vulkan compute device available; GPU paths will fall back to CPU.");
		return;
	}

	const bool has_fp64 = context.supports_fp64();
	log_gpu_progress(
		"Device: " + context.device_info().device_name
		+ " | FP64: " + (has_fp64 ? "yes" : "no")
		+ " | Cache dir: " + Render::VulkanPipelineCache::resolve_cache_directory().generic_string()
	);

	struct WarmupTarget {
		Render::PrecisionMode precision;
		bool tile_dispatch;
		std::string shader_name;
	};
	std::vector<WarmupTarget> missing_targets;
	for (const Render::PrecisionMode pm : precisions) {
		if (pm == Render::PrecisionMode::NativeFloat64 && !has_fp64) {
			log_gpu_progress("Skipping NativeFloat64 shader check (shaderFloat64 not supported on this device).");
			continue;
		}
		for (const bool is_tile : {false, true}) {
			if (is_tile && !include_tiles) {
				continue;
			}
			const std::string shader_name = shader_filename_for(pm, is_tile);
			if (is_shader_pso_cached(context, shader_name, opt_level)) {
				log_gpu_progress("Cache hit for " + shader_name + " (already compiled for this GPU, skipping).");
			} else {
				missing_targets.push_back(WarmupTarget{pm, is_tile, shader_name});
			}
		}
	}

	if (missing_targets.empty()) {
		log_gpu_progress("All required GPU shader caches are already warm.");
		return;
	}

	for (size_t idx = 0; idx < missing_targets.size(); ++idx) {
		const auto& target = missing_targets[idx];
		log_gpu_progress(
			"[" + std::to_string(idx + 1) + "/" + std::to_string(missing_targets.size())
			+ "] Cold compile required for " + target.shader_name
			+ " [" + Render::shader_optimization_level_label(opt_level) + "]..."
		);
		const auto t0 = std::chrono::steady_clock::now();
		Render::VulkanComputeExecutor::ShaderSource src{};
		src.file_name = target.shader_name;
		src.embedded = embedded_shader_for(target.precision, target.tile_dispatch);
		src.tile_dispatch = target.tile_dispatch;
		src.report_startup_progress = false;
		src.opt_level = opt_level;
		std::string err_msg;
		const bool ok = Render::VulkanComputeExecutor::prewarm_shader_cache(context, src, &err_msg);
		const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		if (ok) {
			log_gpu_progress("Warmup complete for " + target.shader_name + " in " + format_number(elapsed, 3) + " s (cached for reuse).");
		} else {
			log_gpu_progress("Warmup failed for " + target.shader_name + ": " + err_msg);
		}
		suite.note("Pre-warmed " + target.shader_name + " in " + format_number(elapsed, 3) + " s");
	}
}

}
