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

[[nodiscard]] constexpr const char* hud_element_storage_key(HudElementId id) noexcept {
	switch (id) {
		case HudElementId::FrameTimeReadout: return "frame_time_readout";
		case HudElementId::CameraDistanceReadout: return "camera_distance_readout";
		case HudElementId::CameraAnglesReadout: return "camera_angles_readout";
		case HudElementId::CameraOrientationReadout: return "camera_orientation_readout";
		case HudElementId::MetricSummaryReadout: return "metric_summary_readout";
		case HudElementId::RayStatisticsReadout: return "ray_statistics_readout";
		case HudElementId::NavigationControlsPanel: return "navigation_controls_panel";
		case HudElementId::ViewportToolbar: return "viewport_toolbar";
		case HudElementId::LoadingIndicator: return "loading_indicator";
		case HudElementId::SimulationClockReadout: return "simulation_clock_readout";
		case HudElementId::WarpFactorReadout: return "warp_factor_readout";
		case HudElementId::PerformancePresetReadout: return "performance_preset_readout";
		case HudElementId::TelemetryQuickReadout: return "telemetry_quick_readout";
		case HudElementId::SpectrographQuickReadout: return "spectrograph_quick_readout";
		case HudElementId::DiagnosticsQuickReadout: return "diagnostics_quick_readout";
		case HudElementId::ProfilerFrameTimeReadout: return "profiler_frame_time_readout";
		case HudElementId::ProfilerBottleneckReadout: return "profiler_bottleneck_readout";
		case HudElementId::ProfilerStageBreakdownReadout: return "profiler_stage_breakdown_readout";
		case HudElementId::ProfilerRayClassificationReadout: return "profiler_ray_classification_readout";
		case HudElementId::ProfilerIterationRangeReadout: return "profiler_iteration_range_readout";
		case HudElementId::ProfilerGpuCpuSplitReadout: return "profiler_gpu_cpu_split_readout";
		case HudElementId::BodyCountReadout: return "body_count_readout";
		case HudElementId::GpuComputeStatusReadout: return "gpu_compute_status_readout";
		case HudElementId::IntegratorStatsReadout: return "integrator_stats_readout";
		case HudElementId::ConstantsQuickReadout: return "constants_quick_readout";
		case HudElementId::RayProbeReadout: return "ray_probe_readout";
		case HudElementId::RayProbeEmissionReadout: return "ray_probe_emission_readout";
		case HudElementId::PolarizationQuickReadout: return "polarization_quick_readout";
		case HudElementId::InterferometryQuickReadout: return "interferometry_quick_readout";
		case HudElementId::RayProbeGeometryReadout: return "ray_probe_geometry_readout";
		case HudElementId::DarkMatterQuickReadout: return "dark_matter_quick_readout";
		case HudElementId::CameraPositionReadout: return "camera_position_readout";
		case HudElementId::CursorReadout: return "cursor_readout";
		case HudElementId::ArrowKeysModeReadout: return "arrow_keys_mode_readout";
		default: return "unknown_element";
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

struct HudLoadingIndicatorConfig {
	bool show_spinner{true};
	bool show_progress_bar{true};
	bool show_percentage{true};
	bool show_elapsed_time{false};
	float spinner_radius{12.0f};
	float bar_height{4.0f};
	std::array<float, 4> accent_color{0.24f, 0.67f, 1.0f, 0.95f};
	std::array<float, 4> bar_background_color{0.12f, 0.14f, 0.22f, 0.85f};
};

struct HudLayoutConfig {
	bool master_enabled{true};
	bool auto_arrange_enabled{true};
	float auto_arrange_spacing{6.0f};
	float toolbar_padding_scale{1.0f};
	std::array<HudElementStyle, static_cast<size_t>(HudElementId::Count)> elements{};
	ToolbarButtonVisibility toolbar_buttons{};
	HudCoordinateDisplay coordinates{};
	HudLoadingIndicatorConfig loading_indicator{};
	bool show_gamepad_in_summary{false};
	std::array<bool, static_cast<size_t>(InputAction::Count)> keybind_summary_visible{};
	std::array<bool, static_cast<size_t>(InputAction::Count)> gamepad_summary_visible{};

	HudLayoutConfig() noexcept {
		for (size_t i = 0; i < static_cast<size_t>(InputAction::Count); ++i) {
			const auto action = static_cast<InputAction>(i);
			const bool is_nav = (input_action_category(action) == InputActionCategory::Movement)
				|| (action == InputAction::ZoomModifier)
				|| (action == InputAction::ResetRoll)
				|| (action == InputAction::TogglePausePlay)
				|| (action == InputAction::SingleStepTick)
				|| (action == InputAction::CycleProjectionMode)
				|| (action == InputAction::FovIncrease)
				|| (action == InputAction::FovDecrease);
			keybind_summary_visible[i] = is_nav;
			gamepad_summary_visible[i] = is_nav;
		}

		struct HudElementDefault {
			HudElementId id;
			bool enabled;
			HudAnchor anchor;
			float offset_y;
			std::array<float, 4> color;
			int priority;
		};
		static constexpr std::array<float, 4> kDefaultText{0.9f, 0.9f, 0.9f, 1.0f};
		static constexpr std::array<float, 4> kProbeGold{1.0f, 0.85f, 0.45f, 1.0f};
		static constexpr HudElementDefault kDefaults[] = {
			{HudElementId::FrameTimeReadout, true, HudAnchor::TopLeft, 56.0f, {0.2f, 1.0f, 0.4f, 1.0f}, 90},
			{HudElementId::CameraDistanceReadout, false, HudAnchor::TopLeft, 78.0f, kDefaultText, 50},
			{HudElementId::CameraAnglesReadout, false, HudAnchor::TopLeft, 100.0f, kDefaultText, 40},
			{HudElementId::CameraOrientationReadout, true, HudAnchor::TopLeft, 122.0f, kDefaultText, 60},
			{HudElementId::MetricSummaryReadout, true, HudAnchor::TopLeft, 144.0f, kDefaultText, 80},
			{HudElementId::RayStatisticsReadout, false, HudAnchor::BottomLeft, 60.0f, {0.7f, 0.7f, 1.0f, 0.9f}, 60},
			{HudElementId::CameraPositionReadout, true, HudAnchor::TopLeft, 166.0f, {0.7f, 1.0f, 0.8f, 1.0f}, 70},
			{HudElementId::NavigationControlsPanel, true, HudAnchor::TopRight, 16.0f, kDefaultText, 50},
			{HudElementId::ViewportToolbar, true, HudAnchor::TopLeft, 16.0f, kDefaultText, 100},
			{HudElementId::LoadingIndicator, true, HudAnchor::BottomRight, 16.0f, {0.78f, 0.88f, 1.0f, 0.95f}, 10},
			{HudElementId::SimulationClockReadout, true, HudAnchor::BottomLeft, 16.0f, kDefaultText, 80},
			{HudElementId::WarpFactorReadout, true, HudAnchor::BottomLeft, 38.0f, kDefaultText, 70},
			{HudElementId::PerformancePresetReadout, false, HudAnchor::BottomLeft, 60.0f, kDefaultText, 0},
			{HudElementId::TelemetryQuickReadout, false, HudAnchor::BottomLeft, 82.0f, kDefaultText, 0},
			{HudElementId::SpectrographQuickReadout, false, HudAnchor::BottomLeft, 104.0f, kDefaultText, 0},
			{HudElementId::DiagnosticsQuickReadout, false, HudAnchor::BottomLeft, 126.0f, kDefaultText, 0},
			{HudElementId::ProfilerFrameTimeReadout, false, HudAnchor::BottomLeft, 148.0f, {0.55f, 0.85f, 1.0f, 1.0f}, 0},
			{HudElementId::ProfilerBottleneckReadout, false, HudAnchor::BottomLeft, 170.0f, {1.0f, 0.75f, 0.4f, 1.0f}, 0},
			{HudElementId::ProfilerStageBreakdownReadout, false, HudAnchor::BottomLeft, 192.0f, kDefaultText, 0},
			{HudElementId::ProfilerRayClassificationReadout, false, HudAnchor::BottomLeft, 214.0f, kDefaultText, 0},
			{HudElementId::ProfilerIterationRangeReadout, false, HudAnchor::BottomLeft, 236.0f, kDefaultText, 0},
			{HudElementId::ProfilerGpuCpuSplitReadout, false, HudAnchor::BottomLeft, 258.0f, {0.6f, 0.9f, 1.0f, 1.0f}, 0},
			{HudElementId::BodyCountReadout, false, HudAnchor::BottomLeft, 280.0f, kDefaultText, 0},
			{HudElementId::GpuComputeStatusReadout, false, HudAnchor::BottomLeft, 302.0f, kDefaultText, 0},
			{HudElementId::IntegratorStatsReadout, false, HudAnchor::BottomLeft, 324.0f, kDefaultText, 0},
			{HudElementId::ConstantsQuickReadout, false, HudAnchor::BottomLeft, 346.0f, {0.8f, 0.75f, 1.0f, 1.0f}, 0},
			{HudElementId::RayProbeReadout, false, HudAnchor::BottomLeft, 368.0f, kProbeGold, 0},
			{HudElementId::RayProbeEmissionReadout, false, HudAnchor::BottomLeft, 390.0f, kProbeGold, 0},
			{HudElementId::PolarizationQuickReadout, false, HudAnchor::BottomLeft, 412.0f, {0.65f, 0.9f, 1.0f, 1.0f}, 0},
			{HudElementId::InterferometryQuickReadout, false, HudAnchor::BottomLeft, 434.0f, {0.6f, 1.0f, 0.75f, 1.0f}, 0},
			{HudElementId::RayProbeGeometryReadout, false, HudAnchor::BottomLeft, 456.0f, kProbeGold, 0},
			{HudElementId::DarkMatterQuickReadout, false, HudAnchor::BottomLeft, 478.0f, {0.75f, 0.6f, 1.0f, 1.0f}, 0},
			{HudElementId::CursorReadout, false, HudAnchor::BottomLeft, 544.0f, {1.0f, 0.95f, 0.6f, 1.0f}, 0},
			{HudElementId::ArrowKeysModeReadout, false, HudAnchor::BottomLeft, 566.0f, {1.0f, 0.85f, 0.25f, 1.0f}, -10}
		};

		for (const auto& def : kDefaults) {
			auto& el = element(def.id);
			el.enabled = def.enabled;
			el.anchor = def.anchor;
			el.offset_x = 16.0f;
			el.offset_y = def.offset_y;
			el.text_color = def.color;
			el.draw_priority = def.priority;
		}
		element(HudElementId::LoadingIndicator).show_background = true;
		element(HudElementId::LoadingIndicator).background_opacity = 0.78f;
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
