#pragma once

#include "relativistic/core/diagnostics/diagnostics_registry.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>

namespace Relativistic::Orchestrator {

class SceneDiagnostics {
private:
	[[nodiscard]] static std::string decode_overlay_flags(uint32_t flags) {
		std::string decoded;
		const auto append_flag = [&](uint32_t bit, const char* label) {
			if ((flags & bit) != 0U) {
				if (!decoded.empty()) decoded += "|";
				decoded += label;
			}
		};
		append_flag(Render::RenderFlags::USE_GRID_SKYBOX, "GRID_SKY");
		append_flag(Render::RenderFlags::USE_SCALAR_PIPELINE, "SCALAR_PIPE");
		append_flag(Render::RenderFlags::USE_PER_FRAME_THREADS, "PER_FRAME_THREADS");
		append_flag(Render::RenderFlags::USE_TILED_DISTRIBUTION, "TILED_DIST");
		append_flag(Render::RenderFlags::FORCE_TEXTURE_REALLOCATION, "FORCE_TEX_REALLOC");
		append_flag(Render::RenderFlags::USE_LOD_SYSTEM, "LOD");
		append_flag(Render::RenderFlags::SPACE_SKIP_ENABLED, "SPACE_SKIP");
		append_flag(Render::RenderFlags::ADAPTIVE_TILE_PREPASS, "TILE_PREPASS");
		append_flag(Render::RenderFlags::ENABLE_3D_BODY_RAYTRACING, "3D_BODIES");
		append_flag(Render::RenderFlags::ENABLE_BODY_DOPPLER_BEAMING, "BODY_DOPPLER");
		append_flag(Render::RenderFlags::ENABLE_BODY_GRAV_REDSHIFT, "BODY_REDSHIFT");
		append_flag(Render::RenderFlags::ENABLE_ATMOSPHERE_SCATTERING, "ATMOSPHERE");
		append_flag(Render::RenderFlags::ENABLE_BODY_SHADOWS, "BODY_SHADOWS");
		append_flag(Render::RenderFlags::BODIES_ONLY_MODE, "BODIES_ONLY");
		append_flag(Render::RenderFlags::ENABLE_BODY_DISK_OCCLUSION, "BODY_DISK_OCC");
		append_flag(Render::RenderFlags::ALLSKY_PRESERVE_ASPECT, "ALLSKY_ASPECT");
		append_flag(Render::RenderFlags::ASYNC_PBO_STREAMING, "ASYNC_PBO");
		append_flag(Render::RenderFlags::CHECKERBOARD_2X, "CB_2X");
		append_flag(Render::RenderFlags::TEMPORAL_REPROJECTION, "TEMPORAL_REPROJ");
		append_flag(Render::RenderFlags::CHECKERBOARD_PHASE, "CB_PHASE");
		return decoded.empty() ? std::string("none") : decoded;
	}

