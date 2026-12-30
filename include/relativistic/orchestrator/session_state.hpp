#pragma once

#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/render/bodies/body_lighting.hpp"
#include "relativistic/render/gpu_types.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>

namespace Relativistic::Orchestrator {

class SessionStateStore {
public:
	using Entries = std::unordered_map<std::string, std::string>;
	using OrchestratorType = SimulationOrchestrator<1024>;

	static void capture(const OrchestratorType& orchestrator, Entries& out) {
		const PhysicalParameters& p = orchestrator.parameters();
		for (const RealField& field : kRealFields) {
			out[field.key] = format_real(p.*(field.member));
		}
		for (const RealField& field : kPerfRealFields) {
			out[field.key] = format_real(p.*(field.member));
		}
		for (const UnsignedField& field : kUnsignedFields) {
			out[field.key] = std::to_string(p.*(field.member));
		}
		for (const UnsignedField& field : kPerfUnsignedFields) {
			out[field.key] = std::to_string(p.*(field.member));
		}
		for (const BoolField& field : kBoolFields) {
			out[field.key] = (p.*(field.member)) ? "1" : "0";
		}
		out["schematic_mode_enabled"] = orchestrator.user_schematic_mode() ? "1" : "0";
		for (const BoolField& field : kPerfBoolFields) {
			out[field.key] = (p.*(field.member)) ? "1" : "0";
		}
		out["overlay_flags"] = std::to_string(p.visual_overlays_flags & kPersistedOverlayFlags);
		const Render::HydroDiskSettings& hydro = p.hydro_disk;
		out["hydro_disk_model"] = std::to_string(static_cast<uint32_t>(hydro.model));
		out["hydro_disk_accretion_rate_scale"] = format_real(static_cast<double>(hydro.accretion_rate_scale));
		out["hydro_disk_torus_inner_radius"] = format_real(static_cast<double>(hydro.torus_inner_radius));
		out["hydro_disk_torus_center_radius"] = format_real(static_cast<double>(hydro.torus_center_radius));
		out["hydro_disk_adiabatic_index"] = format_real(static_cast<double>(hydro.adiabatic_index));
		out["hydro_disk_optical_depth_scale"] = format_real(static_cast<double>(hydro.optical_depth_scale));
		out["hydro_disk_sampling_density"] = format_real(static_cast<double>(hydro.sampling_density));
		p.jet.store(out);
		p.dark_matter.store(out);
		p.cosmology.store(out);
		const Render::AccretionDiskSettings& pd = p.primary_disk;
		out["pd_enabled"] = pd.enabled ? "1" : "0";
		out["pd_inner"] = format_real(static_cast<double>(pd.inner_radius_scale));
		out["pd_outer"] = format_real(static_cast<double>(pd.outer_radius_mass_units));
		out["pd_peak_t"] = format_real(static_cast<double>(pd.peak_temperature_k));
		out["pd_floor_t"] = format_real(static_cast<double>(pd.floor_temperature_k));
		out["pd_bright"] = format_real(static_cast<double>(pd.brightness));
		out["pd_opac"] = format_real(static_cast<double>(pd.opacity_scale));
		out["pd_beam"] = format_real(static_cast<double>(pd.extra_beaming_exponent));
		out["pd_sat"] = format_real(static_cast<double>(pd.color_saturation));
		out["pd_edge"] = format_real(static_cast<double>(pd.edge_softness));
		out["pd_texp"] = format_real(static_cast<double>(pd.temperature_exponent));
		out["pd_zt"] = format_real(static_cast<double>(pd.zero_torque_strength));
		out["pd_tstr"] = format_real(static_cast<double>(pd.tint_strength));
		out["pd_tr"] = format_real(static_cast<double>(pd.tint[0]));
		out["pd_tg"] = format_real(static_cast<double>(pd.tint[1]));
		out["pd_tb"] = format_real(static_cast<double>(pd.tint[2]));
		out["pd_rot"] = format_real(static_cast<double>(pd.rotation_speed_scale));
		out["pd_ramp"] = format_real(static_cast<double>(pd.ring_amplitude));
		out["pd_rfreq"] = format_real(static_cast<double>(pd.ring_frequency));
		out["pd_rsharp"] = format_real(static_cast<double>(pd.ring_sharpness));
		out["pd_sarms"] = std::to_string(pd.spiral_arm_count);
		out["pd_samp"] = format_real(static_cast<double>(pd.spiral_amplitude));
		out["pd_spitch"] = format_real(static_cast<double>(pd.spiral_pitch));
		out["pd_tamp"] = format_real(static_cast<double>(pd.turbulence_amplitude));
		out["pd_tscale"] = format_real(static_cast<double>(pd.turbulence_scale));
		out["pd_toct"] = std::to_string(pd.turbulence_octaves);
		out["pd_rstretch"] = format_real(static_cast<double>(pd.radial_stretch));
		out["pd_gamp"] = format_real(static_cast<double>(pd.grain_amplitude));
		out["pd_gscale"] = format_real(static_cast<double>(pd.grain_scale));
		out["pd_seed"] = std::to_string(pd.noise_seed);

		const CameraState& camera = orchestrator.camera();
		out["cam_x"] = format_real(camera.position[0]);
		out["cam_y"] = format_real(camera.position[1]);
		out["cam_z"] = format_real(camera.position[2]);
		out["cam_tx"] = format_real(camera.target[0]);
		out["cam_ty"] = format_real(camera.target[1]);
		out["cam_tz"] = format_real(camera.target[2]);
		out["cam_orbit_dist"] = format_real(camera.orbit_distance);
		out["cam_pitch"] = format_real(camera.pitch);
		out["cam_yaw"] = format_real(camera.yaw);
		out["cam_roll"] = format_real(camera.roll);
		out["cam_fov"] = format_real(camera.fov_deg);
		out["cam_speed"] = format_real(camera.speed);
		const CameraState& home = orchestrator.home_camera();
		out["home_cam_x"] = format_real(home.position[0]);
		out["home_cam_y"] = format_real(home.position[1]);
		out["home_cam_z"] = format_real(home.position[2]);
		out["home_cam_pitch"] = format_real(home.pitch);
		out["home_cam_yaw"] = format_real(home.yaw);
		out["home_cam_roll"] = format_real(home.roll);
		out["home_cam_fov"] = format_real(home.fov_deg);
		const auto sched_snap = orchestrator.scheduler().snapshot();
		out["warp_factor"] = format_real(sched_snap.warp_factor);
		out["sched_paused"] = sched_snap.is_paused ? "1" : "0";
		out["sched_tick_rate"] = format_real(sched_snap.tick_rate_hz);
		out["metric_name"] = orchestrator.active_metric_name();
		out["integrator_name"] = orchestrator.active_integrator_name();
		out["active_scenario_name"] = orchestrator.active_scenario_name();
		out["active_scenario_path"] = orchestrator.active_scenario_path();

		out["cpx_coll_auto"] = orchestrator.complex_collision_config().auto_simplify_enabled ? "1" : "0";
		out["cpx_coll_thr"] = std::to_string(orchestrator.complex_collision_config().auto_simplify_threshold);
		out["cpx_coll_simp"] = std::to_string(static_cast<uint32_t>(orchestrator.complex_collision_config().simplified_mode));
		out["cpx_coll_man"] = std::to_string(static_cast<uint32_t>(orchestrator.complex_collision_config().manual_mode));

		for (auto it = out.begin(); it != out.end();) {
			if (it->first.rfind("ext_phys_", 0) == 0 || it->first.rfind("cpx_body_", 0) == 0) {
				it = out.erase(it);
			} else {
				++it;
			}
		}
		for (const auto& body : orchestrator.nbody_system().bodies()) {
			if (!orchestrator.complex_bodies().has(body.id)) continue;
			const auto cdef = orchestrator.complex_bodies().get(body.id);
			const std::string pfx = "cpx_body_" + std::to_string(body.id) + "_";
			out[pfx + "name"] = body.has_name() ? std::string(body.name_view()) : std::string("Body");
			out[pfx + "en"] = cdef.enabled ? "1" : "0";
			out[pfx + "src"] = std::to_string(static_cast<uint32_t>(cdef.source_type));
			out[pfx + "frm"] = std::to_string(static_cast<uint32_t>(cdef.formula));
			out[pfx + "sx"] = format_real(static_cast<double>(cdef.axis_scales[0]));
			out[pfx + "sy"] = format_real(static_cast<double>(cdef.axis_scales[1]));
			out[pfx + "sz"] = format_real(static_cast<double>(cdef.axis_scales[2]));
			out[pfx + "amp"] = format_real(static_cast<double>(cdef.displacement_amplitude));
			out[pfx + "freq"] = format_real(static_cast<double>(cdef.noise_frequency));
			out[pfx + "oct"] = std::to_string(cdef.noise_octaves);
			out[pfx + "rgh"] = format_real(static_cast<double>(cdef.roughness));
			out[pfx + "cden"] = format_real(static_cast<double>(cdef.crater_density));
			out[pfx + "cdep"] = format_real(static_cast<double>(cdef.crater_depth));
			out[pfx + "shp"] = format_real(static_cast<double>(cdef.sharpness));
			out[pfx + "sec"] = format_real(static_cast<double>(cdef.secondary_param));
			out[pfx + "ter"] = format_real(static_cast<double>(cdef.tertiary_param));
			out[pfx + "seed"] = std::to_string(cdef.seed);
			const auto cmods = orchestrator.complex_modifiers().get(body.id);
			out[pfx + "uext"] = cmods.use_extended_formula ? "1" : "0";
			out[pfx + "efrm"] = std::to_string(static_cast<uint32_t>(cmods.extended_formula));
			out[pfx + "dflg"] = std::to_string(cmods.deform_flags);
			out[pfx + "dtw"] = format_real(static_cast<double>(cmods.twist));
			out[pfx + "dbd"] = format_real(static_cast<double>(cmods.bend));
			out[pfx + "dtp"] = format_real(static_cast<double>(cmods.taper));
			out[pfx + "dsx"] = format_real(static_cast<double>(cmods.shear_xy));
			out[pfx + "dsz"] = format_real(static_cast<double>(cmods.shear_xz));
			out[pfx + "dra"] = format_real(static_cast<double>(cmods.ripple_amp));
			out[pfx + "drf"] = format_real(static_cast<double>(cmods.ripple_freq));
			out[pfx + "dtr"] = format_real(static_cast<double>(cmods.terrace_steps));
			out[pfx + "dhl"] = format_real(static_cast<double>(cmods.hollow_thickness));
			out[pfx + "dfs"] = format_real(static_cast<double>(cmods.fracture_scale));
			out[pfx + "dfd"] = format_real(static_cast<double>(cmods.fracture_depth));
			out[pfx + "dwa"] = format_real(static_cast<double>(cmods.warp_amp));
			out[pfx + "dwf"] = format_real(static_cast<double>(cmods.warp_freq));
			out[pfx + "dqt"] = format_real(static_cast<double>(cmods.quaternary_param));
			out[pfx + "dax"] = format_real(static_cast<double>(cmods.asym_x));
			out[pfx + "day"] = format_real(static_cast<double>(cmods.asym_y));
			out[pfx + "daz"] = format_real(static_cast<double>(cmods.asym_z));
			out[pfx + "dlb"] = format_real(static_cast<double>(cmods.lobe_blend));
			if (cdef.source_type == Dynamics::ComplexShapeSourceType::TriangleMesh && !cdef.mesh.empty()) {
				std::string v_str;
				v_str.reserve(cdef.mesh.vertices.size() * 24);
				for (size_t vi = 0; vi < cdef.mesh.vertices.size(); ++vi) {
					if (vi > 0) v_str.push_back(';');
					const auto& v = cdef.mesh.vertices[vi];
					v_str += format_real(static_cast<double>(v[0])) + "," + format_real(static_cast<double>(v[1])) + "," + format_real(static_cast<double>(v[2]));
				}
				out[pfx + "mv"] = std::move(v_str);
				std::string i_str;
				i_str.reserve(cdef.mesh.indices.size() * 12);
				for (size_t ii = 0; ii < cdef.mesh.indices.size(); ++ii) {
					if (ii > 0) i_str.push_back(';');
					const auto& idx = cdef.mesh.indices[ii];
					i_str += std::to_string(idx[0]) + "," + std::to_string(idx[1]) + "," + std::to_string(idx[2]);
				}
				out[pfx + "mi"] = std::move(i_str);
			}
		}
		for (const auto& body : orchestrator.nbody_system().bodies()) {
			const auto ext = orchestrator.extended_physics().get(body.id);
			const bool has_custom = ext.atmosphere.detail_level != Render::AtmosphereDetailLevel::SimpleRim
				|| ext.internal_structure.enabled
				|| ext.thermal_inertia.enabled
				|| ext.tidal_geothermal.enabled;
			if (!has_custom) continue;
			const std::string pfx = "ext_phys_" + std::to_string(body.id) + "_";
			out[pfx + "name"] = body.has_name() ? std::string(body.name_view()) : std::string("Body");
			out[pfx + "atmo_lvl"] = std::to_string(static_cast<uint32_t>(ext.atmosphere.detail_level));
			out[pfx + "atmo_prof"] = std::to_string(static_cast<uint32_t>(ext.atmosphere.profile_type));
			out[pfx + "atmo_sh"] = format_real(static_cast<double>(ext.atmosphere.scale_height));
			out[pfx + "atmo_rho"] = format_real(static_cast<double>(ext.atmosphere.surface_density));
			out[pfx + "atmo_n0"] = format_real(static_cast<double>(ext.atmosphere.refractive_index_n0));
			out[pfx + "atmo_rr"] = format_real(static_cast<double>(ext.atmosphere.rayleigh_coefficients[0]));
			out[pfx + "atmo_rg"] = format_real(static_cast<double>(ext.atmosphere.rayleigh_coefficients[1]));
			out[pfx + "atmo_rb"] = format_real(static_cast<double>(ext.atmosphere.rayleigh_coefficients[2]));
			out[pfx + "atmo_mie_d"] = format_real(static_cast<double>(ext.atmosphere.mie_density));
			out[pfx + "atmo_mie_g"] = format_real(static_cast<double>(ext.atmosphere.mie_anisotropy));
			out[pfx + "atmo_ar"] = format_real(static_cast<double>(ext.atmosphere.absorption_coefficients[0]));
			out[pfx + "atmo_ag"] = format_real(static_cast<double>(ext.atmosphere.absorption_coefficients[1]));
			out[pfx + "atmo_ab"] = format_real(static_cast<double>(ext.atmosphere.absorption_coefficients[2]));
			out[pfx + "atmo_gamma"] = format_real(static_cast<double>(ext.atmosphere.adiabatic_index));
			out[pfx + "str_en"] = ext.internal_structure.enabled ? "1" : "0";
			for (size_t li = 0; li < ext.internal_structure.layers.size(); ++li) {
				const auto& l = ext.internal_structure.layers[li];
				const std::string lpfx = pfx + "l" + std::to_string(li) + "_";
				out[lpfx + "en"] = l.enabled ? "1" : "0";
				out[lpfx + "r"] = format_real(l.outer_radius_fraction);
				out[lpfx + "rho"] = format_real(l.density_kg_m3);
				out[lpfx + "mu"] = format_real(l.shear_modulus_pa);
				out[lpfx + "visc"] = format_real(l.viscosity_pa_s);
			}
			out[pfx + "ti_en"] = ext.thermal_inertia.enabled ? "1" : "0";
			out[pfx + "ti_val"] = format_real(ext.thermal_inertia.thermal_inertia);
			out[pfx + "ti_cond"] = format_real(ext.thermal_inertia.surface_conductivity);
			out[pfx + "ti_ret"] = format_real(ext.thermal_inertia.heat_retention_factor);
			out[pfx + "tg_en"] = ext.tidal_geothermal.enabled ? "1" : "0";
			out[pfx + "tg_gain"] = format_real(ext.tidal_geothermal.heating_gain);
			out[pfx + "tg_visc"] = format_real(ext.tidal_geothermal.viscosity_dissipation_scale);
			out[pfx + "tg_glow"] = format_real(ext.tidal_geothermal.fissure_luminescence_gain);
			out[pfx + "tg_scale"] = format_real(ext.tidal_geothermal.fissure_scale);
			out[pfx + "tg_flux"] = format_real(ext.tidal_geothermal.manual_internal_heat_flux);
		}
	}

