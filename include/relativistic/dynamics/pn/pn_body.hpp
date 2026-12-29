#pragma once

#include <cstdint>
#include <cstddef>
#include <array>
#include <cmath>
#include <algorithm>
#include <string_view>
#include <numbers>
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/accretion_disk/accretion_disk_settings.hpp"
#include "relativistic/optics/textures/earth_texture_catalog.hpp"

namespace Relativistic::Dynamics {

enum class Body3DGeometryModel : uint32_t {
	OblateSpheroid    = 0,
	RigidSphere       = 1,
	Sphere            = 1,
	ProlateSpheroid   = 2,
	TriaxialEllipsoid = 3,
	Toroid            = 4,
	Mesh              = 5,
	ProceduralComplex = 6
};

enum class Body3DSurfaceTextureMode : uint32_t {
	ProceduralNoise     = 0,
	SolidColor          = 1,
	ColorPalette        = 2,
	BandedGasGiant      = 3,
	CrateredTerrestrial = 4,
	StellarGranulation  = 5,
	AccretionFlow       = 6,
	MarbledStone        = 7,
	RingedGasGiant      = 8,
	IcyCracked          = 9,
	VolcanicMagma       = 10,
	CityLightsNightSide = 11,
	NebulousGas         = 12,
	EarthBlueMarble     = 13,
	SunPhotosphere      = 14,
	MercuryCratered     = 15,
	VenusAtmosphere     = 16,
	VenusSurfaceRadar   = 17,
	MarsDesertBasalt    = 18,
	JupiterStormBands   = 19,
	SaturnCloudBelts    = 20,
	UranusMethaneHaze   = 21,
	NeptuneVortexBands  = 22,
	CeresDwarfPlanet    = 23,
	ErisTransNeptunian  = 24,
	HaumeaCrystalline   = 25,
	MakemakeTholinFrost = 26
};

enum class Body3DAtmosphereMode : uint32_t {
	RayleighLimbShell    = 0,
	VolumetricScattering = 1,
	Off                  = 2,
	None                 = 2, // alias
	ThickHaze            = 3,
	VolumetricMie        = 4,
	GlowingCorona        = 5
};

enum class Body3DPreset : uint32_t {
	Star              = 0,
	Terrestrial       = 1,
	TerrestrialPlanet = 1, // alias
	GasGiant          = 2,
	IceGiant          = 3,
	Metallic          = 4,
	Moon              = 4, // alias
	Asteroid          = 5,
	NeutronStar       = 6,
	Pulsar            = 7,
	BlackHole         = 8,
	Custom            = 9
};

static_assert(static_cast<uint32_t>(Body3DSurfaceTextureMode::EarthBlueMarble) == Optics::kPhotographicSurfaceTextureModeBase);

struct alignas(64) PostNewtonianBody {
	uint32_t id{0};
	double mass{1.0};
	double radius{1.0};
	std::array<double, 3> position{0.0, 0.0, 0.0};
	std::array<double, 3> velocity{0.0, 0.0, 0.0};
	std::array<double, 3> acceleration{0.0, 0.0, 0.0};
	std::array<double, 3> spin{0.0, 0.0, 0.0};
	bool enabled{true};
	bool is_spacetime_source{false};
	std::array<float, 4> color{0.62f, 0.75f, 1.0f, 1.0f};
	std::array<float, 4> color_secondary{0.18f, 0.30f, 0.75f, 1.0f};
	double charge{0.0};
	double magnetic_moment{0.0};
	double rotation_speed{0.0};
	double friction_coefficient{0.0};
	double restitution{0.5};
	double integrity{1.0};
	double lifetime{0.0};
	double elasticity{0.0};
	double youngs_modulus_cold{0.0};
	double youngs_modulus_hot{0.0};
	double temperature{0.0};
	double heat_capacity{0.0};
	double absorption_factor{0.0};
	double critical_temperature{0.0};
	double transmission_factor{0.0};
	double cold_resistance{0.0};
	double hot_resistance{0.0};
	std::array<char, 32> composition{};
	double quadrupole_moment{0.0};
	double j2{0.0};
	double j3{0.0};
	double j4{0.0};
	double reference_radius{0.0};
	std::array<char, 32> name{};

