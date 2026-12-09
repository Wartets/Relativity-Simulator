#pragma once

#include "relativistic/ui/hud/hud_layout_config.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Relativistic::UI {

enum class HudElementCategory : uint32_t {
	PerformanceAndFrame = 0,
	CameraAndCoordinates,
	SpacetimeAndPhysics,
	RayProbeAndAnalysis,
	InterfaceAndControls,
	Count
};

[[nodiscard]] constexpr const char* hud_element_category_name(HudElementCategory category) noexcept {
	switch (category) {
		case HudElementCategory::PerformanceAndFrame: return "PERFORMANCE & PROFILER";
		case HudElementCategory::CameraAndCoordinates: return "CAMERA & COORDINATES";
		case HudElementCategory::SpacetimeAndPhysics: return "SPACETIME & PHYSICS";
		case HudElementCategory::RayProbeAndAnalysis: return "RAY PROBE & ANALYSIS";
		case HudElementCategory::InterfaceAndControls: return "INTERFACE & CONTROLS";
		default: return "OTHER";
	}
}

struct HudElementMetadata {
	HudElementId id;
	HudElementCategory category;
	const char* description;
	bool supports_dynamic_color;
	bool supports_horizontal_layout;
	bool supports_display_mode;
	bool supports_decimal_precision;
	bool supports_show_label;
	bool supports_text_color;
	bool supports_background;
	bool supports_scale;
	bool supports_draw_priority;
	bool supports_refresh_interval;
};

