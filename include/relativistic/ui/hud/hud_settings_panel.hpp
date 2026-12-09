#pragma once

#include "relativistic/orchestrator/command.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/ui/hud/hud_element_registry.hpp"
#include "relativistic/ui/hud/hud_layout_config.hpp"
#include "relativistic/ui/input/gamepad_input.hpp"
#include "relativistic/ui/input/input_actions.hpp"
#include "relativistic/ui/utils/coordinate_aware_widgets.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <imgui.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace Relativistic::UI {

namespace HudPanelDetail {

[[nodiscard]] inline std::string to_lower_copy(std::string_view input) {
	std::string out;
	out.reserve(input.size());
	for (unsigned char c : input) {
		out.push_back(static_cast<char>(std::tolower(c)));
	}
	return out;
}

inline void render_color_rule_editor(const char* label, HudColorRule& rule) noexcept {
	static constexpr const char* kComparisonNames[] = {"Above Threshold", "Below Threshold"};
	if (ImGui::TreeNode(label)) {
		ImGui::Checkbox("Enable Rule", &rule.enabled);
		if (rule.enabled) {
			int cmp_idx = static_cast<int>(rule.comparison);
			if (ImGui::Combo("Trigger When Value Is", &cmp_idx, kComparisonNames, IM_ARRAYSIZE(kComparisonNames))) {
				rule.comparison = static_cast<HudColorRuleComparison>(cmp_idx);
			}
			double threshold = rule.threshold;
			if (ImGui::InputDouble("Threshold", &threshold, 0.1, 1.0, "%.3f")) {
				rule.threshold = threshold;
			}
			ImGui::ColorEdit4("Rule Color", rule.color.data());
		}
		ImGui::TreePop();
	}
}

inline void render_single_hud_element(HudElementId id, HudLayoutConfig& hud_layout) noexcept {
	static constexpr const char* kAnchorNames[] = {"Top Left", "Top Right", "Bottom Left", "Bottom Right", "Top Center", "Bottom Center"};
	static constexpr const char* kDisplayModeNames[] = {"Compact", "Standard", "Extended"};

	const auto& meta = hud_element_metadata(id);
	auto& elem = hud_layout.element(id);

	ImGui::PushID(static_cast<int>(id));
	const std::string header_id = std::string(hud_element_name(id)) + "###hud_elem_header";
	const bool header_open = ImGui::CollapsingHeader(header_id.c_str());
	if (!elem.enabled) {
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "(disabled)");
	}
	if (header_open) {
		ImGui::TextDisabled("%s", meta.description);
		ImGui::Checkbox("Enabled", &elem.enabled);

		int anchor_idx = static_cast<int>(elem.anchor);
		if (ImGui::Combo("Anchor Corner", &anchor_idx, kAnchorNames, IM_ARRAYSIZE(kAnchorNames))) {
			elem.anchor = static_cast<HudAnchor>(anchor_idx);
		}

		if (hud_layout.auto_arrange_enabled && meta.supports_draw_priority) {
			ImGui::DragFloat("Fine Nudge X", &elem.nudge_x, 1.0f, -400.0f, 400.0f, "%.0f px");
			ImGui::DragFloat("Fine Nudge Y", &elem.nudge_y, 1.0f, -400.0f, 400.0f, "%.0f px");
		} else {
			ImGui::DragFloat("Offset X", &elem.offset_x, 1.0f, 0.0f, 2400.0f, "%.0f px");
			ImGui::DragFloat("Offset Y", &elem.offset_y, 1.0f, 0.0f, 2400.0f, "%.0f px");
		}

		ImGui::BeginDisabled(!meta.supports_scale);
		ImGui::SliderFloat("Text Scale", &elem.scale, 0.5f, 3.0f, "%.2fx");
		ImGui::EndDisabled();
		if (!meta.supports_scale) {
			render_setting_tooltip("Not applicable to this element.");
		}

		ImGui::BeginDisabled(!meta.supports_text_color);
		ImGui::ColorEdit4("Text Color", elem.text_color.data());
		ImGui::EndDisabled();
		if (!meta.supports_text_color) {
			render_setting_tooltip("Not applicable to this element.");
		}

		ImGui::BeginDisabled(!meta.supports_background);
		ImGui::Checkbox("Show Background Panel", &elem.show_background);
		if (elem.show_background && meta.supports_background) {
			ImGui::SliderFloat("Background Opacity", &elem.background_opacity, 0.0f, 1.0f, "%.2f");
		}
		ImGui::EndDisabled();
		if (!meta.supports_background) {
			render_setting_tooltip("Not applicable to this element.");
		}

		ImGui::BeginDisabled(!meta.supports_display_mode);
		int display_mode_idx = static_cast<int>(elem.display_mode);
		if (ImGui::Combo("Display Format", &display_mode_idx, kDisplayModeNames, IM_ARRAYSIZE(kDisplayModeNames))) {
			elem.display_mode = static_cast<HudDisplayMode>(display_mode_idx);
		}
		ImGui::EndDisabled();
		render_setting_tooltip(meta.supports_display_mode
			? "Compact shows the minimal essential value, Standard shows the default readout, Extended shows the full breakdown with additional derived figures."
			: "This element has a fixed layout and does not use display format modes.");

		ImGui::BeginDisabled(!meta.supports_decimal_precision);
		ImGui::SliderInt("Decimal Precision", &elem.decimal_precision, 0, 6);
		ImGui::EndDisabled();
		render_setting_tooltip(meta.supports_decimal_precision
			? "Number of decimal digits shown for numeric readouts belonging to this element."
			: "This element does not display floating-point numbers.");

		ImGui::BeginDisabled(!meta.supports_show_label);
		ImGui::Checkbox("Show Descriptive Label", &elem.show_label);
		ImGui::EndDisabled();
		if (!meta.supports_show_label) {
			render_setting_tooltip("Not applicable to this element.");
		}

		ImGui::BeginDisabled(!meta.supports_horizontal_layout);
		ImGui::Checkbox("Lay Out Lines Horizontally", &elem.horizontal_layout);
		ImGui::EndDisabled();
		render_setting_tooltip(meta.supports_horizontal_layout
			? "Arranges entries side by side instead of stacked vertically."
			: "Only available for multi-line HUD elements.");

		ImGui::BeginDisabled(!meta.supports_draw_priority);
		ImGui::InputInt("Draw Priority", &elem.draw_priority);
		ImGui::SameLine();
		if (ImGui::SmallButton("Move Earlier")) {
			elem.draw_priority += 1;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Move Later")) {
			elem.draw_priority -= 1;
		}
		ImGui::EndDisabled();
		render_setting_tooltip(meta.supports_draw_priority
			? "Elements with a higher priority are placed first in the automatic stacked layout."
			: "This element is positioned independently and does not participate in stacked auto-layout.");

		ImGui::BeginDisabled(!meta.supports_refresh_interval);
		ImGui::SliderFloat("Refresh Interval", &elem.refresh_interval_seconds, 0.0f, 5.0f, "%.2f s");
		ImGui::EndDisabled();
		render_setting_tooltip(meta.supports_refresh_interval
			? "Minimum time between visual updates for this element. Zero updates every frame."
			: "This element updates continuously in real time.");

		if (meta.supports_dynamic_color) {
			render_color_rule_editor("Dynamic Warning Color Rule", elem.warning_rule);
			render_color_rule_editor("Dynamic Critical Color Rule", elem.critical_rule);
			render_setting_tooltip("Critical takes precedence over Warning when both trigger.");
		}

		if (id == HudElementId::LoadingIndicator) {
			auto& li = hud_layout.loading_indicator;
			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.45f, 0.85f, 1.0f, 1.0f), "LOADING INDICATOR & PROGRESS BAR:");
			ImGui::Checkbox("Show Spinner Arc", &li.show_spinner);
			ImGui::Checkbox("Show Render Progress Bar", &li.show_progress_bar);
			ImGui::Checkbox("Show Percentage", &li.show_percentage);
			ImGui::Checkbox("Show Elapsed Time", &li.show_elapsed_time);
			if (li.show_spinner) {
				ImGui::SliderFloat("Spinner Radius", &li.spinner_radius, 6.0f, 32.0f, "%.0f px");
			}
			if (li.show_progress_bar) {
				ImGui::SliderFloat("Progress Bar Height", &li.bar_height, 2.0f, 12.0f, "%.0f px");
				ImGui::ColorEdit4("Progress Accent Color", li.accent_color.data());
				ImGui::ColorEdit4("Progress Bar Background", li.bar_background_color.data());
			}
		}
	}
	ImGui::PopID();
}

