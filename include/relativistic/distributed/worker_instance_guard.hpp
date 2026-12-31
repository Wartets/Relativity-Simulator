#pragma once

#include <filesystem>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace Relativistic::Distributed {

class WorkerInstanceGuard {
private:
#if defined(_WIN32)
	HANDLE mutex_handle_{nullptr};
#else
	int lock_fd_{-1};
	std::string lock_path_{};
#endif

public:
	WorkerInstanceGuard() = default;

	~WorkerInstanceGuard() noexcept {
		release();
	}

	WorkerInstanceGuard(const WorkerInstanceGuard&) = delete;
	WorkerInstanceGuard& operator=(const WorkerInstanceGuard&) = delete;

	[[nodiscard]] bool acquire() noexcept {
#if defined(_WIN32)
		if (mutex_handle_ != nullptr) {
			return true;
		}
		HANDLE handle = CreateMutexW(nullptr, FALSE, L"Local\\RelativisticEngine.ClusterWorker.SingleInstance");
		if (handle == nullptr) {
			return false;
		}
		if (GetLastError() == ERROR_ALREADY_EXISTS) {
			CloseHandle(handle);
			return false;
		}
		mutex_handle_ = handle;
		return true;
#else
		if (lock_fd_ >= 0) {
			return true;
		}
		try {
			std::error_code ec;
			const std::filesystem::path dir = std::filesystem::temp_directory_path(ec);
			if (ec) {
				return false;
			}
			lock_path_ = (dir / ("relativistic-cluster-worker-" + std::to_string(static_cast<unsigned long>(::getuid())) + ".lock")).string();
			const int fd = ::open(lock_path_.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
			if (fd < 0) {
				return false;
			}
			if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
				::close(fd);
				return false;
			}
			char identifier[32];
			const int length = std::snprintf(identifier, sizeof(identifier), "%ld\n", static_cast<long>(::getpid()));
			if (::ftruncate(fd, 0) == 0 && length > 0) {
				static_cast<void>(::write(fd, identifier, static_cast<size_t>(length)));
			}
			lock_fd_ = fd;
			return true;
		} catch (...) {
			return false;
		}
#endif
	}

	void release() noexcept {
#if defined(_WIN32)
		if (mutex_handle_ != nullptr) {
			CloseHandle(mutex_handle_);
			mutex_handle_ = nullptr;
		}
#else
		if (lock_fd_ >= 0) {
			::flock(lock_fd_, LOCK_UN);
			::close(lock_fd_);
			lock_fd_ = -1;
		}
#endif
	}

	static void activate_existing_instance() noexcept {
#if defined(_WIN32)
		try {
			HWND target = FindWindowW(nullptr, L"Relativistic Engine - Cluster Worker");
			if (target == nullptr || IsWindowVisible(target) == FALSE) {
				return;
			}
			if (IsIconic(target) != FALSE) {
				ShowWindow(target, SW_RESTORE);
			}
			SetForegroundWindow(target);
		} catch (...) {
		}
#endif
	}
};

}
