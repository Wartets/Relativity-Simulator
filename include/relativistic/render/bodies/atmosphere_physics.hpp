#pragma once

#include "relativistic/dynamics/internal_structure.hpp"
#include "relativistic/render/gpu_types.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace Relativistic::Render {

enum class AtmosphereDetailLevel : uint32_t {
	SimpleRim = 0,
	RayleighMieLimb = 1,
	MultiScatterTwilight = 2,
	CurvedRefractiveRayMarch = 3
};

inline constexpr std::array<const char*, 4> kAtmosphereDetailLevelNames{
	"Level 0: Simple Rim Shell (Legacy Default)",
	"Level 1: Wavelength-Dependent Rayleigh & Mie Limb",
	"Level 2: Analytic Multi-Scattering Twilight",
	"Level 3: Curved-Spacetime Refractive Ray-Marching"
};

enum class AtmosphereProfileType : uint32_t {
	Isothermal = 0,
	Adiabatic = 1
};

inline constexpr std::array<const char*, 2> kAtmosphereProfileTypeNames{
	"Isothermal Exponential",
	"Adiabatic Polytropic"
};

struct AtmospherePhysicsConfig {
	AtmosphereDetailLevel detail_level{AtmosphereDetailLevel::SimpleRim};
	AtmosphereProfileType profile_type{AtmosphereProfileType::Isothermal};
	float scale_height{0.08f};
	float surface_density{1.0f};
	float refractive_index_n0{0.00029f};
	std::array<float, 3> rayleigh_coefficients{0.18f, 0.42f, 1.00f};
	float mie_density{0.15f};
	float mie_anisotropy{0.76f};
	std::array<float, 3> absorption_coefficients{0.05f, 0.04f, 0.01f};
	float adiabatic_index{1.4f};

	void sanitize() noexcept {
		scale_height = std::clamp(scale_height, 0.005f, 0.8f);
		surface_density = std::clamp(surface_density, 0.0f, 50.0f);
		refractive_index_n0 = std::clamp(refractive_index_n0, 0.0f, 0.5f);
		for (float& c : rayleigh_coefficients) c = std::clamp(c, 0.0f, 10.0f);
		mie_density = std::clamp(mie_density, 0.0f, 10.0f);
		mie_anisotropy = std::clamp(mie_anisotropy, -0.95f, 0.95f);
		for (float& c : absorption_coefficients) c = std::clamp(c, 0.0f, 10.0f);
		adiabatic_index = std::clamp(adiabatic_index, 1.05f, 2.0f);
	}
};

struct BodyExtendedPhysicsConfig {
	AtmospherePhysicsConfig atmosphere{};
	Dynamics::InternalStructureProfile internal_structure{};
	Dynamics::ThermalInertiaConfig thermal_inertia{};
	Dynamics::TidalGeothermalConfig tidal_geothermal{};

	Dynamics::InternalStructureMetrics cached_metrics{};
	double computed_phase_lag_rad{0.0};
	double computed_tidal_heating{0.0};
	double applied_tidal_temperature_delta_k{0.0};

	void sanitize() noexcept {
		atmosphere.sanitize();
		internal_structure.sanitize();
		thermal_inertia.sanitize();
		tidal_geothermal.sanitize();
	}
};

class BodyExtendedPhysicsRegistry {
private:
	mutable std::mutex mutex_{};
	std::unordered_map<uint32_t, BodyExtendedPhysicsConfig> entries_{};

public:
	[[nodiscard]] BodyExtendedPhysicsConfig get(uint32_t body_id) const {
		std::lock_guard<std::mutex> lock(mutex_);
		const auto it = entries_.find(body_id);
		return (it != entries_.end()) ? it->second : BodyExtendedPhysicsConfig{};
	}

	void set(uint32_t body_id, BodyExtendedPhysicsConfig config) {
		config.sanitize();
		std::lock_guard<std::mutex> lock(mutex_);
		entries_[body_id] = config;
	}

	void erase(uint32_t body_id) {
		std::lock_guard<std::mutex> lock(mutex_);
		entries_.erase(body_id);
	}

	void clear() {
		std::lock_guard<std::mutex> lock(mutex_);
		entries_.clear();
	}

