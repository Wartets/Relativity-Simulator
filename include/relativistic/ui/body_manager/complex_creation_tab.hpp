#pragma once

#include <imgui.h>
#include "relativistic/ui/body_manager/body_manager_context.hpp"
#include "relativistic/ui/body_manager/body_property_editor.hpp"
#include "relativistic/ui/body_manager/complex_geometry_editor.hpp"
#include "relativistic/ui/utils/panel_text_helpers.hpp"
#include "relativistic/ui/utils/split_pane_layout.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace Relativistic::UI {

class ComplexCreationTab {
private:
	Dynamics::PostNewtonianBody draft_{};
	Dynamics::BodySurfaceLayerSet layers_{};
	Render::BodyExtendedPhysicsConfig ext_{};
	Dynamics::ComplexBodyDefinition complex_def_{};
	Dynamics::ComplexShapeModifiers complex_mods_{};
	BodyEditorViewState view_{};
	ComplexEditorUiState complex_ui_{};
	SplitPaneState split_{320.0f, 320.0f, 0.0f};
	int preset_index_{0};
	uint32_t last_spawned_id_{0};
	std::string last_spawned_name_{};
	bool spawn_notice_{false};

	void apply_complex_preset(BodyManagerContext& ctx, int idx) noexcept {
		const double central_m = std::max(ctx.orchestrator().parameters().mass, 1.0);
		draft_ = Dynamics::PostNewtonianBody{};
		layers_ = Dynamics::BodySurfaceLayerSet{};
		ext_ = Render::BodyExtendedPhysicsConfig{};
		complex_def_ = Dynamics::ComplexBodyDefinition{};
		complex_mods_ = Dynamics::ComplexShapeModifiers{};
		complex_def_.enabled = true;

		draft_.mass = central_m * 1e-8;
		draft_.radius = std::max(central_m * 0.25, 0.25);
		draft_.reference_radius = draft_.radius;
		const double orbit_r = central_m * ctx.sample_uniform(14.0, 45.0);
		const double phi = ctx.sample_uniform(0.0, 2.0 * std::numbers::pi);
		draft_.position = {orbit_r * std::cos(phi), orbit_r * std::sin(phi), 0.0};
		draft_.velocity = ctx.compute_circular_orbit_velocity(draft_.position, central_m);
		apply_body_appearance_preset(draft_, Dynamics::Body3DPreset::Asteroid);
		apply_body_material_preset(draft_, Dynamics::Body3DPreset::Asteroid);

		switch (idx) {
			case 0:
				complex_def_.source_type = Dynamics::ComplexShapeSourceType::ProceduralFormula;
				complex_def_.formula = Dynamics::ProceduralShapeFormula::AsteroidIrregular;
				complex_def_.axis_scales = {1.15f, 0.85f, 0.68f};
				complex_def_.displacement_amplitude = 0.30f;
				complex_def_.noise_frequency = 2.6f;
				complex_def_.crater_depth = 0.22f;
				draft_.set_name(ctx.unique_name("Silicate Asteroid"));
				break;
			case 1:
				complex_def_.source_type = Dynamics::ComplexShapeSourceType::ProceduralFormula;
				complex_def_.formula = Dynamics::ProceduralShapeFormula::ContactBinary;
				complex_def_.axis_scales = {1.25f, 0.72f, 0.68f};
				complex_def_.secondary_param = 0.55f;
				complex_def_.tertiary_param = 0.72f;
				complex_def_.displacement_amplitude = 0.14f;
				draft_.surface_texture_mode = Dynamics::Body3DSurfaceTextureMode::IcyCracked;
				draft_.color = {0.58f, 0.54f, 0.50f, 1.0f};
				draft_.set_name(ctx.unique_name("Contact Binary Comet"));
				break;
			case 2:
				complex_def_.source_type = Dynamics::ComplexShapeSourceType::ProceduralFormula;
				complex_def_.formula = Dynamics::ProceduralShapeFormula::CrateredPlanetesimal;
				complex_def_.axis_scales = {1.02f, 0.94f, 0.88f};
				complex_def_.crater_density = 1.1f;
				complex_def_.crater_depth = 0.26f;
				draft_.surface_texture_mode = Dynamics::Body3DSurfaceTextureMode::CrateredTerrestrial;
				draft_.set_name(ctx.unique_name("Cratered Moonlet"));
				break;
			case 3:
				complex_def_.source_type = Dynamics::ComplexShapeSourceType::ProceduralFormula;
				complex_def_.formula = Dynamics::ProceduralShapeFormula::CrystallineFacet;
				complex_def_.axis_scales = {0.9f, 0.8f, 1.3f};
				complex_def_.displacement_amplitude = 0.36f;
				complex_def_.sharpness = 2.2f;
				draft_.surface_texture_mode = Dynamics::Body3DSurfaceTextureMode::MarbledStone;
				draft_.color = {0.45f, 0.62f, 0.78f, 1.0f};
				draft_.set_name(ctx.unique_name("Crystalline Shard"));
				break;
			case 4:
				complex_def_.source_type = Dynamics::ComplexShapeSourceType::ProceduralFormula;
				complex_def_.formula = Dynamics::ProceduralShapeFormula::Supershape3D;
				complex_def_.axis_scales = {1.0f, 1.0f, 1.0f};
				complex_def_.secondary_param = 1.5f;
				complex_def_.sharpness = 1.2f;
				draft_.surface_texture_mode = Dynamics::Body3DSurfaceTextureMode::VolcanicMagma;
				draft_.set_name(ctx.unique_name("Supershape Artifact"));
				break;
			case 5:
			default:
				complex_def_.source_type = Dynamics::ComplexShapeSourceType::TriangleMesh;
				complex_def_.mesh = Dynamics::ComplexMeshData::generate_irregular_asteroid(20U, static_cast<uint32_t>(ctx.random_int(1, 99999)), 0.28f, 0.18f);
				draft_.set_name(ctx.unique_name("Mesh Asteroid"));
				break;
		}
		draft_.geometry_model = (complex_def_.source_type == Dynamics::ComplexShapeSourceType::TriangleMesh)
			? Dynamics::Body3DGeometryModel::Mesh
			: Dynamics::Body3DGeometryModel::ProceduralComplex;
		complex_def_.seed = static_cast<uint32_t>(ctx.random_int(1, 100000));
		complex_def_.max_raymarch_steps = 24U;
		complex_def_.sanitize();
	}

public:
	void reset_draft(BodyManagerContext& ctx) noexcept {
		apply_complex_preset(ctx, preset_index_);
	}

