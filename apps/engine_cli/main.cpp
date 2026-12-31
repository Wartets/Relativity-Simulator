#include "relativistic/core/diagnostics/diagnostics_session.hpp"
#include "relativistic/core/engine_log.hpp"
#include "relativistic/core/system_console.hpp"
#include "relativistic/io/user_settings.hpp"
#include "relativistic/render/vulkan/shader_precompiler_cli.hpp"
#include "relativistic/orchestrator/command.hpp"
#include "relativistic/orchestrator/repl.hpp"
#include "relativistic/orchestrator/scene_diagnostics.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/startup/application_info.hpp"
#include "relativistic/startup/application_registration.hpp"
#include "relativistic/startup/machine_resource_coordinator.hpp"
#include "relativistic/startup/platform_bootstrap.hpp"
#include "relativistic/startup/single_instance_guard.hpp"
#include "relativistic/startup/startup_progress.hpp"
#include "relativistic/startup/startup_window.hpp"
#include "relativistic/ui/ui_manager.hpp"
#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <exception>
#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <algorithm>
#include <cctype>
#include <memory>
#include <string_view>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

extern "C" {
	__declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
	__declspec(dllexport) DWORD AmdPowerXpressRequestHighPerformance = 0x00000001;
}

#endif

namespace {

using SimulationHost = Relativistic::Orchestrator::SimulationOrchestrator<1024>;
using TerminalRepl = Relativistic::Orchestrator::MasterTerminalRepl<1024>;

struct CommandLineOptions {
	bool headless{false};
	bool skip_splash{false};
	bool show_help{false};
	bool show_version{false};
};

CommandLineOptions parse_command_line(int argc, char* argv[]) {
	CommandLineOptions options;
	for (int i = 1; i < argc; ++i) {
		const std::string_view argument(argv[i]);
		if (argument == "--headless" || argument == "-h") {
			options.headless = true;
		} else if (argument == "--no-splash") {
			options.skip_splash = true;
		} else if (argument == "--help" || argument == "-?") {
			options.show_help = true;
		} else if (argument == "--version") {
			options.show_version = true;
		}
	}
	return options;
}

void print_usage() {
	std::cout << "Usage: " << Relativistic::Startup::ApplicationInfo::kExecutableName << " [options]\n"
	          << "  --headless, -h         Run the simulation without a window and control it from the terminal\n"
	          << "  --no-splash            Do not display the startup window\n"
	          << "  --precompile-shaders   Run headless Vulkan shader precompilation CLI\n"
	          << "  --version              Print the application version\n"
	          << "  --help, -?             Print this message\n";
}

void print_version() {
	std::cout << Relativistic::Startup::ApplicationInfo::kProductName << " " << Relativistic::Startup::ApplicationInfo::kVersion << "\n";
}

void print_banner() {
	std::cout << "Relativistic Engine - Master Terminal Control Loop\n";
	std::cout << "Type 'help' for available commands, 'quit' to exit.\n\n";
}

std::string trim_console_line(const std::string& text) {
	const size_t first = text.find_first_not_of(" \t\r\n");
	if (first == std::string::npos) {
		return {};
	}
	const size_t last = text.find_last_not_of(" \t\r\n");
	return text.substr(first, last - first + 1);
}

std::string lowercase_console_line(std::string text) {
	std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return text;
}

void process_console_line(TerminalRepl& repl, const std::string& raw_line) {
	const std::string line = trim_console_line(raw_line);
	if (line.empty()) {
		return;
	}
	Relativistic::Core::Diagnostics::record_command("console> " + line);
	const std::string lowered = lowercase_console_line(line);
	if (lowered == "help" || lowered == "?") {
		repl.print_help();
		return;
	}
	if (lowered == "status") {
		repl.print_status();
		return;
	}
	if (lowered == "snapshot") {
		const std::string folder = Relativistic::Core::Diagnostics::CrashReporter::capture_snapshot("snapshot requested from the console");
		if (folder.empty()) {
			std::cout << "Error: the diagnostic snapshot could not be written\n";
		} else {
			std::cout << "OK: diagnostic snapshot written to " << folder << "\n";
		}
		return;
	}
	if (lowered == "journal") {
		std::cout << "Command journal:\n";
		std::cout.flush();
		Relativistic::Core::Diagnostics::ring_write(stdout, Relativistic::Core::Diagnostics::g_registry.commands, 64);
		std::cout << "Recent warnings and errors:\n";
		std::cout.flush();
		Relativistic::Core::Diagnostics::ring_write(stdout, Relativistic::Core::Diagnostics::g_registry.problems, 32);
		std::fflush(stdout);
		return;
	}
	Relativistic::Orchestrator::CommandResult result{};
	const bool ok = repl.execute_line(line, &result);
	Relativistic::Core::Diagnostics::record_command(std::string("console result: ") + (ok ? "accepted" : "rejected") + " (" + result.message + ")");
	if (!ok) {
		std::cout << "Error: " << result.message << "\n";
	} else if (result.message[0] != '\0') {
		std::cout << "OK: " << result.message << "\n";
	}
}

std::jthread start_simulation_thread(SimulationHost& orchestrator, bool publish_scene_snapshots = false) {
	return std::jthread([&orchestrator, publish_scene_snapshots](std::stop_token stop_token) {
		Relativistic::Core::Diagnostics::register_simulation_thread();
		auto last_time = std::chrono::steady_clock::now();
		auto last_scene_publish = std::chrono::steady_clock::time_point{};
		while (!stop_token.stop_requested() && orchestrator.is_running()) {
			Relativistic::Core::Diagnostics::count_simulation_heartbeat();
			try {
				const auto current_time = std::chrono::steady_clock::now();
				const auto elapsed_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(current_time - last_time).count();
				last_time = current_time;

				orchestrator.scheduler().add_real_time_nanoseconds(elapsed_ns);
				Relativistic::Core::Diagnostics::set_activity("simulation: processing commands");
				orchestrator.process_incoming_commands();

				if (!orchestrator.parameters().schematic_mode_enabled || orchestrator.parameters().schematic_allow_simulation) {
					Relativistic::Core::Diagnostics::set_activity("simulation: advancing physics");
					uint32_t ticks_this_iteration = 0;
					while (orchestrator.scheduler().can_advance_tick() && ticks_this_iteration < 200U) {
						if (orchestrator.scheduler().advance_tick()) {
							const double tick_dt = orchestrator.scheduler().tick_dt() * orchestrator.scheduler().warp_factor();
							orchestrator.advance_simulation(tick_dt);
						}
						++ticks_this_iteration;
					}
				}
			if (publish_scene_snapshots) {
					const auto publish_time = std::chrono::steady_clock::now();
					if (publish_time - last_scene_publish >= std::chrono::seconds(1)) {
						last_scene_publish = publish_time;
						Relativistic::Orchestrator::SceneDiagnostics::publish(orchestrator);
					}
				}
			} catch (const std::exception& ex) {
				Relativistic::Core::log_error(std::string("Simulation thread caught an exception and will continue: ") + ex.what());
			} catch (...) {
				Relativistic::Core::log_error("Simulation thread caught an unknown exception and will continue.");
			}

			if (orchestrator.scheduler().is_paused()) {
				Relativistic::Core::Diagnostics::set_activity("simulation: idle (paused)");
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
			} else {
				std::this_thread::sleep_for(std::chrono::microseconds(500));
			}
		}
	});
}

int run_headless() {
	Relativistic::Core::SystemConsole::attach(true);
	Relativistic::Core::Diagnostics::set_phase(Relativistic::Core::Diagnostics::AppPhase::Headless);

	auto orchestrator = std::make_unique<SimulationHost>();
	orchestrator->profiler().load_from_disk();
	TerminalRepl repl(*orchestrator);

	print_banner();

	std::jthread sim_thread = start_simulation_thread(*orchestrator, true);

	std::cout << "Running in headless mode. Press Ctrl+C or send 'shutdown' to exit.\n";
	std::string line;
	while (orchestrator->is_running()) {
		try {
			repl.print_prompt();
			if (!std::getline(std::cin, line)) {
				break;
			}
			process_console_line(repl, line);
		} catch (const std::exception& ex) {
			Relativistic::Core::log_error(std::string("Headless command loop caught an exception and will continue: ") + ex.what());
		} catch (...) {
			Relativistic::Core::log_error("Headless command loop caught an unknown exception and will continue.");
		}
	}

	orchestrator->profiler().save_to_disk();
	orchestrator->stop();
	sim_thread.request_stop();
	sim_thread.join();
	Relativistic::Core::Diagnostics::DiagnosticsSession::end_clean();
	return 0;
}

int run_interactive(const CommandLineOptions& options) {
	using namespace Relativistic;
	namespace Stage = Startup::StartupStage;

	Startup::StartupProgress progress;
	Core::Diagnostics::DiagnosticsSession::attach_startup(progress);
	Core::Diagnostics::set_phase(Core::Diagnostics::AppPhase::Startup);
	Startup::set_active_progress(&progress);
	Startup::StartupWindow splash;
	if (!options.skip_splash) {
		static_cast<void>(splash.open(progress));
	}

	std::unique_ptr<SimulationHost> orchestrator;
	std::unique_ptr<IO::UserSettings> user_settings;
	std::jthread sim_thread;
	std::unique_ptr<TerminalRepl> repl;
	std::unique_ptr<UI::UiManager> ui_manager;
	bool session_marked = false;
	bool cancelled = false;
	std::string failure_message;
	std::string startup_component = "runtime environment";
	const auto set_startup_component = [&](const char* component) {
		startup_component = component;
		Core::Diagnostics::set_environment("startup.last.component", component);
	};

	try {
		set_startup_component("runtime environment");
		progress.report(Stage::Runtime, 0.0f, "Initializing process environment, DPI awareness, and working directory");
		progress.report(Stage::Runtime, 0.3f, "Configuring diagnostics registry, crash guards, and high-resolution clock");
		const unsigned int logical_processors = std::thread::hardware_concurrency();
		progress.report(
			Stage::Runtime, 0.65f,
			(logical_processors > 0U)
				? (std::to_string(logical_processors) + " logical processor threads detected; calibrating thread concurrency")
				: std::string("Detecting hardware concurrency and CPU capabilities")
		);
		progress.report(Stage::Runtime, 0.9f, "Verifying shader, texture, and scenario asset search paths");
		progress.throw_if_cancelled();

		set_startup_component("user settings");
		progress.report(Stage::Settings, 0.0f, "Reading user preferences from config/preferences");
		user_settings = std::make_unique<IO::UserSettings>(IO::UserSettings::load_or_default());
		progress.report(Stage::Settings, 0.4f, "Validated user settings schema (format version " + std::to_string(user_settings->format_version) + ")");
		if (IO::UserSettings::previous_session_crashed()) {
			const auto prev_marker = IO::UserSettings::read_previous_session_marker();
			char crash_folder[512]{};
			char crash_summary[512]{};
			const bool has_crash_report = Core::Diagnostics::copy_environment_value("previous.crash.folder", crash_folder, sizeof(crash_folder))
				&& crash_folder[0] != '\0'
				&& std::string_view(crash_folder) != "none";
			const bool has_crash_summary = Core::Diagnostics::copy_environment_value("previous.crash.summary", crash_summary, sizeof(crash_summary))
				&& crash_summary[0] != '\0'
				&& std::string_view(crash_summary) != "unavailable";

			std::string prev_desc;
			if (!prev_marker.session_id.empty()) {
				prev_desc = "session " + prev_marker.session_id;
				if (!prev_marker.started_at.empty()) {
					prev_desc += " started at " + prev_marker.started_at;
				}
				if (prev_marker.pid > 0) {
					prev_desc += ", PID " + std::to_string(prev_marker.pid);
				}
			} else {
				prev_desc = "an earlier session";
			}

			std::string reason_detail;
			if (has_crash_report) {
				reason_detail = "A crash report was recorded in: " + std::string(crash_folder);
				if (has_crash_summary) {
					reason_detail += " (" + std::string(crash_summary) + ")";
				}
				reason_detail += ". Inspect report.txt and session.log inside that folder for the call stack and GPU/simulation state.";
			} else {
				const std::string sessions_dir = Core::Diagnostics::DiagnosticsSession::paths().sessions_directory.generic_string();
				reason_detail = "No crash report was generated, which indicates the process was terminated externally (Task Manager / SIGKILL), its console window was closed directly, the system lost power, or a fatal driver reset terminated the process before handlers could run. Check the previous session log in '"
					+ (sessions_dir.empty() ? std::string("logs/sessions") : sessions_dir) + "' to see the last completed operations.";
			}

			Core::log_warning(
				"Unclean shutdown detected: " + prev_desc + " left the active session lock 'config/.session_active' on disk. "
				+ reason_detail
				+ " Automatic reload of the previous session performance profile has been disabled as a safety measure; you can restore it manually under Performance -> Overview & Presets."
			);
			progress.report(Stage::Settings, 0.7f, "Previous session ended unexpectedly; validating restored configuration state");
		} else {
			progress.report(
				Stage::Settings, 0.7f,
				"Applying startup preferences (" + std::to_string(user_settings->session_values.size()) + " session entries)"
			);
		}
		Core::Diagnostics::set_environment("settings.format.version", std::to_string(user_settings->format_version));
		Core::Diagnostics::set_environment("settings.previous.session.crashed", IO::UserSettings::previous_session_crashed() ? "yes" : "no");
		Core::Diagnostics::set_environment("settings.session.entries", std::to_string(user_settings->session_values.size()));
		Core::Diagnostics::set_environment("settings.default.scenario", user_settings->default_scenario_path);
		Core::Diagnostics::set_environment("settings.load.scenario.on.startup", user_settings->load_scenario_on_startup ? "yes" : "no");
		Core::Diagnostics::record_milestone("user settings loaded");
		Core::log_info(
			"Configuration loaded (format v" + std::to_string(user_settings->format_version)
			+ ", GPU compute=" + (user_settings->default_use_gpu_compute ? "enabled" : "disabled")
			+ ", policy=" + (user_settings->load_policy == IO::SettingsLoadPolicy::RestorePreviousSession ? "restore-session" : "reset-defaults")
			+ ", default scenario='" + user_settings->default_scenario_path + "')"
		);
		progress.report(Stage::Settings, 0.9f, "Marking active session lock and synchronizing diagnostic environment");
		char started_stamp[48]{};
		Core::Diagnostics::format_wall_clock(started_stamp, sizeof(started_stamp), "%Y-%m-%d %H:%M:%S", std::time(nullptr));
		IO::UserSettings::mark_session_started(Core::Diagnostics::DiagnosticsSession::paths().session_id, Core::Diagnostics::current_process_id(), started_stamp);
		session_marked = true;
		progress.throw_if_cancelled();

		set_startup_component("simulation orchestrator");
		progress.report(Stage::Simulation, 0.0f, "Allocating lock-free SPSC command queues and deterministic scheduler");
		orchestrator = std::make_unique<SimulationHost>();
		progress.report(Stage::Simulation, 0.25f, "Initialized physical constants engine and Post-Newtonian N-body host");
		progress.report(Stage::Simulation, 0.45f, "Restoring hardware performance profiler history from disk");
		orchestrator->profiler().load_from_disk();
		progress.report(Stage::Simulation, 0.70f, std::to_string(orchestrator->profiler().saved_runs().size()) + " benchmark runs restored; calibrating adaptive pacing");
		set_startup_component("simulation thread & terminal REPL");
		progress.report(Stage::Simulation, 0.85f, "Launching deterministic simulation thread and terminal REPL processor");
		sim_thread = start_simulation_thread(*orchestrator);
		repl = std::make_unique<TerminalRepl>(*orchestrator);
		Core::log_info(
			"Simulation host ready (metric='" + orchestrator->active_metric_name()
			+ "', integrator='" + orchestrator->active_integrator_name()
			+ "', saved profiler runs=" + std::to_string(orchestrator->profiler().saved_runs().size()) + ")"
		);
		set_startup_component("UI manager construction");
		progress.report(Stage::Simulation, 1.0f, "Constructing user interface modules and GPU compute bridge");
		ui_manager = std::make_unique<UI::UiManager>(*orchestrator, *user_settings);

		set_startup_component("UI & graphics initialization");
		ui_manager->initialize();

		set_startup_component("finalizing workspace");
		progress.report(Stage::Finalize, 0.0f, "Verifying simulation state, active metric, and N-body synchronization");
		progress.throw_if_cancelled();
		if (user_settings->show_system_console) {
			progress.report(Stage::Finalize, 0.4f, "Preparing diagnostic system console and command journal");
			Core::SystemConsole::set_visible(true);
			splash.bring_to_front();
		}
		progress.report(Stage::Finalize, 0.8f, "Synchronizing swapchain and revealing main simulation workspace");
		progress.throw_if_cancelled();

		ui_manager->reveal_window();
		progress.complete();
		Core::Diagnostics::set_phase(Core::Diagnostics::AppPhase::Running);
		Core::log_info(
			"Startup completed in " + std::to_string(Core::Diagnostics::uptime_seconds())
			+ " s (scenario='" + orchestrator->active_scenario_name()
			+ "', metric='" + orchestrator->active_metric_name()
			+ "', bodies=" + std::to_string(orchestrator->nbody_system().body_count())
			+ "), workspace ready."
		);
		Startup::set_active_progress(nullptr);
		splash.close();
	} catch (const Startup::StartupCancelled&) {
		cancelled = true;
	} catch (const std::exception& ex) {
		failure_message = std::string("[") + startup_component + "] " + ex.what();
	} catch (...) {
		failure_message = std::string("[") + startup_component + "] Unknown startup failure.";
	}

	if (progress.cancel_requested()) {
		cancelled = true;
	}

	if (cancelled || !failure_message.empty()) {
		Startup::set_active_progress(nullptr);
		splash.close();
		ui_manager.reset();
		if (orchestrator) {
			orchestrator->stop();
		}
		if (sim_thread.joinable()) {
			sim_thread.request_stop();
			sim_thread.join();
		}
		if (session_marked) {
			IO::UserSettings::mark_session_ended_cleanly();
		}
		if (!cancelled) {
			Core::Diagnostics::set_environment("startup.failure.component", startup_component);
			Core::Diagnostics::set_environment("startup.failure.detail", failure_message);
			Core::log_error("Startup failed at '" + startup_component + "': " + failure_message);
			const std::string snapshot_folder = Core::Diagnostics::CrashReporter::capture_snapshot("startup initialization failure", failure_message.c_str());
			std::string dialog_msg = "The application could not start during '" + startup_component + "'.\n\n" + failure_message;
			if (!snapshot_folder.empty()) {
				Core::log_info("Startup failure diagnostic snapshot written to: " + snapshot_folder);
				dialog_msg += "\n\nDiagnostic snapshot saved to:\n" + snapshot_folder;
			}
			Startup::PlatformBootstrap::show_fatal_error(Startup::ApplicationInfo::kProductName, dialog_msg);
			return EXIT_FAILURE;
		}
		return 0;
	}

	std::thread console_thread([&repl, &orchestrator]() {
		Core::Diagnostics::set_thread_name("console");
		bool banner_printed = false;
		std::string console_line;
		while (orchestrator->is_running()) {
			if (!Core::SystemConsole::is_attached()) {
				std::this_thread::sleep_for(std::chrono::milliseconds(250));
				continue;
			}
			if (!banner_printed) {
				print_banner();
				banner_printed = true;
			}
			repl->print_prompt();
			if (!std::getline(std::cin, console_line)) {
				break;
			}
			try {
				process_console_line(*repl, console_line);
			} catch (const std::exception& ex) {
				Core::log_error(std::string("Console command failed: ") + ex.what());
			} catch (...) {
				Core::log_error("Console command failed with an unknown error.");
			}
		}
	});
	console_thread.detach();

	while (orchestrator->is_running() && !ui_manager->should_close()) {
		try {
			Core::Diagnostics::count_frame();
			Core::Diagnostics::set_activity("ui: rendering frame");
			ui_manager->render_frame();
		} catch (const std::exception& ex) {
			Core::log_error(std::string("UI frame render failed and was skipped: ") + ex.what());
		} catch (...) {
			Core::log_error("UI frame render failed with an unknown error and was skipped.");
		}
	}
	orchestrator->stop();

	ui_manager->export_runtime_settings();
	user_settings->save();
	ui_manager.reset();
	IO::UserSettings::mark_session_ended_cleanly();

	orchestrator->profiler().save_to_disk();
	orchestrator->stop();
	sim_thread.request_stop();
	sim_thread.join();
	Core::Diagnostics::DiagnosticsSession::end_clean();
	std::fflush(stdout);
	std::fflush(stderr);
	std::_Exit(0);
}

}