inline void render_general_and_coordinates_tab(HudLayoutConfig& hud_layout, Orchestrator::SimulationOrchestrator<1024>* orchestrator) noexcept {
	ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.7f, 1.0f), "Layout Engine:");
	ImGui::Checkbox("Automatic Gap-Free Stacked Layout", &hud_layout.auto_arrange_enabled);
	render_setting_tooltip("When enabled, elements sharing the same anchor corner automatically stack one after another in draw-priority order with no overlap or gaps.");
	if (hud_layout.auto_arrange_enabled) {
		ImGui::SliderFloat("Stacking Spacing", &hud_layout.auto_arrange_spacing, 0.0f, 40.0f, "%.0f px");
	}

	if (orchestrator != nullptr) {
		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.3f, 1.0f), "Global Refresh & Averaging:");
		int rolling_count = static_cast<int>(orchestrator->parameters().rolling_average_frame_count);
		if (ImGui::SliderInt("Frame Time Rolling Average Window (N)", &rolling_count, 2, 120)) {
			static_cast<void>(orchestrator->enqueue_command(Orchestrator::Command::make_set_param(Orchestrator::ParameterType::RollingAverageFrameCount, static_cast<double>(rolling_count))));
		}
		render_setting_tooltip("Number of historical frame times averaged into the HUD frame-time and FPS readouts.");
	}

	ImGui::Separator();
	ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.7f, 1.0f), "Coordinate Display:");
	static_cast<void>(coordinate_system_combo("Primary Coordinate System", hud_layout.coordinates.primary));
	render_setting_tooltip("Coordinate system used by the Camera Position, Mouse Cursor and Ray Probe Emission readouts.");
	ImGui::Checkbox("Show Secondary Coordinate System", &hud_layout.coordinates.secondary_enabled);
	render_setting_tooltip("Displays every coordinate readout in a second coordinate system on an additional line.");
	if (hud_layout.coordinates.secondary_enabled) {
		static_cast<void>(coordinate_system_combo("Secondary Coordinate System", hud_layout.coordinates.secondary));
		if (ImGui::Button("Swap Primary And Secondary", ImVec2(240.0f, 24.0f))) {
			std::swap(hud_layout.coordinates.primary, hud_layout.coordinates.secondary);
		}
		if (hud_layout.coordinates.primary == hud_layout.coordinates.secondary) {
			ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "Both lines use the same coordinate system; pick a different secondary system to see two representations.");
		}
	}
	ImGui::Checkbox("Show Coordinate Axis Labels", &hud_layout.coordinates.show_axis_labels);
	render_setting_tooltip("Prefixes every component with its axis name. Disable for a more compact readout.");
}

