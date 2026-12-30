#pragma once

#include <imgui.h>
#include "relativistic/io/user_settings.hpp"
#include "relativistic/orchestrator/command.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/ui/schematic/schematic_view_config.hpp"
#include "relativistic/ui/schematic/spatial_reference/spatial_reference_config.hpp"
#include "relativistic/ui/utils/coordinate_aware_widgets.hpp"
#include "relativistic/ui/utils/numeric_slider_utils.hpp"
#include "relativistic/ui/utils/panel_text_helpers.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include "relativistic/units/unit_aware_widgets.hpp"
#include "relativistic/units/unit_system.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace Relativistic::UI {

class SchematicPanel {
private:
	int active_subtab_{0};
	int selected_bh_id_{-1};
	int selected_jet_bh_id_{-1};
	int selected_body_id_{-1};
	bool restored_subtab_{false};
	std::array<bool, 8> spatial_log_modes_{true, true, true, true, true, true, true, true};
	bool offscreen_fade_log_{true};
	bool vector_scale_log_{true};

	void render_object_style(const char* label, SchematicObjectDisplayConfig& style) noexcept {
		ImGui::PushID(label);
		if (ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen)) {
			const char* shapes[] = {"Point Marker", "Sphere (Fixed Radius)", "Sphere (By Parameter)"};
			int shape_idx = static_cast<int>(style.shape);
			if (ImGui::Combo("Render Shape", &shape_idx, shapes, IM_ARRAYSIZE(shapes))) {
				style.shape = static_cast<SchematicObjectShape>(shape_idx);
			}

			if (style.shape == SchematicObjectShape::Point) {
				float pr = static_cast<float>(style.point_pixel_radius);
				if (slider_float_with_input("Marker Pixel Radius", &pr, 1.0f, 20.0f, "%.1f")) style.point_pixel_radius = static_cast<double>(pr);
			} else {
				const char* sphere_styles[] = {"Opaque", "Translucent", "Wireframe Cage", "Realistic Shaded", "Gradient Fill"};
				int sphere_idx = static_cast<int>(style.sphere_style);
				if (ImGui::Combo("Sphere Style", &sphere_idx, sphere_styles, IM_ARRAYSIZE(sphere_styles))) {
					style.sphere_style = static_cast<SchematicSphereStyle>(sphere_idx);
				}
				if (style.sphere_style == SchematicSphereStyle::Translucent) {
					float alpha = static_cast<float>(style.translucency_alpha);
					if (slider_float_with_input("Translucency Alpha", &alpha, 0.05f, 0.95f, "%.2f")) style.translucency_alpha = static_cast<double>(alpha);
				}
				if (style.sphere_style == SchematicSphereStyle::Wireframe) {
					slider_int_with_input("Wireframe Rings", &style.wireframe_rings, 2, 16);
					slider_int_with_input("Wireframe Segments", &style.wireframe_segments, 8, 64);
				}
				if (style.sphere_style == SchematicSphereStyle::RealisticShaded) {
					if (ImGui::TreeNode("Shading Pipeline Configuration")) {
						slider_float_with_input("Ambient Strength", &style.shading.ambient_strength, 0.0f, 1.0f, "%.2f");
						slider_float_with_input("Diffuse Strength", &style.shading.diffuse_strength, 0.0f, 2.0f, "%.2f");
						slider_float_with_input("Specular Strength", &style.shading.specular_strength, 0.0f, 2.0f, "%.2f");
						slider_float_with_input("Specular Shininess", &style.shading.specular_shininess, 1.0f, 128.0f, "%.1f");
						slider_float_with_input("Terminator Softness", &style.shading.shadow_terminator_softness, 0.0f, 1.0f, "%.2f");
						slider_float_with_input("Limb Darkening Power", &style.shading.limb_darkening_power, 0.0f, 1.0f, "%.2f");
						ImGui::InputFloat3("Light Direction Vector", style.shading.light_direction.data());
						ImGui::Checkbox("Use Secondary Color as Shadow Tint", &style.shading.use_secondary_color_as_shadow);
						ImGui::TreePop();
					}
				}
				if (style.sphere_style == SchematicSphereStyle::GradientFill) {
					if (ImGui::TreeNode("Gradient Configuration")) {
						ImGui::Checkbox("Radial Gradient", &style.gradient_radial);
						if (!style.gradient_radial) {
							slider_float_with_input("Gradient Angle", &style.gradient_angle_deg, 0.0f, 360.0f, "%.1f deg");
						}
						for (size_t s = 0; s < style.gradient_stops.size(); ++s) {
							ImGui::PushID(static_cast<int>(s));
							std::string stop_label = "Stop #" + std::to_string(s + 1) + " Pos";
							slider_float_with_input(stop_label.c_str(), &style.gradient_stops[s].position, 0.0f, 1.0f, "%.2f");
							std::string col_label = "Stop #" + std::to_string(s + 1) + " Color";
							ImGui::ColorEdit4(col_label.c_str(), style.gradient_stops[s].color.data());
							ImGui::PopID();
						}
						ImGui::TreePop();
					}
				}

				if (style.shape == SchematicObjectShape::SphereFixedRadius) {
					float rscale = static_cast<float>(style.radius_scale);
					if (slider_float_with_input("Physical Radius Scale", &rscale, 0.1f, 10.0f, "%.2fx")) style.radius_scale = static_cast<double>(rscale);
				} else {
					const char* sources[] = {"Mass", "Speed", "Kinetic Energy", "Spin Magnitude", "Physical Radius"};
					int src_idx = static_cast<int>(style.parameter_source);
					if (ImGui::Combo("Radius Parameter Source", &src_idx, sources, IM_ARRAYSIZE(sources))) {
						style.parameter_source = static_cast<SchematicSphereParameterSource>(src_idx);
					}
					float pscale = static_cast<float>(style.parameter_pixel_scale);
					if (slider_float_with_input("Parameter Pixel Scale", &pscale, 0.001f, 50.0f, "%.4f")) style.parameter_pixel_scale = static_cast<double>(pscale);
				}

				float min_px = static_cast<float>(style.sphere_min_pixel_radius);
				if (slider_float_with_input("Min Pixel Radius", &min_px, 1.0f, 50.0f, "%.1f")) style.sphere_min_pixel_radius = static_cast<double>(min_px);
				float max_px = static_cast<float>(style.sphere_max_pixel_radius);
				if (slider_float_with_input("Max Pixel Radius", &max_px, 10.0f, 400.0f, "%.1f")) style.sphere_max_pixel_radius = static_cast<double>(max_px);
			}

			if (ImGui::TreeNode("Body Outline & Glow Style")) {
				ImGui::Checkbox("Enable Perimeter Outline", &style.outline.enabled);
				if (style.outline.enabled) {
					ImGui::ColorEdit4("Outline Color", style.outline.color.data());
					slider_float_with_input("Outline Thickness", &style.outline.thickness, 0.5f, 10.0f, "%.1f px");
					ImGui::Checkbox("Enable Outer Edge Glow", &style.outline.glow_enabled);
					if (style.outline.glow_enabled) {
						slider_float_with_input("Glow Expansion Radius", &style.outline.glow_radius, 1.0f, 30.0f, "%.1f px");
						ImGui::ColorEdit4("Glow Color", style.outline.glow_color.data());
						slider_float_with_input("Glow Alpha Multiplier", &style.outline.glow_alpha, 0.05f, 1.0f, "%.2f");
					}
				}
				ImGui::TreePop();
			}

			if (ImGui::TreeNode("Body Outer Ambient Halo")) {
				slider_float_with_input("Halo Strength", &style.halo_strength, 0.0f, 2.0f, "%.2f");
				if (style.halo_strength > 0.0f) {
					ImGui::ColorEdit4("Halo Color", style.halo_color.data());
					slider_float_with_input("Halo Radius Multiplier", &style.halo_radius_factor, 1.1f, 5.0f, "%.2fx");
				}
				ImGui::TreePop();
			}

			const char* color_modes[] = {"Body Color", "By Mass", "By Speed", "By Spin Magnitude", "By Distance From Center", "By Kinetic Energy", "Physical: Temperature", "Physical: Charge", "Physical: Density", "Physical: Intelligent Composite"};
			int color_idx = static_cast<int>(style.color_mode);
			if (ImGui::Combo("Color Coding", &color_idx, color_modes, IM_ARRAYSIZE(color_modes))) {
				style.color_mode = static_cast<SchematicColorCodingMode>(color_idx);
			}
			ImGui::ColorEdit4("Base / Fallback Color", style.uniform_color.data());

			if (style.color_mode == SchematicColorCodingMode::ByPhysicalIntelligent) {
				if (ImGui::TreeNode("Physical Intelligence Color Mode Info")) {
					render_hint_text("Computes body surface color dynamically from temperature (Wien blackbody), composition, electric charge, spin polarization, density, and gravitational redshift.");
					ImGui::TreePop();
				}
			}

			ImGui::Separator();
			ImGui::Checkbox("Respect Body Oblateness", &style.respect_oblateness);
			ImGui::SameLine();
			ImGui::Checkbox("Respect Body Orientation", &style.respect_orientation);
			ImGui::Checkbox("Show Planetary Rings", &style.show_rings);
			if (style.show_rings) {
				ImGui::ColorEdit4("Ring Color", style.ring_color.data());
			}
			ImGui::Checkbox("Show Atmosphere Rim", &style.show_atmosphere);
			if (style.show_atmosphere) {
				slider_float_with_input("Atmosphere Opacity", &style.atmosphere_opacity, 0.05f, 1.0f, "%.2f");
			}

			ImGui::Separator();
			ImGui::Checkbox("Show Tag", &style.show_tag);
			if (style.show_tag) {
				ImGui::Checkbox("Tag: Name", &style.show_name_in_tag);
				ImGui::SameLine();
				ImGui::Checkbox("Tag: ID", &style.show_id_in_tag);
				ImGui::SameLine();
				ImGui::Checkbox("Tag: Mass", &style.show_mass_in_tag);
				ImGui::SameLine();
				ImGui::Checkbox("Tag: Speed", &style.show_speed_in_tag);
				ImGui::ColorEdit4("Tag Color", style.tag_color.data());
				slider_float_with_input("Tag Scale", &style.tag_scale, 0.5f, 2.5f, "%.2fx");
			}
		}
		ImGui::PopID();
	}

	void render_black_hole_style(const char* label, SchematicBlackHoleStyle& style, bool allow_jet) noexcept {
		ImGui::PushID(label);
		if (ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen)) {
			const char* h_styles[] = {"Solid", "Translucent", "Wireframe", "Concentric Potential Shells"};
			int hs = static_cast<int>(style.horizon_style);
			if (ImGui::Combo("Horizon Style", &hs, h_styles, IM_ARRAYSIZE(h_styles))) {
				style.horizon_style = static_cast<SchematicBlackHoleHorizonStyle>(hs);
			}
			ImGui::ColorEdit4("Horizon Fill Color", style.fill_color.data());
			ImGui::ColorEdit4("Horizon Outline Color", style.outline_color.data());
			slider_float_with_input("Horizon Outline Thickness", &style.outline_thickness, 0.5f, 8.0f, "%.1f px");

			ImGui::Separator();
			ImGui::Checkbox("Show Critical Shadow (b_crit)", &style.show_shadow);
			render_setting_tooltip("Displays the apparent critical photon capture radius (3 sqrt(3) M for Schwarzschild) corresponding to the black hole shadow seen in ray-tracing.");
			if (style.show_shadow) {
				ImGui::ColorEdit4("Shadow Color", style.shadow_color.data());
				slider_float_with_input("Shadow Outline Thickness", &style.shadow_thickness, 0.5f, 6.0f, "%.1f px");
			}
			ImGui::Checkbox("Show Inner Cauchy Horizon", &style.show_inner_horizon);
			if (style.show_inner_horizon) {
				ImGui::ColorEdit4("Inner Horizon Color", style.inner_horizon_color.data());
			}
			ImGui::Checkbox("Show Photon Sphere", &style.show_photon_sphere);
			if (style.show_photon_sphere) {
				ImGui::ColorEdit4("Photon Sphere Color", style.photon_sphere_color.data());
				slider_float_with_input("Photon Sphere Thickness", &style.photon_sphere_thickness, 0.5f, 6.0f, "%.1f px");
			}
			ImGui::Checkbox("Show Ergosphere (Kerr)", &style.show_ergosphere);
			if (style.show_ergosphere) {
				ImGui::ColorEdit4("Ergosphere Color", style.ergosphere_color.data());
				slider_float_with_input("Ergosphere Fill Alpha", &style.ergosphere_fill_alpha, 0.0f, 0.6f, "%.2f");
			}
			ImGui::Checkbox("Show ISCO Ring", &style.show_isco_ring);
			if (style.show_isco_ring) {
				ImGui::ColorEdit4("ISCO Color", style.isco_color.data());
				slider_float_with_input("ISCO Thickness", &style.isco_thickness, 0.5f, 6.0f, "%.1f px");
			}

			ImGui::Separator();
			ImGui::Checkbox("Show Accretion Disk", &style.show_accretion_disk);
			if (style.show_accretion_disk) {
				slider_int_with_input("Disk Ring Count", &style.disk_ring_count, 2, 48);
				ImGui::Checkbox("Use Thermal Blackbody Colors", &style.disk_use_thermal_colors);
				if (!style.disk_use_thermal_colors) {
					ImGui::ColorEdit4("Manual Disk Color", style.disk_manual_color.data());
				}
				slider_float_with_input("Disk Opacity", &style.disk_opacity, 0.05f, 1.0f, "%.2f");
				slider_float_with_input("Disk Ring Thickness", &style.disk_thickness, 0.5f, 5.0f, "%.1f px");
			}

			if (allow_jet) {
				ImGui::Separator();
				ImGui::Checkbox("Show Jet Cones", &style.show_jet_cones);
				if (style.show_jet_cones) {
					ImGui::ColorEdit4("Jet Cone Color", style.jet_color.data());
				}
			}

			ImGui::Separator();
			ImGui::Checkbox("Show Spin Axis", &style.show_spin_axis);
			if (style.show_spin_axis) {
				ImGui::ColorEdit4("Spin Axis Color", style.spin_axis_color.data());
				slider_float_with_input("Spin Axis Length Scale", &style.spin_axis_length_scale, 0.5f, 6.0f, "%.2fx");
			}

			ImGui::Separator();
			ImGui::Checkbox("Show Labels", &style.show_labels);
			if (style.show_labels) {
				ImGui::Checkbox("Horizon Label", &style.show_horizon_label);
				ImGui::SameLine();
				ImGui::Checkbox("Shadow Label", &style.show_shadow_label);
				ImGui::SameLine();
				ImGui::Checkbox("ISCO Label", &style.show_isco_label);
				ImGui::Checkbox("Disk Labels", &style.show_disk_labels);
				ImGui::SameLine();
				ImGui::Checkbox("Mass", &style.show_mass_in_label);
				ImGui::SameLine();
				ImGui::Checkbox("Spin a/M", &style.show_spin_in_label);
				ImGui::ColorEdit4("Label Color", style.label_color.data());
				slider_float_with_input("Label Scale", &style.label_scale, 0.5f, 2.5f, "%.2fx");
			}
		}
		ImGui::PopID();
	}

	void render_vector_style(const char* label, SchematicVectorStyle& style) noexcept {
		ImGui::PushID(label);
		if (ImGui::CollapsingHeader(label)) {
			ImGui::Checkbox("Enabled", &style.enabled);
			if (style.enabled) {
				const char* placements[] = {"At Object Center", "At Object Surface"};
				int p_idx = static_cast<int>(style.placement);
				if (ImGui::Combo("Placement", &p_idx, placements, IM_ARRAYSIZE(placements))) {
					style.placement = static_cast<SchematicVectorPlacement>(p_idx);
				}
				const char* orient_modes[] = {"From Physical Quantity", "Fixed World Axis"};
				int o_idx = static_cast<int>(style.orientation_mode);
				if (ImGui::Combo("Orientation Source", &o_idx, orient_modes, IM_ARRAYSIZE(orient_modes))) {
					style.orientation_mode = static_cast<SchematicVectorOrientationMode>(o_idx);
				}
				if (style.orientation_mode == SchematicVectorOrientationMode::FixedWorldAxis) {
					float dir[3] = {static_cast<float>(style.fixed_direction[0]), static_cast<float>(style.fixed_direction[1]), static_cast<float>(style.fixed_direction[2])};
					if (ImGui::InputFloat3("Fixed Direction", dir)) {
						style.fixed_direction = {static_cast<double>(dir[0]), static_cast<double>(dir[1]), static_cast<double>(dir[2])};
					}
				}
				const char* length_modes[] = {"Screen Pixels", "World Simulation Units"};
				int lm_idx = static_cast<int>(style.length_mode);
				if (ImGui::Combo("Length Scaling Mode", &lm_idx, length_modes, IM_ARRAYSIZE(length_modes))) {
					style.length_mode = static_cast<SchematicVectorLengthMode>(lm_idx);
				}
				ImGui::Checkbox("Fixed Screen Length (Direction Only)", &style.fixed_screen_length);
				if (!style.fixed_screen_length) {
					ImGui::Checkbox("Logarithmic Length Scaling", &style.use_log_scaling);
					slider_double_with_input("Length Scale", &style.length_scale, 0.001, 200.0, "%.4f", &vector_scale_log_);
					if (style.length_mode == SchematicVectorLengthMode::WorldUnits) {
						slider_double_with_input("World Length Multiplier", &style.world_length_scale, 0.001, 500.0, "%.4f");
					} else {
						slider_double_with_input("Min Pixel Length", &style.min_pixel_length, 0.0, 100.0, "%.1f");
					}
				}
				if (style.fixed_screen_length || style.length_mode == SchematicVectorLengthMode::ScreenPixels) {
					slider_double_with_input(style.fixed_screen_length ? "Screen Length (px)" : "Max Pixel Length", &style.max_pixel_length, 10.0, 400.0, "%.1f");
				}
				slider_double_with_input("Tail Offset (Radii)", &style.tail_offset_radii, -2.0, 3.0, "%.2f");
				const char* line_styles[] = {"Solid", "Dashed", "Dotted"};
				int ls_idx = static_cast<int>(style.line_style);
				if (ImGui::Combo("Line Style", &ls_idx, line_styles, IM_ARRAYSIZE(line_styles))) {
					style.line_style = static_cast<SchematicVectorLineStyle>(ls_idx);
				}
				const char* head_styles[] = {"Filled Triangle", "Open Chevron", "Diamond", "None"};
				int hs_idx = static_cast<int>(style.head_style);
				if (ImGui::Combo("Arrowhead Style", &hs_idx, head_styles, IM_ARRAYSIZE(head_styles))) {
					style.head_style = static_cast<SchematicVectorHeadStyle>(hs_idx);
				}
				if (style.head_style != SchematicVectorHeadStyle::None) {
					slider_double_with_input("Arrowhead Size", &style.head_size_px, 2.0, 24.0, "%.1f");
				}
				slider_double_with_input("Line Thickness", &style.line_thickness_px, 0.5, 8.0, "%.1f");
				slider_float_with_input("Opacity", &style.opacity, 0.05f, 1.0f, "%.2f");
				ImGui::Checkbox("Bidirectional (Both Poles)", &style.bidirectional);
				ImGui::SameLine();
				ImGui::Checkbox("Show Magnitude Label", &style.show_value_label);
				ImGui::Checkbox("Readability Outline", &style.show_outline);
				if (style.show_outline) {
					ImGui::ColorEdit4("Outline Color", style.outline_color.data());
				}
				ImGui::Checkbox("Automatic Color (Match Object Coding)", &style.use_automatic_color);
				if (!style.use_automatic_color) {
					ImGui::ColorEdit4("Manual Color", style.manual_color.data());
				}
			}
		}
		ImGui::PopID();
	}

	void render_general_subtab(Orchestrator::SimulationOrchestrator<1024>& orchestrator, SchematicViewConfig& schematic_cfg, SpatialReferenceConfig& spatial_cfg) noexcept {
		bool schematic_mode = orchestrator.parameters().schematic_mode_enabled;
		if (ImGui::Checkbox("Enable Schematic Orbital View (No Lensing)", &schematic_mode)) {
			static_cast<void>(orchestrator.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SchematicModeEnabled, schematic_mode ? 1.0 : 0.0)));
		}
		render_setting_tooltip("Replaces gravitational ray tracing with a fast scientific projection showing black hole structures, bodies, dark matter halos, jets, vectors, and field streamlines.");

		bool allow_sim = orchestrator.parameters().schematic_allow_simulation;
		if (ImGui::Checkbox("Allow Simulation Clock To Run In Schematic View", &allow_sim)) {
			static_cast<void>(orchestrator.enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::SchematicAllowSimulation, allow_sim ? 1.0 : 0.0)));
		}
		render_setting_tooltip("Allows simulation time and N-body integration to advance while Schematic View is active.");

		ImGui::Separator();
		const char* projections[] = {"Perspective (Pinhole)", "Auto-Zoom", "Fisheye Stereographic", "Equirectangular 360", "Fisheye Equidistant", "Fisheye Orthographic", "Panini Cylindrical", "Hammer-Aitoff"};
		int proj_idx = static_cast<int>(schematic_cfg.projection_mode);
		if (ImGui::Combo("Schematic Projection", &proj_idx, projections, IM_ARRAYSIZE(projections))) {
			schematic_cfg.projection_mode = static_cast<Observer::ProjectionMode>(proj_idx);
			schematic_cfg.human_perspective_mode = false;
		}
		render_setting_tooltip("Optical projection used in Schematic View. Selecting a projection applies it directly to all schematic geometry and overlays.");
		ImGui::Checkbox("Force Perspective Projection", &schematic_cfg.human_perspective_mode);
		ImGui::Checkbox("Show Overlays In Raytraced View", &schematic_cfg.show_overlay_in_raytraced_view);
		ImGui::Checkbox("Apply Lens Approximation To Raytraced Overlays", &schematic_cfg.lens_body_overlays_in_raytraced_view);

		ImGui::Separator();
		render_group_title("Category Visibility", ImVec4(0.5f, 0.8f, 1.0f, 1.0f));
		ImGui::Checkbox("Central Black Hole / Object", &schematic_cfg.show_central_object);
		ImGui::SameLine();
		ImGui::Checkbox("Orbiting Bodies & Sources", &schematic_cfg.show_bodies);
		ImGui::Checkbox("Dark Matter Halos", &schematic_cfg.show_dark_matter);
		ImGui::SameLine();
		ImGui::Checkbox("Jet Magnetosphere", &schematic_cfg.show_jets);
		ImGui::Checkbox("Light Sources", &schematic_cfg.show_light_sources);
		ImGui::SameLine();
		ImGui::Checkbox("Background Grid", &schematic_cfg.show_background_grid);
		ImGui::SameLine();
		ImGui::Checkbox("Field Lines", &schematic_cfg.show_field_lines);
		ImGui::Checkbox("Trajectory Trails", &schematic_cfg.show_trails);
		ImGui::SameLine();
		ImGui::Checkbox("Orbit Predictions", &schematic_cfg.show_orbit_predictions);
		ImGui::Checkbox("Vector Arrows", &schematic_cfg.show_vectors);
		ImGui::SameLine();
		ImGui::Checkbox("Object Tags & Labels", &schematic_cfg.show_tags);

		ImGui::Separator();
		render_group_title("3D Spatial Reference Frame", ImVec4(0.3f, 0.9f, 1.0f, 1.0f));
		render_hint_text("3D Spatial Reference is rendered as part of Schematic Mode and Schematic Overlays in Ray-Traced View.");
		const auto& prefs = orchestrator.unit_preferences();
		const double length_scale = std::max(orchestrator.constants_engine().length_scale(), 1.0e-300);
		ImGui::Checkbox("Enable 3D Spatial Reference", &spatial_cfg.enabled);
		ImGui::Checkbox("Show Spatial Reference In Ray-Traced Overlay", &spatial_cfg.show_in_raytraced_view);
		ImGui::SameLine();
		ImGui::Checkbox("Show In Schematic View", &spatial_cfg.show_in_schematic_view);
		slider_float_with_input("Spatial Reference Opacity", &spatial_cfg.global_opacity, 0.0f, 1.0f, "%.2f");

		if (spatial_cfg.enabled) {
			int mode = static_cast<int>(spatial_cfg.center_mode);
			static constexpr std::array<const char*, 4> modes{"World Origin", "Custom Point", "Follow Body", "Snapped To Camera (Local Frame)"};
			if (ImGui::Combo("Reference Origin", &mode, modes.data(), static_cast<int>(modes.size()))) {
				spatial_cfg.center_mode = static_cast<SpatialCenterMode>(mode);
			}
			if (spatial_cfg.center_mode == SpatialCenterMode::CustomPoint) {
				static constexpr std::array<const char*, 3> point_labels{"Custom Point X", "Custom Point Y", "Custom Point Z"};
				const double point_limit = 1.0e6 * length_scale;
				for (size_t i = 0; i < 3; ++i) {
					double meters = spatial_cfg.custom_center[i] * length_scale;
					if (unit_aware_slider_double(point_labels[i], &meters, -point_limit, point_limit, UnitCategory::Distance, prefs, "%.4f")) {
						spatial_cfg.custom_center[i] = meters / length_scale;
					}
				}
				if (ImGui::Button("Use Camera Position")) {
					spatial_cfg.custom_center = orchestrator.camera().position;
				}
			} else if (spatial_cfg.center_mode == SpatialCenterMode::Body) {
				std::vector<uint32_t> ids;
				std::vector<std::string> labels;
				{
					std::lock_guard<std::recursive_mutex> lock(orchestrator.nbody_system().bodies_mutex());
					for (const auto& body : orchestrator.nbody_system().bodies()) {
						ids.push_back(body.id);
						labels.push_back((body.has_name() ? std::string(body.name_view()) : std::string("Body")) + " (#" + std::to_string(body.id) + ")");
					}
				}
				if (!ids.empty()) {
					int selected = 0;
					for (size_t i = 0; i < ids.size(); ++i) {
						if (ids[i] == spatial_cfg.center_body_id) selected = static_cast<int>(i);
					}
					std::vector<const char*> pointers;
					pointers.reserve(labels.size());
					for (const std::string& l : labels) pointers.push_back(l.c_str());
					if (ImGui::Combo("Followed Body", &selected, pointers.data(), static_cast<int>(pointers.size()))) {
						spatial_cfg.center_body_id = ids[static_cast<size_t>(selected)];
					} else if (spatial_cfg.center_body_id == 0U) {
						spatial_cfg.center_body_id = ids.front();
					}
				}
			}

			ImGui::Checkbox("Hide Reference Behind Event Horizon", &spatial_cfg.hide_behind_horizon);
			ImGui::Checkbox("Apply Lens Approximation To Reference", &spatial_cfg.lens_approximation);
			ImGui::Checkbox("Fade Reference With Distance", &spatial_cfg.depth_fade_enabled);
			if (spatial_cfg.depth_fade_enabled) {
				int fmode = static_cast<int>(spatial_cfg.depth_fade_mode);
				static constexpr std::array<const char*, 2> fnames{"Automatic", "Fixed"};
				if (ImGui::Combo("Fade Reference Mode", &fmode, fnames.data(), 2)) {
					spatial_cfg.depth_fade_mode = static_cast<SpatialSizeMode>(fmode);
				}
				if (spatial_cfg.depth_fade_mode == SpatialSizeMode::Fixed) {
					double meters = spatial_cfg.depth_fade_reference * length_scale;
					if (unit_aware_slider_double("Fade Reference Distance", &meters, 1.0e-3 * length_scale, 1.0e6 * length_scale, UnitCategory::Distance, prefs, "%.4f", &spatial_log_modes_[0])) {
						spatial_cfg.depth_fade_reference = meters / length_scale;
					}
				}
				slider_float_with_input("Minimum Fade Opacity", &spatial_cfg.depth_fade_minimum, 0.0f, 1.0f, "%.2f");
			}
			int subdivisions = static_cast<int>(spatial_cfg.curve_subdivisions);
			if (slider_int_with_input("Curve Subdivisions", &subdivisions, 2, 128)) {
				spatial_cfg.curve_subdivisions = static_cast<uint32_t>(subdivisions);
			}
			if (ImGui::TreeNode("Spatial Reference Labels")) {
				slider_float_with_input("Label Scale", &spatial_cfg.label_scale, 0.5f, 3.0f, "%.2fx");
				int decimals = static_cast<int>(spatial_cfg.label_decimals);
				if (slider_int_with_input("Decimals (-1 = Auto)", &decimals, -1, 9)) spatial_cfg.label_decimals = decimals;
				ImGui::Checkbox("Show Unit Suffix", &spatial_cfg.label_unit_suffix);
				ImGui::ColorEdit4("Label Color", spatial_cfg.label_color.data());
				ImGui::Checkbox("Label Background", &spatial_cfg.label_background);
				if (spatial_cfg.label_background) {
					slider_float_with_input("Background Opacity", &spatial_cfg.label_background_opacity, 0.0f, 1.0f, "%.2f");
				}
				ImGui::TreePop();
			}
			spatial_cfg.sanitize();
		}

		ImGui::Separator();
		if (ImGui::Button("Reset Schematic Settings", ImVec2(210.0f, 26.0f))) {
			schematic_cfg = SchematicViewConfig{};
		}
		ImGui::SameLine();
		if (ImGui::Button("Reset Spatial Reference", ImVec2(210.0f, 26.0f))) {
			const bool was_enabled = spatial_cfg.enabled;
			spatial_cfg = SpatialReferenceConfig{};
			spatial_cfg.enabled = was_enabled;
		}
	}

	void render_black_holes_subtab(Orchestrator::SimulationOrchestrator<1024>& orchestrator, SchematicViewConfig& schematic_cfg) noexcept {
		render_black_hole_style("Primary Central Black Hole", schematic_cfg.central_black_hole_style, true);
		ImGui::Separator();
		render_black_hole_style("Subsidiary Black Holes (Shared Default)", schematic_cfg.subsidiary_black_hole_style, false);

		ImGui::Separator();
		render_group_title("Per-Black-Hole Overrides", ImVec4(0.9f, 0.75f, 0.3f, 1.0f));
		auto& sys = orchestrator.nbody_system();
		std::lock_guard<std::recursive_mutex> bh_lock(sys.bodies_mutex());
		std::vector<uint32_t> bh_ids;
		std::vector<std::string> bh_labels;
		for (const auto& b : sys.bodies()) {
			if (!b.is_spacetime_source) continue;
			bh_ids.push_back(b.id);
			const bool has_ovr = schematic_cfg.black_hole_style_overrides.contains(b.id);
			std::string lbl = (b.has_name() ? std::string(b.name_view()) : ("BH #" + std::to_string(b.id))) + " (#" + std::to_string(b.id) + ")";
			if (has_ovr) lbl += " (overridden)";
			bh_labels.push_back(std::move(lbl));
		}
		if (bh_ids.empty()) {
			render_hint_text("No subsidiary black hole sources in the N-Body catalog.");
		} else {
			int selected_idx = 0;
			for (size_t i = 0; i < bh_ids.size(); ++i) {
				if (static_cast<int>(bh_ids[i]) == selected_bh_id_) {
					selected_idx = static_cast<int>(i);
					break;
				}
			}
			std::vector<const char*> ptrs;
			ptrs.reserve(bh_labels.size());
			for (const auto& s : bh_labels) ptrs.push_back(s.c_str());
			if (ImGui::Combo("Target Black Hole", &selected_idx, ptrs.data(), static_cast<int>(ptrs.size()))) {
				selected_bh_id_ = static_cast<int>(bh_ids[static_cast<size_t>(selected_idx)]);
			}
			if (selected_bh_id_ < 0) selected_bh_id_ = static_cast<int>(bh_ids.front());
			const uint32_t target_id = static_cast<uint32_t>(selected_bh_id_);
			if (!schematic_cfg.black_hole_style_overrides.contains(target_id)) {
				if (ImGui::Button("Create Override For This Black Hole", ImVec2(260.0f, 26.0f))) {
					schematic_cfg.black_hole_style_overrides[target_id] = schematic_cfg.subsidiary_black_hole_style;
				}
			} else {
				if (ImGui::Button("Remove Black Hole Override", ImVec2(240.0f, 26.0f))) {
					schematic_cfg.black_hole_style_overrides.erase(target_id);
				}
				render_black_hole_style(("Override For Black Hole #" + std::to_string(target_id)).c_str(), schematic_cfg.black_hole_style_overrides[target_id], false);
			}
		}
	}

	void render_bodies_subtab(Orchestrator::SimulationOrchestrator<1024>& orchestrator, SchematicViewConfig& schematic_cfg) noexcept {
		render_object_style("Orbiting Bodies Appearance (Shared Default)", schematic_cfg.body_style);
		ImGui::Separator();
		render_group_title("Per-Body Appearance Overrides", ImVec4(0.9f, 0.75f, 0.3f, 1.0f));
		auto& sys = orchestrator.nbody_system();
		std::lock_guard<std::recursive_mutex> lock(sys.bodies_mutex());
		std::vector<uint32_t> body_ids;
		std::vector<std::string> combo_labels;
		for (const auto& b : sys.bodies()) {
			if (b.is_spacetime_source) continue;
			body_ids.push_back(b.id);
			const bool has_override = schematic_cfg.body_style_overrides.contains(b.id);
			std::string lbl = (b.has_name() ? std::string(b.name_view()) : ("Body #" + std::to_string(b.id))) + " (#" + std::to_string(b.id) + ")";
			if (has_override) lbl += " (overridden)";
			combo_labels.push_back(std::move(lbl));
		}
		if (body_ids.empty()) {
			render_hint_text("No non-black-hole bodies present in the N-Body system.");
		} else {
			int selected_idx = 0;
			for (size_t i = 0; i < body_ids.size(); ++i) {
				if (static_cast<int>(body_ids[i]) == selected_body_id_) {
					selected_idx = static_cast<int>(i);
					break;
				}
			}
			std::vector<const char*> label_ptrs;
			label_ptrs.reserve(combo_labels.size());
			for (const auto& s : combo_labels) label_ptrs.push_back(s.c_str());
			if (ImGui::Combo("Target Body", &selected_idx, label_ptrs.data(), static_cast<int>(label_ptrs.size()))) {
				selected_body_id_ = static_cast<int>(body_ids[static_cast<size_t>(selected_idx)]);
			}
			if (selected_body_id_ < 0) selected_body_id_ = static_cast<int>(body_ids.front());
			const uint32_t target_id = static_cast<uint32_t>(selected_body_id_);
			if (!schematic_cfg.body_style_overrides.contains(target_id)) {
				if (ImGui::Button("Create Override For This Body", ImVec2(240.0f, 26.0f))) {
					schematic_cfg.body_style_overrides[target_id] = schematic_cfg.body_style;
				}
			} else {
				if (ImGui::Button("Remove Override (Use Shared Style)", ImVec2(260.0f, 26.0f))) {
					schematic_cfg.body_style_overrides.erase(target_id);
				}
				render_object_style(("Override Style For Body #" + std::to_string(target_id)).c_str(), schematic_cfg.body_style_overrides[target_id]);
			}
		}
	}

	void render_jet_style_editor(const char* header, SchematicJetStyle& js, bool show_subsidiary_geom) noexcept {
		ImGui::PushID(header);
		if (ImGui::CollapsingHeader(header, ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::Checkbox("Render Jet Magnetosphere", &js.enabled);
			if (js.enabled) {
				ImGui::Checkbox("Show Jet Cones", &js.show_cones);
				ImGui::SameLine();
				ImGui::Checkbox("Show Helical Field Lines", &js.show_field_lines);
				ImGui::Checkbox("Show Acceleration Zone (r_acc)", &js.show_acceleration_zone);
				ImGui::SameLine();
				ImGui::Checkbox("Show Shock Rings", &js.show_shock_rings);
				if (js.show_cones) {
					slider_int_with_input("Cone Ridge Count", &js.cone_segments, 4, 48);
				}
				if (js.show_field_lines) {
					slider_int_with_input("Helical Field Line Count", &js.field_line_count, 1, 12);
				}
				if (js.show_shock_rings) {
					slider_int_with_input("Shock Ring Count", &js.shock_ring_count, 1, 12);
				}
				if (show_subsidiary_geom) {
					slider_float_with_input("Jet Length Scale", &js.length_scale, 0.2f, 5.0f, "%.2fx");
					slider_float_with_input("Opening Half-Angle", &js.opening_angle_deg, 4.0f, 65.0f, "%.1f deg");
				}
				slider_float_with_input("Jet Opacity", &js.opacity, 0.05f, 1.0f, "%.2f");
				slider_float_with_input("Jet Line Thickness", &js.line_thickness, 0.5f, 5.0f, "%.1f px");
				ImGui::Checkbox("Use Jet Tint Color", &js.use_jet_tint);
				if (!js.use_jet_tint) {
					ImGui::ColorEdit4("Manual Jet Color", js.manual_color.data());
				}
				ImGui::Checkbox("Show Jet Labels", &js.show_labels);
			}
		}
		ImGui::PopID();
	}

	void render_dark_matter_subtab(SchematicViewConfig& schematic_cfg) noexcept {
		render_group_title("Dark Matter Halo Schematic Rendering", ImVec4(0.68f, 0.55f, 1.0f, 1.0f));
		auto& dm = schematic_cfg.dark_matter_style;
		ImGui::Checkbox("Render Dark Matter Halos", &dm.enabled);
		if (dm.enabled) {
			const char* shell_styles[] = {"Wireframe Ellipsoid", "Translucent Envelope", "Concentric Density Shells"};
			int ss = static_cast<int>(dm.shell_style);
			if (ImGui::Combo("Halo Shell Style", &ss, shell_styles, IM_ARRAYSIZE(shell_styles))) {
				dm.shell_style = static_cast<SchematicDarkMatterShellStyle>(ss);
			}
			ImGui::Checkbox("Show Scale Radius (r_s)", &dm.show_scale_radius);
			ImGui::SameLine();
			ImGui::Checkbox("Show Truncation / Virial Radius", &dm.show_truncation_radius);
			ImGui::Checkbox("Show Equatorial Density Contours", &dm.show_density_contours);
			ImGui::SameLine();
			ImGui::Checkbox("Show Halo Core Marker", &dm.show_core_marker);
			if (dm.show_density_contours || dm.shell_style == SchematicDarkMatterShellStyle::Concentric) {
				slider_int_with_input("Contour Ring Count", &dm.contour_count, 1, 8);
			}
			slider_int_with_input("Wireframe Rings", &dm.wireframe_rings, 2, 12);
			slider_int_with_input("Wireframe Segments", &dm.wireframe_segments, 8, 48);
			slider_float_with_input("Line Opacity", &dm.opacity, 0.05f, 1.0f, "%.2f");
			slider_float_with_input("Envelope Fill Opacity", &dm.fill_opacity, 0.0f, 0.75f, "%.2f");
			slider_float_with_input("Line Thickness", &dm.line_thickness, 0.5f, 5.0f, "%.1f px");
			ImGui::Checkbox("Use Halo Tint Color", &dm.use_halo_tint);
			if (!dm.use_halo_tint) {
				ImGui::ColorEdit4("Manual Halo Color", dm.manual_color.data());
			}
			ImGui::Checkbox("Show Halo Labels", &dm.show_labels);
			if (dm.show_labels) {
				ImGui::SameLine();
				ImGui::Checkbox("Profile Type", &dm.show_profile_in_label);
				ImGui::SameLine();
				ImGui::Checkbox("Halo Mass", &dm.show_mass_in_label);
			}
		}
	}

	void render_jets_subtab(Orchestrator::SimulationOrchestrator<1024>& orchestrator, SchematicViewConfig& schematic_cfg) noexcept {
		render_group_title("Primary Black Hole Jet Magnetosphere", ImVec4(0.45f, 0.78f, 1.0f, 1.0f));
		render_jet_style_editor("Primary Black Hole Jet", schematic_cfg.jet_style, false);

		ImGui::Separator();
		render_group_title("Subsidiary Black Hole Jets (Shared Default)", ImVec4(0.45f, 0.78f, 1.0f, 1.0f));
		render_jet_style_editor("Subsidiary Jets Default", schematic_cfg.subsidiary_jet_style, true);

		ImGui::Separator();
		render_group_title("Per-Black-Hole Jet Overrides", ImVec4(0.9f, 0.75f, 0.3f, 1.0f));
		auto& sys = orchestrator.nbody_system();
		std::lock_guard<std::recursive_mutex> bh_lock(sys.bodies_mutex());
		std::vector<uint32_t> bh_ids;
		std::vector<std::string> bh_labels;
		for (const auto& b : sys.bodies()) {
			if (!b.is_spacetime_source) continue;
			bh_ids.push_back(b.id);
			const bool has_ovr = schematic_cfg.jet_style_overrides.contains(b.id);
			std::string lbl = (b.has_name() ? std::string(b.name_view()) : ("BH #" + std::to_string(b.id))) + " (#" + std::to_string(b.id) + ")";
			if (has_ovr) lbl += " (overridden)";
			bh_labels.push_back(std::move(lbl));
		}
		if (bh_ids.empty()) {
			render_hint_text("No subsidiary black hole sources in the N-Body catalog.");
		} else {
			int selected_idx = 0;
			for (size_t i = 0; i < bh_ids.size(); ++i) {
				if (static_cast<int>(bh_ids[i]) == selected_jet_bh_id_) {
					selected_idx = static_cast<int>(i);
					break;
				}
			}
			std::vector<const char*> ptrs;
			ptrs.reserve(bh_labels.size());
			for (const auto& s : bh_labels) ptrs.push_back(s.c_str());
			if (ImGui::Combo("Target Black Hole For Jet", &selected_idx, ptrs.data(), static_cast<int>(ptrs.size()))) {
				selected_jet_bh_id_ = static_cast<int>(bh_ids[static_cast<size_t>(selected_idx)]);
			}
			if (selected_jet_bh_id_ < 0) selected_jet_bh_id_ = static_cast<int>(bh_ids.front());
			const uint32_t target_id = static_cast<uint32_t>(selected_jet_bh_id_);
			if (!schematic_cfg.jet_style_overrides.contains(target_id)) {
				if (ImGui::Button("Create Jet Override For This Black Hole", ImVec2(280.0f, 26.0f))) {
					schematic_cfg.jet_style_overrides[target_id] = schematic_cfg.subsidiary_jet_style;
				}
			} else {
				if (ImGui::Button("Remove Jet Override", ImVec2(240.0f, 26.0f))) {
					schematic_cfg.jet_style_overrides.erase(target_id);
				}
				render_jet_style_editor(("Jet Override For Black Hole #" + std::to_string(target_id)).c_str(), schematic_cfg.jet_style_overrides[target_id], true);
			}
		}
	}

	void render_light_sources_subtab(SchematicViewConfig& schematic_cfg) noexcept {
		render_group_title("Light Source Schematic Visualization", ImVec4(1.0f, 0.88f, 0.45f, 1.0f));
		render_hint_text("Displays active lighting sources in 3D space or on the celestial skybox depending on the active Lighting System mode.");
		auto& ls = schematic_cfg.light_source_style;
		ImGui::Checkbox("Enable Light Source Indicators", &ls.enabled);
		if (ls.enabled) {
			ImGui::Checkbox("Show Primary Light Source", &ls.show_primary_light);
			ImGui::SameLine();
			ImGui::Checkbox("Show Emissive Body Sources", &ls.show_emissive_body_lights);
			ImGui::Checkbox("Show Light Direction Rays", &ls.show_light_rays);
			ImGui::SameLine();
			ImGui::Checkbox("Show Reference Distance Sphere", &ls.show_reference_sphere);
			ImGui::Checkbox("Show Light Source Labels", &ls.show_labels);
			slider_float_with_input("Marker Size (px)", &ls.marker_size_px, 4.0f, 36.0f, "%.1f");
			if (ls.show_light_rays) {
				slider_int_with_input("Ray Count", &ls.ray_count, 2, 24);
				slider_float_with_input("Ray Opacity", &ls.ray_opacity, 0.05f, 1.0f, "%.2f");
			}
			ImGui::Checkbox("Use Active Light Color", &ls.use_light_color);
			if (!ls.use_light_color) {
				ImGui::ColorEdit4("Manual Marker Color", ls.manual_color.data());
			}
		}
	}

	void render_trajectories_subtab(SchematicViewConfig& schematic_cfg) noexcept {
		ImGui::Checkbox("Show Trajectory Trails", &schematic_cfg.show_trails);
		if (schematic_cfg.show_trails) {
			float duration = static_cast<float>(schematic_cfg.trail_duration_seconds);
			if (slider_float_with_input("Trail Duration (Sim Time)", &duration, 1.0f, 600.0f, "%.1f")) schematic_cfg.trail_duration_seconds = static_cast<double>(duration);
			slider_int_with_input("Max Trail Points", &schematic_cfg.trail_max_points, 16, 2000);
			float interval = static_cast<float>(schematic_cfg.trail_sample_interval_seconds);
			if (slider_float_with_input("Sample Interval", &interval, 0.005f, 5.0f, "%.3f")) schematic_cfg.trail_sample_interval_seconds = static_cast<double>(interval);
			float fade_power = static_cast<float>(schematic_cfg.trail_fade_power);
			if (slider_float_with_input("Fade Curve Power", &fade_power, 0.2f, 5.0f, "%.2f")) schematic_cfg.trail_fade_power = static_cast<double>(fade_power);
			float thickness = static_cast<float>(schematic_cfg.trail_line_thickness);
			if (slider_float_with_input("Trail Thickness", &thickness, 0.5f, 6.0f, "%.1f")) schematic_cfg.trail_line_thickness = static_cast<double>(thickness);
			ImGui::Checkbox("Use Body Color For Trails", &schematic_cfg.trail_use_body_color);
			if (!schematic_cfg.trail_use_body_color) {
				ImGui::ColorEdit4("Uniform Trail Color", schematic_cfg.trail_uniform_color.data());
			}
		}

		ImGui::Separator();
		ImGui::Checkbox("Show Orbit Predictions", &schematic_cfg.show_orbit_predictions);
		if (schematic_cfg.show_orbit_predictions) {
			ImGui::Checkbox("Use Full N-Body & PN Dynamics", &schematic_cfg.orbit_prediction_use_nbody);
			render_setting_tooltip("Uses the active Post-Newtonian N-Body integrator, dark matter field, and electromagnetic interactions instead of a simplified central two-body approximation.");
			slider_int_with_input("Prediction Segments", &schematic_cfg.orbit_prediction_segments, 16, 2000);
			float pred_dur = static_cast<float>(schematic_cfg.orbit_prediction_duration);
			if (slider_float_with_input("Prediction Horizon", &pred_dur, 1.0f, 3600.0f, "%.1f")) schematic_cfg.orbit_prediction_duration = static_cast<double>(pred_dur);
			slider_int_with_input("Prediction Substeps", &schematic_cfg.orbit_prediction_substeps, 1, 32);
			float op_opacity = static_cast<float>(schematic_cfg.orbit_prediction_opacity);
			if (slider_float_with_input("Orbit Line Opacity", &op_opacity, 0.05f, 1.0f, "%.2f")) schematic_cfg.orbit_prediction_opacity = static_cast<double>(op_opacity);
			float op_thick = static_cast<float>(schematic_cfg.orbit_prediction_thickness);
			if (slider_float_with_input("Orbit Line Thickness", &op_thick, 0.5f, 6.0f, "%.1f")) schematic_cfg.orbit_prediction_thickness = static_cast<double>(op_thick);
			ImGui::Checkbox("Use Body Color For Predictions", &schematic_cfg.orbit_prediction_use_body_color);
			if (!schematic_cfg.orbit_prediction_use_body_color) {
				ImGui::ColorEdit4("Prediction Line Color", schematic_cfg.orbit_prediction_color.data());
			}
			ImGui::Checkbox("Show Uncertainty Band", &schematic_cfg.show_orbit_prediction_uncertainty);
			if (schematic_cfg.show_orbit_prediction_uncertainty) {
				float u_growth = static_cast<float>(schematic_cfg.orbit_prediction_uncertainty_growth);
				if (slider_float_with_input("Uncertainty Growth Rate", &u_growth, 0.0f, 0.5f, "%.4f")) schematic_cfg.orbit_prediction_uncertainty_growth = static_cast<double>(u_growth);
				float u_op = static_cast<float>(schematic_cfg.orbit_prediction_uncertainty_opacity);
				if (slider_float_with_input("Uncertainty Band Opacity", &u_op, 0.0f, 1.0f, "%.2f")) schematic_cfg.orbit_prediction_uncertainty_opacity = static_cast<double>(u_op);
			}
		}

		ImGui::Separator();
		render_group_title("Capture Studio Path Preview Harmony", ImVec4(0.45f, 0.9f, 0.7f, 1.0f));
		render_hint_text("Motion script camera paths from Capture Studio are automatically depth-sorted with bodies and horizons, curved across every projection, and rendered in both Ray-Traced and Schematic views.");
	}

	void render_vectors_and_fields_subtab(SchematicViewConfig& schematic_cfg) noexcept {
		ImGui::Checkbox("Show Vector Arrows", &schematic_cfg.show_vectors);
		if (schematic_cfg.show_vectors) {
			render_vector_style("Velocity Vector", schematic_cfg.vector_style(SchematicVectorKind::Velocity));
			render_vector_style("Total Force Vector", schematic_cfg.vector_style(SchematicVectorKind::TotalForce));
			render_vector_style("Spin Vector", schematic_cfg.vector_style(SchematicVectorKind::Spin));
			render_vector_style("Rotation Axis Vector (Surface)", schematic_cfg.vector_style(SchematicVectorKind::RotationAxis));
			render_vector_style("Orbital Angular Momentum Vector", schematic_cfg.vector_style(SchematicVectorKind::AngularMomentum));
		}

		ImGui::Separator();
		ImGui::Checkbox("Show Field Streamlines", &schematic_cfg.show_field_lines);
		if (schematic_cfg.show_field_lines) {
			auto& fl = schematic_cfg.field_lines;
			const char* seed_modes[] = {"Around Central Source", "Around All Sources", "Equatorial Inflow Ring"};
			int sm = static_cast<int>(fl.seed_mode);
			if (ImGui::Combo("Streamline Seed Mode", &sm, seed_modes, IM_ARRAYSIZE(seed_modes))) {
				fl.seed_mode = static_cast<SchematicFieldLineSeedMode>(sm);
			}
			const char* filters[] = {"Gravity Only", "Gravity + Dark Matter", "Electric Field", "Total Force"};
			int ff = static_cast<int>(fl.force_filter);
			if (ImGui::Combo("Force Field Filter", &ff, filters, IM_ARRAYSIZE(filters))) {
				fl.force_filter = static_cast<SchematicFieldLineForceFilter>(ff);
			}
			const char* c_modes[] = {"Uniform Color", "By Field Strength (Heatmap)"};
			int cm = static_cast<int>(fl.color_mode);
			if (ImGui::Combo("Field Line Coloring", &cm, c_modes, IM_ARRAYSIZE(c_modes))) {
				fl.color_mode = static_cast<SchematicFieldLineColorMode>(cm);
			}
			if (fl.color_mode == SchematicFieldLineColorMode::Uniform) {
				ImGui::ColorEdit4("Field Line Color", fl.uniform_color.data());
			}
			slider_int_with_input("Seed Line Count", &fl.line_count, 4, 200);
			slider_int_with_input("Integration Steps", &fl.steps_per_line, 8, 160);
			float step_sz = static_cast<float>(fl.step_size);
			if (slider_float_with_input("Step Size Factor", &step_sz, 0.05f, 2.0f, "%.2f")) fl.step_size = static_cast<double>(step_sz);
			float ext = static_cast<float>(fl.extent_scale);
			if (slider_float_with_input("Extent Scale", &ext, 2.0f, 200.0f, "%.1fx")) fl.extent_scale = static_cast<double>(ext);
			float op = static_cast<float>(fl.opacity);
			if (slider_float_with_input("Field Line Opacity", &op, 0.05f, 1.0f, "%.2f")) fl.opacity = static_cast<double>(op);
			slider_float_with_input("Line Thickness", &fl.thickness, 0.5f, 4.0f, "%.1f px");
			ImGui::Checkbox("Direction Arrows", &fl.inward_arrows);
			if (fl.inward_arrows) {
				slider_int_with_input("Arrow Step Interval", &fl.arrow_interval, 4, 48);
				slider_float_with_input("Arrow Size (px)", &fl.arrow_size_px, 2.0f, 14.0f, "%.1f");
			}
		}
	}

	void render_grid_and_indicators_subtab(Orchestrator::SimulationOrchestrator<1024>& orchestrator, SchematicViewConfig& schematic_cfg, SpatialReferenceConfig& spatial_cfg) noexcept {
		const auto& prefs = orchestrator.unit_preferences();
		const double length_scale = std::max(orchestrator.constants_engine().length_scale(), 1.0e-300);

		const auto size_mode_combo = [&](const char* label, SpatialSizeMode& mode) {
			int index = static_cast<int>(mode);
			static constexpr std::array<const char*, 2> names{"Automatic (Adapts To Camera Distance)", "Fixed"};
			if (ImGui::Combo(label, &index, names.data(), 2)) {
				mode = static_cast<SpatialSizeMode>(index);
			}
		};
		const auto length_slider = [&](const char* label, double& value, double minimum, double maximum, size_t log_slot) {
			double meters = value * length_scale;
			if (unit_aware_slider_double(label, &meters, minimum * length_scale, maximum * length_scale, UnitCategory::Distance, prefs, "%.4f", &spatial_log_modes_[log_slot])) {
				value = meters / length_scale;
			}
		};
		const auto line_style_ui = [&](const char* label, SpatialLineStyle& style) {
			ImGui::PushID(label);
			ImGui::Checkbox(label, &style.enabled);
			if (style.enabled) {
				ImGui::ColorEdit4("Color", style.color.data());
				slider_float_with_input("Thickness (px)", &style.thickness, 0.25f, 12.0f, "%.2f");
				slider_float_with_input("Opacity", &style.opacity, 0.0f, 1.0f, "%.2f");
			}
			ImGui::PopID();
		};

		if (ImGui::CollapsingHeader("Schematic Spherical Background Grid", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::Checkbox("Show Background Grid", &schematic_cfg.show_background_grid);
			if (schematic_cfg.show_background_grid) {
				float grid_opacity = static_cast<float>(schematic_cfg.grid_opacity);
				if (slider_float_with_input("Grid Opacity", &grid_opacity, 0.0f, 1.0f, "%.2f")) schematic_cfg.grid_opacity = static_cast<double>(grid_opacity);
				slider_int_with_input("Latitude Lines", &schematic_cfg.grid_latitude_lines, 1, 24);
				slider_int_with_input("Longitude Lines", &schematic_cfg.grid_longitude_lines, 1, 36);
				slider_int_with_input("Grid Segments", &schematic_cfg.grid_segments, 8, 128);
				float grid_scale = static_cast<float>(schematic_cfg.grid_radius_scale);
				if (slider_float_with_input("Grid Radius Scale", &grid_scale, 2.0f, 200.0f, "%.1fx")) schematic_cfg.grid_radius_scale = static_cast<double>(grid_scale);
				slider_float_with_input("Grid Line Thickness", &schematic_cfg.grid_thickness, 0.4f, 4.0f, "%.1f px");
				ImGui::ColorEdit4("Grid Major Color", schematic_cfg.grid_major_color.data());
				ImGui::ColorEdit4("Grid Minor Color", schematic_cfg.grid_minor_color.data());
			}
		}

		if (ImGui::CollapsingHeader("Spatial Reference Coordinate Axes & Ticks")) {
			static constexpr std::array<const char*, 3> names{"X Axis", "Y Axis", "Z Axis"};
			for (size_t i = 0; i < 3; ++i) {
				line_style_ui(names[i], spatial_cfg.axes[i]);
			}
			ImGui::Checkbox("Show Negative Half", &spatial_cfg.axes_show_negative);
			size_mode_combo("Axis Length Mode", spatial_cfg.axis_length_mode);
			if (spatial_cfg.axis_length_mode == SpatialSizeMode::Fixed) {
				length_slider("Axis Length", spatial_cfg.axis_length, 1.0e-3, 1.0e6, 1);
			}
			ImGui::Checkbox("Arrowheads", &spatial_cfg.axis_arrowheads);
			if (spatial_cfg.axis_arrowheads) {
				slider_float_with_input("Arrowhead Size (px)", &spatial_cfg.axis_arrow_size_px, 2.0f, 60.0f, "%.1f");
			}
			ImGui::Checkbox("Axis Name Labels", &spatial_cfg.axis_labels);
			ImGui::Separator();
			ImGui::Checkbox("Axis Ticks", &spatial_cfg.ticks_enabled);
			if (spatial_cfg.ticks_enabled) {
				size_mode_combo("Tick Spacing Mode", spatial_cfg.tick_spacing_mode);
				if (spatial_cfg.tick_spacing_mode == SpatialSizeMode::Fixed) {
					length_slider("Tick Spacing", spatial_cfg.tick_spacing, 1.0e-4, 1.0e5, 2);
				}
				slider_float_with_input("Tick Length (px)", &spatial_cfg.tick_length_px, 1.0f, 60.0f, "%.1f");
				slider_float_with_input("Tick Thickness (px)", &spatial_cfg.tick_thickness_px, 0.25f, 10.0f, "%.2f");
				ImGui::Checkbox("Tick Labels", &spatial_cfg.tick_labels);
				int interval = static_cast<int>(spatial_cfg.tick_label_interval);
				if (slider_int_with_input("Label Every N Ticks", &interval, 1, 20)) spatial_cfg.tick_label_interval = static_cast<uint32_t>(interval);
			}
		}

		if (ImGui::CollapsingHeader("Spatial Reference Grid Planes & Distance Rings")) {
			ImGui::Checkbox("XY Plane", &spatial_cfg.grid_planes[0]);
			ImGui::SameLine();
			ImGui::Checkbox("XZ Plane", &spatial_cfg.grid_planes[1]);
			ImGui::SameLine();
			ImGui::Checkbox("YZ Plane", &spatial_cfg.grid_planes[2]);
			size_mode_combo("Grid Spacing Mode", spatial_cfg.grid_spacing_mode);
			if (spatial_cfg.grid_spacing_mode == SpatialSizeMode::Fixed) {
				length_slider("Grid Spacing", spatial_cfg.grid_spacing, 1.0e-4, 1.0e5, 3);
			}
			size_mode_combo("Grid Extent Mode", spatial_cfg.grid_extent_mode);
			if (spatial_cfg.grid_extent_mode == SpatialSizeMode::Fixed) {
				length_slider("Grid Half Extent", spatial_cfg.grid_extent, 1.0e-3, 1.0e6, 4);
			}
			int major = static_cast<int>(spatial_cfg.grid_major_interval);
			if (slider_int_with_input("Major Line Every N Lines", &major, 1, 50)) spatial_cfg.grid_major_interval = static_cast<uint32_t>(major);
			line_style_ui("Minor Lines", spatial_cfg.grid_minor);
			line_style_ui("Major Lines", spatial_cfg.grid_major);
			ImGui::Checkbox("Radial Edge Fade", &spatial_cfg.grid_radial_fade);
			static constexpr std::array<const char*, 3> offset_labels{"XY Plane Offset (Z)", "XZ Plane Offset (Y)", "YZ Plane Offset (X)"};
			for (size_t i = 0; i < 3; ++i) {
				if (spatial_cfg.grid_planes[i]) {
					double meters = spatial_cfg.grid_plane_offsets[i] * length_scale;
					if (unit_aware_slider_double(offset_labels[i], &meters, -1.0e6 * length_scale, 1.0e6 * length_scale, UnitCategory::Distance, prefs, "%.4f")) {
						spatial_cfg.grid_plane_offsets[i] = meters / length_scale;
					}
				}
			}
			ImGui::Separator();
			ImGui::Checkbox("Enable Distance Rings", &spatial_cfg.rings_enabled);
			if (spatial_cfg.rings_enabled) {
				int plane = static_cast<int>(spatial_cfg.ring_plane);
				static constexpr std::array<const char*, 3> planes{"XY Plane", "XZ Plane", "YZ Plane"};
				if (ImGui::Combo("Ring Plane", &plane, planes.data(), 3)) spatial_cfg.ring_plane = static_cast<SpatialPlane>(plane);
				size_mode_combo("Ring Spacing Mode", spatial_cfg.ring_spacing_mode);
				if (spatial_cfg.ring_spacing_mode == SpatialSizeMode::Fixed) {
					length_slider("Ring Spacing", spatial_cfg.ring_spacing, 1.0e-4, 1.0e5, 2);
				}
				int rcount = static_cast<int>(spatial_cfg.ring_count);
				if (slider_int_with_input("Ring Count", &rcount, 1, 64)) spatial_cfg.ring_count = static_cast<uint32_t>(rcount);
				line_style_ui("Ring Lines", spatial_cfg.ring_style);
				ImGui::Checkbox("Ring Distance Labels", &spatial_cfg.ring_labels);
			}
		}

		if (ImGui::CollapsingHeader("Origin Marker & Screen Scale Bar")) {
			ImGui::Checkbox("Show Origin Marker", &spatial_cfg.origin_marker_enabled);
			if (spatial_cfg.origin_marker_enabled) {
				int shape = static_cast<int>(spatial_cfg.origin_marker_shape);
				static constexpr std::array<const char*, 4> shapes{"Cross", "Dot", "Diamond", "Ring"};
				if (ImGui::Combo("Marker Shape", &shape, shapes.data(), 4)) spatial_cfg.origin_marker_shape = static_cast<SpatialMarkerShape>(shape);
				slider_float_with_input("Marker Size (px)", &spatial_cfg.origin_marker_size_px, 2.0f, 80.0f, "%.1f");
				ImGui::ColorEdit4("Marker Color", spatial_cfg.origin_marker_color.data());
			}
			ImGui::Separator();
			ImGui::Checkbox("Show Scale Bar", &spatial_cfg.scale_bar_enabled);
			if (spatial_cfg.scale_bar_enabled) {
				int corner = static_cast<int>(spatial_cfg.scale_bar_corner);
				static constexpr std::array<const char*, 4> corners{"Top Left", "Top Right", "Bottom Left", "Bottom Right"};
				if (ImGui::Combo("Scale Bar Corner", &corner, corners.data(), 4)) spatial_cfg.scale_bar_corner = static_cast<SpatialCorner>(corner);
				slider_float_with_input("Margin (px)", &spatial_cfg.scale_bar_margin_px, 0.0f, 400.0f, "%.0f");
				slider_float_with_input("Target Length (px)", &spatial_cfg.scale_bar_target_px, 40.0f, 1200.0f, "%.0f");
				slider_float_with_input("Bar Thickness (px)", &spatial_cfg.scale_bar_thickness_px, 0.5f, 12.0f, "%.1f");
				ImGui::ColorEdit4("Bar Color", spatial_cfg.scale_bar_color.data());
				ImGui::Checkbox("Bar Label", &spatial_cfg.scale_bar_label);
			}
		}

		if (ImGui::CollapsingHeader("Off-Screen Indicators", ImGuiTreeNodeFlags_DefaultOpen)) {
			auto& offscreen = schematic_cfg.offscreen_indicator;
			ImGui::Checkbox("Enable Off-Screen Indicators", &offscreen.enabled);
			if (offscreen.enabled) {
				const char* shapes[] = {"Triangle", "Chevron", "Diamond", "Dot"};
				int shape_idx = static_cast<int>(offscreen.shape);
				if (ImGui::Combo("Indicator Shape", &shape_idx, shapes, IM_ARRAYSIZE(shapes))) offscreen.shape = static_cast<OffscreenIndicatorShape>(shape_idx);
				const char* color_sources[] = {"Fixed Color", "By Mass", "By Distance From Center", "By Speed", "By Temperature"};
				int color_idx = static_cast<int>(offscreen.color_source);
				if (ImGui::Combo("Color Source", &color_idx, color_sources, IM_ARRAYSIZE(color_sources))) offscreen.color_source = static_cast<OffscreenIndicatorColorSource>(color_idx);
				if (offscreen.color_source == OffscreenIndicatorColorSource::Fixed) {
					ImGui::ColorEdit4("Fixed Indicator Color", offscreen.fixed_color.data());
				}
				float base_size = static_cast<float>(offscreen.base_size_px);
				if (slider_float_with_input("Base Size (px)", &base_size, 2.0f, 40.0f, "%.1f")) offscreen.base_size_px = static_cast<double>(base_size);
				ImGui::Checkbox("Scale Size With Distance", &offscreen.scale_with_distance);
				if (offscreen.scale_with_distance) {
					float min_size = static_cast<float>(offscreen.min_size_px);
					if (slider_float_with_input("Min Size (px)", &min_size, 1.0f, 40.0f, "%.1f")) offscreen.min_size_px = static_cast<double>(min_size);
					float max_size = static_cast<float>(offscreen.max_size_px);
					if (slider_float_with_input("Max Size (px)", &max_size, 1.0f, 80.0f, "%.1f")) offscreen.max_size_px = static_cast<double>(max_size);
				}
				ImGui::Checkbox("Fade Opacity With Distance", &offscreen.fade_with_distance);
				if (offscreen.fade_with_distance) {
					float fade_ref = static_cast<float>(offscreen.fade_reference_distance);
					if (slider_float_with_input("Fade Reference Distance", &fade_ref, 1.0f, 2000.0f, "%.1f", &offscreen_fade_log_, 1.0f, 2000.0f)) offscreen.fade_reference_distance = static_cast<double>(fade_ref);
				}
				ImGui::Checkbox("Show Label", &offscreen.show_label);
				if (offscreen.show_label) {
					ImGui::SameLine();
					ImGui::Checkbox("Include Distance In Label", &offscreen.show_distance_in_label);
				}
				float edge_margin = static_cast<float>(offscreen.edge_margin_px);
				if (slider_float_with_input("Screen Edge Margin (px)", &edge_margin, 5.0f, 150.0f, "%.1f")) offscreen.edge_margin_px = static_cast<double>(edge_margin);
			}
		}

		spatial_cfg.sanitize();
	}

public:
	void render(
		Orchestrator::SimulationOrchestrator<1024>& orchestrator,
		SchematicViewConfig& schematic_cfg,
		SpatialReferenceConfig& spatial_cfg,
		IO::UserSettings* user_settings
	) noexcept {
		if (!restored_subtab_ && user_settings != nullptr) {
			restored_subtab_ = true;
			const auto it = user_settings->session_values.find("ui_schematic_active_tab");
			if (it != user_settings->session_values.end()) {
				active_subtab_ = std::clamp(static_cast<int>(std::strtol(it->second.c_str(), nullptr, 10)), 0, 8);
			}
		}

		ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.0f, 1.0f), "Schematic View & Spatial Reference Manager");
		render_hint_text("Configure non-lensed scientific projection, black hole geometry, bodies, dark matter halos, jets, light sources, trajectories, vectors, field streamlines, and 3D spatial reference.");
		ImGui::Separator();

		static constexpr std::array<const char*, 9> kSubtabNames{
			"General", "Black Holes", "Bodies", "Dark Matter", "Jets", "Light Sources", "Trajectories", "Vectors & Fields", "Grid & Indicators"
		};

		if (ImGui::BeginTabBar("SchematicManagerTabs")) {
			for (int i = 0; i < static_cast<int>(kSubtabNames.size()); ++i) {
				if (ImGui::BeginTabItem(kSubtabNames[static_cast<size_t>(i)])) {
					if (active_subtab_ != i) {
						active_subtab_ = i;
						if (user_settings != nullptr) {
							user_settings->session_values["ui_schematic_active_tab"] = std::to_string(i);
						}
					}
					switch (i) {
						case 0: render_general_subtab(orchestrator, schematic_cfg, spatial_cfg); break;
						case 1: render_black_holes_subtab(orchestrator, schematic_cfg); break;
						case 2: render_bodies_subtab(orchestrator, schematic_cfg); break;
						case 3: render_dark_matter_subtab(schematic_cfg); break;
						case 4: render_jets_subtab(orchestrator, schematic_cfg); break;
						case 5: render_light_sources_subtab(schematic_cfg); break;
						case 6: render_trajectories_subtab(schematic_cfg); break;
						case 7: render_vectors_and_fields_subtab(schematic_cfg); break;
						case 8: render_grid_and_indicators_subtab(orchestrator, schematic_cfg, spatial_cfg); break;
						default: break;
					}
					ImGui::EndTabItem();
				}
			}
			ImGui::EndTabBar();
		}
	}
};

}
