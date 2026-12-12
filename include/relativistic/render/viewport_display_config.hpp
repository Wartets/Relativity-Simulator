#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace Relativistic::Render {

enum class ViewportResizeMode : uint32_t {
	AdaptiveAspectPreserving = 0,
	FitWithBars = 1,
	FillAndCrop = 2,
	FixedResolution = 3,
	LegacyStretch = 4
};

inline constexpr uint32_t kViewportResizeModeCount = 5;

inline constexpr std::array<const char*, kViewportResizeModeCount> kViewportResizeModeNames{
	"Adaptive Aspect-Preserving (Smart)",
	"Fit With Bars (Letterbox / Pillarbox)",
	"Fill & Crop (Cover Frame)",
	"Fixed Resolution (Centered)",
	"Legacy Stretch To Fill"
};

enum class ViewportFovScalingMode : uint32_t {
	AutoSmart = 0,
	HorPlus = 1,
	VertPlus = 2,
	Diagonal = 3
};

inline constexpr uint32_t kViewportFovScalingModeCount = 4;

inline constexpr std::array<const char*, kViewportFovScalingModeCount> kViewportFovScalingModeNames{
	"Auto Smart (Expand Without Clipping)",
	"Hor+ (Lock Vertical FOV)",
	"Vert+ (Lock Horizontal FOV)",
	"Diagonal (Balanced Area)"
};

enum class ViewportAspectPreset : uint32_t {
	WindowNative = 0,
	Ratio16x9 = 1,
	Ratio16x10 = 2,
	Ratio4x3 = 3,
	Ratio3x2 = 4,
	Ratio21x9 = 5,
	Ratio2x1 = 6,
	Ratio1x1 = 7,
	Ratio9x16 = 8,
	Custom = 9
};

inline constexpr uint32_t kViewportAspectPresetCount = 10;

inline constexpr std::array<const char*, kViewportAspectPresetCount> kViewportAspectPresetNames{
	"Window Native",
	"16:9 (Widescreen)",
	"16:10 (Studio)",
	"4:3 (Classic)",
	"3:2 (Photographic)",
	"21:9 (Ultrawide)",
	"2:1 (Panoramic)",
	"1:1 (Square)",
	"9:16 (Vertical)",
	"Custom"
};

enum class ViewportPixelFilterMode : uint32_t {
	NearestNeighbor = 0,
	Bilinear = 1,
	Bicubic = 2,
	Lanczos = 3,
	Spline = 4,
	Sinc = 5,
	Hermite = 6,
	MitchellNetravali = 7,
	CatmullRom = 8,
	Area = 9,
	Box = 10,
	Hamming = 11,
	Blackman = 12,
	Gaussian = 13,
	Bessel = 14,
	Quadratic = 15
};

inline constexpr uint32_t kViewportPixelFilterModeCount = 16;

inline constexpr std::array<const char*, kViewportPixelFilterModeCount> kViewportPixelFilterModeNames{
	"Nearest Neighbor",
	"Bilinear (Default)",
	"Bicubic",
	"Lanczos",
	"Spline (Cubic B-Spline)",
	"Sinc",
	"Hermite",
	"Mitchell-Netravali",
	"Catmull-Rom",
	"Area",
	"Box",
	"Hamming",
	"Blackman",
	"Gaussian",
	"Bessel",
	"Quadratic"
};

struct ViewportDisplayConfig {
	ViewportResizeMode resize_mode{ViewportResizeMode::AdaptiveAspectPreserving};
	ViewportFovScalingMode fov_scaling_mode{ViewportFovScalingMode::AutoSmart};
	ViewportAspectPreset aspect_preset{ViewportAspectPreset::Ratio16x9};
	float custom_aspect_width{16.0f};
	float custom_aspect_height{9.0f};
	uint32_t fixed_width{1280};
	uint32_t fixed_height{720};
	bool fixed_scale_to_fit{true};
	bool preserve_aspect_during_drag{true};
	bool allsky_preserve_aspect{true};
	std::array<float, 3> letterbox_color{0.0f, 0.0f, 0.0f};
	ViewportPixelFilterMode pixel_filter{ViewportPixelFilterMode::Bilinear};
	float filter_radius{3.0f};
	float filter_sigma{0.5f};
	float filter_mitchell_b{1.0f / 3.0f};
	float filter_mitchell_c{1.0f / 3.0f};
	bool filter_anti_ringing{false};

