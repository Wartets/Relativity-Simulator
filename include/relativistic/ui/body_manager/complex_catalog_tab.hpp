#pragma once

#include <imgui.h>
#include "relativistic/ui/body_manager/body_manager_context.hpp"
#include "relativistic/ui/body_manager/body_property_editor.hpp"
#include "relativistic/ui/body_manager/complex_geometry_editor.hpp"
#include "relativistic/ui/utils/panel_text_helpers.hpp"
#include "relativistic/ui/utils/split_pane_layout.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <algorithm>
#include <cctype>
#include <mutex>
#include <string>
#include <vector>

namespace Relativistic::UI {

class ComplexCatalogTab {
private:
	SplitPaneState split_{300.0f, 300.0f, 0.0f};
	BodyEditorViewState view_{};
	ComplexEditorUiState complex_ui_{};
	char search_[64]{};
	int selected_id_{-1};

public:
	void select_body(int id) noexcept {
		selected_id_ = id;
	}

	void render(BodyManagerContext& ctx) noexcept {
		auto& sys = ctx.orchestrator().nbody_system();
		std::lock_guard<std::recursive_mutex> lock(sys.bodies_mutex());
		auto bodies = sys.bodies();

		std::vector<Dynamics::PostNewtonianBody*> complex_list;
		std::string needle = search_;
		std::transform(needle.begin(), needle.end(), needle.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

		for (auto& b : bodies) {
			if (b.is_spacetime_source || !ctx.orchestrator().complex_bodies().has(b.id)) continue;
			if (!needle.empty()) {
				std::string name = BodyManagerContext::display_name(b);
				std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				if (name.find(needle) == std::string::npos && std::to_string(b.id).find(needle) == std::string::npos) {
					continue;
				}
			}
			complex_list.push_back(&b);
		}

		const float font = ImGui::GetFontSize();
		split_pane_begin_primary("ComplexCatalogList", split_, font * 15.0f, font * 26.0f);
		ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.7f, 1.0f), "Complex 3D Bodies: %zu", complex_list.size());
		ImGui::SetNextItemWidth(-1.0f);
		ImGui::InputTextWithHint("##ComplexSearch", "Filter complex 3D bodies...", search_, sizeof(search_));
		ImGui::Separator();

		if (complex_list.empty()) {
			render_hint_text("No complex 3D bodies exist yet. Create irregular asteroids, contact binaries, or custom meshes in the Create Complex 3D tab.");
			if (ImGui::Button("Open Create Complex 3D Tab", ImVec2(-1.0f, 26.0f))) {
				ctx.request_tab(BodyManagerTab::ComplexCreation);
			}
		} else {
			ImGui::BeginChild("##ComplexRows", ImVec2(0.0f, 0.0f), false);
			for (auto* b : complex_list) {
				const int id = static_cast<int>(b->id);
				const auto def = ctx.orchestrator().complex_bodies().get(b->id);
				const char* kind_tag = (def.source_type == Dynamics::ComplexShapeSourceType::TriangleMesh) ? "[Mesh]" : "[SDF]";
				const std::string label = BodyManagerContext::display_name(*b) + " " + kind_tag + " #" + std::to_string(b->id);
				if (ImGui::Selectable(label.c_str(), selected_id_ == id)) {
					selected_id_ = id;
					ctx.select_object(id);
				}
			}
			ImGui::EndChild();
		}
		split_pane_end_primary(split_);

		split_pane_begin_secondary("ComplexCatalogDetail", split_);
		Dynamics::PostNewtonianBody* active_body = nullptr;
		for (auto* b : complex_list) {
			if (static_cast<int>(b->id) == selected_id_) {
				active_body = b;
				break;
			}
		}
		if (active_body == nullptr && !complex_list.empty()) {
			active_body = complex_list.front();
			selected_id_ = static_cast<int>(active_body->id);
		}

		if (active_body != nullptr) {
			const uint32_t body_id = active_body->id;
			ImGui::PushID(static_cast<int>(body_id));
			ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.7f, 1.0f), "%s (#%u)", BodyManagerContext::display_name(*active_body).c_str(), body_id);