	static void apply(OrchestratorType& orchestrator, const Entries& in) {
		PhysicalParameters& p = orchestrator.parameters();
		for (const RealField& field : kRealFields) {
			if (const auto it = in.find(field.key); it != in.end()) {
				const double value = std::strtod(it->second.c_str(), nullptr);
				if (std::isfinite(value)) {
					p.*(field.member) = std::clamp(value, field.minimum, field.maximum);
				}
			}
		}
		for (const UnsignedField& field : kUnsignedFields) {
			if (const auto it = in.find(field.key); it != in.end()) {
				const auto value = static_cast<uint32_t>(std::min<unsigned long long>(std::strtoull(it->second.c_str(), nullptr, 10), field.maximum));
				p.*(field.member) = std::max(value, field.minimum);
			}
		}
		for (const BoolField& field : kBoolFields) {
			if (const auto it = in.find(field.key); it != in.end()) {
				p.*(field.member) = std::strtoul(it->second.c_str(), nullptr, 10) != 0UL;
			}
		}
		orchestrator.set_user_schematic_mode(p.schematic_mode_enabled);
		if (const auto it = in.find("overlay_flags"); it != in.end()) {
			const auto saved = static_cast<uint32_t>(std::strtoull(it->second.c_str(), nullptr, 10));
			p.visual_overlays_flags = (p.visual_overlays_flags & ~kPersistedOverlayFlags) | (saved & kPersistedOverlayFlags);
		}
		p.spin = std::clamp(p.spin, -0.999 * p.mass, 0.999 * p.mass);

		const auto read_hydro_value = [&in](const char* key, float fallback) noexcept -> float {
			const auto it = in.find(key);
			if (it == in.end()) {
				return fallback;
			}
			const double value = std::strtod(it->second.c_str(), nullptr);
			return std::isfinite(value) ? static_cast<float>(value) : fallback;
		};
		Render::HydroDiskSettings& hydro = p.hydro_disk;
		if (const auto it = in.find("hydro_disk_model"); it != in.end()) {
			hydro.model = static_cast<Render::HydroDiskModel>(std::min<unsigned long long>(std::strtoull(it->second.c_str(), nullptr, 10), static_cast<unsigned long long>(Render::kHydroDiskModelCount - 1)));
		}
		hydro.accretion_rate_scale = read_hydro_value("hydro_disk_accretion_rate_scale", hydro.accretion_rate_scale);
		hydro.torus_inner_radius = read_hydro_value("hydro_disk_torus_inner_radius", hydro.torus_inner_radius);
		hydro.torus_center_radius = read_hydro_value("hydro_disk_torus_center_radius", hydro.torus_center_radius);
		hydro.adiabatic_index = read_hydro_value("hydro_disk_adiabatic_index", hydro.adiabatic_index);
		hydro.optical_depth_scale = read_hydro_value("hydro_disk_optical_depth_scale", hydro.optical_depth_scale);
		hydro.sampling_density = read_hydro_value("hydro_disk_sampling_density", hydro.sampling_density);
		hydro.sanitize();

		if (in.contains("pd_enabled")) {
			Render::AccretionDiskSettings& pd = p.primary_disk;
			if (const auto it = in.find("pd_enabled"); it != in.end()) pd.enabled = std::strtoul(it->second.c_str(), nullptr, 10) != 0UL;
			pd.inner_radius_scale = read_hydro_value("pd_inner", pd.inner_radius_scale);
			pd.outer_radius_mass_units = read_hydro_value("pd_outer", pd.outer_radius_mass_units);
			pd.peak_temperature_k = read_hydro_value("pd_peak_t", pd.peak_temperature_k);
			pd.floor_temperature_k = read_hydro_value("pd_floor_t", pd.floor_temperature_k);
			pd.brightness = read_hydro_value("pd_bright", pd.brightness);
			pd.opacity_scale = read_hydro_value("pd_opac", pd.opacity_scale);
			pd.extra_beaming_exponent = read_hydro_value("pd_beam", pd.extra_beaming_exponent);
			pd.color_saturation = read_hydro_value("pd_sat", pd.color_saturation);
			pd.edge_softness = read_hydro_value("pd_edge", pd.edge_softness);
			pd.temperature_exponent = read_hydro_value("pd_texp", pd.temperature_exponent);
			pd.zero_torque_strength = read_hydro_value("pd_zt", pd.zero_torque_strength);
			pd.tint_strength = read_hydro_value("pd_tstr", pd.tint_strength);
			pd.tint[0] = read_hydro_value("pd_tr", pd.tint[0]);
			pd.tint[1] = read_hydro_value("pd_tg", pd.tint[1]);
			pd.tint[2] = read_hydro_value("pd_tb", pd.tint[2]);
			pd.rotation_speed_scale = read_hydro_value("pd_rot", pd.rotation_speed_scale);
			pd.ring_amplitude = read_hydro_value("pd_ramp", pd.ring_amplitude);
			pd.ring_frequency = read_hydro_value("pd_rfreq", pd.ring_frequency);
			pd.ring_sharpness = read_hydro_value("pd_rsharp", pd.ring_sharpness);
			if (const auto it = in.find("pd_sarms"); it != in.end()) pd.spiral_arm_count = static_cast<int>(std::strtol(it->second.c_str(), nullptr, 10));
			pd.spiral_amplitude = read_hydro_value("pd_samp", pd.spiral_amplitude);
			pd.spiral_pitch = read_hydro_value("pd_spitch", pd.spiral_pitch);
			pd.turbulence_amplitude = read_hydro_value("pd_tamp", pd.turbulence_amplitude);
			pd.turbulence_scale = read_hydro_value("pd_tscale", pd.turbulence_scale);
			if (const auto it = in.find("pd_toct"); it != in.end()) pd.turbulence_octaves = static_cast<int>(std::strtol(it->second.c_str(), nullptr, 10));
			pd.radial_stretch = read_hydro_value("pd_rstretch", pd.radial_stretch);
			pd.grain_amplitude = read_hydro_value("pd_gamp", pd.grain_amplitude);
			pd.grain_scale = read_hydro_value("pd_gscale", pd.grain_scale);
			if (const auto it = in.find("pd_seed"); it != in.end()) pd.noise_seed = static_cast<uint32_t>(std::strtoul(it->second.c_str(), nullptr, 10));
		}

		p.jet.restore(in);
		p.dark_matter.restore(in);
		p.cosmology.restore(in);

		CameraState& camera = orchestrator.camera();
		const auto real = [&in](const char* key, double fallback) noexcept {
			const auto it = in.find(key);
			if (it == in.end()) {
				return fallback;
			}
			const double value = std::strtod(it->second.c_str(), nullptr);
			return std::isfinite(value) ? value : fallback;
		};
		if (in.contains("cam_x") && in.contains("cam_y") && in.contains("cam_z")) {
			camera.position = {real("cam_x", camera.position[0]), real("cam_y", camera.position[1]), real("cam_z", camera.position[2])};
			camera.target = {real("cam_tx", camera.target[0]), real("cam_ty", camera.target[1]), real("cam_tz", camera.target[2])};
			camera.pitch = std::clamp(real("cam_pitch", camera.pitch), -89.0, 89.0);
			camera.yaw = real("cam_yaw", camera.yaw);
			camera.roll = real("cam_roll", camera.roll);
			camera.velocity = {0.0, 0.0, 0.0};
			camera.synchronize_spherical();
			camera.orbit_distance = real("cam_orbit_dist", camera.radius);
		}
		if (in.contains("home_cam_x") && in.contains("home_cam_y") && in.contains("home_cam_z")) {
			CameraState& home = orchestrator.home_camera();
			home.position = {real("home_cam_x", home.position[0]), real("home_cam_y", home.position[1]), real("home_cam_z", home.position[2])};
			home.pitch = std::clamp(real("home_cam_pitch", home.pitch), -89.0, 89.0);
			home.yaw = real("home_cam_yaw", home.yaw);
			home.roll = real("home_cam_roll", home.roll);
			home.fov_deg = std::clamp(real("home_cam_fov", home.fov_deg), 5.0, 175.0);
			home.synchronize_spherical();
			home.orbit_distance = home.radius;
		}
		camera.fov_deg = std::clamp(real("cam_fov", camera.fov_deg), 5.0, 175.0);
		camera.speed = std::max(real("cam_speed", camera.speed), 0.001);
		p.camera_fov_deg = camera.fov_deg;
		p.camera_speed = camera.speed;

		const double warp = real("warp_factor", orchestrator.scheduler().warp_factor());
		orchestrator.scheduler().set_warp_factor(warp);
		if (const auto it = in.find("sched_tick_rate"); it != in.end()) {
			const double rate = std::strtod(it->second.c_str(), nullptr);
			if (std::isfinite(rate) && rate >= 10.0 && rate <= 1000.0) {
				orchestrator.scheduler().set_tick_rate(rate);
			}
		}
		if (const auto it = in.find("sched_paused"); it != in.end()) {
			if (std::strtoul(it->second.c_str(), nullptr, 10) != 0UL) {
				orchestrator.scheduler().pause();
			} else {
				orchestrator.scheduler().resume();
			}
		}
		if (const auto it = in.find("metric_name"); it != in.end() && !it->second.empty()) {
			orchestrator.set_active_metric_name(it->second);
		}
		if (const auto it = in.find("integrator_name"); it != in.end() && !it->second.empty()) {
			orchestrator.set_active_integrator_name(it->second);
		}
		if (const auto it = in.find("active_scenario_name"); it != in.end() && !it->second.empty()) {
			orchestrator.set_active_scenario_name(it->second);
		}
		if (const auto it = in.find("active_scenario_path"); it != in.end()) {
			orchestrator.set_active_scenario_path(it->second);
		}

		for (const auto& body : orchestrator.nbody_system().bodies()) {
			const std::string pfx = "ext_phys_" + std::to_string(body.id) + "_";
			const auto name_it = in.find(pfx + "name");
			if (name_it == in.end()) continue;
			const std::string current_name = body.has_name() ? std::string(body.name_view()) : std::string("Body");
			if (name_it->second != current_name) continue;
			Render::BodyExtendedPhysicsConfig ext = orchestrator.extended_physics().get(body.id);
			if (const auto it = in.find(pfx + "atmo_lvl"); it != in.end()) {
				ext.atmosphere.detail_level = static_cast<Render::AtmosphereDetailLevel>(std::min<unsigned long long>(std::strtoull(it->second.c_str(), nullptr, 10), 3ULL));
			}
			if (const auto it = in.find(pfx + "atmo_prof"); it != in.end()) {
				ext.atmosphere.profile_type = static_cast<Render::AtmosphereProfileType>(std::min<unsigned long long>(std::strtoull(it->second.c_str(), nullptr, 10), 1ULL));
			}
			ext.atmosphere.scale_height = read_hydro_value((pfx + "atmo_sh").c_str(), ext.atmosphere.scale_height);
			ext.atmosphere.surface_density = read_hydro_value((pfx + "atmo_rho").c_str(), ext.atmosphere.surface_density);
			ext.atmosphere.refractive_index_n0 = read_hydro_value((pfx + "atmo_n0").c_str(), ext.atmosphere.refractive_index_n0);
			ext.atmosphere.rayleigh_coefficients[0] = read_hydro_value((pfx + "atmo_rr").c_str(), ext.atmosphere.rayleigh_coefficients[0]);
			ext.atmosphere.rayleigh_coefficients[1] = read_hydro_value((pfx + "atmo_rg").c_str(), ext.atmosphere.rayleigh_coefficients[1]);
			ext.atmosphere.rayleigh_coefficients[2] = read_hydro_value((pfx + "atmo_rb").c_str(), ext.atmosphere.rayleigh_coefficients[2]);
			ext.atmosphere.mie_density = read_hydro_value((pfx + "atmo_mie_d").c_str(), ext.atmosphere.mie_density);
			ext.atmosphere.mie_anisotropy = read_hydro_value((pfx + "atmo_mie_g").c_str(), ext.atmosphere.mie_anisotropy);
			ext.atmosphere.absorption_coefficients[0] = read_hydro_value((pfx + "atmo_ar").c_str(), ext.atmosphere.absorption_coefficients[0]);
			ext.atmosphere.absorption_coefficients[1] = read_hydro_value((pfx + "atmo_ag").c_str(), ext.atmosphere.absorption_coefficients[1]);
			ext.atmosphere.absorption_coefficients[2] = read_hydro_value((pfx + "atmo_ab").c_str(), ext.atmosphere.absorption_coefficients[2]);
			ext.atmosphere.adiabatic_index = read_hydro_value((pfx + "atmo_gamma").c_str(), ext.atmosphere.adiabatic_index);
			if (const auto it = in.find(pfx + "str_en"); it != in.end()) {
				ext.internal_structure.enabled = std::strtoul(it->second.c_str(), nullptr, 10) != 0UL;
			}
			for (size_t li = 0; li < ext.internal_structure.layers.size(); ++li) {
				auto& l = ext.internal_structure.layers[li];
				const std::string lpfx = pfx + "l" + std::to_string(li) + "_";
				if (const auto it = in.find(lpfx + "en"); it != in.end()) l.enabled = std::strtoul(it->second.c_str(), nullptr, 10) != 0UL;
				l.outer_radius_fraction = real((lpfx + "r").c_str(), l.outer_radius_fraction);
				l.density_kg_m3 = real((lpfx + "rho").c_str(), l.density_kg_m3);
				l.shear_modulus_pa = real((lpfx + "mu").c_str(), l.shear_modulus_pa);
				l.viscosity_pa_s = real((lpfx + "visc").c_str(), l.viscosity_pa_s);
			}
			if (const auto it = in.find(pfx + "ti_en"); it != in.end()) ext.thermal_inertia.enabled = std::strtoul(it->second.c_str(), nullptr, 10) != 0UL;
			ext.thermal_inertia.thermal_inertia = real((pfx + "ti_val").c_str(), ext.thermal_inertia.thermal_inertia);
			ext.thermal_inertia.surface_conductivity = real((pfx + "ti_cond").c_str(), ext.thermal_inertia.surface_conductivity);
			ext.thermal_inertia.heat_retention_factor = real((pfx + "ti_ret").c_str(), ext.thermal_inertia.heat_retention_factor);
			if (const auto it = in.find(pfx + "tg_en"); it != in.end()) ext.tidal_geothermal.enabled = std::strtoul(it->second.c_str(), nullptr, 10) != 0UL;
			ext.tidal_geothermal.heating_gain = real((pfx + "tg_gain").c_str(), ext.tidal_geothermal.heating_gain);
			ext.tidal_geothermal.viscosity_dissipation_scale = real((pfx + "tg_visc").c_str(), ext.tidal_geothermal.viscosity_dissipation_scale);
			ext.tidal_geothermal.fissure_luminescence_gain = real((pfx + "tg_glow").c_str(), ext.tidal_geothermal.fissure_luminescence_gain);
			ext.tidal_geothermal.fissure_scale = real((pfx + "tg_scale").c_str(), ext.tidal_geothermal.fissure_scale);
			ext.tidal_geothermal.manual_internal_heat_flux = real((pfx + "tg_flux").c_str(), ext.tidal_geothermal.manual_internal_heat_flux);
			orchestrator.refresh_body_extended_physics(body, ext);
			orchestrator.extended_physics().set(body.id, ext);
		}

		if (const auto it = in.find("cpx_coll_auto"); it != in.end()) {
			orchestrator.complex_collision_config().auto_simplify_enabled = (it->second == "1");
		}
		if (const auto it = in.find("cpx_coll_thr"); it != in.end()) {
			orchestrator.complex_collision_config().auto_simplify_threshold = static_cast<uint32_t>(std::clamp<unsigned long long>(std::strtoull(it->second.c_str(), nullptr, 10), 2ULL, 1024ULL));
		}
		if (const auto it = in.find("cpx_coll_simp"); it != in.end()) {
			orchestrator.complex_collision_config().simplified_mode = static_cast<Dynamics::ComplexCollisionMode>(std::clamp<unsigned long long>(std::strtoull(it->second.c_str(), nullptr, 10), 1ULL, 2ULL));
		}
		if (const auto it = in.find("cpx_coll_man"); it != in.end()) {
			orchestrator.complex_collision_config().manual_mode = static_cast<Dynamics::ComplexCollisionMode>(std::clamp<unsigned long long>(std::strtoull(it->second.c_str(), nullptr, 10), 0ULL, 2ULL));
		}

		for (auto& body : orchestrator.nbody_system().bodies()) {
			const std::string pfx = "cpx_body_" + std::to_string(body.id) + "_";
			const auto name_it = in.find(pfx + "name");
			if (name_it == in.end()) continue;
			const std::string current_name = body.has_name() ? std::string(body.name_view()) : std::string("Body");
			if (name_it->second != current_name) continue;
			Dynamics::ComplexBodyDefinition cdef{};
			if (const auto it = in.find(pfx + "en"); it != in.end()) cdef.enabled = (it->second == "1");
			if (const auto it = in.find(pfx + "src"); it != in.end()) cdef.source_type = static_cast<Dynamics::ComplexShapeSourceType>(std::min<unsigned long long>(std::strtoull(it->second.c_str(), nullptr, 10), 1ULL));
			if (const auto it = in.find(pfx + "frm"); it != in.end()) cdef.formula = static_cast<Dynamics::ProceduralShapeFormula>(std::min<unsigned long long>(std::strtoull(it->second.c_str(), nullptr, 10), 7ULL));
			cdef.axis_scales[0] = read_hydro_value((pfx + "sx").c_str(), cdef.axis_scales[0]);
			cdef.axis_scales[1] = read_hydro_value((pfx + "sy").c_str(), cdef.axis_scales[1]);
			cdef.axis_scales[2] = read_hydro_value((pfx + "sz").c_str(), cdef.axis_scales[2]);
			cdef.displacement_amplitude = read_hydro_value((pfx + "amp").c_str(), cdef.displacement_amplitude);
			cdef.noise_frequency = read_hydro_value((pfx + "freq").c_str(), cdef.noise_frequency);
			if (const auto it = in.find(pfx + "oct"); it != in.end()) cdef.noise_octaves = static_cast<uint32_t>(std::strtoul(it->second.c_str(), nullptr, 10));
			cdef.roughness = read_hydro_value((pfx + "rgh").c_str(), cdef.roughness);
			cdef.crater_density = read_hydro_value((pfx + "cden").c_str(), cdef.crater_density);
			cdef.crater_depth = read_hydro_value((pfx + "cdep").c_str(), cdef.crater_depth);
			cdef.sharpness = read_hydro_value((pfx + "shp").c_str(), cdef.sharpness);
			cdef.secondary_param = read_hydro_value((pfx + "sec").c_str(), cdef.secondary_param);
			cdef.tertiary_param = read_hydro_value((pfx + "ter").c_str(), cdef.tertiary_param);
			if (const auto it = in.find(pfx + "seed"); it != in.end()) cdef.seed = static_cast<uint32_t>(std::strtoul(it->second.c_str(), nullptr, 10));
			if (const auto it = in.find(pfx + "mv"); it != in.end() && !it->second.empty()) {
				size_t pos = 0;
				while (pos < it->second.size()) {
					const size_t semi = it->second.find(';', pos);
					const std::string token = (semi == std::string::npos) ? it->second.substr(pos) : it->second.substr(pos, semi - pos);
					const size_t c1 = token.find(',');
					const size_t c2 = (c1 != std::string::npos) ? token.find(',', c1 + 1) : std::string::npos;
					if (c1 != std::string::npos && c2 != std::string::npos) {
						cdef.mesh.vertices.push_back({
							std::strtof(token.substr(0, c1).c_str(), nullptr),
							std::strtof(token.substr(c1 + 1, c2 - c1 - 1).c_str(), nullptr),
							std::strtof(token.substr(c2 + 1).c_str(), nullptr)
						});
					}
					if (semi == std::string::npos) break;
					pos = semi + 1;
				}
			}
			if (const auto it = in.find(pfx + "mi"); it != in.end() && !it->second.empty()) {
				size_t pos = 0;
				while (pos < it->second.size()) {
					const size_t semi = it->second.find(';', pos);
					const std::string token = (semi == std::string::npos) ? it->second.substr(pos) : it->second.substr(pos, semi - pos);
					const size_t c1 = token.find(',');
					const size_t c2 = (c1 != std::string::npos) ? token.find(',', c1 + 1) : std::string::npos;
					if (c1 != std::string::npos && c2 != std::string::npos) {
						cdef.mesh.indices.push_back({
							static_cast<uint32_t>(std::strtoul(token.substr(0, c1).c_str(), nullptr, 10)),
							static_cast<uint32_t>(std::strtoul(token.substr(c1 + 1, c2 - c1 - 1).c_str(), nullptr, 10)),
							static_cast<uint32_t>(std::strtoul(token.substr(c2 + 1).c_str(), nullptr, 10))
						});
					}
					if (semi == std::string::npos) break;
					pos = semi + 1;
				}
			}
			cdef.sanitize();
			orchestrator.complex_bodies().set(body.id, cdef);
			Dynamics::ComplexShapeModifiers cmods{};
			if (const auto it = in.find(pfx + "uext"); it != in.end()) cmods.use_extended_formula = (it->second == "1");
			if (const auto it = in.find(pfx + "efrm"); it != in.end()) cmods.extended_formula = static_cast<Dynamics::ExtendedComplexFormula>(std::strtoul(it->second.c_str(), nullptr, 10));
			if (const auto it = in.find(pfx + "dflg"); it != in.end()) cmods.deform_flags = static_cast<uint32_t>(std::strtoul(it->second.c_str(), nullptr, 10));
			cmods.twist = read_hydro_value((pfx + "dtw").c_str(), cmods.twist);
			cmods.bend = read_hydro_value((pfx + "dbd").c_str(), cmods.bend);
			cmods.taper = read_hydro_value((pfx + "dtp").c_str(), cmods.taper);
			cmods.shear_xy = read_hydro_value((pfx + "dsx").c_str(), cmods.shear_xy);
			cmods.shear_xz = read_hydro_value((pfx + "dsz").c_str(), cmods.shear_xz);
			cmods.ripple_amp = read_hydro_value((pfx + "dra").c_str(), cmods.ripple_amp);
			cmods.ripple_freq = read_hydro_value((pfx + "drf").c_str(), cmods.ripple_freq);
			cmods.terrace_steps = read_hydro_value((pfx + "dtr").c_str(), cmods.terrace_steps);
			cmods.hollow_thickness = read_hydro_value((pfx + "dhl").c_str(), cmods.hollow_thickness);
			cmods.fracture_scale = read_hydro_value((pfx + "dfs").c_str(), cmods.fracture_scale);
			cmods.fracture_depth = read_hydro_value((pfx + "dfd").c_str(), cmods.fracture_depth);
			cmods.warp_amp = read_hydro_value((pfx + "dwa").c_str(), cmods.warp_amp);
			cmods.warp_freq = read_hydro_value((pfx + "dwf").c_str(), cmods.warp_freq);
			cmods.quaternary_param = read_hydro_value((pfx + "dqt").c_str(), cmods.quaternary_param);
			cmods.asym_x = read_hydro_value((pfx + "dax").c_str(), cmods.asym_x);
			cmods.asym_y = read_hydro_value((pfx + "day").c_str(), cmods.asym_y);
			cmods.asym_z = read_hydro_value((pfx + "daz").c_str(), cmods.asym_z);
			cmods.lobe_blend = read_hydro_value((pfx + "dlb").c_str(), cmods.lobe_blend);
			orchestrator.complex_modifiers().set(body.id, cmods);
			body.geometry_model = cdef.enabled
				? ((cdef.source_type == Dynamics::ComplexShapeSourceType::TriangleMesh) ? Dynamics::Body3DGeometryModel::Mesh : Dynamics::Body3DGeometryModel::ProceduralComplex)
				: Dynamics::Body3DGeometryModel::OblateSpheroid;
		}
		orchestrator.notify_state_changed();
	}

private:
	struct RealField {
		const char* key;
		double PhysicalParameters::* member;
		double minimum;
		double maximum;
	};

