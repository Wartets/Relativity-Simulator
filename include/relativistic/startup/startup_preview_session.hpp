#pragma once

#include "relativistic/startup/application_info.hpp"
#include "relativistic/startup/platform_bootstrap.hpp"
#include "relativistic/startup/startup_progress.hpp"
#include "relativistic/startup/startup_window.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace Relativistic::Startup {

struct StartupPreviewOptions {
	double speed{1.0};
	double hold_seconds{1.5};
	double compile_seconds{4.0};
	bool simulate_failure{false};
	bool show_help{false};
};

class StartupPreviewSession {
private:
	struct Step {
		StartupRange range;
		std::vector<std::string_view> details;
		double seconds;
	};

	static constexpr size_t kRenderBackendStepIndex = 5;
	static constexpr double kFailureHoldSeconds = 6.0;

	[[nodiscard]] static double parse_positive(const char* text, double fallback) noexcept {
		char* end = nullptr;
		const double value = std::strtod(text, &end);
		return (end != text && value > 0.0) ? value : fallback;
	}

	[[nodiscard]] static std::vector<Step> build_steps() {
		namespace Stage = StartupStage;
		return {
			{Stage::Runtime, {"Initializing process environment", "8 logical processors detected"}, 0.45},
			{Stage::Settings, {"Reading user settings from config/user_settings.cfg", "User settings validated (format version 5)"}, 0.45},
			{Stage::Simulation, {"Creating simulation orchestrator and command queues", "Restoring performance profiler history", "Launching deterministic simulation thread"}, 0.65},
			{Stage::WindowSystem, {"Initializing GLFW display backend", "Creating primary simulation window"}, 0.45},
			{Stage::GraphicsContext, {"Creating OpenGL 3.3 core context", "Initializing Dear ImGui and ImPlot platform backends"}, 0.55},
			{Stage::RenderBackend, {
				"Creating Vulkan 1.2 instance and enumerating compute devices",
				"Selected compute device: Preview Device",
				"Creating logical device, compute queue, and command pool",
				"Validating pipeline cache from disk (1536 KiB)"
			}, 0.9},
			{Stage::Interface, {"Creating capture studio and scenario manager", "Restoring workspace layout and physical constants"}, 0.6},
			{Stage::Content, {"Loading scenario scenarios/schwarzschild.yaml", "Synchronizing N-body accelerations and camera frame"}, 0.55},
			{Stage::Finalize, {"Verifying simulation state", "Revealing main workspace"}, 0.35}
		};
	}

	static void pause_for(StartupProgress& progress, double seconds, double speed) {
		const auto end = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(seconds / speed));
		while (std::chrono::steady_clock::now() < end) {
			progress.throw_if_cancelled();
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
	}

	static void pause_for_compilation(StartupProgress& progress, double seconds, double speed) {
		const auto end = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(seconds / speed));
		while (std::chrono::steady_clock::now() < end && !progress.skip_gpu_requested()) {
			progress.throw_if_cancelled();
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
	}