	[[nodiscard]] double resolve_aspect_ratio(double window_aspect) const noexcept {
		switch (aspect_preset) {
			case ViewportAspectPreset::WindowNative: return std::max(window_aspect, 0.05);
			case ViewportAspectPreset::Ratio16x9: return 16.0 / 9.0;
			case ViewportAspectPreset::Ratio16x10: return 16.0 / 10.0;
			case ViewportAspectPreset::Ratio4x3: return 4.0 / 3.0;
			case ViewportAspectPreset::Ratio3x2: return 3.0 / 2.0;
			case ViewportAspectPreset::Ratio21x9: return 21.0 / 9.0;
			case ViewportAspectPreset::Ratio2x1: return 2.0;
			case ViewportAspectPreset::Ratio1x1: return 1.0;
			case ViewportAspectPreset::Ratio9x16: return 9.0 / 16.0;
			case ViewportAspectPreset::Custom:
			default: {
				const double w = std::max(static_cast<double>(custom_aspect_width), 0.1);
				const double h = std::max(static_cast<double>(custom_aspect_height), 0.1);
				return std::clamp(w / h, 0.05, 20.0);
			}
		}
	}

	void sanitize() noexcept {
		if (static_cast<uint32_t>(resize_mode) >= kViewportResizeModeCount) {
			resize_mode = ViewportResizeMode::AdaptiveAspectPreserving;
		}
		if (static_cast<uint32_t>(fov_scaling_mode) >= kViewportFovScalingModeCount) {
			fov_scaling_mode = ViewportFovScalingMode::AutoSmart;
		}
		if (static_cast<uint32_t>(aspect_preset) >= kViewportAspectPresetCount) {
			aspect_preset = ViewportAspectPreset::Ratio16x9;
		}
		if (static_cast<uint32_t>(pixel_filter) >= kViewportPixelFilterModeCount) {
			pixel_filter = ViewportPixelFilterMode::Bilinear;
		}
		custom_aspect_width = std::clamp(custom_aspect_width, 1.0f, 100.0f);
		custom_aspect_height = std::clamp(custom_aspect_height, 1.0f, 100.0f);
		fixed_width = std::clamp(fixed_width, 64U, 3840U);
		fixed_height = std::clamp(fixed_height, 64U, 2160U);
		filter_radius = std::clamp(filter_radius, 2.0f, 4.0f);
		filter_sigma = std::clamp(filter_sigma, 0.15f, 2.0f);
		filter_mitchell_b = std::clamp(filter_mitchell_b, 0.0f, 1.0f);
		filter_mitchell_c = std::clamp(filter_mitchell_c, 0.0f, 1.0f);
		for (float& ch : letterbox_color) {
			ch = std::clamp(ch, 0.0f, 1.0f);
		}
	}
};

struct ViewportColorGradingConfig {
	bool enabled{false};
	float contrast{1.0f};
	float saturation{1.0f};
	float lift{0.0f};
	float gamma{1.0f};
	float gain{1.0f};
	float vignette_strength{0.0f};
	float highlights{0.0f};
	float shadows{0.0f};

	[[nodiscard]] constexpr bool is_identity() const noexcept {
		return (contrast == 1.0f)
			&& (saturation == 1.0f)
			&& (lift == 0.0f)
			&& (gamma == 1.0f)
			&& (gain == 1.0f)
			&& (vignette_strength <= 0.0f)
			&& (highlights == 0.0f)
			&& (shadows == 0.0f);
	}
};

struct ViewportLayoutResult {
	uint32_t render_w{1280};
	uint32_t render_h{720};
	double effective_fov_rad{1.0471975511965976};
	bool allsky_preserve_aspect{true};
	float display_pos_offset_x{0.0f};
	float display_pos_offset_y{0.0f};
	float display_size_x{1280.0f};
	float display_size_y{720.0f};
	bool has_bars{false};
};

[[nodiscard]] inline std::pair<uint32_t, uint32_t> clamp_render_dimensions_preserving_aspect(double raw_w, double raw_h) noexcept {
	const double safe_w = std::max(raw_w, 1.0);
	const double safe_h = std::max(raw_h, 1.0);
	double scale = 1.0;
	const double min_dim = std::min(safe_w, safe_h);
	if (min_dim < 64.0) {
		scale = std::min({64.0 / min_dim, 3840.0 / safe_w, 2160.0 / safe_h});
	}
	if (safe_w * scale > 3840.0 || safe_h * scale > 2160.0) {
		scale = std::min(3840.0 / safe_w, 2160.0 / safe_h);
	}
	const uint32_t out_w = std::clamp(static_cast<uint32_t>(std::llround(safe_w * scale)), 16U, 3840U);
	const uint32_t out_h = std::clamp(static_cast<uint32_t>(std::llround(safe_h * scale)), 16U, 2160U);
	return {out_w, out_h};
}