	template <size_t Capacity>
	static void append_core_and_metric(std::string& text, const SimulationOrchestrator<Capacity>& orchestrator) {
		using Core::Diagnostics::append_format;
		const PhysicalParameters& p = orchestrator.parameters();
		const auto clock = orchestrator.scheduler().snapshot();

		append_format(text, "  Metric               %s\n  Integrator           %s\n  Scenario             %s\n  Scenario path        %s\n", orchestrator.active_metric_name().c_str(), orchestrator.active_integrator_name().c_str(), orchestrator.active_scenario_name().c_str(), orchestrator.active_scenario_path().c_str());
		append_format(text, "  Orchestrator         running %s, commands %llu, state_ver %llu, primary_bh %s, walkable_bodies %s, evap_coeff %.4g\n", orchestrator.is_running() ? "yes" : "no", static_cast<unsigned long long>(orchestrator.total_commands_processed()), static_cast<unsigned long long>(orchestrator.state_version()), orchestrator.has_primary_black_hole() ? "yes" : "no", orchestrator.has_walkable_bodies() ? "yes" : "no", orchestrator.evaporation_loss_coefficient());
		append_format(text, "  Scheduler            tick %llu, time %.9g, rate %.1f Hz, dt %.6g, warp %.6g, paused %s, remaining %llu, flow_mode %u\n", static_cast<unsigned long long>(clock.tick_index), clock.logical_time, clock.tick_rate_hz, clock.tick_dt, clock.warp_factor, clock.is_paused ? "yes" : "no", static_cast<unsigned long long>(clock.remaining_steps), p.time_flow_mode);
		append_format(text, "  Primary source       mass %.9g, spin %.9g, charge %.9g, lambda %.6g, throat %.6g, warp_v %.6g, warp_r %.4g, warp_sharp %.4g, wh_tidal %.4g, teves_a0 %.4g\n", p.mass, p.spin, p.charge, p.cosmological_lambda, p.wormhole_throat, p.warp_velocity, p.warp_bubble_radius, p.warp_wall_sharpness, p.wormhole_tidal_potential, p.teves_critical_acceleration);
		append_format(text, "  Quantum BH           gamma0 %.6g, alpha_loop %.6g, chi_anom %.6g, l_planck %.6g\n", p.quantum_gamma0, p.quantum_alpha_loop, p.quantum_chi_anom, p.quantum_l_planck);
		append_format(text, "  Integration          rtol %.3g, atol %.3g, init_step %.4g, min %.4g, max %.4g, factor %.4g, escape %.6g, controller %u\n", p.integration_rtol, p.integration_atol, p.initial_step_size, p.integration_min_step, p.integration_max_step, p.integration_step_factor, p.escape_radius, p.step_controller_mode);
		append_format(text, "  Solver accel         space_skip %s (r=%.4g), pole_guard %.4g, far_field %.4g, schematic %s (allow_sim %s)\n", p.space_skipping_enabled ? "on" : "off", p.space_skip_radius_scale, p.pole_guard_precision_scale, p.far_field_step_scale, p.schematic_mode_enabled ? "on" : "off", p.schematic_allow_simulation ? "yes" : "no");
	}

