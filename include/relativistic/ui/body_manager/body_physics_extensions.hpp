#pragma once

#include <imgui.h>
#include "relativistic/render/bodies/atmosphere_physics.hpp"
#include "relativistic/ui/body_manager/body_manager_context.hpp"
#include "relativistic/ui/utils/numeric_slider_utils.hpp"
#include "relativistic/ui/utils/panel_text_helpers.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace Relativistic::UI {

[[nodiscard]] inline bool render_wavelength_atmosphere_shaper(Render::AtmospherePhysicsConfig& cfg) noexcept {
	bool changed = false;

	int level_idx = static_cast<int>(cfg.detail_level);
	if (ImGui::Combo("Atmosphere Scattering Model", &level_idx, Render::kAtmosphereDetailLevelNames.data(), static_cast<int>(Render::kAtmosphereDetailLevelNames.size()))) {
		cfg.detail_level = static_cast<Render::AtmosphereDetailLevel>(level_idx);
		changed = true;
	}
	render_setting_tooltip("Selects the atmospheric optics complexity: Level 0 preserves the fast simple rim shell; Level 1 adds wavelength-selective Rayleigh/Mie limb scattering; Level 2 adds analytic multi-scattering twilight and ozone absorption; Level 3 ray-marches continuous refractive bending in curved spacetime.");

	if (cfg.detail_level != Render::AtmosphereDetailLevel::SimpleRim) {
		if (ImGui::SmallButton("Earth Sky")) {
			cfg.profile_type = Render::AtmosphereProfileType::Isothermal;
			cfg.scale_height = 0.08f;
			cfg.surface_density = 1.0f;
			cfg.refractive_index_n0 = 0.00029f;
			cfg.rayleigh_coefficients = {0.18f, 0.42f, 1.00f};
			cfg.mie_density = 0.15f;
			cfg.mie_anisotropy = 0.76f;
			cfg.absorption_coefficients = {0.05f, 0.04f, 0.01f};
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Mars Dust")) {
			cfg.profile_type = Render::AtmosphereProfileType::Adiabatic;
			cfg.scale_height = 0.11f;
			cfg.surface_density = 0.45f;
			cfg.refractive_index_n0 = 0.00012f;
			cfg.rayleigh_coefficients = {0.55f, 0.32f, 0.18f};
			cfg.mie_density = 0.85f;
			cfg.mie_anisotropy = 0.62f;
			cfg.absorption_coefficients = {0.02f, 0.08f, 0.16f};
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Titan Haze")) {
			cfg.profile_type = Render::AtmosphereProfileType::Isothermal;
			cfg.scale_height = 0.18f;
			cfg.surface_density = 2.8f;
			cfg.refractive_index_n0 = 0.0012f;
			cfg.rayleigh_coefficients = {0.22f, 0.48f, 0.85f};
			cfg.mie_density = 1.85f;
			cfg.mie_anisotropy = 0.82f;
			cfg.absorption_coefficients = {0.04f, 0.14f, 0.42f};
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Gas Giant")) {
			cfg.profile_type = Render::AtmosphereProfileType::Adiabatic;
			cfg.scale_height = 0.14f;
			cfg.surface_density = 4.2f;
			cfg.refractive_index_n0 = 0.0025f;
			cfg.rayleigh_coefficients = {0.25f, 0.50f, 0.95f};
			cfg.mie_density = 0.65f;
			cfg.mie_anisotropy = 0.70f;
			cfg.absorption_coefficients = {0.18f, 0.08f, 0.04f};
			changed = true;
		}
		int profile_idx = static_cast<int>(cfg.profile_type);
		if (ImGui::Combo("Barometric Density Profile", &profile_idx, Render::kAtmosphereProfileTypeNames.data(), static_cast<int>(Render::kAtmosphereProfileTypeNames.size()))) {
			cfg.profile_type = static_cast<Render::AtmosphereProfileType>(profile_idx);
			changed = true;
		}
		render_setting_tooltip("Isothermal uses an exponential scale-height density decay; Adiabatic uses a polytropic tropospheric lapse profile.");

		if (slider_float_with_input("Barometric Scale Height (H / R)", &cfg.scale_height, 0.005f, 0.5f, "%.4f")) changed = true;
		render_setting_tooltip("Characteristic scale height normalized to the body radius.");

		if (slider_float_with_input("Surface Gas Density (rho_0)", &cfg.surface_density, 0.0f, 15.0f, "%.2f")) changed = true;
		render_setting_tooltip("Multiplier for atmospheric column density at the surface.");

		if (cfg.profile_type == Render::AtmosphereProfileType::Adiabatic) {
			if (slider_float_with_input("Adiabatic Index (gamma)", &cfg.adiabatic_index, 1.05f, 1.8f, "%.3f")) changed = true;
		}

		if (cfg.detail_level == Render::AtmosphereDetailLevel::CurvedRefractiveRayMarch) {
			static bool refr_log = true;
			if (slider_float_with_input("Refractivity (n_0 - 1)", &cfg.refractive_index_n0, 1e-5f, 0.25f, "%.5f", &refr_log, 1e-5f, 0.25f)) changed = true;
			render_setting_tooltip("Gas refractivity at the surface driving continuous optical ray bending and relativistic sunset distortion.");
		}

		if (ImGui::ColorEdit3("Rayleigh Scattering (R, G, B)", cfg.rayleigh_coefficients.data(), ImGuiColorEditFlags_Float)) changed = true;
		render_setting_tooltip("Wavelength-dependent Rayleigh scattering cross-sections.");

		if (slider_float_with_input("Mie Aerosol Density", &cfg.mie_density, 0.0f, 5.0f, "%.2f")) changed = true;
		if (slider_float_with_input("Mie Anisotropy (g)", &cfg.mie_anisotropy, -0.9f, 0.95f, "%.2f")) changed = true;
		render_setting_tooltip("Henyey-Greenstein forward scattering asymmetry factor for atmospheric aerosols.");

		if (ImGui::ColorEdit3("Ozone / Molecular Absorption", cfg.absorption_coefficients.data(), ImGuiColorEditFlags_Float)) changed = true;
		render_setting_tooltip("Chromatic extinction coefficients modeling ozone and molecular absorption bands at the twilight limb.");
	}

	cfg.sanitize();
	return changed;
}