	struct UnsignedField {
		const char* key;
		uint32_t PhysicalParameters::* member;
		uint32_t minimum;
		uint32_t maximum;
	};

	struct BoolField {
		const char* key;
		bool PhysicalParameters::* member;
	};

	static constexpr uint32_t kPersistedOverlayFlags =
		Render::RenderFlags::SKYBOX_MODE_MASK
		| Render::RenderFlags::USE_GRID_SKYBOX
		| Render::RenderFlags::ENABLE_3D_BODY_RAYTRACING
		| Render::RenderFlags::ENABLE_BODY_DOPPLER_BEAMING
		| Render::RenderFlags::ENABLE_BODY_GRAV_REDSHIFT
		| Render::RenderFlags::ENABLE_ATMOSPHERE_SCATTERING;

	static inline constexpr RealField kRealFields[] = {
		{"mass", &PhysicalParameters::mass, 0.0, 1.0e12},
		{"spin", &PhysicalParameters::spin, -1.0e12, 1.0e12},
		{"charge", &PhysicalParameters::charge, -1.0e12, 1.0e12},
		{"cosmological_lambda", &PhysicalParameters::cosmological_lambda, 0.0, 1.0},
		{"wormhole_throat", &PhysicalParameters::wormhole_throat, 0.01, 1.0e6},
		{"warp_velocity", &PhysicalParameters::warp_velocity, 0.0, 100.0},
		{"warp_bubble_radius", &PhysicalParameters::warp_bubble_radius, 0.5, 1000.0},
		{"warp_wall_sharpness", &PhysicalParameters::warp_wall_sharpness, 0.01, 20.0},
		{"wormhole_tidal_potential", &PhysicalParameters::wormhole_tidal_potential, -20.0, 20.0},
		{"teves_critical_acceleration", &PhysicalParameters::teves_critical_acceleration, 1.0e-9, 1.0},
		{"quantum_gamma0", &PhysicalParameters::quantum_gamma0, 1.0e-4, 100.0},
		{"quantum_alpha_loop", &PhysicalParameters::quantum_alpha_loop, 0.0, 50.0},
		{"quantum_chi_anom", &PhysicalParameters::quantum_chi_anom, -50.0, 50.0},
		{"quantum_l_planck", &PhysicalParameters::quantum_l_planck, 1.0e-6, 10.0},
		{"camera_exposure", &PhysicalParameters::camera_exposure, -6.0, 6.0},
		{"camera_collision_clearance", &PhysicalParameters::camera_collision_clearance, 0.0, 1.0e3},
		{"post_contrast", &PhysicalParameters::post_contrast, 0.1, 3.0},
		{"post_saturation", &PhysicalParameters::post_saturation, 0.0, 3.0},
		{"post_lift", &PhysicalParameters::post_lift, -0.5, 0.5},
		{"post_gamma", &PhysicalParameters::post_gamma, 0.2, 3.0},
		{"post_gain", &PhysicalParameters::post_gain, 0.1, 3.0},
		{"post_vignette_strength", &PhysicalParameters::post_vignette_strength, 0.0, 1.0},
		{"post_highlights", &PhysicalParameters::post_highlights, -1.0, 1.0},
		{"post_shadows", &PhysicalParameters::post_shadows, -1.0, 1.0},
		{"sky_star_density", &PhysicalParameters::sky_star_density, 0.0, 100.0},
		{"sky_star_brightness", &PhysicalParameters::sky_star_brightness, 0.0, 100.0},
		{"sky_nebula_intensity", &PhysicalParameters::sky_nebula_intensity, 0.0, 100.0},
		{"sky_grid_opacity", &PhysicalParameters::sky_grid_opacity, 0.0, 100.0},
		{"sky_rotation_deg", &PhysicalParameters::sky_rotation_deg, -3600.0, 3600.0},
		{"sky_hue_shift_deg", &PhysicalParameters::sky_hue_shift_deg, -3600.0, 3600.0},
		{"sky_saturation", &PhysicalParameters::sky_saturation, 0.0, 100.0},
		{"sky_background_r", &PhysicalParameters::sky_background_r, 0.0, 1.0},
		{"sky_background_g", &PhysicalParameters::sky_background_g, 0.0, 1.0},
		{"sky_background_b", &PhysicalParameters::sky_background_b, 0.0, 1.0},
		{"sky_star_brightness_variation", &PhysicalParameters::sky_star_brightness_variation, 0.0, 1.0},
		{"sky_star_size_variation", &PhysicalParameters::sky_star_size_variation, 0.0, 1.0},
		{"sky_star_color_variation", &PhysicalParameters::sky_star_color_variation, 0.0, 2.0},
		{"sky_star_temperature_bias", &PhysicalParameters::sky_star_temperature_bias, -1.0, 1.0},
		{"sky_galaxy_density", &PhysicalParameters::sky_galaxy_density, 0.0, 4.0},
		{"sky_galaxy_brightness", &PhysicalParameters::sky_galaxy_brightness, 0.0, 4.0},
		{"sky_galaxy_size_scale", &PhysicalParameters::sky_galaxy_size_scale, 0.05, 8.0},
		{"sky_dust_density", &PhysicalParameters::sky_dust_density, 0.0, 4.0},
		{"sky_dust_intensity", &PhysicalParameters::sky_dust_intensity, 0.0, 4.0},
		{"sky_dust_scale", &PhysicalParameters::sky_dust_scale, 0.05, 8.0},
		{"sky_cluster_density", &PhysicalParameters::sky_cluster_density, 0.0, 4.0},
		{"sky_cluster_brightness", &PhysicalParameters::sky_cluster_brightness, 0.0, 4.0},
		{"sky_cluster_size_scale", &PhysicalParameters::sky_cluster_size_scale, 0.05, 8.0},
		{"disk_temperature_scale_k", &PhysicalParameters::disk_temperature_scale_k, 1000.0, 60000.0},
		{"disk_temperature_floor_k", &PhysicalParameters::disk_temperature_floor_k, 0.0, 20000.0},
		{"disk_doppler_beaming_exponent", &PhysicalParameters::disk_doppler_beaming_exponent, -2.0, 8.0},
		{"disk_color_saturation", &PhysicalParameters::disk_color_saturation, 0.0, 3.0},
		{"light_intensity", &PhysicalParameters::light_intensity, 0.0, 50.0},
		{"light_color_r", &PhysicalParameters::light_color_r, 0.0, 4.0},
		{"light_color_g", &PhysicalParameters::light_color_g, 0.0, 4.0},
		{"light_color_b", &PhysicalParameters::light_color_b, 0.0, 4.0},
		{"light_ambient", &PhysicalParameters::light_ambient, 0.0, 1.0},
		{"light_terminator_softness", &PhysicalParameters::light_terminator_softness, 0.0, 1.0},
		{"light_specular_scale", &PhysicalParameters::light_specular_scale, 0.0, 8.0},
		{"light_direction_azimuth_deg", &PhysicalParameters::light_direction_azimuth_deg, -360.0, 360.0},
		{"light_direction_elevation_deg", &PhysicalParameters::light_direction_elevation_deg, -90.0, 90.0},
		{"light_position_x", &PhysicalParameters::light_position_x, -1.0e9, 1.0e9},
		{"light_position_y", &PhysicalParameters::light_position_y, -1.0e9, 1.0e9},
		{"light_position_z", &PhysicalParameters::light_position_z, -1.0e9, 1.0e9},
		{"light_reference_distance", &PhysicalParameters::light_reference_distance, 1.0e-3, 1.0e7},
		{"body_emission_lighting_gain", &PhysicalParameters::body_emission_lighting_gain, 0.0, 1.0e5},
		{"body_emission_lighting_reference_distance", &PhysicalParameters::body_emission_lighting_reference_distance, 1.0e-3, 1.0e7},
		{"body_atmosphere_global_intensity", &PhysicalParameters::body_atmosphere_global_intensity, 0.0, 3.0}
	};

