const float PI_F = 3.14159265358979323846f;
const float TWO_PI_F = 6.28318530717958647692f;

struct DiskProfile {
	float enabled;
	float inner_radius_scale;
	float outer_radius_mass_units;
	float peak_temperature_k;
	float floor_temperature_k;
	float temperature_exponent;
	float zero_torque_strength;
	float extra_beaming_exponent;
	float brightness;
	float color_saturation;
	float tint_strength;
	float opacity_scale;
	float tint_r;
	float tint_g;
	float tint_b;
	float rotation_speed_scale;
	float ring_amplitude;
	float ring_frequency;
	float ring_sharpness;
	float spiral_arm_count;
	float spiral_pitch;
	float spiral_amplitude;
	float turbulence_amplitude;
	float turbulence_scale;
	float turbulence_octaves;
	float radial_stretch;
	float grain_amplitude;
	float grain_scale;
	float reference_luminance;
	float noise_seed;
	float temperature_normalization;
	float edge_softness;
};

struct HydroDiskProfile {
	uint model;
	float accretion_rate_scale;
	float torus_inner_radius;
	float torus_center_radius;
	float adiabatic_index;
	float optical_depth_scale;
	float sampling_density;
	uint flags;
	float specific_angular_momentum;
	float potential_inner;
	float max_enthalpy;
	float inner_bound;
	float outer_bound;
	float flux_peak;
	float rate_factor;
	float reserved;
};

struct JetProfile {
	float enabled;
	float geometry;
	float field_line_index;
	float horizon_field_tesla;
	float magnetization;
	float magnetization_index;
	float angular_velocity_law;
	float angular_velocity_fraction;
	float fixed_angular_velocity;
	float angular_velocity_variation;
	float toroidal_field_scale;
	float rotation_coupling;
	float mass;
	float spin;
	float horizon_radius;
	float horizon_angular_velocity;
	float inner_radius;
	float outer_radius;
	float footpoint_edge;
	float footpoint_softness;
	float lorentz_inner;
	float lorentz_max;
	float acceleration_radius;
	float acceleration_index;
	float doppler_enabled;
	float redshift_enabled;
	float emission_model;
	float power_law_index;
	float gamma_min;
	float non_thermal_fraction;
	float electron_temperature_k;
	float temperature_index;
	float observing_frequency_hz;
	float meters_per_unit;
	float log_emissivity_constant;
	float log_absorptivity_constant;
	float faraday_constant;
	float polarization_fraction;
	float polarization_coherence;
	float absorption_scale;
	float faraday_scale;
	float log_reference_intensity;
	float brightness;
	float tint_r;
	float tint_g;
	float tint_b;
	float display_mode;
	float sampling_density;
	float max_samples;
	float electron_density_constant;
};

struct DarkMatterHalo {
	uint profile;
	uint flags;
	float position_x;
	float position_y;
	float position_z;
	float mass_norm;
	float scale_radius;
	float shape;
	float softening;
	float truncation_radius;
	float axis_ratio_y;
	float axis_ratio_z;
	float basis[9];
	float lens_scale;
	float visual_gain;
	float tint_r;
	float tint_g;
	float tint_b;
	float shape_aux;
	float reserved0;
};

struct DarkMatterField {
	uint halo_count;
	uint flags;
	float lensing_strength;
	float visual_intensity;
	float step_fraction;
	float visual_mode;
	float reserved1;
	float reserved2;
	DarkMatterHalo halos[64];
};

struct CosmologyProfile {
	uint table_size;
	float table_log_a_min;
	float table_log_a_max;
	float hubble0;
	float ltb_hubble0;
	float ltb_void_radius;
	float ltb_void_width;
	float ltb_omega_inner;
	float ltb_omega_outer;
	float ltb_present_time;
	float evaporation_rate;
	float reserved;
	float log_hubble[192];
};

struct PixelOutput {
	vec4 rgba;
	float redshift;
	float affine_parameter;
	uint status_flags;
	uint iterations_used;
};

struct SurfaceLayer {
	vec4 color;
	vec4 params_a;
	vec4 params_b;
	uvec4 ids_a;
	uvec4 ids_b;
};

#ifdef RELATIVISTIC_NATIVE_FP64

const double PI_D = 3.14159265358979323846;

