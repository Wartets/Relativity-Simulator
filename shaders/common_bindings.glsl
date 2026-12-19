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

struct GpuBodyColorStop {
	vec4 color;
	float weight;
	float cumulative_pos;
	uint enabled;
	uint pad;
};

#ifdef RELATIVISTIC_NATIVE_FP64

const double PI_D = 3.14159265358979323846;
const double LN2_D = 0.6931471805599453;

dvec2 precise_sincos(double theta) {
	double h = theta * 0.25;
	double h2 = h * h;
	double sin_h = h * (1.0 - h2 * (1.0 / 6.0 - h2 * (1.0 / 120.0 - h2 * (1.0 / 5040.0 - h2 / 362880.0))));
	double cos_h = 1.0 - h2 * (0.5 - h2 * (1.0 / 24.0 - h2 * (1.0 / 720.0 - h2 / 40320.0)));
	double sin_2h = 2.0 * sin_h * cos_h;
	double cos_2h = 1.0 - 2.0 * sin_h * sin_h;
	double sin_4h = 2.0 * sin_2h * cos_2h;
	double cos_4h = 1.0 - 2.0 * sin_2h * sin_2h;
	return dvec2(sin_4h, cos_4h);
}

dvec2 sincos_wide(double angle) {
	double red = angle - 6.28318530717958647692 * floor((angle + 3.14159265358979323846) / 6.28318530717958647692);
	double h = red * 0.125;
	double h2 = h * h;
	double sin_h = h * (1.0 - h2 * (1.0 / 6.0 - h2 * (1.0 / 120.0 - h2 * (1.0 / 5040.0 - h2 * (1.0 / 362880.0 - h2 / 39916800.0)))));
	double cos_h = 1.0 - h2 * (0.5 - h2 * (1.0 / 24.0 - h2 * (1.0 / 720.0 - h2 * (1.0 / 40320.0 - h2 * (1.0 / 3628800.0 - h2 / 479001600.0)))));
	double sin_2h = 2.0 * sin_h * cos_h;
	double cos_2h = 1.0 - 2.0 * sin_h * sin_h;
	double sin_4h = 2.0 * sin_2h * cos_2h;
	double cos_4h = 1.0 - 2.0 * sin_2h * sin_2h;
	double sin_8h = 2.0 * sin_4h * cos_4h;
	double cos_8h = 1.0 - 2.0 * sin_4h * sin_4h;
	return dvec2(sin_8h, cos_8h);
}

double atan2_wide(double y, double x) {
	if (abs(x) + abs(y) < 1e-300) {
		return 0.0;
	}
	double angle = double(atan(float(y), float(x)));
	for (int iteration = 0; iteration < 2; ++iteration) {
		dvec2 sc = sincos_wide(angle);
		double residual = x * sc.x - y * sc.y;
		double slope = x * sc.y + y * sc.x;
		if (abs(slope) > 1e-300) {
			angle -= residual / slope;
		}
	}
	return angle;
}

double acos_d(double x) {
	double xc = clamp(x, -1.0, 1.0);
	return atan2_wide(sqrt(max(1.0 - xc * xc, 0.0)), xc);
}

double asin_d(double x) {
	double xc = clamp(x, -1.0, 1.0);
	return atan2_wide(xc, sqrt(max(1.0 - xc * xc, 0.0)));
}

double tan_d(double x) {
	dvec2 sc = sincos_wide(x);
	double safe_c = (abs(sc.y) > 1.0e-300) ? sc.y : ((sc.y >= 0.0) ? 1.0e-300 : -1.0e-300);
	return sc.x / safe_c;
}

dvec3 spherical_to_cartesian(double r, double theta, double phi) {
	dvec2 sincos_theta = precise_sincos(theta);
	float phi_f = float(phi);
	double r_sin_theta = r * sincos_theta.x;
	return dvec3(r_sin_theta * double(cos(phi_f)), r_sin_theta * double(sin(phi_f)), r * sincos_theta.y);
}

double cbrt_d(double x) {
	if (x == 0.0) return 0.0;
	float xf = float(x);
	float sign_x = (xf < 0.0) ? -1.0 : 1.0;
	double y = double(sign_x * pow(abs(xf), 1.0 / 3.0));
	for (int iteration = 0; iteration < 2; ++iteration) {
		y -= (y * y * y - x) / (3.0 * y * y);
	}
	return y;
}

double exp_d(double x) {
	double bounded = clamp(x, -700.0, 700.0);
	double k = floor(bounded / LN2_D + 0.5);
	double r = bounded - k * LN2_D;
	double term = 1.0;
	double sum = 1.0;
	for (int n = 1; n <= 14; ++n) {
		term *= r / double(n);
		sum += term;
	}
	return ldexp(sum, int(k));
}

double log_d(double x) {
	if (x <= 0.0) return -1.0e30;
	double y = double(log(float(x)));
	for (int iteration = 0; iteration < 2; ++iteration) {
		double e = exp_d(y);
		y += 2.0 * (x - e) / (x + e);
	}
	return y;
}

double ext_tanh(double x) {
	if (x > 40.0) return 1.0;
	if (x < -40.0) return -1.0;
	return 1.0 - 2.0 / (exp_d(2.0 * x) + 1.0);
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
	uint sky_cache_enabled;
	uint sky_cache_resolution;

	uint body_render_lod_pixel_threshold;
	uint body_render_low_power_mode;
	uint body_count;
	uint body_noise_octaves;
	uint body_render_point_pixel_threshold;

	uint dispatch_row_offset;
	uint dispatch_row_count;

	uint earth_day_width;
	uint earth_night_width;
	uint body_texture_widths[14];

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
	uint observer_boost_pad;
	dvec4 observer_boost;
	uint tile_origin_x;
	uint tile_origin_y;
	uint tile_extent_x;
	uint tile_extent_y;
	uint gpu_band_pipeline_depth;
	uint spectral_lut_enabled;
	uint spectral_lut_size;
	float prepass_distance_threshold_rh;
	float prepass_impact_margin_rh;
	uint prepass_pad;
	uint body_bvh_enabled;
	uint body_bvh_node_count;
	uint body_bvh_min_bodies;
	uint cpu_analytic_christoffel;
	float body_radial_min;
	float body_radial_max;
	uint gpu_persistent_queue_enabled;
	uint gpu_persistent_tile_size;
	uint gpu_specialized_pipelines;
	uint gpu_specialized_pad;
	GpuSkyProfile sky;
} pc;

