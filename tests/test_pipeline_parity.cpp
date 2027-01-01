#include "support/test_harness.hpp"
#include "support/gpu_test_utils.hpp"
#include "relativistic/render/geodesic_compute_pipeline.hpp"
#include "relativistic/render/accretion_disk/accretion_disk_settings.hpp"
#include "relativistic/render/accretion_disk/hydro_disk_settings.hpp"
#include "relativistic/render/jet/jet_settings.hpp"
#include "relativistic/observer/observer_tetrad.hpp"
#include "relativistic/metrics/schwarzschild.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

using Relativistic::Testing::TestSuite;
using namespace Relativistic::Render;
using namespace Relativistic::Observer;
using namespace Relativistic::Metrics;
using namespace Relativistic::Core;

namespace {

struct ScenarioCase {
	const char* name;
	GpuCameraPushConstants constants;
	std::vector<GpuBodyData> bodies;
	double min_status_match_ds_cpu;
	double min_status_match_fp32;
};

[[nodiscard]] GpuCameraPushConstants make_base_constants(uint32_t width, uint32_t height, double r_obs, uint32_t max_steps) noexcept {
	const SchwarzschildMetric<double> metric(1.0);
	const FourVector<double> observer(0.0, r_obs, std::numbers::pi_v<double> * 0.44, 0.0);
	const auto tetrad = ObserverTetrad<double>::make_stationary(metric, observer);

	GpuCameraPushConstants c{};
	c.observer_position = {observer(0), observer(1), observer(2), observer(3)};
	for (size_t i = 0; i < 4; ++i) {
		c.tetrad_e0[i] = tetrad.e(0)(i);
		c.tetrad_e1[i] = tetrad.e(1)(i);
		c.tetrad_e2[i] = tetrad.e(2)(i);
		c.tetrad_e3[i] = tetrad.e(3)(i);
	}
	c.screen_width = width;
	c.screen_height = height;
	c.field_of_view_rad = 60.0 * std::numbers::pi_v<double> / 180.0;
	c.metric_type = static_cast<uint32_t>(MetricId::Schwarzschild);
	c.metric_mass = 1.0;
	c.metric_spin = 0.0;
	c.metric_charge = 0.0;
	c.speed_of_light = 1.0;
	c.gravitational_constant = 1.0;
	c.horizon_radius = 2.0;
	c.escape_radius = 60.0;
	c.initial_step_size = -0.05;
	c.min_step_size = 0.002;
	c.max_step_size = 4.0;
	c.step_size_factor = 0.45;
	c.far_field_step_scale = 4.0;
	c.pole_guard_precision_scale = 2.0;
	c.max_integration_steps = max_steps;
	c.projection_mode = static_cast<uint32_t>(ProjectionMode::Pinhole);
	c.tonemapping_mode = 1U;
	c.gpu_specialized_pipelines = 0U;
	c.sky.enabled = 1U;
	c.sky.stars_enabled = 1U;
	c.sky.nebula_enabled = 1U;
	c.sky.galaxies_enabled = 0U;
	c.sky.clusters_enabled = 0U;
	c.sky.dust_enabled = 0U;
	c.sky.quasar_enabled = 0U;
	c.sky.pulsar_enabled = 0U;
	c.sky.snr_enabled = 0U;
	c.primary_disk = AccretionDiskSettings{}.to_gpu_profile();
	c.primary_disk.enabled = 0.0f;
	c.hydro_disk = HydroDiskSettings{}.to_gpu_profile();
	return c;
}

[[nodiscard]] bool check_frame_finite(const std::vector<GpuPixelOutput>& fb) noexcept {
	for (const auto& px : fb) {
		if (!std::isfinite(px.r) || !std::isfinite(px.g) || !std::isfinite(px.b) || !std::isfinite(px.a)
			|| !std::isfinite(px.redshift) || !std::isfinite(px.affine_parameter)) {
			return false;
		}
	}
	return true;
}

[[nodiscard]] double compute_status_match_ratio(const std::vector<GpuPixelOutput>& a, const std::vector<GpuPixelOutput>& b) noexcept {
	if (a.size() != b.size() || a.empty()) {
		return 0.0;
	}
	size_t matches = 0;
	for (size_t i = 0; i < a.size(); ++i) {
		if (a[i].status_flags == b[i].status_flags) {
			++matches;
		}
	}
	return static_cast<double>(matches) / static_cast<double>(a.size());
}

[[nodiscard]] bool render_tiled_frame(
	GeodesicComputePipeline& pipeline,
	const GpuCameraPushConstants& constants,
	std::span<const GpuBodyData> bodies,
	std::vector<GpuPixelOutput>& out_frame
) {
	const uint32_t w = constants.screen_width;
	const uint32_t h = constants.screen_height;
	out_frame.assign(static_cast<size_t>(w) * static_cast<size_t>(h), GpuPixelOutput{});
	std::vector<GpuPixelOutput> tile_pixels;
	for (uint32_t ty = 0; ty < h; ty += 32U) {
		for (uint32_t tx = 0; tx < w; tx += 32U) {
			const uint32_t tw = std::min(32U, w - tx);
			const uint32_t th = std::min(32U, h - ty);
			tile_pixels.resize(static_cast<size_t>(tw) * static_cast<size_t>(th));
			const SoftwareComputeEngine::TileRegion region{tx, ty, tw, th};
			if (!pipeline.render_tile(constants, region, bodies, tile_pixels)) {
				return false;
			}
			for (uint32_t row = 0; row < th; ++row) {
				std::copy_n(
					tile_pixels.data() + static_cast<size_t>(row) * static_cast<size_t>(tw),
					tw,
					out_frame.data() + static_cast<size_t>(ty + row) * static_cast<size_t>(w) + tx
				);
			}
		}
	}
	return true;
}

}

