#pragma once

#include "relativistic/render/vulkan/shader_catalog_manager.hpp"
#include "relativistic/render/vulkan/vulkan_context.hpp"
#include "relativistic/startup/application_info.hpp"
#include "relativistic/startup/platform_bootstrap.hpp"
#include "relativistic/startup/startup_progress.hpp"
#include "relativistic/startup/startup_sequence.hpp"
#include "relativistic/startup/startup_window.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <thread>

namespace Relativistic::Startup {

struct StartupPreviewOptions {
	double speed{1.0};
	double hold_seconds{1.5};
	double compile_seconds{2.5};
	bool simulate_failure{false};
	bool skip_setup{false};
	bool show_help{false};
};

class StartupPreviewSession {
private:
	static constexpr double kFailureHoldSeconds = 6.0;

	[[nodiscard]] static double parse_positive(const char* text, double fallback) noexcept {
		char* end = nullptr;
		const double value = std::strtod(text, &end);
		return (end != text && value > 0.0) ? value : fallback;
	}

	static void pause_for(StartupProgress& progress, double seconds, double speed) {
		const auto end = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(seconds / speed));
		while (std::chrono::steady_clock::now() < end) {
			progress.pump();
			progress.throw_if_cancelled();
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
	}

	static void run_stage_steps(StartupProgress& progress, std::span<const StartupSequence::StageStep> steps, double stage_seconds, double speed) {
		if (steps.empty()) return;
		const double step_duration = stage_seconds / static_cast<double>(steps.size());
		for (const auto& step : steps) {
			progress.throw_if_cancelled();
			progress.report(step.range, step.local_fraction, step.detail);
			pause_for(progress, step_duration, speed);
		}
	}

	[[nodiscard]] static bool simulate_render_backend(StartupProgress& progress, const StartupPreviewOptions& options) {
		progress.report(StartupStage::RenderBackend, 0.0f, "Creating the ray-tracing viewport and GPU compute pipeline...");
		pause_for(progress, 0.25, options.speed);

		Render::VulkanContext probe_context;
		static_cast<void>(probe_context.initialize(true, true, false));
		Render::ShaderCatalogManager catalog;
		catalog.scan(&probe_context, Render::PrecisionMode::NativeFloat64, Render::ShaderOptimizationLevel::MaxPerformance);
		const StartupCatalogSummary summary = catalog.build_startup_summary(probe_context);

		StartupShaderSelection chosen{};
		chosen.use_cpu_only = !summary.vulkan_available;
		chosen.precision_mode = summary.supports_fp64 ? 0U : 1U;
		chosen.opt_level = 2U;

		if (!options.skip_setup) {
			progress.set_default_shader_selection(chosen);
			progress.set_catalog_summary(summary);
			chosen = progress.await_startup_shader_selection(progress.is_interactive_window_open());
		}

		if (chosen.use_cpu_only || !summary.vulkan_available) {
			progress.report(StartupStage::RenderBackend, 1.0f, "Vulkan compute skipped, CPU SIMD renderer active");
			pause_for(progress, 0.25, options.speed);
			return true;
		}

		std::vector<Render::PrecisionMode> target_precisions;
		if (chosen.compile_all_precisions) {
			if (summary.supports_fp64) {
				target_precisions.push_back(Render::PrecisionMode::NativeFloat64);
			}
			target_precisions.push_back(Render::PrecisionMode::DoubleSingleEmulation);
			target_precisions.push_back(Render::PrecisionMode::NativeFloat32);
		} else {
			target_precisions.push_back(static_cast<Render::PrecisionMode>(std::min<uint32_t>(chosen.precision_mode, 2U)));
		}

		for (size_t pi = 0; pi < target_precisions.size(); ++pi) {
			const Render::PrecisionMode prec = target_precisions[pi];
			const std::string shader_name = Render::ShaderCatalogManager::shader_name_for_precision(prec);

			progress.begin_subtask("shader.spirv", "SPIR-V modules & descriptor layouts", "Locating " + shader_name, 3);
			progress.report(StartupStage::RenderBackend, 0.10f, "Loading compute shader bytecode (" + shader_name + ")");
			pause_for(progress, 0.15, options.speed);

			progress.update_subtask("shader.spirv", 0.33f, "Creating VkShaderModule", 1, 3);
			pause_for(progress, 0.14, options.speed);

			progress.update_subtask("shader.spirv", 0.66f, "Creating descriptor set layout and pipeline layout", 2, 3);
			pause_for(progress, 0.14, options.speed);
			progress.complete_subtask("shader.spirv", "SPIR-V module and descriptor layout ready");

			progress.begin_subtask("shader.pipeline", "Vulkan compute pipeline compiler", "Preparing compute pipeline", 4);
			const auto compile_start = std::chrono::steady_clock::now();
			constexpr int kSlices = 15;
			for (int s = 1; s <= kSlices; ++s) {
				progress.throw_if_cancelled();
				const float frac = static_cast<float>(s) / static_cast<float>(kSlices);
				const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - compile_start).count();
				if (options.simulate_failure && s == 11) {
					progress.fail_subtask("shader.pipeline", shader_name + ": ISA register allocation exceeded device limit");
					progress.fail("Simulated failure: compute pipeline compilation failed on selected device");
					return false;
				}
				const std::string stage_label = "Compiling " + shader_name + " (driver compiling)";
				progress.set_compilation_state(true, frac, stage_label, elapsed, false, elapsed * 0.85);
				pause_for(progress, (options.compile_seconds / static_cast<double>(target_precisions.size())) / static_cast<double>(kSlices), options.speed);
			}
			const double total_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - compile_start).count();
			progress.set_compilation_state(false, 1.0f, "Compute pipeline compiled", total_elapsed, false, total_elapsed * 0.85);
			progress.complete_subtask("shader.pipeline", "Compute pipeline compiled");