struct GpuBodyBvhNode {
	float min_x;
	float min_y;
	float min_z;
	uint left_or_first;
	float max_x;
	float max_y;
	float max_z;
	uint count_or_right;
};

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
	uint complex_shape_index;
	uint complex_render_flags;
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
	uint palette_enabled;
	uint palette_mapping_mode;
	uint palette_stop_count;
	uint palette_seed;
	float palette_hue_shift_rad;
	float palette_saturation_scale;
	float palette_brightness_scale;
	float palette_contrast;
	float palette_color_jitter;
	float palette_gradient_scale;
	float palette_gradient_offset;
	float palette_blend_with_base;
	GpuBodyColorStop palette_stops[16];
	float surf_domain_warp_amp;
	float surf_domain_warp_freq;
	float surf_lat_anisotropy;
	float surf_sea_level;
	float surf_specular_boost;
	float surf_fresnel_rim_strength;
	float surf_subsurface_glow;
	float surf_pad0;
	float surf_fresnel_rim_r;
	float surf_fresnel_rim_g;
	float surf_fresnel_rim_b;
	float surf_pad1;
};

#define SKY_F(x) float(x)
#define BODY_F(x) float(x)
#define BODY_VEC3(v_xy, v_zw) vec3(float((v_xy).x), float((v_xy).y), float((v_zw).x))
#define BODY_VEC4(v_xy, v_zw) vec4(float((v_xy).x), float((v_xy).y), float((v_zw).x), float((v_zw).y))

