#pragma once

#include "relativistic/io/scenario/scenario_serializer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Relativistic::IO {

enum class ScenarioDiffKind : uint8_t {
	Added = 0,
	Removed = 1,
	Modified = 2
};

enum class ScenarioDiffCategory : uint8_t {
	Metadata = 0,
	Units = 1,
	Spacetime = 2,
	Time = 3,
	Integrator = 4,
	PrimaryDisk = 5,
	PrimaryJet = 6,
	Lighting = 7,
	Skybox = 8,
	DarkMatter = 9,
	Cosmology = 10,
	Interactions = 11,
	Observers = 12,
	Bodies = 13,
	Patterns = 14,
	Output = 15
};

[[nodiscard]] inline const char* scenario_diff_category_name(ScenarioDiffCategory category) noexcept {
	switch (category) {
		case ScenarioDiffCategory::Metadata: return "Metadata";
		case ScenarioDiffCategory::Units: return "Units";
		case ScenarioDiffCategory::Spacetime: return "Spacetime";
		case ScenarioDiffCategory::Time: return "Clock & Time";
		case ScenarioDiffCategory::Integrator: return "Integrator";
		case ScenarioDiffCategory::PrimaryDisk: return "Accretion Disk";
		case ScenarioDiffCategory::PrimaryJet: return "Relativistic Jet";
		case ScenarioDiffCategory::Lighting: return "Lighting";
		case ScenarioDiffCategory::Skybox: return "Skybox";
		case ScenarioDiffCategory::DarkMatter: return "Dark Matter";
		case ScenarioDiffCategory::Cosmology: return "Cosmology";
		case ScenarioDiffCategory::Interactions: return "Interactions";
		case ScenarioDiffCategory::Observers: return "Observers";
		case ScenarioDiffCategory::Bodies: return "Bodies & Sources";
		case ScenarioDiffCategory::Patterns: return "Patterns";
		case ScenarioDiffCategory::Output: return "Export Options";
		default: return "Other";
	}
}

struct ScenarioDiffEntry {
	ScenarioDiffCategory category{ScenarioDiffCategory::Spacetime};
	ScenarioDiffKind kind{ScenarioDiffKind::Modified};
	std::string label{};
	std::string old_value{};
	std::string new_value{};
};

struct ScenarioDiffReport {
	std::vector<ScenarioDiffEntry> entries{};
	size_t added_count{0};
	size_t removed_count{0};
	size_t modified_count{0};

	[[nodiscard]] bool empty() const noexcept {
		return entries.empty();
	}

	[[nodiscard]] size_t total_count() const noexcept {
		return entries.size();
	}
};

class ScenarioDiffEngine {
private:
	[[nodiscard]] static std::string fmt_real(double v) {
		char buf[48];
		std::snprintf(buf, sizeof(buf), "%.6g", v);
		return std::string(buf);
	}

	[[nodiscard]] static std::string fmt_bool(bool v) {
		return v ? "Enabled" : "Disabled";
	}

	[[nodiscard]] static std::string fmt_vec3(const std::array<double, 3>& v) {
		char buf[128];
		std::snprintf(buf, sizeof(buf), "(%.4g, %.4g, %.4g)", v[0], v[1], v[2]);
		return std::string(buf);
	}

	[[nodiscard]] static std::string fmt_vec3f(const std::array<float, 3>& v) {
		char buf[128];
		std::snprintf(buf, sizeof(buf), "(%.3g, %.3g, %.3g)", static_cast<double>(v[0]), static_cast<double>(v[1]), static_cast<double>(v[2]));
		return std::string(buf);
	}

	[[nodiscard]] static std::string fmt_vec4(const std::array<double, 4>& v) {
		char buf[160];
		std::snprintf(buf, sizeof(buf), "(%.4g, %.4g, %.4g)", v[1], v[2], v[3]);
		return std::string(buf);
	}

	[[nodiscard]] static bool nearly_equal(double a, double b, double rel_tol = 1e-7, double abs_tol = 1e-12) noexcept {
		const double diff = std::abs(a - b);
		return diff <= std::max(abs_tol, rel_tol * std::max(std::abs(a), std::abs(b)));
	}

	template <size_t N>
	[[nodiscard]] static bool vec_nearly_equal(const std::array<double, N>& a, const std::array<double, N>& b) noexcept {
		for (size_t i = 0; i < N; ++i) {
			if (!nearly_equal(a[i], b[i])) return false;
		}
		return true;
	}

	template <size_t N>
	[[nodiscard]] static bool vecf_nearly_equal(const std::array<float, N>& a, const std::array<float, N>& b) noexcept {
		for (size_t i = 0; i < N; ++i) {
			if (!nearly_equal(static_cast<double>(a[i]), static_cast<double>(b[i]), 1e-5, 1e-6)) return false;
		}
		return true;
	}

	static void add_entry(ScenarioDiffReport& report, ScenarioDiffCategory cat, ScenarioDiffKind kind, std::string label, std::string old_v, std::string new_v) {
		if (kind == ScenarioDiffKind::Added) ++report.added_count;
		else if (kind == ScenarioDiffKind::Removed) ++report.removed_count;
		else ++report.modified_count;
		report.entries.push_back(ScenarioDiffEntry{cat, kind, std::move(label), std::move(old_v), std::move(new_v)});
	}

