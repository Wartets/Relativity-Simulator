#pragma once

#include "relativistic/ui/hud/hud_layout_config.hpp"
#include "relativistic/ui/hud/hud_settings_panel.hpp"
#include <imgui.h>

namespace Relativistic::UI {

class HudManagerWindow {
private:
	bool is_open_{false};
	HudLayoutConfig* config_{nullptr};
	Orchestrator::SimulationOrchestrator<1024>* orchestrator_{nullptr};
	const ActionKeybindMap* keybinds_{nullptr};
	const GamepadConfig* gamepad_{nullptr};

public:
	explicit HudManagerWindow(HudLayoutConfig& config) noexcept
		: config_(&config) {}

	void attach_context(Orchestrator::SimulationOrchestrator<1024>& orchestrator, const ActionKeybindMap& keybinds, const GamepadConfig& gamepad) noexcept {
		orchestrator_ = &orchestrator;
		keybinds_ = &keybinds;
		gamepad_ = &gamepad;
	}

	[[nodiscard]] bool& open_state() noexcept {
		return is_open_;
	}

	void render() {
		if (!is_open_ || config_ == nullptr) return;

		ImGui::SetNextWindowSize(ImVec2(680.0f, 700.0f), ImGuiCond_FirstUseEver);
		if (!ImGui::Begin("HUD Manager", &is_open_)) {
			ImGui::End();
			return;
		}

		render_hud_settings_panel(*config_, orchestrator_, keybinds_, gamepad_);
		ImGui::End();
	}
};

}
