#pragma once

#include "relativistic/core/diagnostics/crash_reporter.hpp"
#include "relativistic/core/diagnostics/diagnostics_paths.hpp"
#include "relativistic/core/diagnostics/diagnostics_registry.hpp"
#include "relativistic/core/diagnostics/hang_watchdog.hpp"
#include "relativistic/core/diagnostics/system_report.hpp"
#include "relativistic/core/engine_log.hpp"
#include <chrono>
#include <mutex>
#include "relativistic/startup/platform_bootstrap.hpp"
#include "relativistic/startup/startup_progress.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

namespace Relativistic::Core::Diagnostics {

struct SessionDescriptor {
	std::string_view product_name{};
	std::string_view product_version{};
	std::string_view application_id{};
	bool has_ui_loop{true};
	int argument_count{0};
	char** arguments{nullptr};
};

class DiagnosticsSession {
private:
	static inline DiagnosticsPaths paths_{};
	static inline std::time_t start_time_{0};
	static inline bool active_{false};

	static void record_log_event(std::string_view line) noexcept {
		record_event(line);
		if (line.starts_with("[ERROR]")) {
			record_problem(true, line);
		} else if (line.starts_with("[WARN]")) {
			record_problem(false, line);
		}
	}

	static void note_startup_stage(const Startup::StartupSnapshot& snapshot) noexcept {
		static std::mutex guard;
		static std::string last_stage;
		static Startup::StartupPhase last_phase = Startup::StartupPhase::Running;
		try {
			std::lock_guard<std::mutex> lock(guard);
			if (snapshot.stage == last_stage && snapshot.phase == last_phase) {
				return;
			}
			last_stage = snapshot.stage;
			last_phase = snapshot.phase;
			char text[320];
			std::snprintf(text, sizeof(text), "startup %5.1f%% stage='%.96s' detail='%.120s' phase=%u cancel=%s error='%.60s'", static_cast<double>(snapshot.fraction) * 100.0, snapshot.stage.c_str(), snapshot.detail.c_str(), static_cast<unsigned>(snapshot.phase), snapshot.cancel_requested ? "requested" : "no", snapshot.error.c_str());
			record_milestone(text);
		} catch (...) {
		}
	}

	[[nodiscard]] static std::string compiler_description() {
#if defined(_MSC_VER)
		return "MSVC " + std::to_string(_MSC_FULL_VER);
#elif defined(__clang__)
		return std::string("Clang ") + __clang_version__;
#elif defined(__GNUC__)
		return std::string("GCC ") + __VERSION__;
#else
		return "unknown compiler";
#endif
	}

	[[nodiscard]] static const char* architecture_name() noexcept {
#if defined(__x86_64__) || defined(_M_X64)
		return "x86-64";
#elif defined(__aarch64__) || defined(_M_ARM64)
		return "arm64";
#elif defined(__i386__) || defined(_M_IX86)
		return "x86";
#else
		return "unknown architecture";
#endif
	}

	[[nodiscard]] static const char* platform_name() noexcept {
#if defined(_WIN32)
		return "Windows";
#elif defined(__linux__)
		return "Linux";
#elif defined(__APPLE__)
		return "macOS";
#else
		return "unknown platform";
#endif
	}

	[[nodiscard]] static std::string build_description() {
#if defined(NDEBUG)
		const char* configuration = "release";
#else
		const char* configuration = "debug";
#endif
		std::string text;
		append_format(text, "%s | %s | %s | %s | C++ standard macro %ld | built %s %s", compiler_description().c_str(), platform_name(), architecture_name(), configuration, static_cast<long>(__cplusplus), __DATE__, __TIME__);
		return text;
	}

	[[nodiscard]] static std::string join_arguments(const SessionDescriptor& descriptor) {
		std::string joined;
		for (int index = 0; index < descriptor.argument_count && descriptor.arguments != nullptr; ++index) {
			if (descriptor.arguments[index] == nullptr) {
				continue;
			}
			if (!joined.empty()) {
				joined.push_back(' ');
			}
			joined.append(descriptor.arguments[index]);
		}
		std::replace(joined.begin(), joined.end(), '\\', '/');
		return joined;
	}

