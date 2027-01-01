#pragma once

#include "relativistic/startup/application_info.hpp"
#include "relativistic/startup/application_resources.h"
#include "relativistic/startup/platform_bootstrap.hpp"
#include "relativistic/startup/startup_progress.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <future>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#if defined(_WIN32)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>

namespace Relativistic::Startup {

namespace StartupPalette {

[[nodiscard]] constexpr COLORREF color(unsigned red, unsigned green, unsigned blue) noexcept {
	return static_cast<COLORREF>(red | (green << 8U) | (blue << 16U));
}

inline constexpr COLORREF kBackground = color(14, 16, 20);
inline constexpr COLORREF kTitleBar = color(19, 21, 27);
inline constexpr COLORREF kPanelBackground = color(22, 25, 32);
inline constexpr COLORREF kPanelHeader = color(28, 32, 42);
inline constexpr COLORREF kPanelInset = color(11, 13, 17);
inline constexpr COLORREF kPanelBorder = color(48, 54, 70);
inline constexpr COLORREF kSeparator = color(38, 43, 56);

inline constexpr COLORREF kTextPrimary = color(245, 247, 250);
inline constexpr COLORREF kTextSecondary = color(146, 154, 172);
inline constexpr COLORREF kTextMuted = color(95, 103, 120);
inline constexpr COLORREF kTextHighlight = color(255, 255, 255);
inline constexpr COLORREF kAccentSymbol = color(88, 166, 255);
inline constexpr COLORREF kAccentBar = color(74, 148, 255);
inline constexpr COLORREF kAccentCompleted = color(64, 156, 118);
inline constexpr COLORREF kTextSuccess = color(96, 188, 146);
inline constexpr COLORREF kTextWarning = color(245, 180, 80);
inline constexpr COLORREF kTextError = color(255, 95, 95);

inline constexpr COLORREF kControlHover = color(38, 44, 58);
inline constexpr COLORREF kControlPressed = color(54, 62, 82);
inline constexpr COLORREF kCloseHover = color(215, 35, 45);
inline constexpr COLORREF kClosePressed = color(165, 20, 30);

inline constexpr COLORREF kButtonFill = color(26, 30, 40);
inline constexpr COLORREF kButtonHover = color(36, 42, 56);
inline constexpr COLORREF kButtonPressed = color(48, 56, 76);
inline constexpr COLORREF kButtonBorder = color(56, 64, 84);

}

class StartupWindow {
private:
	enum class Control : int {
		None = 0,
		Minimize = 1,
		Close = 2,
		Repository = 3,
		Documentation = 4,
		License = 5,
		PrecFp64 = 6,
		PrecDs = 7,
		PrecFp32 = 8,
		PrecCpu = 9,
		OptDev = 10,
		OptBalanced = 11,
		OptMax = 12,
		ArchivePrev = 13,
		ArchiveNext = 14,
		LaunchSelected = 15,
		CompileAll = 16,
		HardwareInfo = 17
	};

	struct Surface {
		HDC device{nullptr};
		HBITMAP bitmap{nullptr};
		HGDIOBJ previous{nullptr};
		int width{0};
		int height{0};

		void create(HDC reference, int target_width, int target_height) noexcept {
			device = CreateCompatibleDC(reference);
			bitmap = CreateCompatibleBitmap(reference, target_width, target_height);
			previous = (device != nullptr && bitmap != nullptr) ? SelectObject(device, bitmap) : nullptr;
			width = target_width;
			height = target_height;
		}

		void destroy() noexcept {
			if (device != nullptr) {
				if (previous != nullptr) {
					SelectObject(device, previous);
				}
				DeleteDC(device);
			}
			if (bitmap != nullptr) {
				DeleteObject(bitmap);
			}
			device = nullptr;
			bitmap = nullptr;
			previous = nullptr;
			width = 0;
			height = 0;
		}

		[[nodiscard]] bool matches(int target_width, int target_height) const noexcept {
			return device != nullptr && bitmap != nullptr && previous != nullptr && width == target_width && height == target_height;
		}

		[[nodiscard]] bool valid() const noexcept {
			return device != nullptr && bitmap != nullptr && previous != nullptr;
		}
	};

	struct Fonts {
		HFONT title{nullptr};
		HFONT body{nullptr};
		HFONT body_bold{nullptr};
		HFONT caption{nullptr};
		HFONT caption_italic{nullptr};
	};

	struct SubtaskRowRects {
		RECT title{};
		RECT metric{};
		RECT detail{};
		RECT bar{};
	};

	struct VisualSubtask {
		std::wstring id{};
		std::wstring title{};
		std::wstring detail{};
		float target_fraction{0.0f};
		float displayed_fraction{0.0f};
		uint32_t current_step{0};
		uint32_t total_steps{0};
		SubtaskStatus status{SubtaskStatus::Active};
		bool indeterminate{false};
	};

	static constexpr int kLogicalWidth = 660;
	static constexpr int kLogicalHeight = 245;
	static constexpr size_t kMaxVisibleSubtasks = 3;
	static constexpr UINT kMessageUpdate = WM_APP + 1U;
	static constexpr UINT kMessageClose = WM_APP + 2U;
	static constexpr UINT kMessageRaise = WM_APP + 3U;
	static constexpr UINT_PTR kEaseTimerId = 1;
	static constexpr UINT kEaseIntervalMs = 15;
	static constexpr UINT_PTR kClockTimerId = 2;
	static constexpr UINT kClockIntervalMs = 100;
	static constexpr const wchar_t* kWindowClassName = L"RelativisticEngineStartupWindow";
	static constexpr std::array<const wchar_t*, 4> kCommitMonoFiles{
		L"assets/fonts/CommitMonoV143/CommitMono-400-Regular.otf",
		L"assets/fonts/CommitMonoV143/CommitMono-700-Regular.otf",
		L"assets/fonts/CommitMonoV143/CommitMono-400-Italic.otf",
		L"assets/fonts/CommitMonoV143/CommitMono-700-Italic.otf"
	};

	StartupProgress* progress_{nullptr};
	std::thread thread_{};
	std::promise<bool> ready_{};
	std::atomic<HWND> hwnd_{nullptr};
	std::atomic<bool> update_pending_{false};
	HINSTANCE instance_{nullptr};
	std::chrono::steady_clock::time_point start_time_{};
	std::chrono::steady_clock::time_point end_time_{};
	std::chrono::steady_clock::time_point pause_started_{};
	std::chrono::steady_clock::duration paused_elapsed_{};
	bool clock_running_{true};
	bool clock_paused_for_selection_{false};

	UINT dpi_{96};
	int client_width_{kLogicalWidth};
	int client_height_{kLogicalHeight};
	int title_height_{34};
	int icon_size_{48};
	std::wstring font_family_{L"CommitMono"};
	std::vector<HANDLE> font_handles_{};

	RECT title_text_rect_{};
	RECT minimize_rect_{};
	RECT close_rect_{};

	RECT icon_rect_{};
	RECT hero_title_rect_{};
	RECT hero_subtitle_rect_{};
	RECT hero_tags_rect_{};

	RECT percent_rect_{};
	RECT stage_rect_{};
	RECT detail_rect_{};
	RECT bar_rect_{};
	RECT subtasks_separator_rect_{};
	std::array<SubtaskRowRects, kMaxVisibleSubtasks> subtask_rows_{};
	RECT ease_area_{};

	RECT selection_panel_rect_{};
	RECT selection_hw_rect_{};
	RECT selection_hw_detail_rect_{};
	RECT prec_label_rect_{};
	RECT prec_fp64_rect_{};
	RECT prec_ds_rect_{};
	RECT prec_fp32_rect_{};
	RECT prec_cpu_rect_{};
	RECT prec_desc_rect_{};
	RECT opt_label_rect_{};
	RECT opt_dev_rect_{};
	RECT opt_balanced_rect_{};
	RECT opt_max_rect_{};
	RECT opt_desc_rect_{};
	RECT archive_title_rect_{};
	RECT archive_label_rect_{};
	RECT archive_prev_rect_{};
	RECT archive_next_rect_{};
	RECT selection_estimate_rect_{};
	RECT launch_selected_rect_{};
	RECT compile_all_rect_{};

	RECT footer_line_rect_{};
	RECT developer_rect_{};
	RECT license_rect_{};
	RECT docs_rect_{};
	RECT repository_rect_{};

	Fonts fonts_{};
	HICON icon_{nullptr};
	bool icon_owned_{false};
	HICON class_icon_{nullptr};
	bool class_icon_owned_{false};
	HICON class_icon_sm_{nullptr};
	bool class_icon_sm_owned_{false};
	Surface backdrop_{};
	Surface frame_{};

	Control hover_{Control::None};
	Control pressed_{Control::None};
	bool tracking_mouse_{false};
	bool ease_timer_active_{false};
	bool cancelling_{false};
	bool selection_mode_{false};
	bool compile_all_armed_{false};
	StartupCatalogSummary catalog_summary_{};
	StartupShaderSelection selection_{};
	std::wstring selection_error_{};
	int archive_index_{-1};
	HWND tooltip_hwnd_{nullptr};
	Control tooltip_control_{Control::None};
	StartupPhase phase_{StartupPhase::Running};
	float displayed_fraction_{0.0f};
	float target_fraction_{0.0f};
	std::wstring stage_text_{};
	std::wstring detail_text_{};
	std::vector<VisualSubtask> subtasks_{};
	size_t visible_subtask_count_{0};

	[[nodiscard]] int px(int logical) const noexcept {
		return MulDiv(logical, static_cast<int>(dpi_), 96);
	}

	[[nodiscard]] static RECT rect_from(int left, int top, int width, int height) noexcept {
		return RECT{left, top, left + width, top + height};
	}

	static void fill_solid(HDC device, const RECT& area, COLORREF value) noexcept {
		SetBkColor(device, value);
		ExtTextOutW(device, 0, 0, ETO_OPAQUE, &area, nullptr, 0, nullptr);
	}

	static void draw_border(HDC device, const RECT& area, COLORREF border_color) noexcept {
		const HBRUSH brush = CreateSolidBrush(border_color);
		FrameRect(device, &area, brush);
		DeleteObject(brush);
	}

	static void draw_text(HDC device, const std::wstring& text, HFONT font, COLORREF value, const RECT& area, UINT flags) noexcept {
		if (text.empty()) {
			return;
		}
		const HGDIOBJ previous = SelectObject(device, font);
		SetBkMode(device, TRANSPARENT);
		SetTextColor(device, value);
		RECT target = area;
		DrawTextW(device, text.c_str(), static_cast<int>(text.size()), &target, flags);
		SelectObject(device, previous);
	}

	[[nodiscard]] UINT query_window_dpi(HWND hwnd) const noexcept {
		using DpiFunction = UINT(WINAPI*)(HWND);
		const HMODULE user32 = GetModuleHandleW(L"user32.dll");
		if (user32 != nullptr) {
			const auto function = reinterpret_cast<DpiFunction>(reinterpret_cast<void*>(GetProcAddress(user32, "GetDpiForWindow")));
			if (function != nullptr) {
				const UINT value = function(hwnd);
				if (value > 0) {
					return value;
				}
			}
		}
		const HDC screen = GetDC(nullptr);
		const int fallback = (screen != nullptr) ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
		if (screen != nullptr) {
			ReleaseDC(nullptr, screen);
		}
		return fallback > 0 ? static_cast<UINT>(fallback) : 96U;
	}

	[[nodiscard]] static std::filesystem::path resolve_asset_path(std::wstring_view relative_path) noexcept {
		namespace fs = std::filesystem;
		std::error_code ec;
		const fs::path rel(relative_path);
		const auto probe_upwards = [&ec, &rel](fs::path base, size_t max_depth) -> fs::path {
			for (size_t depth = 0; depth <= max_depth && !base.empty(); ++depth) {
				const fs::path direct = base / rel;
				ec.clear();
				if (fs::is_regular_file(direct, ec)) {
					return direct;
				}
				const fs::path shared = base / L"share" / L"relativistic-engine" / rel;
				ec.clear();
				if (fs::is_regular_file(shared, ec)) {
					return shared;
				}
				const fs::path parent = base.parent_path();
				if (parent == base) {
					break;
				}
				base = parent;
			}
			return {};
		};

		ec.clear();
		if (const fs::path from_cwd = probe_upwards(fs::current_path(ec), 4); !from_cwd.empty()) {
			return from_cwd;
		}
		if (const fs::path from_exe = probe_upwards(PlatformBootstrap::executable_directory(), 4); !from_exe.empty()) {
			return from_exe;
		}
		return {};
	}

	[[nodiscard]] static uint16_t read_be16(const uint8_t* ptr) noexcept {
		return static_cast<uint16_t>((static_cast<uint16_t>(ptr[0]) << 8U) | static_cast<uint16_t>(ptr[1]));
	}

	[[nodiscard]] static uint32_t read_be32(const uint8_t* ptr) noexcept {
		return (static_cast<uint32_t>(ptr[0]) << 24U) | (static_cast<uint32_t>(ptr[1]) << 16U) | (static_cast<uint32_t>(ptr[2]) << 8U) | static_cast<uint32_t>(ptr[3]);
	}

	[[nodiscard]] static std::wstring extract_sfnt_family_name(const std::vector<uint8_t>& data) noexcept {
		if (data.size() < 12) {
			return {};
		}
		const uint16_t num_tables = read_be16(data.data() + 4);
		if (data.size() < 12 + static_cast<size_t>(num_tables) * 16) {
			return {};
		}
		uint32_t name_offset = 0;
		uint32_t name_length = 0;
		for (uint16_t i = 0; i < num_tables; ++i) {
			const uint8_t* rec = data.data() + 12 + static_cast<size_t>(i) * 16;
			if (read_be32(rec) == 0x6E616D65U) {
				name_offset = read_be32(rec + 8);
				name_length = read_be32(rec + 12);
				break;
			}
		}
		if (name_offset == 0 || name_length < 6 || static_cast<size_t>(name_offset) + static_cast<size_t>(name_length) > data.size()) {
			return {};
		}
		const uint8_t* table = data.data() + name_offset;
		const uint16_t count = read_be16(table + 2);
		const uint16_t string_offset = read_be16(table + 4);
		if (6 + static_cast<size_t>(count) * 12 > name_length || string_offset > name_length) {
			return {};
		}
		std::wstring fallback_family;
		for (uint16_t i = 0; i < count; ++i) {
			const uint8_t* nr = table + 6 + static_cast<size_t>(i) * 12;
			const uint16_t platform_id = read_be16(nr);
			const uint16_t encoding_id = read_be16(nr + 2);
			const uint16_t language_id = read_be16(nr + 4);
			const uint16_t name_id = read_be16(nr + 6);
			const uint16_t str_len = read_be16(nr + 8);
			const uint16_t str_off = read_be16(nr + 10);
			if (platform_id != 3 || (encoding_id != 1 && encoding_id != 10) || (name_id != 1 && name_id != 16)) {
				continue;
			}
			const size_t abs_off = static_cast<size_t>(string_offset) + static_cast<size_t>(str_off);
			if (abs_off + static_cast<size_t>(str_len) > name_length || str_len < 2) {
				continue;
			}
			const uint8_t* str_bytes = table + abs_off;
			std::wstring decoded;
			decoded.reserve(str_len / 2);
			for (uint16_t pos = 0; pos + 1 < str_len; pos += 2) {
				decoded.push_back(static_cast<wchar_t>(read_be16(str_bytes + pos)));
			}
			if (name_id == 1 && language_id == 0x0409) {
				return decoded;
			}
			if (fallback_family.empty() || name_id == 1) {
				fallback_family = std::move(decoded);
			}
		}
		return fallback_family;
	}

