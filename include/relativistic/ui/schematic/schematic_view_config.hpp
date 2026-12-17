#pragma once

#include <array>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <vector>
#include <unordered_map>
#include "relativistic/observer/camera_projections.hpp"

namespace Relativistic::UI {

enum class SchematicObjectShape : uint32_t {
	Point = 0,
	SphereFixedRadius = 1,
	SphereByParameter = 2
};

enum class SchematicSphereStyle : uint32_t {
	Opaque = 0,
	Translucent = 1,
	Wireframe = 2,
	RealisticShaded = 3,
	GradientFill = 4
};

enum class SchematicColorCodingMode : uint32_t {
	Uniform = 0,
	ByMass = 1,
	BySpeed = 2,
	BySpinMagnitude = 3,
	ByDistanceFromCenter = 4,
	ByKineticEnergy = 5,
	ByTemperature = 6,
	ByChargeMagnitude = 7,
	ByDensity = 8,
	ByPhysicalIntelligent = 9
};

enum class SchematicSphereParameterSource : uint32_t {
	Mass = 0,
	Speed = 1,
	KineticEnergy = 2,
	SpinMagnitude = 3,
	PhysicalRadius = 4
};

enum class SchematicVectorKind : uint32_t {
	Velocity = 0,
	TotalForce = 1,
	Spin = 2,
	RotationAxis = 3,
	AngularMomentum = 4
};

inline constexpr size_t SCHEMATIC_VECTOR_KIND_COUNT = 5;

enum class SchematicVectorPlacement : uint32_t {
	AtCenter = 0,
	AtSurface = 1
};

enum class SchematicVectorOrientationMode : uint32_t {
	FromPhysicalQuantity = 0,
	FixedWorldAxis = 1
};

enum class SchematicVectorLineStyle : uint32_t {
	Solid = 0,
	Dashed = 1,
	Dotted = 2
};

enum class SchematicVectorHeadStyle : uint32_t {
	FilledTriangle = 0,
	OpenChevron = 1,
	Diamond = 2,
	None = 3
};

enum class SchematicVectorLengthMode : uint32_t {
	ScreenPixels = 0,
	WorldUnits = 1
};

struct SchematicVectorStyle {
	bool enabled{false};
	SchematicVectorPlacement placement{SchematicVectorPlacement::AtCenter};
	SchematicVectorOrientationMode orientation_mode{SchematicVectorOrientationMode::FromPhysicalQuantity};
	std::array<double, 3> fixed_direction{0.0, 0.0, 1.0};
	SchematicVectorLengthMode length_mode{SchematicVectorLengthMode::ScreenPixels};
	double length_scale{1.0};
	double world_length_scale{1.0};
	bool use_log_scaling{false};
	bool fixed_screen_length{false};
	double min_pixel_length{12.0};
	double max_pixel_length{140.0};
	SchematicVectorLineStyle line_style{SchematicVectorLineStyle::Solid};
	SchematicVectorHeadStyle head_style{SchematicVectorHeadStyle::FilledTriangle};
	double head_size_px{7.5};
	double line_thickness_px{2.0};
	double tail_offset_radii{0.0};
	bool bidirectional{false};
	bool show_outline{true};
	std::array<float, 4> outline_color{0.04f, 0.05f, 0.09f, 0.85f};
	bool use_automatic_color{true};
	std::array<float, 4> manual_color{1.0f, 1.0f, 1.0f, 1.0f};
	float opacity{0.92f};
	bool show_value_label{false};
};

struct SchematicGradientStop {
	float position{0.0f};
	std::array<float, 4> color{1.0f, 1.0f, 1.0f, 1.0f};
};

struct SchematicBodyOutlineStyle {
	bool enabled{false};
	std::array<float, 4> color{0.08f, 0.10f, 0.18f, 0.95f};
	float thickness{1.5f};
	bool glow_enabled{false};
	float glow_radius{6.0f};
	std::array<float, 4> glow_color{0.4f, 0.7f, 1.0f, 0.5f};
	float glow_alpha{0.4f};
};

struct SchematicBodyShadingConfig {
	float ambient_strength{0.25f};
	float diffuse_strength{0.75f};
	float specular_strength{0.35f};
	float specular_shininess{18.0f};
	float limb_darkening_power{0.4f};
	std::array<float, 3> light_direction{-0.57735f, -0.57735f, 0.57735f};
	bool use_secondary_color_as_shadow{false};
	float shadow_terminator_softness{0.12f};
};

struct SchematicObjectDisplayConfig {
	SchematicObjectShape shape{SchematicObjectShape::SphereFixedRadius};
	SchematicSphereStyle sphere_style{SchematicSphereStyle::Opaque};
	SchematicColorCodingMode color_mode{SchematicColorCodingMode::Uniform};
	SchematicSphereParameterSource parameter_source{SchematicSphereParameterSource::PhysicalRadius};
	std::array<float, 4> uniform_color{0.62f, 0.75f, 1.0f, 1.0f};
	double radius_scale{1.0};
	double point_pixel_radius{3.5};
	double parameter_pixel_scale{1.0};
	double sphere_min_pixel_radius{2.5};
	double sphere_max_pixel_radius{220.0};
	double translucency_alpha{0.35};
	int wireframe_rings{5};
	int wireframe_segments{20};
	bool show_tag{true};
	bool show_name_in_tag{true};
	bool show_id_in_tag{true};
	bool show_mass_in_tag{false};
	bool show_speed_in_tag{false};
	std::array<float, 4> tag_color{0.88f, 0.91f, 0.98f, 0.92f};
	float tag_scale{1.0f};
	bool show_rings{true};
	std::array<float, 4> ring_color{0.82f, 0.76f, 0.64f, 0.65f};
	bool show_atmosphere{true};
	float atmosphere_opacity{0.55f};
	bool respect_oblateness{true};
	bool respect_orientation{true};