inline void render_toolbar_tab(HudLayoutConfig& hud_layout) noexcept {
	auto& tb = hud_layout.toolbar_buttons;
	ImGui::SliderFloat("Toolbar Button Padding Scale", &hud_layout.toolbar_padding_scale, 0.4f, 3.0f, "%.2fx");
	render_setting_tooltip("Uniformly scales the padding of every button and control in the floating viewport toolbar.");

	ImGui::Separator();
	ImGui::TextColored(ImVec4(0.5f, 0.85f, 1.0f, 1.0f), "Primary Playback & Camera Controls:");
	if (ImGui::BeginTable("##ToolbarPrimaryGrid", 3)) {
		ImGui::TableNextColumn(); ImGui::Checkbox("Play / Pause", &tb.play_pause);
		ImGui::TableNextColumn(); ImGui::Checkbox("Step Tick", &tb.step);
		ImGui::TableNextColumn(); ImGui::Checkbox("Reset View", &tb.reset_view);
		ImGui::TableNextColumn(); ImGui::Checkbox("Look-At Target", &tb.look_at_target_combo);
		ImGui::TableNextColumn(); ImGui::Checkbox("Jump To Target", &tb.jump_to_target);
		ImGui::TableNextColumn(); ImGui::Checkbox("Camera Mode", &tb.camera_mode_combo);
		ImGui::TableNextColumn(); ImGui::Checkbox("Arrow Keys Mode", &tb.arrow_keys_mode_toggle);
		ImGui::TableNextColumn(); ImGui::Checkbox("HUD Master Toggle", &tb.hud_master_toggle);
		ImGui::TableNextColumn(); ImGui::Checkbox("Capture Studio", &tb.screenshot);
		ImGui::EndTable();
	}

	ImGui::Separator();
	ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.65f, 1.0f), "Extended Quick Shortcuts:");
	if (ImGui::BeginTable("##ToolbarExtGrid", 3)) {
		ImGui::TableNextColumn(); ImGui::Checkbox("Fullscreen Toggle", &tb.fullscreen_toggle);
		ImGui::TableNextColumn(); ImGui::Checkbox("GPU Compute", &tb.gpu_compute_toggle);
		ImGui::TableNextColumn(); ImGui::Checkbox("Space-Skip", &tb.space_skip_toggle);
		ImGui::TableNextColumn(); ImGui::Checkbox("LOD Toggle", &tb.lod_toggle);
		ImGui::TableNextColumn(); ImGui::Checkbox("Exposure +/-", &tb.exposure_controls);
		ImGui::TableNextColumn(); ImGui::Checkbox("Warp +/-", &tb.warp_controls);
		ImGui::TableNextColumn(); ImGui::Checkbox("Tonemapper Cycle", &tb.tonemapper_cycle);
		ImGui::TableNextColumn(); ImGui::Checkbox("Projection Cycle", &tb.projection_cycle);
		ImGui::TableNextColumn(); ImGui::Checkbox("Skybox Toggle", &tb.skybox_cycle);
		ImGui::TableNextColumn(); ImGui::Checkbox("Metric Cycle", &tb.metric_cycle);
		ImGui::TableNextColumn(); ImGui::Checkbox("Integrator Cycle", &tb.integrator_cycle);
		ImGui::TableNextColumn(); ImGui::Checkbox("Perf. Preset", &tb.performance_preset_combo);
		ImGui::TableNextColumn(); ImGui::Checkbox("Quick Save / Load", &tb.quicksave_quickload);
		ImGui::TableNextColumn(); ImGui::Checkbox("Step Controller", &tb.step_controller_cycle);
		ImGui::TableNextColumn(); ImGui::Checkbox("Render Distance", &tb.render_distance_toggle);
		ImGui::TableNextColumn(); ImGui::Checkbox("Pole Precision +/-", &tb.pole_precision_nudge);
		ImGui::TableNextColumn(); ImGui::Checkbox("Coordinate Cycle", &tb.coordinate_cycle);
		ImGui::EndTable();
	}
}

