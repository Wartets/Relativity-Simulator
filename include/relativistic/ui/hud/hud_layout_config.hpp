#pragma once

#include <imgui.h>
#include "relativistic/ui/input/input_actions.hpp"
#include "relativistic/observer/coordinate_systems.hpp"
#include <array>
#include <cstdint>
#include <algorithm>

namespace Relativistic::UI {

enum class HudAnchor : uint32_t {
	TopLeft = 0,
	TopRight = 1,
	BottomLeft = 2,
	BottomRight = 3,
	TopCenter = 4,
	BottomCenter = 5
};

enum class HudDisplayMode : uint32_t {
	Compact = 0,
	Standard = 1,
	Extended = 2
};

enum class HudElementId : uint32_t {
	FrameTimeReadout = 0,
	CameraDistanceReadout,
	CameraAnglesReadout,
	CameraOrientationReadout,
	MetricSummaryReadout,
	RayStatisticsReadout,
	NavigationControlsPanel,
	ViewportToolbar,
	LoadingIndicator,
	SimulationClockReadout,
	WarpFactorReadout,
	PerformancePresetReadout,
	TelemetryQuickReadout,
	SpectrographQuickReadout,
	DiagnosticsQuickReadout,
	ProfilerFrameTimeReadout,
	ProfilerBottleneckReadout,
	ProfilerStageBreakdownReadout,
	ProfilerRayClassificationReadout,
	ProfilerIterationRangeReadout,
	ProfilerGpuCpuSplitReadout,
	BodyCountReadout,
	GpuComputeStatusReadout,
	IntegratorStatsReadout,
	ConstantsQuickReadout,
	RayProbeReadout,
	RayProbeEmissionReadout,
	PolarizationQuickReadout,
	InterferometryQuickReadout,
	RayProbeGeometryReadout,
	DarkMatterQuickReadout,
	CameraPositionReadout,
	CursorReadout,
	ArrowKeysModeReadout,
	Count
};

[[nodiscard]] constexpr const char* hud_element_name(HudElementId id) noexcept {
	switch (id) {
		case HudElementId::FrameTimeReadout: return "Frame Time / FPS";
		case HudElementId::CameraDistanceReadout: return "Camera Distance";
		case HudElementId::CameraAnglesReadout: return "Camera Angles";
		case HudElementId::CameraOrientationReadout: return "Camera Orientation";
		case HudElementId::MetricSummaryReadout: return "Metric Summary";
		case HudElementId::RayStatisticsReadout: return "Ray Statistics";
		case HudElementId::NavigationControlsPanel: return "Navigation Controls Panel";
		case HudElementId::ViewportToolbar: return "Viewport Toolbar";
		case HudElementId::LoadingIndicator: return "Loading Indicator";
		case HudElementId::SimulationClockReadout: return "Simulation Clock";
		case HudElementId::WarpFactorReadout: return "Warp Factor";
		case HudElementId::PerformancePresetReadout: return "Performance Preset";
		case HudElementId::TelemetryQuickReadout: return "Telemetry Quick Readout";
		case HudElementId::SpectrographQuickReadout: return "Spectrograph Quick Readout";
		case HudElementId::DiagnosticsQuickReadout: return "Diagnostics Quick Readout";
		case HudElementId::ProfilerFrameTimeReadout: return "Profiler: Frame Time Detail";
		case HudElementId::ProfilerBottleneckReadout: return "Profiler: Bottleneck Summary";
		case HudElementId::ProfilerStageBreakdownReadout: return "Profiler: Stage Breakdown";
		case HudElementId::ProfilerRayClassificationReadout: return "Profiler: Ray Classification";
		case HudElementId::ProfilerIterationRangeReadout: return "Profiler: Iteration Range";
		case HudElementId::ProfilerGpuCpuSplitReadout: return "Profiler: GPU/CPU Split";
		case HudElementId::BodyCountReadout: return "N-Body Count (Linked)";
		case HudElementId::GpuComputeStatusReadout: return "GPU Compute Status (Linked)";
		case HudElementId::IntegratorStatsReadout: return "Integrator Statistics (Linked)";
		case HudElementId::ConstantsQuickReadout: return "Physical Constants Summary (Linked)";
		case HudElementId::RayProbeReadout: return "Ray Probe: Termination & Spectral Shift (Linked)";
		case HudElementId::RayProbeEmissionReadout: return "Ray Probe: Emission Coordinates (Linked)";
		case HudElementId::PolarizationQuickReadout: return "Polarization Summary (Linked)";
		case HudElementId::InterferometryQuickReadout: return "Interferometry Summary (Linked)";
		case HudElementId::RayProbeGeometryReadout: return "Ray Probe: Deflection & Disk Image Order (Linked)";
		case HudElementId::DarkMatterQuickReadout: return "Dark Matter Field Summary (Linked)";
		case HudElementId::CameraPositionReadout: return "Camera Position (Selectable Coordinates)";
		case HudElementId::CursorReadout: return "Mouse Cursor: Pixel & Ray Coordinates";
		case HudElementId::ArrowKeysModeReadout: return "Arrow Keys Mode (Move vs Look)";
		default: return "Unknown Element";
	}
}

enum class HudColorRuleComparison : uint32_t {
	GreaterThan = 0,
	LessThan = 1
};

struct HudColorRule {
	bool enabled{false};
	double threshold{0.0};
	HudColorRuleComparison comparison{HudColorRuleComparison::LessThan};
	std::array<float, 4> color{1.0f, 0.3f, 0.3f, 1.0f};
};

struct HudElementStyle {
	bool enabled{true};
	HudAnchor anchor{HudAnchor::TopLeft};
	float offset_x{16.0f};
	float offset_y{48.0f};
	float scale{1.0f};
	std::array<float, 4> text_color{0.9f, 0.9f, 0.9f, 1.0f};
	bool show_background{false};
	float background_opacity{0.55f};
	HudDisplayMode display_mode{HudDisplayMode::Standard};
	bool show_label{true};
	bool horizontal_layout{false};
	float nudge_x{0.0f};
	float nudge_y{0.0f};
	int draw_priority{0};
	int decimal_precision{2};
	float refresh_interval_seconds{0.0f};
	HudColorRule warning_rule{};
	HudColorRule critical_rule{};
};

struct ToolbarButtonVisibility {
	bool play_pause{true};
	bool step{false};
	bool reset_view{true};
	bool look_at_target_combo{true};
	bool jump_to_target{false};
	bool camera_mode_combo{true};
	bool hud_master_toggle{false};
	bool screenshot{true};
	bool fullscreen_toggle{false};
	bool gpu_compute_toggle{false};
	bool space_skip_toggle{false};
	bool lod_toggle{false};
	bool exposure_controls{false};
	bool warp_controls{false};
	bool tonemapper_cycle{false};
	bool projection_cycle{false};
	bool skybox_cycle{false};
	bool metric_cycle{false};
	bool integrator_cycle{false};
	bool performance_preset_combo{false};
	bool quicksave_quickload{false};
	bool step_controller_cycle{false};
	bool render_distance_toggle{false};
	bool pole_precision_nudge{false};
	bool coordinate_cycle{false};
	bool arrow_keys_mode_toggle{true};
};

struct HudCoordinateDisplay {
	Observer::CoordinateSystem primary{Observer::CoordinateSystem::Spherical};
	Observer::CoordinateSystem secondary{Observer::CoordinateSystem::Cartesian};
	bool secondary_enabled{false};
	bool show_axis_labels{true};
};

struct HudLayoutConfig {
	bool master_enabled{true};
	bool auto_arrange_enabled{false};
	float auto_arrange_spacing{6.0f};
	float toolbar_padding_scale{1.0f};
	std::array<HudElementStyle, static_cast<size_t>(HudElementId::Count)> elements{};
	ToolbarButtonVisibility toolbar_buttons{};
	HudCoordinateDisplay coordinates{};
	bool show_gamepad_in_summary{false};
	std::array<bool, static_cast<size_t>(InputAction::Count)> keybind_summary_visible{};
	std::array<bool, static_cast<size_t>(InputAction::Count)> gamepad_summary_visible{};