	Body3DGeometryModel      geometry_model{Body3DGeometryModel::OblateSpheroid};
	Body3DSurfaceTextureMode surface_texture_mode{Body3DSurfaceTextureMode::ProceduralNoise};
	Body3DAtmosphereMode     atmosphere_mode{Body3DAtmosphereMode::Off};
	Body3DPreset             preset_3d{Body3DPreset::Star};
	float surface_noise_scale{4.0f};
	float surface_roughness{0.5f};
	float atmosphere_thickness{0.15f};
	std::array<float, 4> atmosphere_color{0.58f, 0.74f, 0.95f, 0.28f};
	float emission_intensity{0.0f};
	float specular_roughness{0.3f};
	float rotation_speed_3d{0.1f};
	std::array<double, 3> rotation_axis_3d{0.0, 0.0, 1.0};
	std::array<double, 4> orientation{1.0, 0.0, 0.0, 0.0};
	std::array<float, 4> color_tertiary{0.9f, 0.85f, 0.6f, 1.0f};
	float texture_detail_scale{1.0f};
	float polar_cap_strength{0.0f};
	bool ring_system_enabled{false};
	float night_side_light_intensity{0.0f};
	Optics::EarthMapVariant earth_map_variant{Optics::EarthMapVariant::Day};
	uint32_t earth_map_quality{0};
	float earth_terminator_softness{0.45f};
	Render::AccretionDiskSettings accretion_disk{};

	void set_name(std::string_view new_name) noexcept {
		const size_t len = std::min(new_name.size(), name.size() - 1);
		for (size_t i = 0; i < len; ++i) { name[i] = new_name[i]; }
		name[len] = '\0';
	}

	[[nodiscard]] bool has_name() const noexcept { return name[0] != '\0'; }

	[[nodiscard]] std::string_view name_view() const noexcept {
		return std::string_view(name.data());
	}

	constexpr PostNewtonianBody() noexcept = default;

	constexpr PostNewtonianBody(
		uint32_t body_id,
		double m,
		double r,
		const std::array<double, 3>& pos,
		const std::array<double, 3>& vel,
		const std::array<double, 3>& s = {0.0, 0.0, 0.0},
		double q = 0.0,
		double j2_val = 0.0,
		double j3_val = 0.0,
		double j4_val = 0.0,
		double r_ref = 0.0
	) noexcept
		: id(body_id),
		  mass(m),
		  radius(r),
		  position(pos),
		  velocity(vel),
		  acceleration{0.0, 0.0, 0.0},
		  spin(s),
		  quadrupole_moment(q),
		  j2(j2_val),
		  j3(j3_val),
		  j4(j4_val),
		  reference_radius((r_ref > 0.0) ? r_ref : r) {}

	[[nodiscard]] double speed_squared() const noexcept {
		return velocity[0]*velocity[0] + velocity[1]*velocity[1] + velocity[2]*velocity[2];
	}
	[[nodiscard]] double speed() const noexcept { return std::sqrt(speed_squared()); }

	[[nodiscard]] double spin_magnitude_squared() const noexcept {
		return spin[0]*spin[0] + spin[1]*spin[1] + spin[2]*spin[2];
	}
	[[nodiscard]] double spin_magnitude() const noexcept { return std::sqrt(spin_magnitude_squared()); }

	[[nodiscard]] double kinetic_energy() const noexcept { return 0.5 * mass * speed_squared(); }

	[[nodiscard]] double kerr_spin_parameter() const noexcept {
		return (mass > 1e-12) ? std::clamp(spin_magnitude() / mass, 0.0, 0.999) : 0.0;
	}

	[[nodiscard]] double kerr_outer_horizon_radius() const noexcept {
		const double rg = mass;
		const double a = rg * kerr_spin_parameter();
		return rg + std::sqrt(std::max(rg * rg - a * a, 0.0));
	}

	[[nodiscard]] double effective_radius() const noexcept {
		return is_spacetime_source ? std::max(kerr_outer_horizon_radius(), 1e-6) : radius;
	}

	[[nodiscard]] std::array<double, 3> spin_axis_unit() const noexcept {
		const double spin_norm = spin_magnitude();
		if (spin_norm > 1e-12) {
			return {spin[0] / spin_norm, spin[1] / spin_norm, spin[2] / spin_norm};
		}
		const double axis_norm = std::sqrt(rotation_axis_3d[0] * rotation_axis_3d[0] + rotation_axis_3d[1] * rotation_axis_3d[1] + rotation_axis_3d[2] * rotation_axis_3d[2]);
		if (axis_norm > 1e-12) {
			return {rotation_axis_3d[0] / axis_norm, rotation_axis_3d[1] / axis_norm, rotation_axis_3d[2] / axis_norm};
		}
		return {0.0, 0.0, 1.0};
	}

	void set_spin_state(double dimensionless_spin, const std::array<double, 3>& axis) noexcept {
		const double axis_norm = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
		const std::array<double, 3> unit = (axis_norm > 1e-12)
			? std::array<double, 3>{axis[0] / axis_norm, axis[1] / axis_norm, axis[2] / axis_norm}
			: std::array<double, 3>{0.0, 0.0, 1.0};
		rotation_axis_3d = unit;
		const double magnitude = std::clamp(dimensionless_spin, 0.0, 0.999) * std::max(mass, 0.0);
		spin = {unit[0] * magnitude, unit[1] * magnitude, unit[2] * magnitude};
	}