	void apply_to(uint32_t body_id, GpuBodyData& data) const {
		const BodyExtendedPhysicsConfig cfg = get(body_id);
		data.atmosphere_detail_level = static_cast<uint32_t>(cfg.atmosphere.detail_level);
		data.atmosphere_profile_type = static_cast<uint32_t>(cfg.atmosphere.profile_type);
		data.atmosphere_scale_height = cfg.atmosphere.scale_height;
		data.atmosphere_surface_density = cfg.atmosphere.surface_density;
		data.atmosphere_refractive_index_n0 = cfg.atmosphere.refractive_index_n0;
		data.atmosphere_rayleigh_r = cfg.atmosphere.rayleigh_coefficients[0];
		data.atmosphere_rayleigh_g = cfg.atmosphere.rayleigh_coefficients[1];
		data.atmosphere_rayleigh_b = cfg.atmosphere.rayleigh_coefficients[2];
		data.atmosphere_mie_density = cfg.atmosphere.mie_density;
		data.atmosphere_mie_anisotropy = cfg.atmosphere.mie_anisotropy;
		data.atmosphere_absorption_r = cfg.atmosphere.absorption_coefficients[0];
		data.atmosphere_absorption_g = cfg.atmosphere.absorption_coefficients[1];
		data.atmosphere_absorption_b = cfg.atmosphere.absorption_coefficients[2];
		data.atmosphere_adiabatic_index = cfg.atmosphere.adiabatic_index;

		data.thermal_inertia = cfg.thermal_inertia.enabled ? static_cast<float>(cfg.thermal_inertia.thermal_inertia) : 0.0f;
		data.surface_conductivity = cfg.thermal_inertia.enabled ? static_cast<float>(cfg.thermal_inertia.surface_conductivity) : 0.0f;
		data.thermal_phase_lag_rad = cfg.thermal_inertia.enabled ? static_cast<float>(cfg.computed_phase_lag_rad) : 0.0f;
		data.night_heat_retention = cfg.thermal_inertia.enabled ? static_cast<float>(cfg.thermal_inertia.heat_retention_factor) : 0.0f;

		data.tidal_love_k2 = static_cast<float>(cfg.cached_metrics.tidal_love_number_k2);
		data.tidal_rigidity = static_cast<float>(cfg.cached_metrics.effective_rigidity_pa);
		data.tidal_heating_power = cfg.tidal_geothermal.enabled ? static_cast<float>(cfg.computed_tidal_heating) : 0.0f;
		data.geothermal_fissure_glow = cfg.tidal_geothermal.enabled ? static_cast<float>(cfg.tidal_geothermal.fissure_luminescence_gain) : 0.0f;
		data.geothermal_fissure_scale = static_cast<float>(cfg.tidal_geothermal.fissure_scale);
		data.moment_of_inertia_factor = static_cast<float>(cfg.cached_metrics.moment_of_inertia_factor);
	}
};

struct AtmosphereMarchResult {
	bool hit_surface{false};
	bool crossed_shell{false};
	double hit_t{1.0e30};
	std::array<double, 3> surface_local_pos{0.0, 0.0, 0.0};
	std::array<double, 3> surface_local_normal{0.0, 0.0, 1.0};
	std::array<double, 3> ray_dir_world{0.0, 0.0, 1.0};
	std::array<float, 3> in_scatter{0.0f, 0.0f, 0.0f};
	std::array<float, 3> transmittance{1.0f, 1.0f, 1.0f};
};

class AtmospherePhysicsEvaluator {
public:
	[[nodiscard]] static double smooth_step(double e0, double e1, double x) noexcept {
		const double t = std::clamp((x - e0) / std::max(e1 - e0, 1.0e-9), 0.0, 1.0);
		return t * t * (3.0 - 2.0 * t);
	}

	[[nodiscard]] static double shell_fraction(const GpuBodyData& body) noexcept {
		return std::clamp(static_cast<double>(body.atmosphere_scale_height) * 5.5, 0.03, 0.75);
	}

	[[nodiscard]] static double density_ratio(double altitude_norm, uint32_t profile_type, double scale_height, double gamma) noexcept {
		const double h = std::max(altitude_norm, 0.0);
		const double sh = std::max(scale_height, 1.0e-4);
		if (profile_type == 1U) {
			const double g_m1 = std::max(gamma - 1.0, 0.05);
			const double base = 1.0 - (g_m1 / gamma) * (h / sh);
			return (base > 0.0) ? std::pow(base, 1.0 / g_m1) : 0.0;
		}
		return std::exp(-h / sh);
	}

	static void density_and_derivative(double altitude_norm, uint32_t profile_type, double scale_height, double gamma, double& out_rho, double& out_drho_dh) noexcept {
		const double h = std::max(altitude_norm, 0.0);
		const double sh = std::max(scale_height, 1.0e-4);
		if (profile_type == 1U) {
			const double g_m1 = std::max(gamma - 1.0, 0.05);
			const double base = 1.0 - (g_m1 / gamma) * (h / sh);
			if (base > 0.0) {
				out_rho = std::pow(base, 1.0 / g_m1);
				out_drho_dh = -(1.0 / (gamma * sh)) * std::pow(base, (2.0 - gamma) / g_m1);
			} else {
				out_rho = 0.0;
				out_drho_dh = 0.0;
			}
			return;
		}
		out_rho = std::exp(-h / sh);
		out_drho_dh = -out_rho / sh;
	}

	[[nodiscard]] static double profile_column_factor(uint32_t profile_type, double adiabatic_index) noexcept {
		if (profile_type == 1U) {
			const double g_m1 = std::max(adiabatic_index - 1.0, 0.05);
			return std::clamp(std::sqrt(adiabatic_index / g_m1) * 0.65, 0.5, 2.2);
		}
		return 1.0;
	}