	HudLayoutConfig() noexcept {
		for (size_t i = 0; i < static_cast<size_t>(InputAction::Count); ++i) {
			const bool is_nav = (input_action_category(static_cast<InputAction>(i)) == InputActionCategory::Movement)
				|| (static_cast<InputAction>(i) == InputAction::ZoomModifier)
				|| (static_cast<InputAction>(i) == InputAction::ResetRoll)
				|| (static_cast<InputAction>(i) == InputAction::TogglePausePlay)
				|| (static_cast<InputAction>(i) == InputAction::SingleStepTick)
				|| (static_cast<InputAction>(i) == InputAction::CycleProjectionMode)
				|| (static_cast<InputAction>(i) == InputAction::FovIncrease)
				|| (static_cast<InputAction>(i) == InputAction::FovDecrease);
			keybind_summary_visible[i] = is_nav;
			gamepad_summary_visible[i] = is_nav;
		}
		element(HudElementId::FrameTimeReadout).offset_x = 16.0f;
		element(HudElementId::FrameTimeReadout).offset_y = 48.0f;
		element(HudElementId::FrameTimeReadout).text_color = {0.2f, 1.0f, 0.4f, 1.0f};

		element(HudElementId::CameraDistanceReadout).offset_x = 16.0f;
		element(HudElementId::CameraDistanceReadout).offset_y = 70.0f;

		element(HudElementId::CameraAnglesReadout).offset_x = 16.0f;
		element(HudElementId::CameraAnglesReadout).offset_y = 92.0f;

		element(HudElementId::CameraOrientationReadout).offset_x = 16.0f;
		element(HudElementId::CameraOrientationReadout).offset_y = 114.0f;

		element(HudElementId::MetricSummaryReadout).offset_x = 16.0f;
		element(HudElementId::MetricSummaryReadout).offset_y = 136.0f;

		element(HudElementId::RayStatisticsReadout).offset_x = 16.0f;
		element(HudElementId::RayStatisticsReadout).offset_y = 158.0f;
		element(HudElementId::RayStatisticsReadout).text_color = {0.7f, 0.7f, 1.0f, 0.9f};

		auto& nav_panel = element(HudElementId::NavigationControlsPanel);
		nav_panel.anchor = HudAnchor::TopRight;
		nav_panel.offset_x = 16.0f;
		nav_panel.offset_y = 16.0f;

		element(HudElementId::ViewportToolbar).offset_x = 16.0f;
		element(HudElementId::ViewportToolbar).offset_y = 16.0f;

		auto& loading = element(HudElementId::LoadingIndicator);
		loading.anchor = HudAnchor::BottomRight;
		loading.offset_x = 16.0f;
		loading.offset_y = 16.0f;

		auto& sim_clock = element(HudElementId::SimulationClockReadout);
		sim_clock.enabled = false;
		sim_clock.anchor = HudAnchor::BottomLeft;
		sim_clock.offset_x = 16.0f;
		sim_clock.offset_y = 16.0f;

		auto& warp = element(HudElementId::WarpFactorReadout);
		warp.enabled = false;
		warp.anchor = HudAnchor::BottomLeft;
		warp.offset_x = 16.0f;
		warp.offset_y = 38.0f;

		auto& preset = element(HudElementId::PerformancePresetReadout);
		preset.enabled = false;
		preset.anchor = HudAnchor::BottomLeft;
		preset.offset_x = 16.0f;
		preset.offset_y = 60.0f;

		auto& telemetry_ro = element(HudElementId::TelemetryQuickReadout);
		telemetry_ro.enabled = false;
		telemetry_ro.anchor = HudAnchor::BottomLeft;
		telemetry_ro.offset_x = 16.0f;
		telemetry_ro.offset_y = 82.0f;

		auto& spectro_ro = element(HudElementId::SpectrographQuickReadout);
		spectro_ro.enabled = false;
		spectro_ro.anchor = HudAnchor::BottomLeft;
		spectro_ro.offset_x = 16.0f;
		spectro_ro.offset_y = 104.0f;

		auto& diag_ro = element(HudElementId::DiagnosticsQuickReadout);
		diag_ro.enabled = false;
		diag_ro.anchor = HudAnchor::BottomLeft;
		diag_ro.offset_x = 16.0f;
		diag_ro.offset_y = 126.0f;

		auto& prof_ft_ro = element(HudElementId::ProfilerFrameTimeReadout);
		prof_ft_ro.enabled = false;
		prof_ft_ro.anchor = HudAnchor::BottomLeft;
		prof_ft_ro.offset_x = 16.0f;
		prof_ft_ro.offset_y = 148.0f;
		prof_ft_ro.text_color = {0.55f, 0.85f, 1.0f, 1.0f};

		auto& prof_bn_ro = element(HudElementId::ProfilerBottleneckReadout);
		prof_bn_ro.enabled = false;
		prof_bn_ro.anchor = HudAnchor::BottomLeft;
		prof_bn_ro.offset_x = 16.0f;
		prof_bn_ro.offset_y = 170.0f;
		prof_bn_ro.text_color = {1.0f, 0.75f, 0.4f, 1.0f};

		auto& prof_sb_ro = element(HudElementId::ProfilerStageBreakdownReadout);
		prof_sb_ro.enabled = false;
		prof_sb_ro.anchor = HudAnchor::BottomLeft;
		prof_sb_ro.offset_x = 16.0f;
		prof_sb_ro.offset_y = 192.0f;

		auto& prof_rc_ro = element(HudElementId::ProfilerRayClassificationReadout);
		prof_rc_ro.enabled = false;
		prof_rc_ro.anchor = HudAnchor::BottomLeft;
		prof_rc_ro.offset_x = 16.0f;
		prof_rc_ro.offset_y = 214.0f;

		auto& prof_ir_ro = element(HudElementId::ProfilerIterationRangeReadout);
		prof_ir_ro.enabled = false;
		prof_ir_ro.anchor = HudAnchor::BottomLeft;
		prof_ir_ro.offset_x = 16.0f;
		prof_ir_ro.offset_y = 236.0f;

		auto& prof_gpu_split_ro = element(HudElementId::ProfilerGpuCpuSplitReadout);
		prof_gpu_split_ro.enabled = false;
		prof_gpu_split_ro.anchor = HudAnchor::BottomLeft;
		prof_gpu_split_ro.offset_x = 16.0f;
		prof_gpu_split_ro.offset_y = 258.0f;
		prof_gpu_split_ro.text_color = {0.6f, 0.9f, 1.0f, 1.0f};

		auto& body_count_ro = element(HudElementId::BodyCountReadout);
		body_count_ro.enabled = false;
		body_count_ro.anchor = HudAnchor::BottomLeft;
		body_count_ro.offset_x = 16.0f;
		body_count_ro.offset_y = 280.0f;

		auto& gpu_status_ro = element(HudElementId::GpuComputeStatusReadout);
		gpu_status_ro.enabled = false;
		gpu_status_ro.anchor = HudAnchor::BottomLeft;
		gpu_status_ro.offset_x = 16.0f;
		gpu_status_ro.offset_y = 302.0f;

		auto& integrator_stats_ro = element(HudElementId::IntegratorStatsReadout);
		integrator_stats_ro.enabled = false;
		integrator_stats_ro.anchor = HudAnchor::BottomLeft;
		integrator_stats_ro.offset_x = 16.0f;
		integrator_stats_ro.offset_y = 324.0f;

		auto& constants_ro = element(HudElementId::ConstantsQuickReadout);
		constants_ro.enabled = false;
		constants_ro.anchor = HudAnchor::BottomLeft;
		constants_ro.offset_x = 16.0f;
		constants_ro.offset_y = 346.0f;
		constants_ro.text_color = {0.8f, 0.75f, 1.0f, 1.0f};

		auto& probe_ro = element(HudElementId::RayProbeReadout);
		probe_ro.enabled = false;
		probe_ro.anchor = HudAnchor::BottomLeft;
		probe_ro.offset_x = 16.0f;
		probe_ro.offset_y = 368.0f;
		probe_ro.text_color = {1.0f, 0.85f, 0.45f, 1.0f};

		auto& probe_emission_ro = element(HudElementId::RayProbeEmissionReadout);
		probe_emission_ro.enabled = false;
		probe_emission_ro.anchor = HudAnchor::BottomLeft;
		probe_emission_ro.offset_x = 16.0f;
		probe_emission_ro.offset_y = 390.0f;
		probe_emission_ro.text_color = {1.0f, 0.85f, 0.45f, 1.0f};

		auto& polarization_ro = element(HudElementId::PolarizationQuickReadout);
		polarization_ro.enabled = false;
		polarization_ro.anchor = HudAnchor::BottomLeft;
		polarization_ro.offset_x = 16.0f;
		polarization_ro.offset_y = 412.0f;
		polarization_ro.text_color = {0.65f, 0.9f, 1.0f, 1.0f};

		auto& interferometry_ro = element(HudElementId::InterferometryQuickReadout);
		interferometry_ro.enabled = false;
		interferometry_ro.anchor = HudAnchor::BottomLeft;
		interferometry_ro.offset_x = 16.0f;
		interferometry_ro.offset_y = 434.0f;
		interferometry_ro.text_color = {0.6f, 1.0f, 0.75f, 1.0f};

		auto& probe_geometry_ro = element(HudElementId::RayProbeGeometryReadout);
		probe_geometry_ro.enabled = false;
		probe_geometry_ro.anchor = HudAnchor::BottomLeft;
		probe_geometry_ro.offset_x = 16.0f;
		probe_geometry_ro.offset_y = 456.0f;
		probe_geometry_ro.text_color = {1.0f, 0.85f, 0.45f, 1.0f};

		auto& dark_matter_ro = element(HudElementId::DarkMatterQuickReadout);
		dark_matter_ro.enabled = false;
		dark_matter_ro.anchor = HudAnchor::BottomLeft;
		dark_matter_ro.offset_x = 16.0f;
		dark_matter_ro.offset_y = 478.0f;
		dark_matter_ro.text_color = {0.75f, 0.6f, 1.0f, 1.0f};

		auto& camera_position_ro = element(HudElementId::CameraPositionReadout);
		camera_position_ro.enabled = true;
		camera_position_ro.anchor = HudAnchor::TopLeft;
		camera_position_ro.offset_x = 16.0f;
		camera_position_ro.offset_y = 180.0f;
		camera_position_ro.text_color = {0.7f, 1.0f, 0.8f, 1.0f};

		auto& cursor_ro = element(HudElementId::CursorReadout);
		cursor_ro.enabled = false;
		cursor_ro.anchor = HudAnchor::BottomLeft;
		cursor_ro.offset_x = 16.0f;
		cursor_ro.offset_y = 544.0f;
		cursor_ro.text_color = {1.0f, 0.95f, 0.6f, 1.0f};

		auto& arrow_ro = element(HudElementId::ArrowKeysModeReadout);
		arrow_ro.enabled = false;
		arrow_ro.anchor = HudAnchor::BottomLeft;
		arrow_ro.offset_x = 16.0f;
		arrow_ro.offset_y = 566.0f;
		arrow_ro.text_color = {1.0f, 0.85f, 0.25f, 1.0f};
		arrow_ro.draw_priority = -10;
	}

