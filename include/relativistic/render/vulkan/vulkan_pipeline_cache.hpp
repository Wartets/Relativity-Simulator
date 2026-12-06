#pragma once

#include "relativistic/core/engine_log.hpp"
#include "relativistic/startup/startup_progress.hpp"
#include <vulkan/vulkan.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <optional>
#include <string>
#include <string_view>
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
#include <mach-o/dyld.h>
#elif defined(__FreeBSD__)
#include <sys/types.h>
#include <sys/sysctl.h>
#include <unistd.h>
#elif defined(__linux__) || defined(__unix__)
#include <unistd.h>
#endif

namespace Relativistic::Render {

class VulkanPipelineCache {
private:
	static constexpr const char* kCacheDirectory = "cache/shaders";
	static constexpr std::streamsize kMaxCacheBytes = 256LL * 1024LL * 1024LL;

	VkPipelineCache cache_{VK_NULL_HANDLE};
	size_t loaded_bytes_{0};

public:
	VulkanPipelineCache() = default;

	[[nodiscard]] VkPipelineCache handle() const noexcept {
		return cache_;
	}

	[[nodiscard]] size_t loaded_bytes() const noexcept {
		return loaded_bytes_;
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
			"shaders", "../shaders", "./shaders", "../../shaders", "build/shaders", "build-release/shaders", "bin/shaders",
			"../Resources", "../Resources/shaders", "../../Resources/shaders", "Resources/shaders",
			"../share/relativistic-engine/shaders", "../share/relativistic/shaders",
			"/opt/homebrew/share/relativistic-engine/shaders",
			"/usr/local/share/relativistic-engine/shaders",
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

	[[nodiscard]] static std::filesystem::path cache_file_path(std::string_view shader_name) {
		return resolve_cache_directory() / (std::string(shader_name) + ".cache");
	}

	[[nodiscard]] static std::vector<uint8_t> read_cache_file(const std::filesystem::path& path) {
		std::error_code ec;
		std::filesystem::path resolved_path = path;
		if (!std::filesystem::exists(resolved_path, ec)) {
			const std::filesystem::path local_legacy = std::filesystem::path(kCacheDirectory) / path.filename();
			const std::filesystem::path config_legacy = std::filesystem::path("config/pipeline_cache") / path.filename();
			for (const auto& legacy_path : {local_legacy, config_legacy}) {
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

	void create(VkDevice device, VkPhysicalDevice physical_device, std::string_view shader_name) {
		loaded_bytes_ = 0;
		std::vector<uint8_t> blob = read_cache_file(cache_file_path(shader_name));
		if (blob.empty()) {
			Startup::note("No pipeline cache found on disk, the first compilation will take longer...");
		} else if (!matches_device(physical_device, blob)) {
			Startup::note("Stored pipeline cache belongs to another device or driver, discarding it...");
			blob.clear();
		} else {
			Startup::note("Pipeline cache read from disk (" + std::to_string(blob.size() / 1024U) + " KiB), validating it against the device...");
		}

		VkPipelineCacheCreateInfo cache_info{};
		cache_info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
		cache_info.initialDataSize = blob.size();
		cache_info.pInitialData = blob.empty() ? nullptr : blob.data();
		if (vkCreatePipelineCache(device, &cache_info, nullptr, &cache_) == VK_SUCCESS) {
			loaded_bytes_ = blob.size();
			return;
		}
		cache_ = VK_NULL_HANDLE;
		if (!blob.empty()) {
			cache_info.initialDataSize = 0;
			cache_info.pInitialData = nullptr;
			if (vkCreatePipelineCache(device, &cache_info, nullptr, &cache_) == VK_SUCCESS) {
				Startup::note("The driver rejected the stored pipeline cache, starting with an empty one...");
				return;
			}
			cache_ = VK_NULL_HANDLE;
		}
		Startup::note("Pipeline cache unavailable, compiling without caching...");
	}

	void store(VkDevice device, std::string_view shader_name) noexcept {
		if (cache_ == VK_NULL_HANDLE) {
			return;
		}
		try {
			size_t size = 0;
			if (vkGetPipelineCacheData(device, cache_, &size, nullptr) != VK_SUCCESS || size == 0U) {
				return;
			}
			if (size == loaded_bytes_) {
				Startup::note("Pipeline cache is already up to date on disk...");
				return;
			}
			std::vector<uint8_t> data(size);
			const VkResult result = vkGetPipelineCacheData(device, cache_, &size, data.data());
			if (result != VK_SUCCESS && result != VK_INCOMPLETE) {
				return;
			}
			data.resize(size);
			Startup::note("Saving the pipeline cache (" + std::to_string(size / 1024U) + " KiB) for faster future launches...");
			const std::filesystem::path path = cache_file_path(shader_name);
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
		} catch (...) {
		}
	}

	[[nodiscard]] VkResult build_compute_pipeline(VkDevice device, const VkComputePipelineCreateInfo& pipeline_info, VkPipeline& out_pipeline) {
		const bool warm = loaded_bytes_ > 0U;
		Startup::note(warm
			? "Submitting the compute pipeline to the driver (warm pipeline cache)..."
			: "Submitting the compute pipeline to the driver (cold start, the shader is compiled from scratch)...");
		const auto started = std::chrono::steady_clock::now();
		const VkPipelineCache cache_handle = cache_;
		VkPipeline created{VK_NULL_HANDLE};
		std::future<VkResult> job = std::async(std::launch::async, [device, cache_handle, &pipeline_info, &created]() {
			return vkCreateComputePipelines(device, cache_handle, 1, &pipeline_info, nullptr, &created);
		});
		Startup::set_compilation_state(true, 0.02f, warm ? "Validating warm pipeline cache..." : "Parsing SPIR-V bytecode & module...", 0.0);
		while (job.wait_for(std::chrono::milliseconds(80)) != std::future_status::ready) {
			const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
			float comp_fraction = 1.0f - std::exp(-static_cast<float>(elapsed) / (warm ? 1.5f : 12.0f));
			comp_fraction = std::clamp(comp_fraction, 0.02f, 0.98f);
			const char* stage_desc = "Analyzing control flow & inlining...";
			if (comp_fraction >= 0.88f) {
				stage_desc = "Finalizing machine code & linking pipeline...";
			} else if (comp_fraction >= 0.70f) {
				stage_desc = "Generating target GPU machine code...";
			} else if (comp_fraction >= 0.50f) {
				stage_desc = "Register allocation & vectorization...";
			} else if (comp_fraction >= 0.30f) {
				stage_desc = "Loop unrolling & SSA optimizations...";
			} else if (comp_fraction >= 0.15f) {
				stage_desc = "Control flow analysis & AST construction...";
			}
			Startup::set_compilation_state(true, comp_fraction, stage_desc, elapsed);
		}
		const VkResult result = job.get();
		const double total_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
		if (result == VK_SUCCESS) {
			out_pipeline = created;
			const double total_ms = total_elapsed * 1000.0;
			char text[128];
			std::snprintf(text, sizeof(text), "Compute pipeline ready in %.0f ms (%s)...", total_ms, warm ? "pipeline cache hit" : "compiled from scratch");
			Startup::note(text);
			Startup::set_compilation_state(true, 1.0f, "Pipeline compilation complete", total_elapsed);
		}
		Startup::set_compilation_state(false, 1.0f, "", total_elapsed);
		return result;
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