	static void diff_str(ScenarioDiffReport& report, ScenarioDiffCategory cat, const char* label, const std::string& a, const std::string& b) {
		if (a != b) {
			add_entry(report, cat, ScenarioDiffKind::Modified, label, a.empty() ? "(empty)" : a, b.empty() ? "(empty)" : b);
		}
	}

	static void diff_bool(ScenarioDiffReport& report, ScenarioDiffCategory cat, const char* label, bool a, bool b) {
		if (a != b) {
			add_entry(report, cat, ScenarioDiffKind::Modified, label, fmt_bool(a), fmt_bool(b));
		}
	}

	static void diff_u32(ScenarioDiffReport& report, ScenarioDiffCategory cat, const char* label, uint32_t a, uint32_t b) {
		if (a != b) {
			add_entry(report, cat, ScenarioDiffKind::Modified, label, std::to_string(a), std::to_string(b));
		}
	}

	static void diff_i32(ScenarioDiffReport& report, ScenarioDiffCategory cat, const char* label, int a, int b) {
		if (a != b) {
			add_entry(report, cat, ScenarioDiffKind::Modified, label, std::to_string(a), std::to_string(b));
		}
	}

	static void diff_real(ScenarioDiffReport& report, ScenarioDiffCategory cat, const char* label, double a, double b) {
		if (!nearly_equal(a, b)) {
			add_entry(report, cat, ScenarioDiffKind::Modified, label, fmt_real(a), fmt_real(b));
		}
	}

	static void diff_float(ScenarioDiffReport& report, ScenarioDiffCategory cat, const char* label, float a, float b) {
		if (!nearly_equal(static_cast<double>(a), static_cast<double>(b), 1e-5, 1e-6)) {
			add_entry(report, cat, ScenarioDiffKind::Modified, label, fmt_real(static_cast<double>(a)), fmt_real(static_cast<double>(b)));
		}
	}

	[[nodiscard]] static std::string summarize_body(const ScenarioBodyConfig& b) {
		char buf[160];
		std::snprintf(buf, sizeof(buf), "%s | M=%.4g | r=%.4g | pos=(%.3g, %.3g, %.3g)",
			b.is_spacetime_source ? "Black Hole" : "Body", b.mass, b.radius,
			b.initial_position[1], b.initial_position[2], b.initial_position[3]);
		return std::string(buf);
	}