	[[nodiscard]] static std::array<float, 3> solar_transmittance(
		const GpuBodyData& body,
		const std::array<double, 3>& normal,
		const std::array<double, 3>& light_dir,
		bool light_lit,
		bool shadowed,
		double global_intensity,
		double g_over_c2 = 1.0
	) noexcept {
		if (!light_lit || shadowed || body.atmosphere_detail_level == 0U || body.atmosphere_mode == 2U || body.atmosphere_mode == 5U) {
			return {1.0f, 1.0f, 1.0f};
		}
		const double sh = std::clamp(static_cast<double>(body.atmosphere_scale_height), 0.005, 0.8);
		const double sqrt_sh = std::sqrt(sh);
		const double col_factor = profile_column_factor(body.atmosphere_profile_type, static_cast<double>(body.atmosphere_adiabatic_index));
		const double n0_minus_1 = static_cast<double>(body.atmosphere_refractive_index_n0) * std::max(static_cast<double>(body.atmosphere_surface_density), 0.0);
		const double r_body = std::max(body.radius, 1.0e-6);
		const double grav_gm = (body.mass > 0.0) ? (2.0 * body.mass * std::max(g_over_c2, 0.0)) : 0.0;
		const double dip = (body.atmosphere_detail_level >= 3U) ? (n0_minus_1 * std::sqrt(2.0 / sh) + grav_gm / r_body) : 0.0;
		const double mu_sun = (normal[0] * light_dir[0] + normal[1] * light_dir[1] + normal[2] * light_dir[2]) + dip;
		const double sun_airmass = (mu_sun >= 0.0)
			? (1.0 / std::max(mu_sun + 0.12 * sqrt_sh, 0.04))
			: ((1.0 + 4.0 * std::abs(mu_sun)) / std::max(0.12 * sqrt_sh, 0.04));
		const double density = static_cast<double>(body.atmosphere_surface_density) * std::max(global_intensity, 0.0) * (0.25 + 2.0 * body.atmosphere_thickness) * (0.5 + 3.5 * sh) * col_factor;
		const std::array<double, 3> beta_r{
			static_cast<double>(body.atmosphere_rayleigh_r) * density,
			static_cast<double>(body.atmosphere_rayleigh_g) * density,
			static_cast<double>(body.atmosphere_rayleigh_b) * density
		};
		const std::array<double, 3> beta_abs{
			static_cast<double>(body.atmosphere_absorption_r) * density,
			static_cast<double>(body.atmosphere_absorption_g) * density,
			static_cast<double>(body.atmosphere_absorption_b) * density
		};
		const double beta_m = static_cast<double>(body.atmosphere_mie_density) * density;
		std::array<float, 3> trans{1.0f, 1.0f, 1.0f};
		for (size_t c = 0; c < 3; ++c) {
			const double ext_c = beta_r[c] + beta_m + beta_abs[c];
			trans[c] = static_cast<float>(std::exp(-ext_c * sun_airmass * 0.16));
		}
		return trans;
	}