	SchematicBodyShadingConfig shading{};
	SchematicBodyOutlineStyle outline{};
	std::vector<SchematicGradientStop> gradient_stops{
		SchematicGradientStop{0.0f, {1.0f, 1.0f, 1.0f, 1.0f}},
		SchematicGradientStop{1.0f, {0.2f, 0.4f, 0.8f, 1.0f}}
	};
	bool gradient_radial{true};
	float gradient_angle_deg{0.0f};
	float halo_strength{0.0f};
	std::array<float, 4> halo_color{0.4f, 0.7f, 1.0f, 0.4f};
	float halo_radius_factor{1.8f};
};

enum class SchematicBlackHoleHorizonStyle : uint32_t {
	Solid = 0,
	Translucent = 1,
	Wireframe = 2,
	Concentric = 3
};

struct SchematicBlackHoleStyle {
	SchematicBlackHoleHorizonStyle horizon_style{SchematicBlackHoleHorizonStyle::Solid};
	std::array<float, 4> fill_color{0.02f, 0.02f, 0.04f, 0.96f};
	std::array<float, 4> outline_color{0.95f, 0.80f, 0.50f, 1.0f};
	float outline_thickness{2.0f};
	bool show_shadow{true};
	std::array<float, 4> shadow_color{0.06f, 0.08f, 0.14f, 0.42f};
	float shadow_thickness{1.4f};
	bool show_shadow_label{false};
	bool show_inner_horizon{true};
	std::array<float, 4> inner_horizon_color{0.45f, 0.65f, 0.95f, 0.65f};
	bool show_photon_sphere{true};
	std::array<float, 4> photon_sphere_color{1.0f, 0.88f, 0.45f, 0.75f};
	float photon_sphere_thickness{1.3f};
	bool show_ergosphere{true};
	std::array<float, 4> ergosphere_color{0.45f, 0.72f, 1.0f, 0.45f};
	float ergosphere_fill_alpha{0.10f};
	bool show_isco_ring{true};
	std::array<float, 4> isco_color{1.0f, 0.66f, 0.28f, 0.85f};
	float isco_thickness{1.6f};
	bool show_accretion_disk{true};
	int disk_ring_count{14};
	bool disk_use_thermal_colors{true};
	std::array<float, 4> disk_manual_color{1.0f, 0.55f, 0.22f, 0.75f};
	float disk_opacity{0.78f};
	float disk_thickness{1.4f};
	bool show_jet_cones{true};
	std::array<float, 4> jet_color{0.42f, 0.72f, 1.0f, 0.55f};
	bool show_spin_axis{true};
	std::array<float, 4> spin_axis_color{0.47f, 0.78f, 1.0f, 0.90f};
	float spin_axis_length_scale{2.4f};
	bool show_labels{true};
	bool show_horizon_label{true};
	bool show_isco_label{true};
	bool show_disk_labels{false};
	bool show_mass_in_label{true};
	bool show_spin_in_label{false};
	float label_scale{1.0f};
	std::array<float, 4> label_color{0.92f, 0.94f, 0.98f, 0.96f};
	double min_pixel_radius{3.0};
	double max_pixel_radius{420.0};
};

enum class SchematicFieldLineSeedMode : uint32_t {
	AroundCentral = 0,
	AroundAllSources = 1,
	EquatorialPlane = 2
};

enum class SchematicFieldLineForceFilter : uint32_t {
	GravityOnly = 0,
	GravityAndDarkMatter = 1,
	ElectricField = 2,
	TotalForce = 3
};

enum class SchematicFieldLineColorMode : uint32_t {
	Uniform = 0,
	ByFieldStrength = 1
};

struct SchematicFieldLineConfig {
	SchematicFieldLineSeedMode seed_mode{SchematicFieldLineSeedMode::AroundAllSources};
	SchematicFieldLineForceFilter force_filter{SchematicFieldLineForceFilter::TotalForce};
	SchematicFieldLineColorMode color_mode{SchematicFieldLineColorMode::ByFieldStrength};
	std::array<float, 4> uniform_color{0.35f, 0.62f, 0.92f, 1.0f};
	int line_count{28};
	int steps_per_line{48};
	double step_size{0.45};
	double extent_scale{28.0};
	double opacity{0.45};
	float thickness{1.2f};
	bool inward_arrows{true};
	int arrow_interval{16};
	float arrow_size_px{5.0f};
};

enum class OffscreenIndicatorColorSource : uint32_t {
	Fixed = 0,
	ByMass = 1,
	ByDistance = 2,
	BySpeed = 3,
	ByTemperature = 4
};

enum class OffscreenIndicatorShape : uint32_t {
	Triangle = 0,
	Chevron = 1,
	Diamond = 2,
	Dot = 3
};

struct OffscreenIndicatorConfig {
	bool enabled{true};
	OffscreenIndicatorShape shape{OffscreenIndicatorShape::Triangle};
	OffscreenIndicatorColorSource color_source{OffscreenIndicatorColorSource::Fixed};
	std::array<float, 4> fixed_color{1.0f, 0.82f, 0.35f, 0.86f};
	double base_size_px{9.0};
	bool scale_with_distance{false};
	double min_size_px{5.0};
	double max_size_px{22.0};
	bool fade_with_distance{true};
	double fade_reference_distance{80.0};
	bool show_label{true};
	bool show_distance_in_label{false};
	double edge_margin_px{40.0};
};

enum class SchematicDarkMatterShellStyle : uint32_t {
	Wireframe = 0,
	Translucent = 1,
	Concentric = 2
};

struct SchematicDarkMatterStyle {
	bool enabled{true};
	SchematicDarkMatterShellStyle shell_style{SchematicDarkMatterShellStyle::Wireframe};
	bool show_scale_radius{true};
	bool show_truncation_radius{true};
	bool show_density_contours{true};
	bool show_core_marker{true};
	int contour_count{3};
	int wireframe_rings{5};
	int wireframe_segments{20};
	float opacity{0.48f};
	float fill_opacity{0.18f};
	float line_thickness{1.3f};
	bool use_halo_tint{true};
	std::array<float, 4> manual_color{0.55f, 0.40f, 1.0f, 1.0f};
	bool show_labels{true};
	bool show_mass_in_label{true};
	bool show_profile_in_label{true};
};

struct SchematicJetStyle {
	bool enabled{true};
	bool show_cones{true};
	bool show_field_lines{true};
	bool show_acceleration_zone{true};
	bool show_shock_rings{true};
	int cone_segments{24};
	int field_line_count{4};
	int shock_ring_count{4};
	float length_scale{1.0f};
	float opening_angle_deg{22.0f};
	float opacity{0.62f};
	float line_thickness{1.3f};
	bool use_jet_tint{true};
	std::array<float, 4> manual_color{0.35f, 0.65f, 1.0f, 1.0f};
	bool show_labels{true};
};

struct SchematicLightSourceConfig {
	bool enabled{true};
	bool show_primary_light{true};
	bool show_emissive_body_lights{true};
	bool show_light_rays{true};
	bool show_reference_sphere{true};
	bool show_labels{true};
	bool use_light_color{true};
	std::array<float, 4> manual_color{1.0f, 0.92f, 0.55f, 0.95f};
	float marker_size_px{11.0f};
	float ray_opacity{0.35f};
	int ray_count{8};
};

struct SchematicViewConfig {
	Observer::ProjectionMode projection_mode{Observer::ProjectionMode::Pinhole};
	bool human_perspective_mode{false};
	bool show_overlay_in_raytraced_view{false};
	bool lens_body_overlays_in_raytraced_view{true};