	void enforce_spacetime_source_invariants() noexcept {
		if (!is_spacetime_source) return;
		preset_3d = Body3DPreset::BlackHole;
		quadrupole_moment = 0.0;
		j2 = 0.0;
		j3 = 0.0;
		j4 = 0.0;
		magnetic_moment = 0.0;
		const double charge_limit = std::max(mass, 0.0);
		charge = std::clamp(charge, -charge_limit, charge_limit);
		radius = std::max(kerr_outer_horizon_radius(), 1e-6);
		reference_radius = radius;
	}

	void set_composition(std::string_view value) noexcept {
		const size_t len = std::min(value.size(), composition.size() - 1);
		for (size_t i = 0; i < len; ++i) composition[i] = value[i];
		composition[len] = '\0';
	}

	[[nodiscard]] std::array<double, 4> normalized_orientation() const noexcept {
		const double norm = std::sqrt(orientation[0] * orientation[0] + orientation[1] * orientation[1] + orientation[2] * orientation[2] + orientation[3] * orientation[3]);
		if (!(norm > 1e-12)) {
			return {1.0, 0.0, 0.0, 0.0};
		}
		return {orientation[0] / norm, orientation[1] / norm, orientation[2] / norm, orientation[3] / norm};
	}

	void set_orientation_euler_degrees(double roll_deg, double pitch_deg, double yaw_deg) noexcept {
		constexpr double half_angle_scale = std::numbers::pi_v<double> / 360.0;
		const double cr = std::cos(roll_deg * half_angle_scale);
		const double sr = std::sin(roll_deg * half_angle_scale);
		const double cp = std::cos(pitch_deg * half_angle_scale);
		const double sp = std::sin(pitch_deg * half_angle_scale);
		const double cy = std::cos(yaw_deg * half_angle_scale);
		const double sy = std::sin(yaw_deg * half_angle_scale);
		orientation = {
			cr * cp * cy + sr * sp * sy,
			sr * cp * cy - cr * sp * sy,
			cr * sp * cy + sr * cp * sy,
			cr * cp * sy - sr * sp * cy
		};
	}

	[[nodiscard]] std::array<double, 3> orientation_euler_degrees() const noexcept {
		const auto q = normalized_orientation();
		constexpr double radians_to_degrees = 180.0 / std::numbers::pi_v<double>;
		const double roll = std::atan2(2.0 * (q[0] * q[1] + q[2] * q[3]), 1.0 - 2.0 * (q[1] * q[1] + q[2] * q[2]));
		const double pitch = std::asin(std::clamp(2.0 * (q[0] * q[2] - q[3] * q[1]), -1.0, 1.0));
		const double yaw = std::atan2(2.0 * (q[0] * q[3] + q[1] * q[2]), 1.0 - 2.0 * (q[2] * q[2] + q[3] * q[3]));
		return {roll * radians_to_degrees, pitch * radians_to_degrees, yaw * radians_to_degrees};
	}

	[[nodiscard]] std::array<double, 3> body_spin_axis_unit() const noexcept {
		const double norm = std::sqrt(rotation_axis_3d[0] * rotation_axis_3d[0] + rotation_axis_3d[1] * rotation_axis_3d[1] + rotation_axis_3d[2] * rotation_axis_3d[2]);
		if (norm <= 1e-12) {
			return {0.0, 0.0, 1.0};
		}
		return {rotation_axis_3d[0] / norm, rotation_axis_3d[1] / norm, rotation_axis_3d[2] / norm};
	}

	[[nodiscard]] std::array<double, 3> angular_velocity() const noexcept {
		const auto axis = body_spin_axis_unit();
		const double rate = static_cast<double>(rotation_speed_3d);
		return {axis[0] * rate, axis[1] * rate, axis[2] * rate};
	}

	void set_angular_velocity(const std::array<double, 3>& omega) noexcept {
		const double magnitude = std::sqrt(omega[0] * omega[0] + omega[1] * omega[1] + omega[2] * omega[2]);
		rotation_speed_3d = static_cast<float>(magnitude);
		if (magnitude > 1e-12) {
			rotation_axis_3d = {omega[0] / magnitude, omega[1] / magnitude, omega[2] / magnitude};
		}
	}