	[[nodiscard]] static CrashConfiguration make_configuration(const SessionDescriptor& descriptor) {
		std::error_code ec;
		CrashConfiguration configuration;
		configuration.product_name = std::string(descriptor.product_name);
		configuration.product_version = std::string(descriptor.product_version);
		configuration.session_id = paths_.session_id;
		configuration.build_description = build_description();
		if (descriptor.arguments != nullptr && descriptor.argument_count > 0 && descriptor.arguments[0] != nullptr) {
			configuration.executable_path = std::filesystem::absolute(std::filesystem::path(descriptor.arguments[0]), ec).generic_string();
		}
		configuration.working_directory = std::filesystem::current_path(ec).generic_string();
		configuration.command_line = join_arguments(descriptor);
		configuration.crashes_directory = paths_.crashes_directory.generic_string();
		configuration.session_log_path = paths_.session_log_file.generic_string();
		configuration.settings_path = std::filesystem::absolute(std::filesystem::path("config") / "preferences", ec).generic_string();
		configuration.marker_path = paths_.crash_marker_file.generic_string();
		return configuration;
	}

	static void announce_previous_crash() {
		if (paths_.crash_marker_file.empty()) {
			return;
		}
		std::error_code ec;
		if (!std::filesystem::exists(paths_.crash_marker_file, ec)) {
			return;
		}
		std::string folder;
		{
			std::ifstream marker(paths_.crash_marker_file);
			std::getline(marker, folder);
		}
		std::replace(folder.begin(), folder.end(), '\\', '/');
		std::string summary;
		const std::filesystem::path report_file = std::filesystem::path(folder) / "report.txt";
		if (std::filesystem::exists(report_file, ec)) {
			std::ifstream report(report_file);
			std::string line;
			std::string source_str;
			std::string code_str;
			std::string module_str;
			std::string phase_str;
			while (std::getline(report, line)) {
				auto extract_field = [&](std::string_view prefix) -> std::string {
					const size_t pos = line.find(prefix);
					if (pos == std::string::npos) return {};
					std::string val = line.substr(pos + prefix.size());
					while (!val.empty() && (val.front() == ' ' || val.front() == ':' || val.front() == '\t')) val.erase(val.begin());
					while (!val.empty() && (val.back() == '\r' || val.back() == '\n')) val.pop_back();
					return val;
				};
				if (source_str.empty()) source_str = extract_field("Detection source");
				if (code_str.empty()) code_str = extract_field("Code");
				if (code_str.empty()) code_str = extract_field("Signal");
				if (module_str.empty()) module_str = extract_field("Faulting module");
				if (phase_str.empty()) phase_str = extract_field("Phase");
				if (!source_str.empty() && !code_str.empty() && !module_str.empty() && !phase_str.empty()) {
					break;
				}
			}
			if (!code_str.empty()) summary += "cause=" + code_str;
			if (!phase_str.empty()) summary += (summary.empty() ? "" : ", ") + std::string("phase=") + phase_str;
			if (!module_str.empty()) summary += (summary.empty() ? "" : ", ") + std::string("module=") + module_str;
			if (!source_str.empty()) summary += (summary.empty() ? "" : ", ") + std::string("source=") + source_str;
		}
		set_environment("previous.crash.summary", summary.empty() ? std::string("unavailable") : summary);
		log_warning(
			"The previous session terminated abnormally. Crash report saved to: " + folder
			+ (summary.empty() ? std::string("") : (" [" + summary + "]"))
			+ ". Inspect report.txt and session.log inside this folder for full stack traces and diagnostics."
		);
		set_environment("previous.crash.folder", folder);
		record_milestone("previous session crash marker found: " + folder);
		const std::filesystem::path acknowledged = paths_.root_directory / "last_crash_acknowledged.txt";
		std::filesystem::remove(acknowledged, ec);
		std::filesystem::rename(paths_.crash_marker_file, acknowledged, ec);
	}

