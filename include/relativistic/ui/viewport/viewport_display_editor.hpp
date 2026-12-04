#pragma once

#include <imgui.h>
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/render/viewport_display_config.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <algorithm>
#include <cstdint>

namespace Relativistic::UI {

inline void render_pixel_filter_editor(Orchestrator::SimulationOrchestrator<1024>& orchestrator) noexcept {
	auto& cfg = orchestrator.parameters().viewport_display;
	bool changed = false;

	int filter_idx = static_cast<int>(std::min<uint32_t>(static_cast<uint32_t>(cfg.pixel_filter), Render::kViewportPixelFilterModeCount - 1U));
	if (ImGui::Combo("Screen Pixel Filter", &filter_idx, Render::kViewportPixelFilterModeNames.data(), static_cast<int>(Render::kViewportPixelFilterModeCount))) {
		cfg.pixel_filter = static_cast<Render::ViewportPixelFilterMode>(filter_idx);
		changed = true;
	}
	render_setting_tooltip("GPU shader resampling kernel used to display the rendered framebuffer inside the viewport window. Bilinear is the hardware default; Area/Box smooth downscaling; Lanczos/Bicubic/Catmull-Rom/Mitchell/Bessel sharpen upscaling.");

	const auto filter = cfg.pixel_filter;
	const bool uses_radius = filter == Render::ViewportPixelFilterMode::Lanczos
		|| filter == Render::ViewportPixelFilterMode::Sinc
		|| filter == Render::ViewportPixelFilterMode::Hamming
		|| filter == Render::ViewportPixelFilterMode::Blackman
		|| filter == Render::ViewportPixelFilterMode::Bessel;
	if (uses_radius) {
		int lobes = static_cast<int>(std::lround(cfg.filter_radius));
		if (ImGui::SliderInt("Filter Lobe Radius", &lobes, 2, 4, "%d lobes")) {
			cfg.filter_radius = static_cast<float>(lobes);
			changed = true;
		}
		render_setting_tooltip("Number of sinc/jinc lobes sampled around each pixel. Higher values give sharper transitions at higher GPU texture-sampling cost.");
	}

	if (filter == Render::ViewportPixelFilterMode::Gaussian) {
		if (ImGui::SliderFloat("Gaussian Sigma", &cfg.filter_sigma, 0.20f, 1.50f, "%.2f")) {
			changed = true;
		}
		render_setting_tooltip("Standard deviation of the Gaussian smoothing kernel in source pixel units.");
	}

	if (filter == Render::ViewportPixelFilterMode::MitchellNetravali) {
		if (ImGui::SliderFloat("Mitchell B (Blurring)", &cfg.filter_mitchell_b, 0.0f, 1.0f, "%.3f")) {
			changed = true;
		}
		if (ImGui::SliderFloat("Mitchell C (Ringing)", &cfg.filter_mitchell_c, 0.0f, 1.0f, "%.3f")) {
			changed = true;
		}
		if (ImGui::SmallButton("Classic (1/3, 1/3)")) {
			cfg.filter_mitchell_b = 1.0f / 3.0f;
			cfg.filter_mitchell_c = 1.0f / 3.0f;
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Robidoux")) {
			cfg.filter_mitchell_b = 0.378215755f;
			cfg.filter_mitchell_c = 0.310892122f;
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Soft (0.5, 0.25)")) {
			cfg.filter_mitchell_b = 0.5f;
			cfg.filter_mitchell_c = 0.25f;
			changed = true;
		}
		render_setting_tooltip("Controls the Mitchell-Netravali cubic family parameters (B, C), balancing sharpness against ringing artifacts.");
	}

	const bool has_negative_lobes = filter == Render::ViewportPixelFilterMode::Bicubic
		|| filter == Render::ViewportPixelFilterMode::Lanczos
		|| filter == Render::ViewportPixelFilterMode::Sinc
		|| filter == Render::ViewportPixelFilterMode::MitchellNetravali
		|| filter == Render::ViewportPixelFilterMode::CatmullRom
		|| filter == Render::ViewportPixelFilterMode::Hamming
		|| filter == Render::ViewportPixelFilterMode::Blackman
		|| filter == Render::ViewportPixelFilterMode::Bessel;
	if (has_negative_lobes) {
		if (ImGui::Checkbox("Anti-Ringing Clamp", &cfg.filter_anti_ringing)) {
			changed = true;
		}
		render_setting_tooltip("Clamps negative-lobe filter overshoot to the immediate 2x2 texel neighborhood to prevent dark or bright halos around sharp edges.");
	}

	if (changed) {
		cfg.sanitize();
		orchestrator.notify_state_changed();
	}
}

inline void render_viewport_display_editor(Orchestrator::SimulationOrchestrator<1024>& orchestrator) noexcept {
	auto& cfg = orchestrator.parameters().viewport_display;
	bool changed = false;

	ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.6f, 1.0f), "Viewport Adaptation & Pixel Rendering:");

	int resize_idx = static_cast<int>(std::min<uint32_t>(static_cast<uint32_t>(cfg.resize_mode), Render::kViewportResizeModeCount - 1U));
	if (ImGui::Combo("Viewport Resize Mode", &resize_idx, Render::kViewportResizeModeNames.data(), static_cast<int>(Render::kViewportResizeModeCount))) {
		cfg.resize_mode = static_cast<Render::ViewportResizeMode>(resize_idx);
		changed = true;
	}
	render_setting_tooltip("Controls how the rendered image adapts when resizing the viewport or application window without distorting geometry or computing off-screen rays.");

	if (cfg.resize_mode == Render::ViewportResizeMode::AdaptiveAspectPreserving) {
		int fov_idx = static_cast<int>(std::min<uint32_t>(static_cast<uint32_t>(cfg.fov_scaling_mode), Render::kViewportFovScalingModeCount - 1U));
		if (ImGui::Combo("FOV Adaptation Rule", &fov_idx, Render::kViewportFovScalingModeNames.data(), static_cast<int>(Render::kViewportFovScalingModeCount))) {
			cfg.fov_scaling_mode = static_cast<Render::ViewportFovScalingMode>(fov_idx);
			changed = true;
		}
		render_setting_tooltip("Determines how field of view adjusts when window aspect ratio changes. Auto Smart prevents horizontal clipping on narrow windows while expanding wide windows naturally.");

		if (cfg.fov_scaling_mode != Render::ViewportFovScalingMode::HorPlus) {
			int ref_idx = static_cast<int>(std::min<uint32_t>(static_cast<uint32_t>(cfg.aspect_preset), Render::kViewportAspectPresetCount - 1U));
			if (ImGui::Combo("Reference Aspect Ratio", &ref_idx, Render::kViewportAspectPresetNames.data(), static_cast<int>(Render::kViewportAspectPresetCount))) {
				cfg.aspect_preset = static_cast<Render::ViewportAspectPreset>(ref_idx);
				changed = true;
			}
			if (cfg.aspect_preset == Render::ViewportAspectPreset::Custom) {
				if (ImGui::InputFloat("Custom Aspect Width", &cfg.custom_aspect_width, 1.0f, 4.0f, "%.2f")) changed = true;
				if (ImGui::InputFloat("Custom Aspect Height", &cfg.custom_aspect_height, 1.0f, 4.0f, "%.2f")) changed = true;
			}
		}
	} else if (cfg.resize_mode == Render::ViewportResizeMode::FitWithBars) {
		int target_idx = static_cast<int>(std::min<uint32_t>(static_cast<uint32_t>(cfg.aspect_preset), Render::kViewportAspectPresetCount - 1U));
		if (ImGui::Combo("Target Aspect Ratio", &target_idx, Render::kViewportAspectPresetNames.data(), static_cast<int>(Render::kViewportAspectPresetCount))) {
			cfg.aspect_preset = static_cast<Render::ViewportAspectPreset>(target_idx);
			changed = true;
		}
		if (cfg.aspect_preset == Render::ViewportAspectPreset::Custom) {
			if (ImGui::InputFloat("Custom Aspect Width", &cfg.custom_aspect_width, 1.0f, 4.0f, "%.2f")) changed = true;
			if (ImGui::InputFloat("Custom Aspect Height", &cfg.custom_aspect_height, 1.0f, 4.0f, "%.2f")) changed = true;
		}
		if (ImGui::ColorEdit3("Letterbox Bar Color", cfg.letterbox_color.data())) {
			changed = true;
		}
		render_setting_tooltip("Only pixels inside the fitted inner frame are raytraced; outer bars are filled directly with no wasted rays.");
	} else if (cfg.resize_mode == Render::ViewportResizeMode::FillAndCrop) {
		int target_idx = static_cast<int>(std::min<uint32_t>(static_cast<uint32_t>(cfg.aspect_preset), Render::kViewportAspectPresetCount - 1U));
		if (ImGui::Combo("Reference Framing Aspect", &target_idx, Render::kViewportAspectPresetNames.data(), static_cast<int>(Render::kViewportAspectPresetCount))) {
			cfg.aspect_preset = static_cast<Render::ViewportAspectPreset>(target_idx);
			changed = true;
		}
		if (cfg.aspect_preset == Render::ViewportAspectPreset::Custom) {
			if (ImGui::InputFloat("Custom Aspect Width", &cfg.custom_aspect_width, 1.0f, 4.0f, "%.2f")) changed = true;
			if (ImGui::InputFloat("Custom Aspect Height", &cfg.custom_aspect_height, 1.0f, 4.0f, "%.2f")) changed = true;
		}
		render_setting_tooltip("Fills the window with zero distortion and zero bars by framing the visible window sub-region without computing out-of-frame rays.");
	} else if (cfg.resize_mode == Render::ViewportResizeMode::FixedResolution) {
		int fw = static_cast<int>(cfg.fixed_width);
		int fh = static_cast<int>(cfg.fixed_height);
		if (ImGui::InputInt("Fixed Render Width", &fw, 64, 256)) {
			cfg.fixed_width = static_cast<uint32_t>(std::clamp(fw, 64, 3840));
			changed = true;
		}
		if (ImGui::InputInt("Fixed Render Height", &fh, 64, 256)) {
			cfg.fixed_height = static_cast<uint32_t>(std::clamp(fh, 64, 2160));
			changed = true;
		}
		if (ImGui::Checkbox("Scale Fixed Frame To Fit Window", &cfg.fixed_scale_to_fit)) {
			changed = true;
		}
		render_setting_tooltip("When enabled, scales the fixed-resolution frame preserving its aspect ratio. When disabled, displays 1:1 native pixels centered and skips tracing clipped regions outside the window.");
		if (ImGui::ColorEdit3("Border Bar Color", cfg.letterbox_color.data())) {
			changed = true;
		}
	}

	if (cfg.resize_mode != Render::ViewportResizeMode::LegacyStretch) {
		if (ImGui::Checkbox("Prevent Stretching During Live Window Drag", &cfg.preserve_aspect_during_drag)) {
			changed = true;
		}
		render_setting_tooltip("Maintains aspect-correct presentation of the current frame while the background renderer catches up during continuous window resizing.");

		if (ImGui::Checkbox("Isotropic All-Sky Aspect (360 / Hammer-Aitoff)", &cfg.allsky_preserve_aspect)) {
			changed = true;
		}
		render_setting_tooltip("Prevents horizontal or vertical squashing in Equirectangular 360 and Hammer-Aitoff projections when the viewport aspect ratio is not 2:1.");
	}

	render_pixel_filter_editor(orchestrator);

	if (changed) {
		cfg.sanitize();
		orchestrator.notify_state_changed();
	}
}

}