#define real_t double
#define rvec2 dvec2
#define rvec3 dvec3
#define rvec4 dvec4
#define R_PI PI_D
#define R_TWO_PI 6.283185307179586
#define R_HALF_PI 1.5707963267948966
#define R_EXP(x) exp_d(x)
#define R_LOG(x) log_d(x)
#define R_CBRT(x) cbrt_d(x)
#define R_TANH(x) ext_tanh(x)
#define R_SIN(x) sincos_wide(x).x
#define R_COS(x) sincos_wide(x).y
#define R_SINCOS(x) sincos_wide(x)
#define R_ATAN2(y, x) atan2_wide(y, x)
#define R_ACOS(x) acos_d(x)
#define R_ASIN(x) asin_d(x)
#define R_TAN(x) tan_d(x)
#define R_POW(b, e) exp_d((e) * log_d(max(b, 1.0e-30)))
#define R_ZERO 0.0
#define R_ONE 1.0
#define R_TWO 2.0
#define R_HALF 0.5
#define R_LN2 LN2_D
#define R_CONST(x) double(x)
#define R_FROM_F(x) double(x)
#define R_TO_F(x) float(x)
#define R_FROM_INT(n) double(n)
#define R_FROM_UINT(n) double(n)
#define R_TO_INT(x) int(x)
#define R_TO_UINT(x) uint(x)
#define R_TO_UINT(x) uint(x)
#define R_SMOOTHSTEP(e0, e1, x) smoothstep(e0, e1, x)
#define R_ADD(a, b) ((a) + (b))
#define R_SUB(a, b) ((a) - (b))
#define R_MUL(a, b) ((a) * (b))
#define R_DIV(a, b) ((a) / (b))
#define R_NEG(a) (-(a))
#define R_ABS(a) abs(a)
#define R_MIN(a, b) min(a, b)
#define R_MAX(a, b) max(a, b)
#define R_CLAMP(x, lo, hi) clamp(x, lo, hi)
#define R_FLOOR(x) floor(x)
#define R_CEIL(x) ceil(x)
#define R_FRACT(x) fract(x)
#define R_MOD(a, b) mod(a, b)
#define R_MIX(a, b, t) mix(a, b, t)
#define R_SIGN(x) sign(x)
#define R_LT(a, b) ((a) < (b))
#define R_LE(a, b) ((a) <= (b))
#define R_GT(a, b) ((a) > (b))
#define R_GE(a, b) ((a) >= (b))
#define R_EQ(a, b) ((a) == (b))
#define R_NE(a, b) ((a) != (b))
#define R_SQRT(x) sqrt(x)
#define R_RSQRT(x) inversesqrt(x)
#define R_ISNAN(x) isnan(x)
#define R_ISINF(x) isinf(x)
#define R_ISBAD(x) (isnan(x) || isinf(x))
#define R_ISFINITE(x) (!(isnan(x) || isinf(x)))
#define R_ISFINITE(x) (!(isnan(x) || isinf(x)))
#define R_V2(x, y) dvec2(x, y)
#define R_V2_ZERO dvec2(0.0)
#define R_V2_FROM_F(v) dvec2(v)
#define R_V2_TO_F(v) vec2(v)
#define R_V2_ADD(a, b) ((a) + (b))
#define R_V2_SUB(a, b) ((a) - (b))
#define R_V2_NEG(a) (-(a))
#define R_V2_SCALE(a, s) ((a) * (s))
#define R_V2_DIV(a, s) ((a) / (s))
#define R_V2_MUL(a, b) ((a) * (b))
#define R_V2_DIV_COMP(a, b) ((a) / (b))
#define R_V2_ABS(a) abs(a)
#define R_V2_MIN(a, b) min(a, b)
#define R_V2_MAX(a, b) max(a, b)
#define R_V2_CLAMP(v, lo, hi) clamp(v, lo, hi)
#define R_V2_MIX(a, b, t) mix(a, b, t)
#define R_V2_DOT(a, b) dot(a, b)
#define R_V2_LEN2(a) dot(a, a)
#define R_V2_LEN(a) length(a)
#define R_V2_NORM(a) normalize(a)
#define R_V2_ISNAN(a) any(isnan(a))
#define R_V2_ISINF(a) any(isinf(a))
#define R_V2_ISBAD(a) (any(isnan(a)) || any(isinf(a)))
#define R_V3(x, y, z) dvec3(x, y, z)
#define R_V3_ZERO dvec3(0.0)
#define R_V3_FROM_F(v) dvec3(v)
#define R_V3_TO_F(v) vec3(v)
#define R_V3_FROM_V2S(v2, z) dvec3((v2).x, (v2).y, z)
#define R_V3_XY(v) dvec2((v).x, (v).y)
#define R_V3_ADD(a, b) ((a) + (b))
#define R_V3_SUB(a, b) ((a) - (b))
#define R_V3_NEG(a) (-(a))
#define R_V3_SCALE(a, s) ((a) * (s))
#define R_V3_DIV(a, s) ((a) / (s))
#define R_V3_MUL(a, b) ((a) * (b))
#define R_V3_DIV_COMP(a, b) ((a) / (b))
#define R_V3_ABS(a) abs(a)
#define R_V3_MIN(a, b) min(a, b)
#define R_V3_MAX(a, b) max(a, b)
#define R_V3_CLAMP(v, lo, hi) clamp(v, lo, hi)
#define R_V3_MIX(a, b, t) mix(a, b, t)
#define R_V3_DOT(a, b) dot(a, b)
#define R_V3_CROSS(a, b) cross(a, b)
#define R_V3_LEN2(a) dot(a, a)
#define R_V3_LEN(a) length(a)
#define R_V3_NORM(a) normalize(a)
#define R_V3_ISNAN(a) any(isnan(a))
#define R_V3_ISINF(a) any(isinf(a))
#define R_V3_ISBAD(a) (any(isnan(a)) || any(isinf(a)))
#define R_V4(x, y, z, w) dvec4(x, y, z, w)
#define R_V4_ZERO dvec4(0.0)
#define R_V4_FROM_F(v) dvec4(v)
#define R_V4_TO_F(v) vec4(v)
#define R_V4_FROM_SV3(s, v) dvec4(s, (v).x, (v).y, (v).z)
#define R_V4_FROM_V3S(v, s) dvec4((v).x, (v).y, (v).z, s)
#define R_V4_XYZ(v) dvec3((v).x, (v).y, (v).z)
#define R_V4_YZW(v) dvec3((v).y, (v).z, (v).w)
#define R_V4_ADD(a, b) ((a) + (b))
#define R_V4_SUB(a, b) ((a) - (b))
#define R_V4_NEG(a) (-(a))
#define R_V4_SCALE(a, s) ((a) * (s))
#define R_V4_DIV(a, s) ((a) / (s))
#define R_V4_MUL(a, b) ((a) * (b))
#define R_V4_DIV_COMP(a, b) ((a) / (b))
#define R_V4_ABS(a) abs(a)
#define R_V4_MIN(a, b) min(a, b)
#define R_V4_MAX(a, b) max(a, b)
#define R_V4_CLAMP(v, lo, hi) clamp(v, lo, hi)
#define R_V4_MIX(a, b, t) mix(a, b, t)
#define R_V4_DOT(a, b) dot(a, b)
#define R_V4_LEN2(a) dot(a, a)
#define R_V4_LEN(a) length(a)
#define R_V4_NORM(a) normalize(a)
#define R_V4_ISNAN(a) any(isnan(a))
#define R_V4_ISINF(a) any(isinf(a))
#define R_V4_ISBAD(a) (any(isnan(a)) || any(isinf(a)))
#define R_KN_SPIN_EPS 1e-9
#define R_KN_CHARGE_EPS 1e-18
#define R_KN_HORIZON_SPIN_EPS 1e-12
#define R_SEG_LEN_EPS 1e-12
#define R_RHO_POLE_EPS 1e-13
#define R_DIR_BENT_EPS 1e-18
#define PC_REAL(f) pc.f
#define PC_OBS_POS() pc.observer_position
#define PC_TETRAD_E0() pc.tetrad_e0
#define PC_TETRAD_E1() pc.tetrad_e1
#define PC_TETRAD_E2() pc.tetrad_e2
#define PC_TETRAD_E3() pc.tetrad_e3
#define PC_OBS_BOOST() pc.observer_boost
#define BODY_REAL(i, f) bodies[i].f
#define BODY_POS_R(i) dvec3(bodies[i].position_xy.x, bodies[i].position_xy.y, bodies[i].position_zw.x)
#define BODY_VEL_R(i) dvec3(bodies[i].velocity_xy.x, bodies[i].velocity_xy.y, bodies[i].velocity_zw.x)
#define BODY_QUAT_R(i) dvec4(bodies[i].orientation_w, bodies[i].orientation_x, bodies[i].orientation_y, bodies[i].orientation_z)
#define BODY_SPIN_AXIS_R(i) dvec3(bodies[i].spin_axis_x, bodies[i].spin_axis_y, bodies[i].spin_axis_z)
#define BODY_ATMO_COL_R(i) vec3(bodies[i].atmosphere_color_xy.x, bodies[i].atmosphere_color_xy.y, bodies[i].atmosphere_color_zw.x)
#define BODY_ATMO_ALPHA_R(i) float(bodies[i].atmosphere_color_zw.y)
#define BODY_SURF_COL_R(i) vec3(bodies[i].color_primary_xy.x, bodies[i].color_primary_xy.y, bodies[i].color_primary_zw.x)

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
	uint sky_cache_enabled;
	uint sky_cache_resolution;

	uint body_render_lod_pixel_threshold;
	uint body_render_low_power_mode;
	uint body_count;
	uint body_noise_octaves;
	uint body_render_point_pixel_threshold;

	uint dispatch_row_offset;
	uint dispatch_row_count;

	uint earth_day_width;
	uint earth_night_width;
	uint body_texture_widths[14];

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
	uint observer_boost_pad;
	uvec4 observer_boost_xy;
	uvec4 observer_boost_zw;
	uint tile_origin_x;
	uint tile_origin_y;
	uint tile_extent_x;
	uint tile_extent_y;
	uint gpu_band_pipeline_depth;
	uint spectral_lut_enabled;
	uint spectral_lut_size;
	float prepass_distance_threshold_rh;
	float prepass_impact_margin_rh;
	uint prepass_pad;
	uint body_bvh_enabled;
	uint body_bvh_node_count;
	uint body_bvh_min_bodies;
	uint cpu_analytic_christoffel;
	float body_radial_min;
	float body_radial_max;
	uint gpu_persistent_queue_enabled;
	uint gpu_persistent_tile_size;
	uint gpu_specialized_pipelines;
	uint gpu_specialized_pad;
	GpuSkyProfile sky;
} pc;