	[[nodiscard]] static std::array<float, 3> evaluate(
		const GpuBodyData& body,
		const std::array<double, 3>& hit_pos,
		const std::array<double, 3>& ray_dir,
		const std::array<double, 3>& normal,
		const std::array<double, 3>& light_dir,
		const std::array<float, 3>& light_color,
		float light_intensity,
		bool light_lit,
		bool shadowed,
		double view_dot_n,
		double global_intensity,
		const std::array<float, 3>& surf_color,
		double g_over_c2 = 1.0
	) noexcept {
		const float atmo_thick = static_cast<float>(body.atmosphere_thickness) * static_cast<float>(std::max(global_intensity, 0.0));
		const std::array<float, 3> acol{
			static_cast<float>(body.atmosphere_color[0]),
			static_cast<float>(body.atmosphere_color[1]),
			static_cast<float>(body.atmosphere_color[2])
		};
		const float aa = static_cast<float>(body.atmosphere_color[3]);

		if (body.atmosphere_detail_level == 0U) {
			const float rim = std::pow(1.0f - static_cast<float>(view_dot_n), 3.0f);
			return {
				surf_color[0] * (1.0f - rim * aa) + acol[0] * rim * atmo_thick * 2.5f,
				surf_color[1] * (1.0f - rim * aa) + acol[1] * rim * atmo_thick * 2.5f,
				surf_color[2] * (1.0f - rim * aa) + acol[2] * rim * atmo_thick * 2.5f
			};
		}

		const bool is_corona = (body.atmosphere_mode == 5U);
		const double sh = std::clamp(static_cast<double>(body.atmosphere_scale_height), 0.005, 0.8);
		const double sqrt_sh = std::sqrt(sh);
		const double col_factor = profile_column_factor(body.atmosphere_profile_type, static_cast<double>(body.atmosphere_adiabatic_index));
		const double mu_sun = (light_lit && !is_corona) ? (normal[0] * light_dir[0] + normal[1] * light_dir[1] + normal[2] * light_dir[2]) : 1.0;
		const double cos_theta_scatter = (light_lit && !is_corona) ? -(ray_dir[0] * light_dir[0] + ray_dir[1] * light_dir[1] + ray_dir[2] * light_dir[2]) : 0.0;
		const double rayleigh_phase = 0.75 * (1.0 + cos_theta_scatter * cos_theta_scatter);
		const double g = std::clamp(static_cast<double>(body.atmosphere_mie_anisotropy), -0.95, 0.95);
		const double g2 = g * g;
		const double mie_denom = std::max(1.0 + g2 - 2.0 * g * cos_theta_scatter, 1.0e-4);
		const double mie_phase = (1.0 - g2) / (4.0 * 3.14159265 * mie_denom * std::sqrt(mie_denom));

		const double path_airmass = 1.0 / std::max(view_dot_n + 0.15 * sqrt_sh, 0.04);
		const double sun_airmass = (mu_sun >= 0.0)
			? (1.0 / std::max(mu_sun + 0.12 * sqrt_sh, 0.04))
			: ((1.0 + 4.0 * std::abs(mu_sun)) / std::max(0.12 * sqrt_sh, 0.04));
		const double density = static_cast<double>(body.atmosphere_surface_density) * std::max(global_intensity, 0.0) * (0.25 + 2.0 * body.atmosphere_thickness) * (0.5 + 3.5 * sh) * col_factor;

		const std::array<double, 3> beta_r{
			static_cast<double>(body.atmosphere_rayleigh_r) * density,
			static_cast<double>(body.atmosphere_rayleigh_g) * density,
			static_cast<double>(body.atmosphere_rayleigh_b) * density
		};
		const std::array<double, 3> beta_abs{
			static_cast<double>(body.atmosphere_absorption_r) * density,
			static_cast<double>(body.atmosphere_absorption_g) * density,
			static_cast<double>(body.atmosphere_absorption_b) * density
		};
		const double beta_m = static_cast<double>(body.atmosphere_mie_density) * density;
		const double corona_gain = is_corona ? std::max(body.emission_intensity, 0.5) : 1.0;

		if (body.atmosphere_detail_level == 1U || body.atmosphere_detail_level == 2U) {
			const double twilight = (!light_lit || is_corona) ? 1.0 : (shadowed ? 0.0 : smooth_step(-0.22 - 0.35 * sh, 0.22, mu_sun));
			const double multi_twilight = (!light_lit || is_corona) ? 1.0 : (shadowed ? 0.12 : smooth_step(-0.42 - 0.45 * sh, 0.30, mu_sun));
			const bool level2 = (body.atmosphere_detail_level == 2U);
			std::array<float, 3> out{};
			for (size_t c = 0; c < 3; ++c) {
				const double ext_c = beta_r[c] + beta_m + beta_abs[c];
				const double tau_view = ext_c * path_airmass * 0.18;
				const double tau_sun = ext_c * sun_airmass * 0.16;
				const double trans_view = std::exp(-tau_view);
				const double trans_sun = (light_lit && !is_corona) ? std::exp(-tau_sun) : 1.0;
				const double single_scat = (beta_r[c] * rayleigh_phase + beta_m * mie_phase) * path_airmass * 0.22 * trans_sun * twilight;
				double multi_scat = 0.0;
				if (level2) {
					const double omega0 = (beta_r[c] + beta_m) / std::max(ext_c, 1.0e-5);
					multi_scat = (omega0 / std::max(1.0 - 0.5 * omega0, 0.2)) * (1.0 - trans_view) * (0.14 * multi_twilight + 0.03);
				}
				const double l_col = (light_lit && !is_corona) ? static_cast<double>(light_color[c]) * static_cast<double>(light_intensity) : corona_gain;
				const double tinted_scatter = (single_scat + multi_scat) * l_col * (0.55 + 0.45 * static_cast<double>(acol[c]));
				out[c] = static_cast<float>(static_cast<double>(surf_color[c]) * trans_view + tinted_scatter);
			}
			return out;
		}

		const double r_body = std::max(body.radius, 1.0e-6);
		const double h_scale = sh * r_body;
		const double shell_thickness = shell_fraction(body) * r_body;
		const double r_outer = r_body + shell_thickness;
		const std::array<double, 3> bpos{body.position[0], body.position[1], body.position[2]};

		std::array<double, 3> p{hit_pos[0] - bpos[0], hit_pos[1] - bpos[1], hit_pos[2] - bpos[2]};
		std::array<double, 3> d{-ray_dir[0], -ray_dir[1], -ray_dir[2]};
		const double step_len = shell_thickness / 12.0;
		const double n0_minus_1 = static_cast<double>(body.atmosphere_refractive_index_n0) * std::max(static_cast<double>(body.atmosphere_surface_density), 0.0);
		const double grav_gm = (body.mass > 0.0) ? (2.0 * body.mass * std::max(g_over_c2, 0.0)) : 0.0;
		const double dip_base = n0_minus_1 * std::sqrt(2.0 / sh) + grav_gm / r_body;
		static constexpr std::array<double, 3> kDispersionWeights{0.97, 1.00, 1.045};

		std::array<double, 3> accum_in{0.0, 0.0, 0.0};
		std::array<double, 3> optical_depth{0.0, 0.0, 0.0};

		for (int s = 0; s < 12; ++s) {
			const double r_curr = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
			if (r_curr > r_outer * 1.01) break;
			const double alt_norm = std::max((r_curr - r_body) / r_body, 0.0);
			double rho_rel = 0.0;
			double drho_dh = 0.0;
			density_and_derivative(alt_norm, body.atmosphere_profile_type, sh, static_cast<double>(body.atmosphere_adiabatic_index), rho_rel, drho_dh);

			if (r_curr > 1.0e-6) {
				const std::array<double, 3> r_hat{p[0] / r_curr, p[1] / r_curr, p[2] / r_curr};
				const double n_val = 1.0 + n0_minus_1 * rho_rel;
				const double dn_dr = n0_minus_1 * (drho_dh / r_body);
				const double grav_bend = grav_gm / std::max(r_curr * r_curr, 1.0e-9);
				const double bend_strength = (dn_dr / std::max(n_val, 1.0) - grav_bend) * step_len;
				const double r_dot_d = r_hat[0] * d[0] + r_hat[1] * d[1] + r_hat[2] * d[2];
				for (size_t c = 0; c < 3; ++c) {
					d[c] += bend_strength * (r_hat[c] - r_dot_d * d[c]);
				}
				const double d_len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
				if (d_len > 1.0e-9) {
					d[0] /= d_len; d[1] /= d_len; d[2] /= d_len;
				}

				const double mu_local = (light_lit && !is_corona) ? (r_hat[0] * light_dir[0] + r_hat[1] * light_dir[1] + r_hat[2] * light_dir[2]) : 1.0;
				const double ds_norm = (step_len / std::max(h_scale, 1.0e-6)) * rho_rel * 0.22;

				for (size_t c = 0; c < 3; ++c) {
					const double mu_eff = mu_local + dip_base * kDispersionWeights[c] * rho_rel;
					const double sun_path = (mu_eff >= 0.0)
						? (1.0 / std::max(mu_eff + 0.12 * sqrt_sh, 0.04))
						: ((1.0 + 3.5 * std::abs(mu_eff)) / std::max(0.12 * sqrt_sh, 0.04));
					const double twilight = (!light_lit || is_corona) ? 1.0 : (shadowed ? 0.05 : smooth_step(-0.28 - 0.35 * sh, 0.22, mu_eff));
					const double ext_c = beta_r[c] + beta_m + beta_abs[c];
					const double seg_tau = ext_c * ds_norm;
					optical_depth[c] += seg_tau;
					const double tau_sun = (light_lit && !is_corona) ? (ext_c * sun_path * rho_rel * 0.14) : 0.0;
					const double trans_total = std::exp(-(optical_depth[c] + tau_sun));
					const double in_scat = (beta_r[c] * rayleigh_phase + beta_m * mie_phase) * ds_norm * trans_total * twilight;
					const double l_col = (light_lit && !is_corona) ? static_cast<double>(light_color[c]) * static_cast<double>(light_intensity) : corona_gain;
					accum_in[c] += in_scat * l_col * (0.5 + 0.5 * static_cast<double>(acol[c]));
				}
			}

			p[0] += d[0] * step_len;
			p[1] += d[1] * step_len;
			p[2] += d[2] * step_len;
		}

		std::array<float, 3> out{};
		for (size_t c = 0; c < 3; ++c) {
			const double trans_view = std::exp(-optical_depth[c]);
			out[c] = static_cast<float>(static_cast<double>(surf_color[c]) * trans_view + accum_in[c]);
		}
		return out;
	}

