#pragma once

#include "relativistic/core/engine_log.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/startup/startup_progress.hpp"
#include <vulkan/vulkan.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <mach-o/dyld.h>
#elif defined(__FreeBSD__)
#include <sys/types.h>
#include <sys/sysctl.h>
#include <unistd.h>
#elif defined(__linux__) || defined(__unix__)
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#endif

namespace Relativistic::Render {

class VulkanPipelineCache {
public:
	struct CompileTask {
		std::mutex mutex{};
		std::condition_variable cv{};
		bool finished{false};
		bool abandoned{false};
		VkResult result{VK_ERROR_INITIALIZATION_FAILED};
		VkPipeline pipeline{VK_NULL_HANDLE};
		VkDevice device{VK_NULL_HANDLE};
		VkShaderModule shader_module{VK_NULL_HANDLE};
		VkPipelineLayout pipeline_layout{VK_NULL_HANDLE};
		VkDescriptorSetLayout descriptor_set_layout{VK_NULL_HANDLE};
		VkPipelineCache pipeline_cache{VK_NULL_HANDLE};
#if defined(_WIN32)
		HANDLE thread_handle{nullptr};
#elif defined(__APPLE__)
		mach_port_t mach_thread{MACH_PORT_NULL};
#elif defined(__linux__)
		pthread_t pthread_id{};
		bool has_pthread{false};
#endif
	};

private:
	static constexpr const char* kCacheDirectory = "cache/shaders";
	static constexpr std::streamsize kMaxCacheBytes = 256LL * 1024LL * 1024LL;

	struct TimingRecord {
		double cold_seconds{0.0};
		double ema_cold_seconds{0.0};
		double cold_mean_seconds{0.0};
		double cold_m2{0.0};
		uint32_t cold_samples{0};
		double warm_seconds{0.0};
		double warm_mean_seconds{0.0};
		double warm_m2{0.0};
		uint32_t warm_samples{0};
		int64_t last_compile_timestamp{0};
		double cpu_seconds{0.0};
		uint64_t last_spirv_bytes{0};
		uint64_t pso_cache_bytes{0};
		uint32_t device_id{0};
		uint32_t driver_version{0};
	};

	static std::mutex& abandoned_tasks_mutex() noexcept {
		static std::mutex m;
		return m;
	}

	static std::vector<std::shared_ptr<CompileTask>>& abandoned_tasks() noexcept {
		static std::vector<std::shared_ptr<CompileTask>> tasks;
		return tasks;
	}

	static std::atomic<bool>& console_progress_flag() noexcept {
		static std::atomic<bool> flag{false};
		return flag;
	}

	VkPipelineCache cache_{VK_NULL_HANDLE};
	size_t loaded_bytes_{0};
	std::string active_shader_name_{};
	size_t active_spirv_bytes_{0};
	ShaderOptimizationLevel active_opt_level_{ShaderOptimizationLevel::MaxPerformance};
	uint32_t active_device_id_{0};
	uint32_t active_driver_version_{0};
	std::shared_ptr<CompileTask> abandoned_task_{};
	mutable std::mutex store_mutex_{};

	[[nodiscard]] static double query_compile_cpu_seconds(CompileTask& task) noexcept {
#if defined(_WIN32)
		if (task.thread_handle == nullptr) {
			return 0.0;
		}
		FILETIME creation{};
		FILETIME exit_ft{};
		FILETIME kernel{};
		FILETIME user{};
		if (GetThreadTimes(task.thread_handle, &creation, &exit_ft, &kernel, &user) == FALSE) {
			return 0.0;
		}
		const uint64_t k_ticks = (static_cast<uint64_t>(kernel.dwHighDateTime) << 32U) | static_cast<uint64_t>(kernel.dwLowDateTime);
		const uint64_t u_ticks = (static_cast<uint64_t>(user.dwHighDateTime) << 32U) | static_cast<uint64_t>(user.dwLowDateTime);
		return static_cast<double>(k_ticks + u_ticks) * 1.0e-7;
#elif defined(__APPLE__)
		if (task.mach_thread == MACH_PORT_NULL) {
			return 0.0;
		}
		thread_basic_info_data_t info{};
		mach_msg_type_number_t count = THREAD_BASIC_INFO_COUNT;
		if (thread_info(task.mach_thread, THREAD_BASIC_INFO, reinterpret_cast<thread_info_t>(&info), &count) != KERN_SUCCESS) {
			return 0.0;
		}
		const double user_s = static_cast<double>(info.user_time.seconds) + static_cast<double>(info.user_time.microseconds) * 1.0e-6;
		const double sys_s = static_cast<double>(info.system_time.seconds) + static_cast<double>(info.system_time.microseconds) * 1.0e-6;
		return user_s + sys_s;
#elif defined(__linux__)
		if (!task.has_pthread) {
			return 0.0;
		}
		clockid_t clock_id{};
		if (pthread_getcpuclockid(task.pthread_id, &clock_id) != 0) {
			return 0.0;
		}
		struct timespec ts{};
		if (clock_gettime(clock_id, &ts) != 0) {
			return 0.0;
		}
		return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) * 1.0e-9;
#else
		static_cast<void>(task);
		return 0.0;
#endif
	}

public:
	struct CompileProgress {
		float fraction{0.0f};
		double elapsed_seconds{0.0};
		double cpu_seconds{0.0};
		bool indeterminate{false};
		std::string_view stage{};
	};