	static inline constexpr RealField kPerfRealFields[] = {
		{"complex_step_relaxation", &PhysicalParameters::complex_step_relaxation, 0.2, 1.0},
		{"complex_hit_epsilon", &PhysicalParameters::complex_hit_epsilon, 0.0001, 0.05},
		{"motion_quality_scale", &PhysicalParameters::motion_quality_scale, 0.05, 2.0},
		{"motion_target_fps", &PhysicalParameters::motion_target_fps, 15.0, 240.0},
		{"motion_min_scale", &PhysicalParameters::motion_min_scale, 0.10, 1.0},
		{"motion_max_scale", &PhysicalParameters::motion_max_scale, 0.25, 1.0},
		{"motion_stability_smoothing", &PhysicalParameters::motion_stability_smoothing, 0.0, 0.98},
		{"motion_step_budget_scale", &PhysicalParameters::motion_step_budget_scale, 0.20, 1.0},
		{"motion_settle_delay_ms", &PhysicalParameters::motion_settle_delay_ms, 0.0, 1000.0},
		{"motion_recovery_rate", &PhysicalParameters::motion_recovery_rate, 0.5, 10.0}
	};

	static inline constexpr UnsignedField kUnsignedFields[] = {
		{"projection_mode", &PhysicalParameters::projection_mode, 0U, 7U},
		{"time_flow_mode", &PhysicalParameters::time_flow_mode, 0U, 1U},
		{"tonemapping_mode", &PhysicalParameters::tonemapping_mode, 0U, 3U},
		{"camera_mode", &PhysicalParameters::camera_mode, 0U, 10U},
		{"surface_walk_body_id", &PhysicalParameters::surface_walk_body_id, 0U, 0xFFFFFFFFU},
		{"sky_procedural_seed", &PhysicalParameters::sky_procedural_seed, 0U, 0xFFFFFFFFU},
		{"sky_background_source", &PhysicalParameters::sky_background_source, 0U, 1U},
		{"sky_panorama_id", &PhysicalParameters::sky_panorama_id, 0U, 2U},
		{"sky_panorama_quality", &PhysicalParameters::sky_panorama_quality, 0U, 2U},
		{"light_source_mode", &PhysicalParameters::light_source_mode, 0U, static_cast<uint32_t>(Render::kLightSourceModeCount) - 1U},
		{"light_attenuation_mode", &PhysicalParameters::light_attenuation_mode, 0U, static_cast<uint32_t>(Render::kLightAttenuationModeCount) - 1U},
		{"light_source_body_id", &PhysicalParameters::light_source_body_id, 0U, 0xFFFFFFFFU}
	};