	static void evaluate_limb(
		const GpuBodyData& body,
		const std::array<double, 3>& closest_rel_pos,
		const std::array<double, 3>& ray_dir,
		const std::array<double, 3>& light_dir,
		const std::array<float, 3>& light_color,
		float light_intensity,
		bool light_lit,
		double r_norm_min,
		double global_intensity,
		std::array<float, 3>& out_scatter,
		std::array<float, 3>& out_transmittance
	) noexcept {
		out_scatter = {0.0f, 0.0f, 0.0f};
		out_transmittance = {1.0f, 1.0f, 1.0f};
		if (body.atmosphere_detail_level == 0U || body.atmosphere_mode == 2U) return;

		const double density_base = static_cast<double>(body.atmosphere_surface_density) * std::max(global_intensity, 0.0) * (0.25 + 2.0 * body.atmosphere_thickness);
		if (density_base <= 1.0e-6) return;

		const double sh = std::clamp(static_cast<double>(body.atmosphere_scale_height), 0.005, 0.8);
		const double alt_norm = std::max(r_norm_min - 1.0, 0.0);
		const double rho_limb = density_ratio(alt_norm, body.atmosphere_profile_type, sh, static_cast<double>(body.atmosphere_adiabatic_index));
		if (rho_limb <= 1.0e-5) return;

		const bool is_corona = (body.atmosphere_mode == 5U);
		const double col_factor = profile_column_factor(body.atmosphere_profile_type, static_cast<double>(body.atmosphere_adiabatic_index));
		const double density = density_base * (0.5 + 3.5 * sh) * col_factor;
		const double sqrt_sh = std::sqrt(sh);
		const double chapman_limb = std::sqrt(2.0 * 3.14159265 / sh) * rho_limb * 0.22;

		const double r_len = std::max(std::sqrt(closest_rel_pos[0] * closest_rel_pos[0] + closest_rel_pos[1] * closest_rel_pos[1] + closest_rel_pos[2] * closest_rel_pos[2]), 1.0e-9);
		const std::array<double, 3> r_hat{closest_rel_pos[0] / r_len, closest_rel_pos[1] / r_len, closest_rel_pos[2] / r_len};
		const double mu_sun = (light_lit && !is_corona) ? (r_hat[0] * light_dir[0] + r_hat[1] * light_dir[1] + r_hat[2] * light_dir[2]) : 1.0;
		const double cos_theta_scatter = (light_lit && !is_corona) ? -(ray_dir[0] * light_dir[0] + ray_dir[1] * light_dir[1] + ray_dir[2] * light_dir[2]) : 0.0;
		const double rayleigh_phase = 0.75 * (1.0 + cos_theta_scatter * cos_theta_scatter);
		const double g = std::clamp(static_cast<double>(body.atmosphere_mie_anisotropy), -0.95, 0.95);
		const double g2 = g * g;
		const double mie_denom = std::max(1.0 + g2 - 2.0 * g * cos_theta_scatter, 1.0e-4);
		const double mie_phase = (1.0 - g2) / (4.0 * 3.14159265 * mie_denom * std::sqrt(mie_denom));

		const double sun_airmass = (mu_sun >= 0.0)
			? (1.0 / std::max(mu_sun + 0.12 * sqrt_sh, 0.04))
			: ((1.0 + 4.0 * std::abs(mu_sun)) / std::max(0.12 * sqrt_sh, 0.04));
		const double twilight = (!light_lit || is_corona) ? 1.0 : smooth_step(-0.25 - 0.35 * sh, 0.20, mu_sun);
		const double multi_twilight = (!light_lit || is_corona) ? 1.0 : smooth_step(-0.45 - 0.45 * sh, 0.25, mu_sun);
		const bool level2 = (body.atmosphere_detail_level >= 2U);
		const double corona_gain = is_corona ? std::max(body.emission_intensity, 0.5) : 1.0;

		const std::array<double, 3> beta_r{
			static_cast<double>(body.atmosphere_rayleigh_r) * density,
			static_cast<double>(body.atmosphere_rayleigh_g) * density,
			static_cast<double>(body.atmosphere_rayleigh_b) * density
		};
		const std::array<double, 3> beta_abs{
			static_cast<double>(body.atmosphere_absorption_r) * density,
			static_cast<double>(body.atmosphere_absorption_g) * density,
			static_cast<double>(body.atmosphere_absorption_b) * density
		};
		const double beta_m = static_cast<double>(body.atmosphere_mie_density) * density;
		const std::array<float, 3> acol{
			static_cast<float>(body.atmosphere_color[0]),
			static_cast<float>(body.atmosphere_color[1]),
			static_cast<float>(body.atmosphere_color[2])
		};

		for (size_t c = 0; c < 3; ++c) {
			const double ext_c = beta_r[c] + beta_m + beta_abs[c];
			const double tau_limb = ext_c * chapman_limb * 0.22;
			const double trans_limb = std::exp(-tau_limb);
			const double tau_sun = (light_lit && !is_corona) ? (ext_c * sun_airmass * rho_limb * 0.16) : 0.0;
			const double trans_sun = std::exp(-tau_sun);
			const double omega0 = (beta_r[c] + beta_m) / std::max(ext_c, 1.0e-5);
			const double phase_mix = (beta_r[c] * rayleigh_phase + beta_m * mie_phase) / std::max(beta_r[c] + beta_m, 1.0e-5);
			const double single_s = (1.0 - trans_limb) * omega0 * phase_mix * trans_sun * twilight * 0.65;
			const double multi_s = level2 ? ((1.0 - trans_limb) * omega0 * 0.14 * multi_twilight) : 0.0;
			const double l_col = (light_lit && !is_corona) ? static_cast<double>(light_color[c]) * static_cast<double>(light_intensity) : corona_gain;
			out_transmittance[c] = static_cast<float>(trans_limb);
			out_scatter[c] = static_cast<float>((single_s + multi_s) * l_col * (0.55 + 0.45 * static_cast<double>(acol[c])));
		}
	}

