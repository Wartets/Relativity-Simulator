#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Relativistic::Render {

enum class StarProfileModel : uint32_t {
	Gaussian = 0,
	Lorentzian = 1,
	Moffat = 2,
	AiryDiffraction = 3,
	HardDisc = 4,
	DiffractionSpikes = 5,
	PinpointDirac = 6,
	CinematicBloom = 7
};

enum class StarPlacementModel : uint32_t {
	UniformEqualArea = 0,
	GalacticDisk = 1,
	FractalClustered = 2,
	DualPopulation = 3,
	SpiralArmDensity = 4,
	ConstellationAssociations = 5
};

enum class ClusterPlacementModel : uint32_t {
	GlobularHalo = 0,
	OpenClusterPlane = 1,
	UniformIsotropic = 2,
	SuperclusterComplex = 3
};

enum class GalaxyMorphologyModel : uint32_t {
	GrandDesignSpiral = 0,
	FlocculentSpiral = 1,
	BarredSpiral = 2,
	GiantElliptical = 3,
	Lenticular = 4,
	RingGalaxy = 5
};

enum class GridCellFillMode : uint32_t {
	None = 0,
	Checkerboard2Color = 1,
	CyclicPalette = 2,
	CheckerboardPattern = 3,
	RandomHashFill = 4
};

struct ProceduralSkySettings {
	static constexpr size_t kMaxGridCellColors = 16;

	bool enabled{true};
	bool seed_locked{false};
	uint32_t seed{56U};
	double master_intensity{1.0};

	double quality_factor{1.0};
	double star_quality_factor{1.0};
	double nebula_quality_factor{1.0};
	double cluster_quality_factor{1.0};
	double dust_quality_factor{1.0};
	double quasar_quality_factor{1.0};
	double pulsar_quality_factor{1.0};
	double snr_quality_factor{1.0};

	bool adaptive_fov_lod{false};
	bool adaptive_fov_quality{true};
	double adaptive_fov_reference{90.0};
	double adaptive_fov_sensitivity{2.0};
	uint32_t max_star_octaves{7};

	bool dynamic_motion{false};
	bool dynamic_rotation{false};
	double motion_speed{0.05};
	double rotation_rate_deg_s{0.01};
	double time_seconds{0.0};

	bool stars_enabled{true};
	double star_density{91.064};
	double star_brightness{1.81};
	double star_size_scale{1.0};
	double star_size_min{5e-05};
	double star_size_max{0.00263027};
	uint32_t star_size_distribution{1};
	double star_size_param{3.96};
	uint32_t star_luminosity_distribution{1};
	double star_luminosity_param{1.84};
	double star_color_variation{1.0};
	double star_temperature_bias{0.32};
	double star_brightness_variation{0.5};
	double star_scintillation{0.0};
	double star_magnitude_limit{21.0};

	uint32_t star_profile_model{0};
	double star_profile_param{2.5};
	double star_profile_param2{1.0};
	uint32_t star_spike_count{4};
	double star_spike_length{4.0};
	double star_spike_intensity{0.6};
	double star_spike_angle_deg{45.0};
	double star_profile_softness{0.15};
	double star_dirac_concentration{0.95};
	double star_bloom_radius{3.0};
	double star_bloom_intensity{0.5};

	uint32_t star_placement_model{3};
	double star_galactic_concentration{2.5};
	double star_cluster_association_strength{0.6};

	bool nebula_enabled{true};
	double nebula_intensity{0.23};
	double nebula_roughness{0.76};
	uint32_t nebula_octaves{5};
	double nebula_frequency{2.82};
	std::array<double, 3> nebula_plane_normal{0.0, 0.4472135955, 0.894427191};
	double nebula_plane_thickness{0.174};
	double nebula_plane_falloff{4.09};
	double nebula_asymmetry{0.43};
	std::array<double, 3> nebula_asymmetry_dir{0.7071067812, 0.0, 0.7071067812};
	std::array<float, 3> nebula_emission_color{0.92f, 0.22f, 0.38f};
	std::array<float, 3> nebula_secondary_color{0.15f, 0.72f, 0.90f};
	std::array<float, 3> nebula_tertiary_color{0.95f, 0.65f, 0.15f};
	double nebula_absorption_density{1.35};
	uint32_t nebula_layer_count{3};
	double nebula_layer_spread{0.69};
	double nebula_core_glow{0.78};
	double nebula_curl_strength{0.46};
	double nebula_color_separation{1.6};
	double nebula_ionization_glow{0.85};
	double nebula_gas_contrast{1.94};

