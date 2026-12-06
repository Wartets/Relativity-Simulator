#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace Relativistic::Dynamics {

enum class InternalLayerKind : uint32_t {
	MetallicCore = 0,
	ViscoelasticMantle = 1,
	Hydrosphere = 2,
	AtmosphericEnvelope = 3
};

inline constexpr std::array<const char*, 4> kInternalLayerNames{
	"Metallic Core",
	"Viscoelastic Mantle",
	"Hydrosphere",
	"Atmospheric Envelope"
};

struct InternalDensityLayer {
	InternalLayerKind kind{InternalLayerKind::MetallicCore};
	bool enabled{true};
	double outer_radius_fraction{1.0};
	double density_kg_m3{5515.0};
	double shear_modulus_pa{6.5e10};
	double viscosity_pa_s{1.0e21};
};

struct InternalStructureMetrics {
	double effective_mean_density_kg_m3{5515.0};
	double moment_of_inertia_factor{0.4};
	double effective_rigidity_pa{6.5e10};
	double effective_viscosity_pa_s{1.0e21};
	double tidal_love_number_k2{0.3};
	double tidal_quality_factor_q{100.0};
};

struct InternalStructureProfile {
	bool enabled{false};
	std::array<InternalDensityLayer, 4> layers{{
		InternalDensityLayer{InternalLayerKind::MetallicCore, true, 0.54, 11000.0, 1.2e11, 1.0e18},
		InternalDensityLayer{InternalLayerKind::ViscoelasticMantle, true, 0.98, 4500.0, 6.5e10, 1.0e21},
		InternalDensityLayer{InternalLayerKind::Hydrosphere, true, 0.995, 1025.0, 0.0, 1.0e-3},
		InternalDensityLayer{InternalLayerKind::AtmosphericEnvelope, true, 1.0, 1.225, 0.0, 1.8e-5}
	}};

	void sanitize() noexcept {
		double prev_r = 0.0;
		for (size_t i = 0; i < layers.size(); ++i) {
			auto& l = layers[i];
			const double max_r = (i + 1 == layers.size()) ? 1.0 : (1.0 - 1.0e-4 * static_cast<double>(layers.size() - 1 - i));
			const double min_r = std::min(prev_r + 1.0e-4, max_r);
			l.outer_radius_fraction = std::clamp(l.outer_radius_fraction, min_r, max_r);
			if (i + 1 == layers.size()) {
				l.outer_radius_fraction = 1.0;
			}
			l.density_kg_m3 = std::clamp(l.density_kg_m3, 0.01, 1.0e18);
			l.shear_modulus_pa = std::clamp(l.shear_modulus_pa, 0.0, 1.0e15);
			l.viscosity_pa_s = std::clamp(l.viscosity_pa_s, 1.0e-6, 1.0e30);
			if (l.enabled) {
				prev_r = l.outer_radius_fraction;
			}
		}
	}

	[[nodiscard]] InternalStructureMetrics compute_metrics(double total_mass_kg, double total_radius_m) const noexcept {
		InternalStructureMetrics out{};
		if (!enabled) {
			return out;
		}
		double mass_integral = 0.0;
		double inertia_integral = 0.0;
		double total_volume = 0.0;
		double rigidity_sum = 0.0;
		double solid_volume = 0.0;
		double viscosity_weighted = 0.0;
		double r_prev = 0.0;
		for (const auto& l : layers) {
			if (!l.enabled) continue;
			const double r_curr = std::clamp(l.outer_radius_fraction, r_prev, 1.0);
			const double r3 = r_curr * r_curr * r_curr - r_prev * r_prev * r_prev;
			const double r5 = r_curr * r_curr * r_curr * r_curr * r_curr - r_prev * r_prev * r_prev * r_prev * r_prev;
			mass_integral += l.density_kg_m3 * r3;
			inertia_integral += l.density_kg_m3 * r5;
			total_volume += r3;
			if (l.shear_modulus_pa > 0.0) {
				rigidity_sum += l.shear_modulus_pa * r3;
				viscosity_weighted += std::log10(std::max(l.viscosity_pa_s, 1.0)) * r3;
				solid_volume += r3;
			}
			r_prev = r_curr;
		}

		if (mass_integral > 1.0e-12 && total_volume > 1.0e-12) {
			out.effective_mean_density_kg_m3 = mass_integral / total_volume;
			out.moment_of_inertia_factor = std::clamp(0.4 * (inertia_integral / mass_integral), 0.05, 0.67);
		}
		if (solid_volume > 1.0e-12) {
			out.effective_rigidity_pa = rigidity_sum / solid_volume;
			out.effective_viscosity_pa_s = std::pow(10.0, viscosity_weighted / solid_volume);
		} else {
			out.effective_rigidity_pa = 0.0;
			out.effective_viscosity_pa_s = 1.0e-3;
		}

		constexpr double kG = 6.67430e-11;
		const double safe_r = std::max(total_radius_m, 1.0);
		const double safe_m = std::max(total_mass_kg, 1.0);
		const double rho_mean = (3.0 * safe_m) / (4.0 * std::numbers::pi * safe_r * safe_r * safe_r);
		const double g_surf = (kG * safe_m) / (safe_r * safe_r);
		const double dimensionless_rigidity = (19.0 * out.effective_rigidity_pa) / std::max(2.0 * rho_mean * g_surf * safe_r, 1.0e-6);
		const double concentration_factor = std::clamp(0.4 + 1.5 * out.moment_of_inertia_factor, 0.4, 1.5);
		out.tidal_love_number_k2 = std::clamp((1.5 / (1.0 + dimensionless_rigidity)) * concentration_factor, 0.001, 1.5);

		const double maxwell_tau = out.effective_viscosity_pa_s / std::max(out.effective_rigidity_pa, 1.0);
		const double omega_char = 1.0e-4;
		const double q_raw = (maxwell_tau * omega_char + 1.0 / std::max(maxwell_tau * omega_char, 1.0e-6));
		out.tidal_quality_factor_q = std::clamp(q_raw, 5.0, 1.0e6);
		return out;
	}
};

