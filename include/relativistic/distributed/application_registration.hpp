#pragma once

#include "relativistic/core/engine_log.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <unistd.h>
#else
#include <unistd.h>
#endif

namespace Relativistic::Distributed {

class ApplicationRegistration {
public:
	static void register_cluster_worker() noexcept {
		try {
			const std::filesystem::path executable = current_executable_path();
			if (executable.empty()) {
				return;
			}
#if defined(_WIN32)
			register_win32(executable);
#elif defined(__APPLE__)
			register_macos(executable);
#else
			register_linux(executable);
#endif
		} catch (...) {
		}
	}

private:
	[[nodiscard]] static std::filesystem::path current_executable_path() {
		std::error_code ec;
#if defined(_WIN32)
		wchar_t buffer[32768]{};
		const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(sizeof(buffer) / sizeof(wchar_t)));
		if (length > 0 && length < sizeof(buffer) / sizeof(wchar_t)) {
			return std::filesystem::path(buffer);
		}
#elif defined(__APPLE__)
		char buffer[4096]{};
		uint32_t size = static_cast<uint32_t>(sizeof(buffer));
		if (_NSGetExecutablePath(buffer, &size) == 0) {
			return std::filesystem::weakly_canonical(std::filesystem::path(buffer), ec);
		}
#else
		const std::filesystem::path link("/proc/self/exe");
		const std::filesystem::path resolved = std::filesystem::read_symlink(link, ec);
		if (!ec && !resolved.empty()) {
			return resolved;
		}
#endif
		return {};
	}

#if defined(_WIN32)
	static void set_registry_string(HKEY root, const wchar_t* subkey, const wchar_t* value_name, const std::wstring& data) noexcept {
		HKEY handle = nullptr;
		if (RegCreateKeyExW(root, subkey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &handle, nullptr) != ERROR_SUCCESS) {
			return;
		}
		const DWORD bytes = static_cast<DWORD>((data.size() + 1U) * sizeof(wchar_t));
		RegSetValueExW(handle, value_name, 0, REG_SZ, reinterpret_cast<const BYTE*>(data.c_str()), bytes);
		RegCloseKey(handle);
	}

	static void register_win32(const std::filesystem::path& executable) {
		using SetAppIdFn = HRESULT(WINAPI*)(PCWSTR);
		if (const HMODULE shell = LoadLibraryW(L"shell32.dll")) {
			if (const auto set_id = reinterpret_cast<SetAppIdFn>(reinterpret_cast<void*>(GetProcAddress(shell, "SetCurrentProcessExplicitAppUserModelID")))) {
				set_id(L"Wartets.RelativisticEngine.ClusterWorker");
			}
			FreeLibrary(shell);
		}

		const std::wstring exe_wide = executable.wstring();
		const std::wstring dir_wide = executable.parent_path().wstring();
		const std::wstring command_wide = L"\"" + exe_wide + L"\" \"%1\"";
		const std::wstring icon_wide = exe_wide + L",0";

		set_registry_string(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\ClusterWorker.exe", nullptr, exe_wide);
		set_registry_string(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\ClusterWorker.exe", L"Path", dir_wide);
		set_registry_string(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\ClusterWorker.exe", L"FriendlyAppName", L"Relativistic Engine Cluster Worker");
		set_registry_string(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\ClusterWorker.exe\\DefaultIcon", nullptr, icon_wide);
		set_registry_string(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\ClusterWorker.exe\\shell\\open\\command", nullptr, command_wide);
		set_registry_string(HKEY_CURRENT_USER, L"Software\\Wartets\\RelativisticEngine\\ClusterWorker", L"ExecutablePath", exe_wide);
		set_registry_string(HKEY_CURRENT_USER, L"Software\\Wartets\\RelativisticEngine\\ClusterWorker", L"AppUserModelID", L"Wartets.RelativisticEngine.ClusterWorker");
	}
#elif defined(__APPLE__)
	static void register_macos(const std::filesystem::path& executable) {
		const char* home = std::getenv("HOME");
		if (home == nullptr || home[0] == '\0') {
			return;
		}
		std::error_code ec;
		const std::filesystem::path support_dir = std::filesystem::path(home) / "Library" / "Application Support" / "RelativisticEngine";
		std::filesystem::create_directories(support_dir, ec);
		const std::filesystem::path plist_path = support_dir / "ClusterWorker.plist";
		std::ofstream out(plist_path, std::ios::trunc);
		if (!out.is_open()) {
			return;
		}
		out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		    << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		    << "<plist version=\"1.0\">\n"
		    << "<dict>\n"
		    << "\t<key>CFBundleIdentifier</key>\n"
		    << "\t<string>com.wartets.relativistic.cluster-worker</string>\n"
		    << "\t<key>CFBundleName</key>\n"
		    << "\t<string>Relativistic Engine Cluster Worker</string>\n"
		    << "\t<key>CFBundleExecutable</key>\n"
		    << "\t<string>" << executable.generic_string() << "</string>\n"
		    << "</dict>\n"
		    << "</plist>\n";
	}
#else
	static void register_linux(const std::filesystem::path& executable) {
		const char* data_home = std::getenv("XDG_DATA_HOME");
		std::filesystem::path apps_dir;
		if (data_home != nullptr && data_home[0] != '\0') {
			apps_dir = std::filesystem::path(data_home) / "applications";
		} else if (const char* home = std::getenv("HOME"); home != nullptr && home[0] != '\0') {
			apps_dir = std::filesystem::path(home) / ".local" / "share" / "applications";
		} else {
			return;
		}
		std::error_code ec;
		std::filesystem::create_directories(apps_dir, ec);
		if (ec) {
			return;
		}
		const std::filesystem::path desktop_file = apps_dir / "relativistic-cluster-worker.desktop";
		std::ofstream out(desktop_file, std::ios::trunc);
		if (!out.is_open()) {
			return;
		}
		std::filesystem::path icon_path;
		std::filesystem::path base = executable.parent_path();
		for (size_t depth = 0; depth <= 3 && !base.empty() && icon_path.empty(); ++depth) {
			for (const char* rel : {"resources/icon.ico", "assets/icon.ico", "share/relativistic-engine/assets/icon.ico"}) {
				const std::filesystem::path candidate = base / rel;
				ec.clear();
				if (std::filesystem::is_regular_file(candidate, ec)) {
					icon_path = candidate;
					break;
				}
			}
			const std::filesystem::path parent = base.parent_path();
			if (parent == base) {
				break;
			}
			base = parent;
		}
		out << "[Desktop Entry]\n"
		    << "Type=Application\n"
		    << "Name=Relativistic Engine Cluster Worker\n"
		    << "Comment=Distributed Compute Node for Relativistic Engine\n"
		    << "Exec=\"" << executable.generic_string() << "\"\n";
		if (!icon_path.empty()) {
			out << "Icon=" << icon_path.generic_string() << "\n";
		}
		out << "Terminal=false\n"
		    << "Categories=Science;Physics;Engineering;\n"
		    << "StartupWMClass=ClusterWorker\n";
	}
#endif
};

}