	[[nodiscard]] static double compute_uncertainty(double mean, double m2, uint32_t samples, bool is_warm) noexcept {
		if (samples == 0U || mean <= 0.0) {
			return 0.0;
		}
		if (samples == 1U) {
			return std::max(mean * (is_warm ? 0.25 : 0.20), is_warm ? 0.05 : 0.5);
		}
		const double variance = std::max(m2 / static_cast<double>(samples - 1U), 0.0);
		const double stddev = std::sqrt(variance);
		return std::max(stddev, mean * 0.08);
	}

	static void set_console_progress(bool enabled) noexcept {
		console_progress_flag().store(enabled, std::memory_order_release);
	}

	[[nodiscard]] static bool console_progress_enabled() noexcept {
		if (console_progress_flag().load(std::memory_order_acquire)) {
			return true;
		}
		const char* env = std::getenv("RELATIVISTIC_VERBOSE_SHADER_COMPILE");
		return env != nullptr && env[0] != '\0' && env[0] != '0';
	}

	VulkanPipelineCache() = default;

	[[nodiscard]] VkPipelineCache handle() const noexcept {
		return cache_;
	}

	[[nodiscard]] size_t loaded_bytes() const noexcept {
		return loaded_bytes_;
	}

	void set_shader_metadata(std::string_view shader_name, size_t spirv_bytes, ShaderOptimizationLevel opt_level = ShaderOptimizationLevel::MaxPerformance) {
		active_shader_name_.assign(shader_name);
		active_spirv_bytes_ = spirv_bytes;
		active_opt_level_ = opt_level;
	}

	[[nodiscard]] std::shared_ptr<CompileTask> take_abandoned_task() noexcept {
		return std::move(abandoned_task_);
	}

	[[nodiscard]] VkPipelineCache release_handle() noexcept {
		const VkPipelineCache h = cache_;
		cache_ = VK_NULL_HANDLE;
		loaded_bytes_ = 0;
		return h;
	}

	static void register_abandoned_task(const std::shared_ptr<CompileTask>& task) noexcept {
		if (!task) {
			return;
		}
		try {
			std::lock_guard<std::mutex> lock(abandoned_tasks_mutex());
			auto& list = abandoned_tasks();
			std::erase_if(list, [](const std::shared_ptr<CompileTask>& item) {
				std::lock_guard<std::mutex> task_lock(item->mutex);
				return item->finished;
			});
			list.push_back(task);
		} catch (...) {
		}
	}

	static bool wait_for_abandoned_tasks(VkDevice device, std::chrono::milliseconds timeout = std::chrono::milliseconds(0)) noexcept {
		std::vector<std::shared_ptr<CompileTask>> pending;
		try {
			std::lock_guard<std::mutex> lock(abandoned_tasks_mutex());
			auto& list = abandoned_tasks();
			for (auto it = list.begin(); it != list.end();) {
				if ((*it)->device == device) {
					pending.push_back(*it);
					it = list.erase(it);
				} else {
					++it;
				}
			}
		} catch (...) {
		}
		bool all_finished = true;
		const auto deadline = std::chrono::steady_clock::now() + timeout;
		for (const auto& task : pending) {
			std::unique_lock<std::mutex> task_lock(task->mutex);
			if (timeout.count() > 0) {
				if (!task->cv.wait_until(task_lock, deadline, [&]() { return task->finished; })) {
					all_finished = false;
				}
			} else {
				task->cv.wait(task_lock, [&]() { return task->finished; });
			}
		}
		if (!all_finished) {
			try {
				std::lock_guard<std::mutex> lock(abandoned_tasks_mutex());
				auto& list = abandoned_tasks();
				for (const auto& task : pending) {
					std::lock_guard<std::mutex> task_lock(task->mutex);
					if (!task->finished) {
						list.push_back(task);
					}
				}
			} catch (...) {
			}
		}
		return all_finished;
	}