	template <size_t Capacity>
	static void append_camera_and_render(std::string& text, const SimulationOrchestrator<Capacity>& orchestrator) {
		using Core::Diagnostics::append_format;
		const PhysicalParameters& p = orchestrator.parameters();
		const CameraState& cam = orchestrator.camera();
		const CameraState& home = orchestrator.home_camera();
		const std::string flags_str = decode_overlay_flags(p.visual_overlays_flags);

		append_format(text, "  Camera               pos=(%.9g,%.9g,%.9g) tgt=(%.6g,%.6g,%.6g) vel=(%.4g,%.4g,%.4g) pyr=(%.4g,%.4g,%.4g)\n", cam.position[0], cam.position[1], cam.position[2], cam.target[0], cam.target[1], cam.target[2], cam.velocity[0], cam.velocity[1], cam.velocity[2], cam.pitch, cam.yaw, cam.roll);
		append_format(text, "  Camera optics        sph=(r=%.9g,th=%.6g,ph=%.6g) orbit_d=%.9g fov=%.4g speed=%.4g mode=%u proj=%u exp=%.3g tonemap=%u\n", cam.radius, cam.theta, cam.phi, cam.orbit_distance, cam.fov_deg, cam.speed, p.camera_mode, p.projection_mode, p.camera_exposure, p.tonemapping_mode);
		append_format(text, "  Camera nav           collision=%s (clr=%.4g) live_refresh=%s walk_body=%u home_pos=(%.6g,%.6g,%.6g) home_pyr=(%.3g,%.3g,%.3g)\n", p.camera_collision_enabled ? "on" : "off", p.camera_collision_clearance, p.camera_motion_live_refresh ? "on" : "off", p.surface_walk_body_id, home.position[0], home.position[1], home.position[2], home.pitch, home.yaw, home.roll);
		append_format(text, "  Render settings      scale=%.3f steps=%u preset=%u gpu=%s work_dist=%u force_realloc=%s pbo=%s(depth=%u) band_depth=%u rolling=%u\n", p.resolution_scale, p.max_ray_steps, p.performance_preset, p.use_gpu_compute ? "on" : "off", p.work_distribution_mode, p.force_texture_reallocation ? "on" : "off", p.async_pbo_streaming_enabled ? "on" : "off", p.async_pbo_ring_depth, p.gpu_band_pipeline_depth, p.rolling_average_frame_count);
		append_format(text, "  Render optimization  dist=%.4g lod=%s(dist=%.4g,steps=%u) motion=%u(%.2fx) dyn_res=%s(%.0f fps) prepass=%s interlace=%s reconst=%u(thr=%.2f) lut=%s(%u)\n", p.render_distance_scale, p.lod_enabled ? "on" : "off", p.lod_distance_scale, p.lod_reduced_ray_steps, p.motion_quality_mode, p.motion_quality_scale, p.dynamic_resolution_enabled ? "on" : "off", p.dynamic_resolution_target_fps, p.adaptive_tile_prepass_enabled ? "on" : "off", p.interlace_rendering_enabled ? "on" : "off", p.reconstruction_mode, p.discontinuity_blend_threshold, p.spectral_lut_enabled ? "on" : "off", p.spectral_lut_size);
		append_format(text, "  Overlay flags        0x%08X (%s)\n", p.visual_overlays_flags, flags_str.c_str());
		append_format(text, "  Post-processing      contrast=%.3g sat=%.3g lift=%.3g gamma=%.3g gain=%.3g vig=%.3g hi=%.3g sh=%.3g\n", p.post_contrast, p.post_saturation, p.post_lift, p.post_gamma, p.post_gain, p.post_vignette_strength, p.post_highlights, p.post_shadows);
		const auto& vd = p.viewport_display;
		append_format(text, "  Viewport display     resize=%u fov_scale=%u aspect=%u(%.2fx%.2f) fixed=%ux%u(fit=%s) drag_asp=%s allsky_asp=%s filter=%u(r=%.2f,sig=%.2f,ar=%s)\n", static_cast<unsigned>(vd.resize_mode), static_cast<unsigned>(vd.fov_scaling_mode), static_cast<unsigned>(vd.aspect_preset), static_cast<double>(vd.custom_aspect_width), static_cast<double>(vd.custom_aspect_height), vd.fixed_width, vd.fixed_height, vd.fixed_scale_to_fit ? "on" : "off", vd.preserve_aspect_during_drag ? "on" : "off", vd.allsky_preserve_aspect ? "on" : "off", static_cast<unsigned>(vd.pixel_filter), static_cast<double>(vd.filter_radius), static_cast<double>(vd.filter_sigma), vd.filter_anti_ringing ? "on" : "off");
		append_format(text, "  Auto-tuner           has_saved_preset=%s, precision_mode_param=%.0f\n", orchestrator.auto_tuner().has_saved_preset() ? "yes" : "no", orchestrator.get_custom_param("precision_mode", 0.0));
	}