[[nodiscard]] inline bool render_internal_structure_editor(BodyManagerContext& ctx, Dynamics::PostNewtonianBody& b, Render::BodyExtendedPhysicsConfig& ext) noexcept {
	bool changed = false;
	auto& prof = ext.internal_structure;

	render_group_title("Internal Density Stratification & Tidal Rigidity", ImVec4(0.9f, 0.7f, 0.35f, 1.0f));
	if (ImGui::Checkbox("Enable Concentric Density Stratification", &prof.enabled)) {
		changed = true;
	}
	render_setting_tooltip("Replaces homogeneous density with concentric radial layers, dynamically computing effective moment of inertia I/(MR^2), shear rigidity, and tidal Love number k2.");

	if (prof.enabled) {
		if (ImGui::SmallButton("Rocky Terrestrial")) {
			prof.layers[0] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::MetallicCore, true, 0.54, 11000.0, 1.2e11, 1.0e18};
			prof.layers[1] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::ViscoelasticMantle, true, 0.98, 4500.0, 6.5e10, 1.0e21};
			prof.layers[2] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::Hydrosphere, true, 0.995, 1025.0, 0.0, 1.0e-3};
			prof.layers[3] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::AtmosphericEnvelope, true, 1.0, 1.225, 0.0, 1.8e-5};
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Tidally Active Moon")) {
			prof.layers[0] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::MetallicCore, true, 0.42, 7800.0, 8.0e10, 1.0e17};
			prof.layers[1] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::ViscoelasticMantle, true, 0.96, 3300.0, 1.2e9, 1.0e15};
			prof.layers[2] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::Hydrosphere, false, 0.99, 1000.0, 0.0, 1.0e-3};
			prof.layers[3] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::AtmosphericEnvelope, true, 1.0, 0.05, 0.0, 1.0e-5};
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Ocean / Ice World")) {
			prof.layers[0] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::MetallicCore, true, 0.35, 8500.0, 9.0e10, 1.0e18};
			prof.layers[1] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::ViscoelasticMantle, true, 0.72, 3600.0, 4.0e10, 1.0e20};
			prof.layers[2] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::Hydrosphere, true, 0.99, 1050.0, 3.0e9, 1.0e14};
			prof.layers[3] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::AtmosphericEnvelope, true, 1.0, 1.5, 0.0, 1.8e-5};
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Gas Giant")) {
			prof.layers[0] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::MetallicCore, true, 0.18, 18000.0, 2.0e11, 1.0e19};
			prof.layers[1] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::ViscoelasticMantle, true, 0.78, 2200.0, 1.0e7, 1.0e12};
			prof.layers[2] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::Hydrosphere, true, 0.95, 500.0, 0.0, 1.0e-2};
			prof.layers[3] = Dynamics::InternalDensityLayer{Dynamics::InternalLayerKind::AtmosphericEnvelope, true, 1.0, 80.0, 0.0, 1.0e-4};
			changed = true;
		}
		for (size_t i = 0; i < prof.layers.size(); ++i) {
			auto& layer = prof.layers[i];
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::TreeNodeEx(Dynamics::kInternalLayerNames[i], ImGuiTreeNodeFlags_DefaultOpen)) {
				if (ImGui::Checkbox("Layer Active", &layer.enabled)) changed = true;
				if (layer.enabled) {
					float r_frac = static_cast<float>(layer.outer_radius_fraction);
					if (i + 1 < prof.layers.size() && slider_float_with_input("Outer Radius Fraction (r / R)", &r_frac, 0.02f, 0.999f, "%.3f")) {
						layer.outer_radius_fraction = static_cast<double>(r_frac);
						changed = true;
					}
					float rho = static_cast<float>(layer.density_kg_m3);
					static bool rho_log = true;
					if (slider_float_with_input("Layer Density (kg/m^3)", &rho, 0.1f, 50000.0f, "%.1f", &rho_log, 0.1f, 50000.0f)) {
						layer.density_kg_m3 = static_cast<double>(rho);
						changed = true;
					}
					if (i < 2) {
						float mu = static_cast<float>(layer.shear_modulus_pa);
						static bool mu_log = true;
						if (slider_float_with_input("Shear Rigidity (Pa)", &mu, 1e6f, 1e13f, "%.3e", &mu_log, 1e6f, 1e13f)) {
							layer.shear_modulus_pa = static_cast<double>(mu);
							changed = true;
						}
						float visc = static_cast<float>(layer.viscosity_pa_s);
						static bool visc_log = true;
						if (slider_float_with_input("Viscosity (Pa*s)", &visc, 1e6f, 1e26f, "%.3e", &visc_log, 1e6f, 1e26f)) {
							layer.viscosity_pa_s = static_cast<double>(visc);
							changed = true;
						}
					}
				}
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
		prof.sanitize();
	}

	const double mass_kg = b.mass * ctx.mass_scale();
	const double radius_m = b.radius * ctx.length_scale();
	ext.cached_metrics = prof.compute_metrics(mass_kg, radius_m);

	ImGui::TextDisabled("Moment of Inertia Factor (I / MR^2): %.4f", ext.cached_metrics.moment_of_inertia_factor);
	ImGui::TextDisabled("Tidal Love Number (k_2): %.4f | Quality Factor (Q): %.1f", ext.cached_metrics.tidal_love_number_k2, ext.cached_metrics.tidal_quality_factor_q);
	ImGui::TextDisabled("Effective Mean Density: %.1f kg/m^3 | Rigidity: %.3e Pa", ext.cached_metrics.effective_mean_density_kg_m3, ext.cached_metrics.effective_rigidity_pa);
	if (prof.enabled && radius_m > 0.0) {
		const double strat_mass_kg = (4.0 / 3.0) * 3.14159265358979323846 * radius_m * radius_m * radius_m * ext.cached_metrics.effective_mean_density_kg_m3;
		const double spin_sim = (std::abs(b.rotation_speed_3d) > 1.0e-9f) ? static_cast<double>(b.rotation_speed_3d) : b.rotation_speed;
		const double g_sim = std::max(ctx.simulation_g(), 1.0e-30);
		const double q_rot = (spin_sim * spin_sim * b.radius * b.radius * b.radius) / std::max(g_sim * b.mass, 1.0e-30);
		const double hydro_j2 = std::clamp((ext.cached_metrics.tidal_love_number_k2 / 3.0) * q_rot, 0.0, 0.25);
		if (ImGui::SmallButton("Sync Body Mass To Stratified Profile")) {
			b.mass = std::max(strat_mass_kg / std::max(ctx.mass_scale(), 1.0e-300), 1.0e-12);
			changed = true;
		}
		render_setting_tooltip("Computes total mass from the concentric layer densities and body radius and updates the gravitating mass of this body.");
		ImGui::SameLine();
		if (ImGui::SmallButton("Sync J2 From Spin & Love k2")) {
			b.j2 = hydro_j2;
			b.geometry_model = (hydro_j2 > 1.0e-5) ? Dynamics::Body3DGeometryModel::OblateSpheroid : b.geometry_model;
			changed = true;
		}
		render_setting_tooltip("Derives the zonal oblateness harmonic J2 from the rotational centrifugal ratio, Love number k2, and internal mass concentration.");
	}
	return changed;
}