	bool galaxies_enabled{true};
	double galaxy_density{0.5};
	double galaxy_brightness{0.07};
	double galaxy_size_scale{1.0};
	double galaxy_size_min{0.0005};
	double galaxy_size_max{0.0302};
	uint32_t galaxy_size_distribution{1};
	double galaxy_size_param{1.5};
	double galaxy_spiral_arms{5.0};
	double galaxy_core_ratio{0.52};
	double galaxy_pitch_angle{1.46};
	double galaxy_ellipticity_variance{0.93};
	uint32_t galaxy_type_mix{0};

	double galaxy_weight_grand_design{1.55};
	double galaxy_weight_flocculent{2.5};
	double galaxy_weight_barred{0.5};
	double galaxy_weight_elliptical{0.41};
	double galaxy_weight_lenticular{1.21};
	double galaxy_weight_ring{0.19};

	bool clusters_enabled{false};
	double cluster_density{0.184};
	double cluster_brightness{0.0};
	double cluster_size_scale{1.61};
	double cluster_size_min{0.001};
	double cluster_size_max{0.0488};
	uint32_t cluster_size_distribution{2};
	double cluster_concentration{3.76};
	double cluster_star_density_boost{2.0};
	std::array<float, 3> cluster_core_tint{1.1f, 1.0f, 0.8f};
	uint32_t cluster_placement_model{0};
	double cluster_halo_radius{0.27};
	double cluster_plane_scale_height{0.15};
	bool cluster_stars_enabled{true};
	uint32_t cluster_member_count{48};
	double cluster_member_size{0.0006};
	double cluster_member_brightness{1.2};
	uint32_t cluster_star_profile_model{0};
	double cluster_halo_intensity{0.04};
	bool cluster_inherit_star_profile{true};
	double cluster_spread_factor{4.4};

	bool dust_enabled{true};
	double dust_density{3.85};
	double dust_intensity{1.3};
	double dust_scale{3.82};
	double dust_absorption_ratio{0.8};
	uint32_t dust_fractal_octaves{5};
	double dust_contrast{3.54};
	std::array<float, 3> dust_tint{0.4f, 0.25f, 0.15f};

	uint32_t galaxy_morphology_model{0};
	double galaxy_bar_strength{1.07};
	double galaxy_dust_lane_opacity{0.37};
	double galaxy_clumpiness{0.69};
	double galaxy_disk_thickness{0.19};
	double galaxy_inclination_variance{0.89};
	double galaxy_bulge_sersic_index{3.72};

	bool quasar_enabled{true};
	double quasar_density{1.136};
	double quasar_brightness{1.2};
	double quasar_core_size{0.0003};
	double quasar_jet_length{0.08};
	double quasar_jet_intensity{1.5};
	double quasar_jet_opening_angle_deg{5.0};
	double quasar_jet_lorentz_factor{3.06};
	double quasar_accretion_disk_glow{1.21};
	double quasar_precession_angle_deg{11.7};

	bool pulsar_enabled{true};
	double pulsar_density{0.01};
	double pulsar_brightness{1.0};
	double pulsar_pulse_rate{2.5};
	double pulsar_pulse_duty{0.15};
	double pulsar_beam_width_deg{8.0};
	double pulsar_magnetic_tilt_deg{30.0};
	double pulsar_wind_nebula_scale{0.0062};
	double pulsar_wind_nebula_intensity{0.22};
	double pulsar_frequency_spread{0.75};