	template <size_t Capacity>
	static void append_lighting_and_sky(std::string& text, const SimulationOrchestrator<Capacity>& orchestrator) {
		using Core::Diagnostics::append_format;
		const PhysicalParameters& p = orchestrator.parameters();
		append_format(text, "  Body rendering       shadows=%s disk_occ=%s low_power=%s bodies_only=%s lod=%u px pt_lod=%u px octaves=%u atmo_global=%.3g\n", p.body_shadows_enabled ? "on" : "off", p.body_disk_occlusion_enabled ? "on" : "off", p.body_render_low_power_mode ? "on" : "off", p.bodies_only_render_mode ? "on" : "off", p.body_render_lod_pixel_threshold, p.body_render_point_pixel_threshold, p.body_noise_octaves, p.body_atmosphere_global_intensity);
		append_format(text, "  Lighting             mode=%u atten=%u body=%u detail=%u casters=%u emit_lim=%u emit_light=%s(gain=%.3g,ref=%.3g)\n", p.light_source_mode, p.light_attenuation_mode, p.light_source_body_id, p.body_lighting_detail, p.body_shadow_caster_limit, p.body_emission_source_limit, p.body_emission_lighting_enabled ? "on" : "off", p.body_emission_lighting_gain, p.body_emission_lighting_reference_distance);
		append_format(text, "  Light params         int=%.3g col=(%.2f,%.2f,%.2f) amb=%.3g term=%.3g spec=%.3g az=%.1f el=%.1f pos=(%.4g,%.4g,%.4g) ref_d=%.4g\n", p.light_intensity, p.light_color_r, p.light_color_g, p.light_color_b, p.light_ambient, p.light_terminator_softness, p.light_specular_scale, p.light_direction_azimuth_deg, p.light_direction_elevation_deg, p.light_position_x, p.light_position_y, p.light_position_z, p.light_reference_distance);

		const auto& s = p.sky;
		append_format(text, "  Sky                  enabled=%s seed=%u(locked=%s) src=%u pano=%u/%u cache=%s(%u) master=%.3g qual=%.2f fov_lod=%s fov_qual=%s(ref=%.1f,sens=%.2f,oct=%u)\n", s.enabled ? "yes" : "no", s.seed, s.seed_locked ? "yes" : "no", p.sky_background_source, p.sky_panorama_id, p.sky_panorama_quality, p.sky_cache_enabled ? "on" : "off", p.sky_cache_resolution, s.master_intensity, s.quality_factor, s.adaptive_fov_lod ? "on" : "off", s.adaptive_fov_quality ? "on" : "off", s.adaptive_fov_reference, s.adaptive_fov_sensitivity, s.max_star_octaves);
		append_format(text, "  Sky stars & neb      stars=%s(dens=%.3g,br=%.3g,psf=%u,place=%u,mag=%.1f) neb=%s(int=%.3g,rough=%.2f,oct=%u,freq=%.2f,lay=%u)\n", s.stars_enabled ? "on" : "no", s.star_density, s.star_brightness, s.star_profile_model, s.star_placement_model, s.star_magnitude_limit, s.nebula_enabled ? "on" : "off", s.nebula_intensity, s.nebula_roughness, s.nebula_octaves, s.nebula_frequency, s.nebula_layer_count);
		append_format(text, "  Sky deep & exotic    gal=%s(dens=%.3g,br=%.3g,morph=%u) cl=%s(dens=%.3g,br=%.3g,mem=%u) dust=%s(dens=%.3g,int=%.3g) qso=%s psr=%s snr=%s\n", s.galaxies_enabled ? "on" : "off", s.galaxy_density, s.galaxy_brightness, s.galaxy_morphology_model, s.clusters_enabled ? "on" : "off", s.cluster_density, s.cluster_brightness, s.cluster_member_count, s.dust_enabled ? "on" : "off", s.dust_density, s.dust_intensity, s.quasar_enabled ? "on" : "off", s.pulsar_enabled ? "on" : "off", s.snr_enabled ? "on" : "off");
		append_format(text, "  Sky grid & grading   grid=%s(op=%.2f,sp=%.1f,sub=%u,fill=%u,cell_op=%.2f) dyn_rot=%s(%.3g) dyn_mot=%s(%.3g) hue=%.1f sat=%.2f ypr=(%.1f,%.1f,%.1f)\n", s.grid_enabled ? "on" : "off", s.grid_opacity, s.grid_spacing_deg, s.grid_subdivisions, s.grid_cell_fill_mode, s.grid_cell_opacity, s.dynamic_rotation ? "on" : "off", s.rotation_rate_deg_s, s.dynamic_motion ? "on" : "off", s.motion_speed, s.hue_shift_deg, s.saturation, s.orientation_yaw_deg, s.orientation_pitch_deg, s.orientation_roll_deg);
	}