inline constexpr std::array<HudElementMetadata, static_cast<size_t>(HudElementId::Count)> kHudElementMetadata{{
	{HudElementId::FrameTimeReadout, HudElementCategory::PerformanceAndFrame, "Instant and rolling-average frame time and FPS.", true, false, true, true, true, true, true, true, true, true},
	{HudElementId::CameraDistanceReadout, HudElementCategory::CameraAndCoordinates, "Radial distance from the coordinate origin.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::CameraAnglesReadout, HudElementCategory::CameraAndCoordinates, "Spherical colatitude (theta) and azimuth (phi).", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::CameraOrientationReadout, HudElementCategory::CameraAndCoordinates, "Camera pitch, yaw, and roll angles.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::MetricSummaryReadout, HudElementCategory::SpacetimeAndPhysics, "Active spacetime metric, mass, spin, and charge.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::RayStatisticsReadout, HudElementCategory::PerformanceAndFrame, "Counts of absorbed horizon rays and escaped celestial rays.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::NavigationControlsPanel, HudElementCategory::InterfaceAndControls, "Floating summary of active keyboard and controller bindings.", false, true, true, false, true, true, true, true, true, true},
	{HudElementId::ViewportToolbar, HudElementCategory::InterfaceAndControls, "Quick-access toolbar at the top of the primary viewport.", false, false, false, false, false, false, false, false, false, false},
	{HudElementId::LoadingIndicator, HudElementCategory::InterfaceAndControls, "Animated indicator and progress bar shown while geodesics are being computed.", false, false, true, true, true, true, true, true, false, false},
	{HudElementId::SimulationClockReadout, HudElementCategory::SpacetimeAndPhysics, "Logical simulation time and scheduler tick index.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::WarpFactorReadout, HudElementCategory::SpacetimeAndPhysics, "Current time-warp multiplier and pause status.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::PerformancePresetReadout, HudElementCategory::PerformanceAndFrame, "Active quality and performance preset profile.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::TelemetryQuickReadout, HudElementCategory::SpacetimeAndPhysics, "Observer lapse (alpha), time dilation, and ZAMO angular velocity.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::SpectrographQuickReadout, HudElementCategory::RayProbeAndAnalysis, "Circular-orbit Doppler shift factor and exposure compensation.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::DiagnosticsQuickReadout, HudElementCategory::SpacetimeAndPhysics, "Active spacetime metric and ODE integrator pair.", false, false, true, false, true, true, true, true, true, true},
	{HudElementId::ProfilerFrameTimeReadout, HudElementCategory::PerformanceAndFrame, "Detailed frame, dispatch, texture upload, and HUD stage timings.", true, false, true, true, true, true, true, true, true, true},
	{HudElementId::ProfilerBottleneckReadout, HudElementCategory::PerformanceAndFrame, "Dominant pipeline stage and step-saturation diagnostic.", true, false, true, true, true, true, true, true, true, true},
	{HudElementId::ProfilerStageBreakdownReadout, HudElementCategory::PerformanceAndFrame, "Per-stage CPU and GPU timing breakdown.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::ProfilerRayClassificationReadout, HudElementCategory::PerformanceAndFrame, "Pixel distribution across horizon, celestial sky, and accretion disk.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::ProfilerIterationRangeReadout, HudElementCategory::PerformanceAndFrame, "Minimum, maximum, and average geodesic integration steps.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::ProfilerGpuCpuSplitReadout, HudElementCategory::PerformanceAndFrame, "Percentage of recent frames rendered on GPU vs CPU.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::BodyCountReadout, HudElementCategory::SpacetimeAndPhysics, "Number of celestial bodies currently in the N-Body system.", false, false, true, false, true, true, true, true, true, true},
	{HudElementId::GpuComputeStatusReadout, HudElementCategory::PerformanceAndFrame, "Vulkan GPU compute and distributed cluster status.", false, true, true, true, true, true, true, true, true, true},
	{HudElementId::IntegratorStatsReadout, HudElementCategory::SpacetimeAndPhysics, "Active ODE integrator and error tolerances.", false, false, true, false, true, true, true, true, true, true},
	{HudElementId::ConstantsQuickReadout, HudElementCategory::SpacetimeAndPhysics, "Active physical constants preset and reference scales.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::RayProbeReadout, HudElementCategory::RayProbeAndAnalysis, "Ray termination, spectral shift g, and impact parameter.", true, false, true, true, true, true, true, true, true, true},
	{HudElementId::RayProbeEmissionReadout, HudElementCategory::RayProbeAndAnalysis, "Emission coordinates in the selected coordinate systems.", false, true, true, true, true, true, true, true, true, true},
	{HudElementId::PolarizationQuickReadout, HudElementCategory::RayProbeAndAnalysis, "Degree of linear/circular polarization and EVPA.", true, false, true, true, true, true, true, true, true, true},
	{HudElementId::InterferometryQuickReadout, HudElementCategory::RayProbeAndAnalysis, "VLBI visibility count, baseline, resolution, and mean SNR.", true, false, true, true, true, true, true, true, true, true},
	{HudElementId::RayProbeGeometryReadout, HudElementCategory::RayProbeAndAnalysis, "Deflection angle, disk image order, and closest approach.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::DarkMatterQuickReadout, HudElementCategory::SpacetimeAndPhysics, "Active dark matter halo count, total mass, and lensing mode.", false, false, true, true, true, true, true, true, true, true},
	{HudElementId::CameraPositionReadout, HudElementCategory::CameraAndCoordinates, "Camera position in primary and secondary coordinate systems.", false, true, true, true, true, true, true, true, true, true},
	{HudElementId::CursorReadout, HudElementCategory::CameraAndCoordinates, "Mouse pixel coordinates, UV, and traced ray emission under cursor.", false, true, true, true, true, true, true, true, true, true},
	{HudElementId::ArrowKeysModeReadout, HudElementCategory::InterfaceAndControls, "Current function assigned to the arrow keys.", false, false, true, false, true, true, true, true, true, true}
}};

[[nodiscard]] constexpr const HudElementMetadata& hud_element_metadata(HudElementId id) noexcept {
	const size_t idx = static_cast<size_t>(id);
	return (idx < kHudElementMetadata.size()) ? kHudElementMetadata[idx] : kHudElementMetadata[0];
}

struct HudTextLine {
	std::string text;
	ImU32 color{0};
};

class HudElementCache {
private:
	std::array<std::vector<HudTextLine>, static_cast<size_t>(HudElementId::Count)> cached_lines_{};
	std::array<double, static_cast<size_t>(HudElementId::Count)> last_refresh_time_{};
	std::array<bool, static_cast<size_t>(HudElementId::Count)> has_cached_{};

public:
	[[nodiscard]] bool should_recompute(HudElementId id, const HudElementStyle& style, double now_seconds) const noexcept {
		const size_t idx = static_cast<size_t>(id);
		if (!has_cached_[idx] || style.refresh_interval_seconds <= 0.0f) {
			return true;
		}
		return (now_seconds - last_refresh_time_[idx]) >= static_cast<double>(style.refresh_interval_seconds);
	}

	void store(HudElementId id, std::vector<HudTextLine> lines, double now_seconds) {
		const size_t idx = static_cast<size_t>(id);
		cached_lines_[idx] = std::move(lines);
		last_refresh_time_[idx] = now_seconds;
		has_cached_[idx] = true;
	}

	[[nodiscard]] const std::vector<HudTextLine>& get(HudElementId id) const noexcept {
		return cached_lines_[static_cast<size_t>(id)];
	}
};

}