	[[nodiscard]] static std::vector<uint8_t> read_binary_file(const std::filesystem::path& path) noexcept {
		const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file == INVALID_HANDLE_VALUE) {
			return {};
		}
		LARGE_INTEGER size{};
		std::vector<uint8_t> buffer;
		if (GetFileSizeEx(file, &size) != FALSE && size.QuadPart > 0 && size.QuadPart <= 16 * 1024 * 1024) {
			buffer.resize(static_cast<size_t>(size.QuadPart));
			DWORD bytes_read = 0;
			if (ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &bytes_read, nullptr) == FALSE || bytes_read != buffer.size()) {
				buffer.clear();
			}
		}
		CloseHandle(file);
		return buffer;
	}

	void load_commit_mono_fonts() noexcept {
		std::wstring resolved_family;
		for (const wchar_t* rel_path : kCommitMonoFiles) {
			const std::filesystem::path path = resolve_asset_path(rel_path);
			if (path.empty()) {
				continue;
			}
			std::vector<uint8_t> bytes = read_binary_file(path);
			if (bytes.empty()) {
				continue;
			}
			if (resolved_family.empty()) {
				resolved_family = extract_sfnt_family_name(bytes);
			}
			DWORD installed = 0;
			const HANDLE handle = AddFontMemResourceEx(bytes.data(), static_cast<DWORD>(bytes.size()), nullptr, &installed);
			if (handle != nullptr) {
				font_handles_.push_back(handle);
			}
		}
		if (!resolved_family.empty()) {
			font_family_ = std::move(resolved_family);
		} else if (font_handles_.empty()) {
			font_family_ = L"Consolas";
		} else {
			font_family_ = L"CommitMono";
		}
	}

	void release_font_resources() noexcept {
		for (HANDLE handle : font_handles_) {
			if (handle != nullptr) {
				RemoveFontMemResourceEx(handle);
			}
		}
		font_handles_.clear();
	}

	[[nodiscard]] HICON load_app_icon(int width, int height, bool& owned) const noexcept {
		owned = false;
		HICON loaded = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(IDI_APPLICATION_ICON), IMAGE_ICON, width, height, LR_DEFAULTCOLOR));
		if (loaded != nullptr) {
			owned = true;
			return loaded;
		}
		for (const wchar_t* candidate : {L"resources/icon.ico", L"include/relativistic/resources/icon.ico", L"assets/icon.ico"}) {
			const std::filesystem::path path = resolve_asset_path(candidate);
			if (path.empty()) {
				continue;
			}
			loaded = static_cast<HICON>(LoadImageW(nullptr, path.c_str(), IMAGE_ICON, width, height, LR_LOADFROMFILE));
			if (loaded != nullptr) {
				owned = true;
				return loaded;
			}
		}
		return LoadIconW(nullptr, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
	}

	[[nodiscard]] HFONT create_font(int logical_height, int weight, BOOL italic = FALSE) const noexcept {
		return CreateFontW(-px(logical_height), 0, 0, 0, weight, italic, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, font_family_.c_str());
	}

	void destroy_fonts() noexcept {
		for (HFONT* font : {&fonts_.title, &fonts_.body, &fonts_.body_bold, &fonts_.caption, &fonts_.caption_italic}) {
			if (*font != nullptr) {
				DeleteObject(*font);
				*font = nullptr;
			}
		}
	}

	void create_fonts() noexcept {
		fonts_.title = create_font(17, FW_BOLD, FALSE);
		fonts_.body = create_font(12, FW_NORMAL, FALSE);
		fonts_.body_bold = create_font(12, FW_BOLD, FALSE);
		fonts_.caption = create_font(11, FW_NORMAL, FALSE);
		fonts_.caption_italic = create_font(11, FW_NORMAL, TRUE);
	}

	void release_icon() noexcept {
		if (icon_ != nullptr && icon_owned_) {
			DestroyIcon(icon_);
		}
		icon_ = nullptr;
		icon_owned_ = false;
	}

	void release_class_icons() noexcept {
		if (class_icon_ != nullptr && class_icon_owned_) {
			DestroyIcon(class_icon_);
		}
		if (class_icon_sm_ != nullptr && class_icon_sm_owned_) {
			DestroyIcon(class_icon_sm_);
		}
		class_icon_ = nullptr;
		class_icon_owned_ = false;
		class_icon_sm_ = nullptr;
		class_icon_sm_owned_ = false;
	}

	void release_surfaces() noexcept {
		backdrop_.destroy();
		frame_.destroy();
	}

	void rebuild_layout() noexcept {
		title_height_ = px(34);
		icon_size_ = px(48);
		client_width_ = px(kLogicalWidth);

		const int pad_x = px(24);
		const int content_width = client_width_ - 2 * pad_x;
		const int control_width = px(38);
		const int title_gap = px(12);

		title_text_rect_ = rect_from(pad_x, 0, client_width_ - 2 * control_width - pad_x - title_gap, title_height_);
		close_rect_ = rect_from(client_width_ - control_width, 0, control_width, title_height_);
		minimize_rect_ = rect_from(client_width_ - 2 * control_width, 0, control_width, title_height_);

		const int hero_top = title_height_ + px(19);
		icon_rect_ = rect_from(pad_x, hero_top + px(3), icon_size_, icon_size_);

		const int text_x = icon_rect_.right + px(18);
		const int text_width = client_width_ - pad_x - text_x;
		hero_title_rect_ = rect_from(text_x, hero_top, text_width, px(21));
		hero_subtitle_rect_ = rect_from(text_x, hero_top + px(24), text_width, px(16));
		hero_tags_rect_ = rect_from(text_x, hero_top + px(43), text_width, px(14));

		const int progress_top = hero_top + px(57) + px(18);
		const int metric_gap = px(12);
		const int percent_width = px(160);
		stage_rect_ = rect_from(pad_x, progress_top, content_width - percent_width - metric_gap, px(17));
		percent_rect_ = rect_from(client_width_ - pad_x - percent_width, progress_top, percent_width, px(17));
		detail_rect_ = rect_from(pad_x, progress_top + px(21), content_width, px(30));
		bar_rect_ = rect_from(pad_x, progress_top + px(56), content_width, std::max(5, px(6)));

		int content_bottom = bar_rect_.bottom;
		if (selection_mode_) {
			const int panel_top = bar_rect_.bottom + px(14);
			const int card_pad = px(12);
			int cursor_y = panel_top;

			selection_hw_rect_ = rect_from(pad_x + card_pad, cursor_y + px(8), content_width - 2 * card_pad, px(16));
			selection_hw_detail_rect_ = rect_from(pad_x + card_pad, cursor_y + px(25), content_width - 2 * card_pad, px(28));
			const int hw_box_h = px(58);
			cursor_y += hw_box_h + px(12);

			const int seg_h = px(28);
			prec_label_rect_ = rect_from(pad_x, cursor_y, content_width, px(16));
			cursor_y += px(19);

			const int p_w = content_width / 4;
			prec_fp64_rect_ = rect_from(pad_x, cursor_y, p_w, seg_h);
			prec_ds_rect_ = rect_from(pad_x + p_w, cursor_y, p_w, seg_h);
			prec_fp32_rect_ = rect_from(pad_x + 2 * p_w, cursor_y, p_w, seg_h);
			prec_cpu_rect_ = rect_from(pad_x + 3 * p_w, cursor_y, content_width - 3 * p_w, seg_h);
			cursor_y += seg_h + px(5);

			prec_desc_rect_ = rect_from(pad_x, cursor_y, content_width, px(28));
			cursor_y += px(34);

			opt_label_rect_ = rect_from(pad_x, cursor_y, content_width, px(16));
			cursor_y += px(19);

			const int o_w = content_width / 3;
			opt_dev_rect_ = rect_from(pad_x, cursor_y, o_w, seg_h);
			opt_balanced_rect_ = rect_from(pad_x + o_w, cursor_y, o_w, seg_h);
			opt_max_rect_ = rect_from(pad_x + 2 * o_w, cursor_y, content_width - 2 * o_w, seg_h);
			cursor_y += seg_h + px(5);

			opt_desc_rect_ = rect_from(pad_x, cursor_y, content_width, px(28));
			cursor_y += px(34);

			if (catalog_summary_.has_archives && !catalog_summary_.archives.empty()) {
				archive_title_rect_ = rect_from(pad_x, cursor_y, content_width, px(16));
				cursor_y += px(19);
				const int nav_w = px(28);
				archive_next_rect_ = rect_from(pad_x + content_width - nav_w, cursor_y, nav_w, px(26));
				archive_prev_rect_ = rect_from(archive_next_rect_.left - nav_w, cursor_y, nav_w, px(26));
				archive_label_rect_ = rect_from(pad_x + card_pad, cursor_y, archive_prev_rect_.left - pad_x - card_pad - px(6), px(26));
				cursor_y += px(34);
			} else {
				archive_title_rect_ = RECT{};
				archive_prev_rect_ = RECT{};
				archive_next_rect_ = RECT{};
				archive_label_rect_ = RECT{};
			}

			selection_estimate_rect_ = rect_from(pad_x + card_pad, cursor_y + px(8), content_width - 2 * card_pad, px(28));
			cursor_y += px(44) + px(12);

			const int btn_gap = px(10);
			const int action_w = px(175);
			const int compile_all_w = px(175);
			launch_selected_rect_ = rect_from(client_width_ - pad_x - action_w, cursor_y, action_w, px(28));
			compile_all_rect_ = rect_from(launch_selected_rect_.left - btn_gap - compile_all_w, cursor_y, compile_all_w, px(28));
			cursor_y += px(28);

			selection_panel_rect_ = rect_from(pad_x, panel_top, content_width, hw_box_h);
			subtasks_separator_rect_ = RECT{};
			content_bottom = cursor_y;
		} else {
			selection_panel_rect_ = RECT{};
			selection_hw_detail_rect_ = RECT{};
			prec_label_rect_ = RECT{};
			prec_desc_rect_ = RECT{};
			opt_label_rect_ = RECT{};
			opt_desc_rect_ = RECT{};
			archive_title_rect_ = RECT{};
			const int visible_rows = static_cast<int>(std::min(visible_subtask_count_, kMaxVisibleSubtasks));
			if (visible_rows > 0) {
				const int sep_y = bar_rect_.bottom + px(14);
				subtasks_separator_rect_ = rect_from(pad_x, sep_y, content_width, 1);
				const int rows_top = sep_y + px(14);
				const int row_stride = px(64);
				const int sub_metric_width = px(155);
				for (size_t i = 0; i < kMaxVisibleSubtasks; ++i) {
					const int row_y = rows_top + static_cast<int>(i) * row_stride;
					subtask_rows_[i].title = rect_from(pad_x, row_y, content_width - sub_metric_width - metric_gap, px(16));
					subtask_rows_[i].metric = rect_from(pad_x + content_width - sub_metric_width, row_y, sub_metric_width, px(16));
					subtask_rows_[i].detail = rect_from(pad_x, row_y + px(19), content_width, px(28));
					subtask_rows_[i].bar = rect_from(pad_x, row_y + px(51), content_width, std::max(3, px(4)));
				}
				content_bottom = rows_top + (visible_rows - 1) * row_stride + px(55);
			} else {
				subtasks_separator_rect_ = RECT{};
			}
		}

		ease_area_ = rect_from(pad_x, progress_top, content_width, content_bottom - progress_top);

		const int footer_line_y = content_bottom + px(18);
		footer_line_rect_ = rect_from(pad_x, footer_line_y, content_width, 1);

		const int footer_y = footer_line_y + px(12);
		const int button_width = px(74);
		const int button_height = px(24);
		const int button_gap = px(8);
		repository_rect_ = rect_from(client_width_ - pad_x - button_width, footer_y, button_width, button_height);
		docs_rect_ = rect_from(repository_rect_.left - button_gap - button_width, footer_y, button_width, button_height);
		license_rect_ = rect_from(docs_rect_.left - button_gap - button_width, footer_y, button_width, button_height);
		developer_rect_ = rect_from(pad_x, footer_y, license_rect_.left - pad_x - metric_gap, button_height);

		client_height_ = footer_y + button_height + px(14);
	}

	void apply_dpi_resources() noexcept {
		destroy_fonts();
		create_fonts();
		release_icon();
		rebuild_layout();
		icon_ = load_app_icon(icon_size_, icon_size_, icon_owned_);
		release_surfaces();
	}

	void place_window(HWND hwnd) noexcept {
		POINT cursor{};
		GetCursorPos(&cursor);
		const HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
		MONITORINFO info{};
		info.cbSize = sizeof(info);
		RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
		if (GetMonitorInfoW(monitor, &info) != FALSE) {
			work = info.rcWork;
		}
		for (int pass = 0; pass < 2; ++pass) {
			const int x = work.left + ((work.right - work.left) - client_width_) / 2;
			const int y = work.top + ((work.bottom - work.top) - client_height_) / 2;
			SetWindowPos(hwnd, nullptr, x, y, client_width_, client_height_, SWP_NOZORDER | SWP_NOACTIVATE);
			const UINT dpi = query_window_dpi(hwnd);
			if (dpi == dpi_) {
				break;
			}
			dpi_ = dpi;
			apply_dpi_resources();
		}
	}

	void ensure_surfaces(HDC reference) noexcept {
		if (backdrop_.matches(client_width_, client_height_) && frame_.matches(client_width_, client_height_)) {
			return;
		}
		release_surfaces();
		backdrop_.create(reference, client_width_, client_height_);
		frame_.create(reference, client_width_, client_height_);
		if (!backdrop_.valid() || !frame_.valid()) {
			release_surfaces();
			return;
		}
		render_backdrop();
	}

	void resize_and_keep_in_workarea(HWND hwnd) noexcept {
		RECT rc{};
		GetWindowRect(hwnd, &rc);
		const HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
		MONITORINFO info{};
		info.cbSize = sizeof(info);
		int target_x = rc.left;
		int target_y = rc.top;
		UINT flags = SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED;
		if (GetMonitorInfoW(monitor, &info) != FALSE) {
			const RECT& work = info.rcWork;
			if (target_x + client_width_ > work.right) {
				target_x = std::max(work.left, work.right - client_width_);
				flags &= ~SWP_NOMOVE;
			}
			if (target_y + client_height_ > work.bottom) {
				target_y = std::max(work.top, work.bottom - client_height_);
				flags &= ~SWP_NOMOVE;
			}
			if (target_x < work.left) {
				target_x = work.left;
				flags &= ~SWP_NOMOVE;
			}
			if (target_y < work.top) {
				target_y = work.top;
				flags &= ~SWP_NOMOVE;
			}
		}
		SetWindowPos(hwnd, nullptr, target_x, target_y, client_width_, client_height_, flags);
		RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME);
	}

	void render_backdrop() noexcept {
		const HDC device = backdrop_.device;
		const RECT client{0, 0, client_width_, client_height_};
		fill_solid(device, client, StartupPalette::kBackground);

		const RECT title_bar{0, 0, client_width_, title_height_};
		fill_solid(device, title_bar, StartupPalette::kTitleBar);
		const RECT title_line{0, title_height_, client_width_, title_height_ + 1};
		fill_solid(device, title_line, StartupPalette::kSeparator);

		const UINT single_line = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
		const std::wstring bar_label = L"Initialization \u2014 " + widen_utf8(ApplicationInfo::kProjectTitle);
		draw_text(device, bar_label, fonts_.caption, StartupPalette::kTextMuted, title_text_rect_, single_line);

		if (icon_ != nullptr) {
			DrawIconEx(device, icon_rect_.left, icon_rect_.top, icon_, icon_size_, icon_size_, 0, nullptr, DI_NORMAL);
		}

		draw_text(device, widen_utf8(ApplicationInfo::kProductName), fonts_.title, StartupPalette::kTextHighlight, hero_title_rect_, single_line);
		draw_text(device, widen_utf8(ApplicationInfo::kDescription), fonts_.body, StartupPalette::kTextSecondary, hero_subtitle_rect_, single_line);

		const std::wstring tags = L"Version " + widen_utf8(ApplicationInfo::kVersion);
		draw_text(device, tags, fonts_.caption, StartupPalette::kAccentSymbol, hero_tags_rect_, single_line);

		if (visible_subtask_count_ > 0) {
			fill_solid(device, subtasks_separator_rect_, StartupPalette::kSeparator);
		}

		fill_solid(device, footer_line_rect_, StartupPalette::kSeparator);
		const std::wstring footer_text = widen_utf8(ApplicationInfo::kDeveloper) + L" (" + widen_utf8(ApplicationInfo::kOrganization) + L")";
		draw_text(device, footer_text, fonts_.caption, StartupPalette::kTextMuted, developer_rect_, single_line);
	}

	[[nodiscard]] bool is_hot(Control control) const noexcept {
		return hover_ == control;
	}

	[[nodiscard]] bool is_down(Control control) const noexcept {
		return pressed_ == control && hover_ == control;
	}

	void draw_window_controls(HDC device) const noexcept {
		const int half = px(4);
		const int pen_width = std::max(1, px(1));

		if (is_hot(Control::Minimize)) {
			fill_solid(device, minimize_rect_, is_down(Control::Minimize) ? StartupPalette::kControlPressed : StartupPalette::kControlHover);
		}
		const HPEN minimize_pen = CreatePen(PS_SOLID, pen_width, StartupPalette::kTextPrimary);
		HGDIOBJ previous = SelectObject(device, minimize_pen);
		const int minimize_x = (minimize_rect_.left + minimize_rect_.right) / 2;
		const int minimize_y = (minimize_rect_.top + minimize_rect_.bottom) / 2;
		MoveToEx(device, minimize_x - half, minimize_y, nullptr);
		LineTo(device, minimize_x + half + 1, minimize_y);
		SelectObject(device, previous);
		DeleteObject(minimize_pen);

		const bool close_active = !cancelling_ && is_hot(Control::Close);
		if (close_active) {
			fill_solid(device, close_rect_, is_down(Control::Close) ? StartupPalette::kClosePressed : StartupPalette::kCloseHover);
		}
		const COLORREF close_color = cancelling_ ? StartupPalette::kTextMuted : (close_active ? StartupPalette::kTextHighlight : StartupPalette::kTextPrimary);
		const HPEN close_pen = CreatePen(PS_SOLID, pen_width, close_color);
		previous = SelectObject(device, close_pen);
		const int close_x = (close_rect_.left + close_rect_.right) / 2;
		const int close_y = (close_rect_.top + close_rect_.bottom) / 2;
		MoveToEx(device, close_x - half, close_y - half, nullptr);
		LineTo(device, close_x + half + 1, close_y + half + 1);
		MoveToEx(device, close_x - half, close_y + half, nullptr);
		LineTo(device, close_x + half + 1, close_y - half - 1);
		SelectObject(device, previous);
		DeleteObject(close_pen);
	}

	void draw_status(HDC device) const noexcept {
		const UINT single_line = DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
		const int percent = static_cast<int>(std::clamp(displayed_fraction_, 0.0f, 1.0f) * 100.0f + 0.5f);

		auto reference_time = clock_running_ ? std::chrono::steady_clock::now() : end_time_;
		if (clock_running_ && clock_paused_for_selection_) {
			reference_time = pause_started_;
		}
		const auto raw_elapsed = (reference_time > start_time_ + paused_elapsed_)
			? (reference_time - start_time_ - paused_elapsed_)
			: std::chrono::steady_clock::duration::zero();
		const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(raw_elapsed).count();
		const double seconds = static_cast<double>(elapsed_ms) / 1000.0;
		wchar_t time_buffer[32];
		if (seconds >= 60.0) {
			const int whole_minutes = static_cast<int>(seconds / 60.0);
			swprintf_s(time_buffer, L"%d m %04.1f s", whole_minutes, seconds - 60.0 * static_cast<double>(whole_minutes));
		} else {
			swprintf_s(time_buffer, L"%.1f s", seconds);
		}

		const std::wstring metrics = selection_mode_
			? (L"Paused (" + std::wstring(time_buffer) + L")")
			: (std::to_wstring(percent) + L"% (" + time_buffer + L")");
		draw_text(device, metrics, fonts_.body_bold, StartupPalette::kAccentSymbol, percent_rect_, single_line | DT_RIGHT);

		const std::wstring stage = stage_text_.empty() ? std::wstring(L"Initializing") : stage_text_;
		draw_text(device, stage, fonts_.body, StartupPalette::kTextHighlight, stage_rect_, single_line | DT_LEFT);

		COLORREF detail_color = StartupPalette::kTextSecondary;
		HFONT detail_font = fonts_.caption;
		if (phase_ == StartupPhase::Failed) {
			detail_color = StartupPalette::kTextError;
			detail_font = fonts_.caption_italic;
		} else if (cancelling_) {
			detail_color = StartupPalette::kTextWarning;
			detail_font = fonts_.caption_italic;
		}
		draw_text(device, detail_text_, detail_font, detail_color, detail_rect_, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
	}

	void draw_progress_bar(HDC device) const noexcept {
		fill_solid(device, bar_rect_, StartupPalette::kPanelInset);

		const float fraction = std::clamp(displayed_fraction_, 0.0f, 1.0f);
		const int total_width = bar_rect_.right - bar_rect_.left;
		const int filled = static_cast<int>(static_cast<float>(total_width) * fraction + 0.5f);
		if (filled > 0) {
			RECT fill = bar_rect_;
			fill.right = fill.left + filled;
			COLORREF bar_color = StartupPalette::kAccentBar;
			if (phase_ == StartupPhase::Failed) {
				bar_color = StartupPalette::kTextError;
			} else if (cancelling_) {
				bar_color = StartupPalette::kTextWarning;
			} else if (phase_ == StartupPhase::Completed) {
				bar_color = StartupPalette::kAccentCompleted;
			}
			fill_solid(device, fill, bar_color);
		}
		draw_border(device, bar_rect_, StartupPalette::kPanelBorder);
	}

	void draw_subtasks(HDC device) const noexcept {
		if (visible_subtask_count_ == 0 || subtasks_.empty()) {
			return;
		}
		const UINT left_line = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
		const UINT right_line = DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;

		const size_t count = std::min(subtasks_.size(), std::min(visible_subtask_count_, kMaxVisibleSubtasks));
		for (size_t i = 0; i < count; ++i) {
			const VisualSubtask& task = subtasks_[i];
			const SubtaskRowRects& row = subtask_rows_[i];

			COLORREF title_color = StartupPalette::kTextPrimary;
			COLORREF metric_color = StartupPalette::kAccentSymbol;
			COLORREF detail_color = StartupPalette::kTextSecondary;
			COLORREF fill_color = StartupPalette::kAccentBar;

			if (task.status == SubtaskStatus::Completed) {
				title_color = StartupPalette::kTextSecondary;
				metric_color = StartupPalette::kTextSuccess;
				detail_color = StartupPalette::kTextMuted;
				fill_color = StartupPalette::kAccentCompleted;
			} else if (task.status == SubtaskStatus::Failed) {
				title_color = StartupPalette::kTextError;
				metric_color = StartupPalette::kTextError;
				detail_color = StartupPalette::kTextError;
				fill_color = StartupPalette::kTextError;
			}

			const int task_percent = static_cast<int>(std::clamp(task.displayed_fraction, 0.0f, 1.0f) * 100.0f + 0.5f);
			std::wstring metric_text;
			if (task.status == SubtaskStatus::Failed) {
				metric_text = L"Failed";
			} else if (task.indeterminate && task.status == SubtaskStatus::Active) {
				metric_text = L"Compiling...";
			} else if (task.total_steps > 0) {
				metric_text = L"Step " + std::to_wstring(task.current_step) + L"/" + std::to_wstring(task.total_steps) + L" (" + std::to_wstring(task_percent) + L"%)";
			} else {
				metric_text = std::to_wstring(task_percent) + L"%";
			}

			draw_text(device, task.title, fonts_.body_bold, title_color, row.title, left_line);
			draw_text(device, metric_text, fonts_.caption, metric_color, row.metric, right_line);
			HFONT sub_detail_font = (task.status == SubtaskStatus::Failed) ? fonts_.caption_italic : fonts_.caption;
			draw_text(device, task.detail, sub_detail_font, detail_color, row.detail, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);

			fill_solid(device, row.bar, StartupPalette::kPanelInset);
			const int total_width = row.bar.right - row.bar.left;
			if (task.indeterminate && task.status == SubtaskStatus::Active && total_width > 0) {
				const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start_time_).count();
				const float cycle = std::fmod(static_cast<float>(elapsed_ms) * 0.00075f, 2.0f);
				const float pos = (cycle <= 1.0f) ? cycle : (2.0f - cycle);
				const int seg_w = std::max(total_width / 4, 8);
				const int max_offset = std::max(total_width - seg_w, 0);
				const int seg_x = row.bar.left + static_cast<int>(pos * static_cast<float>(max_offset) + 0.5f);
				RECT fill = row.bar;
				fill.left = static_cast<LONG>(seg_x);
				fill.right = std::min<LONG>(row.bar.right, static_cast<LONG>(seg_x + seg_w));
				fill_solid(device, fill, fill_color);
			} else {
				const float sub_fraction = std::clamp(task.displayed_fraction, 0.0f, 1.0f);
				const int filled = static_cast<int>(static_cast<float>(total_width) * sub_fraction + 0.5f);
				if (filled > 0) {
					RECT fill = row.bar;
					fill.right = fill.left + filled;
					fill_solid(device, fill, fill_color);
				}
			}
			draw_border(device, row.bar, StartupPalette::kSeparator);
		}
	}

	void draw_action_button(HDC device, Control control, const RECT& rect, const wchar_t* label) const noexcept {
		const bool hot = is_hot(control);
		const bool down = is_down(control);
		const COLORREF fill = down ? StartupPalette::kButtonPressed : (hot ? StartupPalette::kButtonHover : StartupPalette::kButtonFill);
		const COLORREF border = hot ? StartupPalette::kTextHighlight : StartupPalette::kButtonBorder;
		const COLORREF text_color = hot ? StartupPalette::kTextHighlight : StartupPalette::kTextPrimary;

		fill_solid(device, rect, fill);
		draw_border(device, rect, border);
		draw_text(device, label, fonts_.caption, text_color, rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	}

	void draw_choice_button(HDC device, Control control, const RECT& rect, const wchar_t* label, bool selected, bool enabled) const noexcept {
		if (rect.right <= rect.left) return;
		const bool hot = enabled && is_hot(control);
		const bool down = enabled && is_down(control);
		const COLORREF fill = !enabled
			? StartupPalette::kPanelInset
			: (selected ? StartupPalette::kAccentBar : (down ? StartupPalette::kButtonPressed : (hot ? StartupPalette::kButtonHover : StartupPalette::kButtonFill)));
		const COLORREF border = !enabled
			? StartupPalette::kSeparator
			: (selected ? StartupPalette::kAccentSymbol : (hot ? StartupPalette::kTextHighlight : StartupPalette::kButtonBorder));
		const COLORREF text_color = !enabled
			? StartupPalette::kTextMuted
			: (selected ? StartupPalette::kTextHighlight : (hot ? StartupPalette::kTextHighlight : StartupPalette::kTextPrimary));
		fill_solid(device, rect, fill);
		draw_border(device, rect, border);
		draw_text(device, label, selected ? fonts_.body_bold : fonts_.caption, text_color, rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
	}

	void draw_segment_cell(HDC device, Control control, const RECT& rect, const wchar_t* label, bool selected, bool enabled, bool draw_right_divider) const noexcept {
		if (rect.right <= rect.left) return;
		const bool hot = enabled && is_hot(control);
		const bool down = enabled && is_down(control);
		const COLORREF fill = !enabled
			? StartupPalette::kPanelInset
			: (selected ? StartupPalette::kPanelHeader : (down ? StartupPalette::kButtonPressed : (hot ? StartupPalette::kButtonHover : StartupPalette::kPanelInset)));
		const COLORREF text_color = !enabled
			? StartupPalette::kTextMuted
			: (selected ? StartupPalette::kTextHighlight : (hot ? StartupPalette::kTextPrimary : StartupPalette::kTextSecondary));
		fill_solid(device, rect, fill);
		if (selected && enabled) {
			const int accent_h = std::max(2, px(2));
			const RECT underline{rect.left + 1, rect.bottom - accent_h, rect.right - 1, rect.bottom};
			fill_solid(device, underline, StartupPalette::kAccentBar);
		}
		if (draw_right_divider) {
			const RECT divider{rect.right - 1, rect.top + px(4), rect.right, rect.bottom - px(4)};
			fill_solid(device, divider, StartupPalette::kSeparator);
		}
		draw_text(device, label, selected ? fonts_.body_bold : fonts_.caption, text_color, rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
	}

	[[nodiscard]] static std::wstring format_duration_with_uncertainty(double mean_s, double uncertainty_s, uint32_t samples) {
		auto fmt_val = [](double sec, wchar_t* out, size_t cap) {
			if (sec >= 60.0) {
				const int mins = static_cast<int>(sec / 60.0);
				const double rem = sec - 60.0 * static_cast<double>(mins);
				swprintf_s(out, cap, L"%d m %.0f s", mins, rem);
			} else if (sec < 1.0) {
				swprintf_s(out, cap, L"%.2f s", sec);
			} else {
				swprintf_s(out, cap, L"%.1f s", sec);
			}
		};
		wchar_t mean_buf[32]{};
		wchar_t unc_buf[32]{};
		fmt_val(mean_s, mean_buf, 32);
		fmt_val(uncertainty_s, unc_buf, 32);
		std::wstring res = mean_buf;
		if (uncertainty_s > 0.0) {
			res += L" \u00B1 ";
			res += unc_buf;
		}
		if (samples > 0U) {
			res += L" (" + std::to_wstring(samples) + (samples == 1U ? L" run)" : L" runs)");
		}
		return res;
	}

	void draw_selection_panel(HDC device) const noexcept {
		if (!selection_mode_) return;
		const UINT left_line = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
		const UINT wrap_top = DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX;

		fill_solid(device, selection_panel_rect_, StartupPalette::kPanelBackground);
		draw_border(device, selection_panel_rect_, StartupPalette::kPanelBorder);

		std::wstring hw_line;
		std::wstring hw_detail;
		if (!catalog_summary_.vulkan_available) {
			hw_line = L"Compute Hardware: No Vulkan compute GPU detected";
			hw_detail = L"The engine will use the multi-threaded CPU geodesic renderer.";
		} else {
			hw_line = L"Compute Hardware: " + widen_utf8(catalog_summary_.device_name);
			hw_detail = catalog_summary_.supports_fp64
				? L"Hardware IEEE 754 Float64, Double-Single, and Float32 shaders are supported."
				: L"Hardware Float64 is unsupported on this device; Double-Single is recommended for high accuracy.";
		}
		draw_text(device, hw_line, fonts_.body_bold, catalog_summary_.vulkan_available ? StartupPalette::kAccentSymbol : StartupPalette::kTextWarning, selection_hw_rect_, left_line);
		draw_text(device, hw_detail, fonts_.caption, StartupPalette::kTextSecondary, selection_hw_detail_rect_, wrap_top);

		const uint32_t opt = std::min<uint32_t>(selection_.opt_level, 2U);
		const bool fp64_ok = catalog_summary_.vulkan_available && catalog_summary_.fp64[opt].supported && catalog_summary_.fp64[opt].binary_available;
		const bool ds_ok = catalog_summary_.vulkan_available && catalog_summary_.ds[opt].supported && catalog_summary_.ds[opt].binary_available;
		const bool fp32_ok = catalog_summary_.vulkan_available && catalog_summary_.fp32[opt].supported && catalog_summary_.fp32[opt].binary_available;

		draw_text(device, L"Arithmetic Precision", fonts_.body_bold, StartupPalette::kTextPrimary, prec_label_rect_, left_line);
		draw_segment_cell(device, Control::PrecFp64, prec_fp64_rect_, L"FP64 Native", !selection_.use_cpu_only && selection_.precision_mode == 0U, fp64_ok, true);
		draw_segment_cell(device, Control::PrecDs, prec_ds_rect_, L"Double-Single", !selection_.use_cpu_only && selection_.precision_mode == 1U, ds_ok, true);
		draw_segment_cell(device, Control::PrecFp32, prec_fp32_rect_, L"FP32 Fast", !selection_.use_cpu_only && selection_.precision_mode == 2U, fp32_ok, true);
		draw_segment_cell(device, Control::PrecCpu, prec_cpu_rect_, L"CPU Only", selection_.use_cpu_only, true, false);
		draw_border(device, RECT{prec_fp64_rect_.left, prec_fp64_rect_.top, prec_cpu_rect_.right, prec_cpu_rect_.bottom}, StartupPalette::kPanelBorder);

		std::wstring prec_desc;
		if (selection_.use_cpu_only) {
			prec_desc = L"Bypasses GPU shader compilation and runs exclusively on the multi-threaded CPU renderer (starts immediately).";
		} else if (selection_.precision_mode == 0U) {
			prec_desc = fp64_ok
				? L"Native 64-bit floating point: highest geodesic accuracy near event horizons; longest GPU compile and execution time."
				: L"Unavailable on this GPU (lacks shaderFloat64). Select Double-Single or FP32 Fast.";
		} else if (selection_.precision_mode == 1U) {
			prec_desc = L"Double-Single (~48-bit precision via paired FP32 ops): high accuracy near photon spheres with broad GPU compatibility.";
		} else {
			prec_desc = L"Single 32-bit precision: fastest shader compilation and highest frame rate, with minor precision loss at strong curvature.";
		}
		draw_text(device, prec_desc, fonts_.caption, StartupPalette::kTextSecondary, prec_desc_rect_, wrap_top);

		const bool opt_enabled = catalog_summary_.vulkan_available && !selection_.use_cpu_only;
		draw_text(device, L"Shader Optimization", fonts_.body_bold, opt_enabled ? StartupPalette::kTextPrimary : StartupPalette::kTextMuted, opt_label_rect_, left_line);
		draw_segment_cell(device, Control::OptDev, opt_dev_rect_, L"Dev Fast", selection_.opt_level == 0U, opt_enabled, true);
		draw_segment_cell(device, Control::OptBalanced, opt_balanced_rect_, L"Balanced", selection_.opt_level == 1U, opt_enabled, true);
		draw_segment_cell(device, Control::OptMax, opt_max_rect_, L"Max Perf", selection_.opt_level == 2U, opt_enabled, false);
		draw_border(device, RECT{opt_dev_rect_.left, opt_dev_rect_.top, opt_max_rect_.right, opt_max_rect_.bottom}, opt_enabled ? StartupPalette::kPanelBorder : StartupPalette::kSeparator);

		std::wstring opt_desc;
		if (!opt_enabled) {
			opt_desc = L"Shader optimization applies only when GPU compute is selected.";
		} else if (selection_.opt_level == 0U) {
			opt_desc = L"Disables driver shader optimizations for rapid startup compilation at the cost of lower runtime frame rates.";
		} else if (selection_.opt_level == 1U) {
			opt_desc = L"Enables standard driver optimization without background metric-specialized pipeline compilation.";
		} else {
			opt_desc = L"Full driver optimization plus cached metric-specialized pipelines for maximum rendering throughput.";
		}
		draw_text(device, opt_desc, fonts_.caption, StartupPalette::kTextSecondary, opt_desc_rect_, wrap_top);

		if (catalog_summary_.has_archives && !catalog_summary_.archives.empty()) {
			draw_text(device, L"Shader Binary Source", fonts_.body_bold, opt_enabled ? StartupPalette::kTextPrimary : StartupPalette::kTextMuted, archive_title_rect_, left_line);
			const RECT arch_box{prec_fp64_rect_.left, archive_prev_rect_.top, archive_next_rect_.right, archive_next_rect_.bottom};
			fill_solid(device, arch_box, StartupPalette::kPanelInset);
			std::wstring arch_text = L"Current Build SPIR-V";
			if (archive_index_ >= 0 && static_cast<size_t>(archive_index_) < catalog_summary_.archives.size()) {
				const auto& item = catalog_summary_.archives[static_cast<size_t>(archive_index_)];
				arch_text = widen_utf8(item.label) + L" (" + widen_utf8(item.status_text) + L")";
			}
			draw_text(device, arch_text, fonts_.caption, opt_enabled ? StartupPalette::kTextPrimary : StartupPalette::kTextMuted, archive_label_rect_, left_line);
			draw_segment_cell(device, Control::ArchivePrev, archive_prev_rect_, L"<", false, opt_enabled, true);
			draw_segment_cell(device, Control::ArchiveNext, archive_next_rect_, L">", false, opt_enabled, false);
			draw_border(device, arch_box, opt_enabled ? StartupPalette::kPanelBorder : StartupPalette::kSeparator);
		}

		const RECT est_box{
			selection_estimate_rect_.left - px(12),
			selection_estimate_rect_.top - px(8),
			selection_estimate_rect_.right + px(12),
			selection_estimate_rect_.bottom + px(8)
		};
		fill_solid(device, est_box, StartupPalette::kPanelInset);
		draw_border(device, est_box, StartupPalette::kPanelBorder);

		std::wstring est_line;
		COLORREF est_color = StartupPalette::kTextSecondary;
		bool archive_compatible = true;
		if (selection_.use_cpu_only) {
			est_line = L"CPU Software Path: Ready immediately with zero GPU shader compilation.";
			est_color = StartupPalette::kTextSuccess;
		} else if (!catalog_summary_.vulkan_available) {
			est_line = L"No Vulkan compute GPU detected; start in CPU mode to continue.";
			est_color = StartupPalette::kTextWarning;
		} else if (archive_index_ >= 0 && static_cast<size_t>(archive_index_) < catalog_summary_.archives.size()) {
			const auto& item = catalog_summary_.archives[static_cast<size_t>(archive_index_)];
			archive_compatible = item.compatible;
			if (!item.compatible) {
				est_line = widen_utf8(item.reason.empty() ? item.status_text : item.reason);
				est_color = StartupPalette::kTextError;
			} else if (item.warm_cache_ready) {
				est_line = (item.estimated_seconds > 0.0)
					? (L"Archive Warm Cache Ready: Estimated load time " + format_duration_with_uncertainty(item.estimated_seconds, item.estimated_uncertainty, item.sample_count))
					: L"Archive Warm Cache Ready: Driver PSO cache present (load duration not yet measured).";
				est_color = StartupPalette::kTextSuccess;
			} else if (item.estimated_seconds > 0.0) {
				est_line = L"Archive Cold Compile Required: Estimated time " + format_duration_with_uncertainty(item.estimated_seconds, item.estimated_uncertainty, item.sample_count);
				est_color = StartupPalette::kTextWarning;
			} else {
				est_line = L"Archive Cold Compile Required: First-time compilation on this GPU/driver (duration not yet measured).";
				est_color = StartupPalette::kTextWarning;
			}
		} else {
			const auto& sum = (selection_.precision_mode == 0U)
				? catalog_summary_.fp64[opt]
				: ((selection_.precision_mode == 1U) ? catalog_summary_.ds[opt] : catalog_summary_.fp32[opt]);
			if (!sum.supported || !sum.binary_available) {
				est_line = widen_utf8(sum.reason);
				est_color = StartupPalette::kTextWarning;
			} else if (sum.warm_cache_ready) {
				est_line = (sum.estimated_warm_seconds > 0.0)
					? (L"Warm Cache Ready: Estimated load time " + format_duration_with_uncertainty(sum.estimated_warm_seconds, sum.estimated_warm_uncertainty, sum.warm_sample_count))
					: L"Warm Cache Ready: Driver PSO cache present (load duration not yet measured).";
				est_color = StartupPalette::kTextSuccess;
			} else if (sum.estimated_cold_seconds > 0.0) {
				est_line = L"Cold Compile Required: Estimated time " + format_duration_with_uncertainty(sum.estimated_cold_seconds, sum.estimated_cold_uncertainty, sum.cold_sample_count);
				est_color = StartupPalette::kTextWarning;
			} else {
				est_line = L"Cold Compile Required: First-time driver compilation for this configuration (duration not yet measured).";
				est_color = StartupPalette::kTextWarning;
			}
		}
		if (compile_all_armed_) {
			const wchar_t* opt_name = (selection_.opt_level == 0U) ? L"Dev Fast" : ((selection_.opt_level == 1U) ? L"Balanced" : L"Max Perf");
			std::wstring confirm_msg = L"Click Confirm Compile All to build FP64, Double-Single, and FP32 shaders in ";
			confirm_msg += opt_name;
			confirm_msg += L" mode. Cold builds may take several minutes.";
			est_line = std::move(confirm_msg);
			est_color = StartupPalette::kTextWarning;
		} else if (!selection_error_.empty()) {
			est_line = selection_error_;
			est_color = StartupPalette::kTextError;
		}
		draw_text(device, est_line, fonts_.caption, est_color, selection_estimate_rect_, wrap_top);

		const bool can_launch_gpu = selection_.use_cpu_only
			|| (archive_compatible && catalog_summary_.vulkan_available && ((selection_.precision_mode == 0U && fp64_ok) || (selection_.precision_mode == 1U && ds_ok) || (selection_.precision_mode == 2U && fp32_ok)));
		const bool can_compile_all = catalog_summary_.vulkan_available && (fp64_ok || ds_ok || fp32_ok);
		draw_choice_button(device, Control::CompileAll, compile_all_rect_, compile_all_armed_ ? L"Confirm Compile All?" : L"Compile All", compile_all_armed_, can_compile_all);
		draw_choice_button(device, Control::LaunchSelected, launch_selected_rect_, L"Continue", true, can_launch_gpu);
	}

	void draw_footer_actions(HDC device) const noexcept {
		draw_action_button(device, Control::License, license_rect_, L"License");
		draw_action_button(device, Control::Documentation, docs_rect_, L"Docs");
		draw_action_button(device, Control::Repository, repository_rect_, L"GitHub");
	}

	void paint(HWND hwnd) noexcept {
		PAINTSTRUCT paint_info{};
		const HDC device = BeginPaint(hwnd, &paint_info);
		if (device != nullptr) {
			ensure_surfaces(device);
			if (backdrop_.valid() && frame_.valid()) {
				BitBlt(frame_.device, 0, 0, client_width_, client_height_, backdrop_.device, 0, 0, SRCCOPY);
				draw_window_controls(frame_.device);
				draw_status(frame_.device);
				draw_progress_bar(frame_.device);
				draw_selection_panel(frame_.device);
				draw_subtasks(frame_.device);
				draw_footer_actions(frame_.device);
				BitBlt(device, 0, 0, client_width_, client_height_, frame_.device, 0, 0, SRCCOPY);
			}
		}
		EndPaint(hwnd, &paint_info);
	}

	[[nodiscard]] Control control_at(const POINT& point) const noexcept {
		if (PtInRect(&minimize_rect_, point) != FALSE) return Control::Minimize;
		if (PtInRect(&close_rect_, point) != FALSE) return Control::Close;
		if (selection_mode_) {
			if (PtInRect(&selection_hw_rect_, point) != FALSE) return Control::HardwareInfo;
			if (PtInRect(&prec_fp64_rect_, point) != FALSE) return Control::PrecFp64;
			if (PtInRect(&prec_ds_rect_, point) != FALSE) return Control::PrecDs;
			if (PtInRect(&prec_fp32_rect_, point) != FALSE) return Control::PrecFp32;
			if (PtInRect(&prec_cpu_rect_, point) != FALSE) return Control::PrecCpu;
			if (PtInRect(&opt_dev_rect_, point) != FALSE) return Control::OptDev;
			if (PtInRect(&opt_balanced_rect_, point) != FALSE) return Control::OptBalanced;
			if (PtInRect(&opt_max_rect_, point) != FALSE) return Control::OptMax;
			if (PtInRect(&archive_prev_rect_, point) != FALSE) return Control::ArchivePrev;
			if (PtInRect(&archive_next_rect_, point) != FALSE) return Control::ArchiveNext;
			if (PtInRect(&launch_selected_rect_, point) != FALSE) return Control::LaunchSelected;
			if (PtInRect(&compile_all_rect_, point) != FALSE) return Control::CompileAll;
		}
		if (PtInRect(&repository_rect_, point) != FALSE) return Control::Repository;
		if (PtInRect(&docs_rect_, point) != FALSE) return Control::Documentation;
		if (PtInRect(&license_rect_, point) != FALSE) return Control::License;
		return Control::None;
	}

	[[nodiscard]] static POINT point_from_lparam(LPARAM lparam) noexcept {
		return POINT{static_cast<LONG>(static_cast<short>(LOWORD(lparam))), static_cast<LONG>(static_cast<short>(HIWORD(lparam)))};
	}

	void set_hover(HWND hwnd, Control control) noexcept {
		if (hover_ == control) {
			return;
		}
		hover_ = control;
		update_tooltip(hwnd, control);
		InvalidateRect(hwnd, nullptr, FALSE);
	}

	void request_cancel() noexcept {
		if (progress_ == nullptr || cancelling_) {
			return;
		}
		try {
			progress_->request_cancel();
		} catch (...) {
		}
	}

	[[nodiscard]] std::wstring tooltip_text_for(Control control) const {
		const uint32_t opt = std::min<uint32_t>(selection_.opt_level, 2U);
		switch (control) {
			case Control::HardwareInfo:
				if (!catalog_summary_.probe_details.empty()) {
					return widen_utf8(catalog_summary_.probe_details);
				}
				return catalog_summary_.vulkan_available
					? (L"Selected Vulkan compute device: " + widen_utf8(catalog_summary_.device_name))
					: L"No compatible Vulkan compute device was found.";
			case Control::PrecFp64:
				if (!catalog_summary_.vulkan_available) return L"No Vulkan compute GPU detected.";
				if (!catalog_summary_.supports_fp64) return L"Disabled: this GPU does not support hardware shaderFloat64. Use Double-Single or FP32.";
				if (!catalog_summary_.fp64[opt].binary_available) return widen_utf8(catalog_summary_.fp64[opt].reason);
				return L"Native IEEE 754 64-bit precision. Highest geodesic accuracy; slower compilation and execution on consumer GPUs.";
			case Control::PrecDs:
				if (!catalog_summary_.vulkan_available) return L"No Vulkan compute GPU detected.";
				if (!catalog_summary_.ds[opt].binary_available) return widen_utf8(catalog_summary_.ds[opt].reason);
				return L"Double-Single (~48-bit) emulated precision using paired FP32 arithmetic. Recommended when hardware FP64 is slow or unsupported.";
			case Control::PrecFp32:
				if (!catalog_summary_.vulkan_available) return L"No Vulkan compute GPU detected.";
				if (!catalog_summary_.fp32[opt].binary_available) return widen_utf8(catalog_summary_.fp32[opt].reason);
				return L"Native 32-bit single precision. Fastest GPU compilation and highest frame rate with minor precision loss near photon spheres.";
			case Control::PrecCpu:
				return L"Bypass Vulkan GPU initialization and run exclusively on the multi-threaded CPU SIMD/scalar renderer.";
			case Control::OptDev:
				return L"Dev Fast Compile: passes VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT to compile in seconds with slower runtime FPS.";
			case Control::OptBalanced:
				return L"Balanced: full driver optimization without automatic background specialization.";
			case Control::OptMax:
				return L"Max Performance: full driver optimization plus metric-specialized pipeline compilation.";
			case Control::ArchivePrev:
			case Control::ArchiveNext:
				return L"Cycle between Current Build SPIR-V and archived shader versions. Incompatible ABI archives are blocked for GPU safety.";
			case Control::LaunchSelected:
				return L"Confirm the active precision and optimization level and proceed with engine startup.";
			case Control::CompileAll:
				return L"Compile all supported GPU precisions (FP64, Double-Single, FP32) in the selected optimization level.";
			case Control::Minimize:
				return L"Minimize initialization window.";
			case Control::Close:
				return L"Cancel startup and exit.";
			case Control::Repository:
				return L"Open GitHub repository.";
			case Control::Documentation:
				return L"Open online documentation.";
			case Control::License:
				return L"View MIT License.";
			default:
				return {};
		}
	}

	void update_tooltip(HWND hwnd, Control control) noexcept {
		if (tooltip_hwnd_ == nullptr || tooltip_control_ == control) return;
		tooltip_control_ = control;
		const std::wstring tip = tooltip_text_for(control);
		TOOLINFOW ti{};
		ti.cbSize = sizeof(ti);
		ti.hwnd = hwnd;
		ti.uId = 1;
		if (tip.empty()) {
			SendMessageW(tooltip_hwnd_, TTM_ACTIVATE, FALSE, 0);
			return;
		}
		ti.lpszText = const_cast<LPWSTR>(tip.c_str());
		SendMessageW(tooltip_hwnd_, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&ti));
		SendMessageW(tooltip_hwnd_, TTM_ACTIVATE, TRUE, 0);
	}

	void activate(HWND hwnd, Control control) noexcept {
		const uint32_t opt = std::min<uint32_t>(selection_.opt_level, 2U);
		switch (control) {
			case Control::Minimize:
				ShowWindow(hwnd, SW_MINIMIZE);
				break;
			case Control::Close:
				request_cancel();
				break;
			case Control::PrecFp64:
				compile_all_armed_ = false;
				selection_error_.clear();
				if (catalog_summary_.vulkan_available && catalog_summary_.fp64[opt].supported && catalog_summary_.fp64[opt].binary_available) {
					selection_.use_cpu_only = false;
					selection_.precision_mode = 0U;
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				break;
			case Control::PrecDs:
				compile_all_armed_ = false;
				selection_error_.clear();
				if (catalog_summary_.vulkan_available && catalog_summary_.ds[opt].supported && catalog_summary_.ds[opt].binary_available) {
					selection_.use_cpu_only = false;
					selection_.precision_mode = 1U;
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				break;
			case Control::PrecFp32:
				compile_all_armed_ = false;
				selection_error_.clear();
				if (catalog_summary_.vulkan_available && catalog_summary_.fp32[opt].supported && catalog_summary_.fp32[opt].binary_available) {
					selection_.use_cpu_only = false;
					selection_.precision_mode = 2U;
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				break;
			case Control::PrecCpu:
				compile_all_armed_ = false;
				selection_error_.clear();
				selection_.use_cpu_only = true;
				InvalidateRect(hwnd, nullptr, FALSE);
				break;
			case Control::OptDev:
				compile_all_armed_ = false;
				selection_error_.clear();
				if (catalog_summary_.vulkan_available && !selection_.use_cpu_only) {
					selection_.opt_level = 0U;
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				break;
			case Control::OptBalanced:
				compile_all_armed_ = false;
				selection_error_.clear();
				if (catalog_summary_.vulkan_available && !selection_.use_cpu_only) {
					selection_.opt_level = 1U;
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				break;
			case Control::OptMax:
				compile_all_armed_ = false;
				selection_error_.clear();
				if (catalog_summary_.vulkan_available && !selection_.use_cpu_only) {
					selection_.opt_level = 2U;
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				break;
			case Control::ArchivePrev:
				compile_all_armed_ = false;
				selection_error_.clear();
				if (!catalog_summary_.archives.empty()) {
					if (archive_index_ < 0) archive_index_ = static_cast<int>(catalog_summary_.archives.size()) - 1;
					else archive_index_ = (archive_index_ == 0) ? -1 : (archive_index_ - 1);
					if (archive_index_ >= 0) {
						const auto& item = catalog_summary_.archives[static_cast<size_t>(archive_index_)];
						selection_.archived_entry_id = item.entry_id;
						selection_.precision_mode = item.precision;
						selection_.opt_level = item.opt_level;
						selection_.use_cpu_only = false;
					} else {
						selection_.archived_entry_id.clear();
					}
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				break;
			case Control::ArchiveNext:
				compile_all_armed_ = false;
				selection_error_.clear();
				if (!catalog_summary_.archives.empty()) {
					if (archive_index_ + 1 >= static_cast<int>(catalog_summary_.archives.size())) archive_index_ = -1;
					else ++archive_index_;
					if (archive_index_ >= 0) {
						const auto& item = catalog_summary_.archives[static_cast<size_t>(archive_index_)];
						selection_.archived_entry_id = item.entry_id;
						selection_.precision_mode = item.precision;
						selection_.opt_level = item.opt_level;
						selection_.use_cpu_only = false;
					} else {
						selection_.archived_entry_id.clear();
					}
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				break;
			case Control::LaunchSelected:
				compile_all_armed_ = false;
				if (progress_ != nullptr) {
					const bool fp64_ok = catalog_summary_.vulkan_available && catalog_summary_.fp64[opt].supported && catalog_summary_.fp64[opt].binary_available;
					const bool ds_ok = catalog_summary_.vulkan_available && catalog_summary_.ds[opt].supported && catalog_summary_.ds[opt].binary_available;
					const bool fp32_ok = catalog_summary_.vulkan_available && catalog_summary_.fp32[opt].supported && catalog_summary_.fp32[opt].binary_available;
					const bool archive_ok = (archive_index_ < 0) || (static_cast<size_t>(archive_index_) < catalog_summary_.archives.size() && catalog_summary_.archives[static_cast<size_t>(archive_index_)].compatible);
					const bool can_launch = selection_.use_cpu_only || (archive_ok && catalog_summary_.vulkan_available && ((selection_.precision_mode == 0U && fp64_ok) || (selection_.precision_mode == 1U && ds_ok) || (selection_.precision_mode == 2U && fp32_ok)));
					if (can_launch) {
						StartupShaderSelection sel = selection_;
						sel.compile_all_precisions = false;
						progress_->submit_startup_shader_selection(sel);
					}
				}
				break;
			case Control::CompileAll:
				if (catalog_summary_.vulkan_available && progress_ != nullptr) {
					if (!compile_all_armed_) {
						compile_all_armed_ = true;
						InvalidateRect(hwnd, nullptr, FALSE);
					} else {
						compile_all_armed_ = false;
						StartupShaderSelection all_sel = selection_;
						all_sel.use_cpu_only = false;
						all_sel.compile_all_precisions = true;
						if (all_sel.precision_mode == 0U && !catalog_summary_.supports_fp64) {
							all_sel.precision_mode = 1U;
						}
						all_sel.archived_entry_id.clear();
						progress_->submit_startup_shader_selection(all_sel);
					}
				}
				break;
			case Control::Repository:
				ShellExecuteW(hwnd, L"open", widen_utf8(ApplicationInfo::kRepositoryUrl).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
				break;
			case Control::Documentation:
				ShellExecuteW(hwnd, L"open", widen_utf8(ApplicationInfo::kDocumentationUrl).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
				break;
			case Control::License:
				ShellExecuteW(hwnd, L"open", widen_utf8(ApplicationInfo::kLicenseUrl).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
				break;
			case Control::None:
			default:
				break;
		}
	}

	void freeze_clock(HWND hwnd) noexcept {
		if (!clock_running_) {
			return;
		}
		end_time_ = std::chrono::steady_clock::now();
		clock_running_ = false;
		KillTimer(hwnd, kClockTimerId);
	}

	void apply_snapshot(HWND hwnd) noexcept {
		update_pending_.store(false, std::memory_order_release);
		if (progress_ == nullptr) {
			return;
		}
		try {
			const StartupSnapshot snapshot = progress_->snapshot();
			target_fraction_ = std::clamp(snapshot.fraction, 0.0f, 1.0f);
			phase_ = snapshot.phase;
			if (phase_ != StartupPhase::Running) {
				freeze_clock(hwnd);
			}
			cancelling_ = snapshot.cancel_requested;
			const bool next_selection_mode = (snapshot.decision_state == StartupDecisionState::WaitingForShaderSelection) && !cancelling_ && phase_ == StartupPhase::Running;
			if (next_selection_mode) {
				catalog_summary_ = snapshot.catalog_summary;
				selection_error_ = widen_utf8(snapshot.selection_error);
				if (!selection_mode_) {
					selection_ = snapshot.selected_shader;
					compile_all_armed_ = false;
					archive_index_ = -1;
					if (!selection_.archived_entry_id.empty()) {
						for (size_t i = 0; i < catalog_summary_.archives.size(); ++i) {
							const auto& item = catalog_summary_.archives[i];
							if (item.entry_id == selection_.archived_entry_id && item.compatible) {
								archive_index_ = static_cast<int>(i);
								selection_.precision_mode = item.precision;
								selection_.opt_level = item.opt_level;
								selection_.use_cpu_only = false;
								break;
							}
						}
						if (archive_index_ < 0) {
							selection_.archived_entry_id.clear();
						}
					}
					const uint32_t opt = std::min<uint32_t>(selection_.opt_level, 2U);
					const bool fp64_ok = catalog_summary_.vulkan_available && catalog_summary_.fp64[opt].supported && catalog_summary_.fp64[opt].binary_available;
					const bool ds_ok = catalog_summary_.vulkan_available && catalog_summary_.ds[opt].supported && catalog_summary_.ds[opt].binary_available;
					const bool fp32_ok = catalog_summary_.vulkan_available && catalog_summary_.fp32[opt].supported && catalog_summary_.fp32[opt].binary_available;
					if (!catalog_summary_.vulkan_available) {
						selection_.use_cpu_only = true;
					} else if (!selection_.use_cpu_only) {
						const bool current_ok = (selection_.precision_mode == 0U && fp64_ok)
							|| (selection_.precision_mode == 1U && ds_ok)
							|| (selection_.precision_mode == 2U && fp32_ok);
						if (!current_ok) {
							if (fp64_ok) selection_.precision_mode = 0U;
							else if (ds_ok) selection_.precision_mode = 1U;
							else if (fp32_ok) selection_.precision_mode = 2U;
							else selection_.use_cpu_only = true;
						}
					}
				}
			} else {
				selection_error_.clear();
			}
			if (next_selection_mode != selection_mode_) {
				selection_mode_ = next_selection_mode;
				if (selection_mode_) {
					if (!clock_paused_for_selection_) {
						pause_started_ = std::chrono::steady_clock::now();
						clock_paused_for_selection_ = true;
						KillTimer(hwnd, kClockTimerId);
					}
				} else if (clock_paused_for_selection_) {
					paused_elapsed_ += std::chrono::steady_clock::now() - pause_started_;
					clock_paused_for_selection_ = false;
					if (clock_running_) {
						SetTimer(hwnd, kClockTimerId, kClockIntervalMs, nullptr);
					}
				}
				rebuild_layout();
				release_surfaces();
				resize_and_keep_in_workarea(hwnd);
			}
			stage_text_ = widen_utf8(snapshot.stage);
			if (cancelling_) {
				detail_text_ = L"Cancelling startup, finishing current operation";
			} else if (selection_mode_) {
				detail_text_ = L"Select GPU shader precision and optimization level, or start in CPU mode";
			} else if (phase_ == StartupPhase::Failed) {
				detail_text_ = widen_utf8(snapshot.error);
			} else {
				detail_text_ = widen_utf8(snapshot.detail);
			}

			bool has_active_or_failed = false;
			for (const auto& src : snapshot.subtasks) {
				if (src.status == SubtaskStatus::Active || src.status == SubtaskStatus::Failed) {
					has_active_or_failed = true;
					break;
				}
			}

			std::vector<VisualSubtask> updated;
			if (has_active_or_failed) {
				std::vector<const StartupSubtask*> ordered;
				ordered.reserve(snapshot.subtasks.size());
				for (const auto& src : snapshot.subtasks) {
					if (src.status == SubtaskStatus::Failed) {
						ordered.push_back(&src);
					}
				}
				for (const auto& src : snapshot.subtasks) {
					if (src.status == SubtaskStatus::Active) {
						ordered.push_back(&src);
					}
				}
				for (auto it = snapshot.subtasks.rbegin(); it != snapshot.subtasks.rend(); ++it) {
					if (it->status == SubtaskStatus::Completed) {
						ordered.push_back(&(*it));
					}
				}

				const size_t limit = std::min(ordered.size(), kMaxVisibleSubtasks);
				updated.reserve(limit);
				for (size_t i = 0; i < limit; ++i) {
					const StartupSubtask& src = *ordered[i];
					VisualSubtask item;
					item.id = widen_utf8(src.id);
					item.title = widen_utf8(src.title);
					item.detail = widen_utf8(src.detail);
					item.target_fraction = std::clamp(src.fraction, 0.0f, 1.0f);
					item.displayed_fraction = 0.0f;
					item.current_step = src.current_step;
					item.total_steps = src.total_steps;
					item.status = src.status;
					item.indeterminate = src.indeterminate;
					for (const auto& prev : subtasks_) {
						if (prev.id == item.id) {
							item.displayed_fraction = prev.displayed_fraction;
							break;
						}
					}
					updated.push_back(std::move(item));
				}
			}
			subtasks_ = std::move(updated);
			if (subtasks_.size() != visible_subtask_count_) {
				visible_subtask_count_ = subtasks_.size();
				rebuild_layout();
				release_surfaces();
				resize_and_keep_in_workarea(hwnd);
			}
		} catch (...) {
			return;
		}

		bool needs_ease = std::abs(target_fraction_ - displayed_fraction_) > 0.0005f;
		if (!needs_ease) {
			for (const auto& task : subtasks_) {
				if ((task.indeterminate && task.status == SubtaskStatus::Active) || std::abs(task.target_fraction - task.displayed_fraction) > 0.0005f) {
					needs_ease = true;
					break;
				}
			}
		}
		if (!ease_timer_active_ && needs_ease) {
			ease_timer_active_ = (SetTimer(hwnd, kEaseTimerId, kEaseIntervalMs, nullptr) != 0);
		}
		InvalidateRect(hwnd, nullptr, FALSE);
	}

	void advance_ease(HWND hwnd) noexcept {
		bool still_moving = false;
		const float delta = target_fraction_ - displayed_fraction_;
		if (std::abs(delta) < 0.0008f) {
			displayed_fraction_ = target_fraction_;
		} else {
			displayed_fraction_ += delta * 0.2f + std::copysign(0.0004f, delta);
			still_moving = true;
		}

		for (auto& task : subtasks_) {
			if (task.indeterminate && task.status == SubtaskStatus::Active) {
				still_moving = true;
			}
			const float sub_delta = task.target_fraction - task.displayed_fraction;
			if (std::abs(sub_delta) < 0.0008f) {
				task.displayed_fraction = task.target_fraction;
			} else {
				task.displayed_fraction += sub_delta * 0.24f + std::copysign(0.0005f, sub_delta);
				still_moving = true;
			}
		}

		if (!still_moving) {
			KillTimer(hwnd, kEaseTimerId);
			ease_timer_active_ = false;
		}
		InvalidateRect(hwnd, &ease_area_, FALSE);
	}

	void on_dpi_changed(HWND hwnd, WPARAM wparam, LPARAM lparam) noexcept {
		const UINT dpi = static_cast<UINT>(HIWORD(wparam));
		if (dpi == 0) {
			return;
		}
		dpi_ = dpi;
		apply_dpi_resources();
		const RECT* suggested = reinterpret_cast<const RECT*>(lparam);
		if (suggested != nullptr) {
			SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, client_width_, client_height_, SWP_NOZORDER | SWP_NOACTIVATE);
		}
		InvalidateRect(hwnd, nullptr, FALSE);
	}

	LRESULT handle_message(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) noexcept {
		switch (message) {
			case WM_ERASEBKGND:
				return 1;
			case WM_PAINT:
				paint(hwnd);
				return 0;
			case WM_NCHITTEST: {
				POINT point = point_from_lparam(lparam);
				ScreenToClient(hwnd, &point);
				if (control_at(point) != Control::None) {
					return HTCLIENT;
				}
				if (point.y >= 0 && point.y < title_height_) {
					return HTCAPTION;
				}
				return HTCLIENT;
			}
			case WM_SETCURSOR:
				if (LOWORD(lparam) == HTCLIENT && hover_ != Control::None && !(cancelling_ && hover_ == Control::Close)) {
					SetCursor(LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_HAND)));
					return TRUE;
				}
				break;
			case WM_MOUSEMOVE: {
				if (!tracking_mouse_) {
					TRACKMOUSEEVENT track{};
					track.cbSize = sizeof(track);
					track.dwFlags = TME_LEAVE;
					track.hwndTrack = hwnd;
					tracking_mouse_ = (TrackMouseEvent(&track) != FALSE);
				}
				set_hover(hwnd, control_at(point_from_lparam(lparam)));
				return 0;
			}
			case WM_MOUSELEAVE:
				tracking_mouse_ = false;
				set_hover(hwnd, Control::None);
				return 0;
			case WM_NCMOUSEMOVE:
				set_hover(hwnd, Control::None);
				break;
			case WM_LBUTTONDOWN: {
				pressed_ = control_at(point_from_lparam(lparam));
				if (pressed_ != Control::None) {
					SetCapture(hwnd);
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				return 0;
			}
			case WM_LBUTTONUP: {
				const Control released = control_at(point_from_lparam(lparam));
				const Control pressed = pressed_;
				pressed_ = Control::None;
				if (GetCapture() == hwnd) {
					ReleaseCapture();
				}
				InvalidateRect(hwnd, nullptr, FALSE);
				if (pressed != Control::None && pressed == released) {
					activate(hwnd, pressed);
				}
				return 0;
			}
			case WM_KEYDOWN:
				if (wparam == VK_ESCAPE) {
					request_cancel();
					return 0;
				}
				break;
			case WM_CLOSE:
				request_cancel();
				return 0;
			case WM_TIMER:
				if (wparam == kEaseTimerId) {
					advance_ease(hwnd);
				} else if (wparam == kClockTimerId) {
					InvalidateRect(hwnd, &percent_rect_, FALSE);
				}
				return 0;
			case WM_SIZE: {
				const int actual_w = static_cast<int>(LOWORD(lparam));
				const int actual_h = static_cast<int>(HIWORD(lparam));
				if (actual_w > 0 && actual_h > 0 && (actual_w != frame_.width || actual_h != frame_.height)) {
					release_surfaces();
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				return 0;
			}
			case WM_EXITSIZEMOVE:
				InvalidateRect(hwnd, nullptr, FALSE);
				return 0;
			case WM_DPICHANGED:
				on_dpi_changed(hwnd, wparam, lparam);
				return 0;
			case WM_DESTROY:
				KillTimer(hwnd, kClockTimerId);
				if (ease_timer_active_) {
					KillTimer(hwnd, kEaseTimerId);
					ease_timer_active_ = false;
				}
				PostQuitMessage(0);
				return 0;
			default:
				if (message == kMessageUpdate) {
					apply_snapshot(hwnd);
					return 0;
				}
				if (message == kMessageClose) {
					DestroyWindow(hwnd);
					return 0;
				}
				if (message == kMessageRaise) {
					raise_to_foreground(hwnd);
					return 0;
				}
				break;
		}
		return DefWindowProcW(hwnd, message, wparam, lparam);
	}

	static void raise_to_foreground(HWND hwnd) noexcept {
		if (hwnd == nullptr) {
			return;
		}
		const DWORD current_thread = GetCurrentThreadId();
		const HWND foreground = GetForegroundWindow();
		const DWORD foreground_thread = (foreground != nullptr) ? GetWindowThreadProcessId(foreground, nullptr) : 0;
		bool attached = false;
		if (foreground_thread != 0 && foreground_thread != current_thread) {
			attached = (AttachThreadInput(foreground_thread, current_thread, TRUE) != FALSE);
		}
		ShowWindow(hwnd, SW_SHOWNORMAL);
		SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
		SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
		BringWindowToTop(hwnd);
		SetForegroundWindow(hwnd);
		SetActiveWindow(hwnd);
		if (attached) {
			AttachThreadInput(foreground_thread, current_thread, FALSE);
		}
	}

	static LRESULT CALLBACK window_procedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
		StartupWindow* self = nullptr;
		if (message == WM_NCCREATE) {
			const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
			self = static_cast<StartupWindow*>(create->lpCreateParams);
			SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
		} else {
			self = reinterpret_cast<StartupWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
		}
		if (self == nullptr) {
			return DefWindowProcW(hwnd, message, wparam, lparam);
		}
		return self->handle_message(hwnd, message, wparam, lparam);
	}

	void post_update() noexcept {
		const HWND hwnd = hwnd_.load(std::memory_order_acquire);
		if (hwnd == nullptr) {
			return;
		}
		if (!update_pending_.exchange(true, std::memory_order_acq_rel)) {
			PostMessageW(hwnd, kMessageUpdate, 0, 0);
		}
	}

	void run() {
		start_time_ = std::chrono::steady_clock::now();
		instance_ = GetModuleHandleW(nullptr);
		load_commit_mono_fonts();
		class_icon_ = load_app_icon(GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), class_icon_owned_);
		class_icon_sm_ = load_app_icon(GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), class_icon_sm_owned_);

		WNDCLASSEXW window_class{};
		window_class.cbSize = sizeof(window_class);
		window_class.style = CS_HREDRAW | CS_VREDRAW;
		window_class.lpfnWndProc = &StartupWindow::window_procedure;
		window_class.hInstance = instance_;
		window_class.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
		window_class.hIcon = class_icon_;
		window_class.hIconSm = class_icon_sm_;
		window_class.lpszClassName = kWindowClassName;
		if (RegisterClassExW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
			release_class_icons();
			release_font_resources();
			ready_.set_value(false);
			return;
		}

		const std::wstring title = widen_utf8(ApplicationInfo::kProductName);
		const HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW, kWindowClassName, title.c_str(), WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, 0, 0, kLogicalWidth, kLogicalHeight, nullptr, nullptr, instance_, this);
		if (hwnd == nullptr) {
			UnregisterClassW(kWindowClassName, instance_);
			release_class_icons();
			release_font_resources();
			ready_.set_value(false);
			return;
		}
		hwnd_.store(hwnd, std::memory_order_release);
		SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(class_icon_));
		SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(class_icon_sm_));

		dpi_ = query_window_dpi(hwnd);
		apply_dpi_resources();
		place_window(hwnd);

		const DWORD corner_preference = 1;
		DwmSetWindowAttribute(hwnd, 33, &corner_preference, sizeof(corner_preference));
		const COLORREF no_border = 0xFFFFFFFEU;
		DwmSetWindowAttribute(hwnd, 34, &no_border, sizeof(no_border));

		raise_to_foreground(hwnd);
		UpdateWindow(hwnd);

		INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_WIN95_CLASSES};
		InitCommonControlsEx(&icc);
		tooltip_hwnd_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd, nullptr, instance_, nullptr);
		if (tooltip_hwnd_ != nullptr) {
			TOOLINFOW ti{};
			ti.cbSize = sizeof(ti);
			ti.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
			ti.hwnd = hwnd;
			ti.uId = 1;
			ti.lpszText = const_cast<LPWSTR>(L"");
			SendMessageW(tooltip_hwnd_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
			SendMessageW(tooltip_hwnd_, TTM_SETMAXTIPWIDTH, 0, 420);
		}

		clock_running_ = true;
		SetTimer(hwnd, kClockTimerId, kClockIntervalMs, nullptr);

		progress_->set_listener([this]() { post_update(); });
		ready_.set_value(true);
		post_update();

		MSG message{};
		while (GetMessageW(&message, nullptr, 0, 0) > 0) {
			TranslateMessage(&message);
			DispatchMessageW(&message);
		}

		progress_->set_listener({});
		hwnd_.store(nullptr, std::memory_order_release);
		release_surfaces();
		destroy_fonts();
		release_icon();
		UnregisterClassW(kWindowClassName, instance_);
		release_class_icons();
		release_font_resources();
	}

public:
	StartupWindow() = default;
	StartupWindow(const StartupWindow&) = delete;
	StartupWindow& operator=(const StartupWindow&) = delete;

	~StartupWindow() {
		close();
	}

	[[nodiscard]] bool open(StartupProgress& progress) {
		if (thread_.joinable()) {
			return false;
		}
		progress_ = &progress;
		std::future<bool> ready = ready_.get_future();
		thread_ = std::thread([this]() { run(); });
		const bool opened = ready.get();
		if (!opened) {
			thread_.join();
			progress_ = nullptr;
			progress.set_interactive_window_open(false);
		} else {
			progress.set_interactive_window_open(true);
		}
		return opened;
	}

	[[nodiscard]] bool is_open() const noexcept {
		return thread_.joinable();
	}

	void bring_to_front() noexcept {
		const HWND hwnd = hwnd_.load(std::memory_order_acquire);
		if (hwnd != nullptr) {
			PostMessageW(hwnd, kMessageRaise, 0, 0);
		}
	}

	void close() noexcept {
		if (!thread_.joinable()) {
			return;
		}
		if (progress_ != nullptr) {
			progress_->set_interactive_window_open(false);
		}
		const HWND hwnd = hwnd_.load(std::memory_order_acquire);
		if (hwnd != nullptr) {
			PostMessageW(hwnd, kMessageClose, 0, 0);
		}
		thread_.join();
		progress_ = nullptr;
	}
};

}

#else

#include "relativistic/startup/window_icon.hpp"
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <sys/types.h>
#include <unistd.h>

namespace Relativistic::Startup {

class StartupWindow {
private:
	static constexpr int kLogicalWidth = 660;
	static constexpr int kBaseHeight = 245;

	StartupProgress* progress_{nullptr};
	GLFWwindow* window_{nullptr};
	ImGuiContext* imgui_ctx_{nullptr};
	std::thread::id owner_thread_{};
	std::chrono::steady_clock::time_point start_time_{};
	std::chrono::steady_clock::time_point end_time_{};
	std::chrono::steady_clock::time_point pause_started_{};
	std::chrono::steady_clock::time_point last_render_time_{};
	std::chrono::steady_clock::duration paused_elapsed_{};
	bool clock_running_{true};
	bool clock_paused_for_selection_{false};
	bool selection_mode_{false};
	bool compile_all_armed_{false};
	int archive_index_{-1};
	StartupCatalogSummary catalog_summary_{};
	StartupShaderSelection selection_{};
	std::string selection_error_{};
	bool dragging_{false};
	double drag_start_x_{0.0};
	double drag_start_y_{0.0};

	static void open_external_url(std::string_view url) noexcept {
		const std::string target(url);
		const pid_t pid = ::fork();
		if (pid == 0) {
#if defined(__APPLE__)
			::execlp("open", "open", target.c_str(), nullptr);
#else
			::execlp("xdg-open", "xdg-open", target.c_str(), nullptr);
#endif
			::_exit(127);
		}
	}

	[[nodiscard]] static std::filesystem::path resolve_font_path() noexcept {
		namespace fs = std::filesystem;
		std::error_code ec;
		const fs::path rel("assets/fonts/CommitMonoV143/CommitMono-400-Regular.otf");
		const auto probe = [&ec, &rel](fs::path base) -> fs::path {
			for (size_t depth = 0; depth <= 4 && !base.empty(); ++depth) {
				const fs::path direct = base / rel;
				ec.clear();
				if (fs::is_regular_file(direct, ec)) {
					return direct;
				}
				const fs::path shared = base / "share" / "relativistic-engine" / rel;
				ec.clear();
				if (fs::is_regular_file(shared, ec)) {
					return shared;
				}
				const fs::path parent = base.parent_path();
				if (parent == base) {
					break;
				}
				base = parent;
			}
			return {};
		};
		ec.clear();
		if (const fs::path hit = probe(fs::current_path(ec)); !hit.empty()) {
			return hit;
		}
		return probe(PlatformBootstrap::executable_directory());
	}

	[[nodiscard]] static std::string format_duration_with_uncertainty(double mean_s, double uncertainty_s, uint32_t samples) {
		auto fmt_val = [](double sec, char* out, size_t cap) {
			if (sec >= 60.0) {
				const int mins = static_cast<int>(sec / 60.0);
				const double rem = sec - 60.0 * static_cast<double>(mins);
				std::snprintf(out, cap, "%d m %.0f s", mins, rem);
			} else if (sec < 1.0) {
				std::snprintf(out, cap, "%.2f s", sec);
			} else {
				std::snprintf(out, cap, "%.1f s", sec);
			}
		};
		char mean_buf[32]{};
		char unc_buf[32]{};
		fmt_val(mean_s, mean_buf, sizeof(mean_buf));
		fmt_val(uncertainty_s, unc_buf, sizeof(unc_buf));
		std::string res = mean_buf;
		if (uncertainty_s > 0.0) {
			res += " +/- ";
			res += unc_buf;
		}
		if (samples > 0U) {
			res += " (" + std::to_string(samples) + (samples == 1U ? " run)" : " runs)");
		}
		return res;
	}

	void resize_window_to(int target_width, int target_height) noexcept {
		if (window_ == nullptr) {
			return;
		}
		int cur_w = 0;
		int cur_h = 0;
		glfwGetWindowSize(window_, &cur_w, &cur_h);
		if (cur_w != target_width || cur_h != target_height) {
			glfwSetWindowSize(window_, target_width, target_height);
		}
	}

	void center_window() noexcept {
		if (window_ == nullptr) {
			return;
		}
		GLFWmonitor* monitor = glfwGetPrimaryMonitor();
		if (monitor == nullptr) {
			return;
		}
		const GLFWvidmode* mode = glfwGetVideoMode(monitor);
		if (mode == nullptr) {
			return;
		}
		int mon_x = 0;
		int mon_y = 0;
		glfwGetMonitorPos(monitor, &mon_x, &mon_y);
		int win_w = 0;
		int win_h = 0;
		glfwGetWindowSize(window_, &win_w, &win_h);
		glfwSetWindowPos(window_, mon_x + (mode->width - win_w) / 2, mon_y + (mode->height - win_h) / 2);
	}

	void install_window_callbacks() noexcept {
		glfwSetWindowUserPointer(window_, this);
		glfwSetMouseButtonCallback(window_, [](GLFWwindow* win, int button, int action, int mods) noexcept {
			auto* self = static_cast<StartupWindow*>(glfwGetWindowUserPointer(win));
			if (self == nullptr || self->imgui_ctx_ == nullptr) return;
			ImGuiContext* prev = ImGui::GetCurrentContext();
			ImGui::SetCurrentContext(self->imgui_ctx_);
			ImGui_ImplGlfw_MouseButtonCallback(win, button, action, mods);
			if (button == GLFW_MOUSE_BUTTON_LEFT) {
				if (action == GLFW_PRESS) {
					double cx = 0.0;
					double cy = 0.0;
					glfwGetCursorPos(win, &cx, &cy);
					int w = 0;
					int h = 0;
					glfwGetWindowSize(win, &w, &h);
					if (cy >= 0.0 && cy <= 34.0 && cx < static_cast<double>(w - 76)) {
						self->dragging_ = true;
						self->drag_start_x_ = cx;
						self->drag_start_y_ = cy;
					}
				} else if (action == GLFW_RELEASE) {
					self->dragging_ = false;
				}
			}
			ImGui::SetCurrentContext(prev);
		});
		glfwSetCursorPosCallback(window_, [](GLFWwindow* win, double x, double y) noexcept {
			auto* self = static_cast<StartupWindow*>(glfwGetWindowUserPointer(win));
			if (self == nullptr || self->imgui_ctx_ == nullptr) return;
			if (self->dragging_) {
				int wx = 0;
				int wy = 0;
				glfwGetWindowPos(win, &wx, &wy);
				glfwSetWindowPos(win, wx + static_cast<int>(x - self->drag_start_x_), wy + static_cast<int>(y - self->drag_start_y_));
			}
			ImGuiContext* prev = ImGui::GetCurrentContext();
			ImGui::SetCurrentContext(self->imgui_ctx_);
			ImGui_ImplGlfw_CursorPosCallback(win, x, y);
			ImGui::SetCurrentContext(prev);
		});
		glfwSetScrollCallback(window_, [](GLFWwindow* win, double xoff, double yoff) noexcept {
			auto* self = static_cast<StartupWindow*>(glfwGetWindowUserPointer(win));
			if (self == nullptr || self->imgui_ctx_ == nullptr) return;
			ImGuiContext* prev = ImGui::GetCurrentContext();
			ImGui::SetCurrentContext(self->imgui_ctx_);
			ImGui_ImplGlfw_ScrollCallback(win, xoff, yoff);
			ImGui::SetCurrentContext(prev);
		});
		glfwSetKeyCallback(window_, [](GLFWwindow* win, int key, int scancode, int action, int mods) noexcept {
			auto* self = static_cast<StartupWindow*>(glfwGetWindowUserPointer(win));
			if (self == nullptr || self->imgui_ctx_ == nullptr) return;
			if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS && self->progress_ != nullptr) {
				self->progress_->request_cancel();
			}
			ImGuiContext* prev = ImGui::GetCurrentContext();
			ImGui::SetCurrentContext(self->imgui_ctx_);
			ImGui_ImplGlfw_KeyCallback(win, key, scancode, action, mods);
			ImGui::SetCurrentContext(prev);
		});
		glfwSetWindowCloseCallback(window_, [](GLFWwindow* win) noexcept {
			auto* self = static_cast<StartupWindow*>(glfwGetWindowUserPointer(win));
			glfwSetWindowShouldClose(win, GLFW_FALSE);
			if (self != nullptr && self->progress_ != nullptr) {
				self->progress_->request_cancel();
			}
		});
	}

	void render_frame() noexcept {
		if (window_ == nullptr || imgui_ctx_ == nullptr || progress_ == nullptr) {
			return;
		}
		const StartupSnapshot snapshot = progress_->snapshot();
		if (snapshot.phase != StartupPhase::Running && clock_running_) {
			end_time_ = std::chrono::steady_clock::now();
			clock_running_ = false;
		}
		const bool cancelling = snapshot.cancel_requested;
		const bool next_selection_mode = (snapshot.decision_state == StartupDecisionState::WaitingForShaderSelection) && !cancelling && snapshot.phase == StartupPhase::Running;
		if (next_selection_mode) {
			catalog_summary_ = snapshot.catalog_summary;
			selection_error_ = snapshot.selection_error;
			if (!selection_mode_) {
				selection_ = snapshot.selected_shader;
				compile_all_armed_ = false;
				archive_index_ = -1;
				if (!selection_.archived_entry_id.empty()) {
					for (size_t i = 0; i < catalog_summary_.archives.size(); ++i) {
						const auto& item = catalog_summary_.archives[i];
						if (item.entry_id == selection_.archived_entry_id && item.compatible) {
							archive_index_ = static_cast<int>(i);
							selection_.precision_mode = item.precision;
							selection_.opt_level = item.opt_level;
							selection_.use_cpu_only = false;
							break;
						}
					}
					if (archive_index_ < 0) {
						selection_.archived_entry_id.clear();
					}
				}
				const uint32_t opt = std::min<uint32_t>(selection_.opt_level, 2U);
				const bool fp64_ok = catalog_summary_.vulkan_available && catalog_summary_.fp64[opt].supported && catalog_summary_.fp64[opt].binary_available;
				const bool ds_ok = catalog_summary_.vulkan_available && catalog_summary_.ds[opt].supported && catalog_summary_.ds[opt].binary_available;
				const bool fp32_ok = catalog_summary_.vulkan_available && catalog_summary_.fp32[opt].supported && catalog_summary_.fp32[opt].binary_available;
				if (!catalog_summary_.vulkan_available) {
					selection_.use_cpu_only = true;
				} else if (!selection_.use_cpu_only) {
					const bool current_ok = (selection_.precision_mode == 0U && fp64_ok)
						|| (selection_.precision_mode == 1U && ds_ok)
						|| (selection_.precision_mode == 2U && fp32_ok);
					if (!current_ok) {
						if (fp64_ok) selection_.precision_mode = 0U;
						else if (ds_ok) selection_.precision_mode = 1U;
						else if (fp32_ok) selection_.precision_mode = 2U;
						else selection_.use_cpu_only = true;
					}
				}
			}
		} else {
			selection_error_.clear();
		}

		if (next_selection_mode != selection_mode_) {
			selection_mode_ = next_selection_mode;
			if (selection_mode_) {
				if (!clock_paused_for_selection_) {
					pause_started_ = std::chrono::steady_clock::now();
					clock_paused_for_selection_ = true;
				}
			} else if (clock_paused_for_selection_) {
				paused_elapsed_ += std::chrono::steady_clock::now() - pause_started_;
				clock_paused_for_selection_ = false;
			}
		}

		std::vector<const StartupSubtask*> visible_subtasks;
		if (!selection_mode_) {
			bool has_active_or_failed = false;
			for (const auto& src : snapshot.subtasks) {
				if (src.status == SubtaskStatus::Active || src.status == SubtaskStatus::Failed) {
					has_active_or_failed = true;
					break;
				}
			}
			if (has_active_or_failed) {
				for (const auto& src : snapshot.subtasks) {
					if (src.status == SubtaskStatus::Failed) visible_subtasks.push_back(&src);
				}
				for (const auto& src : snapshot.subtasks) {
					if (src.status == SubtaskStatus::Active) visible_subtasks.push_back(&src);
				}
				for (auto it = snapshot.subtasks.rbegin(); it != snapshot.subtasks.rend(); ++it) {
					if (it->status == SubtaskStatus::Completed) visible_subtasks.push_back(&(*it));
				}
				if (visible_subtasks.size() > 3U) {
					visible_subtasks.resize(3U);
				}
			}
		}

		int desired_height = kBaseHeight;
		if (selection_mode_) {
			desired_height = (catalog_summary_.has_archives && !catalog_summary_.archives.empty()) ? 565 : 510;
		} else if (!visible_subtasks.empty()) {
			desired_height = kBaseHeight + 22 + static_cast<int>(visible_subtasks.size()) * 62;
		}
		resize_window_to(kLogicalWidth, desired_height);

		GLFWwindow* prev_gl = glfwGetCurrentContext();
		ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
		glfwMakeContextCurrent(window_);
		ImGui::SetCurrentContext(imgui_ctx_);

		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();

		ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
		ImGui::SetNextWindowSize(ImVec2(static_cast<float>(kLogicalWidth), static_cast<float>(desired_height)), ImGuiCond_Always);
		const ImGuiWindowFlags win_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings;

		if (ImGui::Begin("##StartupSplashRoot", nullptr, win_flags)) {
			ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(19.0f / 255.0f, 21.0f / 255.0f, 27.0f / 255.0f, 1.0f));
			if (ImGui::BeginChild("##SplashTitleBar", ImVec2(0.0f, 34.0f), false, ImGuiWindowFlags_NoScrollbar)) {
				ImGui::SetCursorPos(ImVec2(18.0f, 9.0f));
				ImGui::TextColored(ImVec4(95.0f / 255.0f, 103.0f / 255.0f, 120.0f / 255.0f, 1.0f), "Initialization - %s", std::string(ApplicationInfo::kProjectTitle).c_str());
				ImGui::SameLine(static_cast<float>(kLogicalWidth - 76));
				ImGui::SetCursorPosY(3.0f);
				if (ImGui::Button("_##SplashMin", ImVec2(32.0f, 28.0f))) {
					glfwIconifyWindow(window_);
				}
				ImGui::SameLine();
				ImGui::BeginDisabled(cancelling);
				if (ImGui::Button("X##SplashClose", ImVec2(32.0f, 28.0f))) {
					progress_->request_cancel();
				}
				ImGui::EndDisabled();
			}
			ImGui::EndChild();
			ImGui::PopStyleColor();
			ImGui::Separator();

			ImGui::SetCursorPosX(24.0f);
			ImGui::BeginGroup();
			ImGui::Spacing();
			ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", std::string(ApplicationInfo::kProductName).c_str());
			ImGui::TextColored(ImVec4(146.0f / 255.0f, 154.0f / 255.0f, 172.0f / 255.0f, 1.0f), "%s", std::string(ApplicationInfo::kDescription).c_str());
			ImGui::TextColored(ImVec4(88.0f / 255.0f, 166.0f / 255.0f, 255.0f / 255.0f, 1.0f), "Version %s", std::string(ApplicationInfo::kVersion).c_str());
			ImGui::Spacing();

			auto ref_time = clock_running_ ? std::chrono::steady_clock::now() : end_time_;
			if (clock_running_ && clock_paused_for_selection_) {
				ref_time = pause_started_;
			}
			const auto raw_elapsed = (ref_time > start_time_ + paused_elapsed_) ? (ref_time - start_time_ - paused_elapsed_) : std::chrono::steady_clock::duration::zero();
			const double seconds = static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(raw_elapsed).count()) / 1000.0;
			char time_buf[32]{};
			if (seconds >= 60.0) {
				const int mins = static_cast<int>(seconds / 60.0);
				std::snprintf(time_buf, sizeof(time_buf), "%d m %04.1f s", mins, seconds - 60.0 * static_cast<double>(mins));
			} else {
				std::snprintf(time_buf, sizeof(time_buf), "%.1f s", seconds);
			}
			const int percent = static_cast<int>(std::clamp(snapshot.fraction, 0.0f, 1.0f) * 100.0f + 0.5f);
			const std::string stage_label = snapshot.stage.empty() ? std::string("Initializing") : snapshot.stage;
			ImGui::TextUnformatted(stage_label.c_str());
			ImGui::SameLine(static_cast<float>(kLogicalWidth - 180));
			if (selection_mode_) {
				ImGui::TextColored(ImVec4(88.0f / 255.0f, 166.0f / 255.0f, 255.0f / 255.0f, 1.0f), "Paused (%s)", time_buf);
			} else {
				ImGui::TextColored(ImVec4(88.0f / 255.0f, 166.0f / 255.0f, 255.0f / 255.0f, 1.0f), "%d%% (%s)", percent, time_buf);
			}

			const float content_w = static_cast<float>(kLogicalWidth - 48);
			ImGui::PushTextWrapPos(content_w + 24.0f);
			if (cancelling) {
				ImGui::TextColored(ImVec4(245.0f / 255.0f, 180.0f / 255.0f, 80.0f / 255.0f, 1.0f), "Cancelling startup, finishing current operation");
			} else if (selection_mode_) {
				ImGui::TextColored(ImVec4(146.0f / 255.0f, 154.0f / 255.0f, 172.0f / 255.0f, 1.0f), "Select GPU shader precision and optimization level, or start in CPU mode");
			} else if (snapshot.phase == StartupPhase::Failed) {
				ImGui::TextColored(ImVec4(1.0f, 95.0f / 255.0f, 95.0f / 255.0f, 1.0f), "%s", snapshot.error.c_str());
			} else {
				ImGui::TextColored(ImVec4(146.0f / 255.0f, 154.0f / 255.0f, 172.0f / 255.0f, 1.0f), "%s", snapshot.detail.c_str());
			}
			ImGui::PopTextWrapPos();

			ImGui::ProgressBar(std::clamp(snapshot.fraction, 0.0f, 1.0f), ImVec2(content_w, 8.0f), "");

			if (selection_mode_) {
				ImGui::Spacing();
				if (catalog_summary_.vulkan_available) {
					ImGui::TextColored(ImVec4(88.0f / 255.0f, 166.0f / 255.0f, 255.0f / 255.0f, 1.0f), "Compute Hardware: %s", catalog_summary_.device_name.c_str());
					ImGui::TextDisabled("%s", catalog_summary_.supports_fp64
						? "Hardware IEEE 754 Float64, Double-Single, and Float32 shaders are supported."
						: "Hardware Float64 is unsupported; Double-Single is recommended for high accuracy.");
				} else {
					ImGui::TextColored(ImVec4(245.0f / 255.0f, 180.0f / 255.0f, 80.0f / 255.0f, 1.0f), "Compute Hardware: No Vulkan compute GPU detected");
					ImGui::TextDisabled("The engine will use the multi-threaded CPU geodesic renderer.");
				}
				ImGui::Spacing();

				const uint32_t opt = std::min<uint32_t>(selection_.opt_level, 2U);
				const bool fp64_ok = catalog_summary_.vulkan_available && catalog_summary_.fp64[opt].supported && catalog_summary_.fp64[opt].binary_available;
				const bool ds_ok = catalog_summary_.vulkan_available && catalog_summary_.ds[opt].supported && catalog_summary_.ds[opt].binary_available;
				const bool fp32_ok = catalog_summary_.vulkan_available && catalog_summary_.fp32[opt].supported && catalog_summary_.fp32[opt].binary_available;

				ImGui::TextUnformatted("Arithmetic Precision");
				const float seg_w = (content_w - 12.0f) * 0.25f;
				auto seg_btn = [&](const char* lbl, bool sel, bool enabled) -> bool {
					ImGui::BeginDisabled(!enabled);
					if (sel && enabled) {
						ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(74.0f / 255.0f, 148.0f / 255.0f, 1.0f, 1.0f));
					}
					const bool clicked = ImGui::Button(lbl, ImVec2(seg_w, 26.0f));
					if (sel && enabled) {
						ImGui::PopStyleColor();
					}
					ImGui::EndDisabled();
					return clicked;
				};
				if (seg_btn("FP64 Native", !selection_.use_cpu_only && selection_.precision_mode == 0U, fp64_ok)) {
					compile_all_armed_ = false;
					selection_error_.clear();
					selection_.use_cpu_only = false;
					selection_.precision_mode = 0U;
				}
				ImGui::SameLine(0.0f, 4.0f);
				if (seg_btn("Double-Single", !selection_.use_cpu_only && selection_.precision_mode == 1U, ds_ok)) {
					compile_all_armed_ = false;
					selection_error_.clear();
					selection_.use_cpu_only = false;
					selection_.precision_mode = 1U;
				}
				ImGui::SameLine(0.0f, 4.0f);
				if (seg_btn("FP32 Fast", !selection_.use_cpu_only && selection_.precision_mode == 2U, fp32_ok)) {
					compile_all_armed_ = false;
					selection_error_.clear();
					selection_.use_cpu_only = false;
					selection_.precision_mode = 2U;
				}
				ImGui::SameLine(0.0f, 4.0f);
				if (seg_btn("CPU Only", selection_.use_cpu_only, true)) {
					compile_all_armed_ = false;
					selection_error_.clear();
					selection_.use_cpu_only = true;
				}

				const bool opt_enabled = catalog_summary_.vulkan_available && !selection_.use_cpu_only;
				ImGui::Spacing();
				ImGui::TextUnformatted("Shader Optimization");
				const float opt_w = (content_w - 8.0f) / 3.0f;
				auto opt_btn = [&](const char* lbl, uint32_t lvl) {
					ImGui::BeginDisabled(!opt_enabled);
					if (selection_.opt_level == lvl && opt_enabled) {
						ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(74.0f / 255.0f, 148.0f / 255.0f, 1.0f, 1.0f));
					}
					if (ImGui::Button(lbl, ImVec2(opt_w, 26.0f))) {
						compile_all_armed_ = false;
						selection_error_.clear();
						selection_.opt_level = lvl;
					}
					if (selection_.opt_level == lvl && opt_enabled) {
						ImGui::PopStyleColor();
					}
					ImGui::EndDisabled();
				};
				opt_btn("Dev Fast", 0U);
				ImGui::SameLine(0.0f, 4.0f);
				opt_btn("Balanced", 1U);
				ImGui::SameLine(0.0f, 4.0f);
				opt_btn("Max Perf", 2U);

				bool archive_compatible = true;
				if (catalog_summary_.has_archives && !catalog_summary_.archives.empty()) {
					ImGui::Spacing();
					ImGui::TextUnformatted("Shader Binary Source");
					std::string arch_text = "Current Build SPIR-V";
					if (archive_index_ >= 0 && static_cast<size_t>(archive_index_) < catalog_summary_.archives.size()) {
						const auto& item = catalog_summary_.archives[static_cast<size_t>(archive_index_)];
						arch_text = item.label + " (" + item.status_text + ")";
						archive_compatible = item.compatible;
					}
					ImGui::BeginDisabled(!opt_enabled);
					ImGui::TextUnformatted(arch_text.c_str());
					ImGui::SameLine(content_w - 36.0f);
					if (ImGui::Button("<##ArchPrev", ImVec2(26.0f, 22.0f))) {
						compile_all_armed_ = false;
						selection_error_.clear();
						if (archive_index_ < 0) archive_index_ = static_cast<int>(catalog_summary_.archives.size()) - 1;
						else archive_index_ = (archive_index_ == 0) ? -1 : (archive_index_ - 1);
						if (archive_index_ >= 0) {
							const auto& item = catalog_summary_.archives[static_cast<size_t>(archive_index_)];
							selection_.archived_entry_id = item.entry_id;
							selection_.precision_mode = item.precision;
							selection_.opt_level = item.opt_level;
							selection_.use_cpu_only = false;
						} else {
							selection_.archived_entry_id.clear();
						}
					}
					ImGui::SameLine();
					if (ImGui::Button(">##ArchNext", ImVec2(26.0f, 22.0f))) {
						compile_all_armed_ = false;
						selection_error_.clear();
						if (archive_index_ + 1 >= static_cast<int>(catalog_summary_.archives.size())) archive_index_ = -1;
						else ++archive_index_;
						if (archive_index_ >= 0) {
							const auto& item = catalog_summary_.archives[static_cast<size_t>(archive_index_)];
							selection_.archived_entry_id = item.entry_id;
							selection_.precision_mode = item.precision;
							selection_.opt_level = item.opt_level;
							selection_.use_cpu_only = false;
						} else {
							selection_.archived_entry_id.clear();
						}
					}
					ImGui::EndDisabled();
				}

				ImGui::Spacing();
				std::string est_line;
				ImVec4 est_color(146.0f / 255.0f, 154.0f / 255.0f, 172.0f / 255.0f, 1.0f);
				if (compile_all_armed_) {
					est_line = "Click Confirm Compile All to build FP64, Double-Single, and FP32 shaders.";
					est_color = ImVec4(245.0f / 255.0f, 180.0f / 255.0f, 80.0f / 255.0f, 1.0f);
				} else if (!selection_error_.empty()) {
					est_line = selection_error_;
					est_color = ImVec4(1.0f, 95.0f / 255.0f, 95.0f / 255.0f, 1.0f);
				} else if (selection_.use_cpu_only) {
					est_line = "CPU Software Path: Ready immediately with zero GPU shader compilation.";
					est_color = ImVec4(96.0f / 255.0f, 188.0f / 255.0f, 146.0f / 255.0f, 1.0f);
				} else if (!catalog_summary_.vulkan_available) {
					est_line = "No Vulkan compute GPU detected; start in CPU mode to continue.";
					est_color = ImVec4(245.0f / 255.0f, 180.0f / 255.0f, 80.0f / 255.0f, 1.0f);
				} else {
					const auto& sum = (selection_.precision_mode == 0U)
						? catalog_summary_.fp64[opt]
						: ((selection_.precision_mode == 1U) ? catalog_summary_.ds[opt] : catalog_summary_.fp32[opt]);
					if (!sum.supported || !sum.binary_available) {
						est_line = sum.reason;
						est_color = ImVec4(245.0f / 255.0f, 180.0f / 255.0f, 80.0f / 255.0f, 1.0f);
					} else if (sum.warm_cache_ready) {
						est_line = (sum.estimated_warm_seconds > 0.0)
							? ("Warm Cache Ready: Estimated load time " + format_duration_with_uncertainty(sum.estimated_warm_seconds, sum.estimated_warm_uncertainty, sum.warm_sample_count))
							: "Warm Cache Ready: Driver PSO cache present.";
						est_color = ImVec4(96.0f / 255.0f, 188.0f / 255.0f, 146.0f / 255.0f, 1.0f);
					} else if (sum.estimated_cold_seconds > 0.0) {
						est_line = "Cold Compile Required: Estimated time " + format_duration_with_uncertainty(sum.estimated_cold_seconds, sum.estimated_cold_uncertainty, sum.cold_sample_count);
						est_color = ImVec4(245.0f / 255.0f, 180.0f / 255.0f, 80.0f / 255.0f, 1.0f);
					} else {
						est_line = "Cold Compile Required: First-time driver compilation for this configuration.";
						est_color = ImVec4(245.0f / 255.0f, 180.0f / 255.0f, 80.0f / 255.0f, 1.0f);
					}
				}
				ImGui::PushTextWrapPos(content_w + 24.0f);
				ImGui::TextColored(est_color, "%s", est_line.c_str());
				ImGui::PopTextWrapPos();
				ImGui::Spacing();

				const bool can_launch_gpu = selection_.use_cpu_only
					|| (archive_compatible && catalog_summary_.vulkan_available && ((selection_.precision_mode == 0U && fp64_ok) || (selection_.precision_mode == 1U && ds_ok) || (selection_.precision_mode == 2U && fp32_ok)));
				const bool can_compile_all = catalog_summary_.vulkan_available && (fp64_ok || ds_ok || fp32_ok);

				ImGui::SetCursorPosX(static_cast<float>(kLogicalWidth) - 24.0f - 360.0f);
				ImGui::BeginDisabled(!can_compile_all);
				if (ImGui::Button(compile_all_armed_ ? "Confirm Compile All?" : "Compile All", ImVec2(175.0f, 28.0f))) {
					if (!compile_all_armed_) {
						compile_all_armed_ = true;
					} else {
						compile_all_armed_ = false;
						StartupShaderSelection all_sel = selection_;
						all_sel.use_cpu_only = false;
						all_sel.compile_all_precisions = true;
						if (all_sel.precision_mode == 0U && !catalog_summary_.supports_fp64) {
							all_sel.precision_mode = 1U;
						}
						all_sel.archived_entry_id.clear();
						progress_->submit_startup_shader_selection(all_sel);
					}
				}
				ImGui::EndDisabled();
				ImGui::SameLine(0.0f, 10.0f);
				ImGui::BeginDisabled(!can_launch_gpu);
				if (ImGui::Button("Continue", ImVec2(175.0f, 28.0f))) {
					compile_all_armed_ = false;
					StartupShaderSelection sel = selection_;
					sel.compile_all_precisions = false;
					progress_->submit_startup_shader_selection(sel);
				}
				ImGui::EndDisabled();
			} else if (!visible_subtasks.empty()) {
				ImGui::Spacing();
				ImGui::Separator();
				for (const StartupSubtask* task : visible_subtasks) {
					ImGui::Spacing();
					ImGui::TextUnformatted(task->title.c_str());
					ImGui::SameLine(static_cast<float>(kLogicalWidth - 180));
					const int sub_pct = static_cast<int>(std::clamp(task->fraction, 0.0f, 1.0f) * 100.0f + 0.5f);
					if (task->status == SubtaskStatus::Failed) {
						ImGui::TextColored(ImVec4(1.0f, 95.0f / 255.0f, 95.0f / 255.0f, 1.0f), "Failed");
					} else if (task->indeterminate && task->status == SubtaskStatus::Active) {
						ImGui::TextColored(ImVec4(88.0f / 255.0f, 166.0f / 255.0f, 255.0f / 255.0f, 1.0f), "Compiling...");
					} else if (task->total_steps > 0U) {
						ImGui::TextColored(ImVec4(88.0f / 255.0f, 166.0f / 255.0f, 255.0f / 255.0f, 1.0f), "Step %u/%u (%d%%)", task->current_step, task->total_steps, sub_pct);
					} else {
						ImGui::TextColored(ImVec4(88.0f / 255.0f, 166.0f / 255.0f, 255.0f / 255.0f, 1.0f), "%d%%", sub_pct);
					}
					if (!task->detail.empty()) {
						ImGui::TextDisabled("%s", task->detail.c_str());
					}
					ImGui::ProgressBar(std::clamp(task->fraction, 0.0f, 1.0f), ImVec2(content_w, 4.0f), "");
				}
			}

			ImGui::SetCursorPosY(static_cast<float>(desired_height - 42));
			ImGui::Separator();
			ImGui::SetCursorPosY(static_cast<float>(desired_height - 34));
			ImGui::TextDisabled("%s (%s)", std::string(ApplicationInfo::kDeveloper).c_str(), std::string(ApplicationInfo::kOrganization).c_str());
			ImGui::SameLine(static_cast<float>(kLogicalWidth - 262));
			if (ImGui::Button("License", ImVec2(74.0f, 24.0f))) {
				open_external_url(ApplicationInfo::kLicenseUrl);
			}
			ImGui::SameLine();
			if (ImGui::Button("Docs", ImVec2(74.0f, 24.0f))) {
				open_external_url(ApplicationInfo::kDocumentationUrl);
			}
			ImGui::SameLine();
			if (ImGui::Button("GitHub", ImVec2(74.0f, 24.0f))) {
				open_external_url(ApplicationInfo::kRepositoryUrl);
			}
			ImGui::EndGroup();
		}
		ImGui::End();

		ImGui::Render();
		int fb_w = 0;
		int fb_h = 0;
		glfwGetFramebufferSize(window_, &fb_w, &fb_h);
		glViewport(0, 0, fb_w, fb_h);
		glClearColor(14.0f / 255.0f, 16.0f / 255.0f, 20.0f / 255.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
		glfwSwapBuffers(window_);

		ImGui::SetCurrentContext(prev_ctx);
		glfwMakeContextCurrent(prev_gl);
	}

	void pump_events(bool force_render = false) noexcept {
		if (window_ == nullptr || std::this_thread::get_id() != owner_thread_) {
			return;
		}
		glfwPollEvents();
		const auto now = std::chrono::steady_clock::now();
		if (force_render || (now - last_render_time_) >= std::chrono::milliseconds(16)) {
			last_render_time_ = now;
			render_frame();
		}
	}

public:
	StartupWindow() = default;
	StartupWindow(const StartupWindow&) = delete;
	StartupWindow& operator=(const StartupWindow&) = delete;

	~StartupWindow() {
		close();
	}

	[[nodiscard]] bool open(StartupProgress& progress) noexcept {
		if (window_ != nullptr) {
			return false;
		}
		try {
			if (!glfwInit()) {
				return false;
			}
			glfwDefaultWindowHints();
			glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
			glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
			glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if defined(__APPLE__)
			glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
			glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
			glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
			glfwWindowHint(GLFW_VISIBLE, GLFW_TRUE);

			const std::string title(ApplicationInfo::kProductName);
			window_ = glfwCreateWindow(kLogicalWidth, kBaseHeight, title.c_str(), nullptr, nullptr);
			if (window_ == nullptr) {
				return false;
			}
			apply_glfw_window_icon(window_);
			center_window();

			GLFWwindow* prev_gl = glfwGetCurrentContext();
			ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
			glfwMakeContextCurrent(window_);
			glfwSwapInterval(0);

			IMGUI_CHECKVERSION();
			imgui_ctx_ = ImGui::CreateContext();
			ImGui::SetCurrentContext(imgui_ctx_);
			ImGuiIO& io = ImGui::GetIO();
			io.IniFilename = nullptr;
			const std::filesystem::path font_path = resolve_font_path();
			if (!font_path.empty()) {
				io.Fonts->AddFontFromFileTTF(font_path.string().c_str(), 14.0f);
			}
			ImGui::StyleColorsDark();
			ImGuiStyle& style = ImGui::GetStyle();
			style.Colors[ImGuiCol_WindowBg] = ImVec4(14.0f / 255.0f, 16.0f / 255.0f, 20.0f / 255.0f, 1.0f);
			style.Colors[ImGuiCol_PlotHistogram] = ImVec4(74.0f / 255.0f, 148.0f / 255.0f, 1.0f, 1.0f);
			style.Colors[ImGuiCol_Button] = ImVec4(26.0f / 255.0f, 30.0f / 255.0f, 40.0f / 255.0f, 1.0f);
			style.Colors[ImGuiCol_ButtonHovered] = ImVec4(36.0f / 255.0f, 42.0f / 255.0f, 56.0f / 255.0f, 1.0f);
			style.Colors[ImGuiCol_ButtonActive] = ImVec4(48.0f / 255.0f, 56.0f / 255.0f, 76.0f / 255.0f, 1.0f);
			style.FrameRounding = 2.0f;

			ImGui_ImplGlfw_InitForOpenGL(window_, false);
			ImGui_ImplOpenGL3_Init("#version 330");
			install_window_callbacks();

			ImGui::SetCurrentContext(prev_ctx);
			glfwMakeContextCurrent(prev_gl);

			owner_thread_ = std::this_thread::get_id();
			start_time_ = std::chrono::steady_clock::now();
			clock_running_ = true;
			progress_ = &progress;
			progress_->set_interactive_window_open(true);
			progress_->set_pump_callback([this]() { pump_events(false); });
			progress_->set_listener([this]() { pump_events(false); });
			pump_events(true);
			return true;
		} catch (...) {
			close();
			return false;
		}
	}

	[[nodiscard]] bool is_open() const noexcept {
		return window_ != nullptr;
	}

	void bring_to_front() noexcept {
		if (window_ != nullptr && std::this_thread::get_id() == owner_thread_) {
			glfwFocusWindow(window_);
		}
	}

	void close() noexcept {
		if (progress_ != nullptr) {
			progress_->set_listener({});
			progress_->set_pump_callback({});
			progress_->set_interactive_window_open(false);
			progress_ = nullptr;
		}
		if (imgui_ctx_ != nullptr) {
			GLFWwindow* prev_gl = glfwGetCurrentContext();
			ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
			if (window_ != nullptr) {
				glfwMakeContextCurrent(window_);
			}
			ImGui::SetCurrentContext(imgui_ctx_);
			ImGui_ImplOpenGL3_Shutdown();
			ImGui_ImplGlfw_Shutdown();
			ImGui::DestroyContext(imgui_ctx_);
			imgui_ctx_ = nullptr;
			ImGui::SetCurrentContext((prev_ctx != imgui_ctx_) ? prev_ctx : nullptr);
			glfwMakeContextCurrent((prev_gl != window_) ? prev_gl : nullptr);
		}
		if (window_ != nullptr) {
			glfwDestroyWindow(window_);
			window_ = nullptr;
		}
	}
};

}

#endif
