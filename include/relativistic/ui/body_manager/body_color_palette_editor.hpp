#pragma once

#include <imgui.h>
#include "relativistic/render/bodies/body_color_palette.hpp"
#include "relativistic/ui/utils/numeric_slider_utils.hpp"
#include "relativistic/ui/utils/panel_text_helpers.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <algorithm>
#include <cstdio>
#include <string>

namespace Relativistic::UI {

[[nodiscard]] inline bool render_body_color_palette_editor(
	Render::BodyColorPaletteConfig& pal,
	Render::BodySurfaceModsConfig& mods,
	uint32_t body_seed_hint = 42U
) noexcept {
	bool changed = false;

	render_group_title("Multi-Stop Color Palette & Gradient System", ImVec4(1.0f, 0.78f, 0.35f, 1.0f));
	if (ImGui::Checkbox("Enable Multi-Stop Color Palette", &pal.enabled)) {
		changed = true;
	}
	render_setting_tooltip("Activates a customizable multi-color palette with up to 16 weighted color stops, gradient mapping, pinned colors, and chromatic variation.");

	if (pal.enabled) {
		int mode_idx = static_cast<int>(pal.mapping_mode);
		if (ImGui::Combo("Palette Mapping Mode", &mode_idx, Render::kPaletteMappingModeNames.data(), static_cast<int>(Render::kPaletteMappingModeNames.size()))) {
			pal.mapping_mode = static_cast<Render::PaletteMappingMode>(mode_idx);
			changed = true;
		}
		render_setting_tooltip("Controls how the surface samples your weighted color stops: smooth gradients, hard quantized ratio bands, latitude zones, Voronoi plates, or biome elevation.");

		const ImVec2 bar_pos = ImGui::GetCursorScreenPos();
		const float bar_w = std::max(ImGui::GetContentRegionAvail().x, 120.0f);
		const float bar_h = 22.0f;
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float total_w = pal.total_active_weight();
		const bool stepped = (pal.mapping_mode == Render::PaletteMappingMode::SteppedBands || pal.mapping_mode == Render::PaletteMappingMode::VoronoiRegions);
		const int segments = 48;
		for (int s = 0; s < segments; ++s) {
			const float t0 = static_cast<float>(s) / static_cast<float>(segments);
			const float t1 = static_cast<float>(s + 1) / static_cast<float>(segments);
			const auto c0 = pal.sample_at(stepped ? (t0 + 0.5f / static_cast<float>(segments)) : t0);
			const auto c1 = pal.sample_at(stepped ? (t0 + 0.5f / static_cast<float>(segments)) : t1);
			const ImU32 col0 = IM_COL32(
				static_cast<int>(std::clamp(c0[0], 0.0f, 1.0f) * 255.0f),
				static_cast<int>(std::clamp(c0[1], 0.0f, 1.0f) * 255.0f),
				static_cast<int>(std::clamp(c0[2], 0.0f, 1.0f) * 255.0f),
				255
			);
			const ImU32 col1 = IM_COL32(
				static_cast<int>(std::clamp(c1[0], 0.0f, 1.0f) * 255.0f),
				static_cast<int>(std::clamp(c1[1], 0.0f, 1.0f) * 255.0f),
				static_cast<int>(std::clamp(c1[2], 0.0f, 1.0f) * 255.0f),
				255
			);
			dl->AddRectFilledMultiColor(
				ImVec2(bar_pos.x + t0 * bar_w, bar_pos.y),
				ImVec2(bar_pos.x + t1 * bar_w, bar_pos.y + bar_h),
				col0, col1, col1, col0
			);
		}
		float accum_pos = 0.0f;
		for (uint32_t i = 0; i < pal.stop_count; ++i) {
			if (!pal.stops[i].enabled) continue;
			accum_pos += std::max(pal.stops[i].weight, 0.01f) / total_w;
			if (accum_pos < 0.999f) {
				const float mx = bar_pos.x + accum_pos * bar_w;
				dl->AddLine(ImVec2(mx, bar_pos.y), ImVec2(mx, bar_pos.y + bar_h), IM_COL32(255, 255, 255, 160), 1.0f);
			}
		}
		dl->AddRect(bar_pos, ImVec2(bar_pos.x + bar_w, bar_pos.y + bar_h), IM_COL32(200, 200, 210, 200), 2.0f);
		ImGui::Dummy(ImVec2(bar_w, bar_h + 4.0f));

		if (ImGui::SmallButton("Earth Biomes")) { pal.apply_preset(0); changed = true; }
		ImGui::SameLine();
		if (ImGui::SmallButton("Volcanic Magma")) { pal.apply_preset(1); changed = true; }
		ImGui::SameLine();
		if (ImGui::SmallButton("Gas Giant")) { pal.apply_preset(2); changed = true; }
		ImGui::SameLine();
		if (ImGui::SmallButton("Cryo Cyan")) { pal.apply_preset(3); changed = true; }
		ImGui::SameLine();
		if (ImGui::SmallButton("Metallic Gold")) { pal.apply_preset(4); changed = true; }
		ImGui::SameLine();
		if (ImGui::SmallButton("Bioluminescent")) { pal.apply_preset(5); changed = true; }

		ImGui::Spacing();
		ImGui::TextDisabled("Color Stops: %u / %zu (Weights control exact proportional coverage)", pal.stop_count, Render::kMaxBodyPaletteStops);
		ImGui::BeginDisabled(pal.stop_count >= Render::kMaxBodyPaletteStops);
		if (ImGui::Button("+ Add Color Stop", ImVec2(140.0f, 22.0f))) {
			const auto& last = pal.stops[pal.stop_count - 1U].color;
			if (pal.add_stop({std::clamp(last[0] * 0.8f + 0.2f, 0.0f, 1.0f), std::clamp(last[1] * 0.7f + 0.15f, 0.0f, 1.0f), std::clamp(last[2] * 0.9f + 0.1f, 0.0f, 1.0f), 1.0f}, 1.0f, false)) {
				changed = true;
			}
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button("Equalize Weights", ImVec2(130.0f, 22.0f))) {
			pal.equalize_weights();
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Randomize Unlocked", ImVec2(150.0f, 22.0f))) {
			pal.randomize_unlocked(pal.seed * 1664525U + body_seed_hint + 1013904223U);
			changed = true;
		}
		render_setting_tooltip("Randomizes all unlocked color stops and their weights while keeping any pinned/locked colors intact.");

		int remove_idx = -1;
		int move_idx = -1;
		int move_dir = 0;
		for (uint32_t i = 0; i < pal.stop_count; ++i) {
			auto& st = pal.stops[i];
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::Checkbox("##En", &st.enabled)) changed = true;
			ImGui::SameLine();
			if (ImGui::ColorEdit3("##Col", st.color.data(), ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float)) {
				changed = true;
			}
			ImGui::SameLine();
			if (ImGui::Checkbox("Pin", &st.locked)) changed = true;
			render_setting_tooltip("Locks this color and weight so presets and randomization do not overwrite it.");
			ImGui::SameLine();
			const float pct = st.enabled ? (100.0f * std::max(st.weight, 0.01f) / total_w) : 0.0f;
			char w_fmt[32];
			std::snprintf(w_fmt, sizeof(w_fmt), "W: %%.2f (%.0f%%%%)", static_cast<double>(pct));
			ImGui::SetNextItemWidth(135.0f);
			if (ImGui::SliderFloat("##Weight", &st.weight, 0.05f, 10.0f, w_fmt)) {
				changed = true;
			}
			ImGui::SameLine();
			if (ImGui::ArrowButton("##Up", ImGuiDir_Up)) { move_idx = static_cast<int>(i); move_dir = -1; }
			ImGui::SameLine();
			if (ImGui::ArrowButton("##Dn", ImGuiDir_Down)) { move_idx = static_cast<int>(i); move_dir = 1; }
			ImGui::SameLine();
			ImGui::BeginDisabled(pal.stop_count <= 1U);
			if (ImGui::SmallButton("X")) { remove_idx = static_cast<int>(i); }
			ImGui::EndDisabled();
			ImGui::PopID();
		}
		if (move_idx >= 0) {
			changed = pal.move_stop(static_cast<uint32_t>(move_idx), move_dir) || changed;
		}
		if (remove_idx >= 0) {
			changed = pal.remove_stop(static_cast<uint32_t>(remove_idx)) || changed;
		}

		ImGui::Spacing();
		render_group_title("Palette Variation & Grading", ImVec4(0.85f, 0.65f, 1.0f, 1.0f));
		if (slider_float_with_input("Palette Pattern Scale", &pal.gradient_scale, 0.2f, 32.0f, "%.2f")) changed = true;
		if (slider_float_with_input("Palette Phase Offset", &pal.gradient_offset, -1.0f, 1.0f, "%.3f")) changed = true;
		if (slider_float_with_input("Blend With Base Surface", &pal.blend_with_base, 0.0f, 1.0f, "%.2f")) changed = true;
		if (slider_float_with_input("Hue Shift", &pal.hue_shift_deg, -180.0f, 180.0f, "%.1f deg")) changed = true;
		if (slider_float_with_input("Saturation Scale", &pal.saturation_scale, 0.0f, 3.0f, "%.2fx")) changed = true;
		if (slider_float_with_input("Brightness Scale", &pal.brightness_scale, 0.0f, 4.0f, "%.2fx")) changed = true;
		if (slider_float_with_input("Palette Contrast", &pal.contrast, 0.1f, 3.0f, "%.2fx")) changed = true;
		if (slider_float_with_input("Chromatic Jitter", &pal.color_jitter, 0.0f, 1.0f, "%.2f")) changed = true;
	}