	[[nodiscard]] static AtmosphereMarchResult march_curved_refractive(
		const GpuBodyData& body,
		const std::array<double, 3>& local_origin,
		const std::array<double, 3>& local_dir,
		const std::array<double, 3>& world_dir,
		const std::array<double, 3>& local_light_dir,
		const std::array<float, 3>& light_color,
		float light_intensity,
		bool light_lit,
		double scale_a,
		double scale_b,
		double scale_c,
		double max_dist,
		double global_intensity,
		double g_over_c2 = 1.0
	) noexcept {
		AtmosphereMarchResult res;
		res.ray_dir_world = world_dir;
		if (body.atmosphere_detail_level < 3U || body.atmosphere_mode == 2U) return res;

		const double sh = std::clamp(static_cast<double>(body.atmosphere_scale_height), 0.005, 0.8);
		const double shell_f = shell_fraction(body);
		const double outer_scale = 1.0 + shell_f;
		const double oa = scale_a * outer_scale;
		const double ob = scale_b * outer_scale;
		const double oc = scale_c * outer_scale;
		const double inv_oa2 = 1.0 / (oa * oa);
		const double inv_ob2 = 1.0 / (ob * ob);
		const double inv_oc2 = 1.0 / (oc * oc);

		const double A = local_dir[0] * local_dir[0] * inv_oa2 + local_dir[1] * local_dir[1] * inv_ob2 + local_dir[2] * local_dir[2] * inv_oc2;
		const double B = 2.0 * (local_origin[0] * local_dir[0] * inv_oa2 + local_origin[1] * local_dir[1] * inv_ob2 + local_origin[2] * local_dir[2] * inv_oc2);
		const double C = local_origin[0] * local_origin[0] * inv_oa2 + local_origin[1] * local_origin[1] * inv_ob2 + local_origin[2] * local_origin[2] * inv_oc2 - 1.0;
		const double discr = B * B - 4.0 * A * C;
		if (!(A > 1.0e-300) || !(discr >= 0.0)) return res;

		const double sqrt_d = std::sqrt(discr);
		const double t_enter = std::max((-B - sqrt_d) / (2.0 * A), 0.0);
		const double t_exit = std::min((-B + sqrt_d) / (2.0 * A), max_dist);
		if (t_exit <= t_enter + 1.0e-9) return res;

		res.crossed_shell = true;
		const int kSteps = 14;
		const double total_len = t_exit - t_enter;
		const double ds = total_len / static_cast<double>(kSteps);

		const double inv_a2 = 1.0 / (scale_a * scale_a);
		const double inv_b2 = 1.0 / (scale_b * scale_b);
		const double inv_c2 = 1.0 / (scale_c * scale_c);
		const double r_body = std::max(body.radius, 1.0e-6);
		const double h_scale = sh * r_body;
		const double sqrt_sh = std::sqrt(sh);

		const bool is_corona = (body.atmosphere_mode == 5U);
		const double n0_minus_1 = static_cast<double>(body.atmosphere_refractive_index_n0) * std::max(static_cast<double>(body.atmosphere_surface_density), 0.0);
		const double grav_gm = (body.mass > 0.0) ? (2.0 * body.mass * std::max(g_over_c2, 0.0)) : 0.0;
		const double dip_base = n0_minus_1 * std::sqrt(2.0 / sh) + grav_gm / r_body;
		const double col_factor = profile_column_factor(body.atmosphere_profile_type, static_cast<double>(body.atmosphere_adiabatic_index));
		static constexpr std::array<double, 3> kDispersionWeights{0.97, 1.00, 1.045};

		const double density = static_cast<double>(body.atmosphere_surface_density) * std::max(global_intensity, 0.0) * (0.25 + 2.0 * body.atmosphere_thickness) * (0.5 + 3.5 * sh) * col_factor;
		const std::array<double, 3> beta_r{
			static_cast<double>(body.atmosphere_rayleigh_r) * density,
			static_cast<double>(body.atmosphere_rayleigh_g) * density,
			static_cast<double>(body.atmosphere_rayleigh_b) * density
		};
		const std::array<double, 3> beta_abs{
			static_cast<double>(body.atmosphere_absorption_r) * density,
			static_cast<double>(body.atmosphere_absorption_g) * density,
			static_cast<double>(body.atmosphere_absorption_b) * density
		};
		const double beta_m = static_cast<double>(body.atmosphere_mie_density) * density;
		const double g = std::clamp(static_cast<double>(body.atmosphere_mie_anisotropy), -0.95, 0.95);
		const double g2 = g * g;
		const double corona_gain = is_corona ? std::max(body.emission_intensity, 0.5) : 1.0;
		const std::array<float, 3> acol{
			static_cast<float>(body.atmosphere_color[0]),
			static_cast<float>(body.atmosphere_color[1]),
			static_cast<float>(body.atmosphere_color[2])
		};

		std::array<double, 3> p{
			local_origin[0] + t_enter * local_dir[0],
			local_origin[1] + t_enter * local_dir[1],
			local_origin[2] + t_enter * local_dir[2]
		};
		std::array<double, 3> d = local_dir;

		auto norm_radius = [&](const std::array<double, 3>& q) noexcept -> double {
			return std::sqrt(q[0] * q[0] * inv_a2 + q[1] * q[1] * inv_b2 + q[2] * q[2] * inv_c2);
		};

		std::array<double, 3> trans{1.0, 1.0, 1.0};
		std::array<double, 3> accum{0.0, 0.0, 0.0};
		double r_norm_curr = norm_radius(p);

		for (int s = 0; s < kSteps; ++s) {
			if (r_norm_curr <= 1.0 + 1.0e-7) {
				res.hit_surface = true;
				res.hit_t = t_enter + static_cast<double>(s) * ds;
				res.surface_local_pos = p;
				break;
			}
			if (s > 0 && r_norm_curr > outer_scale * 1.01) {
				break;
			}

			const double r_curr = std::max(std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]), 1.0e-9);
			const std::array<double, 3> r_hat{p[0] / r_curr, p[1] / r_curr, p[2] / r_curr};
			const double alt_norm = std::max(r_norm_curr - 1.0, 0.0);
			double rho_rel = 0.0;
			double drho_dh = 0.0;
			density_and_derivative(alt_norm, body.atmosphere_profile_type, sh, static_cast<double>(body.atmosphere_adiabatic_index), rho_rel, drho_dh);