struct GpuSkyProfile {
	uint enabled;
	uint seed;
	uint stars_enabled;
	uint star_profile_model;
	uint star_placement_model;
	uint star_size_distribution;
	uint star_luminosity_distribution;
	uint star_spike_count;
	uint nebula_enabled;
	uint nebula_octaves;
	uint nebula_layer_count;
	uint clusters_enabled;
	uint cluster_placement_model;
	uint cluster_size_distribution;
	uint cluster_stars_enabled;
	uint cluster_member_count;
	uint cluster_star_profile_model;
	uint cluster_inherit_star_profile;
	uint dust_enabled;
	uint dust_fractal_octaves;
	uint galaxies_enabled;
	uint galaxy_size_distribution;
	uint galaxy_morphology_model;
	uint quasar_enabled;
	uint pulsar_enabled;
	uint snr_enabled;
	uint grid_enabled;
	uint grid_cell_fill_mode;
	uint grid_cell_color_count;
	uint grid_subdivisions;
	uint grid_show_polar_caps;
	uint grid_show_equator;
	uint grid_show_meridians;
	uint grid_show_ticks;
	uint dynamic_motion;
	uint dynamic_rotation;
	uint adaptive_fov_quality;
	uint max_star_octaves;
	uint pad_u0;
	uint pad_u1;

	double master_intensity;
	double quality_factor;
	double star_quality_factor;
	double nebula_quality_factor;
	double cluster_quality_factor;
	double dust_quality_factor;
	double quasar_quality_factor;
	double pulsar_quality_factor;
	double snr_quality_factor;

	double adaptive_fov_reference;
	double adaptive_fov_sensitivity;
	double time_seconds;
	double motion_speed;
	double rotation_rate_deg_s;

	double star_density;
	double star_brightness;
	double star_size_scale;
	double star_size_min;
	double star_size_max;
	double star_size_param;
	double star_luminosity_param;
	double star_color_variation;
	double star_temperature_bias;
	double star_brightness_variation;
	double star_scintillation;
	double star_magnitude_limit;

	double star_profile_param;
	double star_profile_param2;
	double star_spike_length;
	double star_spike_intensity;
	double star_spike_angle_deg;
	double star_profile_softness;
	double star_dirac_concentration;
	double star_bloom_radius;
	double star_bloom_intensity;
	double star_galactic_concentration;

	double nebula_intensity;
	double nebula_roughness;
	double nebula_frequency;
	double nebula_plane_thickness;
	double nebula_plane_falloff;
	double nebula_asymmetry;
	double nebula_absorption_density;
	double nebula_layer_spread;
	double nebula_core_glow;
	double nebula_curl_strength;
	double nebula_color_separation;
	double nebula_ionization_glow;
	double nebula_gas_contrast;

	double cluster_density;
	double cluster_brightness;
	double cluster_size_scale;
	double cluster_size_min;
	double cluster_size_max;
	double cluster_concentration;
	double cluster_star_density_boost;
	double cluster_halo_radius;
	double cluster_plane_scale_height;
	double cluster_member_size;
	double cluster_member_brightness;
	double cluster_halo_intensity;
	double cluster_spread_factor;

	double dust_density;
	double dust_intensity;
	double dust_scale;
	double dust_absorption_ratio;
	double dust_contrast;

	double galaxy_density;
	double galaxy_brightness;
	double galaxy_size_scale;
	double galaxy_size_min;
	double galaxy_size_max;
	double galaxy_size_param;
	double galaxy_spiral_arms;
	double galaxy_pitch_angle;
	double galaxy_core_ratio;
	double galaxy_ellipticity_variance;
	double galaxy_bar_strength;
	double galaxy_dust_lane_opacity;
	double galaxy_clumpiness;
	double galaxy_disk_thickness;
	double galaxy_inclination_variance;
	double galaxy_bulge_sersic_index;
	double galaxy_weight_grand_design;
	double galaxy_weight_flocculent;
	double galaxy_weight_barred;
	double galaxy_weight_elliptical;
	double galaxy_weight_lenticular;
	double galaxy_weight_ring;

	double quasar_density;
	double quasar_brightness;
	double quasar_core_size;
	double quasar_jet_length;
	double quasar_jet_intensity;
	double quasar_jet_opening_angle_deg;
	double quasar_jet_lorentz_factor;
	double quasar_accretion_disk_glow;
	double quasar_precession_angle_deg;

