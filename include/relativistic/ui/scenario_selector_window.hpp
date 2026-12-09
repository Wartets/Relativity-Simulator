#pragma once

#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/orchestrator/command.hpp"
#include "relativistic/io/scenario/scenario_serializer.hpp"
#include "relativistic/io/scenario/scenario_locator.hpp"
#include "relativistic/io/user_settings.hpp"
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
			const ImGuiTabItemFlags browse_flags = (restore_active_tab_ && active_tab_ == 0) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
			const ImGuiTabItemFlags save_flags = (restore_active_tab_ && active_tab_ == 1) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
			restore_active_tab_ = false;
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
				ImGui::TextColored(detail_is_active ? ImVec4(0.4f, 0.85f, 1.0f, 1.0f) : ImVec4(0.3f, 1.0f, 0.5f, 1.0f), "%s", def.scenario_name.c_str());
				if (detail_is_active) {
					ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "Currently active scenario");
				}
				if (detail_is_startup) {
					ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.35f, 1.0f), "Loaded automatically at startup");
				}
				ImGui::TextDisabled("File: %s", item.filename.c_str());
				ImGui::TextDisabled("Author: %s", def.author.empty() ? "Unknown" : def.author.c_str());
				ImGui::TextDisabled("Version: %s", def.version_tag.empty() ? "Unversioned" : def.version_tag.c_str());
				if (!def.created_at.empty()) {
					ImGui::TextDisabled("Created: %s", def.created_at.c_str());
				}
				ImGui::Spacing();
				ImGui::TextWrapped("%s", def.description.c_str());
				ImGui::Spacing();
				ImGui::Separator();

				const auto& unit_prefs = orchestrator_.unit_preferences();
				const double meters_per_l = orchestrator_.constants_engine().length_scale();
				const double kg_per_m = orchestrator_.constants_engine().mass_scale();

				ImGui::TextColored(ImVec4(0.3f, 0.85f, 1.0f, 1.0f), "Spacetime & Physical Constants:");
				ImGui::Text("Metric Manifold:      %s", def.metric_type.c_str());
				const std::string mass_str = Units::format_mass(def.central_mass * kg_per_m, unit_prefs.mass);
				ImGui::Text("Central Mass (M):     %.4g (%s)", def.central_mass, mass_str.c_str());
				ImGui::Text("Central Spin (a):     %.4g", def.central_spin);
				const std::string charge_str = Units::format_charge(def.central_charge, unit_prefs.charge);
				ImGui::Text("Central Charge (Q):   %.4g (%s)", def.central_charge, charge_str.c_str());
				if (def.metric_type.find("de Sitter") != std::string::npos || def.cosmological_lambda != 0.0) {
					ImGui::Text("Cosmological Lambda:  %.4e", def.cosmological_lambda);
				}
				if (def.metric_type.find("Wormhole") != std::string::npos || def.metric_type.find("Morris") != std::string::npos || def.wormhole_throat != 0.0) {
					const std::string throat_str = Units::format_distance(def.wormhole_throat * meters_per_l, unit_prefs.distance);
					ImGui::Text("Wormhole Throat (b0): %.4g (%s)", def.wormhole_throat, throat_str.c_str());
				}
				if (def.metric_type.find("Wormhole") != std::string::npos || def.metric_type.find("Morris") != std::string::npos || def.wormhole_tidal_potential != 0.0) {
					ImGui::Text("Wormhole Redshift:    %.4g", def.wormhole_tidal_potential);
				}
				if (def.metric_type.find("Warp") != std::string::npos || def.metric_type.find("Alcubierre") != std::string::npos || def.warp_velocity != 0.0) {
					const std::string vel_str = Units::format_velocity(def.warp_velocity * orchestrator_.constants_engine().sim_speed_of_light(), unit_prefs.velocity);
					ImGui::Text("Warp Velocity (vs):   %.4g c (%s)", def.warp_velocity, vel_str.c_str());
					ImGui::Text("Warp Bubble Radius:   %.4g | Wall Sharpness: %.4g", def.warp_bubble_radius, def.warp_wall_sharpness);
				}
				if (def.metric_type.find("TeVeS") != std::string::npos) {
					ImGui::Text("TeVeS Critical a0:    %.4e", def.teves_critical_acceleration);
				}
				if (def.metric_type.find("Quantum") != std::string::npos || def.metric_type.find("Null-Cone") != std::string::npos || def.metric_type.find("NullCone") != std::string::npos) {
					ImGui::Text("Quantum (gamma0, lP): %.4g, %.4g", def.quantum_gamma0, def.quantum_l_planck);
					ImGui::Text("Quantum (alpha, chi): %.4g, %.4g", def.quantum_alpha_loop, def.quantum_chi_anom);
				}
				ImGui::Text("Speed of Light (c):   %.9g", def.speed_of_light);
				ImGui::Text("Gravitational (G):    %.9g", def.gravitational_constant);
				ImGui::Text("Clock State:          %s | Warp: %.4gx | Rate: %.0f Hz", def.time.is_paused ? "Paused" : "Running", def.time.warp_factor, def.time.tick_rate_hz);

				ImGui::Spacing();
				ImGui::TextColored(ImVec4(0.3f, 0.85f, 1.0f, 1.0f), "Integrator Configuration:");
				ImGui::Text("Scheme:               %s", def.integrator.scheme.c_str());
				ImGui::Text("Initial Step:         %.4g", def.integrator.initial_step);
				ImGui::Text("Step Bounds:          [%.2e, %.2e]", def.integrator.min_step, def.integrator.max_step);
				ImGui::Text("Tolerances (rel/abs): %.2e / %.2e", def.integrator.relative_tolerance, def.integrator.absolute_tolerance);

				ImGui::Spacing();
				ImGui::TextColored(ImVec4(0.3f, 0.85f, 1.0f, 1.0f), "Observers (%zu):", def.observers.size());
				for (size_t oi = 0; oi < def.observers.size(); ++oi) {
					const auto& obs = def.observers[oi];
					const double ox = obs.position[1];
					const double oy = obs.position[2];
					const double oz = obs.position[3];
					const double odist = std::sqrt(ox * ox + oy * oy + oz * oz);
					const std::string dist_str = Units::format_distance(odist * meters_per_l, unit_prefs.distance);
					ImGui::BulletText("%s:", obs.name.c_str());
					ImGui::Text("  Position: (%.4g, %.4g, %.4g) [r = %s]", ox, oy, oz, dist_str.c_str());
					if (obs.has_explicit_orientation) {
						constexpr double deg_to_rad = std::numbers::pi / 180.0;
						const double p_rad = obs.orientation[0] * deg_to_rad;
						const double y_rad = obs.orientation[1] * deg_to_rad;
						const double fwd_x = std::cos(p_rad) * std::cos(y_rad);
						const double fwd_y = std::cos(p_rad) * std::sin(y_rad);
						const double fwd_z = std::sin(p_rad);
						ImGui::Text("  Orientation: Pitch=%.2f deg, Yaw=%.2f deg, Roll=%.2f deg", obs.orientation[0], obs.orientation[1], obs.orientation[2]);
						ImGui::Text("  Gaze Vector: (%.3f, %.3f, %.3f)", fwd_x, fwd_y, fwd_z);
					} else {
						const double d_tot = std::max(odist, 1e-9);
						const double auto_yaw = std::atan2(-oy, -ox) * (180.0 / std::numbers::pi);
						const double auto_pitch = std::asin(std::clamp(-oz / d_tot, -0.9999, 0.9999)) * (180.0 / std::numbers::pi);
						ImGui::Text("  Orientation: Auto-targeted to origin (Pitch=%.2f deg, Yaw=%.2f deg)", auto_pitch, auto_yaw);
					}
					ImGui::Text("  FOV: %.1f deg | Resolution: %u x %u", obs.field_of_view_deg, obs.resolution_x, obs.resolution_y);
					ImGui::Text("  Four-Velocity: (%.3f, %.3f, %.3f, %.3f)", obs.four_velocity[0], obs.four_velocity[1], obs.four_velocity[2], obs.four_velocity[3]);
				}

				ImGui::Spacing();
				ImGui::TextColored(ImVec4(0.3f, 0.85f, 1.0f, 1.0f), "Bodies & Sources (%zu):", def.bodies.size());
				if (!def.bodies.empty() && ImGui::TreeNode("BodyCatalogDetail", "Detailed Body & Source Catalog")) {
					for (const auto& b : def.bodies) {
						const double bx = b.initial_position[1];
						const double by = b.initial_position[2];
						const double bz = b.initial_position[3];
						const double bdist = std::sqrt(bx * bx + by * by + bz * bz);
						const double bspeed = std::sqrt(b.initial_velocity[1] * b.initial_velocity[1] + b.initial_velocity[2] * b.initial_velocity[2] + b.initial_velocity[3] * b.initial_velocity[3]);
						const std::string bmass_str = Units::format_mass(b.mass * kg_per_m, unit_prefs.mass);
						const std::string brad_str = Units::format_distance(b.radius * meters_per_l, unit_prefs.distance);
						const std::string bdist_str = Units::format_distance(bdist * meters_per_l, unit_prefs.distance);
						const std::string bspd_str = Units::format_velocity(bspeed * orchestrator_.constants_engine().sim_speed_of_light(), unit_prefs.velocity);
						const bool has_disk = b.disk_enabled || (b.has_disk_detail && b.disk_detail.enabled);
						ImGui::BulletText("%s [%s #%u] - %s", b.name.c_str(), b.is_spacetime_source ? "Source" : "Body", b.body_id, b.enabled ? "Enabled" : "Disabled");
						ImGui::Text("  Mass: %s (%.4g) | Radius: %s (%.4g)", bmass_str.c_str(), b.mass, brad_str.c_str(), b.radius);
						ImGui::Text("  Position: (%.4g, %.4g, %.4g) [r = %s]", bx, by, bz, bdist_str.c_str());
						ImGui::Text("  Velocity: (%.4g, %.4g, %.4g) [|v| = %s]", b.initial_velocity[1], b.initial_velocity[2], b.initial_velocity[3], bspd_str.c_str());
						if (b.is_spacetime_source) {
							ImGui::Text("  Kerr Spin (a/M): %.4f | Charge: %.4g | Disk: %s", b.spin, b.charge, has_disk ? "Enabled" : "Off");
						} else if (has_disk || !b.surface_layers.empty() || b.has_emission_config || b.has_extended_physics) {
							ImGui::Text("  Surface Layers: %zu | Emission Cfg: %s | Extended Physics: %s", b.surface_layers.size(), b.has_emission_config ? "Yes" : "No", b.has_extended_physics ? "Yes" : "No");
						}
						if (b.temperature > 0.0) {
							const std::string btemp_str = Units::format_temperature(b.temperature, unit_prefs.temperature);
							ImGui::Text("  Temperature: %s | Heat Cap: %.3e", btemp_str.c_str(), b.heat_capacity);
						}
						if (!b.composition.empty()) {
							ImGui::Text("  Composition: %s", b.composition.c_str());
						}
					}
					ImGui::TreePop();
				}

				if (!def.patterns.empty() && ImGui::TreeNode("PatternsPreview", "Procedural Patterns (%zu)", def.patterns.size())) {
					for (const auto& pat : def.patterns) {
						ImGui::BulletText("%s (%u objects, preset: %s, archetype: %s)", pat.pattern_type.c_str(), pat.object_count, pat.preset.c_str(), pat.archetype.c_str());
					}
					ImGui::TreePop();
				}

				if (def.has_primary_disk && ImGui::TreeNode("PrimaryDiskPreview", "Primary Accretion Disk")) {
					ImGui::Text("Enabled: %s | Hydro Model: %u", def.primary_disk.enabled ? "Yes" : "No", def.primary_disk.hydro_model);
					ImGui::Text("Extent: %.2f ISCO .. %.1f M | Peak Temp: %.0f K", static_cast<double>(def.primary_disk.inner_radius_scale), static_cast<double>(def.primary_disk.outer_radius_mass_units), static_cast<double>(def.primary_disk.peak_temperature_k));
					ImGui::Text("Brightness: %.2f | Opacity: %.2f | Beaming: %.2f", static_cast<double>(def.primary_disk.brightness), static_cast<double>(def.primary_disk.opacity_scale), static_cast<double>(def.primary_disk.doppler_beaming_exponent));
					ImGui::TreePop();
				}

				if (def.has_primary_jet && ImGui::TreeNode("PrimaryJetPreview", "Blandford-Znajek Jet Magnetosphere")) {
					ImGui::Text("Enabled: %s | Geometry: %u | Emission Model: %u", def.primary_jet.enabled ? "Yes" : "No", def.primary_jet.geometry, def.primary_jet.emission_model);
					ImGui::Text("Horizon Field: %.3e T | Magnetization: %.2f | Max Gamma: %.2f", static_cast<double>(def.primary_jet.horizon_field_tesla), static_cast<double>(def.primary_jet.magnetization), static_cast<double>(def.primary_jet.lorentz_factor_max));
					ImGui::Text("Outer Radius: %.1f M | Footpoint Edge: %.1f deg | Brightness: %.2f", static_cast<double>(def.primary_jet.outer_radius_mass_units), static_cast<double>(def.primary_jet.footpoint_edge_deg), static_cast<double>(def.primary_jet.brightness));
					ImGui::TreePop();
				}

				if (def.has_skybox && ImGui::TreeNode("SkyboxPreview", "Skybox & Environment")) {
					ImGui::Text("Enabled: %s | Stars: %s (Density %.2f) | Nebulae: %s (%.2f)", def.skybox.enabled ? "Yes" : "No", def.skybox.stars_enabled ? "Yes" : "No", def.skybox.star_density, def.skybox.nebulae_enabled ? "Yes" : "No", def.skybox.nebula_intensity);
					ImGui::Text("Galaxies: %s | Clusters: %s | Dust: %s | Grid: %s | Seed: %u", def.skybox.galaxies_enabled ? "Yes" : "No", def.skybox.clusters_enabled ? "Yes" : "No", def.skybox.dust_enabled ? "Yes" : "No", def.skybox.grid_enabled ? "Yes" : "No", def.skybox.seed);
					ImGui::TreePop();
				}

				if (def.has_lighting && ImGui::TreeNode("LightingPreview", "Lighting System")) {
					ImGui::Text("Source Mode: %u | Attenuation: %u | Intensity: %.2f", def.lighting.source_mode, def.lighting.attenuation_mode, def.lighting.intensity);
					ImGui::Text("Body Emission Lighting: %s (Gain %.2f) | Shadows: %s | Disk Occlusion: %s", def.lighting.body_emission_lighting_enabled ? "Active" : "Off", def.lighting.body_emission_lighting_gain, def.lighting.body_shadows_enabled ? "On" : "Off", def.lighting.body_disk_occlusion_enabled ? "On" : "Off");
					ImGui::TreePop();
				}

				if (def.has_dark_matter && ImGui::TreeNode("DarkMatterPreview", "Dark Matter Field (%zu Halos)", def.dark_matter.halos.size())) {
					ImGui::Text("Enabled: %s | Lensing: %s (%.2fx) | Glow: %s | N-Body: %s", def.dark_matter.enabled ? "Yes" : "No", def.dark_matter.lensing_enabled ? "On" : "Off", def.dark_matter.lensing_strength, def.dark_matter.visualization_enabled ? "On" : "Off", def.dark_matter.affects_bodies ? "On" : "Off");
					for (const auto& h : def.dark_matter.halos) {
						ImGui::BulletText("%s (%s): M=%.4g, a=%.4g, Lensing=%s, Orbit=%s", h.name.c_str(), h.enabled ? "On" : "Off", h.mass, h.scale_radius, h.lensing_enabled ? "Yes" : "No", h.orbit_enabled ? "Yes" : "No");
					}
					ImGui::TreePop();
				}

				if (def.has_cosmology && ImGui::TreeNode("CosmologyPreview", "Cosmology & Hawking Evaporation")) {
					ImGui::Text("LTB Void: H0=%.4g, R=%.1f, Width=%.1f, Omega=(%.2f, %.2f)", def.cosmology.ltb_hubble0, def.cosmology.ltb_void_radius, def.cosmology.ltb_void_width, def.cosmology.ltb_omega_inner, def.cosmology.ltb_omega_outer);
					ImGui::Text("Dark Energy: Omega_m=%.3f, Potential=%u, Chaplygin=(%.2f, %.2f)", def.cosmology.de_omega_matter, def.cosmology.de_potential, def.cosmology.de_chaplygin_stiffness, def.cosmology.de_chaplygin_exponent);
					ImGui::Text("Hawking Evaporation: %s (Time Accel: %.3e, Remnant: %.3e kg)", def.cosmology.evap_enabled ? "Active" : "Disabled", def.cosmology.evap_time_acceleration, def.cosmology.evap_minimum_mass_kg);
					ImGui::TreePop();
				}

				ImGui::Spacing();
				if (ImGui::TreeNode("InteractionsPreview", "Physical Interaction Models")) {
					ImGui::Text("Electromagnetism: %s", (def.interactions.electricity_enabled || def.interactions.magnetism_enabled) ? "Active" : "Disabled");
					ImGui::Text("Collisions:       %s (Model=%u, Restitution=%.2f)", def.interactions.collisions_enabled ? "Active" : "Disabled", def.interactions.collision_response_model, def.interactions.collision_restitution_multiplier);
					ImGui::Text("Thermodynamics:   %s (Ambient=%.1f K)", def.interactions.thermodynamics_enabled ? "Active" : "Disabled", def.interactions.ambient_temperature_kelvin);
					ImGui::Text("Fragmentation:    %s", def.interactions.fragmentation_enabled ? "Active" : "Disabled");
					ImGui::Text("Annihilation:     %s", def.interactions.annihilation_enabled ? "Active" : "Disabled");
					ImGui::TreePop();
				}

				ImGui::Spacing();
				if (ImGui::Button("Load Scenario", ImVec2(240.0f, 32.0f))) {
					static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_load_scenario(item.filepath)));
				}
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
					ImGui::SetTooltip("Load and activate this validated scenario from disk into the simulation core. Any unsaved changes to the current session will be lost.");
				}
				ImGui::BeginDisabled(detail_is_startup);
				if (ImGui::Button(detail_is_startup ? "Already The Startup Scenario" : "Use As Startup Scenario", ImVec2(240.0f, 26.0f))) {
					assign_startup_scenario(item.filepath);
				}
				ImGui::EndDisabled();
				render_setting_tooltip("Saves this scenario as the one loaded automatically every time the application starts. The choice is saved immediately.");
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
		ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.6f, 1.0f), "Save & Export Scenario");
		ImGui::TextWrapped("Scenario files capture the active spacetime metric, central parameters, integrator settings, camera placement, and every current N-body. Rendering quality and performance settings are intentionally excluded and are never written to or read from scenario files.");
		ImGui::Separator();

		ImGui::InputText("Author", save_preset_author_, sizeof(save_preset_author_));
		render_setting_tooltip("Attribution stored inside the scenario file. This name is remembered for the remainder of the session and pre-filled for subsequent saves.");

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
		render_setting_tooltip("Semantic version tag embedded in the saved scenario file, following major.minor.patch convention. Use the bump buttons to advance it automatically before saving a new revision.");

		ImGui::InputText("Preset Name", save_preset_name_, sizeof(save_preset_name_));
		render_setting_tooltip("Display name stored inside the scenario file. The filename on disk is derived from this automatically when creating a new preset.");

		ImGui::TextUnformatted("Description");
		ImGui::InputTextMultiline("##DescriptionInput", save_description_, sizeof(save_description_), ImVec2(-1.0f, 70.0f), ImGuiInputTextFlags_CallbackAlways, &ScenarioSelectorWindow::description_wrap_callback);
		render_setting_tooltip("Free-form notes describing this scenario, shown in the catalog detail pane when the preset is later selected. Text automatically soft-wraps to fit the box width as you type.");

		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.3f, 0.85f, 0.95f, 1.0f), "Auxiliary Data Export Options");
		ImGui::TextWrapped("Controls the output metadata block written inside the scenario file, consumed by the FITS/HDF5/VTK exporters when triggered from the File menu after loading this scenario.");
		ImGui::Checkbox("Enable FITS Spectral Export", &save_output_fits_);
		ImGui::SameLine();
		ImGui::Checkbox("Enable HDF5 Trajectory Export", &save_output_hdf5_);
		ImGui::Checkbox("Enable VTK Horizon Export", &save_output_vtk_);
		ImGui::InputText("Export Directory", save_output_directory_, sizeof(save_output_directory_));
		render_setting_tooltip("Filesystem directory the exporters will write to when the corresponding export format is enabled and triggered.");

		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.3f, 0.85f, 0.95f, 1.0f), "Scenario Content Summary");
		ImGui::TextWrapped("Everything below reflects exactly what will be written into the scenario file, taken live from the running simulation.");

		{
			const auto& live_params = orchestrator_.parameters();
			const auto live_snap = orchestrator_.scheduler().snapshot();
			const auto& live_ic = orchestrator_.interaction_config();
			ImGui::BulletText("Metric: %s", orchestrator_.active_metric_name().c_str());
			ImGui::BulletText("Mass: %.6g | Spin: %.6g | Charge: %.6g | Lambda: %.6g", live_params.mass, live_params.spin, live_params.charge, live_params.cosmological_lambda);
			ImGui::BulletText("Wormhole Throat: %.4g | Warp Velocity: %.4g | Quantum (g0, lP): %.3g, %.3g", live_params.wormhole_throat, live_params.warp_velocity, live_params.quantum_gamma0, live_params.quantum_l_planck);
			ImGui::BulletText("Clock: %s | Warp: %.4gx | Rate: %.0f Hz", live_snap.is_paused ? "Paused" : "Running", live_snap.warp_factor, live_snap.tick_rate_hz);
			ImGui::BulletText("Primary Disk: %s (Hydro=%u, Peak=%.0f K) | BZ Jet: %s (B=%.2e T, Gamma=%.1f)", live_params.primary_disk.enabled ? "On" : "Off", static_cast<unsigned>(live_params.hydro_disk.model), static_cast<double>(live_params.primary_disk.peak_temperature_k), live_params.jet.enabled ? "On" : "Off", static_cast<double>(live_params.jet.horizon_field_tesla), static_cast<double>(live_params.jet.lorentz_factor_max));
			ImGui::BulletText("Skybox: %s (Seed=%u) | Lighting Mode: %u (Body Emission: %s)", live_params.sky.enabled ? "On" : "Off", live_params.sky.seed, live_params.light_source_mode, live_params.body_emission_lighting_enabled ? "On" : "Off");
			ImGui::BulletText("Dark Matter: %s (%u halos, M_tot=%.4g) | Hawking Evaporation: %s", live_params.dark_matter.enabled ? "On" : "Off", live_params.dark_matter.count, live_params.dark_matter.total_halo_mass(), live_params.cosmology.evaporation.enabled ? "On" : "Off");
			ImGui::BulletText("Interactions: EM=%s, Collisions=%s, Thermo=%s, Frag=%s, Annih=%s", (live_ic.electromagnetic.electricity_enabled || live_ic.electromagnetic.magnetism_enabled) ? "On" : "Off", live_ic.collisions.enabled ? "On" : "Off", live_ic.thermodynamics.enabled ? "On" : "Off", live_ic.fragmentation.enabled ? "On" : "Off", live_ic.annihilation.enabled ? "On" : "Off");
			ImGui::BulletText("Integrator: %s (rtol=%.2e, atol=%.2e)", orchestrator_.active_integrator_name().c_str(), live_params.integration_rtol, live_params.integration_atol);
			const auto& live_cam = orchestrator_.camera();
			ImGui::BulletText("Observer Position: (%.3f, %.3f, %.3f) | FOV: %.1f deg", live_cam.position[0], live_cam.position[1], live_cam.position[2], live_cam.fov_deg);

			auto& live_sys = orchestrator_.nbody_system();
			const auto live_bodies_view = live_sys.bodies();
			int duplicate_request_id = -1;
			int delete_request_id = -1;
			ImGui::Text("Bodies & Sources (%zu):", live_bodies_view.size());
			ImGui::BeginChild("ScenarioBodySummary", ImVec2(0.0f, 150.0f), true);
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
		}

		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.9f, 0.75f, 0.3f, 1.0f), "Save As New Preset");
		ImGui::TextDisabled("Writes a brand new file into the scenarios folder, automatically avoiding any filename or preset-name collision. This action never overwrites an existing file.");
		if (ImGui::Button("Save As New Preset", ImVec2(220.0f, 30.0f))) {
			save_current_as_new_preset();
		}
		if (!save_feedback_message_.empty()) {
			ImGui::TextColored(save_feedback_is_error_ ? ImVec4(1.0f, 0.4f, 0.35f, 1.0f) : ImVec4(0.4f, 0.95f, 0.5f, 1.0f), "%s", save_feedback_message_.c_str());
		}

		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.9f, 0.6f, 0.3f, 1.0f), "Save To Specific Path");
		ImGui::InputText("Scenario Path", custom_path_buffer_, sizeof(custom_path_buffer_));

		const bool target_exists = std::filesystem::exists(custom_path_buffer_);
		if (target_exists) {
			ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "A file already exists at this path.");
			ImGui::Checkbox("I understand this will overwrite the existing file", &confirm_overwrite_custom_path_);
		} else {
			confirm_overwrite_custom_path_ = false;
		}

		ImGui::BeginDisabled(target_exists && !confirm_overwrite_custom_path_);
		if (ImGui::Button("Save To This Path", ImVec2(180.0f, 28.0f))) {
			save_to_custom_path();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button("Load From This Path", ImVec2(190.0f, 28.0f))) {
			static_cast<void>(orchestrator_.enqueue_command(Orchestrator::Command::make_load_scenario(custom_path_buffer_)));
		}
		render_setting_tooltip("Loading replaces every current physical parameter, camera placement, and N-body with the contents of the selected file. Any unsaved changes to the current session will be lost.");

		if (!custom_save_feedback_.empty()) {
			ImGui::TextColored(custom_save_feedback_is_error_ ? ImVec4(1.0f, 0.4f, 0.35f, 1.0f) : ImVec4(0.4f, 0.95f, 0.5f, 1.0f), "%s", custom_save_feedback_.c_str());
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
};

}
