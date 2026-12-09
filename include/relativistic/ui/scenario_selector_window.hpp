#pragma once

#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/orchestrator/command.hpp"
#include "relativistic/io/scenario/scenario_diff.hpp"
#include "relativistic/io/scenario/scenario_serializer.hpp"
#include "relativistic/io/scenario/scenario_locator.hpp"
#include "relativistic/io/user_settings.hpp"
#include "relativistic/metrics/kerr.hpp"
#include "relativistic/optics/disk_thermal_profile.hpp"
#include "relativistic/dynamics/pn/pn_body.hpp"
#include "relativistic/ui/interactive_camera_controller.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <imgui.h>
#include <vector>
#include <string>
#include <string_view>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <algorithm>
#include <cfloat>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <ctime>
#include <iomanip>

namespace Relativistic::UI {

struct ScenarioFileItem {
	std::string filename;
	std::string filepath;
	bool is_compatible{false};
	std::string error_message{};
	IO::ScenarioDefinition definition{};
};

class ScenarioSelectorWindow {
private:
	bool is_open_{true};
	Orchestrator::SimulationOrchestrator<1024>& orchestrator_;
	IO::UserSettings& user_settings_;
	InteractiveCameraController* camera_controller_{nullptr};
	std::vector<ScenarioFileItem> presets_{};
	int selected_index_{0};
	char search_filter_[64]{};
	int sort_mode_{0};
	float left_pane_width_{300.0f};
	int delete_confirm_index_{-1};
	int active_preset_index_{-1};
	int startup_preset_index_{-1};
	bool startup_is_built_in_{true};
	std::string tracked_active_path_{};
	std::string tracked_active_name_{};
	std::string tracked_startup_path_{};
	std::function<void()> persist_settings_callback_{};

	char custom_path_buffer_[256]{"scenarios/custom_scenario.yaml"};
	bool confirm_overwrite_custom_path_{false};
	std::string custom_save_feedback_{};
	bool custom_save_feedback_is_error_{false};

	char save_preset_name_[96]{"My Scenario"};
	char save_preset_author_[64]{"Unknown"};
	char save_description_[256]{"Physical Spacetime Simulation Scenario"};
	char save_version_tag_[32]{"1.0.0"};
	std::string save_feedback_message_{};
	bool save_feedback_is_error_{false};

	bool save_output_fits_{true};
	bool save_output_hdf5_{true};
	bool save_output_vtk_{true};
	char save_output_directory_[128]{"./output"};
	int active_tab_{0};
	bool restore_active_tab_{false};
	bool request_switch_to_save_tab_{false};
	int edit_target_index_{-1};
	bool save_fields_initialized_{false};
	bool confirm_overwrite_selected_preset_{false};
	int diff_category_filter_{0};
	char diff_search_filter_[64]{};

public:
	void scan_scenario_directory() {
		std::string previous_selection;
		if (selected_index_ >= 0 && selected_index_ < static_cast<int>(presets_.size())) {
			previous_selection = presets_[static_cast<size_t>(selected_index_)].filepath;
		}
		presets_.clear();
		selected_index_ = -1;
		delete_confirm_index_ = -1;

		const auto scenario_dir = IO::ScenarioLocator::find_directory();
		if (!scenario_dir.has_value()) {
			refresh_preset_markers(true);
			return;
		}

		std::error_code iteration_ec;
		for (std::filesystem::directory_iterator dir_it(*scenario_dir, iteration_ec), dir_end; !iteration_ec && dir_it != dir_end; dir_it.increment(iteration_ec)) {
			const auto& entry = *dir_it;
			if (!entry.is_regular_file()) continue;
			const auto ext = entry.path().extension().string();
			if (ext != ".yaml" && ext != ".yml") continue;

			ScenarioFileItem item;
			item.filename = entry.path().filename().string();
			item.filepath = entry.path().string();

			std::ifstream file(item.filepath);
			if (!file.is_open()) {
				item.is_compatible = false;
				item.error_message = "Cannot open scenario file for reading.";
				presets_.push_back(std::move(item));
				continue;
			}

			std::stringstream buffer;
			buffer << file.rdbuf();
			const std::string yaml_content = buffer.str();

			const auto parsed_opt = IO::ScenarioSerializer::from_yaml(yaml_content);
			if (!parsed_opt.has_value()) {
				item.is_compatible = false;
				item.error_message = "Failed to parse YAML format.";
				presets_.push_back(std::move(item));
				continue;
			}

			item.definition = *parsed_opt;
			const auto val_res = IO::ScenarioSerializer::validate(item.definition);
			item.is_compatible = val_res.is_valid;
			item.error_message = val_res.error_message;
			presets_.push_back(std::move(item));
		}

		std::sort(presets_.begin(), presets_.end(), [](const ScenarioFileItem& a, const ScenarioFileItem& b) {
			if (a.is_compatible != b.is_compatible) return a.is_compatible > b.is_compatible;
			return a.filename < b.filename;
		});

		selected_index_ = locate_preset_by_path(previous_selection);
		const bool select_active_preset = selected_index_ < 0;
		refresh_preset_markers(true);
		if (select_active_preset && active_preset_index_ >= 0) {
			selected_index_ = active_preset_index_;
		}
		if (selected_index_ < 0 && !presets_.empty()) {
			selected_index_ = 0;
		}
	}

	void set_settings_persist_callback(std::function<void()> callback) noexcept {
		persist_settings_callback_ = std::move(callback);
	}

	explicit ScenarioSelectorWindow(Orchestrator::SimulationOrchestrator<1024>& orchestrator, IO::UserSettings& user_settings, InteractiveCameraController* cam_ctrl = nullptr)
		: orchestrator_(orchestrator), user_settings_(user_settings), camera_controller_(cam_ctrl) {
		scan_scenario_directory();
		const auto& sv = user_settings_.session_values;
		if (const auto it = sv.find("ui_scen_active_tab"); it != sv.end()) {
			active_tab_ = std::clamp(static_cast<int>(std::strtol(it->second.c_str(), nullptr, 10)), 0, 1);
			restore_active_tab_ = true;
		}
		if (const auto it = sv.find("ui_scen_sort_mode"); it != sv.end()) {
			sort_mode_ = std::clamp(static_cast<int>(std::strtol(it->second.c_str(), nullptr, 10)), 0, 3);
		}
		if (const auto it = sv.find("ui_scen_pane_w"); it != sv.end()) {
			left_pane_width_ = std::max(160.0f, static_cast<float>(std::strtod(it->second.c_str(), nullptr)));
		}
		if (const auto it = sv.find("ui_scen_search"); it != sv.end()) {
			std::strncpy(search_filter_, it->second.c_str(), sizeof(search_filter_) - 1);
			search_filter_[sizeof(search_filter_) - 1] = '\0';
		}
		if (const auto it = sv.find("ui_scen_sel_path"); it != sv.end() && !it->second.empty()) {
			const int found = locate_preset_by_path(it->second);
			if (found >= 0) selected_index_ = found;
		}
	}

	[[nodiscard]] bool& open_state() noexcept {
		return is_open_;
	}