	bool snr_enabled{true};
	double snr_density{0.06};
	double snr_brightness{1.2};
	double snr_shell_thickness{0.08};
	double snr_expansion_age{0.34};
	double snr_size{0.0044};
	double snr_asymmetry{0.4};
	double snr_filament_scale{6.13};
	double snr_interior_glow{0.07};
	double snr_color_variation{1.87};
	double snr_morphology_variety{0.6};
	std::array<float, 3> snr_shell_color{1.35f, 0.65f, 0.45f};
	std::array<float, 3> snr_interior_color{0.35f, 0.70f, 1.25f};

	bool grid_enabled{false};
	uint32_t grid_cell_fill_mode{0};
	uint32_t grid_cell_color_count{2};
	double grid_opacity{0.5};
	double grid_line_width{0.0001};
	double grid_spacing_deg{30.0};
	uint32_t grid_subdivisions{1};
	double grid_glow{0.0};
	double grid_tick_interval_deg{5.0};
	double grid_tick_length{0.003};
	double grid_tick_width{0.0001};
	double grid_cell_opacity{0.1};
	double grid_equator_width{0.007};
	double grid_equator_opacity{0.8};
	double grid_polar_width{0.003};
	double grid_polar_opacity{0.7};
	double grid_meridian_width{0.003};
	double grid_meridian_opacity{0.7};
	double grid_major_width{0.005};
	double grid_minor_width{0.003};

	std::array<float, 3> grid_major_color{1.0f, 1.0f, 1.0f};
	std::array<float, 3> grid_minor_color{0.470588f, 0.470588f, 0.470588f};
	std::array<float, 3> grid_equator_color{0.95f, 0.30f, 0.30f};
	std::array<float, 3> grid_polar_color{0.298039f, 0.952941f, 0.298039f};
	std::array<float, 3> grid_meridian_color{0.298039f, 0.298039f, 0.952941f};
	std::array<float, 3> grid_tick_color{1.0f, 1.0f, 1.0f};

	std::array<std::array<float, 3>, kMaxGridCellColors> grid_cell_colors{
		std::array<float, 3>{0.10f, 0.12f, 0.18f},
		std::array<float, 3>{0.05f, 0.07f, 0.12f},
		std::array<float, 3>{0.08f, 0.15f, 0.15f},
		std::array<float, 3>{0.15f, 0.10f, 0.12f},
		std::array<float, 3>{0.14f, 0.14f, 0.08f},
		std::array<float, 3>{0.12f, 0.06f, 0.14f},
		std::array<float, 3>{0.06f, 0.12f, 0.14f},
		std::array<float, 3>{0.14f, 0.08f, 0.06f},
		std::array<float, 3>{0.08f, 0.10f, 0.16f},
		std::array<float, 3>{0.16f, 0.08f, 0.10f},
		std::array<float, 3>{0.10f, 0.16f, 0.08f},
		std::array<float, 3>{0.08f, 0.16f, 0.16f},
		std::array<float, 3>{0.16f, 0.16f, 0.08f},
		std::array<float, 3>{0.16f, 0.08f, 0.16f},
		std::array<float, 3>{0.12f, 0.12f, 0.12f},
		std::array<float, 3>{0.06f, 0.06f, 0.06f}
	};

	bool grid_show_polar_caps{false};
	bool grid_show_equator{false};
	bool grid_show_meridians{false};
	bool grid_show_ticks{false};

	std::array<float, 3> background_color{0.0f, 0.0f, 0.0f};
	double hue_shift_deg{0.0};
	double saturation{0.84};
	double orientation_yaw_deg{0.0};
	double orientation_pitch_deg{0.0};
	double orientation_roll_deg{0.0};

	double grid_orientation_yaw_deg{0.0};
	double grid_orientation_pitch_deg{0.0};
	double grid_orientation_roll_deg{0.0};

	[[nodiscard]] bool operator==(const ProceduralSkySettings&) const noexcept = default;
};

}