	double pulsar_density;
	double pulsar_brightness;
	double pulsar_pulse_rate;
	double pulsar_pulse_duty;
	double pulsar_beam_width_deg;
	double pulsar_magnetic_tilt_deg;
	double pulsar_wind_nebula_scale;
	double pulsar_wind_nebula_intensity;
	double pulsar_frequency_spread;

	double snr_density;
	double snr_brightness;
	double snr_shell_thickness;
	double snr_expansion_age;
	double snr_size;
	double snr_asymmetry;
	double snr_filament_scale;
	double snr_interior_glow;
	double snr_color_variation;
	double snr_morphology_variety;

	double grid_opacity;
	double grid_line_width;
	double grid_spacing_deg;
	double grid_glow;
	double grid_tick_interval_deg;
	double grid_tick_length;
	double grid_tick_width;
	double grid_cell_opacity;
	double grid_equator_width;
	double grid_equator_opacity;
	double grid_polar_width;
	double grid_polar_opacity;
	double grid_meridian_width;
	double grid_meridian_opacity;
	double grid_major_width;
	double grid_minor_width;

	double hue_shift_deg;
	double saturation;
	double orientation_yaw_deg;
	double orientation_pitch_deg;
	double orientation_roll_deg;
	double grid_orientation_yaw_deg;
	double grid_orientation_pitch_deg;
	double grid_orientation_roll_deg;
	double pad_d0;

	float nebula_plane_normal[3];
	float pad1;
	float nebula_asymmetry_dir[3];
	float pad2;
	float nebula_emission_color[3];
	float pad3;
	float nebula_secondary_color[3];
	float pad4;
	float nebula_tertiary_color[3];
	float pad5;
	float cluster_core_tint[3];
	float pad6;
	float dust_tint[3];
	float pad7;
	float grid_major_color[3];
	float pad8;
	float grid_minor_color[3];
	float pad9;
	float background_color[3];
	float pad10;

	float grid_equator_color[3];
	float pad11;
	float grid_polar_color[3];
	float pad12;
	float grid_meridian_color[3];
	float pad13;
	float grid_tick_color[3];
	float pad14;
	float snr_shell_color[3];
	float pad_snr1;
	float snr_interior_color[3];
	float pad_snr2;
	vec4 grid_cell_colors[16];
};

layout(scalar, binding = 0) uniform CameraParams {
	dvec4 observer_position;
	dvec4 tetrad_e0;
	dvec4 tetrad_e1;
	dvec4 tetrad_e2;
	dvec4 tetrad_e3;

	double field_of_view_rad;
	double metric_mass;
	double metric_spin;
	double metric_charge;

	double speed_of_light;
	double gravitational_constant;
	double initial_step_size;
	double min_step_size;

	double max_step_size;
	double horizon_radius;
	double escape_radius;
	double cosmological_lambda;

	double wormhole_throat;
	double warp_velocity;
	double camera_exposure;
	double warp_bubble_radius;
	double warp_wall_sharpness;
	double wormhole_tidal_potential;
	double teves_critical_acceleration;
	double quantum_gamma0;
	double quantum_alpha_loop;
	double quantum_chi_anom;
	double quantum_l_planck;

	double lod_distance_threshold;

	double sky_rotation_rad;
	double sky_hue_shift_rad;
	double sky_saturation;
	double sky_star_density;
	double sky_star_brightness;
	double sky_nebula_intensity;
	double sky_grid_opacity;
	double sky_background_r;
	double sky_background_g;
	double sky_background_b;
	double sky_star_brightness_variation;
	double sky_star_size_variation;
	double sky_star_color_variation;
	double sky_star_temperature_bias;

	double sky_galaxy_density;
	double sky_galaxy_brightness;
	double sky_galaxy_size_scale;
	double sky_dust_density;
	double sky_dust_intensity;
	double sky_dust_scale;
	double sky_cluster_density;
	double sky_cluster_brightness;
	double sky_cluster_size_scale;

	double space_skip_radius_scale;
	double pole_guard_precision_scale;
	double far_field_step_scale;
	double time;
	double body_atmosphere_global_intensity;

	double disk_temperature_scale_k;
	double disk_temperature_floor_k;
	double disk_doppler_beaming_exponent;
	double disk_color_saturation;

	double step_size_factor;

	uint screen_width;
	uint screen_height;
	uint metric_type;
	uint precision_mode;

	uint tonemapping_mode;

	uint max_integration_steps;
	uint render_flags;
	uint projection_mode;
	uint interlace_mode;

	uint lod_reduced_steps;
	uint interlace_phase;

	uint sky_procedural_seed;
	uint sky_background_source;
	uint sky_panorama_id;
	uint sky_panorama_quality;
	uint sky_panorama_width;
	uint sky_panorama_height;

	uint body_render_lod_pixel_threshold;
	uint body_render_low_power_mode;
	uint body_count;
	uint body_noise_octaves;
	uint body_render_point_pixel_threshold;

	uint dispatch_row_offset;
	uint dispatch_row_count;

	uint earth_day_width;
	uint earth_night_width;

	uint light_source_mode;
	uint light_attenuation_mode;
	uint light_source_body_id;
	uint body_emission_lighting_enabled;
	uint body_lighting_detail;
	uint body_shadow_caster_limit;
	uint body_emission_source_limit;

	float light_intensity;
	float light_color_r;
	float light_color_g;
	float light_color_b;
	float light_ambient;
	float light_terminator_softness;
	float light_specular_scale;
	float light_direction_x;
	float light_direction_y;
	float light_direction_z;
	float light_position_x;
	float light_position_y;
	float light_position_z;
	float light_reference_distance;
	float body_emission_lighting_gain;
	float body_emission_lighting_reference_distance;

	DiskProfile primary_disk;
	HydroDiskProfile hydro_disk;
	JetProfile jet;
	DarkMatterField dark_matter;
	CosmologyProfile cosmology;
	dvec4 observer_boost;
	uint tile_origin_x;
	uint tile_origin_y;
	uint tile_extent_x;
	uint tile_extent_y;
	GpuSkyProfile sky;
} pc;