inline void render_elements_tab(HudLayoutConfig& hud_layout) noexcept {
	static char hud_search[64] = "";
	static int category_filter = -1;
	static int hud_sort_mode = 0;
	static bool hud_show_disabled_only = false;
	static int bulk_anchor_idx = 0;
	static int bulk_display_mode_idx = 1;
	static int bulk_precision = 2;
	static float bulk_scale = 1.0f;

	ImGui::SetNextItemWidth(200.0f);
	ImGui::InputTextWithHint("##HudSearch", "Search HUD elements...", hud_search, sizeof(hud_search));
	ImGui::SameLine();

	const char* category_options[] = {"All Categories", "Performance & Profiler", "Camera & Coordinates", "Spacetime & Physics", "Ray Probe & Analysis", "Interface & Controls"};
	int cat_combo = category_filter + 1;
	ImGui::SetNextItemWidth(180.0f);
	if (ImGui::Combo("##HudCatFilter", &cat_combo, category_options, IM_ARRAYSIZE(category_options))) {
		category_filter = cat_combo - 1;
	}
	ImGui::SameLine();

	const char* hud_sort_options[] = {"Sort: Default Order", "Sort: Alphabetical", "Sort: Enabled First"};
	ImGui::SetNextItemWidth(165.0f);
	ImGui::Combo("##HudSortMode", &hud_sort_mode, hud_sort_options, IM_ARRAYSIZE(hud_sort_options));
	ImGui::SameLine();
	ImGui::Checkbox("Disabled Only", &hud_show_disabled_only);

	const std::string needle = to_lower_copy(hud_search);
	std::vector<HudElementId> visible_elements;
	visible_elements.reserve(static_cast<size_t>(HudElementId::Count));

	for (size_t i = 0; i < static_cast<size_t>(HudElementId::Count); ++i) {
		const auto id = static_cast<HudElementId>(i);
		const auto& meta = hud_element_metadata(id);
		if (category_filter >= 0 && static_cast<int>(meta.category) != category_filter) continue;
		if (hud_show_disabled_only && hud_layout.element(id).enabled) continue;
		if (!needle.empty()) {
			const std::string haystack = to_lower_copy(hud_element_name(id));
			if (haystack.find(needle) == std::string::npos) continue;
		}
		visible_elements.push_back(id);
	}

	if (hud_sort_mode == 1) {
		std::sort(visible_elements.begin(), visible_elements.end(), [](HudElementId a, HudElementId b) {
			return std::string_view(hud_element_name(a)) < std::string_view(hud_element_name(b));
		});
	} else if (hud_sort_mode == 2) {
		std::sort(visible_elements.begin(), visible_elements.end(), [&](HudElementId a, HudElementId b) {
			const bool ea = hud_layout.element(a).enabled;
			const bool eb = hud_layout.element(b).enabled;
			if (ea != eb) return ea && !eb;
			return std::string_view(hud_element_name(a)) < std::string_view(hud_element_name(b));
		});
	}

	ImGui::Separator();
	ImGui::TextColored(ImVec4(0.9f, 0.75f, 0.4f, 1.0f), "BULK ACTIONS ON VISIBLE ELEMENTS (%zu):", visible_elements.size());
	if (ImGui::Button("Enable All", ImVec2(100.0f, 24.0f))) {
		for (const auto id : visible_elements) hud_layout.element(id).enabled = true;
	}
	ImGui::SameLine();
	if (ImGui::Button("Disable All", ImVec2(100.0f, 24.0f))) {
		for (const auto id : visible_elements) hud_layout.element(id).enabled = false;
	}
	ImGui::SameLine();
	if (ImGui::Button("Show Labels", ImVec2(100.0f, 24.0f))) {
		for (const auto id : visible_elements) {
			if (hud_element_metadata(id).supports_show_label) hud_layout.element(id).show_label = true;
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Hide Labels", ImVec2(100.0f, 24.0f))) {
		for (const auto id : visible_elements) {
			if (hud_element_metadata(id).supports_show_label) hud_layout.element(id).show_label = false;
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Show BGs", ImVec2(90.0f, 24.0f))) {
		for (const auto id : visible_elements) {
			if (hud_element_metadata(id).supports_background) hud_layout.element(id).show_background = true;
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Hide BGs", ImVec2(90.0f, 24.0f))) {
		for (const auto id : visible_elements) {
			if (hud_element_metadata(id).supports_background) hud_layout.element(id).show_background = false;
		}
	}

	const char* bulk_anchor_names[] = {"Top Left", "Top Right", "Bottom Left", "Bottom Right", "Top Center", "Bottom Center"};
	ImGui::SetNextItemWidth(120.0f);
	ImGui::Combo("##BulkAnchor", &bulk_anchor_idx, bulk_anchor_names, IM_ARRAYSIZE(bulk_anchor_names));
	ImGui::SameLine();
	if (ImGui::Button("Apply Anchor", ImVec2(105.0f, 24.0f))) {
		for (const auto id : visible_elements) hud_layout.element(id).anchor = static_cast<HudAnchor>(bulk_anchor_idx);
	}
	ImGui::SameLine();
	const char* bulk_mode_names[] = {"Compact", "Standard", "Extended"};
	ImGui::SetNextItemWidth(105.0f);
	ImGui::Combo("##BulkDisplayMode", &bulk_display_mode_idx, bulk_mode_names, IM_ARRAYSIZE(bulk_mode_names));
	ImGui::SameLine();
	if (ImGui::Button("Apply Format", ImVec2(105.0f, 24.0f))) {
		for (const auto id : visible_elements) {
			if (hud_element_metadata(id).supports_display_mode) hud_layout.element(id).display_mode = static_cast<HudDisplayMode>(bulk_display_mode_idx);
		}
	}

	ImGui::SetNextItemWidth(110.0f);
	ImGui::SliderInt("##BulkPrecision", &bulk_precision, 0, 6, "Prec: %d");
	ImGui::SameLine();
	if (ImGui::Button("Apply Precision", ImVec2(115.0f, 24.0f))) {
		for (const auto id : visible_elements) {
			if (hud_element_metadata(id).supports_decimal_precision) hud_layout.element(id).decimal_precision = bulk_precision;
		}
	}
	ImGui::SameLine();
	ImGui::SetNextItemWidth(110.0f);
	ImGui::SliderFloat("##BulkScale", &bulk_scale, 0.5f, 3.0f, "Scale: %.2fx");
	ImGui::SameLine();
	if (ImGui::Button("Apply Scale", ImVec2(95.0f, 24.0f))) {
		for (const auto id : visible_elements) {
			if (hud_element_metadata(id).supports_scale) hud_layout.element(id).scale = bulk_scale;
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Reset Visible", ImVec2(105.0f, 24.0f))) {
		const HudLayoutConfig defaults{};
		for (const auto id : visible_elements) hud_layout.element(id) = defaults.element(id);
	}

	ImGui::Separator();
	if (visible_elements.empty()) {
		ImGui::TextDisabled("No HUD elements match the current search and filter.");
		return;
	}

	if (hud_sort_mode == 0 && category_filter < 0) {
		for (uint32_t cat_idx = 0; cat_idx < static_cast<uint32_t>(HudElementCategory::Count); ++cat_idx) {
			const auto category = static_cast<HudElementCategory>(cat_idx);
			std::vector<HudElementId> group;
			for (const auto id : visible_elements) {
				if (hud_element_metadata(id).category == category) group.push_back(id);
			}
			if (group.empty()) continue;
			ImGui::PushID(static_cast<int>(cat_idx) + 1000);
			ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.18f, 0.28f, 0.42f, 0.85f));
			ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.24f, 0.36f, 0.54f, 0.95f));
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.94f, 1.0f, 1.0f));
			const bool cat_open = ImGui::CollapsingHeader(hud_element_category_name(category), ImGuiTreeNodeFlags_DefaultOpen);
			ImGui::PopStyleColor(3);
			if (cat_open) {
				ImGui::Indent(8.0f);
				for (const auto id : group) {
					render_single_hud_element(id, hud_layout);
				}
				ImGui::Unindent(8.0f);
			}
			ImGui::PopID();
		}
	} else {
		for (const auto id : visible_elements) {
			render_single_hud_element(id, hud_layout);
		}
	}
}