	[[nodiscard]] static std::optional<std::filesystem::path> executable_directory() noexcept {
		try {
#if defined(_WIN32)
			wchar_t buffer[MAX_PATH];
			const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
			if (length > 0 && length < MAX_PATH) {
				return std::filesystem::path(buffer).parent_path();
			}
#elif defined(__APPLE__)
			char buffer[1024];
			uint32_t size = sizeof(buffer);
			if (_NSGetExecutablePath(buffer, &size) == 0) {
				std::error_code ec;
				auto canonical_dir = std::filesystem::canonical(buffer, ec);
				return ec ? std::filesystem::path(buffer).parent_path() : canonical_dir.parent_path();
			}
#elif defined(__FreeBSD__)
			int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1};
			char buffer[1024];
			size_t cb = sizeof(buffer);
			if (sysctl(mib, 4, buffer, &cb, nullptr, 0) == 0) {
				std::error_code ec;
				return std::filesystem::canonical(buffer, ec).parent_path();
			}
#elif defined(__linux__) || defined(__unix__)
			std::error_code ec;
			const auto canonical_path = std::filesystem::canonical("/proc/self/exe", ec);
			if (!ec) {
				return canonical_path.parent_path();
			}
#endif
		} catch (...) {
		}
		return std::nullopt;
	}

	[[nodiscard]] static std::optional<std::filesystem::path> find_named_spirv_path(std::string_view file_name) {
		static constexpr const char* directories[] = {
			"shaders/compiled/current", "../shaders/compiled/current", "../../shaders/compiled/current",
			"shaders", "../shaders", "./shaders", "../../shaders", "build/shaders", "build-release/shaders", "bin/shaders",
			"../Resources/compiled/current", "../Resources", "../Resources/shaders", "../../Resources/shaders", "Resources/shaders",
			"../share/relativistic-engine/shaders/compiled/current", "../share/relativistic-engine/shaders", "../share/relativistic/shaders",
			"/opt/homebrew/share/relativistic-engine/shaders/compiled/current",
			"/opt/homebrew/share/relativistic-engine/shaders",
			"/usr/local/share/relativistic-engine/shaders/compiled/current",
			"/usr/local/share/relativistic-engine/shaders",
			"/usr/share/relativistic-engine/shaders/compiled/current",
			"/usr/share/relativistic-engine/shaders"
		};
		const auto exe_dir = executable_directory();
		if (exe_dir.has_value()) {
			for (const char* directory : directories) {
				const std::filesystem::path candidate = *exe_dir / std::filesystem::path(directory) / std::filesystem::path(std::string(file_name));
				std::error_code ec;
				if (std::filesystem::exists(candidate, ec)) {
					return candidate;
				}
			}
		}
		for (const char* directory : directories) {
			const std::filesystem::path candidate = std::filesystem::path(directory) / std::filesystem::path(std::string(file_name));
			std::error_code ec;
			if (std::filesystem::exists(candidate, ec)) {
				return candidate;
			}
		}
		return std::nullopt;
	}

	[[nodiscard]] static std::optional<std::vector<uint32_t>> load_spirv_bytecode(const std::filesystem::path& path) {
		std::ifstream file(path, std::ios::binary | std::ios::ate);
		if (!file.is_open()) {
			return std::nullopt;
		}
		const std::streamsize size = file.tellg();
		if (size < 20 || (size % 4) != 0) {
			return std::nullopt;
		}
		std::vector<uint32_t> code(static_cast<size_t>(size) / 4);
		file.seekg(0);
		file.read(reinterpret_cast<char*>(code.data()), size);
		if (!file) {
			return std::nullopt;
		}
		if (code.front() != 0x07230203U) {
			return std::nullopt;
		}
		return code;
	}

	[[nodiscard]] static bool is_directory_writable(const std::filesystem::path& dir) noexcept {
		std::error_code ec;
		std::filesystem::create_directories(dir, ec);
		if (ec) {
			return false;
		}
		const std::filesystem::path probe = dir / ".write_probe.tmp";
		{
			std::ofstream test(probe, std::ios::binary | std::ios::trunc);
			if (!test.is_open()) {
				return false;
			}
		}
		std::filesystem::remove(probe, ec);
		return true;
	}

	[[nodiscard]] static std::filesystem::path resolve_cache_directory() noexcept {
		try {
			if (const char* env_dir = std::getenv("RELATIVISTIC_PIPELINE_CACHE_DIR"); env_dir != nullptr && env_dir[0] != '\0') {
				const std::filesystem::path custom(env_dir);
				if (is_directory_writable(custom)) {
					return custom;
				}
			}
			const std::filesystem::path local_dir(kCacheDirectory);
			std::error_code ec;
			if (std::filesystem::exists(local_dir, ec) && is_directory_writable(local_dir)) {
				return local_dir;
			}
#if defined(_WIN32)
			if (const char* local_app_data = std::getenv("LOCALAPPDATA"); local_app_data != nullptr && local_app_data[0] != '\0') {
				const std::filesystem::path candidate = std::filesystem::path(local_app_data) / "RelativisticEngine" / "cache" / "shaders";
				if (is_directory_writable(candidate)) {
					return candidate;
				}
			}
#elif defined(__APPLE__)
			if (const char* home = std::getenv("HOME"); home != nullptr && home[0] != '\0') {
				const std::filesystem::path candidate = std::filesystem::path(home) / "Library" / "Caches" / "RelativisticEngine" / "shaders";
				if (is_directory_writable(candidate)) {
					return candidate;
				}
			}
#else
			if (const char* xdg_cache = std::getenv("XDG_CACHE_HOME"); xdg_cache != nullptr && xdg_cache[0] != '\0') {
				const std::filesystem::path candidate = std::filesystem::path(xdg_cache) / "relativistic-engine" / "shaders";
				if (is_directory_writable(candidate)) {
					return candidate;
				}
			}
			if (const char* home = std::getenv("HOME"); home != nullptr && home[0] != '\0') {
				const std::filesystem::path candidate = std::filesystem::path(home) / ".cache" / "relativistic-engine" / "shaders";
				if (is_directory_writable(candidate)) {
					return candidate;
				}
			}
#endif
			if (is_directory_writable(local_dir)) {
				return local_dir;
			}
			const std::filesystem::path temp_dir = std::filesystem::temp_directory_path(ec) / "relativistic-engine" / "cache" / "shaders";
			if (!ec && is_directory_writable(temp_dir)) {
				return temp_dir;
			}
		} catch (...) {
		}
		return std::filesystem::path(kCacheDirectory);
	}

	[[nodiscard]] static std::filesystem::path cache_file_path(std::string_view shader_name, ShaderOptimizationLevel opt_level = ShaderOptimizationLevel::MaxPerformance) {
		return resolve_cache_directory() / (std::string(shader_name) + "." + shader_optimization_level_key(opt_level) + ".cache");
	}

	[[nodiscard]] static std::filesystem::path timing_file_path(std::string_view shader_name, ShaderOptimizationLevel opt_level = ShaderOptimizationLevel::MaxPerformance) {
		return resolve_cache_directory() / (std::string(shader_name) + "." + shader_optimization_level_key(opt_level) + ".timing");
	}

	[[nodiscard]] static TimingRecord read_timing_file(std::string_view shader_name, ShaderOptimizationLevel opt_level = ShaderOptimizationLevel::MaxPerformance) noexcept {
		TimingRecord rec{};
		if (shader_name.empty()) {
			return rec;
		}
		try {
			std::filesystem::path path = timing_file_path(shader_name, opt_level);
			std::error_code ec;
			if (!std::filesystem::exists(path, ec) && opt_level == ShaderOptimizationLevel::MaxPerformance) {
				const std::filesystem::path legacy = resolve_cache_directory() / (std::string(shader_name) + ".timing");
				if (std::filesystem::exists(legacy, ec)) {
					path = legacy;
				}
			}
			std::ifstream in(path);
			if (in.is_open()) {
				std::string first_line;
				if (std::getline(in, first_line)) {
					if (!first_line.empty() && first_line.back() == '\r') first_line.pop_back();
					if (first_line.find('=') != std::string::npos) {
						auto apply_kv = [&](const std::string& line) {
							const size_t eq = line.find('=');
							if (eq == std::string::npos) return;
							const std::string k = line.substr(0, eq);
							const std::string v = line.substr(eq + 1);
							if (k == "cold_seconds") rec.cold_seconds = std::strtod(v.c_str(), nullptr);
							else if (k == "ema_cold_seconds") rec.ema_cold_seconds = std::strtod(v.c_str(), nullptr);
							else if (k == "cold_mean_seconds") rec.cold_mean_seconds = std::strtod(v.c_str(), nullptr);
							else if (k == "cold_m2") rec.cold_m2 = std::strtod(v.c_str(), nullptr);
							else if (k == "cold_samples") rec.cold_samples = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
							else if (k == "warm_seconds") rec.warm_seconds = std::strtod(v.c_str(), nullptr);
							else if (k == "warm_mean_seconds") rec.warm_mean_seconds = std::strtod(v.c_str(), nullptr);
							else if (k == "warm_m2") rec.warm_m2 = std::strtod(v.c_str(), nullptr);
							else if (k == "warm_samples") rec.warm_samples = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
							else if (k == "last_compile_timestamp") rec.last_compile_timestamp = std::strtoll(v.c_str(), nullptr, 10);
							else if (k == "cpu_seconds") rec.cpu_seconds = std::strtod(v.c_str(), nullptr);
							else if (k == "last_spirv_bytes") rec.last_spirv_bytes = std::strtoull(v.c_str(), nullptr, 10);
							else if (k == "pso_cache_bytes") rec.pso_cache_bytes = std::strtoull(v.c_str(), nullptr, 10);
							else if (k == "device_id") rec.device_id = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
							else if (k == "driver_version") rec.driver_version = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
						};
						apply_kv(first_line);
						std::string line;
						while (std::getline(in, line)) {
							if (!line.empty() && line.back() == '\r') line.pop_back();
							apply_kv(line);
						}
					} else {
						in.clear();
						in.seekg(0);
						in >> rec.cold_seconds >> rec.warm_seconds;
						if (!(in >> rec.ema_cold_seconds >> rec.last_compile_timestamp >> rec.cpu_seconds >> rec.last_spirv_bytes >> rec.pso_cache_bytes)) {
							rec.ema_cold_seconds = rec.cold_seconds;
						}
					}
				}
				if (!std::isfinite(rec.cold_seconds) || rec.cold_seconds < 0.0) rec.cold_seconds = 0.0;
				if (!std::isfinite(rec.ema_cold_seconds) || rec.ema_cold_seconds < 0.0) rec.ema_cold_seconds = rec.cold_seconds;
				if (!std::isfinite(rec.cold_mean_seconds) || rec.cold_mean_seconds < 0.0) rec.cold_mean_seconds = rec.ema_cold_seconds;
				if (rec.cold_samples == 0U && rec.cold_mean_seconds > 0.0) rec.cold_samples = 1U;
				if (!std::isfinite(rec.cold_m2) || rec.cold_m2 < 0.0) rec.cold_m2 = 0.0;
				if (!std::isfinite(rec.warm_seconds) || rec.warm_seconds < 0.0) rec.warm_seconds = 0.0;
				if (!std::isfinite(rec.warm_mean_seconds) || rec.warm_mean_seconds < 0.0) rec.warm_mean_seconds = rec.warm_seconds;
				if (rec.warm_samples == 0U && rec.warm_mean_seconds > 0.0) rec.warm_samples = 1U;
				if (!std::isfinite(rec.warm_m2) || rec.warm_m2 < 0.0) rec.warm_m2 = 0.0;
				if (!std::isfinite(rec.cpu_seconds) || rec.cpu_seconds < 0.0) rec.cpu_seconds = 0.0;
			}
		} catch (...) {
		}
		return rec;
	}

	static void write_timing_file(std::string_view shader_name, const TimingRecord& rec, ShaderOptimizationLevel opt_level = ShaderOptimizationLevel::MaxPerformance) noexcept {
		if (shader_name.empty()) {
			return;
		}
		try {
			const std::filesystem::path path = timing_file_path(shader_name, opt_level);
			std::error_code ec;
			std::filesystem::create_directories(path.parent_path(), ec);
			std::filesystem::path tmp = path;
			tmp += ".tmp";
			{
				std::ofstream out(tmp, std::ios::trunc);
				if (!out.is_open()) {
					return;
				}
				out << "cold_seconds=" << rec.cold_seconds << '\n'
					<< "ema_cold_seconds=" << rec.ema_cold_seconds << '\n'
					<< "cold_mean_seconds=" << rec.cold_mean_seconds << '\n'
					<< "cold_m2=" << rec.cold_m2 << '\n'
					<< "cold_samples=" << rec.cold_samples << '\n'
					<< "warm_seconds=" << rec.warm_seconds << '\n'
					<< "warm_mean_seconds=" << rec.warm_mean_seconds << '\n'
					<< "warm_m2=" << rec.warm_m2 << '\n'
					<< "warm_samples=" << rec.warm_samples << '\n'
					<< "last_compile_timestamp=" << rec.last_compile_timestamp << '\n'
					<< "cpu_seconds=" << rec.cpu_seconds << '\n'
					<< "last_spirv_bytes=" << rec.last_spirv_bytes << '\n'
					<< "pso_cache_bytes=" << rec.pso_cache_bytes << '\n'
					<< "device_id=" << rec.device_id << '\n'
					<< "driver_version=" << rec.driver_version << '\n';
				if (!out.good()) {
					return;
				}
			}
			std::filesystem::rename(tmp, path, ec);
			if (ec) {
				ec.clear();
				std::filesystem::remove(path, ec);
				ec.clear();
				std::filesystem::rename(tmp, path, ec);
			}
		} catch (...) {
		}
	}

	[[nodiscard]] static std::vector<uint8_t> read_cache_file(const std::filesystem::path& path) {
		std::error_code ec;
		std::filesystem::path resolved_path = path;
		if (!std::filesystem::exists(resolved_path, ec)) {
			const std::filesystem::path local_legacy = std::filesystem::path(kCacheDirectory) / path.filename();
			const std::filesystem::path parent_legacy = std::filesystem::path("..") / kCacheDirectory / path.filename();
			const std::filesystem::path grandparent_legacy = std::filesystem::path("../..") / kCacheDirectory / path.filename();
			const std::filesystem::path config_legacy = std::filesystem::path("config/pipeline_cache") / path.filename();
			for (const auto& legacy_path : {local_legacy, parent_legacy, grandparent_legacy, config_legacy}) {
				ec.clear();
				if (legacy_path != path && std::filesystem::exists(legacy_path, ec)) {
					std::filesystem::create_directories(path.parent_path(), ec);
					ec.clear();
					std::filesystem::copy_file(legacy_path, path, std::filesystem::copy_options::skip_existing, ec);
					resolved_path = ec ? legacy_path : path;
					break;
				}
			}
		}
		std::ifstream file(resolved_path, std::ios::binary | std::ios::ate);
		if (!file.is_open()) {
			return {};
		}
		const std::streamsize size = file.tellg();
		if (size <= 0 || size > kMaxCacheBytes) {
			return {};
		}
		std::vector<uint8_t> blob(static_cast<size_t>(size));
		file.seekg(0);
		file.read(reinterpret_cast<char*>(blob.data()), size);
		if (!file) {
			return {};
		}
		return blob;
	}

	[[nodiscard]] static bool matches_device(VkPhysicalDevice physical_device, const std::vector<uint8_t>& blob) noexcept {
		constexpr size_t kHeaderBytes = 4U * sizeof(uint32_t) + VK_UUID_SIZE;
		if (blob.size() < kHeaderBytes) {
			return false;
		}
		uint32_t header_size = 0;
		uint32_t header_version = 0;
		uint32_t vendor_id = 0;
		uint32_t device_id = 0;
		std::memcpy(&header_size, blob.data(), sizeof(uint32_t));
		std::memcpy(&header_version, blob.data() + sizeof(uint32_t), sizeof(uint32_t));
		std::memcpy(&vendor_id, blob.data() + 2U * sizeof(uint32_t), sizeof(uint32_t));
		std::memcpy(&device_id, blob.data() + 3U * sizeof(uint32_t), sizeof(uint32_t));
		VkPhysicalDeviceProperties properties{};
		vkGetPhysicalDeviceProperties(physical_device, &properties);
		return header_size >= kHeaderBytes
			&& header_version == static_cast<uint32_t>(VK_PIPELINE_CACHE_HEADER_VERSION_ONE)
			&& vendor_id == properties.vendorID
			&& device_id == properties.deviceID
			&& std::memcmp(blob.data() + 4U * sizeof(uint32_t), properties.pipelineCacheUUID, VK_UUID_SIZE) == 0;
	}

	[[nodiscard]] static bool has_valid_cache(
		VkPhysicalDevice physical_device,
		std::string_view shader_name,
		ShaderOptimizationLevel opt_level = ShaderOptimizationLevel::MaxPerformance
	) noexcept {
		if (physical_device == VK_NULL_HANDLE || shader_name.empty()) {
			return false;
		}
		try {
			std::filesystem::path cache_path = cache_file_path(shader_name, opt_level);
			std::vector<uint8_t> blob = read_cache_file(cache_path);
			if (blob.size() < 1024U && opt_level == ShaderOptimizationLevel::MaxPerformance) {
				const std::filesystem::path legacy = resolve_cache_directory() / (std::string(shader_name) + ".cache");
				blob = read_cache_file(legacy);
			}
			return blob.size() >= 1024U && matches_device(physical_device, blob);
		} catch (...) {
			return false;
		}
	}

	void create(VkDevice device, VkPhysicalDevice physical_device, std::string_view shader_name, bool report_progress = true, ShaderOptimizationLevel opt_level = ShaderOptimizationLevel::MaxPerformance) {
		loaded_bytes_ = 0;
		active_opt_level_ = opt_level;
		VkPhysicalDeviceProperties dev_props{};
		vkGetPhysicalDeviceProperties(physical_device, &dev_props);
		active_device_id_ = dev_props.deviceID;
		active_driver_version_ = dev_props.driverVersion;
		std::filesystem::path cache_path = cache_file_path(shader_name, opt_level);
		std::error_code ec;
		if (!std::filesystem::exists(cache_path, ec) && opt_level == ShaderOptimizationLevel::MaxPerformance) {
			const std::filesystem::path legacy = resolve_cache_directory() / (std::string(shader_name) + ".cache");
			if (std::filesystem::exists(legacy, ec)) {
				cache_path = legacy;
			}
		}
		std::vector<uint8_t> blob = read_cache_file(cache_path);
		if (report_progress) {
			if (blob.empty()) {
				Startup::note("No pipeline cache found on disk, the first compilation will take longer...");
			} else if (!matches_device(physical_device, blob)) {
				Startup::note("Stored pipeline cache belongs to another device or driver, discarding it...");
				blob.clear();
			} else {
				Startup::note("Pipeline cache read from disk (" + std::to_string(blob.size() / 1024U) + " KiB), validating it against the device...");
			}
		} else if (!blob.empty() && !matches_device(physical_device, blob)) {
			blob.clear();
		}

		VkPipelineCacheCreateInfo cache_info{};
		cache_info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
		cache_info.initialDataSize = blob.size();
		cache_info.pInitialData = blob.empty() ? nullptr : blob.data();
		if (vkCreatePipelineCache(device, &cache_info, nullptr, &cache_) == VK_SUCCESS) {
			loaded_bytes_ = (blob.size() >= 1024U) ? blob.size() : 0U;
			return;
		}
		cache_ = VK_NULL_HANDLE;
		if (!blob.empty()) {
			cache_info.initialDataSize = 0;
			cache_info.pInitialData = nullptr;
			if (vkCreatePipelineCache(device, &cache_info, nullptr, &cache_) == VK_SUCCESS) {
				if (report_progress) {
					Startup::note("The driver rejected the stored pipeline cache, starting with an empty one...");
				}
				return;
			}
			cache_ = VK_NULL_HANDLE;
		}
		if (report_progress) {
			Startup::note("Pipeline cache unavailable, compiling without caching...");
		}
	}

	void store(VkDevice device, std::string_view shader_name, bool report_progress = true, ShaderOptimizationLevel opt_level = ShaderOptimizationLevel::MaxPerformance) noexcept {
		if (cache_ == VK_NULL_HANDLE) {
			return;
		}
		try {
			std::lock_guard<std::mutex> store_lock(store_mutex_);
			size_t size = 0;
			if (vkGetPipelineCacheData(device, cache_, &size, nullptr) != VK_SUCCESS || size == 0U) {
				return;
			}
			if (size == loaded_bytes_) {
				if (report_progress) {
					Startup::note("Pipeline cache is already up to date on disk...");
				}
				return;
			}
			std::vector<uint8_t> data(size);
			const VkResult result = vkGetPipelineCacheData(device, cache_, &size, data.data());
			if (result != VK_SUCCESS && result != VK_INCOMPLETE) {
				return;
			}
			data.resize(size);
			if (report_progress) {
				Startup::note("Saving the pipeline cache (" + std::to_string(size / 1024U) + " KiB) for faster future launches...");
			}
			const std::filesystem::path path = cache_file_path(shader_name, opt_level);
			std::error_code ec;
			std::filesystem::create_directories(path.parent_path(), ec);
			std::filesystem::path temporary = path;
			temporary += ".tmp";
			{
				std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
				if (!out.is_open()) {
					return;
				}
				out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
				if (!out.good()) {
					return;
				}
			}
			ec.clear();
			std::filesystem::rename(temporary, path, ec);
			if (ec) {
				ec.clear();
				std::filesystem::remove(path, ec);
				ec.clear();
				std::filesystem::rename(temporary, path, ec);
			}
			if (!ec) {
				loaded_bytes_ = size;
			}
		} catch (...) {
		}
	}

	[[nodiscard]] VkResult build_compute_pipeline(
		VkDevice device,
		const VkComputePipelineCreateInfo& pipeline_info,
		VkPipeline& out_pipeline,
		bool report_progress = true,
		const std::function<void(const CompileProgress&)>& progress_callback = {},
		const std::atomic<bool>* abort_flag = nullptr
	) {
		if (abort_flag != nullptr && !abort_flag->load(std::memory_order_acquire)) {
			return VK_ERROR_INITIALIZATION_FAILED;
		}
		const bool warm = loaded_bytes_ > 0U;
		TimingRecord timing = read_timing_file(active_shader_name_, active_opt_level_);
		if (timing.device_id != 0U && active_device_id_ != 0U && (timing.device_id != active_device_id_ || timing.driver_version != active_driver_version_)) {
			timing = TimingRecord{};
		}
		const double recorded_seconds = warm
			? ((timing.warm_mean_seconds > 0.0) ? timing.warm_mean_seconds : timing.warm_seconds)
			: ((timing.cold_mean_seconds > 0.0) ? timing.cold_mean_seconds : timing.cold_seconds);
		const bool has_recorded_timing = warm ? (recorded_seconds > 0.01) : (recorded_seconds > 0.1);

		if (report_progress) {
			if (!active_shader_name_.empty()) {
				Startup::note(warm
					? ("Submitting " + active_shader_name_ + " to driver (warm pipeline cache)...")
					: ("Compiling " + active_shader_name_ + " from SPIR-V..."));
			} else {
				Startup::note(warm
					? "Submitting compute pipeline to driver (warm pipeline cache)..."
					: "Compiling compute pipeline from SPIR-V...");
			}
		}

		const auto started = std::chrono::steady_clock::now();
		const VkPipelineCache cache_handle = cache_;
		VkComputePipelineCreateInfo info_copy = pipeline_info;
		if (active_opt_level_ == ShaderOptimizationLevel::DevFastCompile) {
			info_copy.flags |= VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT;
		}
		auto task = std::make_shared<CompileTask>();
		task->device = device;
		abandoned_task_.reset();

		std::thread([task, device, cache_handle, info_copy]() {
			{
				std::lock_guard<std::mutex> lock(task->mutex);
#if defined(_WIN32)
				DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &task->thread_handle, THREAD_QUERY_LIMITED_INFORMATION, FALSE, 0);
#elif defined(__APPLE__)
				task->mach_thread = mach_thread_self();
#elif defined(__linux__)
				task->pthread_id = pthread_self();
				task->has_pthread = true;
#endif
			}
			VkPipeline created{VK_NULL_HANDLE};
			const VkResult res = vkCreateComputePipelines(device, cache_handle, 1, &info_copy, nullptr, &created);
			std::lock_guard<std::mutex> lock(task->mutex);
#if defined(_WIN32)
			if (task->thread_handle != nullptr) {
				CloseHandle(task->thread_handle);
				task->thread_handle = nullptr;
			}
#elif defined(__APPLE__)
			if (task->mach_thread != MACH_PORT_NULL) {
				mach_port_deallocate(mach_task_self(), task->mach_thread);
				task->mach_thread = MACH_PORT_NULL;
			}
#elif defined(__linux__)
			task->has_pthread = false;
#endif
			task->result = res;
			task->pipeline = created;
			if (task->abandoned) {
				if (res == VK_SUCCESS && created != VK_NULL_HANDLE) {
					vkDestroyPipeline(device, created, nullptr);
					task->pipeline = VK_NULL_HANDLE;
				}
				if (task->pipeline_layout != VK_NULL_HANDLE) {
					vkDestroyPipelineLayout(device, task->pipeline_layout, nullptr);
					task->pipeline_layout = VK_NULL_HANDLE;
				}
				if (task->descriptor_set_layout != VK_NULL_HANDLE) {
					vkDestroyDescriptorSetLayout(device, task->descriptor_set_layout, nullptr);
					task->descriptor_set_layout = VK_NULL_HANDLE;
				}
				if (task->shader_module != VK_NULL_HANDLE) {
					vkDestroyShaderModule(device, task->shader_module, nullptr);
					task->shader_module = VK_NULL_HANDLE;
				}
				if (task->pipeline_cache != VK_NULL_HANDLE) {
					vkDestroyPipelineCache(device, task->pipeline_cache, nullptr);
					task->pipeline_cache = VK_NULL_HANDLE;
				}
			}
			task->finished = true;
			task->cv.notify_all();
		}).detach();

		std::string initial_stage = warm ? "Validating warm pipeline cache" : "Compiling SPIR-V compute shader";
		if (!active_shader_name_.empty()) {
			initial_stage += ": " + active_shader_name_;
		}
		if (console_progress_enabled()) {
			const char* label = active_shader_name_.empty() ? "compute pipeline" : active_shader_name_.c_str();
			std::printf("  [shader] %s (%s): %s (%zu KiB)...\n",
				label,
				shader_optimization_level_key(active_opt_level_),
				warm ? "loading warm PSO cache" : "compiling SPIR-V from scratch",
				warm ? (loaded_bytes_ / 1024U) : (active_spirv_bytes_ / 1024U));
			std::fflush(stdout);
		}
		if (report_progress) {
			Startup::set_compilation_state(true, 0.0f, initial_stage, 0.0, !has_recorded_timing, 0.0);
		}
		if (progress_callback) {
			progress_callback(CompileProgress{0.0f, 0.0, 0.0, !has_recorded_timing, initial_stage});
		}

		double last_cpu_seconds = 0.0;
		auto last_console_report = started;
		for (;;) {
			double cpu_seconds = last_cpu_seconds;
			{
				std::unique_lock<std::mutex> lock(task->mutex);
				if (task->cv.wait_for(lock, std::chrono::milliseconds(80), [&]() { return task->finished; })) {
					break;
				}
				cpu_seconds = std::max(last_cpu_seconds, query_compile_cpu_seconds(*task));
			}
			const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
			const bool aborted = abort_flag != nullptr && !abort_flag->load(std::memory_order_acquire);
			if (aborted) {
				std::lock_guard<std::mutex> lock(task->mutex);
				if (!task->finished) {
					task->abandoned = true;
					abandoned_task_ = task;
					register_abandoned_task(task);
					return VK_ERROR_INITIALIZATION_FAILED;
				}
				break;
			}

			const bool cpu_active = (cpu_seconds - last_cpu_seconds) > 0.002;
			last_cpu_seconds = cpu_seconds;

			const bool within_recorded = has_recorded_timing && (elapsed <= recorded_seconds);
			const bool indeterminate = !within_recorded;
			const float comp_fraction = within_recorded
				? std::clamp(static_cast<float>(elapsed / recorded_seconds), 0.01f, 0.98f)
				: 0.0f;

			const char* shader_label = active_shader_name_.empty() ? "SPIR-V" : active_shader_name_.c_str();
			char stage_buf[224];
			if (warm) {
				std::snprintf(stage_buf, sizeof(stage_buf), "%s: %s (warm cache)", within_recorded ? "Loading cached GPU pipeline" : "Validating cached GPU pipeline", shader_label);
			} else if (!has_recorded_timing) {
				std::snprintf(stage_buf, sizeof(stage_buf), "Compiling %s %s", shader_label, cpu_active ? "(active CPU work) " : "(driver compiling)");
			} else if (within_recorded) {
				std::snprintf(stage_buf, sizeof(stage_buf), "Compiling %s %s", shader_label, cpu_active ? "(active CPU work) " : "(driver compiling)");
			} else {
				std::snprintf(stage_buf, sizeof(stage_buf), "Compiling %s (exceeding prior %.0fs)", shader_label, recorded_seconds);
			}

			char detail_buf[288];
			if (cpu_seconds > 0.05) {
				if (cpu_seconds >= 60.0) {
					const int cpu_min = static_cast<int>(cpu_seconds / 60.0);
					const double cpu_rem = cpu_seconds - 60.0 * static_cast<double>(cpu_min);
					std::snprintf(detail_buf, sizeof(detail_buf), "%s · CPU %d m %04.1f s", stage_buf, cpu_min, cpu_rem);
				} else {
					std::snprintf(detail_buf, sizeof(detail_buf), "%s · CPU %.1f s", stage_buf, cpu_seconds);
				}
			} else {
				std::snprintf(detail_buf, sizeof(detail_buf), "%s", stage_buf);
			}

			if (console_progress_enabled()) {
				const auto now_tp = std::chrono::steady_clock::now();
				if (std::chrono::duration<double>(now_tp - last_console_report).count() >= 2.0) {
					last_console_report = now_tp;
					if (within_recorded) {
						std::printf("  [shader] %s: %d%% (%.1fs / ~%.1fs, CPU %.1fs)\n",
							shader_label,
							static_cast<int>(comp_fraction * 100.0f),
							elapsed,
							recorded_seconds,
							cpu_seconds);
					} else {
						std::printf("  [shader] %s: compiling... (%.1fs elapsed, CPU %.1fs)\n",
							shader_label,
							elapsed,
							cpu_seconds);
					}
					std::fflush(stdout);
				}
			}
			if (report_progress) {
				Startup::set_compilation_state(true, comp_fraction, detail_buf, elapsed, indeterminate, cpu_seconds);
			}
			if (progress_callback) {
				progress_callback(CompileProgress{comp_fraction, elapsed, cpu_seconds, indeterminate, stage_buf});
			}
		}

		const double total_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
		if (task->result == VK_SUCCESS) {
			if (console_progress_enabled()) {
				const char* label = active_shader_name_.empty() ? "compute pipeline" : active_shader_name_.c_str();
				std::printf("  [shader] %s: ready in %.3fs (%s, CPU %.2fs)\n",
					label,
					total_elapsed,
					warm ? "warm cache hit" : "cold compile",
					last_cpu_seconds);
				std::fflush(stdout);
			}
			out_pipeline = task->pipeline;
			if (warm) {
				timing.warm_seconds = total_elapsed;
				++timing.warm_samples;
				const double delta = total_elapsed - timing.warm_mean_seconds;
				timing.warm_mean_seconds += delta / static_cast<double>(timing.warm_samples);
				const double delta2 = total_elapsed - timing.warm_mean_seconds;
				timing.warm_m2 += delta * delta2;
			} else {
				timing.cold_seconds = total_elapsed;
				timing.ema_cold_seconds = (timing.ema_cold_seconds > 0.0)
					? (0.7 * timing.ema_cold_seconds + 0.3 * total_elapsed)
					: total_elapsed;
				++timing.cold_samples;
				const double delta = total_elapsed - timing.cold_mean_seconds;
				timing.cold_mean_seconds += delta / static_cast<double>(timing.cold_samples);
				const double delta2 = total_elapsed - timing.cold_mean_seconds;
				timing.cold_m2 += delta * delta2;
			}
			timing.device_id = active_device_id_;
			timing.driver_version = active_driver_version_;
			timing.last_compile_timestamp = static_cast<int64_t>(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
			timing.cpu_seconds = last_cpu_seconds;
			timing.last_spirv_bytes = static_cast<uint64_t>(active_spirv_bytes_);
			if (cache_ != VK_NULL_HANDLE) {
				size_t pso_sz = 0;
				if (vkGetPipelineCacheData(device, cache_, &pso_sz, nullptr) == VK_SUCCESS) {
					timing.pso_cache_bytes = static_cast<uint64_t>(pso_sz);
				}
			}
			write_timing_file(active_shader_name_, timing, active_opt_level_);
			if (report_progress) {
				const double total_ms = total_elapsed * 1000.0;
				char text[128];
				std::snprintf(text, sizeof(text), "Compute pipeline ready in %.0f ms (%s)...", total_ms, warm ? "pipeline cache hit" : "compiled from scratch");
				Startup::note(text);
				Startup::set_compilation_state(true, 1.0f, "Pipeline compilation complete", total_elapsed, false, last_cpu_seconds);
			}
			if (progress_callback) {
				progress_callback(CompileProgress{1.0f, total_elapsed, last_cpu_seconds, false, "Pipeline compilation complete"});
			}
		}
		if (report_progress) {
			Startup::set_compilation_state(false, 1.0f, "", total_elapsed, false, last_cpu_seconds);
		}
		return task->result;
	}

	void destroy(VkDevice device) noexcept {
		if (cache_ != VK_NULL_HANDLE && device != VK_NULL_HANDLE) {
			vkDestroyPipelineCache(device, cache_, nullptr);
			cache_ = VK_NULL_HANDLE;
		}
		loaded_bytes_ = 0;
	}
};

}