	bool show_central_object{true};
	bool show_bodies{true};
	bool show_dark_matter{true};
	bool show_jets{true};
	bool show_light_sources{true};
	bool show_background_grid{true};
	bool show_field_lines{false};
	bool show_trails{true};
	bool show_orbit_predictions{false};
	bool show_vectors{true};
	bool show_tags{true};

	double grid_opacity{0.55};
	int grid_latitude_lines{6};
	int grid_longitude_lines{12};
	int grid_segments{48};
	double grid_radius_scale{40.0};
	float grid_thickness{1.0f};
	std::array<float, 4> grid_major_color{0.24f, 0.36f, 0.49f, 1.0f};
	std::array<float, 4> grid_minor_color{0.13f, 0.20f, 0.28f, 1.0f};

	SchematicFieldLineConfig field_lines{};
	SchematicDarkMatterStyle dark_matter_style{};
	SchematicJetStyle jet_style{};
	SchematicJetStyle subsidiary_jet_style{};
	std::unordered_map<uint32_t, SchematicJetStyle> jet_style_overrides{};
	SchematicLightSourceConfig light_source_style{};

	double trail_duration_seconds{14.0};
	int trail_max_points{260};
	double trail_sample_interval_seconds{0.05};
	double trail_fade_power{1.4};
	double trail_line_thickness{1.6};
	bool trail_use_body_color{true};
	std::array<float, 4> trail_uniform_color{0.45f, 0.78f, 1.0f, 0.85f};