[[nodiscard]] inline bool render_thermal_inertia_and_tidal_editor(BodyManagerContext& ctx, Dynamics::PostNewtonianBody& b, Render::BodyExtendedPhysicsConfig& ext) noexcept {
	bool changed = false;

	render_group_title("Thermal Inertia & Surface Heat Retention", ImVec4(1.0f, 0.65f, 0.25f, 1.0f));
	if (ImGui::Checkbox("Enable Surface Thermal Inertia", &ext.thermal_inertia.enabled)) {
		changed = true;
	}
	render_setting_tooltip("Accumulates and diffuses surface heat with a time-lagged phase shift coupled to rotation speed, modulating residual night-side thermal emission.");

	if (ext.thermal_inertia.enabled) {
		float ti = static_cast<float>(ext.thermal_inertia.thermal_inertia);
		if (slider_float_with_input("Thermal Inertia", &ti, 0.0f, 1.0f, "%.3f")) {
			ext.thermal_inertia.thermal_inertia = static_cast<double>(ti);
			changed = true;
		}
		float cond = static_cast<float>(ext.thermal_inertia.surface_conductivity);
		if (slider_float_with_input("Surface Conductivity", &cond, 0.0f, 1.0f, "%.3f")) {
			ext.thermal_inertia.surface_conductivity = static_cast<double>(cond);
			changed = true;
		}
		float ret = static_cast<float>(ext.thermal_inertia.heat_retention_factor);
		if (slider_float_with_input("Night-Side Heat Retention", &ret, 0.0f, 1.0f, "%.3f")) {
			ext.thermal_inertia.heat_retention_factor = static_cast<double>(ret);
			changed = true;
		}
		ext.thermal_inertia.sanitize();
		const double effective_spin = (std::abs(b.rotation_speed_3d) > 1.0e-9f) ? static_cast<double>(b.rotation_speed_3d) : b.rotation_speed;
		ext.computed_phase_lag_rad = ext.thermal_inertia.compute_phase_lag_rad(effective_spin);
		ImGui::TextDisabled("Thermal Phase Lag: %.2f deg (coupled to spin %.3f rad/s)", ext.computed_phase_lag_rad * 57.2957795, effective_spin);
	}

	ImGui::Separator();
	render_group_title("Geothermal & Tidal Stress Viscosity Heat Injector", ImVec4(1.0f, 0.35f, 0.25f, 1.0f));
	if (ImGui::Checkbox("Enable Tidal Stress & Geothermal Heating", &ext.tidal_geothermal.enabled)) {
		changed = true;
	}
	render_setting_tooltip("Links internal heating and glowing tectonic fissure networks to gravitational tidal stresses induced by proximity to the central black hole or massive companions.");

	if (ext.tidal_geothermal.enabled) {
		float h_gain = static_cast<float>(ext.tidal_geothermal.heating_gain);
		if (slider_float_with_input("Tidal Heating Gain", &h_gain, 0.0f, 25.0f, "%.2fx")) {
			ext.tidal_geothermal.heating_gain = static_cast<double>(h_gain);
			changed = true;
		}
		float v_scale = static_cast<float>(ext.tidal_geothermal.viscosity_dissipation_scale);
		if (slider_float_with_input("Viscosity Dissipation Scale", &v_scale, 0.0f, 25.0f, "%.2fx")) {
			ext.tidal_geothermal.viscosity_dissipation_scale = static_cast<double>(v_scale);
			changed = true;
		}
		float f_glow = static_cast<float>(ext.tidal_geothermal.fissure_luminescence_gain);
		if (slider_float_with_input("Fissure Luminescence Gain", &f_glow, 0.0f, 10.0f, "%.2fx")) {
			ext.tidal_geothermal.fissure_luminescence_gain = static_cast<double>(f_glow);
			changed = true;
		}
		float f_scale = static_cast<float>(ext.tidal_geothermal.fissure_scale);
		if (slider_float_with_input("Fissure Spatial Frequency", &f_scale, 1.0f, 40.0f, "%.1f")) {
			ext.tidal_geothermal.fissure_scale = static_cast<double>(f_scale);
			changed = true;
		}
		float man_flux = static_cast<float>(ext.tidal_geothermal.manual_internal_heat_flux);
		if (slider_float_with_input("Baseline Geothermal Flux", &man_flux, 0.0f, 10.0f, "%.2f")) {
			ext.tidal_geothermal.manual_internal_heat_flux = static_cast<double>(man_flux);
			changed = true;
		}
		ext.tidal_geothermal.sanitize();
		ctx.orchestrator().refresh_body_extended_physics(b, ext);
		ImGui::TextDisabled("Active Tidal Heating Intensity: %.4f (k2=%.3f, Q=%.1f) | Tidal Temp Boost: +%.1f K", ext.computed_tidal_heating, ext.cached_metrics.tidal_love_number_k2, ext.cached_metrics.tidal_quality_factor_q, ext.applied_tidal_temperature_delta_k);
	}
	return changed;
}

}