			if (ImGui::Button("Look At", ImVec2(75.0f, 24.0f))) ctx.look_at(active_body->position);
			ImGui::SameLine();
			bool tracking = ctx.is_tracking(static_cast<int>(body_id));
			if (ImGui::Checkbox("Track", &tracking)) ctx.set_tracking(static_cast<int>(body_id), tracking);
			ImGui::SameLine();
			if (ImGui::Button("Duplicate", ImVec2(80.0f, 24.0f))) {
				Dynamics::PostNewtonianBody clone = *active_body;
				clone.position[0] += std::max(clone.radius, 1e-6) * 4.0;
				const auto layers = ctx.orchestrator().surface_layers().get(body_id);
				const auto ext = ctx.orchestrator().extended_physics().get(body_id);
				const auto cdef = ctx.orchestrator().complex_bodies().get(body_id);
				const auto cmods = ctx.orchestrator().complex_modifiers().get(body_id);
				const auto pal = ctx.orchestrator().color_palettes().get_palette(body_id);
				const auto smods = ctx.orchestrator().color_palettes().get_surface_mods(body_id);
				clone.set_name(ctx.unique_name(active_body->name_view()));
				const uint32_t new_id = ctx.spawn_body(clone, layers, ext);
				ctx.orchestrator().complex_bodies().set(new_id, cdef);
				ctx.orchestrator().complex_modifiers().set(new_id, cmods);
				ctx.orchestrator().color_palettes().set_palette(new_id, pal);
				ctx.orchestrator().color_palettes().set_surface_mods(new_id, smods);
				selected_id_ = static_cast<int>(new_id);
			}
			ImGui::SameLine();
			if (ImGui::Button("Delete", ImVec2(70.0f, 24.0f))) {
				ctx.remove_body_by_id(body_id);
				selected_id_ = -1;
				ImGui::PopID();
				split_pane_end_secondary();
				return;
			}
			ImGui::Separator();

			if (ImGui::CollapsingHeader("Complex 3D Geometry, Deformations & LOD###ComplexGeomSec", ImGuiTreeNodeFlags_DefaultOpen)) {
				auto def = ctx.orchestrator().complex_bodies().get(body_id);
				auto cmods = ctx.orchestrator().complex_modifiers().get(body_id);
				if (render_complex_geometry_editor(def, cmods, complex_ui_, true)) {
					ctx.orchestrator().complex_bodies().set(body_id, def);
					ctx.orchestrator().complex_modifiers().set(body_id, cmods);
					active_body->geometry_model = def.enabled
						? ((def.source_type == Dynamics::ComplexShapeSourceType::TriangleMesh)
							? Dynamics::Body3DGeometryModel::Mesh
							: Dynamics::Body3DGeometryModel::ProceduralComplex)
						: Dynamics::Body3DGeometryModel::OblateSpheroid;
					ctx.orchestrator().notify_state_changed();
				}
			}

			Dynamics::BodySurfaceLayerSet layers = ctx.orchestrator().surface_layers().get(body_id);
			Render::BodyExtendedPhysicsConfig ext = ctx.orchestrator().extended_physics().get(body_id);
			const BodyEditResult edit = render_body_editor(ctx, *active_body, &layers, view_, BodyEditorSection::Complete, &ext);
			if (edit.layers_changed) ctx.orchestrator().surface_layers().set(body_id, layers);
			if (edit.body_changed) {
				ctx.orchestrator().refresh_body_extended_physics(*active_body, ext);
				ctx.orchestrator().extended_physics().set(body_id, ext);
			}
			if (edit.body_changed || edit.layers_changed) {
				sys.update_accelerations();
				ctx.orchestrator().notify_state_changed();
			}
			ImGui::PopID();
		} else {
			render_hint_text("Select a complex 3D body from the list to inspect or edit its geometry, LOD, and surface texturing.");
		}
		split_pane_end_secondary();
	}
};

}
