#pragma once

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

namespace Relativistic::Startup {

class StartupApplicationRegistration {
public:
	static void register_engine() noexcept {
		try {
			const std::filesystem::path executable = current_executable_path();
			if (executable.empty()) {
				return;
			}
#if defined(_WIN32)
			register_win32_app(
				executable,
				L"Wartets.RelativisticEngine",
				L"RelativisticEngine.exe",
				L"Relativistic Engine",
				L"Software\\Wartets\\RelativisticEngine\\Engine"
			);
#elif defined(__APPLE__)
			register_macos_app(executable, "RelativisticEngine.plist", "com.wartets.relativistic.engine", "Relativistic Engine");
#else
			register_linux_app(
				executable,
				"relativistic-engine.desktop",
				"Relativistic Engine",
				"Deterministic Spacetime Simulation and Raytracing Engine",
				"RelativisticEngine",
				false
			);
#endif
		} catch (...) {
		}
	}

	static void register_headless_exporter() noexcept {
		try {
			const std::filesystem::path executable = current_executable_path();
			if (executable.empty()) {
				return;
			}
#if defined(_WIN32)
			register_win32_app(
				executable,
				L"Wartets.RelativisticEngine.HeadlessExporter",
				L"HeadlessExporter.exe",
				L"Relativistic Engine Headless Exporter",
				L"Software\\Wartets\\RelativisticEngine\\HeadlessExporter"
			);
#elif defined(__APPLE__)
			register_macos_app(executable, "HeadlessExporter.plist", "com.wartets.relativistic.headless-exporter", "Relativistic Engine Headless Exporter");
#else
			register_linux_app(
				executable,
				"relativistic-headless-exporter.desktop",
				"Relativistic Engine Headless Exporter",
				"Headless Batch Exporter and Verification Tool for Relativistic Engine",
				"HeadlessExporter",
				true
			);
#endif
		} catch (...) {
		}
	}

private:
	[[nodiscard]] static std::filesystem::path resolve_icon_path(const std::filesystem::path& executable) {
		std::error_code ec;
		std::filesystem::path base = executable.parent_path();
		for (size_t depth = 0; depth <= 3 && !base.empty(); ++depth) {
			for (const char* rel : {"resources/icon.ico", "assets/icon.ico", "share/relativistic-engine/assets/icon.ico"}) {
				const std::filesystem::path candidate = base / rel;
				ec.clear();
				if (std::filesystem::is_regular_file(candidate, ec)) {
					return candidate;
				}
			}
			const std::filesystem::path parent = base.parent_path();
			if (parent == base) {
				break;
			}
			base = parent;
		}
		return {};
	}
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

	static void register_win32_app(
		const std::filesystem::path& executable,
		const wchar_t* app_user_model_id,
		const wchar_t* exe_name,
		const wchar_t* friendly_name,
		const wchar_t* vendor_key
	) {
		using SetAppIdFn = HRESULT(WINAPI*)(PCWSTR);
		if (const HMODULE shell = LoadLibraryW(L"shell32.dll")) {
			if (const auto set_id = reinterpret_cast<SetAppIdFn>(reinterpret_cast<void*>(GetProcAddress(shell, "SetCurrentProcessExplicitAppUserModelID")))) {
				set_id(app_user_model_id);
			}
			FreeLibrary(shell);
		}

		const std::wstring exe_wide = executable.wstring();
		const std::wstring dir_wide = executable.parent_path().wstring();
		const std::wstring command_wide = L"\"" + exe_wide + L"\" \"%1\"";
		const std::wstring icon_wide = exe_wide + L",0";
		const std::wstring app_paths = std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\") + exe_name;
		const std::wstring classes_app = std::wstring(L"Software\\Classes\\Applications\\") + exe_name;

		set_registry_string(HKEY_CURRENT_USER, app_paths.c_str(), nullptr, exe_wide);
		set_registry_string(HKEY_CURRENT_USER, app_paths.c_str(), L"Path", dir_wide);
		set_registry_string(HKEY_CURRENT_USER, classes_app.c_str(), L"FriendlyAppName", friendly_name);
		set_registry_string(HKEY_CURRENT_USER, (classes_app + L"\\DefaultIcon").c_str(), nullptr, icon_wide);
		set_registry_string(HKEY_CURRENT_USER, (classes_app + L"\\shell\\open\\command").c_str(), nullptr, command_wide);
		set_registry_string(HKEY_CURRENT_USER, vendor_key, L"ExecutablePath", exe_wide);
		set_registry_string(HKEY_CURRENT_USER, vendor_key, L"AppUserModelID", app_user_model_id);
	}
#elif defined(__APPLE__)
	static void register_macos_app(
		const std::filesystem::path& executable,
		const char* plist_name,
		const char* bundle_id,
		const char* bundle_name
	) {
		const char* home = std::getenv("HOME");
		if (home == nullptr || home[0] == '\0') {
			return;
		}
		std::error_code ec;
		const std::filesystem::path support_dir = std::filesystem::path(home) / "Library" / "Application Support" / "RelativisticEngine";
		std::filesystem::create_directories(support_dir, ec);
		const std::filesystem::path plist_path = support_dir / plist_name;
		std::ofstream out(plist_path, std::ios::trunc);
		if (!out.is_open()) {
			return;
		}
		const std::filesystem::path icon_path = resolve_icon_path(executable);
		out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		    << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		    << "<plist version=\"1.0\">\n"
		    << "<dict>\n"
		    << "\t<key>CFBundleIdentifier</key>\n"
		    << "\t<string>" << bundle_id << "</string>\n"
		    << "\t<key>CFBundleName</key>\n"
		    << "\t<string>" << bundle_name << "</string>\n"
		    << "\t<key>CFBundleExecutable</key>\n"
		    << "\t<string>" << executable.generic_string() << "</string>\n";
		if (!icon_path.empty()) {
			out << "\t<key>CFBundleIconFile</key>\n"
			    << "\t<string>" << icon_path.generic_string() << "</string>\n";
		}
		out << "</dict>\n"
		    << "</plist>\n";
	}
#else
	static void register_linux_app(
		const std::filesystem::path& executable,
		const char* desktop_name,
		const char* app_name,
		const char* comment,
		const char* wm_class,
		bool terminal
	) {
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
		const std::filesystem::path desktop_file = apps_dir / desktop_name;
		std::ofstream out(desktop_file, std::ios::trunc);
		if (!out.is_open()) {
			return;
		}
		const std::filesystem::path icon_path = resolve_icon_path(executable);
		out << "[Desktop Entry]\n"
		    << "Type=Application\n"
		    << "Name=" << app_name << "\n"
		    << "Comment=" << comment << "\n"
		    << "Exec=\"" << executable.generic_string() << "\"\n";
		if (!icon_path.empty()) {
			out << "Icon=" << icon_path.generic_string() << "\n";
		}
		out << "Terminal=" << (terminal ? "true" : "false") << "\n"
		    << "Categories=Science;Physics;Engineering;\n"
		    << "StartupWMClass=" << wm_class << "\n";
	}
#endif
};

}