	template <size_t Capacity>
	static void append_disk_jet_dm_cosmology(std::string& text, const SimulationOrchestrator<Capacity>& orchestrator) {
		using Core::Diagnostics::append_format;
		const PhysicalParameters& p = orchestrator.parameters();
		const auto& pd = p.primary_disk;
		append_format(text, "  Primary disk         enabled=%s r=[%.3g,%.3g] T=[%.1f,%.1f]K exp=%.3g zt=%.3g beam=%.3g br=%.3g sat=%.3g op=%.3g rot=%.3g edge=%.3g\n", pd.enabled ? "on" : "off", static_cast<double>(pd.inner_radius_scale), static_cast<double>(pd.outer_radius_mass_units), static_cast<double>(pd.floor_temperature_k), static_cast<double>(pd.peak_temperature_k), static_cast<double>(pd.temperature_exponent), static_cast<double>(pd.zero_torque_strength), static_cast<double>(pd.extra_beaming_exponent), static_cast<double>(pd.brightness), static_cast<double>(pd.color_saturation), static_cast<double>(pd.opacity_scale), static_cast<double>(pd.rotation_speed_scale), static_cast<double>(pd.edge_softness));
		append_format(text, "  Primary disk struct  ring(%.2g,%.2g,%.2g) spiral(%d,%.2g,%.2g) turb(%.2g,%.2g,%d,%.2g) grain(%.2g,%.2g) seed=%u\n", static_cast<double>(pd.ring_amplitude), static_cast<double>(pd.ring_frequency), static_cast<double>(pd.ring_sharpness), pd.spiral_arm_count, static_cast<double>(pd.spiral_amplitude), static_cast<double>(pd.spiral_pitch), static_cast<double>(pd.turbulence_amplitude), static_cast<double>(pd.turbulence_scale), pd.turbulence_octaves, static_cast<double>(pd.radial_stretch), static_cast<double>(pd.grain_amplitude), static_cast<double>(pd.grain_scale), pd.noise_seed);
		const auto& hd = p.hydro_disk;
		append_format(text, "  Hydro disk           model=%u mdot=%.3g r_in=%.3g r_c=%.3g gamma=%.4g tau=%.3g dens=%.3g\n", static_cast<unsigned>(hd.model), static_cast<double>(hd.accretion_rate_scale), static_cast<double>(hd.torus_inner_radius), static_cast<double>(hd.torus_center_radius), static_cast<double>(hd.adiabatic_index), static_cast<double>(hd.optical_depth_scale), static_cast<double>(hd.sampling_density));
		const auto& j = p.jet;
		append_format(text, "  Relativistic jet     enabled=%s geom=%u B_H=%.3g T sigma=%.3g r=[%.3g,%.3g] gamma=[%.3g,%.3g] model=%u freq=%.3g Hz br=%.3g disp=%u samples=%d\n", j.enabled ? "on" : "off", static_cast<unsigned>(j.geometry), static_cast<double>(j.horizon_field_tesla), static_cast<double>(j.magnetization), static_cast<double>(j.inner_radius_scale), static_cast<double>(j.outer_radius_mass_units), static_cast<double>(j.lorentz_factor_inner), static_cast<double>(j.lorentz_factor_max), static_cast<unsigned>(j.emission_model), static_cast<double>(j.observing_frequency_hz), static_cast<double>(j.brightness), static_cast<unsigned>(j.display_mode), j.max_samples);

		const auto& dm = p.dark_matter;
		append_format(text, "  Dark matter          enabled=%s lens=%s(str=%.3g) vis=%s(mode=%u,int=%.3g) affects_bodies=%s step_frac=%.3g halos=%u\n", dm.enabled ? "on" : "off", dm.lensing_enabled ? "on" : "off", dm.lensing_strength, dm.visualization_enabled ? "on" : "off", dm.visualization_mode, dm.visual_intensity, dm.affects_bodies ? "on" : "off", dm.step_fraction, static_cast<unsigned>(dm.count));
		const uint32_t dm_n = std::min<uint32_t>(dm.count, 8U);
		for (uint32_t hi = 0; hi < dm_n; ++hi) {
			const auto& h = dm.halos[hi];
			append_format(text, "    dm[%u] name='%s' en=%s prof=%u m=%.4g r_s=%.4g c=%.3g anchor=%d pos=(%.4g,%.4g,%.4g) orbit=%s\n", hi, h.name.data(), h.enabled ? "yes" : "no", static_cast<unsigned>(h.profile), h.mass, h.scale_radius, h.concentration, h.anchor_body_id, h.position[0], h.position[1], h.position[2], h.orbit.enabled ? "yes" : "no");
		}
		const auto& cosmo = p.cosmology;
		append_format(text, "  Cosmology            ltb(H0=%.4g,r_v=%.4g,w_v=%.4g,Om=[%.3g,%.3g]) de(Om_m=%.3g,Om_r=%.3g,pot=%u) evap=%s(spec=%u,mod=%u,accel=%.3g)\n", cosmo.ltb.hubble0, cosmo.ltb.void_radius, cosmo.ltb.void_width, cosmo.ltb.omega_inner, cosmo.ltb.omega_outer, cosmo.dark_energy.omega_matter, cosmo.dark_energy.omega_radiation, static_cast<unsigned>(cosmo.dark_energy.potential), cosmo.evaporation.enabled ? "on" : "off", static_cast<unsigned>(cosmo.evaporation.spectrum), static_cast<unsigned>(cosmo.evaporation.model), cosmo.evaporation.time_acceleration);
	}