	[[nodiscard]] static bool simulate_shader_compilation(StartupProgress& progress, const StartupPreviewOptions& options) {
		struct ShaderTarget {
			std::string_view name;
			double weight;
		};

		static constexpr ShaderTarget kTargets[] = {
			{"geodesic_tracer_fp64.comp", 0.34},
			{"geodesic_tracer_fp32.comp", 0.16},
			{"cluster_tile_tracer_fp64.comp", 0.24},
			{"cluster_tile_tracer_fp32.comp", 0.14},
			{"nbody_accel_fp64.comp", 0.12}
		};

		static constexpr std::string_view kStages[] = {
			"Acquiring embedded SPIR-V binary and verifying magic header",
			"Auditing SPIR-V capabilities (Shader, Float64, ScalarBlockLayout)",
			"Creating Vulkan shader module (vkCreateShaderModule)",
			"Resolving descriptor set layouts and push-constant ranges",
			"Querying device pipeline cache for matching PSO signature",
			"Lowering SPIR-V to driver IR and folding 16x16 specialization",
			"Allocating FP64 registers and generating target GPU ISA",
			"Finalizing compute pipeline (vkCreateComputePipelines)"
		};

		constexpr uint32_t kTargetCount = static_cast<uint32_t>(sizeof(kTargets) / sizeof(kTargets[0]));
		constexpr uint32_t kStageCount = static_cast<uint32_t>(sizeof(kStages) / sizeof(kStages[0]));

		progress.begin_subtask("shader.queue", "Shader pipeline queue", "Preparing Vulkan compute shader modules", kTargetCount);
		progress.begin_subtask("shader.compiler", "SPIR-V and driver compiler", "Initializing shader compiler frontend", kStageCount);
		progress.begin_subtask("shader.cache", "Pipeline cache synchronization", "Tracking driver PSO cache entries", kTargetCount);

		const auto compile_start = std::chrono::steady_clock::now();
		double accumulated_weight = 0.0;

		for (uint32_t target_idx = 0; target_idx < kTargetCount; ++target_idx) {
			const ShaderTarget& target = kTargets[target_idx];
			const std::string module_label(target.name);
			progress.update_subtask(
				"shader.queue",
				static_cast<float>(target_idx) / static_cast<float>(kTargetCount),
				"Building module " + module_label,
				target_idx + 1,
				kTargetCount
			);

			for (uint32_t stage_idx = 0; stage_idx < kStageCount; ++stage_idx) {
				progress.throw_if_cancelled();
				if (progress.skip_gpu_requested()) {
					progress.complete_subtask("shader.queue", "GPU shader queue skipped; using CPU geodesic renderer");
					progress.complete_subtask("shader.compiler", "Shader compilation bypassed by user request");
					progress.complete_subtask("shader.cache", "Pipeline cache synchronization skipped");
					progress.set_compilation_state(false, 1.0f, "CPU fallback active");
					return true;
				}

				const double stage_fraction = static_cast<double>(stage_idx + 1) / static_cast<double>(kStageCount);
				const double total_fraction = accumulated_weight + target.weight * stage_fraction;
				const float overall_local = static_cast<float>(0.30 + 0.68 * total_fraction);
				const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - compile_start).count();

				progress.set_compilation_state(
					true,
					static_cast<float>(total_fraction),
					"Compiling Vulkan compute pipelines (" + std::to_string(target_idx + 1) + "/" + std::to_string(kTargetCount) + ")",
					elapsed,
					false,
					elapsed
				);
				progress.report(
					StartupStage::RenderBackend,
					overall_local,
					"Compiling Vulkan compute pipelines (" + std::to_string(target_idx + 1) + "/" + std::to_string(kTargetCount) + ")"
				);
				progress.update_subtask(
					"shader.compiler",
					static_cast<float>(stage_fraction),
					module_label + " \u00B7 " + std::string(kStages[stage_idx]),
					stage_idx + 1,
					kStageCount
				);

				if (options.simulate_failure && target_idx == 2 && stage_idx == 6) {
					progress.fail_subtask("shader.compiler", module_label + " \u00B7 ISA register allocation exceeded device limit");
					progress.fail("Simulated failure: compute pipeline compilation failed on selected device");
					return false;
				}

				pause_for_compilation(progress, (options.compile_seconds * target.weight) / static_cast<double>(kStageCount), options.speed);
			}

			accumulated_weight += target.weight;
			progress.update_subtask(
				"shader.cache",
				static_cast<float>(target_idx + 1) / static_cast<float>(kTargetCount),
				"Committed PSO for " + module_label,
				target_idx + 1,
				kTargetCount
			);
		}

		const double total_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - compile_start).count();
		progress.complete_subtask("shader.queue", "All 5 compute shader pipelines built");
		progress.complete_subtask("shader.compiler", "SPIR-V lowering and ISA generation complete");
		progress.complete_subtask("shader.cache", "Pipeline cache serialized to disk");
		progress.set_compilation_state(false, 1.0f, "All 5 compute shader pipelines built", total_elapsed, false, total_elapsed);
		return true;
	}

	[[nodiscard]] static bool run_sequence(StartupProgress& progress, const StartupPreviewOptions& options) {
		const std::vector<Step> steps = build_steps();
		for (size_t index = 0; index < steps.size(); ++index) {
			const Step& step = steps[index];
			const float count = static_cast<float>(step.details.size());
			const float range_span = (index == kRenderBackendStepIndex) ? 0.30f : 1.0f;
			for (size_t detail = 0; detail < step.details.size(); ++detail) {
				progress.throw_if_cancelled();
				progress.report(step.range, range_span * (static_cast<float>(detail) / count), step.details[detail]);
				pause_for(progress, step.seconds / static_cast<double>(step.details.size()), options.speed);
			}
			if (index == kRenderBackendStepIndex) {
				if (!simulate_shader_compilation(progress, options)) {
					return false;
				}
			}
		}
		progress.complete();
		return true;
	}

	static void hold_visible(StartupProgress& progress, double seconds) {
		const auto end = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(seconds));
		while (std::chrono::steady_clock::now() < end && !progress.cancel_requested()) {
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
		}
	}

public:
	static void print_usage(std::ostream& out = std::cout) {
		out << "Usage: startup_preview [options]\n"
		    << "  --speed <factor>      Playback speed multiplier (default 1.0)\n"
		    << "  --hold <seconds>      Time the completed window stays visible (default 1.5)\n"
		    << "  --compile <seconds>   Simulated driver compilation time (default 4.0)\n"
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