struct GpuBodyBvhNode {
	float min_x;
	float min_y;
	float min_z;
	uint left_or_first;
	float max_x;
	float max_y;
	float max_z;
	uint count_or_right;
};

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
	uint complex_shape_index;
	uint complex_render_flags;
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
	uint palette_enabled;
	uint palette_mapping_mode;
	uint palette_stop_count;
	uint palette_seed;
	float palette_hue_shift_rad;
	float palette_saturation_scale;
	float palette_brightness_scale;
	float palette_contrast;
	float palette_color_jitter;
	float palette_gradient_scale;
	float palette_gradient_offset;
	float palette_blend_with_base;
	GpuBodyColorStop palette_stops[16];
	float surf_domain_warp_amp;
	float surf_domain_warp_freq;
	float surf_lat_anisotropy;
	float surf_sea_level;
	float surf_specular_boost;
	float surf_fresnel_rim_strength;
	float surf_subsurface_glow;
	float surf_pad0;
	float surf_fresnel_rim_r;
	float surf_fresnel_rim_g;
	float surf_fresnel_rim_b;
	float surf_pad1;
};

#define SKY_F(x) f64(x)
#define BODY_F(x) f64(x)
#define BODY_VEC3(v_xy, v_zw) vec3(f64((v_xy).xy), f64((v_xy).zw), f64((v_zw).xy))
#define BODY_VEC4(v_xy, v_zw) vec4(f64((v_xy).xy), f64((v_xy).zw), f64((v_zw).xy), f64((v_zw).zw))

#ifdef RELATIVISTIC_FP32
float safe_atan2(float y, float x) {
	return (abs(x) + abs(y) > 1.0e-30) ? atan(y, x) : 0.0;
}

float cbrt_f(float x) {
	if (x == 0.0) return 0.0;
	return sign(x) * pow(abs(x), 1.0 / 3.0);
}