	ImGui::Separator();
	render_group_title("Extended Surface Shader Modifiers", ImVec4(0.45f, 0.85f, 1.0f, 1.0f));
	if (slider_float_with_input("Domain Warp Amplitude", &mods.domain_warp_amp, 0.0f, 3.0f, "%.2f")) changed = true;
	render_setting_tooltip("Distorts surface noise coordinates with 3D turbulence for swirling tectonic, cloud, or magma flow patterns.");
	if (mods.domain_warp_amp > 1e-4f) {
		if (slider_float_with_input("Domain Warp Frequency", &mods.domain_warp_freq, 0.2f, 16.0f, "%.2f")) changed = true;
	}
	if (slider_float_with_input("Latitude / Longitude Anisotropy", &mods.latitude_anisotropy, 0.2f, 5.0f, "%.2fx")) changed = true;
	render_setting_tooltip("Stretches surface features along latitude vs longitude.");
	if (slider_float_with_input("Ocean Sea-Level Threshold", &mods.sea_level, -0.8f, 0.8f, "%.2f")) changed = true;
	render_setting_tooltip("Adjusts the ocean-to-continent elevation threshold in Procedural Noise mode.");
	if (slider_float_with_input("Fresnel Rim Highlight", &mods.fresnel_rim_strength, 0.0f, 4.0f, "%.2f")) changed = true;
	if (mods.fresnel_rim_strength > 1e-4f) {
		if (ImGui::ColorEdit3("Fresnel Rim Color", mods.fresnel_rim_color.data(), ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float)) changed = true;
	}
	if (slider_float_with_input("Subsurface Scattering Glow", &mods.subsurface_glow, 0.0f, 3.0f, "%.2f")) changed = true;

	pal.sanitize();
	mods.sanitize();
	return changed;
}

}
