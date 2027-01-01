#include "support/test_harness.hpp"
#include "relativistic/core/simd.hpp"
#include "relativistic/core/math/geodesic_bundle.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <numeric>
#include <thread>
#include <vector>

struct ScalarGeodesicRay {
	double x[4];
	double p[4];
	double affine;
	double step;
	bool active;
	bool horizon;
	bool celestial;
};

void scalar_rk4_step(
	ScalarGeodesicRay& ray,
	double mass,
	double c = 1.0,
	double G = 1.0
) noexcept {
	if (!ray.active) return;

	const double r_s = 2.0 * G * mass / (c * c);
	const double dt = ray.step;

	const auto eval = [&](const double rx[4], const double rp[4], double dx[4], double dp[4]) noexcept {
		dx[0] = rp[0];
		dx[1] = rp[1];
		dx[2] = rp[2];
		dx[3] = rp[3];

		const double r = std::max(rx[1], r_s * 1.0001);
		const double theta = rx[2];
		const double sin_t = std::sin(theta);
		const double cos_t = std::cos(theta);
		const double sin2_t = sin_t * sin_t;
		const double factor = 1.0 - r_s / r;
		const double safe_f = std::max(factor, 1e-9);
		const double r2 = r * r;

		const double g001 = r_s / (2.0 * r2 * safe_f);
		const double g100 = (c * c * r_s * safe_f) / (2.0 * r2);
		const double g111 = -g001;
		const double g122 = -r * safe_f;
		const double g133 = -r * safe_f * sin2_t;
		const double g212 = 1.0 / r;
		const double g233 = -sin_t * cos_t;
		const double g313 = 1.0 / r;
		const double g323 = cos_t / (std::abs(sin_t) < 1e-9 ? 1e-9 : sin_t);

		dp[0] = -2.0 * g001 * rp[0] * rp[1];
		dp[1] = -(g100 * rp[0] * rp[0] + g111 * rp[1] * rp[1] + g122 * rp[2] * rp[2] + g133 * rp[3] * rp[3]);
		dp[2] = -(2.0 * g212 * rp[1] * rp[2] + g233 * rp[3] * rp[3]);
		dp[3] = -2.0 * (g313 * rp[1] * rp[3] + g323 * rp[2] * rp[3]);
	};

	double k1_dx[4], k1_dp[4];
	eval(ray.x, ray.p, k1_dx, k1_dp);

	double s2_x[4], s2_p[4];
	for (int i = 0; i < 4; ++i) {
		s2_x[i] = ray.x[i] + 0.5 * dt * k1_dx[i];
		s2_p[i] = ray.p[i] + 0.5 * dt * k1_dp[i];
	}
	double k2_dx[4], k2_dp[4];
	eval(s2_x, s2_p, k2_dx, k2_dp);

	double s3_x[4], s3_p[4];
	for (int i = 0; i < 4; ++i) {
		s3_x[i] = ray.x[i] + 0.5 * dt * k2_dx[i];
		s3_p[i] = ray.p[i] + 0.5 * dt * k2_dp[i];
	}
	double k3_dx[4], k3_dp[4];
	eval(s3_x, s3_p, k3_dx, k3_dp);

	double s4_x[4], s4_p[4];
	for (int i = 0; i < 4; ++i) {
		s4_x[i] = ray.x[i] + dt * k3_dx[i];
		s4_p[i] = ray.p[i] + dt * k3_dp[i];
	}
	double k4_dx[4], k4_dp[4];
	eval(s4_x, s4_p, k4_dx, k4_dp);

	for (int i = 0; i < 4; ++i) {
		ray.x[i] += (dt / 6.0) * (k1_dx[i] + 2.0 * k2_dx[i] + 2.0 * k3_dx[i] + k4_dx[i]);
		ray.p[i] += (dt / 6.0) * (k1_dp[i] + 2.0 * k2_dp[i] + 2.0 * k3_dp[i] + k4_dp[i]);
	}
	ray.affine += dt;

	if (ray.x[1] <= r_s * 1.001) {
		ray.horizon = true;
		ray.active = false;
	} else if (ray.x[1] >= 50.0 * r_s) {
		ray.celestial = true;
		ray.active = false;
	}
}