#define real_t float
#define rvec2 vec2
#define rvec3 vec3
#define rvec4 vec4
#define R_PI PI_F
#define R_TWO_PI TWO_PI_F
#define R_HALF_PI 1.5707963267948966
#define R_EXP(x) exp(clamp(x, -85.0, 85.0))
#define R_LOG(x) log(max(x, 1.0e-30))
#define R_CBRT(x) cbrt_f(x)
#define R_TANH(x) tanh(clamp(x, -20.0, 20.0))
#define R_SIN(x) sin(x)
#define R_COS(x) cos(x)
#define R_SINCOS(x) vec2(sin(x), cos(x))
#define R_ATAN2(y, x) safe_atan2(y, x)
#define R_ACOS(x) acos(clamp(x, -1.0, 1.0))
#define R_ASIN(x) asin(clamp(x, -1.0, 1.0))
#define R_TAN(x) tan(x)
#define R_POW(b, e) pow(max(b, 1.0e-30), e)
#define R_ZERO 0.0
#define R_ONE 1.0
#define R_TWO 2.0
#define R_HALF 0.5
#define R_LN2 0.6931471805599453
#define R_CONST(x) float(x)
#define R_FROM_F(x) float(x)
#define R_TO_F(x) float(x)
#define R_FROM_INT(n) float(n)
#define R_FROM_UINT(n) float(n)
#define R_TO_INT(x) int(x)
#define R_TO_UINT(x) uint(x)
#define R_TO_UINT(x) uint(x)
#define R_SMOOTHSTEP(e0, e1, x) smoothstep(e0, e1, x)
#define R_ADD(a, b) ((a) + (b))
#define R_SUB(a, b) ((a) - (b))
#define R_MUL(a, b) ((a) * (b))
#define R_DIV(a, b) ((a) / (b))
#define R_NEG(a) (-(a))
#define R_ABS(a) abs(a)
#define R_MIN(a, b) min(a, b)
#define R_MAX(a, b) max(a, b)
#define R_CLAMP(x, lo, hi) clamp(x, lo, hi)
#define R_FLOOR(x) floor(x)
#define R_CEIL(x) ceil(x)
#define R_FRACT(x) fract(x)
#define R_MOD(a, b) mod(a, b)
#define R_MIX(a, b, t) mix(a, b, t)
#define R_SIGN(x) sign(x)
#define R_LT(a, b) ((a) < (b))
#define R_LE(a, b) ((a) <= (b))
#define R_GT(a, b) ((a) > (b))
#define R_GE(a, b) ((a) >= (b))
#define R_EQ(a, b) ((a) == (b))
#define R_NE(a, b) ((a) != (b))
#define R_SQRT(x) sqrt(x)
#define R_RSQRT(x) inversesqrt(x)
#define R_ISNAN(x) isnan(x)
#define R_ISINF(x) isinf(x)
#define R_ISBAD(x) (isnan(x) || isinf(x))
#define R_ISFINITE(x) (!(isnan(x) || isinf(x)))
#define R_ISFINITE(x) (!(isnan(x) || isinf(x)))
#define R_V2(x, y) vec2(x, y)
#define R_V2_ZERO vec2(0.0)
#define R_V2_FROM_F(v) (v)
#define R_V2_TO_F(v) (v)
#define R_V2_ADD(a, b) ((a) + (b))
#define R_V2_SUB(a, b) ((a) - (b))
#define R_V2_NEG(a) (-(a))
#define R_V2_SCALE(a, s) ((a) * (s))
#define R_V2_DIV(a, s) ((a) / (s))
#define R_V2_MUL(a, b) ((a) * (b))
#define R_V2_DIV_COMP(a, b) ((a) / (b))
#define R_V2_ABS(a) abs(a)
#define R_V2_MIN(a, b) min(a, b)
#define R_V2_MAX(a, b) max(a, b)
#define R_V2_CLAMP(v, lo, hi) clamp(v, lo, hi)
#define R_V2_MIX(a, b, t) mix(a, b, t)
#define R_V2_DOT(a, b) dot(a, b)
#define R_V2_LEN2(a) dot(a, a)
#define R_V2_LEN(a) length(a)
#define R_V2_NORM(a) normalize(a)
#define R_V2_ISNAN(a) any(isnan(a))
#define R_V2_ISINF(a) any(isinf(a))
#define R_V2_ISBAD(a) (any(isnan(a)) || any(isinf(a)))
#define R_V3(x, y, z) vec3(x, y, z)
#define R_V3_ZERO vec3(0.0)
#define R_V3_FROM_F(v) (v)
#define R_V3_TO_F(v) (v)
#define R_V3_FROM_V2S(v2, z) vec3((v2).x, (v2).y, z)
#define R_V3_XY(v) vec2((v).x, (v).y)
#define R_V3_ADD(a, b) ((a) + (b))
#define R_V3_SUB(a, b) ((a) - (b))
#define R_V3_NEG(a) (-(a))
#define R_V3_SCALE(a, s) ((a) * (s))
#define R_V3_DIV(a, s) ((a) / (s))
#define R_V3_MUL(a, b) ((a) * (b))
#define R_V3_DIV_COMP(a, b) ((a) / (b))
#define R_V3_ABS(a) abs(a)
#define R_V3_MIN(a, b) min(a, b)
#define R_V3_MAX(a, b) max(a, b)
#define R_V3_CLAMP(v, lo, hi) clamp(v, lo, hi)
#define R_V3_MIX(a, b, t) mix(a, b, t)
#define R_V3_DOT(a, b) dot(a, b)
#define R_V3_CROSS(a, b) cross(a, b)
#define R_V3_LEN2(a) dot(a, a)
#define R_V3_LEN(a) length(a)
#define R_V3_NORM(a) normalize(a)
#define R_V3_ISNAN(a) any(isnan(a))
#define R_V3_ISINF(a) any(isinf(a))
#define R_V3_ISBAD(a) (any(isnan(a)) || any(isinf(a)))
#define R_V4(x, y, z, w) vec4(x, y, z, w)
#define R_V4_ZERO vec4(0.0)
#define R_V4_FROM_F(v) (v)
#define R_V4_TO_F(v) (v)
#define R_V4_FROM_SV3(s, v) vec4(s, (v).x, (v).y, (v).z)
#define R_V4_FROM_V3S(v, s) vec4((v).x, (v).y, (v).z, s)
#define R_V4_XYZ(v) vec3((v).x, (v).y, (v).z)
#define R_V4_YZW(v) vec3((v).y, (v).z, (v).w)
#define R_V4_ADD(a, b) ((a) + (b))
#define R_V4_SUB(a, b) ((a) - (b))
#define R_V4_NEG(a) (-(a))
#define R_V4_SCALE(a, s) ((a) * (s))
#define R_V4_DIV(a, s) ((a) / (s))
#define R_V4_MUL(a, b) ((a) * (b))
#define R_V4_DIV_COMP(a, b) ((a) / (b))
#define R_V4_ABS(a) abs(a)
#define R_V4_MIN(a, b) min(a, b)
#define R_V4_MAX(a, b) max(a, b)
#define R_V4_CLAMP(v, lo, hi) clamp(v, lo, hi)
#define R_V4_MIX(a, b, t) mix(a, b, t)
#define R_V4_DOT(a, b) dot(a, b)
#define R_V4_LEN2(a) dot(a, a)
#define R_V4_LEN(a) length(a)
#define R_V4_NORM(a) normalize(a)
#define R_V4_ISNAN(a) any(isnan(a))
#define R_V4_ISINF(a) any(isinf(a))
#define R_V4_ISBAD(a) (any(isnan(a)) || any(isinf(a)))
#define R_KN_SPIN_EPS 1e-6
#define R_KN_CHARGE_EPS 1e-12
#define R_KN_HORIZON_SPIN_EPS 1e-6
#define R_SEG_LEN_EPS 1e-6
#define R_RHO_POLE_EPS 1e-6
#define R_DIR_BENT_EPS 1e-12
#define PC_REAL(f) f64(pc.f)
#define PC_OBS_POS() vec4(f64(pc.observer_position_xy.xy), f64(pc.observer_position_xy.zw), f64(pc.observer_position_zw.xy), f64(pc.observer_position_zw.zw))
#define PC_TETRAD_E0() vec4(f64(pc.tetrad_e0_xy.xy), f64(pc.tetrad_e0_xy.zw), f64(pc.tetrad_e0_zw.xy), f64(pc.tetrad_e0_zw.zw))
#define PC_TETRAD_E1() vec4(f64(pc.tetrad_e1_xy.xy), f64(pc.tetrad_e1_xy.zw), f64(pc.tetrad_e1_zw.xy), f64(pc.tetrad_e1_zw.zw))
#define PC_TETRAD_E2() vec4(f64(pc.tetrad_e2_xy.xy), f64(pc.tetrad_e2_xy.zw), f64(pc.tetrad_e2_zw.xy), f64(pc.tetrad_e2_zw.zw))
#define PC_TETRAD_E3() vec4(f64(pc.tetrad_e3_xy.xy), f64(pc.tetrad_e3_xy.zw), f64(pc.tetrad_e3_zw.xy), f64(pc.tetrad_e3_zw.zw))
#define PC_OBS_BOOST() vec4(f64(pc.observer_boost_xy.xy), f64(pc.observer_boost_xy.zw), f64(pc.observer_boost_zw.xy), f64(pc.observer_boost_zw.zw))
#define BODY_REAL(i, f) f64(bodies[i].f)
#define BODY_POS_R(i) vec3(f64(bodies[i].position_xy.xy), f64(bodies[i].position_xy.zw), f64(bodies[i].position_zw.xy))
#define BODY_VEL_R(i) vec3(f64(bodies[i].velocity_xy.xy), f64(bodies[i].velocity_xy.zw), f64(bodies[i].velocity_zw.xy))
#define BODY_QUAT_R(i) vec4(f64(bodies[i].orientation_w), f64(bodies[i].orientation_x), f64(bodies[i].orientation_y), f64(bodies[i].orientation_z))
#define BODY_SPIN_AXIS_R(i) vec3(f64(bodies[i].spin_axis_x), f64(bodies[i].spin_axis_y), f64(bodies[i].spin_axis_z))
#define BODY_ATMO_COL_R(i) vec3(f64(bodies[i].atmosphere_color_xy.xy), f64(bodies[i].atmosphere_color_xy.zw), f64(bodies[i].atmosphere_color_zw.xy))
#define BODY_ATMO_ALPHA_R(i) f64(bodies[i].atmosphere_color_zw.zw)
#define BODY_SURF_COL_R(i) vec3(f64(bodies[i].color_primary_xy.xy), f64(bodies[i].color_primary_xy.zw), f64(bodies[i].color_primary_zw.xy))