inline void render_control_summary_tab(HudLayoutConfig& hud_layout, const ActionKeybindMap* keybinds, const GamepadConfig* gamepad) noexcept {
	if (keybinds == nullptr) {
		ImGui::TextDisabled("Control summary bindings are configured in the Master Simulation Controls HUD tab.");
		return;
	}

	if (gamepad != nullptr) {
		ImGui::Checkbox("Include Gamepad Bindings When Controller Is Connected", &hud_layout.show_gamepad_in_summary);
		render_setting_tooltip("Gamepad bindings are automatically hidden whenever no controller is connected.");
	}
	ImGui::TextDisabled("Choose which bound actions appear in the floating Control Summary panel on the viewport.");
	ImGui::Separator();

	const GamepadModel active_model = (gamepad != nullptr && gamepad->enabled)
		? detect_gamepad_model(resolve_active_gamepad_joystick(gamepad->selected_joystick))
		: GamepadModel::Unknown;

	for (uint32_t cat_idx = 0; cat_idx <= static_cast<uint32_t>(InputActionCategory::InterfaceWindows); ++cat_idx) {
		const auto category = static_cast<InputActionCategory>(cat_idx);
		bool any_in_category = false;
		for (size_t i = 0; i < static_cast<size_t>(InputAction::Count); ++i) {
			const auto action = static_cast<InputAction>(i);
			if (input_action_category(action) != category) continue;
			const auto& b = keybinds->get(action);
			const bool has_kb = (b.primary_key != GLFW_KEY_UNKNOWN || b.secondary_key != GLFW_KEY_UNKNOWN);
			const bool has_gp = (gamepad != nullptr && i < gamepad->bindings.size() && !gamepad->bindings[i].empty());
			if (has_kb || has_gp) {
				any_in_category = true;
				break;
			}
		}
		if (!any_in_category) continue;

		ImGui::PushID(static_cast<int>(cat_idx) + 9000);
		if (ImGui::CollapsingHeader(std::string(input_action_category_name(category)).c_str())) {
			for (size_t i = 0; i < static_cast<size_t>(InputAction::Count); ++i) {
				const auto action = static_cast<InputAction>(i);
				if (input_action_category(action) != category) continue;
				const auto& b = keybinds->get(action);
				const bool has_kb = (b.primary_key != GLFW_KEY_UNKNOWN || b.secondary_key != GLFW_KEY_UNKNOWN);
				const bool has_gp = (gamepad != nullptr && i < gamepad->bindings.size() && !gamepad->bindings[i].empty());
				if (!has_kb && !has_gp) continue;

				ImGui::PushID(static_cast<int>(i));
				if (has_kb) {
					const std::string kb_label = std::string(input_action_name(action)) + " (" + format_key_binding(b, keybinds->layout()) + ")";
					ImGui::Checkbox(kb_label.c_str(), &hud_layout.keybind_summary_visible[i]);
				} else {
					ImGui::TextUnformatted(std::string(input_action_name(action)).c_str());
				}
				if (has_gp && hud_layout.show_gamepad_in_summary) {
					ImGui::SameLine(380.0f);
					const std::string gp_label = std::string("GP: ") + format_gamepad_binding(gamepad->bindings[i], gamepad->button_style, active_model);
					ImGui::Checkbox(gp_label.c_str(), &hud_layout.gamepad_summary_visible[i]);
				}
				ImGui::PopID();
			}
		}
		ImGui::PopID();
	}
}

}