	[[nodiscard]] static std::string summarize_halo(const ScenarioDarkMatterHaloConfig& h) {
		char buf[160];
		std::snprintf(buf, sizeof(buf), "M=%.4g | a=%.4g | pos=(%.3g, %.3g, %.3g)",
			h.mass, h.scale_radius, h.position[0], h.position[1], h.position[2]);
		return std::string(buf);
	}

public:
	[[nodiscard]] static ScenarioDiffReport compare(const ScenarioDefinition& base, const ScenarioDefinition& target, bool include_metadata = true) {
		ScenarioDiffReport report;

		if (include_metadata) {
			diff_str(report, ScenarioDiffCategory::Metadata, "Scenario Name", base.scenario_name, target.scenario_name);
			diff_str(report, ScenarioDiffCategory::Metadata, "Author", base.author, target.author);
			diff_str(report, ScenarioDiffCategory::Metadata, "Version Tag", base.version_tag, target.version_tag);
			diff_str(report, ScenarioDiffCategory::Metadata, "Description", base.description, target.description);

			diff_bool(report, ScenarioDiffCategory::Output, "FITS Spectral Export", base.output.fits_enabled, target.output.fits_enabled);
			diff_bool(report, ScenarioDiffCategory::Output, "HDF5 Trajectory Export", base.output.hdf5_enabled, target.output.hdf5_enabled);
			diff_bool(report, ScenarioDiffCategory::Output, "VTK Horizon Export", base.output.vtk_enabled, target.output.vtk_enabled);
			diff_str(report, ScenarioDiffCategory::Output, "Export Directory", base.output.export_directory, target.output.export_directory);
		}

		diff_str(report, ScenarioDiffCategory::Units, "Distance Unit", base.units.distance_unit, target.units.distance_unit);
		diff_str(report, ScenarioDiffCategory::Units, "Mass Unit", base.units.mass_unit, target.units.mass_unit);
		diff_str(report, ScenarioDiffCategory::Units, "Velocity Unit", base.units.velocity_unit, target.units.velocity_unit);
		diff_str(report, ScenarioDiffCategory::Units, "Time Unit", base.units.time_unit, target.units.time_unit);
		diff_str(report, ScenarioDiffCategory::Units, "Energy Unit", base.units.energy_unit, target.units.energy_unit);
		diff_str(report, ScenarioDiffCategory::Units, "Temperature Unit", base.units.temperature_unit, target.units.temperature_unit);
		diff_str(report, ScenarioDiffCategory::Units, "Charge Unit", base.units.charge_unit, target.units.charge_unit);
		diff_str(report, ScenarioDiffCategory::Units, "Angle Unit", base.units.angle_unit, target.units.angle_unit);

		diff_str(report, ScenarioDiffCategory::Spacetime, "Metric Type", base.metric_type, target.metric_type);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Central Mass (M)", base.central_mass, target.central_mass);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Central Spin (a)", base.central_spin, target.central_spin);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Central Charge (Q)", base.central_charge, target.central_charge);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Cosmological Lambda", base.cosmological_lambda, target.cosmological_lambda);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Wormhole Throat (b0)", base.wormhole_throat, target.wormhole_throat);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Wormhole Tidal Potential", base.wormhole_tidal_potential, target.wormhole_tidal_potential);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Warp Velocity (vs)", base.warp_velocity, target.warp_velocity);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Warp Bubble Radius", base.warp_bubble_radius, target.warp_bubble_radius);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Warp Wall Sharpness", base.warp_wall_sharpness, target.warp_wall_sharpness);
		diff_real(report, ScenarioDiffCategory::Spacetime, "TeVeS Critical Acceleration", base.teves_critical_acceleration, target.teves_critical_acceleration);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Quantum gamma0", base.quantum_gamma0, target.quantum_gamma0);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Quantum alpha_loop", base.quantum_alpha_loop, target.quantum_alpha_loop);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Quantum chi_anom", base.quantum_chi_anom, target.quantum_chi_anom);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Quantum Planck Length", base.quantum_l_planck, target.quantum_l_planck);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Speed of Light (c)", base.speed_of_light, target.speed_of_light);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Gravitational Constant (G)", base.gravitational_constant, target.gravitational_constant);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Pole Guard Precision Scale", base.pole_guard_precision_scale, target.pole_guard_precision_scale);
		diff_real(report, ScenarioDiffCategory::Spacetime, "Far-Field Step Scale", base.far_field_step_scale, target.far_field_step_scale);

		diff_bool(report, ScenarioDiffCategory::Time, "Clock Paused", base.time.is_paused, target.time.is_paused);
		diff_real(report, ScenarioDiffCategory::Time, "Time Warp Factor", base.time.warp_factor, target.time.warp_factor);
		diff_real(report, ScenarioDiffCategory::Time, "Scheduler Tick Rate (Hz)", base.time.tick_rate_hz, target.time.tick_rate_hz);

		diff_str(report, ScenarioDiffCategory::Integrator, "Integrator Scheme", base.integrator.scheme, target.integrator.scheme);
		diff_real(report, ScenarioDiffCategory::Integrator, "Relative Tolerance", base.integrator.relative_tolerance, target.integrator.relative_tolerance);
		diff_real(report, ScenarioDiffCategory::Integrator, "Absolute Tolerance", base.integrator.absolute_tolerance, target.integrator.absolute_tolerance);

		{
			const ScenarioAccretionDiskConfig empty_disk{};
			const auto& a = base.has_primary_disk ? base.primary_disk : empty_disk;
			const auto& b = target.has_primary_disk ? target.primary_disk : empty_disk;
			diff_bool(report, ScenarioDiffCategory::PrimaryDisk, "Primary Disk Enabled", a.enabled, b.enabled);
			if (a.enabled || b.enabled) {
				diff_u32(report, ScenarioDiffCategory::PrimaryDisk, "Hydro Model", a.hydro_model, b.hydro_model);
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Inner Radius Scale", a.inner_radius_scale, b.inner_radius_scale);
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Outer Radius (M)", a.outer_radius_mass_units, b.outer_radius_mass_units);
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Peak Temperature (K)", a.peak_temperature_k, b.peak_temperature_k);
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Floor Temperature (K)", a.floor_temperature_k, b.floor_temperature_k);
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Brightness", a.brightness, b.brightness);
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Opacity Scale", a.opacity_scale, b.opacity_scale);
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Doppler Beaming Exponent", a.doppler_beaming_exponent, b.doppler_beaming_exponent);
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Color Saturation", a.color_saturation, b.color_saturation);
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Temperature Exponent", a.temperature_exponent, b.temperature_exponent);
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Zero-Torque Strength", a.zero_torque_strength, b.zero_torque_strength);
				if (!vecf_nearly_equal(a.tint, b.tint)) {
					add_entry(report, ScenarioDiffCategory::PrimaryDisk, ScenarioDiffKind::Modified, "Disk Tint", fmt_vec3f(a.tint), fmt_vec3f(b.tint));
				}
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Turbulence Amplitude", a.turbulence_amplitude, b.turbulence_amplitude);
				diff_i32(report, ScenarioDiffCategory::PrimaryDisk, "Spiral Arm Count", a.spiral_arm_count, b.spiral_arm_count);
				diff_float(report, ScenarioDiffCategory::PrimaryDisk, "Accretion Rate Scale", a.accretion_rate_scale, b.accretion_rate_scale);
			}
		}

		{
			const ScenarioJetConfig empty_jet{};
			const auto& a = base.has_primary_jet ? base.primary_jet : empty_jet;
			const auto& b = target.has_primary_jet ? target.primary_jet : empty_jet;
			diff_bool(report, ScenarioDiffCategory::PrimaryJet, "Jet Enabled", a.enabled, b.enabled);
			if (a.enabled || b.enabled) {
				diff_u32(report, ScenarioDiffCategory::PrimaryJet, "Field Geometry", a.geometry, b.geometry);
				diff_float(report, ScenarioDiffCategory::PrimaryJet, "Horizon Field (T)", a.horizon_field_tesla, b.horizon_field_tesla);
				diff_float(report, ScenarioDiffCategory::PrimaryJet, "Magnetization (sigma)", a.magnetization, b.magnetization);
				diff_float(report, ScenarioDiffCategory::PrimaryJet, "Outer Radius (M)", a.outer_radius_mass_units, b.outer_radius_mass_units);
				diff_float(report, ScenarioDiffCategory::PrimaryJet, "Terminal Lorentz Factor", a.lorentz_factor_max, b.lorentz_factor_max);
				diff_float(report, ScenarioDiffCategory::PrimaryJet, "Footpoint Edge (deg)", a.footpoint_edge_deg, b.footpoint_edge_deg);
				diff_u32(report, ScenarioDiffCategory::PrimaryJet, "Emission Model", a.emission_model, b.emission_model);
				diff_float(report, ScenarioDiffCategory::PrimaryJet, "Observing Frequency (Hz)", a.observing_frequency_hz, b.observing_frequency_hz);
				diff_float(report, ScenarioDiffCategory::PrimaryJet, "Jet Brightness", a.brightness, b.brightness);
			}
		}

		{
			const ScenarioLightingConfig empty_light{};
			const auto& a = base.has_lighting ? base.lighting : empty_light;
			const auto& b = target.has_lighting ? target.lighting : empty_light;
			diff_u32(report, ScenarioDiffCategory::Lighting, "Light Source Mode", a.source_mode, b.source_mode);
			diff_u32(report, ScenarioDiffCategory::Lighting, "Attenuation Mode", a.attenuation_mode, b.attenuation_mode);
			diff_real(report, ScenarioDiffCategory::Lighting, "Light Intensity", a.intensity, b.intensity);
			diff_real(report, ScenarioDiffCategory::Lighting, "Ambient Light", a.ambient, b.ambient);
			diff_real(report, ScenarioDiffCategory::Lighting, "Terminator Softness", a.terminator_softness, b.terminator_softness);
			diff_bool(report, ScenarioDiffCategory::Lighting, "Body Emission Lighting", a.body_emission_lighting_enabled, b.body_emission_lighting_enabled);
			diff_bool(report, ScenarioDiffCategory::Lighting, "Body Shadows", a.body_shadows_enabled, b.body_shadows_enabled);
			diff_bool(report, ScenarioDiffCategory::Lighting, "Body Disk Occlusion", a.body_disk_occlusion_enabled, b.body_disk_occlusion_enabled);
			diff_bool(report, ScenarioDiffCategory::Lighting, "Bodies-Only Render Mode", a.bodies_only_render_mode, b.bodies_only_render_mode);
		}

		{
			const ScenarioSkyboxConfig empty_sky{};
			const auto& a = base.has_skybox ? base.skybox : empty_sky;
			const auto& b = target.has_skybox ? target.skybox : empty_sky;
			diff_bool(report, ScenarioDiffCategory::Skybox, "Skybox Enabled", a.enabled, b.enabled);
			if (a.enabled || b.enabled) {
				diff_bool(report, ScenarioDiffCategory::Skybox, "Stars Enabled", a.stars_enabled, b.stars_enabled);
				diff_real(report, ScenarioDiffCategory::Skybox, "Star Density", a.star_density, b.star_density);
				diff_real(report, ScenarioDiffCategory::Skybox, "Star Brightness", a.star_brightness, b.star_brightness);
				diff_bool(report, ScenarioDiffCategory::Skybox, "Nebulae Enabled", a.nebulae_enabled, b.nebulae_enabled);
				diff_real(report, ScenarioDiffCategory::Skybox, "Nebula Intensity", a.nebula_intensity, b.nebula_intensity);
				diff_bool(report, ScenarioDiffCategory::Skybox, "Galaxies Enabled", a.galaxies_enabled, b.galaxies_enabled);
				diff_bool(report, ScenarioDiffCategory::Skybox, "Clusters Enabled", a.clusters_enabled, b.clusters_enabled);
				diff_bool(report, ScenarioDiffCategory::Skybox, "Dust Enabled", a.dust_enabled, b.dust_enabled);
				diff_bool(report, ScenarioDiffCategory::Skybox, "Celestial Grid", a.grid_enabled, b.grid_enabled);
				diff_u32(report, ScenarioDiffCategory::Skybox, "Background Source", a.background_source, b.background_source);
				diff_u32(report, ScenarioDiffCategory::Skybox, "Skybox Seed", a.seed, b.seed);
			}
		}

		{
			const ScenarioDarkMatterConfig empty_dm{};
			const auto& a = base.has_dark_matter ? base.dark_matter : empty_dm;
			const auto& b = target.has_dark_matter ? target.dark_matter : empty_dm;
			diff_bool(report, ScenarioDiffCategory::DarkMatter, "Dark Matter Enabled", a.enabled, b.enabled);
			diff_bool(report, ScenarioDiffCategory::DarkMatter, "DM Lensing", a.lensing_enabled, b.lensing_enabled);
			diff_bool(report, ScenarioDiffCategory::DarkMatter, "DM Visualization", a.visualization_enabled, b.visualization_enabled);
			diff_bool(report, ScenarioDiffCategory::DarkMatter, "DM Affects Bodies", a.affects_bodies, b.affects_bodies);
			diff_real(report, ScenarioDiffCategory::DarkMatter, "DM Lensing Strength", a.lensing_strength, b.lensing_strength);
			const size_t min_halos = std::min(a.halos.size(), b.halos.size());
			for (size_t i = 0; i < min_halos; ++i) {
				const auto& ha = a.halos[i];
				const auto& hb = b.halos[i];
				const std::string prefix = "Halo '" + (hb.name.empty() ? std::to_string(i + 1) : hb.name) + "' -> ";
				diff_str(report, ScenarioDiffCategory::DarkMatter, (prefix + "Name").c_str(), ha.name, hb.name);
				diff_bool(report, ScenarioDiffCategory::DarkMatter, (prefix + "Enabled").c_str(), ha.enabled, hb.enabled);
				diff_u32(report, ScenarioDiffCategory::DarkMatter, (prefix + "Profile").c_str(), ha.profile, hb.profile);
				diff_real(report, ScenarioDiffCategory::DarkMatter, (prefix + "Mass").c_str(), ha.mass, hb.mass);
				diff_real(report, ScenarioDiffCategory::DarkMatter, (prefix + "Scale Radius").c_str(), ha.scale_radius, hb.scale_radius);
				if (!vec_nearly_equal(ha.position, hb.position)) {
					add_entry(report, ScenarioDiffCategory::DarkMatter, ScenarioDiffKind::Modified, prefix + "Position", fmt_vec3(ha.position), fmt_vec3(hb.position));
				}
			}
			for (size_t i = min_halos; i < a.halos.size(); ++i) {
				add_entry(report, ScenarioDiffCategory::DarkMatter, ScenarioDiffKind::Removed, "Halo '" + a.halos[i].name + "'", summarize_halo(a.halos[i]), "(removed)");
			}
			for (size_t i = min_halos; i < b.halos.size(); ++i) {
				add_entry(report, ScenarioDiffCategory::DarkMatter, ScenarioDiffKind::Added, "Halo '" + b.halos[i].name + "'", "(none)", summarize_halo(b.halos[i]));
			}
		}

		{
			const ScenarioCosmologyConfig empty_cos{};
			const auto& a = base.has_cosmology ? base.cosmology : empty_cos;
			const auto& b = target.has_cosmology ? target.cosmology : empty_cos;
			diff_bool(report, ScenarioDiffCategory::Cosmology, "Hawking Evaporation", a.evap_enabled, b.evap_enabled);
			if (a.evap_enabled || b.evap_enabled) {
				diff_real(report, ScenarioDiffCategory::Cosmology, "Evaporation Time Accel", a.evap_time_acceleration, b.evap_time_acceleration);
				diff_real(report, ScenarioDiffCategory::Cosmology, "Remnant Mass (kg)", a.evap_minimum_mass_kg, b.evap_minimum_mass_kg);
			}
			diff_real(report, ScenarioDiffCategory::Cosmology, "LTB Hubble0", a.ltb_hubble0, b.ltb_hubble0);
			diff_real(report, ScenarioDiffCategory::Cosmology, "LTB Void Radius", a.ltb_void_radius, b.ltb_void_radius);
			diff_real(report, ScenarioDiffCategory::Cosmology, "Dark Energy Omega_m", a.de_omega_matter, b.de_omega_matter);
		}

		diff_bool(report, ScenarioDiffCategory::Interactions, "Electricity (Coulomb)", base.interactions.electricity_enabled, target.interactions.electricity_enabled);
		diff_bool(report, ScenarioDiffCategory::Interactions, "Magnetism (Dipole)", base.interactions.magnetism_enabled, target.interactions.magnetism_enabled);
		diff_bool(report, ScenarioDiffCategory::Interactions, "Collisions", base.interactions.collisions_enabled, target.interactions.collisions_enabled);
		diff_bool(report, ScenarioDiffCategory::Interactions, "Thermodynamics", base.interactions.thermodynamics_enabled, target.interactions.thermodynamics_enabled);
		diff_real(report, ScenarioDiffCategory::Interactions, "Ambient Temperature (K)", base.interactions.ambient_temperature_kelvin, target.interactions.ambient_temperature_kelvin);
		diff_bool(report, ScenarioDiffCategory::Interactions, "Fragmentation", base.interactions.fragmentation_enabled, target.interactions.fragmentation_enabled);
		diff_bool(report, ScenarioDiffCategory::Interactions, "Tidal Disruption", base.interactions.fragmentation_tidal_stress_enabled, target.interactions.fragmentation_tidal_stress_enabled);
		diff_bool(report, ScenarioDiffCategory::Interactions, "Annihilation", base.interactions.annihilation_enabled, target.interactions.annihilation_enabled);

		if (!base.observers.empty() && !target.observers.empty()) {
			const auto& oa = base.observers.front();
			const auto& ob = target.observers.front();
			if (!vec_nearly_equal(oa.position, ob.position)) {
				add_entry(report, ScenarioDiffCategory::Observers, ScenarioDiffKind::Modified, "Primary Observer Position", fmt_vec4(oa.position), fmt_vec4(ob.position));
			}
			if (oa.has_explicit_orientation && ob.has_explicit_orientation && !vec_nearly_equal(oa.orientation, ob.orientation)) {
				add_entry(report, ScenarioDiffCategory::Observers, ScenarioDiffKind::Modified, "Primary Observer Orientation", fmt_vec3(oa.orientation), fmt_vec3(ob.orientation));
			}
			diff_real(report, ScenarioDiffCategory::Observers, "Primary Observer FOV (deg)", oa.field_of_view_deg, ob.field_of_view_deg);
		} else if (base.observers.size() != target.observers.size()) {
			add_entry(report, ScenarioDiffCategory::Observers, ScenarioDiffKind::Modified, "Observer Count", std::to_string(base.observers.size()), std::to_string(target.observers.size()));
		}

		{
			std::vector<bool> target_matched(target.bodies.size(), false);
			for (size_t i = 0; i < base.bodies.size(); ++i) {
				const auto& ba = base.bodies[i];
				int match_idx = -1;
				for (size_t j = 0; j < target.bodies.size(); ++j) {
					if (!target_matched[j] && target.bodies[j].body_id == ba.body_id && target.bodies[j].name == ba.name) {
						match_idx = static_cast<int>(j);
						break;
					}
				}
				if (match_idx < 0) {
					for (size_t j = 0; j < target.bodies.size(); ++j) {
						if (!target_matched[j] && target.bodies[j].body_id == ba.body_id) {
							match_idx = static_cast<int>(j);
							break;
						}
					}
				}
				if (match_idx < 0) {
					for (size_t j = 0; j < target.bodies.size(); ++j) {
						if (!target_matched[j] && !ba.name.empty() && target.bodies[j].name == ba.name) {
							match_idx = static_cast<int>(j);
							break;
						}
					}
				}
				if (match_idx < 0) {
					add_entry(report, ScenarioDiffCategory::Bodies, ScenarioDiffKind::Removed,
						std::string(ba.is_spacetime_source ? "Source '" : "Body '") + ba.name + "' (#" + std::to_string(ba.body_id) + ")",
						summarize_body(ba), "(removed)");
					continue;
				}
				target_matched[static_cast<size_t>(match_idx)] = true;
				const auto& bb = target.bodies[static_cast<size_t>(match_idx)];
				const std::string pfx = (bb.is_spacetime_source ? "Source '" : "Body '") + bb.name + "' (#" + std::to_string(bb.body_id) + ") -> ";
				diff_str(report, ScenarioDiffCategory::Bodies, (pfx + "Name").c_str(), ba.name, bb.name);
				diff_bool(report, ScenarioDiffCategory::Bodies, (pfx + "Enabled").c_str(), ba.enabled, bb.enabled);
				diff_bool(report, ScenarioDiffCategory::Bodies, (pfx + "Spacetime Source").c_str(), ba.is_spacetime_source, bb.is_spacetime_source);
				diff_real(report, ScenarioDiffCategory::Bodies, (pfx + "Mass").c_str(), ba.mass, bb.mass);
				diff_real(report, ScenarioDiffCategory::Bodies, (pfx + "Radius").c_str(), ba.radius, bb.radius);
				diff_real(report, ScenarioDiffCategory::Bodies, (pfx + "Spin").c_str(), ba.spin, bb.spin);
				diff_real(report, ScenarioDiffCategory::Bodies, (pfx + "Charge").c_str(), ba.charge, bb.charge);
				if (!vec_nearly_equal(ba.initial_position, bb.initial_position)) {
					add_entry(report, ScenarioDiffCategory::Bodies, ScenarioDiffKind::Modified, pfx + "Position", fmt_vec4(ba.initial_position), fmt_vec4(bb.initial_position));
				}
				if (!vec_nearly_equal(ba.initial_velocity, bb.initial_velocity)) {
					add_entry(report, ScenarioDiffCategory::Bodies, ScenarioDiffKind::Modified, pfx + "Velocity", fmt_vec4(ba.initial_velocity), fmt_vec4(bb.initial_velocity));
				}
				diff_real(report, ScenarioDiffCategory::Bodies, (pfx + "Temperature (K)").c_str(), ba.temperature, bb.temperature);
				diff_u32(report, ScenarioDiffCategory::Bodies, (pfx + "3D Preset").c_str(), ba.preset_3d, bb.preset_3d);
				diff_u32(report, ScenarioDiffCategory::Bodies, (pfx + "Surface Texture").c_str(), ba.surface_texture_mode, bb.surface_texture_mode);
				const bool da = ba.disk_enabled || (ba.has_disk_detail && ba.disk_detail.enabled);
				const bool db = bb.disk_enabled || (bb.has_disk_detail && bb.disk_detail.enabled);
				diff_bool(report, ScenarioDiffCategory::Bodies, (pfx + "Accretion Disk").c_str(), da, db);
				if (ba.surface_layers.size() != bb.surface_layers.size()) {
					add_entry(report, ScenarioDiffCategory::Bodies, ScenarioDiffKind::Modified, pfx + "Surface Layers",
						std::to_string(ba.surface_layers.size()), std::to_string(bb.surface_layers.size()));
				}
			}
			for (size_t j = 0; j < target.bodies.size(); ++j) {
				if (!target_matched[j]) {
					const auto& bb = target.bodies[j];
					add_entry(report, ScenarioDiffCategory::Bodies, ScenarioDiffKind::Added,
						std::string(bb.is_spacetime_source ? "Source '" : "Body '") + bb.name + "' (#" + std::to_string(bb.body_id) + ")",
						"(none)", summarize_body(bb));
				}
			}
		}

		if (base.patterns.size() != target.patterns.size()) {
			add_entry(report, ScenarioDiffCategory::Patterns, ScenarioDiffKind::Modified, "Procedural Pattern Count",
				std::to_string(base.patterns.size()), std::to_string(target.patterns.size()));
		}

		return report;
	}
};