struct GpuBody {
	dvec2 position_xy;
	dvec2 position_zw;
	dvec2 velocity_xy;
	dvec2 velocity_zw;
	dvec2 color_primary_xy;
	dvec2 color_primary_zw;
	dvec2 color_secondary_xy;
	dvec2 color_secondary_zw;
	dvec2 atmosphere_color_xy;
	dvec2 atmosphere_color_zw;
	double radius;
	double mass;
	double charge;
	double temperature;
	double noise_scale;
	double noise_roughness;
	double atmosphere_thickness;
	double specular_roughness;
	double emission_intensity;
	double rotation_speed;
	double oblateness_ratio;
	double spin_parameter;
	uint body_id;
	uint geometry_model;
	uint surface_texture_mode;
	uint atmosphere_mode;
	uint preset_3d;
	uint earth_map_variant;
	double color_tertiary_r;
	double color_tertiary_g;
	double color_tertiary_b;
	double texture_detail_scale;
	double polar_cap_strength;
	double ring_system_enabled;
	double night_side_light_intensity;
	double spin_axis_x;
	double spin_axis_y;
	double spin_axis_z;
	double spin_axis_reserved;
	double orientation_w;
	double orientation_x;
	double orientation_y;
	double orientation_z;
	uint surface_layer_count;
	uint earth_map_quality;
	float earth_terminator_softness;
	uint layer_pad2;
	SurfaceLayer surface_layers[16];
	DiskProfile disk;
	float emission_color_r;
	float emission_color_g;
	float emission_color_b;
	float emission_self_glow;
	float emission_falloff;
	float emission_range;
	uint emission_color_mode;
	uint emission_illuminates_others;
	uint atmosphere_detail_level;
	uint atmosphere_profile_type;
	float atmosphere_scale_height;
	float atmosphere_surface_density;
	float atmosphere_refractive_index_n0;
	float atmosphere_rayleigh_r;
	float atmosphere_rayleigh_g;
	float atmosphere_rayleigh_b;
	float atmosphere_mie_density;
	float atmosphere_mie_anisotropy;
	float atmosphere_absorption_r;
	float atmosphere_absorption_g;
	float atmosphere_absorption_b;
	float atmosphere_adiabatic_index;
	float thermal_inertia;
	float surface_conductivity;
	float thermal_phase_lag_rad;
	float night_heat_retention;
	float tidal_love_k2;
	float tidal_rigidity;
	float tidal_heating_power;
	float geothermal_fissure_glow;
	float geothermal_fissure_scale;
	float moment_of_inertia_factor;
};