	template <size_t Capacity>
	static void append_constants_units_and_interactions(std::string& text, const SimulationOrchestrator<Capacity>& orchestrator) {
		using Core::Diagnostics::append_format;
		const auto& constants = orchestrator.constants_engine();
		const auto& u = orchestrator.unit_preferences();
		const auto& inter = orchestrator.interaction_config();

		append_format(text, "  Constants            c=%.9g G=%.9g L_scale=%.9g m M_scale=%.9g kg T_scale=%.9g s eps0=%.4g mu0=%.4g\n", constants.sim_speed_of_light(), constants.sim_gravitational_constant(), constants.length_scale(), constants.mass_scale(), constants.time_scale(), constants.sim_vacuum_permittivity(), constants.sim_vacuum_permeability());
		append_format(text, "  Units & coords       dist=%s vel=%s mass=%s E=%s T=%s ang=%s q=%s t=%s coord_default=%u\n", Units::distance_unit_suffix(u.distance), Units::velocity_unit_suffix(u.velocity), Units::mass_unit_suffix(u.mass), Units::energy_unit_suffix(u.energy), Units::temperature_unit_suffix(u.temperature), Units::angle_unit_suffix(u.angle), Units::charge_unit_suffix(u.charge), Units::time_unit_suffix(u.time), static_cast<unsigned>(orchestrator.coordinate_preferences().widget_default));
		append_format(text, "  Interactions EM      elec=%s mag=%s eps0=%.4g mu0=%.4g\n", inter.electromagnetic.electricity_enabled ? "on" : "off", inter.electromagnetic.magnetism_enabled ? "on" : "off", inter.electromagnetic.vacuum_permittivity, inter.electromagnetic.vacuum_permeability);
		append_format(text, "  Interactions Col     en=%s model=%u rot=%s fric=%s rest=%.3g stiff=%.3g pos_corr=%.3g\n", inter.collisions.enabled ? "on" : "off", static_cast<unsigned>(inter.collisions.response_model), inter.collisions.consider_rotation ? "yes" : "no", inter.collisions.consider_friction ? "yes" : "no", inter.collisions.restitution_multiplier, inter.collisions.contact_stiffness_scale, inter.collisions.position_correction_factor);
		const auto& ccol = orchestrator.complex_collision_config();
		append_format(text, "  Complex 3D           mode=%u norm_q=%u steps=%u relax=%.2f eps=%.4f lod=[%u,%u] sh=%s col_manual=%u col_auto=%s(thr=%u,simp=%u)\n", orchestrator.parameters().complex_render_mode, orchestrator.parameters().complex_normal_quality, orchestrator.parameters().complex_max_raymarch_steps, orchestrator.parameters().complex_step_relaxation, orchestrator.parameters().complex_hit_epsilon, orchestrator.parameters().complex_lod_full_pixel_threshold, orchestrator.parameters().complex_lod_proxy_pixel_threshold, orchestrator.parameters().complex_cast_shadows ? "on" : "off", static_cast<unsigned>(ccol.manual_mode), ccol.auto_simplify_enabled ? "on" : "off", ccol.auto_simplify_threshold, static_cast<unsigned>(ccol.simplified_mode));
		append_format(text, "  Interactions Other   thermo=%s(T_amb=%.1fK,coup=%.3g) frag=%s(tidal=%s,min_m=%.3g,max_f=%u) annih=%s(scale=%.3g,opp_q=%s)\n", inter.thermodynamics.enabled ? "on" : "off", inter.thermodynamics.ambient_temperature_kelvin, inter.thermodynamics.radiative_coupling_scale, inter.fragmentation.enabled ? "on" : "off", inter.fragmentation.enable_tidal_stress ? "on" : "off", inter.fragmentation.minimum_fragment_mass, inter.fragmentation.max_fragments_per_event, inter.annihilation.enabled ? "on" : "off", inter.annihilation.contact_distance_scale, inter.annihilation.require_opposite_charge ? "yes" : "no");
	}

