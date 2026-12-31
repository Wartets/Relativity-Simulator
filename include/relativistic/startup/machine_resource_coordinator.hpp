#pragma once

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif

namespace Relativistic::Startup {

enum class MachineAppRole : uint32_t {
	Engine = 0,
	ClusterWorker = 1,
	HeadlessExporter = 2
};

struct MachineResourceSummary {
	uint32_t total_logical_cores{1};
	uint32_t engine_instances{0};
	uint32_t worker_instances{0};
	uint32_t headless_instances{0};
	uint32_t total_instances{0};
	uint32_t recommended_threads{1};
	bool gpu_shared{false};
};

class MachineResourceCoordinator {
public:
	[[nodiscard]] static std::filesystem::path registry_directory() {
		std::error_code ec;
		std::filesystem::path base = std::filesystem::temp_directory_path(ec);
		if (ec || base.empty()) {
			base = ".";
		}
		return base / "relativistic-engine-instances";
	}

	[[nodiscard]] static uint64_t current_pid() noexcept {
#if defined(_WIN32)
		return static_cast<uint64_t>(GetCurrentProcessId());
#else
		return static_cast<uint64_t>(::getpid());
#endif
	}

	[[nodiscard]] static bool is_process_alive(uint64_t pid) noexcept {
		if (pid == 0ULL) {
			return false;
		}
#if defined(_WIN32)
		const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
		if (handle == nullptr) {
			return GetLastError() == ERROR_ACCESS_DENIED;
		}
		DWORD exit_code = 0;
		const BOOL ok = GetExitCodeProcess(handle, &exit_code);
		CloseHandle(handle);
		return ok != FALSE && exit_code == STILL_ACTIVE;
#else
		if (::kill(static_cast<pid_t>(pid), 0) == 0) {
			return true;
		}
		return errno == EPERM;
#endif
	}

	[[nodiscard]] static std::string_view role_tag(MachineAppRole role) noexcept {
		switch (role) {
			case MachineAppRole::Engine: return "engine";
			case MachineAppRole::ClusterWorker: return "worker";
			case MachineAppRole::HeadlessExporter: return "headless";
		}
		return "unknown";
	}

	[[nodiscard]] static MachineResourceSummary query_summary(MachineAppRole self_role, size_t requested_threads = 0) {
		MachineResourceSummary summary{};
		summary.total_logical_cores = std::max(1U, std::thread::hardware_concurrency());

		std::error_code ec;
		const std::filesystem::path dir = registry_directory();
		if (std::filesystem::exists(dir, ec)) {
			for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
				if (!it->is_regular_file(ec)) {
					continue;
				}
				std::ifstream in(it->path());
				uint32_t role_val = 0;
				uint64_t pid = 0;
				if (!(in >> role_val >> pid) || !is_process_alive(pid)) {
					in.close();
					std::filesystem::remove(it->path(), ec);
					continue;
				}
				switch (static_cast<MachineAppRole>(role_val)) {
					case MachineAppRole::Engine: ++summary.engine_instances; break;
					case MachineAppRole::ClusterWorker: ++summary.worker_instances; break;
					case MachineAppRole::HeadlessExporter: ++summary.headless_instances; break;
				}
			}
		}

		summary.total_instances = summary.engine_instances + summary.worker_instances + summary.headless_instances;
		if (summary.total_instances == 0U) {
			summary.total_instances = 1U;
		}
		summary.gpu_shared = summary.total_instances > 1U;

		if (requested_threads > 0U) {
			summary.recommended_threads = static_cast<uint32_t>(std::min<size_t>(requested_threads, summary.total_logical_cores));
			return summary;
		}

		if (summary.total_instances <= 1U) {
			summary.recommended_threads = summary.total_logical_cores;
			return summary;
		}

		const uint32_t reserved_for_ui = (summary.engine_instances > 0U && self_role != MachineAppRole::Engine && summary.total_logical_cores >= 4U) ? 2U : 0U;
		const uint32_t pool_cores = std::max(1U, summary.total_logical_cores - reserved_for_ui);
		const uint32_t share_denom = (self_role == MachineAppRole::Engine) ? summary.total_instances : std::max(1U, summary.worker_instances + summary.headless_instances);
		summary.recommended_threads = std::max(1U, pool_cores / share_denom);
		return summary;
	}
};

class MachineResourceLease {
private:
	std::filesystem::path file_path_{};
	bool active_{false};

public:
	MachineResourceLease() = default;
	~MachineResourceLease() noexcept {
		release();
	}

	MachineResourceLease(const MachineResourceLease&) = delete;
	MachineResourceLease& operator=(const MachineResourceLease&) = delete;

	void acquire(MachineAppRole role) noexcept {
		if (active_) {
			return;
		}
		try {
			std::error_code ec;
			const std::filesystem::path dir = MachineResourceCoordinator::registry_directory();
			std::filesystem::create_directories(dir, ec);
			const uint64_t pid = MachineResourceCoordinator::current_pid();
			file_path_ = dir / (std::string(MachineResourceCoordinator::role_tag(role)) + "_" + std::to_string(pid) + ".slot");
			std::ofstream out(file_path_, std::ios::trunc);
			if (out.is_open()) {
				out << static_cast<uint32_t>(role) << " " << pid << "\n";
				active_ = true;
			}
		} catch (...) {
		}
	}

	void release() noexcept {
		if (!active_ || file_path_.empty()) {
			return;
		}
		std::error_code ec;
		std::filesystem::remove(file_path_, ec);
		file_path_.clear();
		active_ = false;
	}
};

}