namespace {

struct TimingStats {
	double min_ms{0.0};
	double max_ms{0.0};
	double median_ms{0.0};
	double mean_ms{0.0};
	double stddev_ms{0.0};
};

[[nodiscard]] TimingStats compute_timing_stats(const std::vector<double>& samples) noexcept {
	TimingStats stats;
	if (samples.empty()) {
		return stats;
	}
	std::vector<double> sorted = samples;
	std::sort(sorted.begin(), sorted.end());
	stats.min_ms = sorted.front();
	stats.max_ms = sorted.back();
	const size_t n = sorted.size();
	stats.median_ms = (n % 2 == 0)
		? 0.5 * (sorted[n / 2 - 1] + sorted[n / 2])
		: sorted[n / 2];
	const double sum = std::accumulate(sorted.begin(), sorted.end(), 0.0);
	stats.mean_ms = sum / static_cast<double>(n);
	double sq_sum = 0.0;
	for (double v : sorted) {
		const double d = v - stats.mean_ms;
		sq_sum += d * d;
	}
	stats.stddev_ms = std::sqrt(sq_sum / static_cast<double>(n));
	return stats;
}

[[nodiscard]] double null_condition_residual(
	const std::array<double, 4>& x,
	const std::array<double, 4>& p,
	double mass
) noexcept {
	const double r_s = 2.0 * mass;
	const double r = std::max(x[1], r_s * 1.0001);
	const double f = std::max(1.0 - r_s / r, 1e-9);
	const double sin_t = std::sin(x[2]);
	const double g00 = -f;
	const double g11 = 1.0 / f;
	const double g22 = r * r;
	const double g33 = r * r * sin_t * sin_t;
	return std::abs(g00 * p[0] * p[0] + g11 * p[1] * p[1] + g22 * p[2] * p[2] + g33 * p[3] * p[3]);
}

template <size_t Width>
struct BundleComparison {
	double max_pos_rel_dev{0.0};
	double max_mom_rel_dev{0.0};
	double max_affine_abs_dev{0.0};
	double max_null_residual{0.0};
	size_t mask_mismatches{0};
	size_t active_rays{0};
};

template <size_t Width>
[[nodiscard]] BundleComparison<Width> compare_bundles(
	const std::vector<Relativistic::Core::GeodesicBundle<double, Width>>& bundles,
	const std::vector<ScalarGeodesicRay>& reference,
	double mass
) noexcept {
	BundleComparison<Width> result;
	const size_t total_rays = reference.size();
	for (size_t i = 0; i < total_rays; ++i) {
		const size_t b_idx = i / Width;
		const size_t lane = i % Width;
		const auto& bundle = bundles[b_idx];
		const auto& ref = reference[i];

		const auto pos = bundle.get_position(lane);
		const auto mom = bundle.get_momentum(lane);
		for (size_t mu = 0; mu < 4; ++mu) {
			const double pos_scale = std::max(std::abs(ref.x[mu]), 1e-12);
			const double pos_rel = std::abs(pos[mu] - ref.x[mu]) / pos_scale;
			if (!(pos_rel <= result.max_pos_rel_dev)) {
				result.max_pos_rel_dev = pos_rel;
			}
			const double mom_scale = std::max(std::abs(ref.p[mu]), 1e-12);
			const double mom_rel = std::abs(mom[mu] - ref.p[mu]) / mom_scale;
			if (!(mom_rel <= result.max_mom_rel_dev)) {
				result.max_mom_rel_dev = mom_rel;
			}
		}

		const double affine_diff = std::abs(bundle.affine_parameter[lane] - ref.affine);
		if (!(affine_diff <= result.max_affine_abs_dev)) {
			result.max_affine_abs_dev = affine_diff;
		}

		if (bundle.active_mask[lane] != ref.active
			|| bundle.horizon_mask[lane] != ref.horizon
			|| bundle.celestial_mask[lane] != ref.celestial) {
			++result.mask_mismatches;
		}

		if (bundle.active_mask[lane]) {
			++result.active_rays;
			const double residual = null_condition_residual(pos, mom, mass);
			if (!(residual <= result.max_null_residual)) {
				result.max_null_residual = residual;
			}
		}
	}
	return result;
}

}