			const double n_val = 1.0 + n0_minus_1 * rho_rel;
			const double dn_dr = n0_minus_1 * (drho_dh / r_body);
			const double grav_bend = grav_gm / std::max(r_curr * r_curr, 1.0e-9);
			const double bend_strength = (dn_dr / std::max(n_val, 1.0) - grav_bend) * ds;
			const double r_dot_d = r_hat[0] * d[0] + r_hat[1] * d[1] + r_hat[2] * d[2];
			for (size_t c = 0; c < 3; ++c) {
				d[c] += bend_strength * (r_hat[c] - r_dot_d * d[c]);
			}
			const double d_len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
			if (d_len > 1.0e-9) {
				d[0] /= d_len; d[1] /= d_len; d[2] /= d_len;
			}

			const std::array<double, 3> p_next{p[0] + d[0] * ds, p[1] + d[1] * ds, p[2] + d[2] * ds};
			const double r_norm_next = norm_radius(p_next);

			double step_frac = 1.0;
			bool hitting_now = false;
			if (r_norm_next <= 1.0) {
				step_frac = std::clamp((r_norm_curr - 1.0) / std::max(r_norm_curr - r_norm_next, 1.0e-9), 0.0, 1.0);
				hitting_now = true;
			}
			const double ds_eff = ds * step_frac;

