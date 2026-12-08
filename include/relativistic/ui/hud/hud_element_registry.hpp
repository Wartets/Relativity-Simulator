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
		case HudElementCategory::PerformanceAndFrame: return "Performance & Profiler";
		case HudElementCategory::CameraAndCoordinates: return "Camera & Coordinates";
		case HudElementCategory::SpacetimeAndPhysics: return "Spacetime & Physics";
		case HudElementCategory::RayProbeAndAnalysis: return "Ray Probe & Analysis";
		case HudElementCategory::InterfaceAndControls: return "Interface & Controls";
		default: return "Other";
	}
}

struct HudElementMetadata {
	HudElementId id;
	HudElementCategory category;
	const char* description;
	bool supports_dynamic_color;
	bool supports_horizontal_layout;
};

inline constexpr std::array<HudElementMetadata, static_cast<size_t>(HudElementId::Count)> kHudElementMetadata{{
	{HudElementId::FrameTimeReadout, HudElementCategory::PerformanceAndFrame, "Instant and rolling-average frame time and FPS.", true, false},
	{HudElementId::CameraDistanceReadout, HudElementCategory::CameraAndCoordinates, "Radial distance from the coordinate origin.", false, false},
	{HudElementId::CameraAnglesReadout, HudElementCategory::CameraAndCoordinates, "Spherical colatitude (theta) and azimuth (phi).", false, false},
	{HudElementId::CameraOrientationReadout, HudElementCategory::CameraAndCoordinates, "Camera pitch, yaw, and roll angles.", false, false},
	{HudElementId::MetricSummaryReadout, HudElementCategory::SpacetimeAndPhysics, "Active spacetime metric, mass, spin, and charge.", false, false},
	{HudElementId::RayStatisticsReadout, HudElementCategory::PerformanceAndFrame, "Counts of absorbed horizon rays and escaped celestial rays.", false, false},
	{HudElementId::NavigationControlsPanel, HudElementCategory::InterfaceAndControls, "Floating summary of active keyboard and controller bindings.", false, true},
	{HudElementId::ViewportToolbar, HudElementCategory::InterfaceAndControls, "Quick-access toolbar at the top of the primary viewport.", false, false},
	{HudElementId::LoadingIndicator, HudElementCategory::InterfaceAndControls, "Animated indicator shown while geodesics are being computed.", false, false},
	{HudElementId::SimulationClockReadout, HudElementCategory::SpacetimeAndPhysics, "Logical simulation time and scheduler tick index.", false, false},
	{HudElementId::WarpFactorReadout, HudElementCategory::SpacetimeAndPhysics, "Current time-warp multiplier and pause status.", false, false},
	{HudElementId::PerformancePresetReadout, HudElementCategory::PerformanceAndFrame, "Active quality and performance preset profile.", false, false},
	{HudElementId::TelemetryQuickReadout, HudElementCategory::SpacetimeAndPhysics, "Observer lapse (alpha), time dilation, and ZAMO angular velocity.", false, false},
	{HudElementId::SpectrographQuickReadout, HudElementCategory::RayProbeAndAnalysis, "Circular-orbit Doppler shift factor and exposure compensation.", false, false},
	{HudElementId::DiagnosticsQuickReadout, HudElementCategory::SpacetimeAndPhysics, "Active spacetime metric and ODE integrator pair.", false, false},
	{HudElementId::ProfilerFrameTimeReadout, HudElementCategory::PerformanceAndFrame, "Detailed frame, dispatch, texture upload, and HUD stage timings.", true, false},
	{HudElementId::ProfilerBottleneckReadout, HudElementCategory::PerformanceAndFrame, "Dominant pipeline stage and step-saturation diagnostic.", true, false},
	{HudElementId::ProfilerStageBreakdownReadout, HudElementCategory::PerformanceAndFrame, "Per-stage CPU and GPU timing breakdown.", false, false},
	{HudElementId::ProfilerRayClassificationReadout, HudElementCategory::PerformanceAndFrame, "Pixel distribution across horizon, celestial sky, and accretion disk.", false, false},
	{HudElementId::ProfilerIterationRangeReadout, HudElementCategory::PerformanceAndFrame, "Minimum, maximum, and average geodesic integration steps.", false, false},
	{HudElementId::ProfilerGpuCpuSplitReadout, HudElementCategory::PerformanceAndFrame, "Percentage of recent frames rendered on GPU vs CPU.", false, false},
	{HudElementId::BodyCountReadout, HudElementCategory::SpacetimeAndPhysics, "Number of celestial bodies currently in the N-Body system.", false, false},
	{HudElementId::GpuComputeStatusReadout, HudElementCategory::PerformanceAndFrame, "Vulkan GPU compute and distributed cluster status.", false, false},
	{HudElementId::IntegratorStatsReadout, HudElementCategory::SpacetimeAndPhysics, "Active ODE integrator and error tolerances.", false, false},
	{HudElementId::ConstantsQuickReadout, HudElementCategory::SpacetimeAndPhysics, "Active physical constants preset and reference scales.", false, false},
	{HudElementId::RayProbeReadout, HudElementCategory::RayProbeAndAnalysis, "Ray termination, spectral shift g, and impact parameter.", true, false},
	{HudElementId::RayProbeEmissionReadout, HudElementCategory::RayProbeAndAnalysis, "Emission coordinates in the selected coordinate systems.", false, false},
	{HudElementId::PolarizationQuickReadout, HudElementCategory::RayProbeAndAnalysis, "Degree of linear/circular polarization and EVPA.", true, false},
	{HudElementId::InterferometryQuickReadout, HudElementCategory::RayProbeAndAnalysis, "VLBI visibility count, baseline, resolution, and mean SNR.", true, false},
	{HudElementId::RayProbeGeometryReadout, HudElementCategory::RayProbeAndAnalysis, "Deflection angle, disk image order, and closest approach.", false, false},
	{HudElementId::DarkMatterQuickReadout, HudElementCategory::SpacetimeAndPhysics, "Active dark matter halo count, total mass, and lensing mode.", false, false},
	{HudElementId::CameraPositionReadout, HudElementCategory::CameraAndCoordinates, "Camera position in primary and secondary coordinate systems.", false, false},
	{HudElementId::CursorReadout, HudElementCategory::CameraAndCoordinates, "Mouse pixel coordinates, UV, and traced ray emission under cursor.", false, false},
	{HudElementId::ArrowKeysModeReadout, HudElementCategory::InterfaceAndControls, "Current function assigned to the arrow keys.", false, false}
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