int main() {
	using namespace Relativistic::Core;
	using namespace Relativistic::Testing;

	TestSuite suite(
		"benchmark_simd_bundle",
		"Validates 4-wide and 8-wide GeodesicBundle Schwarzschild RK4 integration against an independent scalar reference and measures bundle throughput."
	);

	constexpr size_t NUM_RAYS = 16384;
	constexpr size_t NUM_STEPS = 100;
	constexpr size_t TIMED_RUNS = 5;
	constexpr double M = 1.0;
	constexpr double r_start = 25.0;
	constexpr double theta = 0.5 * std::numbers::pi_v<double>;
	constexpr double dt = 0.01;
	constexpr double total_ray_steps = static_cast<double>(NUM_RAYS) * static_cast<double>(NUM_STEPS);

	const auto init_scalar_rays = [&]() {
		std::vector<ScalarGeodesicRay> rays(NUM_RAYS);
		const double f = 1.0 - 2.0 * M / r_start;
		for (size_t i = 0; i < NUM_RAYS; ++i) {
			const double b = 3.0 + (static_cast<double>(i) / static_cast<double>(NUM_RAYS - 1)) * 10.0;
			const double pr = -std::sqrt(std::max(0.0, 1.0 - f * (b * b) / (r_start * r_start)));
			rays[i] = ScalarGeodesicRay{
				.x = {0.0, r_start, theta, 0.0},
				.p = {1.0 / f, pr, 0.0, b / (r_start * r_start)},
				.affine = 0.0,
				.step = dt,
				.active = true,
				.horizon = false,
				.celestial = false
			};
		}
		return rays;
	};

	const auto init_bundles = []<size_t Width>() {
		constexpr size_t bundle_count = NUM_RAYS / Width;
		std::vector<GeodesicBundle<double, Width>> bundles(bundle_count);
		const double f = 1.0 - 2.0 * M / r_start;
		for (size_t b_idx = 0; b_idx < bundle_count; ++b_idx) {
			for (size_t lane = 0; lane < Width; ++lane) {
				const size_t ray_idx = b_idx * Width + lane;
				const double b = 3.0 + (static_cast<double>(ray_idx) / static_cast<double>(NUM_RAYS - 1)) * 10.0;
				const double pr = -std::sqrt(std::max(0.0, 1.0 - f * (b * b) / (r_start * r_start)));
				bundles[b_idx].set_ray(
					lane,
					{0.0, r_start, theta, 0.0},
					{1.0 / f, pr, 0.0, b / (r_start * r_start)},
					dt
				);
			}
		}
		return bundles;
	};

	suite.section("Correctness against scalar reference");

	std::vector<ScalarGeodesicRay> scalar_ref = init_scalar_rays();
	for (size_t step = 0; step < NUM_STEPS; ++step) {
		for (size_t i = 0; i < NUM_RAYS; ++i) {
			scalar_rk4_step(scalar_ref[i], M);
		}
	}

	double scalar_max_null = 0.0;
	for (const auto& ray : scalar_ref) {
		if (ray.active) {
			const double res = null_condition_residual(
				{ray.x[0], ray.x[1], ray.x[2], ray.x[3]},
				{ray.p[0], ray.p[1], ray.p[2], ray.p[3]},
				M
			);
			if (!(res <= scalar_max_null)) {
				scalar_max_null = res;
			}
		}
	}
	suite.check_at_most(scalar_max_null, 1e-7, "Scalar reference preserves the null condition for all active rays");

	auto bundles4d = init_bundles.template operator()<4>();
	for (size_t step = 0; step < NUM_STEPS; ++step) {
		for (auto& bundle : bundles4d) {
			bundle.step_rk4_schwarzschild(M);
		}
	}
	const auto cmp4 = compare_bundles(bundles4d, scalar_ref, M);
	suite.check_at_most(cmp4.max_pos_rel_dev, 1e-9, "4-wide bundle positions match scalar reference within relative tolerance");
	suite.check_at_most(cmp4.max_mom_rel_dev, 1e-9, "4-wide bundle momenta match scalar reference within relative tolerance");
	suite.check_at_most(cmp4.max_affine_abs_dev, 1e-12, "4-wide bundle affine parameter matches scalar reference");
	suite.check(cmp4.mask_mismatches == 0, "4-wide bundle lane masks match scalar reference",
		"mismatches=" + std::to_string(cmp4.mask_mismatches));
	suite.check_at_most(cmp4.max_null_residual, 1e-7, "4-wide bundle preserves the null condition for all active rays");

	auto bundles8d = init_bundles.template operator()<8>();
	for (size_t step = 0; step < NUM_STEPS; ++step) {
		for (auto& bundle : bundles8d) {
			bundle.step_rk4_schwarzschild(M);
		}
	}
	const auto cmp8 = compare_bundles(bundles8d, scalar_ref, M);
	suite.check_at_most(cmp8.max_pos_rel_dev, 1e-9, "8-wide bundle positions match scalar reference within relative tolerance");
	suite.check_at_most(cmp8.max_mom_rel_dev, 1e-9, "8-wide bundle momenta match scalar reference within relative tolerance");
	suite.check_at_most(cmp8.max_affine_abs_dev, 1e-12, "8-wide bundle affine parameter matches scalar reference");
	suite.check(cmp8.mask_mismatches == 0, "8-wide bundle lane masks match scalar reference",
		"mismatches=" + std::to_string(cmp8.mask_mismatches));
	suite.check_at_most(cmp8.max_null_residual, 1e-7, "8-wide bundle preserves the null condition for all active rays");

	suite.section("Throughput benchmark");
	suite.note("Hardware concurrency: " + std::to_string(std::thread::hardware_concurrency()) + " threads; execution path: single-threaded CPU");
	suite.note("Workload: " + std::to_string(NUM_RAYS) + " rays x " + std::to_string(NUM_STEPS) + " RK4 steps (1 warm-up pass discarded, " + std::to_string(TIMED_RUNS) + " timed passes)");

	const auto benchmark_runner = [&](auto&& run_once) {
		run_once();
		std::vector<double> timings;
		timings.reserve(TIMED_RUNS);
		for (size_t run = 0; run < TIMED_RUNS; ++run) {
			const auto t0 = std::chrono::steady_clock::now();
			run_once();
			const auto t1 = std::chrono::steady_clock::now();
			timings.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
		}
		return compute_timing_stats(timings);
	};

	const auto scalar_stats = benchmark_runner([&]() {
		auto rays = init_scalar_rays();
		for (size_t step = 0; step < NUM_STEPS; ++step) {
			for (size_t i = 0; i < NUM_RAYS; ++i) {
				scalar_rk4_step(rays[i], M);
			}
		}
	});

	const auto bundle4_stats = benchmark_runner([&]() {
		auto bundles = init_bundles.template operator()<4>();
		for (size_t step = 0; step < NUM_STEPS; ++step) {
			for (auto& bundle : bundles) {
				bundle.step_rk4_schwarzschild(M);
			}
		}
	});

	const auto bundle8_stats = benchmark_runner([&]() {
		auto bundles = init_bundles.template operator()<8>();
		for (size_t step = 0; step < NUM_STEPS; ++step) {
			for (auto& bundle : bundles) {
				bundle.step_rk4_schwarzschild(M);
			}
		}
	});

	const auto record_stats = [&](const std::string& prefix, const TimingStats& stats) {
		suite.measure(prefix + " min", stats.min_ms, "ms");
		suite.measure(prefix + " max", stats.max_ms, "ms");
		suite.measure(prefix + " median", stats.median_ms, "ms");
		suite.measure(prefix + " mean", stats.mean_ms, "ms");
		suite.measure(prefix + " stddev", stats.stddev_ms, "ms");
		const double mray_steps_per_s = (total_ray_steps / 1.0e6) / std::max(stats.min_ms * 1.0e-3, 1e-12);
		suite.measure(prefix + " throughput", mray_steps_per_s, "Mray-steps/s");
	};

	record_stats("scalar", scalar_stats);
	record_stats("bundle_4d", bundle4_stats);
	record_stats("bundle_8d", bundle8_stats);

	suite.measure("speedup_4d_vs_scalar", scalar_stats.min_ms / std::max(bundle4_stats.min_ms, 1e-12), "x");
	suite.measure("speedup_8d_vs_scalar", scalar_stats.min_ms / std::max(bundle8_stats.min_ms, 1e-12), "x");

	return suite.finish();
}