			if (rho_rel > 1.0e-6 && ds_eff > 1.0e-9 && alt_norm <= shell_f * 1.02) {
				const double cos_theta_scatter = (light_lit && !is_corona) ? -(d[0] * local_light_dir[0] + d[1] * local_light_dir[1] + d[2] * local_light_dir[2]) : 0.0;
				const double rayleigh_phase = 0.75 * (1.0 + cos_theta_scatter * cos_theta_scatter);
				const double mie_denom = std::max(1.0 + g2 - 2.0 * g * cos_theta_scatter, 1.0e-4);
				const double mie_phase = (1.0 - g2) / (4.0 * 3.14159265 * mie_denom * std::sqrt(mie_denom));
				const double mu_local = (light_lit && !is_corona) ? (r_hat[0] * local_light_dir[0] + r_hat[1] * local_light_dir[1] + r_hat[2] * local_light_dir[2]) : 1.0;
				const double ds_norm = (ds_eff / std::max(h_scale, 1.0e-6)) * rho_rel * 0.20;

				for (size_t c = 0; c < 3; ++c) {
					const double mu_eff = mu_local + dip_base * kDispersionWeights[c] * rho_rel;
					const double sun_path = (mu_eff >= 0.0)
						? (1.0 / std::max(mu_eff + 0.12 * sqrt_sh, 0.04))
						: ((1.0 + 3.5 * std::abs(mu_eff)) / std::max(0.12 * sqrt_sh, 0.04));
					const double twilight = (!light_lit || is_corona) ? 1.0 : smooth_step(-0.28 - 0.35 * sh, 0.22, mu_eff);
					const double ext_c = beta_r[c] + beta_m + beta_abs[c];
					const double dtau = ext_c * ds_norm;
					const double tau_sun = (light_lit && !is_corona) ? (ext_c * sun_path * rho_rel * 0.14) : 0.0;
					const double in_s = (beta_r[c] * rayleigh_phase + beta_m * mie_phase) * ds_norm * std::exp(-tau_sun) * twilight;
					const double l_col = (light_lit && !is_corona) ? static_cast<double>(light_color[c]) * static_cast<double>(light_intensity) : corona_gain;
					accum[c] += trans[c] * in_s * l_col * (0.5 + 0.5 * static_cast<double>(acol[c]));
					trans[c] *= std::exp(-dtau);
				}
			}

			if (hitting_now) {
				res.hit_surface = true;
				res.hit_t = t_enter + (static_cast<double>(s) + step_frac) * ds;
				res.surface_local_pos = {p[0] + d[0] * ds_eff, p[1] + d[1] * ds_eff, p[2] + d[2] * ds_eff};
				break;
			}
			p = p_next;
			r_norm_curr = r_norm_next;
		}

		if (res.hit_surface) {
			double lnx = res.surface_local_pos[0] * inv_a2;
			double lny = res.surface_local_pos[1] * inv_b2;
			double lnz = res.surface_local_pos[2] * inv_c2;
			const double nlen = std::sqrt(lnx * lnx + lny * lny + lnz * lnz);
			if (nlen > 1.0e-12) {
				lnx /= nlen; lny /= nlen; lnz /= nlen;
			}
			res.surface_local_normal = {lnx, lny, lnz};
		}

		res.ray_dir_world = d;
		for (size_t c = 0; c < 3; ++c) {
			res.in_scatter[c] = static_cast<float>(accum[c]);
			res.transmittance[c] = static_cast<float>(trans[c]);
		}
		return res;
	}
};

}