	int orbit_prediction_segments{160};
	double orbit_prediction_opacity{0.45};
	double orbit_prediction_thickness{1.4};
	double orbit_prediction_max_eccentricity{0.98};
	double orbit_prediction_duration{120.0};
	int orbit_prediction_substeps{2};
	bool orbit_prediction_use_nbody{true};
	bool orbit_prediction_use_body_color{false};
	std::array<float, 4> orbit_prediction_color{0.67f, 0.78f, 1.0f, 1.0f};
	bool show_orbit_prediction_uncertainty{false};
	double orbit_prediction_uncertainty_growth{0.02};
	double orbit_prediction_uncertainty_opacity{0.18};

	SchematicObjectDisplayConfig central_object_style{};
	SchematicBlackHoleStyle central_black_hole_style{};
	SchematicBlackHoleStyle subsidiary_black_hole_style{};
	std::unordered_map<uint32_t, SchematicBlackHoleStyle> black_hole_style_overrides{};
	SchematicObjectDisplayConfig body_style{};
	std::unordered_map<uint32_t, SchematicObjectDisplayConfig> body_style_overrides{};
	OffscreenIndicatorConfig offscreen_indicator{};

	[[nodiscard]] const SchematicObjectDisplayConfig& effective_body_style(uint32_t body_id) const noexcept {
		const auto it = body_style_overrides.find(body_id);
		return (it != body_style_overrides.end()) ? it->second : body_style;
	}

	[[nodiscard]] const SchematicBlackHoleStyle& effective_black_hole_style(uint32_t body_id) const noexcept {
		const auto it = black_hole_style_overrides.find(body_id);
		return (it != black_hole_style_overrides.end()) ? it->second : subsidiary_black_hole_style;
	}

	[[nodiscard]] const SchematicJetStyle& effective_jet_style(uint32_t body_id) const noexcept {
		if (body_id == 0U) {
			return jet_style;
		}
		const auto it = jet_style_overrides.find(body_id);
		return (it != jet_style_overrides.end()) ? it->second : subsidiary_jet_style;
	}

	std::array<SchematicVectorStyle, SCHEMATIC_VECTOR_KIND_COUNT> vectors{
		SchematicVectorStyle{},
		SchematicVectorStyle{},
		SchematicVectorStyle{},
		SchematicVectorStyle{},
		SchematicVectorStyle{}
	};