	void advance_orientation(double dt) noexcept {
		const double rate = static_cast<double>(rotation_speed_3d);
		if (dt == 0.0 || std::abs(rate) <= 1e-18) {
			return;
		}
		const auto axis = body_spin_axis_unit();
		const double half_angle = 0.5 * rate * dt;
		const double s = std::sin(half_angle);
		const double dw = std::cos(half_angle);
		const double dx = axis[0] * s;
		const double dy = axis[1] * s;
		const double dz = axis[2] * s;
		const auto q = normalized_orientation();
		orientation = {
			q[0] * dw - q[1] * dx - q[2] * dy - q[3] * dz,
			q[0] * dx + q[1] * dw + q[2] * dz - q[3] * dy,
			q[0] * dy - q[1] * dz + q[2] * dw + q[3] * dx,
			q[0] * dz + q[1] * dy - q[2] * dx + q[3] * dw
		};
		orientation = normalized_orientation();
	}

	[[nodiscard]] Render::GpuBodyData to_gpu_body_data() const noexcept {
		Render::GpuBodyData gpu{};
		gpu.position = {position[0], position[1], position[2], 0.0};
		gpu.velocity = {velocity[0], velocity[1], velocity[2], 0.0};
		gpu.color_primary = {static_cast<double>(color[0]), static_cast<double>(color[1]), static_cast<double>(color[2]), static_cast<double>(color[3])};
		gpu.color_secondary = {static_cast<double>(color_secondary[0]), static_cast<double>(color_secondary[1]), static_cast<double>(color_secondary[2]), static_cast<double>(color_secondary[3])};
		gpu.atmosphere_color = {static_cast<double>(atmosphere_color[0]), static_cast<double>(atmosphere_color[1]), static_cast<double>(atmosphere_color[2]), static_cast<double>(atmosphere_color[3])};
		gpu.radius = effective_radius();
		gpu.mass = mass;
		gpu.charge = charge;
		gpu.temperature = temperature;
		gpu.noise_scale = static_cast<double>(surface_noise_scale);
		gpu.noise_roughness = static_cast<double>(surface_roughness);
		gpu.atmosphere_thickness = static_cast<double>(atmosphere_thickness);
		gpu.specular_roughness = static_cast<double>(specular_roughness);
		gpu.emission_intensity = static_cast<double>(emission_intensity);
		gpu.rotation_speed = static_cast<double>(rotation_speed_3d);
		gpu.oblateness_ratio = (std::abs(j2) > 1e-9) ? (1.0 - j2) : 1.0;
		gpu.spin_parameter = is_spacetime_source ? kerr_spin_parameter() : 0.0;
		const std::array<double, 3> source_axis = spin_axis_unit();
		gpu.spin_axis = {source_axis[0], source_axis[1], source_axis[2], 0.0};
		gpu.orientation = normalized_orientation();
		gpu.color_tertiary = {static_cast<double>(color_tertiary[0]), static_cast<double>(color_tertiary[1]), static_cast<double>(color_tertiary[2]), static_cast<double>(color_tertiary[3])};
		gpu.texture_detail_scale = static_cast<double>(texture_detail_scale);
		gpu.polar_cap_strength = static_cast<double>(polar_cap_strength);
		gpu.ring_system_enabled = ring_system_enabled ? 1.0 : 0.0;
		gpu.night_side_light_intensity = static_cast<double>(night_side_light_intensity);
		gpu.body_id = id;
		gpu.geometry_model = static_cast<uint32_t>(geometry_model);
		gpu.surface_texture_mode = static_cast<uint32_t>(surface_texture_mode);
		gpu.atmosphere_mode = static_cast<uint32_t>(atmosphere_mode);
		gpu.preset_3d = static_cast<uint32_t>(preset_3d);
		gpu.earth_map_variant = static_cast<uint32_t>(earth_map_variant);
		gpu.earth_map_quality = static_cast<uint32_t>(earth_map_quality);
		gpu.earth_terminator_softness = std::clamp(earth_terminator_softness, 0.0f, 1.0f);
		if (is_spacetime_source) {
			gpu.preset_3d = static_cast<uint32_t>(Body3DPreset::BlackHole);
			gpu.disk = accretion_disk.to_gpu_profile();
			gpu.color_primary = {0.0, 0.0, 0.0, 1.0};
			gpu.color_secondary = {0.01, 0.01, 0.015, 1.0};
			gpu.color_tertiary = {0.02, 0.02, 0.025, 1.0};
			gpu.emission_intensity = 0.0;
			gpu.atmosphere_thickness = 0.0;
			gpu.night_side_light_intensity = 0.0;
			gpu.ring_system_enabled = 0.0;
		}
		return gpu;
	}
};

}

namespace Relativistic {
using Dynamics::Body3DGeometryModel;
using Dynamics::Body3DSurfaceTextureMode;
using Dynamics::Body3DAtmosphereMode;
using Dynamics::Body3DPreset;
}