	template <size_t Capacity>
	static void append_bodies_catalog(std::string& text, const SimulationOrchestrator<Capacity>& orchestrator) {
		using Core::Diagnostics::append_format;
		std::lock_guard<std::recursive_mutex> lock(orchestrator.nbody_system().bodies_mutex());
		const auto bodies = orchestrator.nbody_system().bodies();
		size_t enabled_count = 0;
		size_t source_count = 0;
		for (const auto& b : bodies) {
			if (b.enabled) ++enabled_count;
			if (b.is_spacetime_source) ++source_count;
		}
		append_format(text, "  Bodies               %llu total (%llu enabled, %llu spacetime sources)\n", static_cast<unsigned long long>(bodies.size()), static_cast<unsigned long long>(enabled_count), static_cast<unsigned long long>(source_count));
		const size_t listed = std::min(bodies.size(), kMaximumBodyLines);
		for (size_t i = 0; i < listed; ++i) {
			const auto& b = bodies[i];
			const std::string_view name = b.has_name() ? b.name_view() : std::string_view("-");
			const auto euler = b.orientation_euler_degrees();
			append_format(text, "    [%llu] id=%u name=%.*s en=%s src=%s m=%.9g r=%.9g pos=(%.9g,%.9g,%.9g) vel=(%.4g,%.4g,%.4g) spd=%.6g q=%.3g\n", static_cast<unsigned long long>(i), b.id, static_cast<int>(name.size()), name.data(), b.enabled ? "yes" : "no", b.is_spacetime_source ? "yes" : "no", b.mass, b.radius, b.position[0], b.position[1], b.position[2], b.velocity[0], b.velocity[1], b.velocity[2], b.speed(), b.charge);
			append_format(text, "      phys: spin=(%.3g,%.3g,%.3g) j2=%.3g j3=%.3g j4=%.3g integ=%.3f T=%.1fK cp=%.3g elast=%.3g comp='%s'\n", b.spin[0], b.spin[1], b.spin[2], b.j2, b.j3, b.j4, b.integrity, b.temperature, b.heat_capacity, b.elasticity, b.composition.data());
			append_format(text, "      vis: preset=%u geom=%u tex=%u earth(var=%u,q=%u,soft=%.3f) atmo(mode=%u,thick=%.3g) emit=%.3g rot3d=%.3g ypr=(%.1f,%.1f,%.1f)\n", static_cast<unsigned>(b.preset_3d), static_cast<unsigned>(b.geometry_model), static_cast<unsigned>(b.surface_texture_mode), static_cast<unsigned>(b.earth_map_variant), static_cast<unsigned>(b.earth_map_quality), static_cast<double>(b.earth_terminator_softness), static_cast<unsigned>(b.atmosphere_mode), static_cast<double>(b.atmosphere_thickness), static_cast<double>(b.emission_intensity), static_cast<double>(b.rotation_speed_3d), static_cast<double>(euler[0]), static_cast<double>(euler[1]), static_cast<double>(euler[2]));

			if (b.is_spacetime_source || b.accretion_disk.enabled) {
				append_format(text, "      disk: en=%s r=[%.3g,%.3g] T=[%.1f,%.1f]K br=%.3g op=%.3g beam=%.3g\n", b.accretion_disk.enabled ? "on" : "off", static_cast<double>(b.accretion_disk.inner_radius_scale), static_cast<double>(b.accretion_disk.outer_radius_mass_units), static_cast<double>(b.accretion_disk.floor_temperature_k), static_cast<double>(b.accretion_disk.peak_temperature_k), static_cast<double>(b.accretion_disk.brightness), static_cast<double>(b.accretion_disk.opacity_scale), static_cast<double>(b.accretion_disk.extra_beaming_exponent));
			}

			const auto layers = orchestrator.surface_layers().get(b.id);
			if (layers.count > 0U) {
				append_format(text, "      layers (%u):", layers.count);
				for (uint32_t li = 0; li < layers.count; ++li) {
					const auto& l = layers.layers[li];
					append_format(text, " [%u:en=%u,pat=%u,bl=%u,op=%.2f]", li, l.enabled ? 1U : 0U, static_cast<unsigned>(l.pattern), static_cast<unsigned>(l.blend), static_cast<double>(l.opacity));
				}
				text += '\n';
			}

			const auto em = orchestrator.body_emissions().get(b.id);
			if (em.illuminates_others || em.color_mode != 0U || std::abs(em.self_glow_multiplier - 1.0f) > 1e-4f) {
				append_format(text, "      emission: mode=%u glow=%.2f falloff=%.2f range=%.3g illum=%s\n", em.color_mode, static_cast<double>(em.self_glow_multiplier), static_cast<double>(em.falloff_exponent), static_cast<double>(em.max_range), em.illuminates_others ? "yes" : "no");
			}

			const auto ext = orchestrator.extended_physics().get(b.id);
			if (ext.atmosphere.detail_level != Render::AtmosphereDetailLevel::SimpleRim || ext.internal_structure.enabled || ext.thermal_inertia.enabled || ext.tidal_geothermal.enabled) {
				append_format(text, "      ext_phys: atmo_det=%u(prof=%u,h_s=%.3g,n0=%.5g) int_struct=%s(k2=%.3f,Q=%.1f,moi=%.3f) therm=%s(in=%.2f,lag=%.3f) tide=%s(P=%.3g,dT=%.1fK)\n", static_cast<unsigned>(ext.atmosphere.detail_level), static_cast<unsigned>(ext.atmosphere.profile_type), static_cast<double>(ext.atmosphere.scale_height), static_cast<double>(ext.atmosphere.refractive_index_n0), ext.internal_structure.enabled ? "on" : "off", ext.cached_metrics.tidal_love_number_k2, ext.cached_metrics.tidal_quality_factor_q, ext.cached_metrics.moment_of_inertia_factor, ext.thermal_inertia.enabled ? "on" : "off", ext.thermal_inertia.thermal_inertia, ext.computed_phase_lag_rad, ext.tidal_geothermal.enabled ? "on" : "off", ext.computed_tidal_heating, ext.applied_tidal_temperature_delta_k);
			}
		}
		if (bodies.size() > listed) {
			append_format(text, "    ... %llu more bodies\n", static_cast<unsigned long long>(bodies.size() - listed));
		}
	}

public:
	static constexpr size_t kMaximumBodyLines = 40;

	template <size_t Capacity>
	[[nodiscard]] static std::string describe(const SimulationOrchestrator<Capacity>& orchestrator) {
		std::string text;
		text.reserve(32768);
		append_core_and_metric(text, orchestrator);
		append_camera_and_render(text, orchestrator);
		append_lighting_and_sky(text, orchestrator);
		append_disk_jet_dm_cosmology(text, orchestrator);
		append_constants_units_and_interactions(text, orchestrator);
		append_bodies_catalog(text, orchestrator);
		return text;
	}

	template <size_t Capacity>
	static void publish(const SimulationOrchestrator<Capacity>& orchestrator) {
		Core::Diagnostics::publish_scene_snapshot(describe(orchestrator));
	}
};

}