vec3 spherical_to_cartesian(float r, float theta, float phi) {
	float sin_t = sin(theta);
	float cos_t = cos(theta);
	float r_sin_t = r * sin_t;
	return vec3(r_sin_t * cos(phi), r_sin_t * sin(phi), r * cos_t);
}
#elif defined(RELATIVISTIC_DOUBLE_SINGLE)
#define real_t vec2
#define rvec2 ds_vec2
#define rvec3 ds_vec3
#define rvec4 ds_vec4
#define R_ZERO DS_ZERO
#define R_ONE DS_ONE
#define R_TWO DS_TWO
#define R_HALF DS_HALF
#define R_PI DS_PI
#define R_TWO_PI DS_TWO_PI
#define R_HALF_PI DS_HALF_PI
#define R_LN2 DS_LN2
#define R_CONST(x) vec2(float(x), 0.0)
#define R_FROM_F(x) ds_from_f(x)
#define R_TO_F(x) ds_to_f(x)
#define R_FROM_INT(n) ds_from_f(float(n))
#define R_FROM_UINT(n) ds_from_f(float(n))
#define R_TO_INT(x) int(ds_to_f(x))
#define R_TO_UINT(x) uint(ds_to_f(x))
#define R_SMOOTHSTEP(e0, e1, x) ds_smoothstep(e0, e1, x)
#define R_ADD(a, b) ds_add(a, b)
#define R_SUB(a, b) ds_sub(a, b)
#define R_MUL(a, b) ds_mul(a, b)
#define R_DIV(a, b) ds_div(a, b)
#define R_NEG(a) ds_neg(a)
#define R_ABS(a) ds_abs(a)
#define R_MIN(a, b) ds_min(a, b)
#define R_MAX(a, b) ds_max(a, b)
#define R_CLAMP(x, lo, hi) ds_clamp(x, lo, hi)
#define R_FLOOR(x) ds_floor(x)
#define R_CEIL(x) ds_ceil(x)
#define R_FRACT(x) ds_fract(x)
#define R_MOD(a, b) ds_mod(a, b)
#define R_MIX(a, b, t) ds_mix(a, b, t)
#define R_SIGN(x) ds_sign(x)
#define R_LT(a, b) ds_lt(a, b)
#define R_LE(a, b) ds_le(a, b)
#define R_GT(a, b) ds_gt(a, b)
#define R_GE(a, b) ds_ge(a, b)
#define R_EQ(a, b) ds_eq(a, b)
#define R_NE(a, b) ds_ne(a, b)
#define R_SQRT(x) ds_sqrt(x)
#define R_RSQRT(x) ds_inversesqrt(x)
#define R_EXP(x) ds_exp(x)
#define R_LOG(x) ds_log(x)
#define R_POW(b, e) ds_pow(b, e)
#define R_CBRT(x) ds_cbrt(x)
#define R_TANH(x) ds_tanh(x)
#define R_SIN(x) ds_sin(x)
#define R_COS(x) ds_cos(x)
#define R_SINCOS(x) ds_sincos_pair(x)
#define R_TAN(x) ds_tan(x)
#define R_ATAN2(y, x) ds_atan2(y, x)
#define R_ACOS(x) ds_acos(x)
#define R_ASIN(x) ds_asin(x)
#define R_ISNAN(x) ds_isnan(x)
#define R_ISINF(x) ds_isinf(x)
#define R_ISBAD(x) ds_bad(x)
#define R_ISFINITE(x) ds_isfinite(x)
#define R_V2(x, y) dsv2(x, y)
#define R_V2_ZERO dsv2_zero()
#define R_V2_FROM_F(v) dsv2_from_vec2(v)
#define R_V2_TO_F(v) dsv2_to_vec2(v)
#define R_V2_ADD(a, b) dsv2_add(a, b)
#define R_V2_SUB(a, b) dsv2_sub(a, b)
#define R_V2_NEG(a) dsv2_neg(a)
#define R_V2_SCALE(a, s) dsv2_scale(a, s)
#define R_V2_DIV(a, s) dsv2_div(a, s)
#define R_V2_MUL(a, b) dsv2_mul_comp(a, b)
#define R_V2_DIV_COMP(a, b) dsv2_div_comp(a, b)
#define R_V2_ABS(a) dsv2_abs(a)
#define R_V2_MIN(a, b) dsv2_min(a, b)
#define R_V2_MAX(a, b) dsv2_max(a, b)
#define R_V2_CLAMP(v, lo, hi) dsv2_clamp(v, lo, hi)
#define R_V2_MIX(a, b, t) dsv2_mix(a, b, t)
#define R_V2_DOT(a, b) dsv2_dot(a, b)
#define R_V2_LEN2(a) dsv2_len2(a)
#define R_V2_LEN(a) dsv2_len(a)
#define R_V2_NORM(a) dsv2_norm(a)
#define R_V2_ISNAN(a) dsv2_isnan(a)
#define R_V2_ISINF(a) dsv2_isinf(a)
#define R_V2_ISBAD(a) dsv2_bad(a)
#define R_V3(x, y, z) dsv3(x, y, z)
#define R_V3_ZERO dsv3_zero()
#define R_V3_FROM_F(v) dsv3_from_vec3(v)
#define R_V3_TO_F(v) dsv3_to_vec3(v)
#define R_V3_FROM_V2S(v2, z) dsv3((v2).x, (v2).y, z)
#define R_V3_XY(v) dsv2((v).x, (v).y)
#define R_V3_ADD(a, b) dsv3_add(a, b)
#define R_V3_SUB(a, b) dsv3_sub(a, b)
#define R_V3_NEG(a) dsv3_neg(a)
#define R_V3_SCALE(a, s) dsv3_scale(a, s)
#define R_V3_DIV(a, s) dsv3_div(a, s)
#define R_V3_MUL(a, b) dsv3_mul_comp(a, b)
#define R_V3_DIV_COMP(a, b) dsv3_div_comp(a, b)
#define R_V3_ABS(a) dsv3_abs(a)
#define R_V3_MIN(a, b) dsv3_min(a, b)
#define R_V3_MAX(a, b) dsv3_max(a, b)
#define R_V3_CLAMP(v, lo, hi) dsv3_clamp(v, lo, hi)
#define R_V3_MIX(a, b, t) dsv3_mix(a, b, t)
#define R_V3_DOT(a, b) dsv3_dot(a, b)
#define R_V3_CROSS(a, b) dsv3_cross(a, b)
#define R_V3_LEN2(a) dsv3_len2(a)
#define R_V3_LEN(a) dsv3_len(a)
#define R_V3_NORM(a) dsv3_norm(a)
#define R_V3_ISNAN(a) dsv3_isnan(a)
#define R_V3_ISINF(a) dsv3_isinf(a)
#define R_V3_ISBAD(a) dsv3_bad(a)
#define R_V4(x, y, z, w) dsv4(x, y, z, w)
#define R_V4_ZERO dsv4_zero()
#define R_V4_FROM_F(v) dsv4_from_vec4(v)
#define R_V4_TO_F(v) dsv4_to_vec4(v)
#define R_V4_FROM_SV3(s, v) dsv4(s, (v).x, (v).y, (v).z)
#define R_V4_FROM_V3S(v, s) dsv4((v).x, (v).y, (v).z, s)
#define R_V4_XYZ(v) dsv3((v).x, (v).y, (v).z)
#define R_V4_YZW(v) dsv3((v).y, (v).z, (v).w)
#define R_V4_ADD(a, b) dsv4_add(a, b)
#define R_V4_SUB(a, b) dsv4_sub(a, b)
#define R_V4_NEG(a) dsv4_neg(a)
#define R_V4_SCALE(a, s) dsv4_scale(a, s)
#define R_V4_DIV(a, s) dsv4_div(a, s)
#define R_V4_MUL(a, b) dsv4_mul_comp(a, b)
#define R_V4_DIV_COMP(a, b) dsv4_div_comp(a, b)
#define R_V4_ABS(a) dsv4_abs(a)
#define R_V4_MIN(a, b) dsv4_min(a, b)
#define R_V4_MAX(a, b) dsv4_max(a, b)
#define R_V4_CLAMP(v, lo, hi) dsv4_clamp(v, lo, hi)
#define R_V4_MIX(a, b, t) dsv4_mix(a, b, t)
#define R_V4_DOT(a, b) dsv4_dot(a, b)
#define R_V4_LEN2(a) dsv4_len2(a)
#define R_V4_LEN(a) dsv4_len(a)
#define R_V4_NORM(a) dsv4_norm(a)
#define R_V4_ISNAN(a) dsv4_isnan(a)
#define R_V4_ISINF(a) dsv4_isinf(a)
#define R_V4_ISBAD(a) dsv4_bad(a)
#define R_KN_SPIN_EPS 1e-9
#define R_KN_CHARGE_EPS 1e-18
#define R_KN_HORIZON_SPIN_EPS 1e-12
#define R_SEG_LEN_EPS 1e-12
#define R_RHO_POLE_EPS 1e-10
#define R_DIR_BENT_EPS 1e-18
#define PC_REAL(f) ds_from_u64(pc.f)
#define PC_OBS_POS() dsv4(ds_from_u64(pc.observer_position_xy.xy), ds_from_u64(pc.observer_position_xy.zw), ds_from_u64(pc.observer_position_zw.xy), ds_from_u64(pc.observer_position_zw.zw))
#define PC_TETRAD_E0() dsv4(ds_from_u64(pc.tetrad_e0_xy.xy), ds_from_u64(pc.tetrad_e0_xy.zw), ds_from_u64(pc.tetrad_e0_zw.xy), ds_from_u64(pc.tetrad_e0_zw.zw))
#define PC_TETRAD_E1() dsv4(ds_from_u64(pc.tetrad_e1_xy.xy), ds_from_u64(pc.tetrad_e1_xy.zw), ds_from_u64(pc.tetrad_e1_zw.xy), ds_from_u64(pc.tetrad_e1_zw.zw))
#define PC_TETRAD_E2() dsv4(ds_from_u64(pc.tetrad_e2_xy.xy), ds_from_u64(pc.tetrad_e2_xy.zw), ds_from_u64(pc.tetrad_e2_zw.xy), ds_from_u64(pc.tetrad_e2_zw.zw))
#define PC_TETRAD_E3() dsv4(ds_from_u64(pc.tetrad_e3_xy.xy), ds_from_u64(pc.tetrad_e3_xy.zw), ds_from_u64(pc.tetrad_e3_zw.xy), ds_from_u64(pc.tetrad_e3_zw.zw))
#define PC_OBS_BOOST() dsv4(ds_from_u64(pc.observer_boost_xy.xy), ds_from_u64(pc.observer_boost_xy.zw), ds_from_u64(pc.observer_boost_zw.xy), ds_from_u64(pc.observer_boost_zw.zw))
#define BODY_REAL(i, f) ds_from_u64(bodies[i].f)
#define BODY_POS_R(i) dsv3(ds_from_u64(bodies[i].position_xy.xy), ds_from_u64(bodies[i].position_xy.zw), ds_from_u64(bodies[i].position_zw.xy))
#define BODY_VEL_R(i) dsv3(ds_from_u64(bodies[i].velocity_xy.xy), ds_from_u64(bodies[i].velocity_xy.zw), ds_from_u64(bodies[i].velocity_zw.xy))
#define BODY_QUAT_R(i) dsv4(ds_from_u64(bodies[i].orientation_w), ds_from_u64(bodies[i].orientation_x), ds_from_u64(bodies[i].orientation_y), ds_from_u64(bodies[i].orientation_z))
#define BODY_SPIN_AXIS_R(i) dsv3(ds_from_u64(bodies[i].spin_axis_x), ds_from_u64(bodies[i].spin_axis_y), ds_from_u64(bodies[i].spin_axis_z))
#define BODY_ATMO_COL_R(i) BODY_VEC3(bodies[i].atmosphere_color_xy, bodies[i].atmosphere_color_zw)
#define BODY_ATMO_ALPHA_R(i) f64(bodies[i].atmosphere_color_zw.zw)
#define BODY_SURF_COL_R(i) BODY_VEC3(bodies[i].color_primary_xy, bodies[i].color_primary_zw)
#define spherical_to_cartesian(r, th, ph) spherical_to_cartesian_ds(r, th, ph)
#endif