	SchematicViewConfig() noexcept {
		auto& vel = vectors[static_cast<size_t>(SchematicVectorKind::Velocity)];
		vel.manual_color = {0.25f, 0.92f, 0.48f, 1.0f};
		vel.length_scale = 16.0;
		vel.use_log_scaling = true;
		vel.min_pixel_length = 16.0;
		vel.max_pixel_length = 110.0;
		vel.line_style = SchematicVectorLineStyle::Solid;
		vel.head_style = SchematicVectorHeadStyle::FilledTriangle;

		auto& frc = vectors[static_cast<size_t>(SchematicVectorKind::TotalForce)];
		frc.manual_color = {1.0f, 0.52f, 0.20f, 1.0f};
		frc.length_scale = 10.0;
		frc.use_log_scaling = true;
		frc.min_pixel_length = 14.0;
		frc.max_pixel_length = 100.0;
		frc.line_style = SchematicVectorLineStyle::Dashed;
		frc.head_style = SchematicVectorHeadStyle::OpenChevron;

		auto& spn = vectors[static_cast<size_t>(SchematicVectorKind::Spin)];
		spn.manual_color = {0.45f, 0.78f, 1.0f, 1.0f};
		spn.placement = SchematicVectorPlacement::AtCenter;
		spn.length_scale = 20.0;
		spn.use_log_scaling = true;
		spn.min_pixel_length = 16.0;
		spn.max_pixel_length = 90.0;
		spn.bidirectional = true;
		spn.head_style = SchematicVectorHeadStyle::Diamond;

		auto& rot = vectors[static_cast<size_t>(SchematicVectorKind::RotationAxis)];
		rot.manual_color = {1.0f, 0.85f, 0.30f, 1.0f};
		rot.placement = SchematicVectorPlacement::AtSurface;
		rot.fixed_screen_length = true;
		rot.min_pixel_length = 34.0;
		rot.max_pixel_length = 34.0;
		rot.bidirectional = true;
		rot.line_style = SchematicVectorLineStyle::Dotted;
		rot.head_style = SchematicVectorHeadStyle::OpenChevron;

		auto& ang = vectors[static_cast<size_t>(SchematicVectorKind::AngularMomentum)];
		ang.manual_color = {0.80f, 0.45f, 1.0f, 1.0f};
		ang.placement = SchematicVectorPlacement::AtCenter;
		ang.length_scale = 12.0;
		ang.use_log_scaling = true;
		ang.min_pixel_length = 14.0;
		ang.max_pixel_length = 100.0;
		ang.head_style = SchematicVectorHeadStyle::FilledTriangle;

		body_style.uniform_color = {0.62f, 0.75f, 1.0f, 1.0f};
		central_object_style.uniform_color = {0.92f, 0.92f, 0.96f, 1.0f};
		central_object_style.color_mode = SchematicColorCodingMode::Uniform;
	}

	[[nodiscard]] SchematicVectorStyle& vector_style(SchematicVectorKind kind) noexcept {
		return vectors[static_cast<size_t>(kind)];
	}

	[[nodiscard]] const SchematicVectorStyle& vector_style(SchematicVectorKind kind) const noexcept {
		return vectors[static_cast<size_t>(kind)];
	}
};

[[nodiscard]] inline std::array<float, 3> schematic_heatmap_gradient(double t) noexcept {
	const double c = std::clamp(t, 0.0, 1.0);
	static constexpr std::array<std::array<float, 3>, 5> stops{{
		{0.16f, 0.32f, 0.85f},
		{0.20f, 0.75f, 0.85f},
		{0.35f, 0.85f, 0.30f},
		{0.95f, 0.80f, 0.20f},
		{0.95f, 0.25f, 0.20f}
	}};
	const double scaled = c * static_cast<double>(stops.size() - 1);
	const size_t idx0 = std::min(static_cast<size_t>(scaled), stops.size() - 2);
	const size_t idx1 = idx0 + 1;
	const float frac = static_cast<float>(scaled - static_cast<double>(idx0));
	return {
		stops[idx0][0] + (stops[idx1][0] - stops[idx0][0]) * frac,
		stops[idx0][1] + (stops[idx1][1] - stops[idx0][1]) * frac,
		stops[idx0][2] + (stops[idx1][2] - stops[idx0][2]) * frac
	};
}

}