#define SKY_F(x) float(x)
#define BODY_F(x) float(x)
#define BODY_VEC3(v_xy, v_zw) vec3(float((v_xy).x), float((v_xy).y), float((v_zw).x))
#define BODY_VEC4(v_xy, v_zw) vec4(float((v_xy).x), float((v_xy).y), float((v_zw).x), float((v_zw).y))

#else

float f64(uvec2 v) {
	if ((v.y & 0x7FFFFFFFu) == 0u && v.x == 0u) return 0.0;
	int exp_val = int((v.y >> 20u) & 0x7FFu) - 1023;
	if (exp_val == 1024) return (v.y & 0x80000000u) != 0u ? -3.4e38 : 3.4e38;
	int exp32 = exp_val + 127;
	if (exp32 <= 0) return 0.0;
	if (exp32 >= 255) return (v.y & 0x80000000u) != 0u ? -3.4e38 : 3.4e38;
	uint mant = ((v.y & 0x000FFFFFu) << 3u) | (v.x >> 29u);
	return uintBitsToFloat((v.y & 0x80000000u) | (uint(exp32) << 23u) | mant);
}

struct GpuSkyProfile {
	uint enabled;
	uint seed;
	uint stars_enabled;
	uint star_profile_model;
	uint star_placement_model;
	uint star_size_distribution;
	uint star_luminosity_distribution;
	uint star_spike_count;
	uint nebula_enabled;
	uint nebula_octaves;
	uint nebula_layer_count;
	uint clusters_enabled;
	uint cluster_placement_model;
	uint cluster_size_distribution;
	uint cluster_stars_enabled;
	uint cluster_member_count;
	uint cluster_star_profile_model;
	uint cluster_inherit_star_profile;
	uint dust_enabled;
	uint dust_fractal_octaves;
	uint galaxies_enabled;
	uint galaxy_size_distribution;
	uint galaxy_morphology_model;
	uint quasar_enabled;
	uint pulsar_enabled;
	uint snr_enabled;
	uint grid_enabled;
	uint grid_cell_fill_mode;
	uint grid_cell_color_count;
	uint grid_subdivisions;
	uint grid_show_polar_caps;
	uint grid_show_equator;
	uint grid_show_meridians;
	uint grid_show_ticks;
	uint dynamic_motion;
	uint dynamic_rotation;
	uint adaptive_fov_quality;
	uint max_star_octaves;
	uint pad_u0;
	uint pad_u1;

	uvec2 master_intensity;
	uvec2 quality_factor;
	uvec2 star_quality_factor;
	uvec2 nebula_quality_factor;
	uvec2 cluster_quality_factor;
	uvec2 dust_quality_factor;
	uvec2 quasar_quality_factor;
	uvec2 pulsar_quality_factor;
	uvec2 snr_quality_factor;

	uvec2 adaptive_fov_reference;
	uvec2 adaptive_fov_sensitivity;
	uvec2 time_seconds;
	uvec2 motion_speed;
	uvec2 rotation_rate_deg_s;

	uvec2 star_density;
	uvec2 star_brightness;
	uvec2 star_size_scale;
	uvec2 star_size_min;
	uvec2 star_size_max;
	uvec2 star_size_param;
	uvec2 star_luminosity_param;
	uvec2 star_color_variation;
	uvec2 star_temperature_bias;
	uvec2 star_brightness_variation;
	uvec2 star_scintillation;
	uvec2 star_magnitude_limit;

	uvec2 star_profile_param;
	uvec2 star_profile_param2;
	uvec2 star_spike_length;
	uvec2 star_spike_intensity;
	uvec2 star_spike_angle_deg;
	uvec2 star_profile_softness;
	uvec2 star_dirac_concentration;
	uvec2 star_bloom_radius;
	uvec2 star_bloom_intensity;
	uvec2 star_galactic_concentration;

	uvec2 nebula_intensity;
	uvec2 nebula_roughness;
	uvec2 nebula_frequency;
	uvec2 nebula_plane_thickness;
	uvec2 nebula_plane_falloff;
	uvec2 nebula_asymmetry;
	uvec2 nebula_absorption_density;
	uvec2 nebula_layer_spread;
	uvec2 nebula_core_glow;
	uvec2 nebula_curl_strength;
	uvec2 nebula_color_separation;
	uvec2 nebula_ionization_glow;
	uvec2 nebula_gas_contrast;