#endif

layout(std430, binding = 1) buffer OutputBuffer {
	PixelOutput pixels[];
};

layout(std430, binding = 2) readonly buffer BodyBuffer {
	GpuBody bodies[];
};

layout(binding = 3) uniform sampler2D panorama_sampler;
layout(binding = 5) uniform sampler2D celestial_samplers[15];
layout(binding = 6) uniform sampler2D spectral_lut_sampler;

layout(std430, binding = 4) buffer PersistentWorkQueue {
	uint persistent_next_pixel_index;
};

layout(std430, binding = 7) buffer TilePrepassMask {
	uint tile_prepass_mask[];
};

layout(std430, binding = 8) readonly buffer BodyBvhBuffer {
	GpuBodyBvhNode bvh_nodes[];
};

struct GpuComplexShape {
	uint source_type;
	uint formula;
	uint render_mode;
	uint normal_quality;
	float axis_scale_x;
	float axis_scale_y;
	float axis_scale_z;
	float displacement_amplitude;
	float noise_frequency;
	uint noise_octaves;
	float roughness;
	float crater_density;
	float crater_depth;
	float sharpness;
	float secondary_param;
	float tertiary_param;
	uint seed;
	uint max_raymarch_steps;
	float step_relaxation;
	float hit_epsilon;
	uint lod_full_pixel_threshold;
	uint lod_proxy_pixel_threshold;
	uint mesh_bvh_root;
	uint mesh_triangle_count;
	float bound_radius;
	uint cast_complex_shadows;
	uint extended_formula;
	uint deform_flags;
	float deform_twist;
	float deform_bend;
	float deform_taper;
	float deform_shear_xy;
	float deform_shear_xz;
	float deform_ripple_amp;
	float deform_ripple_freq;
	float deform_terrace_steps;
	float deform_hollow_thickness;
	float deform_fracture_scale;
	float deform_fracture_depth;
	float deform_warp_amp;
	float deform_warp_freq;
	float quaternary_param;
	float deform_asym_x;
	float deform_asym_y;
	float deform_asym_z;
	float deform_lobe_blend;
	uint pad0;
	uint pad1;
};

struct GpuMeshTriangle {
	vec4 v0;
	vec4 v1;
	vec4 v2;
	vec4 normal;
};

layout(std430, binding = 9) readonly buffer ComplexShapeBuffer {
	GpuComplexShape complex_shapes[];
};

layout(std430, binding = 10) readonly buffer MeshTriangleBuffer {
	GpuMeshTriangle mesh_triangles[];
};

layout(std430, binding = 11) readonly buffer MeshBvhBuffer {
	GpuBodyBvhNode mesh_bvh_nodes[];
};