	void render(BodyManagerContext& ctx) noexcept {
		if (!complex_def_.enabled) {
			reset_draft(ctx);
		}
		const float font = ImGui::GetFontSize();
		split_pane_begin_primary("ComplexCreationSetup", split_, font * 16.0f, font * 28.0f);

		ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.7f, 1.0f), "Complex 3D Object Draft");
		render_hint_text("Create irregular asteroids, contact binaries, crystalline shards, or custom triangle/point meshes with full LOD and surface texturing.");

		const char* preset_names[] = {
			"Irregular Silicate Asteroid (SDF)",
			"Contact Binary Comet (SDF)",
			"Cratered Planetesimal (SDF)",
			"Crystalline Faceted Shard (SDF)",
			"3D Supershape Artifact (SDF)",
			"Irregular Asteroid (Triangle Mesh)"
		};
		ImGui::SetNextItemWidth(-1.0f);
		if (ImGui::Combo("##ComplexPresetCombo", &preset_index_, preset_names, IM_ARRAYSIZE(preset_names))) {
			apply_complex_preset(ctx, preset_index_);
		}
		if (ImGui::Button("Randomize Complex Shape", ImVec2(-1.0f, 24.0f))) {
			apply_complex_preset(ctx, preset_index_);
		}

		ImGui::Separator();
		render_group_title("Spawn", ImVec4(0.4f, 0.9f, 0.6f, 1.0f));
		if (ImGui::Button("Spawn Complex 3D Body", ImVec2(-1.0f, 32.0f))) {
			draft_.geometry_model = (complex_def_.source_type == Dynamics::ComplexShapeSourceType::TriangleMesh)
				? Dynamics::Body3DGeometryModel::Mesh
				: Dynamics::Body3DGeometryModel::ProceduralComplex;
			const uint32_t new_id = ctx.spawn_body(draft_, layers_, ext_);
			ctx.orchestrator().complex_bodies().set(new_id, complex_def_);
			ctx.orchestrator().complex_modifiers().set(new_id, complex_mods_);
			ctx.orchestrator().notify_state_changed();
			last_spawned_id_ = new_id;
			last_spawned_name_ = BodyManagerContext::display_name(draft_);
			spawn_notice_ = true;
			ctx.select_object(static_cast<int>(new_id));
			draft_.set_name(ctx.unique_name(draft_.name_view()));
		}

		if (spawn_notice_) {
			ImGui::Spacing();
			render_wrapped_colored_text(ImVec4(0.25f, 0.95f, 0.5f, 1.0f), ("Spawned: " + last_spawned_name_ + " (#" + std::to_string(last_spawned_id_) + ")").c_str());
			if (ImGui::SmallButton("Inspect in Complex Catalog")) {
				ctx.request_tab(BodyManagerTab::ComplexCatalog);
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("Look At##ComplexSpawn")) {
				const auto* b = ctx.find_body(last_spawned_id_);
				if (b != nullptr) ctx.look_at(b->position);
			}
		}

		split_pane_end_primary(split_);

		split_pane_begin_secondary("ComplexCreationEditor", split_);
		ImGui::PushID("ComplexCreationEditor");
		if (ImGui::CollapsingHeader("Complex 3D Shape, Deformations, Mesh & LOD###CreateComplexSec", ImGuiTreeNodeFlags_DefaultOpen)) {
			if (render_complex_geometry_editor(complex_def_, complex_mods_, complex_ui_, false)) {
				draft_.geometry_model = (complex_def_.source_type == Dynamics::ComplexShapeSourceType::TriangleMesh)
					? Dynamics::Body3DGeometryModel::Mesh
					: Dynamics::Body3DGeometryModel::ProceduralComplex;
			}
		}
		static_cast<void>(render_body_editor(ctx, draft_, &layers_, view_, BodyEditorSection::ObjectCreation, &ext_));
		ImGui::PopID();
		split_pane_end_secondary();
	}
};

}