	[[nodiscard]] HudElementStyle& element(HudElementId id) noexcept {
		return elements[static_cast<size_t>(id)];
	}

	[[nodiscard]] const HudElementStyle& element(HudElementId id) const noexcept {
		return elements[static_cast<size_t>(id)];
	}
};

[[nodiscard]] inline ImVec2 hud_anchor_resolve(HudAnchor anchor, const ImVec2& avail, const ImVec2& element_size, float offset_x, float offset_y) noexcept {
	float x = 0.0f;
	float y = 0.0f;
	switch (anchor) {
		case HudAnchor::TopLeft:
			x = offset_x;
			y = offset_y;
			break;
		case HudAnchor::TopRight:
			x = avail.x - element_size.x - offset_x;
			y = offset_y;
			break;
		case HudAnchor::BottomLeft:
			x = offset_x;
			y = avail.y - element_size.y - offset_y;
			break;
		case HudAnchor::BottomRight:
			x = avail.x - element_size.x - offset_x;
			y = avail.y - element_size.y - offset_y;
			break;
		case HudAnchor::TopCenter:
			x = (avail.x - element_size.x) * 0.5f + offset_x;
			y = offset_y;
			break;
		case HudAnchor::BottomCenter:
			x = (avail.x - element_size.x) * 0.5f + offset_x;
			y = avail.y - element_size.y - offset_y;
			break;
	}
	return ImVec2(std::max(x, 0.0f), std::max(y, 0.0f));
}

[[nodiscard]] inline ImU32 hud_resolve_dynamic_color(const HudElementStyle& style, double value, ImU32 base_color) noexcept {
	auto rule_matches = [](const HudColorRule& rule, double v) noexcept -> bool {
		if (!rule.enabled) return false;
		return (rule.comparison == HudColorRuleComparison::GreaterThan) ? (v > rule.threshold) : (v < rule.threshold);
	};
	if (rule_matches(style.critical_rule, value)) {
		return ImGui::ColorConvertFloat4ToU32(ImVec4(style.critical_rule.color[0], style.critical_rule.color[1], style.critical_rule.color[2], style.critical_rule.color[3]));
	}
	if (rule_matches(style.warning_rule, value)) {
		return ImGui::ColorConvertFloat4ToU32(ImVec4(style.warning_rule.color[0], style.warning_rule.color[1], style.warning_rule.color[2], style.warning_rule.color[3]));
	}
	return base_color;
}

class HudAutoArranger {
private:
	std::array<float, 6> cursor_forward_{};
	std::array<float, 6> cursor_backward_{};

public:
	HudAutoArranger() noexcept {
		cursor_forward_.fill(0.0f);
		cursor_backward_.fill(0.0f);
	}

