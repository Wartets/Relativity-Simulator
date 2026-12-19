#pragma once

#include <imgui.h>
#include "relativistic/dynamics/complex_body_geometry.hpp"
#include "relativistic/dynamics/complex_mesh_builders.hpp"
#include "relativistic/dynamics/complex_shape_modifiers.hpp"
#include "relativistic/ui/body_manager/body_manager_context.hpp"
#include "relativistic/ui/utils/numeric_slider_utils.hpp"
#include "relativistic/ui/utils/panel_text_helpers.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <string>

namespace Relativistic::UI {

struct ComplexEditorUiState {
	int mesh_gen_preset{0};
	int mesh_resolution{20};
	float mesh_irregularity{0.28f};
	float mesh_crater_depth{0.18f};
	float mesh_lobe_sep{0.55f};
	float mesh_lobe_ratio{0.75f};
	float sf_m{4.0f};
	float sf_n1{1.2f};
	float sf_n2{1.0f};
	float sf_n3{1.0f};
	int knot_p{2};
	int knot_q{3};
	int crystal_count{8};
	int spike_freq{5};
	float spike_amp{0.32f};
	int monolith_tiers{5};
	float monolith_twist{0.8f};
	char import_buffer[2048]{};
	int import_format{0};
	std::string import_status{};
};

[[nodiscard]] inline bool render_complex_geometry_editor(
	Dynamics::ComplexBodyDefinition& def,
	Dynamics::ComplexShapeModifiers& mods,
	ComplexEditorUiState& ui,
	bool allow_disable_toggle = true
) noexcept {
	bool changed = false;

	if (allow_disable_toggle) {
		if (ImGui::Checkbox("Enable Complex 3D Geometry", &def.enabled)) {
			changed = true;
		}
		render_setting_tooltip("Enables procedural SDF raymarching or triangle mesh BVH raytracing for this body instead of a simple smooth ellipsoid.");
		if (!def.enabled) {
			return changed;
		}
	} else {
		def.enabled = true;
	}

	render_group_title("Shape Definition Source", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
	int src_idx = static_cast<int>(def.source_type);
	if (ImGui::Combo("Geometry Source", &src_idx, Dynamics::kComplexShapeSourceNames.data(), static_cast<int>(Dynamics::kComplexShapeSourceNames.size()))) {
		def.source_type = static_cast<Dynamics::ComplexShapeSourceType>(src_idx);
		if (def.source_type == Dynamics::ComplexShapeSourceType::TriangleMesh && def.mesh.empty()) {
			def.mesh = Dynamics::ComplexMeshData::generate_irregular_asteroid(static_cast<uint32_t>(ui.mesh_resolution), def.seed, def.displacement_amplitude, def.crater_depth);
		}
		changed = true;
	}
	render_setting_tooltip("Choose between an analytic/procedural SDF formula evaluated per ray step or an explicit triangle/point mesh accelerated by a BVH.");

	if (ImGui::InputFloat3("Triaxial Scale (X, Y, Z)", def.axis_scales.data(), "%.3f")) {
		changed = true;
	}
	render_setting_tooltip("Non-uniform axis scaling applied to the complex shape in body-local coordinates.");

	if (def.source_type == Dynamics::ComplexShapeSourceType::ProceduralFormula) {
		render_group_title("Procedural Formula Parameters", ImVec4(1.0f, 0.75f, 0.35f, 1.0f));
		int formula_idx = mods.use_extended_formula
			? static_cast<int>(mods.extended_formula)
			: static_cast<int>(def.formula);
		if (ImGui::Combo("Formula Model (24 Shapes)", &formula_idx, Dynamics::kExtendedComplexFormulaNames.data(), static_cast<int>(Dynamics::kExtendedComplexFormulaNames.size()))) {
			mods.use_extended_formula = true;
			mods.extended_formula = static_cast<Dynamics::ExtendedComplexFormula>(formula_idx);
			if (formula_idx < 8) {
				def.formula = static_cast<Dynamics::ProceduralShapeFormula>(formula_idx);
			}
			changed = true;
		}
		if (slider_float_with_input("Displacement Amplitude", &def.displacement_amplitude, 0.0f, 0.8f, "%.3f")) changed = true;
		if (slider_float_with_input("Noise / Feature Frequency", &def.noise_frequency, 0.25f, 24.0f, "%.2f")) changed = true;
		int oct = static_cast<int>(def.noise_octaves);
		if (ImGui::SliderInt("Fractal Octaves", &oct, 1, 6)) {
			def.noise_octaves = static_cast<uint32_t>(oct);
			changed = true;
		}
		if (slider_float_with_input("Surface Roughness", &def.roughness, 0.1f, 0.95f, "%.2f")) changed = true;
		if (def.formula == Dynamics::ProceduralShapeFormula::AsteroidIrregular || def.formula == Dynamics::ProceduralShapeFormula::CrateredPlanetesimal) {
			if (slider_float_with_input("Crater Density", &def.crater_density, 0.0f, 2.0f, "%.2f")) changed = true;
			if (slider_float_with_input("Crater Depth", &def.crater_depth, 0.0f, 0.6f, "%.3f")) changed = true;
		}
		if (slider_float_with_input("Sharpness / Exponent", &def.sharpness, 0.1f, 6.0f, "%.2f")) changed = true;
		if (slider_float_with_input("Secondary Shape Param", &def.secondary_param, 0.05f, 8.0f, "%.2f")) changed = true;
		if (slider_float_with_input("Tertiary Shape Param", &def.tertiary_param, 0.05f, 8.0f, "%.2f")) changed = true;
		if (slider_float_with_input("Quaternary Shape Param", &mods.quaternary_param, 0.05f, 8.0f, "%.2f")) changed = true;
		if (slider_float_with_input("Lobe Smooth Blend (k)", &mods.lobe_blend, 0.01f, 0.8f, "%.3f")) changed = true;
		int seed_i = static_cast<int>(def.seed);
		if (ImGui::InputInt("Shape Seed", &seed_i)) {
			def.seed = static_cast<uint32_t>(std::max(seed_i, 0));
			changed = true;
		}
	} else {
		render_group_title("Triangle & Point Mesh Builder / Importer", ImVec4(1.0f, 0.75f, 0.35f, 1.0f));
		ImGui::TextDisabled("Active Mesh: %zu vertices, %zu triangles (bounding r = %.3f)", def.mesh.vertices.size(), def.mesh.indices.size(), static_cast<double>(def.mesh.compute_bounding_radius()));

		const char* gen_presets[] = {
			"Irregular Asteroid Mesh", "Contact Binary Mesh", "3D Superformula Mesh", "Unit UV Sphere",
			"Torus Knot Mesh", "Crystalline Prism Cluster", "Spiky Starburst Mesh", "Tri-Lobe Asteroid Mesh", "Stepped Twisted Monolith"
		};
		ImGui::Combo("Mesh Generator Preset", &ui.mesh_gen_preset, gen_presets, IM_ARRAYSIZE(gen_presets));
		ImGui::SliderInt("Mesh Subdivision Resolution", &ui.mesh_resolution, 6, 48);
		if (ui.mesh_gen_preset == 0) {
			ImGui::SliderFloat("Irregularity", &ui.mesh_irregularity, 0.0f, 0.6f, "%.2f");
			ImGui::SliderFloat("Crater Depth", &ui.mesh_crater_depth, 0.0f, 0.4f, "%.2f");
		} else if (ui.mesh_gen_preset == 1) {
			ImGui::SliderFloat("Lobe Separation", &ui.mesh_lobe_sep, 0.25f, 0.95f, "%.2f");
			ImGui::SliderFloat("Lobe Ratio", &ui.mesh_lobe_ratio, 0.35f, 1.0f, "%.2f");
		} else if (ui.mesh_gen_preset == 2) {
			ImGui::SliderFloat("Symmetry Fold (m)", &ui.sf_m, 1.0f, 12.0f, "%.1f");
			ImGui::SliderFloat("n1", &ui.sf_n1, 0.2f, 6.0f, "%.2f");
			ImGui::SliderFloat("n2", &ui.sf_n2, 0.2f, 6.0f, "%.2f");
			ImGui::SliderFloat("n3", &ui.sf_n3, 0.2f, 6.0f, "%.2f");
		} else if (ui.mesh_gen_preset == 4) {
			ImGui::SliderInt("Knot P Turns", &ui.knot_p, 1, 7);
			ImGui::SliderInt("Knot Q Turns", &ui.knot_q, 1, 9);
		} else if (ui.mesh_gen_preset == 5) {
			ImGui::SliderInt("Crystal Count", &ui.crystal_count, 3, 24);
		} else if (ui.mesh_gen_preset == 6) {
			ImGui::SliderInt("Spike Frequency", &ui.spike_freq, 2, 16);
			ImGui::SliderFloat("Spike Amplitude", &ui.spike_amp, 0.05f, 0.6f, "%.2f");
		} else if (ui.mesh_gen_preset == 8) {
			ImGui::SliderInt("Monolith Tiers", &ui.monolith_tiers, 2, 12);
			ImGui::SliderFloat("Monolith Twist", &ui.monolith_twist, -3.14f, 3.14f, "%.2f rad");
		}
		if (ImGui::Button("Generate & Apply Mesh", ImVec2(-1.0f, 24.0f))) {
			const uint32_t res = static_cast<uint32_t>(std::clamp(ui.mesh_resolution, 6, 48));
			if (ui.mesh_gen_preset == 0) {
				def.mesh = Dynamics::ComplexMeshData::generate_irregular_asteroid(res, def.seed, ui.mesh_irregularity, ui.mesh_crater_depth);
			} else if (ui.mesh_gen_preset == 1) {
				def.mesh = Dynamics::ComplexMeshData::generate_contact_binary(res, ui.mesh_lobe_sep, ui.mesh_lobe_ratio);
			} else if (ui.mesh_gen_preset == 2) {
				def.mesh = Dynamics::ComplexMeshData::generate_superformula(res, ui.sf_m, ui.sf_n1, ui.sf_n2, ui.sf_n3);
			} else if (ui.mesh_gen_preset == 3) {
				def.mesh = Dynamics::ComplexMeshData::generate_uv_sphere(res, res * 2U);
			} else if (ui.mesh_gen_preset == 4) {
				def.mesh = Dynamics::ComplexMeshBuilders::generate_torus_knot(ui.knot_p, ui.knot_q, 0.65f, 0.16f, res * 2U, std::max(8U, res / 2U));
			} else if (ui.mesh_gen_preset == 5) {
				def.mesh = Dynamics::ComplexMeshBuilders::generate_crystalline_cluster(static_cast<uint32_t>(ui.crystal_count), def.seed);
			} else if (ui.mesh_gen_preset == 6) {
				def.mesh = Dynamics::ComplexMeshBuilders::generate_spiky_starburst(res, static_cast<uint32_t>(ui.spike_freq), ui.spike_amp, def.seed);
			} else if (ui.mesh_gen_preset == 7) {
				def.mesh = Dynamics::ComplexMeshBuilders::generate_tri_lobe_asteroid(res, def.seed);
			} else {
				def.mesh = Dynamics::ComplexMeshBuilders::generate_stepped_monolith(static_cast<uint32_t>(ui.monolith_tiers), ui.monolith_twist);
			}
			changed = true;
		}
		if (ImGui::Button("Bake Active Deformations Into Mesh", ImVec2(-1.0f, 22.0f))) {
			Dynamics::ComplexMeshBuilders::apply_mesh_deformations(def.mesh, mods);
			changed = true;
		}

		if (ImGui::TreeNode("Import OBJ Mesh / XYZ Point Cloud")) {
			const char* fmt_names[] = {"Wavefront OBJ (v / f)", "XYZ Point Cloud (x y z)"};
			ImGui::Combo("Input Format", &ui.import_format, fmt_names, IM_ARRAYSIZE(fmt_names));
			ImGui::InputTextMultiline("##MeshImportData", ui.import_buffer, sizeof(ui.import_buffer), ImVec2(-1.0f, 110.0f));
			if (ImGui::Button("Parse & Load Geometry", ImVec2(-1.0f, 24.0f))) {
				Dynamics::ComplexMeshData parsed = (ui.import_format == 0)
					? Dynamics::ComplexMeshData::parse_obj(ui.import_buffer)
					: Dynamics::ComplexMeshData::parse_point_cloud_xyz(ui.import_buffer, static_cast<uint32_t>(std::clamp(ui.mesh_resolution, 8, 48)));
				if (!parsed.empty()) {
					def.mesh = std::move(parsed);
					ui.import_status = "Loaded " + std::to_string(def.mesh.vertices.size()) + " vertices, " + std::to_string(def.mesh.indices.size()) + " triangles.";
					changed = true;
				} else {
					ui.import_status = "Failed to parse valid geometry from input.";
				}
			}
			if (!ui.import_status.empty()) {
				ImGui::TextDisabled("%s", ui.import_status.c_str());
			}
			ImGui::TreePop();
		}
	}

	ImGui::Separator();
	render_group_title("3D Deformation & Sculpting Stack", ImVec4(0.55f, 0.95f, 0.75f, 1.0f));
	auto deform_toggle = [&](const char* label, uint32_t flag) noexcept {
		bool en = (mods.deform_flags & flag) != 0U;
		if (ImGui::Checkbox(label, &en)) {
			if (en) mods.deform_flags |= flag;
			else mods.deform_flags &= ~flag;
			changed = true;
		}
	};
	deform_toggle("Twist", Dynamics::ComplexDeformFlags::TWIST);
	if ((mods.deform_flags & Dynamics::ComplexDeformFlags::TWIST) != 0U) {
		if (slider_float_with_input("Twist Angle/Z", &mods.twist, -12.0f, 12.0f, "%.2f")) changed = true;
	}
	deform_toggle("Axial Bend", Dynamics::ComplexDeformFlags::BEND);
	if ((mods.deform_flags & Dynamics::ComplexDeformFlags::BEND) != 0U) {
		if (slider_float_with_input("Bend Curvature", &mods.bend, -4.0f, 4.0f, "%.2f")) changed = true;
	}
	deform_toggle("Linear Taper", Dynamics::ComplexDeformFlags::TAPER);
	if ((mods.deform_flags & Dynamics::ComplexDeformFlags::TAPER) != 0U) {
		if (slider_float_with_input("Taper Factor", &mods.taper, -0.95f, 2.0f, "%.2f")) changed = true;
	}
	deform_toggle("Shear / Skew", Dynamics::ComplexDeformFlags::SHEAR);
	if ((mods.deform_flags & Dynamics::ComplexDeformFlags::SHEAR) != 0U) {
		if (slider_float_with_input("Shear XY", &mods.shear_xy, -2.0f, 2.0f, "%.2f")) changed = true;
		if (slider_float_with_input("Shear XZ", &mods.shear_xz, -2.0f, 2.0f, "%.2f")) changed = true;
	}
	deform_toggle("Radial Ripple", Dynamics::ComplexDeformFlags::RIPPLE);
	if ((mods.deform_flags & Dynamics::ComplexDeformFlags::RIPPLE) != 0U) {
		if (slider_float_with_input("Ripple Amplitude", &mods.ripple_amp, 0.0f, 0.5f, "%.3f")) changed = true;
		if (slider_float_with_input("Ripple Frequency", &mods.ripple_freq, 0.5f, 40.0f, "%.1f")) changed = true;
	}
	deform_toggle("Terraced Strata", Dynamics::ComplexDeformFlags::TERRACE);
	if ((mods.deform_flags & Dynamics::ComplexDeformFlags::TERRACE) != 0U) {
		if (slider_float_with_input("Terrace Steps", &mods.terrace_steps, 1.0f, 32.0f, "%.0f")) changed = true;
	}
	deform_toggle("3-Axis Asymmetry", Dynamics::ComplexDeformFlags::ASYMMETRY);
	if ((mods.deform_flags & Dynamics::ComplexDeformFlags::ASYMMETRY) != 0U) {
		if (slider_float_with_input("Asymmetry X", &mods.asym_x, -0.75f, 0.75f, "%.2f")) changed = true;
		if (slider_float_with_input("Asymmetry Y", &mods.asym_y, -0.75f, 0.75f, "%.2f")) changed = true;
		if (slider_float_with_input("Asymmetry Z", &mods.asym_z, -0.75f, 0.75f, "%.2f")) changed = true;
	}
	deform_toggle("Hollow Shell", Dynamics::ComplexDeformFlags::HOLLOW);
	if ((mods.deform_flags & Dynamics::ComplexDeformFlags::HOLLOW) != 0U) {
		if (slider_float_with_input("Shell Thickness", &mods.hollow_thickness, 0.02f, 0.9f, "%.2f")) changed = true;
	}
	deform_toggle("Voronoi Fracture", Dynamics::ComplexDeformFlags::FRACTURE);
	if ((mods.deform_flags & Dynamics::ComplexDeformFlags::FRACTURE) != 0U) {
		if (slider_float_with_input("Fracture Scale", &mods.fracture_scale, 0.5f, 24.0f, "%.2f")) changed = true;
		if (slider_float_with_input("Fracture Depth", &mods.fracture_depth, 0.0f, 0.6f, "%.3f")) changed = true;
	}
	deform_toggle("Domain Turbulence Warp", Dynamics::ComplexDeformFlags::DOMAIN_WARP);
	if ((mods.deform_flags & Dynamics::ComplexDeformFlags::DOMAIN_WARP) != 0U) {
		if (slider_float_with_input("Warp Amplitude", &mods.warp_amp, 0.0f, 1.5f, "%.2f")) changed = true;
		if (slider_float_with_input("Warp Frequency", &mods.warp_freq, 0.25f, 16.0f, "%.2f")) changed = true;
	}
	deform_toggle("Octant Symmetry Fold", Dynamics::ComplexDeformFlags::SYMMETRY_FOLD);
	if (mods.deform_flags != 0U && ImGui::SmallButton("Reset All Deformations")) {
		mods.deform_flags = 0U;
		changed = true;
	}

	render_hint_text("Complex 3D raymarching quality, LOD thresholds, and shadow settings are configured globally in Performance Settings -> Traversal & Acceleration.");

	def.sanitize();
	mods.sanitize();
	return changed;
}

}