class ScenarioMetadataSuggester {
public:
	struct SuggestedMetadata {
		std::string name{};
		std::string description{};
	};

	[[nodiscard]] static SuggestedMetadata suggest(const ScenarioDefinition& s) {
		SuggestedMetadata out;
		const std::string& m = s.metric_type;

		const bool is_minkowski = (m.find("Minkowski") != std::string::npos);
		const bool is_kerr_newman = (m.find("Newman") != std::string::npos);
		const bool is_kerr = !is_kerr_newman && (m.find("Kerr") != std::string::npos);
		const bool is_rn = (m.find("Reissner") != std::string::npos);
		const bool is_desitter = (m.find("de Sitter") != std::string::npos || m.find("DeSitter") != std::string::npos);
		const bool is_wormhole = (m.find("Morris") != std::string::npos || m.find("Wormhole") != std::string::npos);
		const bool is_warp = (m.find("Alcubierre") != std::string::npos || m.find("Warp") != std::string::npos);
		const bool is_flrw = (m.find("FLRW") != std::string::npos);
		const bool is_ltb = (m.find("Lemaitre") != std::string::npos);
		const bool is_quint = (m.find("Quintessence") != std::string::npos);
		const bool is_chap = (m.find("Chaplygin") != std::string::npos);
		const bool is_vaidya = (m.find("Vaidya") != std::string::npos || m.find("Evaporating") != std::string::npos);
		const bool is_ef = (m.find("Eddington") != std::string::npos);
		const bool is_pg = (m.find("Painleve") != std::string::npos);
		const bool is_teves = (m.find("TeVeS") != std::string::npos);
		const bool is_quantum = (m.find("Null-Cone") != std::string::npos || m.find("Quantum") != std::string::npos);
		const bool is_schwarzschild = !is_desitter && (m.find("Schwarzschild") != std::string::npos);

		const bool has_central_bh = !is_minkowski && !is_flrw && !is_wormhole && !is_warp && !is_ltb && !is_quint && !is_chap && (s.central_mass > 0.0);

		size_t source_count = 0;
		size_t body_count = 0;
		bool any_source_disk = false;
		for (const auto& b : s.bodies) {
			if (!b.enabled) continue;
			if (b.is_spacetime_source) {
				++source_count;
				if (b.disk_enabled || (b.has_disk_detail && b.disk_detail.enabled)) any_source_disk = true;
			} else {
				++body_count;
			}
		}

		const bool has_primary_disk = has_central_bh && s.has_primary_disk && s.primary_disk.enabled;
		const bool has_hydro_torus = has_primary_disk && (s.primary_disk.hydro_model == 2U);
		const bool has_novikov_disk = has_primary_disk && (s.primary_disk.hydro_model == 1U);
		const bool has_jet = has_central_bh && s.has_primary_jet && s.primary_jet.enabled;
		const bool has_dm = s.has_dark_matter && s.dark_matter.enabled && !s.dark_matter.halos.empty();
		const bool has_evap = has_central_bh && s.has_cosmology && s.cosmology.evap_enabled;

		std::string metric_label;
		if (is_minkowski) metric_label = "Flat-Spacetime";
		else if (is_kerr_newman) metric_label = "Kerr-Newman";
		else if (is_kerr) {
			if (has_central_bh && std::abs(s.central_spin) >= 0.9 * s.central_mass) metric_label = "Near-Extremal Kerr";
			else if (has_central_bh && std::abs(s.central_spin) < 1e-6 * std::max(s.central_mass, 1.0)) metric_label = "Static Kerr";
			else metric_label = "Kerr";
		} else if (is_rn) metric_label = "Reissner-Nordstrom";
		else if (is_desitter) metric_label = "Schwarzschild-de Sitter";
		else if (is_wormhole) metric_label = "Morris-Thorne Wormhole";
		else if (is_warp) metric_label = "Alcubierre Warp";
		else if (is_flrw) metric_label = "FLRW Cosmological";
		else if (is_ltb) metric_label = "Lemaitre-Tolman-Bondi Void";
		else if (is_quint) metric_label = "Quintessence Cosmological";
		else if (is_chap) metric_label = "Chaplygin Gas Cosmological";
		else if (is_vaidya) metric_label = "Evaporating Vaidya";
		else if (is_ef) metric_label = "Eddington-Finkelstein";
		else if (is_pg) metric_label = "Painleve-Gullstrand";
		else if (is_teves) metric_label = "TeVeS";
		else if (is_quantum) metric_label = "Null-Cone Quantum";
		else if (is_schwarzschild) metric_label = "Schwarzschild";
		else metric_label = m;

		if (is_wormhole || is_warp || is_flrw || is_ltb || is_quint || is_chap) {
			out.name = metric_label + " Spacetime";
			if (body_count > 0 || source_count > 0) {
				out.name += " with Orbiting Bodies";
			}
		} else if (is_minkowski) {
			if (source_count == 2) out.name = "Binary Black Hole in Flat Background";
			else if (source_count > 2) out.name = "Multi-Black-Hole System in Flat Background";
			else if (source_count == 1 && body_count > 0) out.name = "Independent Black Hole and Orbital System";
			else if (source_count == 1) out.name = "Isolated Independent Black Hole";
			else if (body_count > 0) out.name = "Flat-Spacetime N-Body System";
			else if (has_dm) out.name = "Flat-Spacetime Dark Matter Halo Field";
			else out.name = "Empty Minkowski Spacetime";
		} else if (!has_central_bh) {
			out.name = metric_label + " Subsidiary System";
		} else {
			if (source_count == 1) {
				out.name = "Binary " + metric_label + " Black Hole System";
			} else if (source_count > 1) {
				out.name = "Multi-Source " + metric_label + " System";
			} else if (has_jet && has_primary_disk) {
				out.name = metric_label + " Black Hole with Disk and Jet";
			} else if (has_jet) {
				out.name = metric_label + " Black Hole with Relativistic Jet";
			} else if (has_hydro_torus) {
				out.name = metric_label + " Black Hole with Hydrodynamic Torus";
			} else if (has_primary_disk && body_count > 0) {
				out.name = metric_label + " Accretion System with Orbiting Bodies";
			} else if (has_primary_disk) {
				out.name = metric_label + " Black Hole with Accretion Disk";
			} else if (body_count > 0) {
				out.name = metric_label + " Black Hole Orbital System";
			} else {
				out.name = "Isolated " + metric_label + " Black Hole";
			}
		}

		if (has_dm && out.name.find("Dark Matter") == std::string::npos) {
			out.name += " and Dark Matter Halo";
		} else if (has_evap && !is_vaidya) {
			out.name += " (Evaporating)";
		}

		std::string desc;
		if (is_minkowski) {
			desc = "Asymptotically flat Minkowski spacetime";
		} else if (is_wormhole) {
			desc = "Traversable Morris-Thorne wormhole geometry connecting two asymptotically flat regions";
		} else if (is_warp) {
			desc = "Alcubierre warp bubble spacetime exhibiting localized expansion and contraction";
		} else if (is_flrw) {
			desc = "Homogeneous and isotropic FLRW cosmological background";
		} else if (is_ltb) {
			desc = "Inhomogeneous Lemaitre-Tolman-Bondi spherical void cosmology";
		} else if (is_quint) {
			desc = "Spatially flat cosmology driven by a dynamic quintessence scalar field";
		} else if (is_chap) {
			desc = "Spatially flat cosmology governed by a generalized Chaplygin gas equation of state";
		} else {
			desc = metric_label + " spacetime";
			if (has_central_bh) {
				desc += " centered on a primary gravitational source";
			} else {
				desc += " without a central black hole";
			}
		}

		std::vector<std::string> features;
		if (has_hydro_torus) {
			features.push_back("a Fishbone-Moncrief hydrodynamic accretion torus");
		} else if (has_novikov_disk) {
			features.push_back("a relativistic Novikov-Thorne accretion disk");
		} else if (has_primary_disk) {
			features.push_back("a radiative thin accretion disk");
		}
		if (has_jet) {
			features.push_back("a Blandford-Znajek magnetosphere jet");
		}
		if (source_count == 1) {
			features.push_back(any_source_disk ? "an orbiting companion black hole with an accretion disk" : "an orbiting companion black hole");
		} else if (source_count > 1) {
			features.push_back("multiple independent Kerr black holes");
		}
		if (body_count == 1) {
			features.push_back("a single orbiting celestial body");
		} else if (body_count > 1 && body_count <= 8) {
			features.push_back("a few-body orbital configuration");
		} else if (body_count > 8) {
			features.push_back("an N-body orbital population");
		}
		if (has_dm) {
			features.push_back(s.dark_matter.halos.size() > 1 ? "a multi-component dark matter halo field" : "an analytical dark matter halo");
		}

		if (!features.empty()) {
			desc += " featuring ";
			for (size_t i = 0; i < features.size(); ++i) {
				if (i > 0) {
					desc += (i + 1 == features.size()) ? " and " : ", ";
				}
				desc += features[i];
			}
		}
		desc += ".";

		std::vector<std::string> physics_notes;
		if (has_evap) physics_notes.push_back("semiclassical Hawking evaporation");
		if (s.interactions.electricity_enabled || s.interactions.magnetism_enabled) physics_notes.push_back("electromagnetic coupling");
		if (s.interactions.collisions_enabled) physics_notes.push_back("mechanical collisions");
		if (s.interactions.thermodynamics_enabled) physics_notes.push_back("radiative thermodynamics");
		if (s.interactions.fragmentation_enabled) physics_notes.push_back("structural fragmentation");
		if (s.interactions.annihilation_enabled) physics_notes.push_back("rest-mass annihilation");

		if (!physics_notes.empty()) {
			desc += " Active physical processes include ";
			for (size_t i = 0; i < physics_notes.size(); ++i) {
				if (i > 0) {
					desc += (i + 1 == physics_notes.size()) ? " and " : ", ";
				}
				desc += physics_notes[i];
			}
			desc += ".";
		}

		out.description = std::move(desc);
		return out;
	}
};

}