[[nodiscard]] inline ViewportLayoutResult compute_viewport_layout(
	float avail_w,
	float avail_h,
	float fb_scale_x,
	float fb_scale_y,
	float active_scale,
	double base_fov_rad,
	uint32_t projection_mode,
	const ViewportDisplayConfig& cfg
) noexcept {
	ViewportLayoutResult out{};
	const double safe_avail_w = std::max(static_cast<double>(avail_w), 1.0);
	const double safe_avail_h = std::max(static_cast<double>(avail_h), 1.0);
	const double scale_x = std::max(static_cast<double>(fb_scale_x), 0.5);
	const double scale_y = std::max(static_cast<double>(fb_scale_y), 0.5);
	const double win_aspect = safe_avail_w / safe_avail_h;
	const double clamped_fov = std::clamp(base_fov_rad, 5.0 * (std::numbers::pi / 180.0), 175.0 * (std::numbers::pi / 180.0));
	const double tan_base = std::tan(clamped_fov * 0.5);
	const bool is_allsky = (projection_mode == 3U || projection_mode == 7U);

	out.display_pos_offset_x = 0.0f;
	out.display_pos_offset_y = 0.0f;
	out.display_size_x = static_cast<float>(safe_avail_w);
	out.display_size_y = static_cast<float>(safe_avail_h);
	out.effective_fov_rad = clamped_fov;
	out.allsky_preserve_aspect = cfg.allsky_preserve_aspect;
	out.has_bars = false;

	switch (cfg.resize_mode) {
		case ViewportResizeMode::FitWithBars: {
			const double target_aspect = cfg.resolve_aspect_ratio(win_aspect);
			double fit_w = safe_avail_w;
			double fit_h = safe_avail_h;
			if (win_aspect > target_aspect) {
				fit_h = safe_avail_h;
				fit_w = fit_h * target_aspect;
			} else {
				fit_w = safe_avail_w;
				fit_h = fit_w / target_aspect;
			}
			out.display_size_x = static_cast<float>(fit_w);
			out.display_size_y = static_cast<float>(fit_h);
			out.display_pos_offset_x = static_cast<float>((safe_avail_w - fit_w) * 0.5);
			out.display_pos_offset_y = static_cast<float>((safe_avail_h - fit_h) * 0.5);
			out.has_bars = (std::abs(fit_w - safe_avail_w) > 0.5) || (std::abs(fit_h - safe_avail_h) > 0.5);
			const auto [rw, rh] = clamp_render_dimensions_preserving_aspect(
				fit_w * scale_x * static_cast<double>(active_scale),
				fit_h * scale_y * static_cast<double>(active_scale)
			);
			out.render_w = rw;
			out.render_h = rh;
			break;
		}
		case ViewportResizeMode::FillAndCrop: {
			const auto [rw, rh] = clamp_render_dimensions_preserving_aspect(
				safe_avail_w * scale_x * static_cast<double>(active_scale),
				safe_avail_h * scale_y * static_cast<double>(active_scale)
			);
			out.render_w = rw;
			out.render_h = rh;
			const double target_aspect = cfg.resolve_aspect_ratio(win_aspect);
			if (!is_allsky && win_aspect > target_aspect) {
				const double tan_eff = tan_base * (target_aspect / win_aspect);
				out.effective_fov_rad = std::clamp(2.0 * std::atan(tan_eff), 5.0 * (std::numbers::pi / 180.0), 175.0 * (std::numbers::pi / 180.0));
			}
			break;
		}
		case ViewportResizeMode::FixedResolution: {
			const uint32_t fw = std::clamp(cfg.fixed_width, 64U, 3840U);
			const uint32_t fh = std::clamp(cfg.fixed_height, 64U, 2160U);
			const double fixed_aspect = static_cast<double>(fw) / static_cast<double>(fh);
			if (cfg.fixed_scale_to_fit) {
				double fit_w = safe_avail_w;
				double fit_h = safe_avail_h;
				if (win_aspect > fixed_aspect) {
					fit_h = safe_avail_h;
					fit_w = fit_h * fixed_aspect;
				} else {
					fit_w = safe_avail_w;
					fit_h = fit_w / fixed_aspect;
				}
				out.display_size_x = static_cast<float>(fit_w);
				out.display_size_y = static_cast<float>(fit_h);
				out.display_pos_offset_x = static_cast<float>((safe_avail_w - fit_w) * 0.5);
				out.display_pos_offset_y = static_cast<float>((safe_avail_h - fit_h) * 0.5);
				out.has_bars = (std::abs(fit_w - safe_avail_w) > 0.5) || (std::abs(fit_h - safe_avail_h) > 0.5);
				out.render_w = fw;
				out.render_h = fh;
			} else {
				const double win_px_w = safe_avail_w * scale_x;
				const double win_px_h = safe_avail_h * scale_y;
				const uint32_t vis_w = std::clamp(static_cast<uint32_t>(std::llround(std::min(static_cast<double>(fw), win_px_w))), 16U, fw);
				const uint32_t vis_h = std::clamp(static_cast<uint32_t>(std::llround(std::min(static_cast<double>(fh), win_px_h))), 16U, fh);
				out.render_w = vis_w;
				out.render_h = vis_h;
				const double disp_w = std::min(safe_avail_w, static_cast<double>(vis_w) / scale_x);
				const double disp_h = std::min(safe_avail_h, static_cast<double>(vis_h) / scale_y);
				out.display_size_x = static_cast<float>(disp_w);
				out.display_size_y = static_cast<float>(disp_h);
				out.display_pos_offset_x = static_cast<float>(std::max((safe_avail_w - disp_w) * 0.5, 0.0));
				out.display_pos_offset_y = static_cast<float>(std::max((safe_avail_h - disp_h) * 0.5, 0.0));
				out.has_bars = (disp_w < safe_avail_w - 0.5) || (disp_h < safe_avail_h - 0.5);
				if (!is_allsky && vis_h < fh) {
					const double tan_eff = tan_base * (static_cast<double>(vis_h) / static_cast<double>(fh));
					out.effective_fov_rad = std::clamp(2.0 * std::atan(tan_eff), 5.0 * (std::numbers::pi / 180.0), 175.0 * (std::numbers::pi / 180.0));
				}
			}
			break;
		}
		case ViewportResizeMode::LegacyStretch: {
			out.render_w = std::clamp(static_cast<uint32_t>(safe_avail_w * scale_x * static_cast<double>(active_scale)), 64U, 3840U);
			out.render_h = std::clamp(static_cast<uint32_t>(safe_avail_h * scale_y * static_cast<double>(active_scale)), 64U, 2160U);
			out.allsky_preserve_aspect = false;
			break;
		}
		case ViewportResizeMode::AdaptiveAspectPreserving:
		default: {
			const auto [rw, rh] = clamp_render_dimensions_preserving_aspect(
				safe_avail_w * scale_x * static_cast<double>(active_scale),
				safe_avail_h * scale_y * static_cast<double>(active_scale)
			);
			out.render_w = rw;
			out.render_h = rh;
			if (!is_allsky) {
				const double ref_aspect = cfg.resolve_aspect_ratio(win_aspect);
				double tan_eff = tan_base;
				switch (cfg.fov_scaling_mode) {
					case ViewportFovScalingMode::HorPlus:
						tan_eff = tan_base;
						break;
					case ViewportFovScalingMode::VertPlus:
						tan_eff = tan_base * (ref_aspect / win_aspect);
						break;
					case ViewportFovScalingMode::Diagonal:
						tan_eff = tan_base * std::sqrt((1.0 + ref_aspect * ref_aspect) / (1.0 + win_aspect * win_aspect));
						break;
					case ViewportFovScalingMode::AutoSmart:
					default:
						if (win_aspect < ref_aspect) {
							tan_eff = tan_base * std::sqrt((1.0 + ref_aspect * ref_aspect) / (1.0 + win_aspect * win_aspect));
						} else {
							tan_eff = tan_base;
						}
						break;
				}
				out.effective_fov_rad = std::clamp(2.0 * std::atan(tan_eff), 5.0 * (std::numbers::pi / 180.0), 175.0 * (std::numbers::pi / 180.0));
			}
			break;
		}
	}

	return out;
}

inline void compute_stale_aspect_uvs(
	uint32_t frame_w,
	uint32_t frame_h,
	float display_w,
	float display_h,
	bool preserve_aspect,
	float& u0,
	float& v0,
	float& u1,
	float& v1
) noexcept {
	u0 = 0.0f;
	v0 = 0.0f;
	u1 = 1.0f;
	v1 = 1.0f;
	if (!preserve_aspect || frame_w == 0U || frame_h == 0U || display_w <= 1.0f || display_h <= 1.0f) {
		return;
	}
	const double tex_aspect = static_cast<double>(frame_w) / static_cast<double>(frame_h);
	const double dst_aspect = static_cast<double>(display_w) / static_cast<double>(display_h);
	if (std::abs(tex_aspect - dst_aspect) <= 0.01 * std::max(tex_aspect, dst_aspect)) {
		return;
	}
	if (tex_aspect > dst_aspect) {
		const float half_span = static_cast<float>(0.5 * (dst_aspect / tex_aspect));
		u0 = 0.5f - half_span;
		u1 = 0.5f + half_span;
	} else {
		const float half_span = static_cast<float>(0.5 * (tex_aspect / dst_aspect));
		v0 = 0.5f - half_span;
		v1 = 0.5f + half_span;
	}
}

}