	uvec2 cluster_density;
	uvec2 cluster_brightness;
	uvec2 cluster_size_scale;
	uvec2 cluster_size_min;
	uvec2 cluster_size_max;
	uvec2 cluster_concentration;
	uvec2 cluster_star_density_boost;
	uvec2 cluster_halo_radius;
	uvec2 cluster_plane_scale_height;
	uvec2 cluster_member_size;
	uvec2 cluster_member_brightness;
	uvec2 cluster_halo_intensity;
	uvec2 cluster_spread_factor;

	uvec2 dust_density;
	uvec2 dust_intensity;
	uvec2 dust_scale;
	uvec2 dust_absorption_ratio;
	uvec2 dust_contrast;

	uvec2 galaxy_density;
	uvec2 galaxy_brightness;
	uvec2 galaxy_size_scale;
	uvec2 galaxy_size_min;
	uvec2 galaxy_size_max;
	uvec2 galaxy_size_param;
	uvec2 galaxy_spiral_arms;
	uvec2 galaxy_pitch_angle;
	uvec2 galaxy_core_ratio;
	uvec2 galaxy_ellipticity_variance;
	uvec2 galaxy_bar_strength;
	uvec2 galaxy_dust_lane_opacity;
	uvec2 galaxy_clumpiness;
	uvec2 galaxy_disk_thickness;
	uvec2 galaxy_inclination_variance;
	uvec2 galaxy_bulge_sersic_index;
	uvec2 galaxy_weight_grand_design;
	uvec2 galaxy_weight_flocculent;
	uvec2 galaxy_weight_barred;
	uvec2 galaxy_weight_elliptical;
	uvec2 galaxy_weight_lenticular;
	uvec2 galaxy_weight_ring;

	uvec2 quasar_density;
	uvec2 quasar_brightness;
	uvec2 quasar_core_size;
	uvec2 quasar_jet_length;
	uvec2 quasar_jet_intensity;
	uvec2 quasar_jet_opening_angle_deg;
	uvec2 quasar_jet_lorentz_factor;
	uvec2 quasar_accretion_disk_glow;
	uvec2 quasar_precession_angle_deg;

	uvec2 pulsar_density;
	uvec2 pulsar_brightness;
	uvec2 pulsar_pulse_rate;
	uvec2 pulsar_pulse_duty;
	uvec2 pulsar_beam_width_deg;
	uvec2 pulsar_magnetic_tilt_deg;
	uvec2 pulsar_wind_nebula_scale;
	uvec2 pulsar_wind_nebula_intensity;
	uvec2 pulsar_frequency_spread;

	uvec2 snr_density;
	uvec2 snr_brightness;
	uvec2 snr_shell_thickness;
	uvec2 snr_expansion_age;
	uvec2 snr_size;
	uvec2 snr_asymmetry;
	uvec2 snr_filament_scale;
	uvec2 snr_interior_glow;
	uvec2 snr_color_variation;
	uvec2 snr_morphology_variety;

	uvec2 grid_opacity;
	uvec2 grid_line_width;
	uvec2 grid_spacing_deg;
	uvec2 grid_glow;
	uvec2 grid_tick_interval_deg;
	uvec2 grid_tick_length;
	uvec2 grid_tick_width;
	uvec2 grid_cell_opacity;
	uvec2 grid_equator_width;
	uvec2 grid_equator_opacity;
	uvec2 grid_polar_width;
	uvec2 grid_polar_opacity;
	uvec2 grid_meridian_width;
	uvec2 grid_meridian_opacity;
	uvec2 grid_major_width;
	uvec2 grid_minor_width;

	uvec2 hue_shift_deg;
	uvec2 saturation;
	uvec2 orientation_yaw_deg;
	uvec2 orientation_pitch_deg;
	uvec2 orientation_roll_deg;
	uvec2 grid_orientation_yaw_deg;
	uvec2 grid_orientation_pitch_deg;
	uvec2 grid_orientation_roll_deg;
	uvec2 pad_d0;

	float nebula_plane_normal[3];
	float pad1;
	float nebula_asymmetry_dir[3];
	float pad2;
	float nebula_emission_color[3];
	float pad3;
	float nebula_secondary_color[3];
	float pad4;
	float nebula_tertiary_color[3];
	float pad5;
	float cluster_core_tint[3];
	float pad6;
	float dust_tint[3];
	float pad7;
	float grid_major_color[3];
	float pad8;
	float grid_minor_color[3];
	float pad9;
	float background_color[3];
	float pad10;