	static inline constexpr UnsignedField kPerfUnsignedFields[] = {
		{"rolling_average_frame_count", &PhysicalParameters::rolling_average_frame_count, 2U, 120U},
		{"body_lighting_detail", &PhysicalParameters::body_lighting_detail, 0U, static_cast<uint32_t>(Render::kBodyLightingDetailCount) - 1U},
		{"body_shadow_caster_limit", &PhysicalParameters::body_shadow_caster_limit, 1U, 512U},
		{"body_emission_source_limit", &PhysicalParameters::body_emission_source_limit, 1U, 512U},
		{"complex_render_mode", &PhysicalParameters::complex_render_mode, 0U, 3U},
		{"complex_normal_quality", &PhysicalParameters::complex_normal_quality, 0U, 2U},
		{"complex_max_raymarch_steps", &PhysicalParameters::complex_max_raymarch_steps, 8U, 32U},
		{"complex_lod_full_pixel_threshold", &PhysicalParameters::complex_lod_full_pixel_threshold, 4U, 256U},
		{"complex_lod_proxy_pixel_threshold", &PhysicalParameters::complex_lod_proxy_pixel_threshold, 1U, 64U},
		{"motion_quality_mode", &PhysicalParameters::motion_quality_mode, 0U, 4U}
	};

	static inline constexpr BoolField kBoolFields[] = {
		{"camera_collision_enabled", &PhysicalParameters::camera_collision_enabled},
		{"schematic_mode_enabled", &PhysicalParameters::schematic_mode_enabled},
		{"schematic_allow_simulation", &PhysicalParameters::schematic_allow_simulation},
		{"body_emission_lighting_enabled", &PhysicalParameters::body_emission_lighting_enabled}
	};

	static inline constexpr BoolField kPerfBoolFields[] = {
		{"complex_cast_shadows", &PhysicalParameters::complex_cast_shadows},
		{"motion_prefer_checkerboard", &PhysicalParameters::motion_prefer_checkerboard}
	};

	[[nodiscard]] static std::string format_real(double value) {
		char buffer[40];
		std::snprintf(buffer, sizeof(buffer), "%.17g", value);
		return buffer;
	}
};

}