int main() {
	TestSuite suite(
		"pipeline_parity",
		"Verifies pixel-by-pixel finiteness and status-flag parity between the GPU NativeFloat64 reference and the five other execution paths (GPU DoubleSingleEmulation, GPU NativeFloat32, CPU FP64, CPU DoubleSingle, CPU FP32) in both full-screen and tile modes across all metrics, disks, jets, dark matter lensing, multi-source spacetimes, 3D bodies with refractive atmosphere, and procedural sky."
	);

	constexpr uint32_t width = 64;
	constexpr uint32_t height = 64;

	GeodesicPipelineConfig config{
		.width = width,
		.height = height,
		.precision = PrecisionMode::NativeFloat64,
		.metric = MetricId::Schwarzschild,
		.field_of_view_deg = 60.0,
		.max_steps = 512,
		.initial_step = -0.05,
		.headless = true,
		.projection_mode = ProjectionMode::Pinhole
	};

	suite.section("Pipeline initialization");
	VulkanPipelineCache::set_console_progress(true);
	const std::array<PrecisionMode, 3> warmup_precisions{
		PrecisionMode::NativeFloat64,
		PrecisionMode::DoubleSingleEmulation,
		PrecisionMode::NativeFloat32
	};
	{
		VulkanContext probe_context;
		static_cast<void>(probe_context.initialize(true, true, false));
		Relativistic::Testing::prepare_gpu_shader_cache(suite, probe_context, warmup_precisions, true);
		probe_context.shutdown();
	}
	Relativistic::Testing::log_gpu_progress("Initializing GeodesicComputePipeline...");
	GeodesicComputePipeline pipeline(config);
	suite.check(pipeline.context().is_initialized(), "the graphics context is initialized");
	suite.check(pipeline.context().has_compute_device(), "a Vulkan compute device is available");
	const bool has_fp64 = pipeline.context().supports_fp64();
	suite.note(std::string("Native FP64 support: ") + (has_fp64 ? "yes" : "no"));

	std::vector<ScenarioCase> scenarios;

	{
		auto c = make_base_constants(width, height, 20.0, 512);
		c.metric_type = static_cast<uint32_t>(MetricId::Schwarzschild);
		c.primary_disk.enabled = 1.0f;
		scenarios.push_back({"Schwarzschild_Disk", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 20.0, 512);
		c.metric_type = static_cast<uint32_t>(MetricId::Kerr);
		c.metric_spin = 0.9;
		c.horizon_radius = 1.0 + std::sqrt(1.0 - 0.81);
		scenarios.push_back({"Kerr", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 20.0, 512);
		c.metric_type = static_cast<uint32_t>(MetricId::KerrSchild);
		c.metric_spin = 0.7;
		c.horizon_radius = 1.0 + std::sqrt(1.0 - 0.49);
		scenarios.push_back({"KerrSchild", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 20.0, 512);
		c.metric_type = static_cast<uint32_t>(MetricId::ReissnerNordstrom);
		c.metric_charge = 0.6;
		c.horizon_radius = 1.0 + std::sqrt(1.0 - 0.36);
		scenarios.push_back({"ReissnerNordstrom", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 20.0, 512);
		c.metric_type = static_cast<uint32_t>(MetricId::KerrNewman);
		c.metric_spin = 0.5;
		c.metric_charge = 0.4;
		c.horizon_radius = 1.0 + std::sqrt(1.0 - 0.25 - 0.16);
		scenarios.push_back({"KerrNewman", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 20.0, 512);
		c.metric_type = static_cast<uint32_t>(MetricId::SchwarzschildDeSitter);
		c.cosmological_lambda = 1.0e-4;
		scenarios.push_back({"SchwarzschildDeSitter", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 18.0, 384);
		c.metric_type = static_cast<uint32_t>(MetricId::MorrisThorne);
		c.wormhole_throat = 2.0;
		scenarios.push_back({"MorrisThorne_Wormhole", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 25.0, 384);
		c.metric_type = static_cast<uint32_t>(MetricId::Alcubierre);
		c.warp_velocity = 1.5;
		c.warp_bubble_radius = 8.0;
		c.warp_wall_sharpness = 0.5;
		scenarios.push_back({"Alcubierre_Warp", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 20.0, 256);
		c.metric_type = static_cast<uint32_t>(MetricId::FLRW);
		c.cosmological_lambda = 0.05;
		scenarios.push_back({"FLRW", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 30.0, 256);
		c.metric_type = static_cast<uint32_t>(MetricId::LemaitreTolmanBondi);
		c.metric_mass = 0.0;
		c.cosmology.ltb_hubble0 = 0.005f;
		c.cosmology.ltb_void_radius = 20.0f;
		c.cosmology.ltb_void_width = 8.0f;
		c.cosmology.ltb_omega_inner = 0.3f;
		c.cosmology.ltb_omega_outer = 1.0f;
		scenarios.push_back({"LTB_Cosmology", c, {}, 0.92, 0.88});
	}
	{
		auto c = make_base_constants(width, height, 24.0, 384);
		c.metric_type = static_cast<uint32_t>(MetricId::TeVeS);
		c.teves_critical_acceleration = 1.0e-3;
		scenarios.push_back({"TeVeS", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 20.0, 384);
		c.metric_type = static_cast<uint32_t>(MetricId::NullConeQuantum);
		c.quantum_gamma0 = 1.0;
		c.quantum_alpha_loop = 1.0;
		c.quantum_chi_anom = 0.1;
		c.quantum_l_planck = 0.2;
		scenarios.push_back({"NullConeQuantum", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 20.0, 512);
		c.metric_type = static_cast<uint32_t>(MetricId::Kerr);
		c.metric_spin = 0.8;
		c.horizon_radius = 1.0 + std::sqrt(1.0 - 0.64);
		c.primary_disk.enabled = 1.0f;
		HydroDiskSettings hs;
		hs.model = HydroDiskModel::NovikovThorne;
		c.hydro_disk = hs.to_gpu_profile();
		HydroDiskShader::resolve_gpu_profile(c);
		scenarios.push_back({"NovikovThorne_Disk", c, {}, 0.94, 0.90});
	}
	{
		auto c = make_base_constants(width, height, 24.0, 384);
		c.metric_type = static_cast<uint32_t>(MetricId::Kerr);
		c.metric_spin = 0.6;
		c.horizon_radius = 1.0 + std::sqrt(1.0 - 0.36);
		c.primary_disk.enabled = 1.0f;
		HydroDiskSettings hs;
		hs.model = HydroDiskModel::FishboneMoncrief;
		hs.torus_inner_radius = 5.5f;
		hs.torus_center_radius = 10.5f;
		c.hydro_disk = hs.to_gpu_profile();
		HydroDiskShader::resolve_gpu_profile(c);
		scenarios.push_back({"FishboneMoncrief_Torus", c, {}, 0.92, 0.88});
	}
	{
		auto c = make_base_constants(width, height, 25.0, 384);
		c.metric_type = static_cast<uint32_t>(MetricId::Kerr);
		c.metric_spin = 0.9;
		c.horizon_radius = 1.0 + std::sqrt(1.0 - 0.81);
		JetSettings js;
		js.enabled = true;
		js.emission_model = JetEmissionModel::NonThermal;
		js.outer_radius_mass_units = 35.0f;
		js.max_samples = 16;
		c.jet = js.to_gpu_profile(1.0, 0.9, 1.477e4);
		scenarios.push_back({"BlandfordZnajek_Jet", c, {}, 0.92, 0.88});
	}
	{
		auto c = make_base_constants(width, height, 25.0, 384);
		c.metric_type = static_cast<uint32_t>(MetricId::Schwarzschild);
		c.dark_matter.halo_count = 1U;
		c.dark_matter.flags = DarkMatterFieldFlags::LENSING | DarkMatterFieldFlags::VISUALIZATION;
		c.dark_matter.lensing_strength = 1.0f;
		c.dark_matter.visual_intensity = 0.25f;
		c.dark_matter.step_fraction = 0.35f;
		c.dark_matter.halos[0].profile = 0U;
		c.dark_matter.halos[0].flags = DarkMatterHaloFlags::ENABLED | DarkMatterHaloFlags::LENSING | DarkMatterHaloFlags::VISUAL;
		c.dark_matter.halos[0].position_y = 6.0f;
		c.dark_matter.halos[0].mass_norm = 1.5f;
		c.dark_matter.halos[0].scale_radius = 4.0f;
		scenarios.push_back({"DarkMatter_Lensing", c, {}, 0.92, 0.88});
	}
	{
		auto c = make_base_constants(width, height, 24.0, 384);
		c.metric_type = static_cast<uint32_t>(MetricId::Kerr);
		c.metric_spin = 0.5;
		c.horizon_radius = 1.0 + std::sqrt(1.0 - 0.25);
		c.render_flags |= RenderFlags::ENABLE_3D_BODY_RAYTRACING;
		c.body_count = 1U;
		GpuBodyData sub{};
		sub.body_id = 1U;
		sub.preset_3d = 8U;
		sub.position = {6.0, 5.0, 0.0, 0.0};
		sub.mass = 0.35;
		sub.radius = 0.7;
		sub.spin_parameter = 0.4;
		sub.spin_axis = {0.0, 0.0, 1.0, 0.0};
		sub.orientation = {1.0, 0.0, 0.0, 0.0};
		sub.disk = AccretionDiskSettings{}.to_gpu_profile();
		sub.disk.enabled = 1.0f;
		scenarios.push_back({"MultiSource_Spacetime", c, {sub}, 0.92, 0.88});
	}
	{
		auto c = make_base_constants(width, height, 22.0, 384);
		c.metric_type = static_cast<uint32_t>(MetricId::Schwarzschild);
		c.render_flags |= RenderFlags::ENABLE_3D_BODY_RAYTRACING | RenderFlags::ENABLE_ATMOSPHERE_SCATTERING;
		c.body_count = 1U;
		c.sky.galaxies_enabled = 1U;
		c.sky.dust_enabled = 1U;
		GpuBodyData planet{};
		planet.body_id = 2U;
		planet.preset_3d = 0U;
		planet.geometry_model = 1U;
		planet.surface_texture_mode = 2U;
		planet.position = {5.0, 6.0, 0.5, 0.0};
		planet.mass = 0.01;
		planet.radius = 2.0;
		planet.orientation = {1.0, 0.0, 0.0, 0.0};
		planet.atmosphere_mode = 1U;
		planet.atmosphere_detail_level = 3U;
		planet.atmosphere_thickness = 0.25;
		planet.atmosphere_scale_height = 0.08f;
		planet.atmosphere_surface_density = 1.2f;
		planet.atmosphere_refractive_index_n0 = 0.002f;
		scenarios.push_back({"Body3D_RefractiveAtmo_Sky", c, {planet}, 0.92, 0.88});
	}

	struct ExecutionPath {
		const char* label;
		PrecisionMode precision;
		bool use_gpu;
	};
	const std::array<ExecutionPath, 5> target_paths{{
		{"GPU_DS", PrecisionMode::DoubleSingleEmulation, true},
		{"GPU_FP32", PrecisionMode::NativeFloat32, true},
		{"CPU_FP64", PrecisionMode::NativeFloat64, false},
		{"CPU_DS", PrecisionMode::DoubleSingleEmulation, false},
		{"CPU_FP32", PrecisionMode::NativeFloat32, false}
	}};

	std::vector<std::vector<GpuPixelOutput>> reference_frames(scenarios.size());

	suite.section("Reference FP64");
	Relativistic::Testing::log_gpu_progress(std::string("Running reference FP64 pass (") + (has_fp64 ? "GPU" : "CPU fallback") + ") across " + std::to_string(scenarios.size()) + " scenarios...");
	const auto ref_t0 = std::chrono::steady_clock::now();
	pipeline.set_gpu_compute_enabled(has_fp64);
	pipeline.set_precision_mode(PrecisionMode::NativeFloat64);

	for (size_t s_idx = 0; s_idx < scenarios.size(); ++s_idx) {
		const auto& sc = scenarios[s_idx];
		const auto sc_t0 = std::chrono::steady_clock::now();
		GpuCameraPushConstants ref_constants = sc.constants;
		ref_constants.precision_mode = static_cast<uint32_t>(PrecisionMode::NativeFloat64);
		pipeline.dispatch(ref_constants, sc.bodies, static_cast<uint32_t>(sc.bodies.size()));
		const auto ref_span = pipeline.framebuffer();
		reference_frames[s_idx].assign(ref_span.begin(), ref_span.end());
		const auto& ref_fb = reference_frames[s_idx];

		if (has_fp64) {
			suite.check(pipeline.telemetry().used_gpu_path, std::string(sc.name) + " GPU_FP64 reference used Vulkan compute");
		}
		suite.check(check_frame_finite(ref_fb), std::string(sc.name) + " FP64 reference full-screen output is finite");

		std::vector<GpuPixelOutput> ref_tiled;
		const bool ref_tile_ok = render_tiled_frame(pipeline, ref_constants, sc.bodies, ref_tiled);
		suite.check(ref_tile_ok, std::string(sc.name) + " GPU_FP64 tile dispatch succeeds");
		suite.check(check_frame_finite(ref_tiled), std::string(sc.name) + " GPU_FP64 tile output is finite");
		const double ref_tile_match = compute_status_match_ratio(ref_fb, ref_tiled);
		suite.check(ref_tile_match >= 0.99, std::string(sc.name) + " GPU_FP64 tile matches full-screen flags");
		const double sc_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - sc_t0).count();
		Relativistic::Testing::log_gpu_progress(
			"Reference [" + std::to_string(s_idx + 1) + "/" + std::to_string(scenarios.size()) + "] " + sc.name
			+ " (" + (pipeline.telemetry().used_gpu_path ? "GPU" : "CPU") + ", " + Relativistic::Testing::format_number(sc_elapsed, 3) + " s)"
		);
	}
	const double ref_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - ref_t0).count();
	suite.measure("reference_fp64_seconds", ref_elapsed, "s");

	const bool has_compute_device = pipeline.context().has_compute_device();
	for (const auto& path : target_paths) {
		suite.section(path.label);
		Relativistic::Testing::log_gpu_progress(std::string("Running ") + path.label + " across " + std::to_string(scenarios.size()) + " scenarios...");
		const auto path_t0 = std::chrono::steady_clock::now();
		pipeline.set_gpu_compute_enabled(path.use_gpu);
		pipeline.set_precision_mode(path.precision);

		for (size_t s_idx = 0; s_idx < scenarios.size(); ++s_idx) {
			const auto& sc = scenarios[s_idx];
			const auto& ref_fb = reference_frames[s_idx];
			const auto sc_t0 = std::chrono::steady_clock::now();
			GpuCameraPushConstants path_constants = sc.constants;
			path_constants.precision_mode = static_cast<uint32_t>(path.precision);
			pipeline.dispatch(path_constants, sc.bodies, static_cast<uint32_t>(sc.bodies.size()));
			const auto path_span = pipeline.framebuffer();
			const std::vector<GpuPixelOutput> path_fb(path_span.begin(), path_span.end());

			const std::string prefix = std::string(sc.name) + " " + path.label;
			if (path.use_gpu && has_compute_device) {
				suite.check(pipeline.telemetry().used_gpu_path, prefix + " used Vulkan compute");
			}
			suite.check(check_frame_finite(path_fb), prefix + " full-screen output is finite");

			const double threshold = (path.precision == PrecisionMode::NativeFloat32)
				? sc.min_status_match_fp32
				: sc.min_status_match_ds_cpu;
			const double status_ratio = compute_status_match_ratio(ref_fb, path_fb);
			suite.check(status_ratio >= threshold, prefix + " full-screen status_flags match GPU_FP64", "ratio=" + std::to_string(status_ratio));

			std::vector<GpuPixelOutput> path_tiled;
			const bool tile_ok = render_tiled_frame(pipeline, path_constants, sc.bodies, path_tiled);
			suite.check(tile_ok, prefix + " tile dispatch succeeds");
			suite.check(check_frame_finite(path_tiled), prefix + " tile output is finite");

			const double self_tile_ratio = compute_status_match_ratio(path_fb, path_tiled);
			suite.check(self_tile_ratio >= 0.98, prefix + " tile flags match own full-screen flags", "ratio=" + std::to_string(self_tile_ratio));

			const double ref_vs_tile_ratio = compute_status_match_ratio(ref_fb, path_tiled);
			suite.check(ref_vs_tile_ratio >= threshold, prefix + " tile status_flags match GPU_FP64", "ratio=" + std::to_string(ref_vs_tile_ratio));
			const double sc_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - sc_t0).count();
			Relativistic::Testing::log_gpu_progress(
				std::string(path.label) + " [" + std::to_string(s_idx + 1) + "/" + std::to_string(scenarios.size()) + "] " + sc.name
				+ " (" + (pipeline.telemetry().used_gpu_path ? "GPU" : "CPU") + ", match=" + Relativistic::Testing::format_number(status_ratio * 100.0, 2)
				+ "%, " + Relativistic::Testing::format_number(sc_elapsed, 3) + " s)"
			);
		}
		const double path_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - path_t0).count();
		suite.measure(std::string(path.label) + "_seconds", path_elapsed, "s");
	}

	return suite.finish();
}