inline void render_hud_settings_panel(
	HudLayoutConfig& hud_layout,
	Orchestrator::SimulationOrchestrator<1024>* orchestrator = nullptr,
	const ActionKeybindMap* keybinds = nullptr,
	const GamepadConfig* gamepad = nullptr
) noexcept {
	ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.0f, 1.0f), "Heads-Up Display & Overlay Configuration");
	ImGui::Checkbox("Master HUD Visibility", &hud_layout.master_enabled);
	render_setting_tooltip("Master switch for every overlay element, including the viewport toolbar and loading indicator.");
	ImGui::SameLine();
	if (ImGui::Button("Restore All HUD Defaults", ImVec2(200.0f, 24.0f))) {
		hud_layout = HudLayoutConfig{};
	}

	ImGui::Separator();
	if (ImGui::BeginTabBar("HudSettingsSubTabs")) {
		if (ImGui::BeginTabItem("HUD Elements")) {
			HudPanelDetail::render_elements_tab(hud_layout);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Layout & Coordinates")) {
			HudPanelDetail::render_general_and_coordinates_tab(hud_layout, orchestrator);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Viewport Toolbar")) {
			HudPanelDetail::render_toolbar_tab(hud_layout);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Control Summary")) {
			HudPanelDetail::render_control_summary_tab(hud_layout, keybinds, gamepad);
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

}