	void reserve(HudAnchor anchor, const ImVec2& element_size, float spacing) noexcept {
		const size_t idx = static_cast<size_t>(anchor);
		const bool grows_downward = (anchor == HudAnchor::TopLeft || anchor == HudAnchor::TopRight || anchor == HudAnchor::TopCenter);
		float& cursor = grows_downward ? cursor_forward_[idx] : cursor_backward_[idx];
		cursor += element_size.y + spacing;
	}

	[[nodiscard]] ImVec2 place(HudAnchor anchor, const ImVec2& avail, const ImVec2& element_size, float spacing) noexcept {
		const size_t idx = static_cast<size_t>(anchor);
		const bool grows_downward = (anchor == HudAnchor::TopLeft || anchor == HudAnchor::TopRight || anchor == HudAnchor::TopCenter);
		float& cursor = grows_downward ? cursor_forward_[idx] : cursor_backward_[idx];

		float x = 0.0f;
		float y = 0.0f;
		switch (anchor) {
			case HudAnchor::TopLeft:
				x = 16.0f;
				y = cursor + 16.0f;
				break;
			case HudAnchor::TopRight:
				x = avail.x - element_size.x - 16.0f;
				y = cursor + 16.0f;
				break;
			case HudAnchor::BottomLeft:
				x = 16.0f;
				y = avail.y - element_size.y - 16.0f - cursor;
				break;
			case HudAnchor::BottomRight:
				x = avail.x - element_size.x - 16.0f;
				y = avail.y - element_size.y - 16.0f - cursor;
				break;
			case HudAnchor::TopCenter:
				x = (avail.x - element_size.x) * 0.5f;
				y = cursor + 16.0f;
				break;
			case HudAnchor::BottomCenter:
				x = (avail.x - element_size.x) * 0.5f;
				y = avail.y - element_size.y - 16.0f - cursor;
				break;
		}

		cursor += element_size.y + spacing;
		return ImVec2(x, y);
	}
};

}