			progress.begin_subtask("shader.cache", "Driver PSO cache & specialization", "Saving pipeline cache to disk", 1);
			pause_for(progress, 0.15, options.speed);
			progress.complete_subtask("shader.cache", "Pipeline cache synchronized");
		}

		progress.report(StartupStage::RenderBackend, 1.0f, "Vulkan compute offload ready");
		pause_for(progress, 0.15, options.speed);
		probe_context.shutdown();
		return true;
	}

	[[nodiscard]] static bool run_sequence(StartupProgress& progress, const StartupPreviewOptions& options) {
		run_stage_steps(progress, StartupSequence::kRuntimeSteps, 0.40, options.speed);
		run_stage_steps(progress, StartupSequence::kSettingsSteps, 0.40, options.speed);
		run_stage_steps(progress, StartupSequence::kSimulationSteps, 0.55, options.speed);
		run_stage_steps(progress, StartupSequence::kWindowSystemSteps, 0.40, options.speed);
		run_stage_steps(progress, StartupSequence::kGraphicsContextSteps, 0.45, options.speed);

		if (!simulate_render_backend(progress, options)) {
			return false;
		}

		run_stage_steps(progress, StartupSequence::kInterfaceSteps, 0.70, options.speed);
		run_stage_steps(progress, StartupSequence::kContentSteps, 0.50, options.speed);
		run_stage_steps(progress, StartupSequence::kFinalizeSteps, 0.35, options.speed);
		progress.complete();
		return true;
	}

	static void hold_visible(StartupProgress& progress, double seconds) {
		const auto end = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(seconds));
		while (std::chrono::steady_clock::now() < end && !progress.cancel_requested()) {
			progress.pump();
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
		}
	}

public:
	static void print_usage(std::ostream& out = std::cout) {
		out << "Usage: startup_preview [options]\n"
		    << "  --speed <factor>      Playback speed multiplier (default 1.0)\n"
		    << "  --hold <seconds>      Time the completed window stays visible (default 1.5)\n"
		    << "  --compile <seconds>   Simulated driver compilation time (default 2.5)\n"
		    << "  --no-setup            Skip the interactive shader pipeline selection prompt\n"
		    << "  --fail                End the sequence with a simulated startup failure\n"
		    << "  --help, -h            Print this message\n";
	}

	[[nodiscard]] static StartupPreviewOptions parse_options(int argc, char* const* argv) {
		StartupPreviewOptions options;
		for (int i = 1; i < argc; ++i) {
			const std::string_view argument(argv[i]);
			if (argument == "--help" || argument == "-h") {
				options.show_help = true;
			} else if (argument == "--fail") {
				options.simulate_failure = true;
			} else if (argument == "--no-setup") {
				options.skip_setup = true;
			} else if (argument == "--speed" && i + 1 < argc) {
				options.speed = parse_positive(argv[++i], options.speed);
			} else if (argument == "--hold" && i + 1 < argc) {
				options.hold_seconds = parse_positive(argv[++i], options.hold_seconds);
			} else if (argument == "--compile" && i + 1 < argc) {
				options.compile_seconds = parse_positive(argv[++i], options.compile_seconds);
			}
		}
		return options;
	}

	[[nodiscard]] static int run(const StartupPreviewOptions& options) {
		StartupProgress progress;
		set_active_progress(&progress);
		StartupWindow window;
		if (!window.open(progress)) {
			set_active_progress(nullptr);
			PlatformBootstrap::show_fatal_error(ApplicationInfo::kProductName, "The startup window is not available on this platform.");
			return EXIT_FAILURE;
		}

		bool completed = false;
		try {
			completed = run_sequence(progress, options);
		} catch (const StartupCancelled&) {
			window.close();
			set_active_progress(nullptr);
			return 0;
		} catch (const std::exception& ex) {
			progress.fail(ex.what());
			completed = false;
		} catch (...) {
			progress.fail("Unknown startup preview failure.");
			completed = false;
		}

		hold_visible(progress, completed ? options.hold_seconds : kFailureHoldSeconds);
		set_active_progress(nullptr);
		window.close();
		return completed ? 0 : EXIT_FAILURE;
	}

	[[nodiscard]] static int run_from_cli(int argc, char* const* argv) {
		PlatformBootstrap::initialize();

		const StartupPreviewOptions options = parse_options(argc, argv);
		if (options.show_help) {
			print_usage();
			return 0;
		}
		return run(options);
	}
};

}
