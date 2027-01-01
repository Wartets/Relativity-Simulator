#include "support/test_harness.hpp"
#include "support/gpu_test_utils.hpp"
#include "relativistic/render/geodesic_compute_pipeline.hpp"
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

using Relativistic::Testing::TestSuite;

int main() {
	using namespace Relativistic::Render;

	TestSuite suite(
		"schwarzschild_shadow_render",
		"Verifies the rendered shadow of a Schwarzschild black hole seen from r = 50 M: the angular radius of the shadow edge found along the central row of a 128 by 128 frame agrees with the analytic critical angle asin(3 sqrt(3) M sqrt(1 - 2M/r) / r) within 5 percent."
	);

	const double mass = 1.0;
	const double r_obs = 50.0;

	const double critical_impact = 3.0 * std::sqrt(3.0) * mass;
	const double critical_angle = std::asin((critical_impact * std::sqrt(1.0 - 2.0 * mass / r_obs)) / r_obs);

	constexpr uint32_t width = 128;
	constexpr uint32_t height = 128;
	constexpr double fov_rad = 0.4;
	GeodesicPipelineConfig config{
		.width = width,
		.height = height,
		.precision = PrecisionMode::NativeFloat64,
		.metric = MetricId::Schwarzschild,
		.field_of_view_deg = fov_rad * 180.0 / std::numbers::pi_v<double>,
		.max_steps = 512,
		.initial_step = -0.05,
		.headless = true
	};
	VulkanPipelineCache::set_console_progress(true);
	const std::array<PrecisionMode, 3> warmup_precisions{
		PrecisionMode::NativeFloat64,
		PrecisionMode::DoubleSingleEmulation,
		PrecisionMode::NativeFloat32
	};
	{
		VulkanContext probe_context;
		static_cast<void>(probe_context.initialize(true, true, false));
		Relativistic::Testing::prepare_gpu_shader_cache(suite, probe_context, warmup_precisions, false);
		probe_context.shutdown();
	}
	Relativistic::Testing::log_gpu_progress("Initializing GeodesicComputePipeline...");
	GeodesicComputePipeline pipeline(config);

	GpuCameraPushConstants constants{};
	constants.gpu_specialized_pipelines = 0U;
	constants.observer_position = {0.0, r_obs, std::numbers::pi_v<double> * 0.5, 0.0};
	constants.tetrad_e0 = {1.0, 0.0, 0.0, 0.0};
	constants.tetrad_e1 = {0.0, -1.0, 0.0, 0.0};
	constants.tetrad_e2 = {0.0, 0.0, 1.0, 0.0};
	constants.tetrad_e3 = {0.0, 0.0, 0.0, 1.0};
	constants.screen_width = width;
	constants.screen_height = height;
	constants.field_of_view_rad = fov_rad;
	constants.projection_mode = 0U;
	constants.primary_disk.enabled = 0.0f;
	constants.metric_mass = mass;
	constants.horizon_radius = 2.0 * mass;
	constants.escape_radius = 100.0;
	constants.initial_step_size = -0.05;
	constants.max_integration_steps = 512;

	suite.section("Shadow edge");
	Relativistic::Testing::log_gpu_progress("Dispatching reference shadow frame (128x128)...");
	const auto ref_t0 = std::chrono::steady_clock::now();
	pipeline.dispatch(constants);
	const double ref_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - ref_t0).count();
	suite.measure("reference_dispatch_seconds", ref_elapsed, "s");
	suite.note(std::string("GPU compute path used: ") + (pipeline.telemetry().used_gpu_path ? "yes" : "no"));
	const auto framebuffer = pipeline.framebuffer();
	const size_t center_row = height / 2;
	size_t boundary = 0;
	for (size_t x = width / 2; x < width; ++x) {
		if (framebuffer[center_row * width + x].status_flags == PixelFlags::CELESTIAL_HIT) {
			boundary = x;
			break;
		}
	}
	suite.check(boundary > width / 2, "a celestial pixel exists to the right of the shadow centre");
	if (boundary <= width / 2) {
		return suite.finish();
	}

	const double u = ((static_cast<double>(boundary) + 0.5) / static_cast<double>(width) * 2.0 - 1.0);
	const double measured_angle = std::atan(u * std::tan(fov_rad * 0.5));
	suite.measure("measured_angular_radius", measured_angle, "rad");
	suite.measure("analytic_angular_radius", critical_angle, "rad");
	suite.check_relative(measured_angle, critical_angle, 0.05, "the rendered shadow radius matches the analytic critical angle within 5 percent");

	const std::vector<GpuPixelOutput> reference_frame(framebuffer.begin(), framebuffer.end());

	suite.section("Cross-pipeline shadow parity");
	struct PathSpec {
		const char* name;
		PrecisionMode precision;
		bool use_gpu;
	};
	const std::array<PathSpec, 5> paths{{
		{"GPU DoubleSingle", PrecisionMode::DoubleSingleEmulation, true},
		{"GPU FP32", PrecisionMode::NativeFloat32, true},
		{"CPU FP64", PrecisionMode::NativeFloat64, false},
		{"CPU DoubleSingle", PrecisionMode::DoubleSingleEmulation, false},
		{"CPU FP32", PrecisionMode::NativeFloat32, false}
	}};

	for (const auto& path : paths) {
		Relativistic::Testing::log_gpu_progress(std::string("Dispatching shadow path: ") + path.name);
		const auto path_t0 = std::chrono::steady_clock::now();
		pipeline.set_gpu_compute_enabled(path.use_gpu);
		pipeline.set_precision_mode(path.precision);
		GpuCameraPushConstants path_constants = constants;
		path_constants.precision_mode = static_cast<uint32_t>(path.precision);
		pipeline.dispatch(path_constants);
		const double path_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - path_t0).count();
		Relativistic::Testing::log_gpu_progress(
			std::string("Completed shadow path ") + path.name + " (" + (pipeline.telemetry().used_gpu_path ? "GPU" : "CPU") + ") in "
			+ Relativistic::Testing::format_number(path_elapsed, 3) + " s"
		);
		const auto path_fb = pipeline.framebuffer();
		suite.check(path_fb.size() == reference_frame.size(), std::string(path.name) + " produces a complete frame");

		bool all_finite = true;
		size_t matching_flags = 0;
		size_t path_boundary = 0;
		for (size_t i = 0; i < path_fb.size(); ++i) {
			const auto& px = path_fb[i];
			if (!std::isfinite(px.r) || !std::isfinite(px.g) || !std::isfinite(px.b) || !std::isfinite(px.a)
				|| !std::isfinite(px.redshift) || !std::isfinite(px.affine_parameter)) {
				all_finite = false;
			}
			if (px.status_flags == reference_frame[i].status_flags) {
				++matching_flags;
			}
		}
		for (size_t x = width / 2; x < width; ++x) {
			if (path_fb[center_row * width + x].status_flags == PixelFlags::CELESTIAL_HIT) {
				path_boundary = x;
				break;
			}
		}
		suite.check(all_finite, std::string(path.name) + " produces finite pixel outputs");
		suite.check(path_boundary > width / 2, std::string(path.name) + " detects a celestial shadow edge");
		if (path_boundary > width / 2) {
			const double path_u = ((static_cast<double>(path_boundary) + 0.5) / static_cast<double>(width) * 2.0 - 1.0);
			const double path_angle = std::atan(path_u * std::tan(fov_rad * 0.5));
			suite.check_relative(path_angle, critical_angle, 0.05, std::string(path.name) + " shadow radius matches analytic angle within 5 percent");
		}
		const double flag_ratio = static_cast<double>(matching_flags) / static_cast<double>(reference_frame.size());
		suite.check(flag_ratio > 0.95, std::string(path.name) + " status flags match GPU FP64 reference above 95 percent");
	}

	return suite.finish();
}