	float grid_equator_color[3];
	float pad11;
	float grid_polar_color[3];
	float pad12;
	float grid_meridian_color[3];
	float pad13;
	float grid_tick_color[3];
	float pad14;
	float snr_shell_color[3];
	float pad_snr1;
	float snr_interior_color[3];
	float pad_snr2;
	vec4 grid_cell_colors[16];
};

layout(scalar, binding = 0) uniform CameraParams {
	uvec4 observer_position_xy;
	uvec4 observer_position_zw;
	uvec4 tetrad_e0_xy;
	uvec4 tetrad_e0_zw;
	uvec4 tetrad_e1_xy;
	uvec4 tetrad_e1_zw;
	uvec4 tetrad_e2_xy;
	uvec4 tetrad_e2_zw;
	uvec4 tetrad_e3_xy;
	uvec4 tetrad_e3_zw;

	uvec2 field_of_view_rad;
	uvec2 metric_mass;
	uvec2 metric_spin;
	uvec2 metric_charge;

	uvec2 speed_of_light;
	uvec2 gravitational_constant;
	uvec2 initial_step_size;
	uvec2 min_step_size;

	uvec2 max_step_size;
	uvec2 horizon_radius;
	uvec2 escape_radius;
	uvec2 cosmological_lambda;

	uvec2 wormhole_throat;
	uvec2 warp_velocity;
	uvec2 camera_exposure;
	uvec2 warp_bubble_radius;
	uvec2 warp_wall_sharpness;
	uvec2 wormhole_tidal_potential;
	uvec2 teves_critical_acceleration;
	uvec2 quantum_gamma0;
	uvec2 quantum_alpha_loop;
	uvec2 quantum_chi_anom;
	uvec2 quantum_l_planck;

	uvec2 lod_distance_threshold;

	uvec2 sky_rotation_rad;
	uvec2 sky_hue_shift_rad;
	uvec2 sky_saturation;
	uvec2 sky_star_density;
	uvec2 sky_star_brightness;
	uvec2 sky_nebula_intensity;
	uvec2 sky_grid_opacity;
	uvec2 sky_background_r;
	uvec2 sky_background_g;
	uvec2 sky_background_b;
	uvec2 sky_star_brightness_variation;
	uvec2 sky_star_size_variation;
	uvec2 sky_star_color_variation;
	uvec2 sky_star_temperature_bias;

	uvec2 sky_galaxy_density;
	uvec2 sky_galaxy_brightness;
	uvec2 sky_galaxy_size_scale;
	uvec2 sky_dust_density;
	uvec2 sky_dust_intensity;
	uvec2 sky_dust_scale;
	uvec2 sky_cluster_density;
	uvec2 sky_cluster_brightness;
	uvec2 sky_cluster_size_scale;

	uvec2 space_skip_radius_scale;
	uvec2 pole_guard_precision_scale;
	uvec2 far_field_step_scale;
	uvec2 time;
	uvec2 body_atmosphere_global_intensity;

	uvec2 disk_temperature_scale_k;
	uvec2 disk_temperature_floor_k;
	uvec2 disk_doppler_beaming_exponent;
	uvec2 disk_color_saturation;

	uvec2 step_size_factor;

	uint screen_width;
	uint screen_height;
	uint metric_type;
	uint precision_mode;

	uint tonemapping_mode;

	uint max_integration_steps;
	uint render_flags;
	uint projection_mode;
	uint interlace_mode;

	uint lod_reduced_steps;
	uint interlace_phase;

	uint sky_procedural_seed;
	uint sky_background_source;
	uint sky_panorama_id;
	uint sky_panorama_quality;
	uint sky_panorama_width;
	uint sky_panorama_height;

	uint body_render_lod_pixel_threshold;
	uint body_render_low_power_mode;
	uint body_count;
	uint body_noise_octaves;
	uint body_render_point_pixel_threshold;

	uint dispatch_row_offset;
	uint dispatch_row_count;

	uint earth_day_width;
	uint earth_night_width;

	uint light_source_mode;
	uint light_attenuation_mode;
	uint light_source_body_id;
	uint body_emission_lighting_enabled;
	uint body_lighting_detail;
	uint body_shadow_caster_limit;
	uint body_emission_source_limit;

	float light_intensity;
	float light_color_r;
	float light_color_g;
	float light_color_b;
	float light_ambient;
	float light_terminator_softness;
	float light_specular_scale;
	float light_direction_x;
	float light_direction_y;
	float light_direction_z;
	float light_position_x;
	float light_position_y;
	float light_position_z;
	float light_reference_distance;
	float body_emission_lighting_gain;
	float body_emission_lighting_reference_distance;

	DiskProfile primary_disk;
	HydroDiskProfile hydro_disk;
	JetProfile jet;
	DarkMatterField dark_matter;
	CosmologyProfile cosmology;
	uvec4 observer_boost_xy;
	uvec4 observer_boost_zw;
	uint tile_origin_x;
	uint tile_origin_y;
	uint tile_extent_x;
	uint tile_extent_y;
	GpuSkyProfile sky;
} pc;