	static void publish_environment(const CrashConfiguration& configuration) {
		char brand[96];
		SystemReport::query_cpu_brand(brand, sizeof(brand));
		char stamp[48];
		format_wall_clock(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", start_time_);
		set_environment("product", configuration.product_name);
		set_environment("version", configuration.product_version);
		set_environment("session.id", configuration.session_id);
		set_environment("session.started", stamp);
		set_environment("build", configuration.build_description);
		set_environment("executable", configuration.executable_path);
		set_environment("executable.directory", Startup::PlatformBootstrap::executable_directory().generic_string());
		set_environment("working.directory", configuration.working_directory);
		set_environment("command.line", configuration.command_line);
		set_environment("logs.directory", paths_.root_directory.generic_string());
		set_environment("logs.relocated", paths_.relocated ? "yes" : "no");
		set_environment("cpu.brand", brand);
		set_environment("cpu.logical.processors", std::to_string(std::thread::hardware_concurrency()));
		static constexpr std::array<const char*, 12> kVariables{
			"VK_ICD_FILENAMES", "VK_INSTANCE_LAYERS", "VK_LAYER_PATH", "DISPLAY", "WAYLAND_DISPLAY", "XDG_SESSION_TYPE",
			"LANG", "PROCESSOR_ARCHITECTURE", "NUMBER_OF_PROCESSORS", "SESSIONNAME", "MESA_LOADER_DRIVER_OVERRIDE", "__GL_THREADED_OPTIMIZATIONS"
		};
		for (const char* name : kVariables) {
			if (const char* value = std::getenv(name); value != nullptr && value[0] != '\0') {
				set_environment(std::string("env.") + name, value);
			}
		}
		publish_extended_environment(configuration);
	}

	static void publish_extended_environment(const CrashConfiguration& configuration) noexcept {
		try {
			SystemReport::publish_environment();
			set_environment("build.pointer.bits", std::to_string(sizeof(void*) * 8U));
			std::string simd;
#if defined(__AVX512F__)
			simd += "avx512f ";
#endif
#if defined(__AVX2__)
			simd += "avx2 ";
#endif
#if defined(__AVX__)
			simd += "avx ";
#endif
#if defined(__FMA__)
			simd += "fma ";
#endif
#if defined(__SSE4_2__)
			simd += "sse4.2 ";
#endif
#if defined(__ARM_NEON)
			simd += "neon ";
#endif
#if defined(__FAST_MATH__)
			simd += "fast-math ";
#endif
			if (simd.empty()) {
				simd = "baseline";
			}
			set_environment("build.compile.time.simd", simd);

			std::error_code ec;
			const auto describe_space = [&ec](const std::filesystem::path& path) -> std::string {
				if (path.empty()) {
					return "unavailable";
				}
				const auto info = std::filesystem::space(path, ec);
				if (ec) {
					ec.clear();
					return "unavailable";
				}
				char text[96];
				std::snprintf(text, sizeof(text), "%.2f GiB free of %.2f GiB", static_cast<double>(info.available) / 1073741824.0, static_cast<double>(info.capacity) / 1073741824.0);
				return text;
			};
			set_environment("disk.working", describe_space(std::filesystem::current_path(ec)));
			ec.clear();
			set_environment("disk.logs", describe_space(paths_.root_directory));
			set_environment("disk.temp", describe_space(std::filesystem::temp_directory_path(ec)));
			ec.clear();

			if (!configuration.executable_path.empty()) {
				const auto size = std::filesystem::file_size(configuration.executable_path, ec);
				if (!ec) {
					set_environment("executable.size", std::to_string(static_cast<unsigned long long>(size)) + " bytes");
				}
				ec.clear();
				const auto modified = std::filesystem::last_write_time(configuration.executable_path, ec);
				if (!ec) {
					const auto system_now = std::chrono::system_clock::now();
					const auto file_now = std::filesystem::file_time_type::clock::now();
					const auto system_modified = std::chrono::time_point_cast<std::chrono::system_clock::duration>(modified - file_now + system_now);
					const std::time_t converted = std::chrono::system_clock::to_time_t(system_modified);
					char stamp[48];
					format_wall_clock(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", converted);
					set_environment("executable.modified", stamp);
				}
				ec.clear();
			}
			const auto count_entries = [&ec](const std::filesystem::path& directory) -> size_t {
				size_t count = 0;
				for (std::filesystem::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
					++count;
				}
				ec.clear();
				return count;
			};
			set_environment("logs.sessions.retained", std::to_string(count_entries(paths_.sessions_directory)));
			set_environment("logs.reports.retained", std::to_string(count_entries(paths_.crashes_directory)));
			set_environment("settings.preferences.directory", configuration.settings_path);
			set_environment("settings.preferences.count", std::to_string(count_entries(std::filesystem::path("config/preferences"))));
			char previous[512];
			if (!copy_environment_value("previous.crash.folder", previous, sizeof(previous))) {
				set_environment("previous.crash.folder", "none");
			}
		} catch (...) {
		}
	}

	static void write_header(const CrashConfiguration& configuration) {
		char brand[96];
		SystemReport::query_cpu_brand(brand, sizeof(brand));
		char stamp[48];
		format_wall_clock(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", start_time_);
		log_info("==== session start ====");
		log_info("Product: " + configuration.product_name + " " + configuration.product_version);
		log_info("Session id: " + configuration.session_id + " (started " + stamp + ")");
		log_info("Build: " + configuration.build_description);
		log_info("Executable: " + configuration.executable_path);
		log_info("Working directory: " + configuration.working_directory);
		log_info("Command line: " + configuration.command_line);
		log_info("Log directory: " + paths_.root_directory.generic_string() + (paths_.relocated ? " (relocated, the working directory is not writable)" : ""));
		log_info("Processor: " + std::string(brand) + ", " + std::to_string(std::thread::hardware_concurrency()) + " logical processors");
		if (paths_.root_directory.empty()) {
			log_warning("No writable log directory was found; session logs and crash reports cannot be stored on disk.");
		}
	}

public:
	static bool begin(const SessionDescriptor& descriptor) noexcept {
		try {
			initialize_registry();
			set_phase(AppPhase::Launching);
			if (descriptor.has_ui_loop) {
				register_ui_thread();
			}
			start_time_ = std::time(nullptr);
			const std::string_view app_folder = descriptor.application_id.empty() ? descriptor.product_name : descriptor.application_id;
			paths_ = DiagnosticsLocator::resolve(start_time_, app_folder);
			if (!paths_.session_log_file.empty() && !EngineLog::instance().open_session_file(paths_.session_log_file.string())) {
				log_warning("The session log file could not be opened: " + paths_.session_log_file.generic_string());
			}
			EngineLog::instance().set_event_sink(&DiagnosticsSession::record_log_event);
			announce_previous_crash();
			const CrashConfiguration configuration = make_configuration(descriptor);
			publish_environment(configuration);
			CrashReporter::configure(configuration);
			CrashReporter::install();
			write_header(configuration);
			record_milestone("diagnostics session started: " + configuration.session_id);
			HangWatchdog::instance().start();
			active_ = true;
			return true;
		} catch (...) {
			return false;
		}
	}

	static void attach_startup(Startup::StartupProgress& progress) {
		progress.set_observer([](const Startup::StartupSnapshot& snapshot) {
			std::string text;
			append_format(text, "  progress %.1f%%\n  stage    %s\n  detail   %s\n  phase    %u\n  cancel   %s\n", static_cast<double>(snapshot.fraction) * 100.0, snapshot.stage.c_str(), snapshot.detail.c_str(), static_cast<unsigned>(snapshot.phase), snapshot.cancel_requested ? "requested" : "no");
			if (!snapshot.error.empty()) {
				append_format(text, "  error    %s\n", snapshot.error.c_str());
			}
			publish_startup_snapshot(text);
			note_startup_stage(snapshot);
			static std::mutex trace_guard;
			static int last_logged_percent = -1;
			static std::string last_logged_stage;
			static Startup::StartupPhase last_logged_phase = Startup::StartupPhase::Running;
			static bool last_logged_compiling = false;
			const int current_percent = static_cast<int>(snapshot.fraction * 100.0f + 0.5f);
			bool should_log = false;
			{
				std::lock_guard<std::mutex> lock(trace_guard);
				const bool compiling_toggled = (snapshot.compiling_shaders != last_logged_compiling);
				const bool stage_or_phase_changed = (snapshot.stage != last_logged_stage) || (snapshot.phase != last_logged_phase);
				const bool percent_changed = snapshot.compiling_shaders
					? ((current_percent >= last_logged_percent + 5) || (current_percent == 100 && last_logged_percent != 100))
					: (current_percent != last_logged_percent);
				if (compiling_toggled || stage_or_phase_changed || percent_changed || !snapshot.error.empty()) {
					last_logged_percent = current_percent;
					last_logged_stage = snapshot.stage;
					last_logged_phase = snapshot.phase;
					last_logged_compiling = snapshot.compiling_shaders;
					should_log = true;
				}
			}
			if (should_log) {
				std::string line;
				append_format(line, "Startup %5.1f%% [%s] %s", static_cast<double>(snapshot.fraction) * 100.0, snapshot.stage.c_str(), snapshot.detail.c_str());
				log_trace(line);
			}
		});
	}

	static void end_clean() noexcept {
		if (!active_) {
			return;
		}
		try {
			set_phase(AppPhase::ShuttingDown);
			HangWatchdog::instance().stop();
			std::string text;
			append_format(text, "Session ended cleanly after %.1f s (%llu UI frames, %llu render frames, %llu commands processed, %llu commands dropped, %llu warnings, %llu errors, %u watchdog reports)", uptime_seconds(), static_cast<unsigned long long>(g_registry.frame_counter.load(std::memory_order_relaxed)), static_cast<unsigned long long>(g_registry.render_frame_counter.load(std::memory_order_relaxed)), static_cast<unsigned long long>(g_registry.command_counter.load(std::memory_order_relaxed)), static_cast<unsigned long long>(g_registry.dropped_command_counter.load(std::memory_order_relaxed)), static_cast<unsigned long long>(g_registry.warning_counter.load(std::memory_order_relaxed)), static_cast<unsigned long long>(g_registry.error_counter.load(std::memory_order_relaxed)), HangWatchdog::instance().reports_written());
			log_info(text);
			log_info("==== session end ====");
			EngineLog::instance().close_session_file();
		} catch (...) {
		}
		active_ = false;
	}

	[[nodiscard]] static const DiagnosticsPaths& paths() noexcept {
		return paths_;
	}
};

}