int main(int argc, char* argv[]) {
	Relativistic::Startup::PlatformBootstrap::initialize();
#if defined(_WIN32)
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif

	if (Relativistic::Render::ShaderPrecompilerCli::is_requested(argc, argv)) {
		return Relativistic::Render::ShaderPrecompilerCli::run(argc, argv);
	}

	const CommandLineOptions options = parse_command_line(argc, argv);

	Relativistic::Startup::SingleInstanceGuard instance_guard;
	if (!options.show_help && !options.show_version && !instance_guard.acquire()) {
		Relativistic::Startup::SingleInstanceGuard::activate_existing_instance();
		const std::string notice = std::string(Relativistic::Startup::ApplicationInfo::kProductName) + " is already running. Close the other instance before starting a new one.";
		if (options.headless) {
			std::fprintf(stderr, "[ERROR] %s\n", notice.c_str());
		} else {
			Relativistic::Startup::PlatformBootstrap::show_notice(Relativistic::Startup::ApplicationInfo::kProductName, notice);
		}
		return EXIT_FAILURE;
	}

	Relativistic::Startup::MachineResourceLease resource_lease;
	if (!options.show_help && !options.show_version) {
		resource_lease.acquire(Relativistic::Startup::MachineAppRole::Engine);
	}

	static_cast<void>(Relativistic::Core::Diagnostics::DiagnosticsSession::begin(Relativistic::Core::Diagnostics::SessionDescriptor{
		.product_name = Relativistic::Startup::ApplicationInfo::kProductName,
		.product_version = Relativistic::Startup::ApplicationInfo::kVersion,
		.application_id = "RelativisticEngine",
		.has_ui_loop = !options.headless,
		.argument_count = argc,
		.arguments = argv
	}));
	Relativistic::Startup::StartupApplicationRegistration::register_engine();

	Relativistic::Core::Diagnostics::set_environment("launch.headless", options.headless ? "yes" : "no");
	Relativistic::Core::Diagnostics::set_environment("launch.skip.splash", options.skip_splash ? "yes" : "no");
	Relativistic::Core::Diagnostics::record_milestone(options.headless ? "launch options parsed (headless)" : "launch options parsed (interactive)");

	if (options.show_help || options.show_version) {
		Relativistic::Core::SystemConsole::attach(true);
		if (options.show_version) {
			print_version();
		} else {
			print_usage();
		}
		std::cout.flush();
		return 0;
	}

	if (options.headless) {
		return run_headless();
	}
	return run_interactive(options);
}