struct GpuBody {
	uvec4 position_xy;
	uvec4 position_zw;
	uvec4 velocity_xy;
	uvec4 velocity_zw;
	uvec4 color_primary_xy;
	uvec4 color_primary_zw;
	uvec4 color_secondary_xy;
	uvec4 color_secondary_zw;
	uvec4 atmosphere_color_xy;
	uvec4 atmosphere_color_zw;
	uvec2 radius;
	uvec2 mass;
	uvec2 charge;
	uvec2 temperature;
	uvec2 noise_scale;
	uvec2 noise_roughness;
	uvec2 atmosphere_thickness;
	uvec2 specular_roughness;
	uvec2 emission_intensity;
	uvec2 rotation_speed;
	uvec2 oblateness_ratio;
	uvec2 spin_parameter;
	uint body_id;
	uint geometry_model;
	uint surface_texture_mode;
	uint atmosphere_mode;
	uint preset_3d;
	uint earth_map_variant;
	uvec2 color_tertiary_r;
	uvec2 color_tertiary_g;
	uvec2 color_tertiary_b;
	uvec2 texture_detail_scale;
	uvec2 polar_cap_strength;
	uvec2 ring_system_enabled;
	uvec2 night_side_light_intensity;
	uvec2 spin_axis_x;
	uvec2 spin_axis_y;
	uvec2 spin_axis_z;
	uvec2 spin_axis_reserved;
	uvec2 orientation_w;
	uvec2 orientation_x;
	uvec2 orientation_y;
	uvec2 orientation_z;
	uint surface_layer_count;
	uint earth_map_quality;
	float earth_terminator_softness;
	uint layer_pad2;
	SurfaceLayer surface_layers[16];
	DiskProfile disk;
	float emission_color_r;
	float emission_color_g;
	float emission_color_b;
	float emission_self_glow;
	float emission_falloff;
	float emission_range;
	uint emission_color_mode;
	uint emission_illuminates_others;
	uint atmosphere_detail_level;
	uint atmosphere_profile_type;
	float atmosphere_scale_height;
	float atmosphere_surface_density;
	float atmosphere_refractive_index_n0;
	float atmosphere_rayleigh_r;
	float atmosphere_rayleigh_g;
	float atmosphere_rayleigh_b;
	float atmosphere_mie_density;
	float atmosphere_mie_anisotropy;
	float atmosphere_absorption_r;
	float atmosphere_absorption_g;
	float atmosphere_absorption_b;
	float atmosphere_adiabatic_index;
	float thermal_inertia;
	float surface_conductivity;
	float thermal_phase_lag_rad;
	float night_heat_retention;
	float tidal_love_k2;
	float tidal_rigidity;
	float tidal_heating_power;
	float geothermal_fissure_glow;
	float geothermal_fissure_scale;
	float moment_of_inertia_factor;
};

#define SKY_F(x) f64(x)
#define BODY_F(x) f64(x)
#define BODY_VEC3(v_xy, v_zw) vec3(f64((v_xy).xy), f64((v_xy).zw), f64((v_zw).xy))
#define BODY_VEC4(v_xy, v_zw) vec4(f64((v_xy).xy), f64((v_xy).zw), f64((v_zw).xy), f64((v_zw).zw))

#endif

layout(std430, binding = 1) buffer OutputBuffer {
	PixelOutput pixels[];
};

layout(std430, binding = 2) readonly buffer BodyBuffer {
	GpuBody bodies[];
};

layout(binding = 3) uniform sampler2D panorama_sampler;
layout(binding = 5) uniform sampler2D celestial_samplers[15];

layout(std430, binding = 4) buffer PersistentWorkQueue {
	uint persistent_next_pixel_index;
};