	void render() {
		if (!is_open_) return;

		const ImGuiViewport* vp = ImGui::GetMainViewport();
		constexpr float vert_ratio = 0.75f;
		const float init_w = std::min(950.0f, std::max(vp->WorkSize.x - 56.0f, 320.0f));
		const float init_x = vp->WorkPos.x + vp->WorkSize.x - init_w - 28.0f;
		const float init_y = vp->WorkPos.y + vp->WorkSize.y * vert_ratio;
		const float max_h = std::max(vp->WorkSize.y - (init_y - vp->WorkPos.y) - 28.0f, 200.0f);
		const float init_h = std::min(960.0f, max_h);
		ImGui::SetNextWindowPos(ImVec2(init_x, init_y), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(init_w, init_h), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSizeConstraints(ImVec2(380.0f, 360.0f), ImVec2(FLT_MAX, FLT_MAX));

		if (ImGui::Begin("Scenario Manager & Presets", &is_open_)) {
			const ImGuiTabItemFlags browse_flags = (restore_active_tab_ && active_tab_ == 0 && !request_switch_to_save_tab_) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
			const ImGuiTabItemFlags save_flags = ((restore_active_tab_ && active_tab_ == 1) || request_switch_to_save_tab_) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
			restore_active_tab_ = false;
			request_switch_to_save_tab_ = false;
			if (ImGui::BeginTabBar("ScenarioManagerTabs")) {
				if (ImGui::BeginTabItem("Browse Catalog", nullptr, browse_flags)) {
					active_tab_ = 0;
					render_catalog_tab();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Save & Export", nullptr, save_flags)) {
					active_tab_ = 1;
					render_save_export_tab();
					ImGui::EndTabItem();
				}
				ImGui::EndTabBar();
			}
			auto& sv = user_settings_.session_values;
			sv["ui_scen_active_tab"] = std::to_string(active_tab_);
			sv["ui_scen_sort_mode"] = std::to_string(sort_mode_);
			sv["ui_scen_pane_w"] = std::to_string(left_pane_width_);
			sv["ui_scen_search"] = search_filter_;
			if (selected_index_ >= 0 && selected_index_ < static_cast<int>(presets_.size())) {
				sv["ui_scen_sel_path"] = presets_[static_cast<size_t>(selected_index_)].filepath;
			}
		}
		ImGui::End();
	}

private:
	void render_catalog_tab() noexcept {
		if (refresh_preset_markers(false) && active_preset_index_ >= 0) {
			selected_index_ = active_preset_index_;
			delete_confirm_index_ = -1;
		}

		ImGui::TextColored(ImVec4(0.2f, 0.8f, 1.0f, 1.0f), "Scenario Catalog");
		ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "Active Scenario: %s", orchestrator_.active_scenario_name().c_str());
		if (orchestrator_.active_scenario_path().empty()) {
			ImGui::TextDisabled("Active File: (not loaded from a file)");
		} else {
			ImGui::TextDisabled("Active File: %s", orchestrator_.active_scenario_path().c_str());
		}
		ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "Active");
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.35f, 1.0f), "Startup");
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(0.35f, 1.0f, 0.5f, 1.0f), "Compatible");
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Incompatible");
		ImGui::Separator();

		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
		ImGui::InputTextWithHint("##ScenarioSearch", "Filter scenarios by keyword...", search_filter_, sizeof(search_filter_));
		ImGui::SameLine();
		const char* sort_options[] = {"Sort: Compatible First", "Sort: Alphabetical", "Sort: Metric Type", "Sort: Recently Scanned"};
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
		ImGui::Combo("##ScenarioSortMode", &sort_mode_, sort_options, IM_ARRAYSIZE(sort_options));

		std::vector<size_t> visible_indices;
		visible_indices.reserve(presets_.size());
		for (size_t i = 0; i < presets_.size(); ++i) {
			const auto& item = presets_[i];
			if (search_filter_[0] != '\0') {
				if (item.definition.scenario_name.find(search_filter_) == std::string::npos &&
				    item.filename.find(search_filter_) == std::string::npos &&
				    item.definition.metric_type.find(search_filter_) == std::string::npos) {
					continue;
				}
			}
			visible_indices.push_back(i);
		}

		if (sort_mode_ == 1) {
			std::sort(visible_indices.begin(), visible_indices.end(), [&](size_t a, size_t b) {
				const auto& na = presets_[a].definition.scenario_name.empty() ? presets_[a].filename : presets_[a].definition.scenario_name;
				const auto& nb = presets_[b].definition.scenario_name.empty() ? presets_[b].filename : presets_[b].definition.scenario_name;
				return na < nb;
			});
		} else if (sort_mode_ == 2) {
			std::sort(visible_indices.begin(), visible_indices.end(), [&](size_t a, size_t b) {
				if (presets_[a].definition.metric_type != presets_[b].definition.metric_type) {
					return presets_[a].definition.metric_type < presets_[b].definition.metric_type;
				}
				return presets_[a].filename < presets_[b].filename;
			});
		} else if (sort_mode_ == 3) {
			std::sort(visible_indices.begin(), visible_indices.end(), [](size_t a, size_t b) { return a < b; });
		} else {
			std::sort(visible_indices.begin(), visible_indices.end(), [&](size_t a, size_t b) {
				if (presets_[a].is_compatible != presets_[b].is_compatible) return presets_[a].is_compatible && !presets_[b].is_compatible;
				return presets_[a].filename < presets_[b].filename;
			});
		}

		const float total_width = ImGui::GetContentRegionAvail().x;
		left_pane_width_ = std::clamp(left_pane_width_, 160.0f, std::max(180.0f, total_width - 160.0f));

		ImGui::BeginChild("ScenarioListPane", ImVec2(left_pane_width_, ImGui::GetContentRegionAvail().y - 34.0f), true);
		for (const size_t idx : visible_indices) {
			const auto& item = presets_[idx];
			const bool is_selected = (selected_index_ == static_cast<int>(idx));
			const bool is_active_scenario = (active_preset_index_ == static_cast<int>(idx));
			const bool is_startup_scenario = (startup_preset_index_ == static_cast<int>(idx));
			const std::string display_name = item.is_compatible
				? (item.definition.scenario_name.empty() ? item.filename : item.definition.scenario_name)
				: ("[Incompatible] " + item.filename);
			const std::string label = std::string(is_active_scenario ? "[Active] " : "") + (is_startup_scenario ? "[Startup] " : "") + display_name + "##scenario_entry_" + std::to_string(idx);

			if (is_active_scenario) {
				const ImVec2 row_min = ImGui::GetCursorScreenPos();
				const ImVec2 row_max(row_min.x + ImGui::GetContentRegionAvail().x, row_min.y + ImGui::GetTextLineHeight());
				ImGui::GetWindowDrawList()->AddRectFilled(row_min, row_max, IM_COL32(45, 120, 165, 90), 3.0f);
			}
			const ImVec4 entry_color = is_active_scenario
				? ImVec4(0.4f, 0.85f, 1.0f, 1.0f)
				: (!item.is_compatible ? ImVec4(1.0f, 0.35f, 0.35f, 1.0f) : (is_startup_scenario ? ImVec4(0.95f, 0.85f, 0.35f, 1.0f) : ImVec4(0.35f, 1.0f, 0.5f, 1.0f)));
			ImGui::PushStyleColor(ImGuiCol_Text, entry_color);
			if (ImGui::Selectable(label.c_str(), is_selected)) {
				selected_index_ = static_cast<int>(idx);
				delete_confirm_index_ = -1;
			}
			if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && item.is_compatible) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_load_scenario(item.filepath)));
			}
			ImGui::PopStyleColor();

			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
				ImGui::BeginTooltip();
				ImGui::Text("File: %s", item.filename.c_str());
				if (is_active_scenario) {
					ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "Currently active scenario");
				}
				if (is_startup_scenario) {
					ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.35f, 1.0f), "Loaded automatically at startup");
				}
				if (!item.definition.version_tag.empty()) {
					ImGui::Text("Version: %s", item.definition.version_tag.c_str());
				}
				if (!item.is_compatible) {
					ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Validation Error: %s", item.error_message.c_str());
				} else {
					ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, 1.0f), "Compatible (%s)", item.definition.metric_type.c_str());
				}
				ImGui::EndTooltip();
			}
		}
		if (visible_indices.empty()) {
			ImGui::TextDisabled("No scenarios match the current filter.");
		}
		ImGui::EndChild();

		ImGui::SameLine();
		ImGui::InvisibleButton("ScenarioSplitter", ImVec2(6.0f, ImGui::GetContentRegionAvail().y - 34.0f));
		if (ImGui::IsItemActive()) {
			left_pane_width_ += ImGui::GetIO().MouseDelta.x;
		}
		if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
			ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
		}
		ImGui::SameLine();

		ImGui::BeginChild("ScenarioDetailPane", ImVec2(0.0f, ImGui::GetContentRegionAvail().y - 34.0f), true);
		if (selected_index_ >= 0 && selected_index_ < static_cast<int>(presets_.size())) {
			const auto& item = presets_[static_cast<size_t>(selected_index_)];
			const auto& def = item.definition;
			const bool detail_is_active = (active_preset_index_ == selected_index_);
			const bool detail_is_startup = (startup_preset_index_ == selected_index_);

			if (item.is_compatible) {
				render_scenario_detail_panel(item, def, detail_is_active, detail_is_startup);
			} else {
				ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Incompatible: %s", item.filename.c_str());
				ImGui::Separator();
				ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Error: %s", item.error_message.c_str());
				ImGui::Spacing();
				ImGui::TextWrapped("This scenario file violates physical invariants or specifies unsupported configuration parameters.");
				ImGui::Spacing();
				ImGui::BeginDisabled(true);
				ImGui::Button("Cannot Load (Incompatible)", ImVec2(240.0f, 32.0f));
				ImGui::EndDisabled();
			}

			ImGui::Spacing();
			ImGui::Separator();
			const bool deletion_protected = (item.filename == IO::ScenarioLocator::kBuiltInStartupFileName);
			const bool confirming_delete = (delete_confirm_index_ == selected_index_) && !deletion_protected;
			if (!confirming_delete) {
				ImGui::BeginDisabled(deletion_protected);
				if (ImGui::Button("Delete Scenario File", ImVec2(200.0f, 26.0f))) {
					delete_confirm_index_ = selected_index_;
				}
				ImGui::EndDisabled();
				render_setting_tooltip(deletion_protected ? "The built-in startup scenario is protected and cannot be deleted from the interface." : "Permanently deletes this scenario file from disk. This action cannot be undone.");
			} else {
				ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.35f, 1.0f), "Permanently delete this file? This cannot be undone.");
				if (ImGui::Button("Confirm Delete", ImVec2(140.0f, 26.0f))) {
					std::error_code ec;
					std::filesystem::remove(item.filepath, ec);
					if (!ec && detail_is_startup) {
						restore_built_in_startup_scenario();
					}
					delete_confirm_index_ = -1;
					selected_index_ = -1;
					scan_scenario_directory();
				}
				ImGui::SameLine();
				if (ImGui::Button("Cancel", ImVec2(100.0f, 26.0f))) {
					delete_confirm_index_ = -1;
				}
			}
		} else {
			ImGui::TextDisabled("Select a scenario from the list to inspect its details.");
		}
		ImGui::EndChild();

		ImGui::Spacing();
		if (ImGui::Button("Rescan Scenarios Folder", ImVec2(200.0f, 26.0f))) {
			scan_scenario_directory();
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
			ImGui::SetTooltip("Dynamically scan the scenarios directory for newly added or modified YAML scenario files.");
		}

		ImGui::Separator();
		render_startup_behavior_section();
	}

	void render_startup_behavior_section() noexcept {
		ImGui::TextColored(ImVec4(0.9f, 0.75f, 0.3f, 1.0f), "Startup Behavior");
		bool load_on_startup = user_settings_.load_scenario_on_startup;
		if (ImGui::Checkbox("Load A Scenario On Application Startup", &load_on_startup)) {
			user_settings_.load_scenario_on_startup = load_on_startup;
			persist_settings();
		}
		render_setting_tooltip("When disabled, the application starts with a completely empty simulation and no scenario is loaded automatically. The choice is saved immediately.");
		if (!user_settings_.load_scenario_on_startup) {
			ImGui::TextDisabled("The simulation will start empty, with no scenario loaded.");
			return;
		}

		const bool startup_available = startup_preset_index_ >= 0;
		std::string preview;
		if (startup_available) {
			const auto& startup_item = presets_[static_cast<size_t>(startup_preset_index_)];
			preview = startup_item.definition.scenario_name.empty() ? startup_item.filename : startup_item.definition.scenario_name;
		} else if (user_settings_.default_scenario_path.empty()) {
			preview = "(none set)";
		} else {
			preview = user_settings_.default_scenario_path + " (unavailable)";
		}

		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.62f);
		if (ImGui::BeginCombo("Startup Scenario", preview.c_str())) {
			for (size_t i = 0; i < presets_.size(); ++i) {
				const auto& candidate = presets_[i];
				if (!candidate.is_compatible) {
					continue;
				}
				const bool is_current = (startup_preset_index_ == static_cast<int>(i));
				const std::string entry_label = (candidate.definition.scenario_name.empty() ? candidate.filename : candidate.definition.scenario_name) + "##startup_choice_" + std::to_string(i);
				if (ImGui::Selectable(entry_label.c_str(), is_current)) {
					assign_startup_scenario(candidate.filepath);
				}
				if (is_current) {
					ImGui::SetItemDefaultFocus();
				}
			}
			ImGui::EndCombo();
		}
		render_setting_tooltip("Scenario loaded automatically every time the application starts. The choice is saved immediately.");

		if (!startup_available) {
			render_wrapped_colored_text(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "The configured startup scenario is unavailable; the built-in startup scenario will be loaded instead.");
		}
		ImGui::TextDisabled("Stored Startup Path: %s", user_settings_.default_scenario_path.empty() ? "(none set)" : user_settings_.default_scenario_path.c_str());

		ImGui::BeginDisabled(startup_is_built_in_);
		if (ImGui::Button("Restore Built-In Startup Scenario", ImVec2(280.0f, 26.0f))) {
			restore_built_in_startup_scenario();
		}
		ImGui::EndDisabled();
		render_setting_tooltip("Sets the startup scenario back to the built-in Schwarzschild black hole and accretion disk scenario.");
	}

	void render_save_export_tab() noexcept {
		if (!save_fields_initialized_) {
			suggest_metadata_from_live();
			save_fields_initialized_ = true;
		}
		if (edit_target_index_ >= static_cast<int>(presets_.size())) {
			edit_target_index_ = -1;
		}

		ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.6f, 1.0f), "Save, Edit & Export Scenario");
		ImGui::TextWrapped("Scenario files capture the active spacetime metric, physical parameters, integrator settings, camera placement, and every N-body. Rendering quality and performance settings are excluded.");
		ImGui::Separator();

		ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "Target Scenario");
		std::string target_preview = "New Scenario (Create New File)";
		if (edit_target_index_ >= 0 && edit_target_index_ < static_cast<int>(presets_.size())) {
			const auto& tgt = presets_[static_cast<size_t>(edit_target_index_)];
			const std::string tname = tgt.definition.scenario_name.empty() ? tgt.filename : tgt.definition.scenario_name;
			target_preview = tname + " [" + tgt.filename + "]";
		}

		ImGui::SetNextItemWidth(std::max(ImGui::GetContentRegionAvail().x - 190.0f, 160.0f));
		if (ImGui::BeginCombo("##EditTargetCombo", target_preview.c_str())) {
			if (ImGui::Selectable("New Scenario (Create New File)", edit_target_index_ < 0)) {
				edit_target_index_ = -1;
				confirm_overwrite_selected_preset_ = false;
				suggest_metadata_from_live();
			}
			ImGui::Separator();
			for (size_t i = 0; i < presets_.size(); ++i) {
				const auto& candidate = presets_[i];
				if (!candidate.is_compatible) continue;
				const bool is_sel = (edit_target_index_ == static_cast<int>(i));
				const std::string cname = candidate.definition.scenario_name.empty() ? candidate.filename : candidate.definition.scenario_name;
				const std::string entry_label = cname + " [" + candidate.filename + "]##edit_target_" + std::to_string(i);
				if (ImGui::Selectable(entry_label.c_str(), is_sel)) {
					edit_target_index_ = static_cast<int>(i);
					confirm_overwrite_selected_preset_ = false;
					apply_definition_to_save_fields(candidate.definition);
				}
				if (is_sel) ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(active_preset_index_ < 0);
		if (ImGui::Button("Select Active", ImVec2(100.0f, 0.0f)) && active_preset_index_ >= 0) {
			edit_target_index_ = active_preset_index_;
			confirm_overwrite_selected_preset_ = false;
			apply_definition_to_save_fields(presets_[static_cast<size_t>(active_preset_index_)].definition);
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button("New", ImVec2(70.0f, 0.0f))) {
			edit_target_index_ = -1;
			confirm_overwrite_selected_preset_ = false;
			suggest_metadata_from_live();
		}
		render_setting_tooltip("Select an existing scenario to edit its metadata or overwrite it with the current simulation state, or choose New Scenario to create a separate file.");

		if (edit_target_index_ >= 0) {
			const auto& tgt = presets_[static_cast<size_t>(edit_target_index_)];
			ImGui::TextDisabled("Editing File: %s", tgt.filepath.c_str());
			ImGui::SameLine();
			if (ImGui::SmallButton("Reload Metadata From File")) {
				apply_definition_to_save_fields(tgt.definition);
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("Load Scenario Into Simulation")) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_load_scenario(tgt.filepath)));
			}
		}

		ImGui::Separator();
		ImGui::InputText("Author", save_preset_author_, sizeof(save_preset_author_));
		render_setting_tooltip("Attribution stored inside the scenario file.");

		ImGui::SetNextItemWidth(140.0f);
		ImGui::InputText("##VersionTagInput", save_version_tag_, sizeof(save_version_tag_));
		ImGui::SameLine();
		ImGui::TextUnformatted("Version Tag");
		if (ImGui::SmallButton("Bump Patch")) {
			const std::string bumped = bump_version(save_version_tag_, 2);
			std::strncpy(save_version_tag_, bumped.c_str(), sizeof(save_version_tag_) - 1);
			save_version_tag_[sizeof(save_version_tag_) - 1] = '\0';
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Bump Minor")) {
			const std::string bumped = bump_version(save_version_tag_, 1);
			std::strncpy(save_version_tag_, bumped.c_str(), sizeof(save_version_tag_) - 1);
			save_version_tag_[sizeof(save_version_tag_) - 1] = '\0';
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Bump Major")) {
			const std::string bumped = bump_version(save_version_tag_, 0);
			std::strncpy(save_version_tag_, bumped.c_str(), sizeof(save_version_tag_) - 1);
			save_version_tag_[sizeof(save_version_tag_) - 1] = '\0';
		}
		render_setting_tooltip("Semantic version tag embedded in the saved scenario file.");

		ImGui::SetNextItemWidth(std::max(ImGui::GetContentRegionAvail().x - 280.0f, 160.0f));
		ImGui::InputText("##PresetNameInput", save_preset_name_, sizeof(save_preset_name_));
		ImGui::SameLine();
		ImGui::TextUnformatted("Preset Name");
		ImGui::SameLine();
		if (ImGui::SmallButton("Suggest Name & Description")) {
			suggest_metadata_from_live();
		}
		render_setting_tooltip("Generates a clean, factual scenario name and description derived from the current physical configuration without repeating raw numeric values.");

		ImGui::TextUnformatted("Description");
		ImGui::InputTextMultiline("##DescriptionInput", save_description_, sizeof(save_description_), ImVec2(-1.0f, 70.0f), ImGuiInputTextFlags_CallbackAlways, &ScenarioSelectorWindow::description_wrap_callback);
		render_setting_tooltip("Concise notes describing this scenario, shown in the catalog detail pane.");

		if (ImGui::CollapsingHeader("Auxiliary Data Export Options")) {
			ImGui::TextWrapped("Controls the output metadata block written inside the scenario file, consumed by the FITS/HDF5/VTK exporters when triggered from the File menu.");
			ImGui::Checkbox("Enable FITS Spectral Export", &save_output_fits_);
			ImGui::SameLine();
			ImGui::Checkbox("Enable HDF5 Trajectory Export", &save_output_hdf5_);
			ImGui::Checkbox("Enable VTK Horizon Export", &save_output_vtk_);
			ImGui::InputText("Export Directory", save_output_directory_, sizeof(save_output_directory_));
			render_setting_tooltip("Filesystem directory the exporters will write to when triggered.");
		}

		IO::ScenarioDefinition live_def = build_live_scenario_for_save();

		if (edit_target_index_ >= 0 && edit_target_index_ < static_cast<int>(presets_.size())) {
			const auto& tgt = presets_[static_cast<size_t>(edit_target_index_)];
			const IO::ScenarioDiffReport diff = IO::ScenarioDiffEngine::compare(tgt.definition, live_def, true);

			ImGui::Separator();
			if (ImGui::CollapsingHeader("Content Diff vs Selected File", ImGuiTreeNodeFlags_DefaultOpen)) {
				render_diff_view(diff, "SaveEditDiff");
			}

			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.3f, 1.0f), "Update Existing Scenario: %s", tgt.filename.c_str());
			const bool is_builtin = (tgt.filename == IO::ScenarioLocator::kBuiltInStartupFileName);
			if (is_builtin) {
				ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "Note: This is the built-in startup scenario.");
			}
			ImGui::Checkbox("Confirm overwriting this scenario file", &confirm_overwrite_selected_preset_);
			ImGui::BeginDisabled(!confirm_overwrite_selected_preset_);
			if (ImGui::Button("Overwrite With Live Simulation", ImVec2(230.0f, 30.0f))) {
				save_updates_to_selected_preset(false);
			}
			render_setting_tooltip("Overwrites the selected scenario file with the complete live simulation state and the edited metadata above.");
			ImGui::SameLine();
			if (ImGui::Button("Update Metadata Only", ImVec2(190.0f, 30.0f))) {
				save_updates_to_selected_preset(true);
			}
			render_setting_tooltip("Keeps the existing physics, bodies, and observer state from the file unchanged, and updates only name, author, version, description, and export options.");
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (ImGui::Button("Save As New Copy", ImVec2(160.0f, 30.0f))) {
				save_current_as_new_preset();
			}
			render_setting_tooltip("Writes a new preset file instead of modifying the selected file.");
		} else {
			if (active_preset_index_ >= 0 && active_preset_index_ < static_cast<int>(presets_.size())) {
				const auto& active_def = presets_[static_cast<size_t>(active_preset_index_)].definition;
				const IO::ScenarioDiffReport active_diff = IO::ScenarioDiffEngine::compare(active_def, live_def, false);
				if (ImGui::CollapsingHeader("Changes Since Active Scenario Loaded")) {
					render_diff_view(active_diff, "NewFromActiveDiff");
				}
			}

			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.9f, 0.75f, 0.3f, 1.0f), "Save As New Preset");
			ImGui::TextDisabled("Writes a new file into the scenarios folder, automatically avoiding any filename or preset-name collision.");
			if (ImGui::Button("Save As New Preset", ImVec2(220.0f, 30.0f))) {
				save_current_as_new_preset();
			}
		}

		if (!save_feedback_message_.empty()) {
			ImGui::TextColored(save_feedback_is_error_ ? ImVec4(1.0f, 0.4f, 0.35f, 1.0f) : ImVec4(0.4f, 0.95f, 0.5f, 1.0f), "%s", save_feedback_message_.c_str());
		}

		if (ImGui::CollapsingHeader("Live Simulation Content & Custom Path")) {
			auto& live_sys = orchestrator_.nbody_system();
			const auto live_bodies_view = live_sys.bodies();
			int duplicate_request_id = -1;
			int delete_request_id = -1;
			ImGui::Text("Bodies & Sources (%zu):", live_bodies_view.size());
			ImGui::BeginChild("ScenarioBodySummary", ImVec2(0.0f, 130.0f), true);
			for (const auto& body : live_bodies_view) {
				ImGui::PushID(static_cast<int>(body.id));
				const std::string body_label = body.has_name() ? std::string(body.name_view()) : ("Body #" + std::to_string(body.id));
				const auto layers = orchestrator_.surface_layers().get(body.id);
				const auto ext = orchestrator_.extended_physics().get(body.id);
				const bool has_ext = ext.atmosphere.detail_level != Render::AtmosphereDetailLevel::SimpleRim || ext.internal_structure.enabled || ext.thermal_inertia.enabled || ext.tidal_geothermal.enabled;
				ImGui::TextColored(body.enabled ? (body.is_spacetime_source ? ImVec4(1.0f, 0.7f, 0.35f, 1.0f) : ImVec4(0.5f, 0.9f, 0.6f, 1.0f)) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "[%s] %s", body.is_spacetime_source ? "BH" : "Body", body_label.c_str());
				ImGui::SameLine();
				ImGui::TextDisabled("M=%.4g r=%.4g pos=(%.2f,%.2f,%.2f)%s%s%s", body.mass, body.radius, body.position[0], body.position[1], body.position[2], body.accretion_disk.enabled ? " [Disk]" : "", layers.count > 0U ? (" [L:" + std::to_string(layers.count) + "]").c_str() : "", has_ext ? " [ExtPhys]" : "");
				ImGui::SameLine();
				if (ImGui::SmallButton("Duplicate")) {
					duplicate_request_id = static_cast<int>(body.id);
				}
				ImGui::SameLine();
				if (ImGui::SmallButton("Delete")) {
					delete_request_id = static_cast<int>(body.id);
				}
				ImGui::PopID();
			}
			if (live_bodies_view.empty()) {
				ImGui::TextDisabled("No bodies will be included in this scenario.");
			}
			ImGui::EndChild();

			if (duplicate_request_id >= 0) {
				for (const auto& body : live_sys.bodies()) {
					if (static_cast<int>(body.id) == duplicate_request_id) {
						Dynamics::PostNewtonianBody clone = body;
						clone.id = 0;
						clone.position[0] += clone.radius * 4.0;
						live_sys.add_body(clone);
						break;
					}
				}
				live_sys.update_accelerations();
			}
			if (delete_request_id >= 0) {
				std::vector<Dynamics::PostNewtonianBody> survivors;
				for (const auto& b : live_sys.bodies()) {
					if (static_cast<int>(b.id) != delete_request_id) survivors.push_back(b);
				}
				live_sys.clear_bodies();
				for (auto& b : survivors) live_sys.add_body(b);
				live_sys.update_accelerations();
			}

			ImGui::Separator();
			ImGui::InputText("Scenario Path", custom_path_buffer_, sizeof(custom_path_buffer_));
			const bool target_exists = std::filesystem::exists(custom_path_buffer_);
			if (target_exists) {
				ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "A file already exists at this path.");
				ImGui::Checkbox("I understand this will overwrite the existing file", &confirm_overwrite_custom_path_);
			} else {
				confirm_overwrite_custom_path_ = false;
			}
			ImGui::BeginDisabled(target_exists && !confirm_overwrite_custom_path_);
			if (ImGui::Button("Save To This Path", ImVec2(180.0f, 26.0f))) {
				save_to_custom_path();
			}
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (ImGui::Button("Load From This Path", ImVec2(180.0f, 26.0f))) {
				static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_load_scenario(custom_path_buffer_)));
			}
			if (!custom_save_feedback_.empty()) {
				ImGui::TextColored(custom_save_feedback_is_error_ ? ImVec4(1.0f, 0.4f, 0.35f, 1.0f) : ImVec4(0.4f, 0.95f, 0.5f, 1.0f), "%s", custom_save_feedback_.c_str());
			}
		}
	}

	[[nodiscard]] int locate_preset_by_path(std::string_view path) const {
		if (path.empty()) {
			return -1;
		}
		for (size_t i = 0; i < presets_.size(); ++i) {
			if (presets_[i].filepath == path || IO::ScenarioLocator::same_file(presets_[i].filepath, path)) {
				return static_cast<int>(i);
			}
		}
		return -1;
	}

	[[nodiscard]] int locate_active_preset() const {
		const std::string& active_path = orchestrator_.active_scenario_path();
		if (!active_path.empty()) {
			return locate_preset_by_path(active_path);
		}
		const std::string& active_name = orchestrator_.active_scenario_name();
		for (size_t i = 0; i < presets_.size(); ++i) {
			if (presets_[i].is_compatible && presets_[i].definition.scenario_name == active_name) {
				return static_cast<int>(i);
			}
		}
		return -1;
	}

	bool refresh_preset_markers(bool force) {
		const std::string& active_path = orchestrator_.active_scenario_path();
		const std::string& active_name = orchestrator_.active_scenario_name();
		const bool active_changed = force || active_path != tracked_active_path_ || active_name != tracked_active_name_;
		const bool startup_changed = force || user_settings_.default_scenario_path != tracked_startup_path_;

		if (active_changed) {
			tracked_active_path_ = active_path;
			tracked_active_name_ = active_name;
			active_preset_index_ = locate_active_preset();
		}
		if (startup_changed) {
			tracked_startup_path_ = user_settings_.default_scenario_path;
			startup_preset_index_ = locate_preset_by_path(tracked_startup_path_);
			startup_is_built_in_ = IO::ScenarioLocator::same_file(tracked_startup_path_, IO::ScenarioLocator::kBuiltInStartupScenario);
		}
		return active_changed;
	}

	void persist_settings() {
		if (persist_settings_callback_) {
			persist_settings_callback_();
		} else {
			user_settings_.save();
		}
	}

	void assign_startup_scenario(const std::string& filepath) {
		user_settings_.default_scenario_path = IO::ScenarioLocator::portable_path(filepath);
		user_settings_.load_scenario_on_startup = true;
		refresh_preset_markers(false);
		persist_settings();
	}

	void restore_built_in_startup_scenario() {
		user_settings_.default_scenario_path = std::string(IO::ScenarioLocator::kBuiltInStartupScenario);
		refresh_preset_markers(false);
		persist_settings();
	}

	[[nodiscard]] static std::string sanitize_filename_stem(std::string_view name) {
		std::string stem;
		stem.reserve(name.size());
		for (const char c : name) {
			if (std::isalnum(static_cast<unsigned char>(c))) {
				stem.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			} else if (stem.empty() || stem.back() != '_') {
				stem.push_back('_');
			}
		}
		while (!stem.empty() && stem.back() == '_') {
			stem.pop_back();
		}
		if (stem.empty()) {
			stem = "scenario";
		}
		return stem;
	}

	[[nodiscard]] static std::string current_timestamp_string() {
		const auto now = std::chrono::system_clock::now();
		const std::time_t t = std::chrono::system_clock::to_time_t(now);
		std::tm tm_buf{};
#if defined(_WIN32)
		localtime_s(&tm_buf, &t);
#else
		localtime_r(&t, &tm_buf);
#endif
		std::ostringstream ss;
		ss << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S");
		return ss.str();
	}

	[[nodiscard]] static std::string bump_version(std::string_view version, int component) {
		int major = 1, minor = 0, patch = 0;
		std::sscanf(std::string(version).c_str(), "%d.%d.%d", &major, &minor, &patch);
		if (component == 0) {
			++major;
			minor = 0;
			patch = 0;
		} else if (component == 1) {
			++minor;
			patch = 0;
		} else {
			++patch;
		}
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%d.%d.%d", major, minor, patch);
		return std::string(buf);
	}

	static int description_wrap_callback(ImGuiInputTextCallbackData* data) noexcept {
		if (data->EventFlag != ImGuiInputTextFlags_CallbackAlways || data->BufTextLen == 0) {
			return 0;
		}
		constexpr float wrap_width = 300.0f;
		std::string reflowed;
		reflowed.reserve(static_cast<size_t>(data->BufTextLen) + 8);
		float line_width = 0.0f;
		size_t last_space_pos = std::string::npos;
		for (int i = 0; i < data->BufTextLen; ++i) {
			const char c = data->Buf[i];
			if (c == '\n') {
				reflowed.push_back(c);
				line_width = 0.0f;
				last_space_pos = std::string::npos;
				continue;
			}
			const float char_width = ImGui::CalcTextSize(&c, &c + 1).x;
			if (line_width + char_width > wrap_width && last_space_pos != std::string::npos) {
				reflowed[last_space_pos] = '\n';
				line_width = 0.0f;
				for (size_t k = last_space_pos + 1; k < reflowed.size(); ++k) {
					line_width += ImGui::CalcTextSize(&reflowed[k], &reflowed[k] + 1).x;
				}
				last_space_pos = std::string::npos;
			}
			if (c == ' ') {
				last_space_pos = reflowed.size();
			}
			reflowed.push_back(c);
			line_width += char_width;
		}
		if (reflowed.size() < static_cast<size_t>(data->BufSize)) {
			std::memcpy(data->Buf, reflowed.data(), reflowed.size());
			data->Buf[reflowed.size()] = '\0';
			data->BufTextLen = static_cast<int>(reflowed.size());
			data->BufDirty = true;
		}
		return 0;
	}

	void save_to_custom_path() {
		const bool file_exists = std::filesystem::exists(custom_path_buffer_);
		if (file_exists && !confirm_overwrite_custom_path_) {
			custom_save_feedback_ = "File already exists. Check the confirmation box above to overwrite it.";
			custom_save_feedback_is_error_ = true;
			return;
		}

		Orchestrator::CommandResult res{};
		orchestrator_.save_scenario_file(
			custom_path_buffer_,
			res,
			save_preset_author_[0] != '\0' ? save_preset_author_ : "Unknown",
			current_timestamp_string(),
			save_version_tag_,
			save_description_,
			save_output_fits_,
			save_output_hdf5_,
			save_output_vtk_,
			save_output_directory_
		);
		custom_save_feedback_is_error_ = !res.success;
		custom_save_feedback_ = res.success ? ("Saved to " + std::string(custom_path_buffer_)) : std::string(res.message);
		confirm_overwrite_custom_path_ = false;
	}

	void save_current_as_new_preset() {
		std::error_code ec;
		std::string target_dir(IO::ScenarioLocator::kDirectoryName);
		if (const auto located_dir = IO::ScenarioLocator::find_directory(); located_dir.has_value()) {
			target_dir = located_dir->generic_string();
		} else {
			std::filesystem::create_directories(target_dir, ec);
		}

		const std::string requested_name = (save_preset_name_[0] != '\0') ? std::string(save_preset_name_) : std::string("My Scenario");
		const std::string base_stem = sanitize_filename_stem(requested_name);

		std::string candidate_path;
		std::string candidate_scenario_name = requested_name;
		size_t suffix = 0;
		for (;;) {
			const std::string suffix_str = (suffix == 0) ? std::string() : ("_" + std::to_string(suffix));
			candidate_path = target_dir + "/" + base_stem + suffix_str + ".yaml";
			candidate_scenario_name = (suffix == 0) ? requested_name : (requested_name + " (" + std::to_string(suffix) + ")");

			const bool file_exists = std::filesystem::exists(candidate_path, ec);
			bool name_collides = false;
			for (const auto& existing : presets_) {
				if (existing.definition.scenario_name == candidate_scenario_name) {
					name_collides = true;
					break;
				}
			}
			if (!file_exists && !name_collides) {
				break;
			}
			++suffix;
			if (suffix > 9999) {
				save_feedback_message_ = "Unable to find an available preset name.";
				save_feedback_is_error_ = true;
				return;
			}
		}

		const std::string previous_scenario_name = orchestrator_.active_scenario_name();
		orchestrator_.set_active_scenario_name(candidate_scenario_name);

		Orchestrator::CommandResult res{};
		orchestrator_.save_scenario_file(
			candidate_path.c_str(),
			res,
			save_preset_author_[0] != '\0' ? save_preset_author_ : "Unknown",
			current_timestamp_string(),
			save_version_tag_,
			save_description_,
			save_output_fits_,
			save_output_hdf5_,
			save_output_vtk_,
			save_output_directory_
		);

		if (res.success) {
			orchestrator_.set_active_scenario_path(candidate_path);
		} else {
			orchestrator_.set_active_scenario_name(previous_scenario_name);
		}
		save_feedback_is_error_ = !res.success;
		save_feedback_message_ = res.success
			? ("Saved preset '" + candidate_scenario_name + "' to " + candidate_path)
			: std::string(res.message);

		if (res.success) {
			scan_scenario_directory();
			for (size_t i = 0; i < presets_.size(); ++i) {
				if (presets_[i].filepath == candidate_path) {
					selected_index_ = static_cast<int>(i);
					break;
				}
			}
		}
	}

	void apply_definition_to_save_fields(const IO::ScenarioDefinition& def) noexcept {
		std::snprintf(save_preset_name_, sizeof(save_preset_name_), "%s", def.scenario_name.c_str());
		std::snprintf(save_preset_author_, sizeof(save_preset_author_), "%s", def.author.empty() ? "Unknown" : def.author.c_str());
		std::snprintf(save_version_tag_, sizeof(save_version_tag_), "%s", def.version_tag.empty() ? "1.0.0" : def.version_tag.c_str());
		std::snprintf(save_description_, sizeof(save_description_), "%s", def.description.c_str());
		save_output_fits_ = def.output.fits_enabled;
		save_output_hdf5_ = def.output.hdf5_enabled;
		save_output_vtk_ = def.output.vtk_enabled;
		std::snprintf(save_output_directory_, sizeof(save_output_directory_), "%s", def.output.export_directory.empty() ? "./output" : def.output.export_directory.c_str());
		save_fields_initialized_ = true;
	}

	void suggest_metadata_from_live() noexcept {
		const IO::ScenarioDefinition live = orchestrator_.build_scenario_definition();
		const auto suggested = IO::ScenarioMetadataSuggester::suggest(live);
		std::snprintf(save_preset_name_, sizeof(save_preset_name_), "%s", suggested.name.c_str());
		std::snprintf(save_description_, sizeof(save_description_), "%s", suggested.description.c_str());
	}

	[[nodiscard]] IO::ScenarioDefinition build_live_scenario_for_save() noexcept {
		IO::ScenarioDefinition live = orchestrator_.build_scenario_definition(
			save_preset_author_[0] != '\0' ? save_preset_author_ : "Unknown",
			current_timestamp_string(),
			save_version_tag_[0] != '\0' ? save_version_tag_ : "1.0.0",
			save_description_,
			save_output_fits_,
			save_output_hdf5_,
			save_output_vtk_,
			save_output_directory_
		);
		if (save_preset_name_[0] != '\0') {
			live.scenario_name = save_preset_name_;
		}
		return live;
	}

	void save_updates_to_selected_preset(bool metadata_only) noexcept {
		if (edit_target_index_ < 0 || edit_target_index_ >= static_cast<int>(presets_.size())) {
			return;
		}
		const std::string target_path = presets_[static_cast<size_t>(edit_target_index_)].filepath;
		if (metadata_only) {
			IO::ScenarioDefinition updated = presets_[static_cast<size_t>(edit_target_index_)].definition;
			updated.scenario_name = (save_preset_name_[0] != '\0') ? std::string(save_preset_name_) : updated.scenario_name;
			updated.author = (save_preset_author_[0] != '\0') ? std::string(save_preset_author_) : std::string("Unknown");
			updated.version_tag = (save_version_tag_[0] != '\0') ? std::string(save_version_tag_) : std::string("1.0.0");
			updated.description = save_description_;
			updated.output.fits_enabled = save_output_fits_;
			updated.output.hdf5_enabled = save_output_hdf5_;
			updated.output.vtk_enabled = save_output_vtk_;
			if (save_output_directory_[0] != '\0') {
				updated.output.export_directory = save_output_directory_;
			}
			std::ofstream out(target_path);
			if (!out.is_open()) {
				save_feedback_is_error_ = true;
				save_feedback_message_ = "Failed to write scenario file: " + target_path;
				return;
			}
			out << IO::ScenarioSerializer::to_yaml(updated);
			save_feedback_is_error_ = false;
			save_feedback_message_ = "Updated metadata in " + target_path;
			if (active_preset_index_ == edit_target_index_) {
				orchestrator_.set_active_scenario_name(updated.scenario_name);
			}
		} else {
			const std::string previous_name = orchestrator_.active_scenario_name();
			const std::string new_name = (save_preset_name_[0] != '\0') ? std::string(save_preset_name_) : previous_name;
			orchestrator_.set_active_scenario_name(new_name);
			Orchestrator::CommandResult res{};
			orchestrator_.save_scenario_file(
				target_path.c_str(),
				res,
				save_preset_author_[0] != '\0' ? save_preset_author_ : "Unknown",
				current_timestamp_string(),
				save_version_tag_[0] != '\0' ? save_version_tag_ : "1.0.0",
				save_description_,
				save_output_fits_,
				save_output_hdf5_,
				save_output_vtk_,
				save_output_directory_
			);
			if (res.success) {
				orchestrator_.set_active_scenario_path(target_path);
				save_feedback_is_error_ = false;
				save_feedback_message_ = "Overwrote " + target_path + " with live simulation state.";
			} else {
				orchestrator_.set_active_scenario_name(previous_name);
				save_feedback_is_error_ = true;
				save_feedback_message_ = std::string(res.message);
			}
		}

		confirm_overwrite_selected_preset_ = false;
		if (!save_feedback_is_error_) {
			scan_scenario_directory();
			const int updated_idx = locate_preset_by_path(target_path);
			if (updated_idx >= 0) {
				edit_target_index_ = updated_idx;
				selected_index_ = updated_idx;
			}
		}
	}

	void render_diff_view(const IO::ScenarioDiffReport& report, const char* id_prefix) noexcept {
		ImGui::PushID(id_prefix);
		if (report.empty()) {
			ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.5f, 1.0f), "No differences (identical to file).");
			ImGui::PopID();
			return;
		}

		ImGui::TextColored(ImVec4(0.95f, 0.8f, 0.35f, 1.0f), "%zu changes", report.total_count());
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.5f, 1.0f), "(+%zu added", report.added_count);
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "-%zu removed", report.removed_count);
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "~%zu modified)", report.modified_count);

		const char* cat_filters[] = {
			"All Categories", "Metadata", "Units", "Spacetime", "Clock & Time", "Integrator",
			"Accretion Disk", "Relativistic Jet", "Lighting", "Skybox", "Dark Matter",
			"Cosmology", "Interactions", "Observers", "Bodies & Sources", "Patterns", "Export Options"
		};
		ImGui::SetNextItemWidth(175.0f);
		ImGui::Combo("##DiffCatFilter", &diff_category_filter_, cat_filters, IM_ARRAYSIZE(cat_filters));
		ImGui::SameLine();
		ImGui::SetNextItemWidth(std::max(ImGui::GetContentRegionAvail().x, 100.0f));
		ImGui::InputTextWithHint("##DiffSearchFilter", "Filter diff properties...", diff_search_filter_, sizeof(diff_search_filter_));

		const float table_h = std::min(240.0f, std::max(90.0f, static_cast<float>(report.entries.size()) * 22.0f + 32.0f));
		if (ImGui::BeginTable("##ScenarioDiffTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp, ImVec2(0.0f, table_h))) {
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("Kind", ImGuiTableColumnFlags_WidthFixed, 68.0f);
			ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 0.38f);
			ImGui::TableSetupColumn("Before (File)", ImGuiTableColumnFlags_WidthStretch, 0.31f);
			ImGui::TableSetupColumn("After (Current)", ImGuiTableColumnFlags_WidthStretch, 0.31f);
			ImGui::TableHeadersRow();

			for (const auto& entry : report.entries) {
				if (diff_category_filter_ > 0 && static_cast<int>(entry.category) != (diff_category_filter_ - 1)) {
					continue;
				}
				if (diff_search_filter_[0] != '\0') {
					if (entry.label.find(diff_search_filter_) == std::string::npos &&
					    entry.old_value.find(diff_search_filter_) == std::string::npos &&
					    entry.new_value.find(diff_search_filter_) == std::string::npos) {
						continue;
					}
				}
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0);
				if (entry.kind == IO::ScenarioDiffKind::Added) {
					ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.5f, 1.0f), "+ Added");
				} else if (entry.kind == IO::ScenarioDiffKind::Removed) {
					ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "- Removed");
				} else {
					ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "~ Changed");
				}
				ImGui::TableSetColumnIndex(1);
				ImGui::TextWrapped("[%s] %s", IO::scenario_diff_category_name(entry.category), entry.label.c_str());
				ImGui::TableSetColumnIndex(2);
				ImGui::TextColored(ImVec4(0.75f, 0.75f, 0.78f, 1.0f), "%s", entry.old_value.c_str());
				ImGui::TableSetColumnIndex(3);
				ImGui::TextColored(ImVec4(0.95f, 0.95f, 1.0f, 1.0f), "%s", entry.new_value.c_str());
			}
			ImGui::EndTable();
		}
		ImGui::PopID();
	}

	static void kv_row(const char* key, const std::string& val) noexcept {
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);
		ImGui::TextDisabled("%s", key);
		ImGui::TableSetColumnIndex(1);
		ImGui::TextWrapped("%s", val.c_str());
	}

	void render_scenario_detail_panel(const ScenarioFileItem& item, const IO::ScenarioDefinition& def, bool detail_is_active, bool detail_is_startup) noexcept {
		const auto& unit_prefs = orchestrator_.unit_preferences();
		const double meters_per_l = orchestrator_.constants_engine().length_scale();
		const double kg_per_m = orchestrator_.constants_engine().mass_scale();
		const double speed_scale = orchestrator_.constants_engine().speed_scale();

		ImGui::TextColored(detail_is_active ? ImVec4(0.4f, 0.85f, 1.0f, 1.0f) : ImVec4(0.35f, 1.0f, 0.5f, 1.0f), "%s", def.scenario_name.c_str());
		if (detail_is_active) {
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "[Active]");
		}
		if (detail_is_startup) {
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.35f, 1.0f), "[Startup]");
		}

		ImGui::TextDisabled("File: %s | Version: %s | Author: %s%s",
			item.filename.c_str(),
			def.version_tag.empty() ? "Unversioned" : def.version_tag.c_str(),
			def.author.empty() ? "Unknown" : def.author.c_str(),
			def.created_at.empty() ? "" : (" | Created: " + def.created_at).c_str());

		if (!def.description.empty()) {
			ImGui::Spacing();
			ImGui::TextWrapped("%s", def.description.c_str());
		}

		ImGui::Spacing();
		if (ImGui::Button("Load Scenario", ImVec2(140.0f, 28.0f))) {
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_load_scenario(item.filepath)));
		}
		render_setting_tooltip("Load and activate this validated scenario from disk into the simulation core.");
		ImGui::SameLine();
		if (ImGui::Button("Edit in Save & Export", ImVec2(165.0f, 28.0f))) {
			edit_target_index_ = selected_index_;
			confirm_overwrite_selected_preset_ = false;
			apply_definition_to_save_fields(def);
			request_switch_to_save_tab_ = true;
		}
		render_setting_tooltip("Opens this scenario in the Save & Export tab to edit metadata, inspect changes, or overwrite it.");
		ImGui::SameLine();
		ImGui::BeginDisabled(detail_is_startup);
		if (ImGui::Button(detail_is_startup ? "Startup Scenario" : "Set As Startup", ImVec2(145.0f, 28.0f))) {
			assign_startup_scenario(item.filepath);
		}
		ImGui::EndDisabled();
		render_setting_tooltip("Sets this scenario to load automatically on application startup.");

		ImGui::Separator();

		const std::string& m = def.metric_type;
		const bool is_minkowski = (m.find("Minkowski") != std::string::npos);
		const bool is_kerr_family = (m.find("Kerr") != std::string::npos);
		const bool is_charged = (m.find("Reissner") != std::string::npos || m.find("Newman") != std::string::npos);
		const bool is_desitter = (m.find("de Sitter") != std::string::npos || m.find("DeSitter") != std::string::npos || m.find("FLRW") != std::string::npos || m.find("Quintessence") != std::string::npos || m.find("Chaplygin") != std::string::npos);
		const bool is_wormhole = (m.find("Morris") != std::string::npos || m.find("Wormhole") != std::string::npos);
		const bool is_warp = (m.find("Alcubierre") != std::string::npos || m.find("Warp") != std::string::npos);
		const bool is_teves = (m.find("TeVeS") != std::string::npos);
		const bool is_quantum = (m.find("Null-Cone") != std::string::npos || m.find("Quantum") != std::string::npos);
		const bool is_ltb = (m.find("Lemaitre") != std::string::npos);
		const bool uses_central_mass = !is_minkowski && !is_wormhole && !is_warp && !is_ltb && (m.find("FLRW") == std::string::npos) && (m.find("Quintessence") == std::string::npos) && (m.find("Chaplygin") == std::string::npos);

		if (ImGui::CollapsingHeader("Spacetime, Constants & Integrator", ImGuiTreeNodeFlags_DefaultOpen)) {
			if (ImGui::BeginTable("##SpacetimeTable", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
				ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthFixed, 190.0f);
				ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);

				kv_row("Metric Manifold", def.metric_type);
				if (uses_central_mass) {
					if (def.central_mass > 0.0) {
						char buf[128];
						const std::string m_disp = Units::format_mass(def.central_mass * kg_per_m, unit_prefs.mass);
						std::snprintf(buf, sizeof(buf), "%.4g (%s)", def.central_mass, m_disp.c_str());
						kv_row("Central Mass (M)", buf);

						const double a_clamped = is_kerr_family ? std::clamp(def.central_spin, -0.9999 * def.central_mass, 0.9999 * def.central_mass) : 0.0;
						const double q_val = is_charged ? def.central_charge : 0.0;
						const double rh = def.central_mass + std::sqrt(std::max(def.central_mass * def.central_mass - a_clamped * a_clamped - q_val * q_val, 0.0));
						const std::string rh_disp = Units::format_distance(rh * meters_per_l, unit_prefs.distance);
						std::snprintf(buf, sizeof(buf), "%.4g M (%s)", rh / def.central_mass, rh_disp.c_str());
						kv_row("Event Horizon (r+)", buf);

						const double isco = Optics::DiskThermalProfile::kerr_isco_radius(def.central_mass, a_clamped);
						const std::string isco_disp = Units::format_distance(isco * meters_per_l, unit_prefs.distance);
						std::snprintf(buf, sizeof(buf), "%.4g M (%s)", isco / def.central_mass, isco_disp.c_str());
						kv_row("Prograde ISCO", buf);
					} else {
						kv_row("Central Black Hole", "Disabled (M = 0)");
					}
				}
				if (is_kerr_family && def.central_mass > 0.0) {
					char buf[96];
					std::snprintf(buf, sizeof(buf), "%.4g (a/M = %.4f)", def.central_spin, def.central_spin / def.central_mass);
					kv_row("Central Spin (a)", buf);
				}
				if (is_charged) {
					char buf[96];
					std::snprintf(buf, sizeof(buf), "%.4g (%s)", def.central_charge, Units::format_charge(def.central_charge, unit_prefs.charge).c_str());
					kv_row("Central Charge (Q)", buf);
				}
				if (is_desitter) {
					char buf[64];
					std::snprintf(buf, sizeof(buf), "%.4e", def.cosmological_lambda);
					kv_row("Cosmological Lambda", buf);
				}
				if (is_wormhole) {
					char buf[128];
					std::snprintf(buf, sizeof(buf), "%.4g (%s) | Tidal Phi0 = %.4g", def.wormhole_throat, Units::format_distance(def.wormhole_throat * meters_per_l, unit_prefs.distance).c_str(), def.wormhole_tidal_potential);
					kv_row("Wormhole Throat (b0)", buf);
				}
				if (is_warp) {
					char buf[160];
					std::snprintf(buf, sizeof(buf), "%.4g c (%s) | R = %.4g, sigma = %.4g", def.warp_velocity, Units::format_velocity(def.warp_velocity * speed_scale, unit_prefs.velocity).c_str(), def.warp_bubble_radius, def.warp_wall_sharpness);
					kv_row("Warp Bubble", buf);
				}
				if (is_teves) {
					char buf[64];
					std::snprintf(buf, sizeof(buf), "%.4e", def.teves_critical_acceleration);
					kv_row("TeVeS Critical a0", buf);
				}
				if (is_quantum) {
					char buf[128];
					std::snprintf(buf, sizeof(buf), "gamma0=%.4g, l_P=%.4g, alpha=%.4g, chi=%.4g", def.quantum_gamma0, def.quantum_l_planck, def.quantum_alpha_loop, def.quantum_chi_anom);
					kv_row("Quantum Parameters", buf);
				}
				{
					char buf[128];
					std::snprintf(buf, sizeof(buf), "c = %.9g, G = %.9g (Units: %s, %s, %s)", def.speed_of_light, def.gravitational_constant, def.units.distance_unit.c_str(), def.units.mass_unit.c_str(), def.units.time_unit.c_str());
					kv_row("Constants & Units", buf);
				}
				{
					char buf[128];
					std::snprintf(buf, sizeof(buf), "%s | Warp: %.4gx | Rate: %.0f Hz", def.time.is_paused ? "Paused" : "Running", def.time.warp_factor, def.time.tick_rate_hz);
					kv_row("Simulation Clock", buf);
				}
				{
					char buf[160];
					std::snprintf(buf, sizeof(buf), "%s | rtol=%.2e, atol=%.2e, step=[%.2e, %.2e]", def.integrator.scheme.c_str(), def.integrator.relative_tolerance, def.integrator.absolute_tolerance, def.integrator.min_step, def.integrator.max_step);
					kv_row("ODE Integrator", buf);
				}
				ImGui::EndTable();
			}
		}

		size_t body_count = 0;
		size_t source_count = 0;
		size_t disabled_count = 0;
		for (const auto& b : def.bodies) {
			if (!b.enabled) ++disabled_count;
			if (b.is_spacetime_source) ++source_count;
			else ++body_count;
		}

		if (ImGui::CollapsingHeader("Astrophysical Features & Subsystems", ImGuiTreeNodeFlags_DefaultOpen)) {
			if (ImGui::BeginTable("##SubsystemsTable", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
				ImGui::TableSetupColumn("Subsystem", ImGuiTableColumnFlags_WidthFixed, 190.0f);
				ImGui::TableSetupColumn("Configuration", ImGuiTableColumnFlags_WidthStretch);

				if (def.has_primary_disk && def.primary_disk.enabled) {
					const char* hydro = (def.primary_disk.hydro_model == 1U) ? "Novikov-Thorne" : ((def.primary_disk.hydro_model == 2U) ? "Fishbone-Moncrief Torus" : "Thin Radiative");
					char buf[160];
					std::snprintf(buf, sizeof(buf), "%s | %.2f ISCO .. %.1f M | Peak %.0f K | Bright %.2f", hydro, static_cast<double>(def.primary_disk.inner_radius_scale), static_cast<double>(def.primary_disk.outer_radius_mass_units), static_cast<double>(def.primary_disk.peak_temperature_k), static_cast<double>(def.primary_disk.brightness));
					kv_row("Primary Accretion Disk", buf);
				} else {
					kv_row("Primary Accretion Disk", "Disabled");
				}

				if (def.has_primary_jet && def.primary_jet.enabled) {
					char buf[160];
					std::snprintf(buf, sizeof(buf), "B=%.2e T | sigma=%.2f | Gamma_max=%.1f | R_out=%.1f M", static_cast<double>(def.primary_jet.horizon_field_tesla), static_cast<double>(def.primary_jet.magnetization), static_cast<double>(def.primary_jet.lorentz_factor_max), static_cast<double>(def.primary_jet.outer_radius_mass_units));
					kv_row("Blandford-Znajek Jet", buf);
				} else {
					kv_row("Blandford-Znajek Jet", "Disabled");
				}

				if (def.has_dark_matter && def.dark_matter.enabled) {
					char buf[160];
					std::snprintf(buf, sizeof(buf), "%zu halo(s) | Lensing %s (%.2fx) | Glow %s | N-Body %s", def.dark_matter.halos.size(), def.dark_matter.lensing_enabled ? "On" : "Off", def.dark_matter.lensing_strength, def.dark_matter.visualization_enabled ? "On" : "Off", def.dark_matter.affects_bodies ? "On" : "Off");
					kv_row("Dark Matter Field", buf);
				} else {
					kv_row("Dark Matter Field", "Disabled");
				}

				if (def.has_cosmology && (def.cosmology.evap_enabled || is_ltb || m.find("Quintessence") != std::string::npos || m.find("Chaplygin") != std::string::npos)) {
					char buf[160];
					std::snprintf(buf, sizeof(buf), "Hawking Evap: %s | LTB H0=%.3g, R=%.1f | Omega_m=%.2f", def.cosmology.evap_enabled ? "Active" : "Off", def.cosmology.ltb_hubble0, def.cosmology.ltb_void_radius, def.cosmology.de_omega_matter);
					kv_row("Cosmology & Evaporation", buf);
				}

				{
					std::vector<std::string> active_inter;
					if (def.interactions.electricity_enabled) active_inter.push_back("Electricity");
					if (def.interactions.magnetism_enabled) active_inter.push_back("Magnetism");
					if (def.interactions.collisions_enabled) active_inter.push_back("Collisions");
					if (def.interactions.thermodynamics_enabled) active_inter.push_back("Thermodynamics");
					if (def.interactions.fragmentation_enabled) active_inter.push_back("Fragmentation");
					if (def.interactions.annihilation_enabled) active_inter.push_back("Annihilation");
					std::string inter_str;
					if (active_inter.empty()) {
						inter_str = "None (pure gravitational N-body)";
					} else {
						for (size_t i = 0; i < active_inter.size(); ++i) {
							if (i > 0) inter_str += ", ";
							inter_str += active_inter[i];
						}
					}
					kv_row("Physical Interactions", inter_str);
				}

				if (def.has_skybox) {
					std::vector<std::string> sky_parts;
					if (def.skybox.stars_enabled) sky_parts.push_back("Stars");
					if (def.skybox.nebulae_enabled) sky_parts.push_back("Nebulae");
					if (def.skybox.galaxies_enabled) sky_parts.push_back("Galaxies");
					if (def.skybox.clusters_enabled) sky_parts.push_back("Clusters");
					if (def.skybox.dust_enabled) sky_parts.push_back("Dust");
					if (def.skybox.grid_enabled) sky_parts.push_back("Grid");
					std::string sky_str = def.skybox.enabled ? "Enabled (" : "Disabled (";
					for (size_t i = 0; i < sky_parts.size(); ++i) {
						if (i > 0) sky_str += ", ";
						sky_str += sky_parts[i];
					}
					sky_str += ")";
					kv_row("Skybox & Environment", sky_str);
				}

				if (def.has_lighting) {
					const char* light_modes[] = {"Central Source", "Fixed Direction", "Fixed Point", "Camera Headlight", "Nearest Emissive", "Specific Body", "Unlit"};
					const uint32_t lm = std::min<uint32_t>(def.lighting.source_mode, 6U);
					char buf[160];
					std::snprintf(buf, sizeof(buf), "%s | Intensity %.2f | Shadows %s | Body Emission %s", light_modes[lm], def.lighting.intensity, def.lighting.body_shadows_enabled ? "On" : "Off", def.lighting.body_emission_lighting_enabled ? "On" : "Off");
					kv_row("Lighting System", buf);
				}
				ImGui::EndTable();
			}
		}

		char bodies_hdr[96];
		std::snprintf(bodies_hdr, sizeof(bodies_hdr), "Bodies (%zu), Black Holes (%zu) & Patterns (%zu)###BodiesDetailHdr", body_count, source_count, def.patterns.size());
		if (ImGui::CollapsingHeader(bodies_hdr)) {
			if (def.bodies.empty() && def.patterns.empty()) {
				ImGui::TextDisabled("No bodies, independent sources, or procedural patterns defined.");
			}
			if (!def.bodies.empty() && ImGui::BeginTable("##ScenarioBodiesTable", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
				ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.28f);
				ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 68.0f);
				ImGui::TableSetupColumn("Mass", ImGuiTableColumnFlags_WidthStretch, 0.22f);
				ImGui::TableSetupColumn("Orbit r", ImGuiTableColumnFlags_WidthStretch, 0.22f);
				ImGui::TableSetupColumn("Features", ImGuiTableColumnFlags_WidthStretch, 0.28f);
				ImGui::TableHeadersRow();

				for (const auto& b : def.bodies) {
					const double bx = b.initial_position[1];
					const double by = b.initial_position[2];
					const double bz = b.initial_position[3];
					const double bdist = std::sqrt(bx * bx + by * by + bz * bz);
					const bool has_disk = b.disk_enabled || (b.has_disk_detail && b.disk_detail.enabled);
					std::string feat;
					if (!b.enabled) feat += "Disabled ";
					if (has_disk) feat += "[Disk] ";
					if (!b.surface_layers.empty()) feat += "[Layers:" + std::to_string(b.surface_layers.size()) + "] ";
					if (b.has_emission_config && b.emission_config.illuminates_others) feat += "[Emissive] ";
					if (b.has_extended_physics) feat += "[ExtPhys] ";
					if (feat.empty()) feat = "Standard";

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::Text("%s (#%u)", b.name.c_str(), b.body_id);
					ImGui::TableSetColumnIndex(1);
					ImGui::TextColored(b.is_spacetime_source ? ImVec4(1.0f, 0.7f, 0.35f, 1.0f) : ImVec4(0.5f, 0.9f, 0.6f, 1.0f), "%s", b.is_spacetime_source ? "Source" : "Body");
					ImGui::TableSetColumnIndex(2);
					ImGui::Text("%s", Units::format_mass(b.mass * kg_per_m, unit_prefs.mass, 3).c_str());
					ImGui::TableSetColumnIndex(3);
					ImGui::Text("%s", Units::format_distance(bdist * meters_per_l, unit_prefs.distance, 3).c_str());
					ImGui::TableSetColumnIndex(4);
					ImGui::TextDisabled("%s", feat.c_str());
				}
				ImGui::EndTable();
			}
			if (!def.patterns.empty()) {
				ImGui::Spacing();
				for (const auto& pat : def.patterns) {
					ImGui::BulletText("%s (%u objects, preset: %s, archetype: %s)", pat.pattern_type.c_str(), pat.object_count, pat.preset.c_str(), pat.archetype.c_str());
				}
			}
			if (disabled_count > 0) {
				ImGui::TextDisabled("%zu body(ies) are disabled by default in this scenario.", disabled_count);
			}
		}

		if (!def.observers.empty() && ImGui::CollapsingHeader("Observers")) {
			for (const auto& obs : def.observers) {
				const double ox = obs.position[1];
				const double oy = obs.position[2];
				const double oz = obs.position[3];
				const double odist = std::sqrt(ox * ox + oy * oy + oz * oz);
				ImGui::BulletText("%s: r = %s | pos = (%.3g, %.3g, %.3g) | FOV = %.1f deg | %u x %u",
					obs.name.c_str(),
					Units::format_distance(odist * meters_per_l, unit_prefs.distance, 3).c_str(),
					ox, oy, oz, obs.field_of_view_deg, obs.resolution_x, obs.resolution_y);
			}
		}

		if (ImGui::CollapsingHeader("Comparison With Live Simulation")) {
			const IO::ScenarioDefinition live = orchestrator_.build_scenario_definition();
			const IO::ScenarioDiffReport diff = IO::ScenarioDiffEngine::compare(def, live, false);
			render_diff_view(diff, "CatalogLiveDiff");
		}
	}
};

}