struct ThermalInertiaConfig {
	bool enabled{false};
	double thermal_inertia{0.45};
	double surface_conductivity{0.25};
	double heat_retention_factor{0.35};

	void sanitize() noexcept {
		thermal_inertia = std::clamp(thermal_inertia, 0.0, 1.0);
		surface_conductivity = std::clamp(surface_conductivity, 0.0, 1.0);
		heat_retention_factor = std::clamp(heat_retention_factor, 0.0, 1.0);
	}

	[[nodiscard]] double compute_phase_lag_rad(double rotation_speed_rad_s) const noexcept {
		const double abs_w = std::abs(rotation_speed_rad_s);
		if (!enabled || thermal_inertia <= 1.0e-6 || abs_w <= 1.0e-9) {
			return 0.0;
		}
		const double lag = std::atan(thermal_inertia * (2.5 * abs_w) / (1.0 + 0.5 * surface_conductivity));
		const double sign = (rotation_speed_rad_s >= 0.0) ? 1.0 : -1.0;
		return sign * std::clamp(lag, 0.0, 1.35);
	}
};

struct TidalGeothermalConfig {
	bool enabled{false};
	double heating_gain{1.0};
	double viscosity_dissipation_scale{1.0};
	double fissure_luminescence_gain{1.2};
	double fissure_scale{8.0};
	double manual_internal_heat_flux{0.0};

	void sanitize() noexcept {
		heating_gain = std::clamp(heating_gain, 0.0, 100.0);
		viscosity_dissipation_scale = std::clamp(viscosity_dissipation_scale, 0.0, 100.0);
		fissure_luminescence_gain = std::clamp(fissure_luminescence_gain, 0.0, 25.0);
		fissure_scale = std::clamp(fissure_scale, 0.5, 64.0);
		manual_internal_heat_flux = std::clamp(manual_internal_heat_flux, 0.0, 100.0);
	}

	[[nodiscard]] static double compute_perturber_forcing(
		double body_radius,
		double relative_speed,
		double distance,
		double perturber_mass,
		double k2,
		double q_factor,
		double g_sim,
		double body_mass = 1.0
	) noexcept {
		if (!(perturber_mass > 0.0)) {
			return 0.0;
		}
		static_cast<void>(g_sim);
		const double safe_d = std::max(distance, body_radius * 1.1);
		const double safe_r = std::max(body_radius, 1.0e-6);
		const double safe_bm = std::max(body_mass, perturber_mass * 1.0e-8);
		const double r_over_d = safe_r / safe_d;
		const double r3_d3 = r_over_d * r_over_d * r_over_d;
		const double tidal_strain = k2 * (perturber_mass / safe_bm) * r3_d3;
		const double omega_orb = relative_speed / safe_d;
		return (tidal_strain * tidal_strain * 1.0e6 / std::max(q_factor, 1.0)) * (1.0 + 10.0 * omega_orb);
	}

	[[nodiscard]] double normalize_tidal_heating(double total_raw_forcing) const noexcept {
		if (!enabled) {
			return 0.0;
		}
		const double normalized = std::log1p(std::max(total_raw_forcing, 0.0) * 100.0 * heating_gain * viscosity_dissipation_scale) * 0.65;
		return std::clamp(normalized + manual_internal_heat_flux, 0.0, 20.0);
	}

	[[nodiscard]] double compute_tidal_heating_intensity(
		double body_radius,
		double body_speed,
		double distance_to_central,
		double central_mass,
		double k2,
		double q_factor,
		double g_sim,
		double body_mass = 1.0
	) const noexcept {
		if (!enabled) {
			return 0.0;
		}
		const double raw = compute_perturber_forcing(body_radius, body_speed, distance_to_central, central_mass, k2, q_factor, g_sim, body_mass);
		return normalize_tidal_heating(raw);
	}
};

}
