#pragma once

#include "relativistic/core/schwarzschild_null_integrator.hpp"
#include "relativistic/core/thread_pool.hpp"
#include "relativistic/dark_matter/dark_matter_field.hpp"
#include "relativistic/magnetosphere/blandford_znajek.hpp"
#include "relativistic/observer/direction_projection.hpp"
#include "relativistic/render/accretion_disk/accretion_disk_model.hpp"
#include "relativistic/render/accretion_disk/hydro_disk_shading.hpp"
#include "relativistic/render/color_tonemapping.hpp"
#include "relativistic/render/double_single.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/skybox/skybox_cache.hpp"
#include "relativistic/render/skybox/skybox_renderer.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <numbers>
#include <span>
#include <thread>
#include <type_traits>
#include <vector>

namespace Relativistic::Render {

[[nodiscard]] inline DoubleSingle tanh(const DoubleSingle& x) noexcept {
	return ds_tanh(x);
}

[[nodiscard]] inline DoubleSingle hypot(const DoubleSingle& x, const DoubleSingle& y) noexcept {
	return ds_sqrt(x * x + y * y);
}

[[nodiscard]] inline DoubleSingle tan(const DoubleSingle& x) noexcept {
	DoubleSingle s, c;
	ds_sincos(x, s, c);
	const DoubleSingle eps(1e-30f);
	const DoubleSingle safe_c = (ds_abs(c) > eps) ? c : ((c.hi >= 0.0f) ? eps : -eps);
	return s / safe_c;
}

[[nodiscard]] inline DoubleSingle asin(const DoubleSingle& x) noexcept {
	const DoubleSingle xc = ds_clamp(x, DoubleSingle(-1.0f), DoubleSingle(1.0f));
	return ds_atan2(xc, ds_sqrt(ds_max(DoubleSingle(1.0f) - xc * xc, DoubleSingle(0.0f))));
}

struct RaytraceCommon {
	struct RowWindow {
		size_t first{0};
		size_t last{0};
		size_t count{0};
	};

	[[nodiscard]] static RowWindow resolve_row_window(const GpuCameraPushConstants& params) noexcept {
		const size_t height = params.screen_height;
		if (params.dispatch_row_count == 0U) {
			return RowWindow{0, height, height};
		}
		const size_t first = std::min<size_t>(params.dispatch_row_offset, height);
		const size_t last = std::min<size_t>(first + params.dispatch_row_count, height);
		return RowWindow{first, last, last - first};
	}

	[[nodiscard]] static bool requires_exact_metric_path(const GpuCameraPushConstants& params) noexcept {
		if (params.metric_mass <= 0.0) {
			return false;
		}
		const double mass_scale = std::max(params.metric_mass, 1e-4);
		const bool is_spin_family = (params.metric_type == 2U || params.metric_type == 3U || params.metric_type == 5U);
		const bool has_significant_spin = is_spin_family && std::abs(params.metric_spin) > 1e-9 * mass_scale;
		const bool is_charge_family = (params.metric_type == 4U || params.metric_type == 5U);
		const bool has_significant_charge = is_charge_family && std::abs(params.metric_charge) > 1e-9 * mass_scale;
		const bool has_cosmological_term = (params.metric_type == 6U) && (std::abs(params.cosmological_lambda) > 1e-18);
		const bool is_quantum_metric = (params.metric_type == 17U);
		return has_significant_spin || has_significant_charge || has_cosmological_term || is_quantum_metric;
	}

	[[nodiscard]] static double kerr_isco_radius(double m, double a_spin) noexcept {
		const double a_star = std::clamp(a_spin / std::max(m, 1e-12), -0.9999999, 0.9999999);
		const double abs_a = std::abs(a_star);
		const double orbit_sign = (a_star >= 0.0) ? -1.0 : 1.0;
		const double cbrt_term = std::cbrt(std::max(1.0 - abs_a * abs_a, 0.0));
		const double z1 = 1.0 + cbrt_term * (std::cbrt(1.0 + abs_a) + std::cbrt(1.0 - abs_a));
		const double z2 = std::sqrt(3.0 * abs_a * abs_a + z1 * z1);
		const double r_isco_over_m = 3.0 + z2 + orbit_sign * std::sqrt(std::max((3.0 - z1) * (3.0 + z1 + 2.0 * z2), 0.0));
		return r_isco_over_m * m;
	}

	template <typename Scalar = double>
	[[nodiscard]] static std::array<Scalar, 3> spherical_to_cartesian(const Scalar& r, const Scalar& theta, const Scalar& phi) noexcept {
		using std::sin;
		using std::cos;
		const Scalar sin_t = sin(theta);
		return {r * sin_t * cos(phi), r * sin_t * sin(phi), r * cos(theta)};
	}

	[[nodiscard]] static bool uses_novikov_thorne_disk(const GpuCameraPushConstants& params) noexcept {
		return params.hydro_disk.model == static_cast<uint32_t>(HydroDiskModel::NovikovThorne);
	}

	[[nodiscard]] static bool uses_fishbone_moncrief_disk(const GpuCameraPushConstants& params) noexcept {
		return params.hydro_disk.model == static_cast<uint32_t>(HydroDiskModel::FishboneMoncrief);
	}

	static void accumulate_jet_segment(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& from,
		const std::array<double, 3>& to,
		double& accum_r,
		double& accum_g,
		double& accum_b,
		double& throughput,
		uint32_t& status
	) noexcept {
		if (params.jet.enabled < 0.5f) {
			return;
		}
		const auto segment = Magnetosphere::JetEmissionIntegrator::integrate(params.jet, from, to);
		if (!segment.active) {
			return;
		}
		accum_r += throughput * segment.radiance[0];
		accum_g += throughput * segment.radiance[1];
		accum_b += throughput * segment.radiance[2];
		throughput *= segment.transmittance;
		status |= PixelFlags::JET_EMISSION_HIT;
	}

	static void accumulate_novikov_thorne_crossing(
		const GpuCameraPushConstants& params,
		const GpuDiskProfile& disk,
		const DiskSurfacePoint& point,
		double& accum_r,
		double& accum_g,
		double& accum_b,
		double& throughput
	) noexcept {
		const auto& context = HydroDiskShader::context(params.hydro_disk, point.mass, point.spin, point.inner_radius, point.outer_radius);
		const auto shaded = context.shade_thin_disk(disk, point);
		accum_r += throughput * static_cast<double>(shaded.radiance[0]);
		accum_g += throughput * static_cast<double>(shaded.radiance[1]);
		accum_b += throughput * static_cast<double>(shaded.radiance[2]);
		throughput *= (1.0 - shaded.opacity);
	}

	static void accumulate_fishbone_moncrief_segment(
		const GpuCameraPushConstants& params,
		const GpuDiskProfile& disk,
		double mass,
		double spin,
		double inner_radius,
		double outer_radius,
		const std::array<double, 3>& from,
		const std::array<double, 3>& to,
		double angular_momentum_ratio,
		double& accum_r,
		double& accum_g,
		double& accum_b,
		double& throughput,
		double& redshift,
		uint32_t& status
	) noexcept {
		const auto& context = HydroDiskShader::context(params.hydro_disk, mass, spin, inner_radius, outer_radius);
		const auto segment = context.integrate_segment(disk, from, to, angular_momentum_ratio, params.spectral_lut_enabled != 0U, params.spectral_lut_size);
		if (segment.opacity <= 1e-6) {
			return;
		}
		accum_r += throughput * segment.radiance[0];
		accum_g += throughput * segment.radiance[1];
		accum_b += throughput * segment.radiance[2];
		throughput *= (1.0 - segment.opacity);
		redshift = segment.redshift;
		status |= PixelFlags::ACCRETION_DISK_HIT;
	}

	static void accumulate_thin_disk_crossing(
		const GpuCameraPushConstants& params,
		const GpuDiskProfile& disk_profile,
		double mass,
		double spin,
		double inner_radius,
		double outer_radius,
		double r_cross,
		double phi_cross,
		double l_over_e,
		double detail_scale,
		double& accum_r,
		double& accum_g,
		double& accum_b,
		double& throughput,
		double& redshift_rec,
		uint32_t& status
	) noexcept {
		status |= PixelFlags::ACCRETION_DISK_HIT;
		const double g_doppler = AccretionDiskModel::redshift_at(mass, spin, r_cross, l_over_e);
		redshift_rec = g_doppler;
		const DiskSurfacePoint point{
			.mass = mass,
			.spin = spin,
			.inner_radius = inner_radius,
			.outer_radius = outer_radius,
			.radius = r_cross,
			.azimuth = phi_cross,
			.redshift = g_doppler,
			.time = params.time,
			.detail_scale = detail_scale,
			.spectral_lut_enabled = (params.spectral_lut_enabled != 0U),
			.spectral_lut_size = params.spectral_lut_size
		};
		if (uses_novikov_thorne_disk(params)) {
			accumulate_novikov_thorne_crossing(params, disk_profile, point, accum_r, accum_g, accum_b, throughput);
		} else {
			const auto shaded = AccretionDiskModel::shade(disk_profile, point);
			accum_r += throughput * static_cast<double>(shaded.radiance[0]);
			accum_g += throughput * static_cast<double>(shaded.radiance[1]);
			accum_b += throughput * static_cast<double>(shaded.radiance[2]);
			throughput *= (1.0 - shaded.opacity);
		}
	}

	static void compute_body_radial_bounds(
		std::span<const GpuBodyData> bodies,
		bool include_subsidiary_disk,
		double& min_body_r,
		double& max_body_r
	) noexcept {
		min_body_r = 1e30;
		max_body_r = -1e30;
		for (const auto& b : bodies) {
			const double radius = std::max(b.radius, 1e-6);
			const double oblateness = std::clamp(b.oblateness_ratio, 0.1, 5.0);
			const double subsidiary_disk_extent = (include_subsidiary_disk && b.preset_3d == 8U) ? (24.0 * std::max(b.mass, 1e-6)) : 0.0;
			const double bound_r = std::max(radius * std::max(1.0, oblateness), subsidiary_disk_extent) * 1.2;
			const double d = std::sqrt(b.position[0] * b.position[0] + b.position[1] * b.position[1] + b.position[2] * b.position[2]);
			min_body_r = std::min(min_body_r, std::max(0.0, d - bound_r));
			max_body_r = std::max(max_body_r, d + bound_r);
		}
	}

	[[nodiscard]] static std::span<const uint32_t> tile_body_candidates(
		size_t width,
		size_t x,
		size_t y,
		std::span<const uint32_t> tile_offsets,
		std::span<const uint32_t> tile_counts,
		std::span<const uint32_t> candidate_pool
	) noexcept {
		if (tile_offsets.empty() || tile_counts.empty() || candidate_pool.empty()) {
			return {};
		}
		const size_t mask_tiles_x = (width + 31) / 32;
		const size_t tile_idx = (y / 32) * mask_tiles_x + (x / 32);
		if (tile_idx < tile_counts.size() && tile_counts[tile_idx] > 0U && tile_idx < tile_offsets.size()) {
			const size_t pool_begin = tile_offsets[tile_idx];
			const size_t pool_count = tile_counts[tile_idx];
			if (pool_begin + pool_count <= candidate_pool.size()) {
				return std::span<const uint32_t>(candidate_pool.data() + pool_begin, pool_count);
			}
		}
		return {};
	}

	template <typename RectFn, typename TileFn>
	static void parallel_dispatch_work(
		size_t width,
		size_t height,
		bool use_tiling,
		Core::ThreadPool* pool,
		bool use_per_frame_threads,
		const std::atomic<bool>* cancel_flag,
		RectFn&& render_rect,
		TileFn&& render_tile
	) noexcept {
		auto render_slice = [&](size_t y_start, size_t y_end) noexcept {
			render_rect(0, width, y_start, y_end);
		};
		auto render_tile_range = [&](size_t t_start, size_t t_end) noexcept {
			constexpr size_t TILE = 32;
			const size_t tiles_x = (width + TILE - 1) / TILE;
			for (size_t t = t_start; t < t_end; ++t) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				const size_t tx = (t % tiles_x) * TILE;
				const size_t ty = (t / tiles_x) * TILE;
				render_tile(t, tx, std::min(tx + TILE, width), ty, std::min(ty + TILE, height));
			}
		};

		constexpr size_t TILE_DIM = 32;
		const size_t total_tiles = ((width + TILE_DIM - 1) / TILE_DIM) * ((height + TILE_DIM - 1) / TILE_DIM);
		if (pool != nullptr && !use_per_frame_threads) {
			if (use_tiling) {
				pool->parallel_for(total_tiles, [&](size_t t_start, size_t t_end) noexcept {
					render_tile_range(t_start, t_end);
				});
			} else {
				pool->parallel_for(height, [&](size_t y_start, size_t y_end) noexcept {
					render_slice(y_start, y_end);
				});
			}
		} else {
			const unsigned int num_threads = std::max(1u, std::thread::hardware_concurrency());
			std::vector<std::jthread> workers;
			workers.reserve(num_threads);
			if (use_tiling) {
				const size_t tiles_per_thread = (total_tiles + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t t_start = t * tiles_per_thread;
					const size_t t_end = std::min(t_start + tiles_per_thread, total_tiles);
					if (t_start < t_end) {
						workers.emplace_back(render_tile_range, t_start, t_end);
					}
				}
			} else {
				const size_t rows_per_thread = (height + num_threads - 1) / num_threads;
				for (size_t t = 0; t < num_threads; ++t) {
					const size_t y_start = t * rows_per_thread;
					const size_t y_end = std::min(y_start + rows_per_thread, height);
					if (y_start < y_end) {
						workers.emplace_back(render_slice, y_start, y_end);
					}
				}
			}
		}
	}

	template <typename RectFn>
	static void parallel_dispatch_rect(
		size_t width,
		size_t height,
		bool use_tiling,
		Core::ThreadPool* pool,
		bool use_per_frame_threads,
		const std::atomic<bool>* cancel_flag,
		RectFn&& render_rect
	) noexcept {
		parallel_dispatch_work(
			width, height, use_tiling, pool, use_per_frame_threads, cancel_flag,
			render_rect,
			[&](size_t, size_t tx, size_t tx_end, size_t ty, size_t ty_end) noexcept {
				render_rect(tx, tx_end, ty, ty_end);
			}
		);
	}

	template <typename Scalar>
	[[nodiscard]] static std::array<Scalar, 3> local_frame_to_travel_direction(
		Scalar theta,
		Scalar phi,
		Scalar local_r,
		Scalar local_theta,
		Scalar local_phi
	) noexcept {
		using std::sin;
		using std::cos;
		using std::sqrt;
		const Scalar sin_t = sin(theta);
		const Scalar cos_t = cos(theta);
		const Scalar sin_p = sin(phi);
		const Scalar cos_p = cos(phi);
		const Scalar x = -(local_r * sin_t * cos_p + local_theta * cos_t * cos_p - local_phi * sin_p);
		const Scalar y = -(local_r * sin_t * sin_p + local_theta * cos_t * sin_p + local_phi * cos_p);
		const Scalar z = -(local_r * cos_t - local_theta * sin_t);
		const Scalar length = sqrt(x * x + y * y + z * z);
		if (length <= static_cast<Scalar>(1e-12f)) {
			return {static_cast<Scalar>(1.0f), static_cast<Scalar>(0.0f), static_cast<Scalar>(0.0f)};
		}
		const Scalar inv_length = static_cast<Scalar>(1.0f) / length;
		return {x * inv_length, y * inv_length, z * inv_length};
	}

	template <typename Scalar>
	[[nodiscard]] static std::array<Scalar, 3> schwarzschild_travel_direction(
		Scalar r,
		Scalar theta,
		Scalar phi,
		Scalar pr,
		Scalar ptheta,
		Scalar pphi,
		Scalar rs
	) noexcept {
		using std::sin;
		using std::sqrt;
		const Scalar f = std::max(static_cast<Scalar>(1.0f) - rs / r, static_cast<Scalar>(1e-6f));
		return local_frame_to_travel_direction(theta, phi, pr / sqrt(f), r * ptheta, r * sin(theta) * pphi);
	}

	template <typename Scalar>
	static void step_schwarzschild_null_rk4(
		Scalar& ray_r,
		Scalar& ray_theta,
		Scalar& ray_phi,
		Scalar& ray_pr,
		Scalar& ray_ptheta,
		Scalar& ray_pphi,
		const Scalar& dt,
		const Scalar& rs
	) noexcept {
		if constexpr (std::is_same_v<Scalar, DoubleSingle>) {
			step_schwarzschild_null_rk4_ds(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, dt, rs);
		} else {
			Core::SphericalNullState<Scalar> photon_state{ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi};
			Core::step_schwarzschild_null_rk4<Scalar>(photon_state, dt, rs);
			ray_r = photon_state.r;
			ray_theta = photon_state.theta;
			ray_phi = photon_state.phi;
			ray_pr = photon_state.dr;
			ray_ptheta = photon_state.dtheta;
			ray_pphi = photon_state.dphi;
		}
	}

	static void step_schwarzschild_null_rk4_ds(
		DoubleSingle& ray_r,
		DoubleSingle& ray_theta,
		DoubleSingle& ray_phi,
		DoubleSingle& ray_pr,
		DoubleSingle& ray_ptheta,
		DoubleSingle& ray_pphi,
		const DoubleSingle& dt,
		const DoubleSingle& rs
	) noexcept {
		const DoubleSingle two_pi(2.0 * std::numbers::pi_v<double>);
		const DoubleSingle pi_ds(std::numbers::pi_v<double>);
		const DoubleSingle sin_t = ds_sin(ray_theta);
		const DoubleSingle cos_t = ds_cos(ray_theta);
		const DoubleSingle phi_red = ray_phi - two_pi * ds_floor((ray_phi + pi_ds) / two_pi);
		const DoubleSingle sin_p = ds_sin(phi_red);
		const DoubleSingle cos_p = ds_cos(phi_red);

		using Vec3 = std::array<DoubleSingle, 3>;
		Vec3 pos{ray_r * sin_t * cos_p, ray_r * sin_t * sin_p, ray_r * cos_t};
		const DoubleSingle r_pth = ray_r * ray_ptheta;
		const DoubleSingle r_st_pphi = ray_r * sin_t * ray_pphi;
		Vec3 vel{
			ray_pr * sin_t * cos_p + r_pth * cos_t * cos_p - r_st_pphi * sin_p,
			ray_pr * sin_t * sin_p + r_pth * cos_t * sin_p + r_st_pphi * cos_p,
			ray_pr * cos_t - r_pth * sin_t
		};

		const Vec3 ang{
			pos[1] * vel[2] - pos[2] * vel[1],
			pos[2] * vel[0] - pos[0] * vel[2],
			pos[0] * vel[1] - pos[1] * vel[0]
		};
		const DoubleSingle h2 = ang[0] * ang[0] + ang[1] * ang[1] + ang[2] * ang[2];
		const DoubleSingle neg_1_5_rs_h2 = DoubleSingle(-1.5f) * rs * h2;
		const auto accel = [&](const Vec3& p) noexcept -> Vec3 {
			const DoubleSingle r2 = ds_max(p[0] * p[0] + p[1] * p[1] + p[2] * p[2], DoubleSingle(1e-30f));
			const DoubleSingle r = ds_sqrt(r2);
			const DoubleSingle coeff = neg_1_5_rs_h2 / (r2 * r2 * r);
			return {p[0] * coeff, p[1] * coeff, p[2] * coeff};
		};
		const auto add_scaled = [](const Vec3& a, const Vec3& b, const DoubleSingle& s) noexcept -> Vec3 {
			return {a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s};
		};

		const DoubleSingle half_dt = dt * 0.5f;
		const Vec3 k1x = vel;
		const Vec3 k1v = accel(pos);
		const Vec3 p1 = add_scaled(pos, k1x, half_dt);
		const Vec3 v1 = add_scaled(vel, k1v, half_dt);
		const Vec3 k2x = v1;
		const Vec3 k2v = accel(p1);
		const Vec3 p2 = add_scaled(pos, k2x, half_dt);
		const Vec3 v2 = add_scaled(vel, k2v, half_dt);
		const Vec3 k3x = v2;
		const Vec3 k3v = accel(p2);
		const Vec3 p3 = add_scaled(pos, k3x, dt);
		const Vec3 v3 = add_scaled(vel, k3v, dt);
		const Vec3 k4x = v3;
		const Vec3 k4v = accel(p3);

		const DoubleSingle sixth = dt / 6.0f;
		for (size_t i = 0; i < 3; ++i) {
			pos[i] += sixth * (k1x[i] + 2.0f * (k2x[i] + k3x[i]) + k4x[i]);
			vel[i] += sixth * (k1v[i] + 2.0f * (k2v[i] + k3v[i]) + k4v[i]);
		}

		const DoubleSingle rho2 = pos[0] * pos[0] + pos[1] * pos[1];
		const DoubleSingle rho = ds_sqrt(rho2);
		const DoubleSingle r_new = ds_sqrt(rho2 + pos[2] * pos[2]);
		if (r_new.hi < 1e-30f) {
			return;
		}

		ray_r = r_new;
		ray_theta = ds_atan2(rho, pos[2]);
		ray_pr = (pos[0] * vel[0] + pos[1] * vel[1] + pos[2] * vel[2]) / r_new;
		if (rho.hi > 1e-10f * r_new.hi) {
			const DoubleSingle phi_new = ds_atan2(pos[1], pos[0]);
			DoubleSingle delta = phi_new - ray_phi;
			delta -= two_pi * ds_floor(delta / two_pi + 0.5f);
			ray_phi += delta;
			const DoubleSingle xy_dot = pos[0] * vel[0] + pos[1] * vel[1];
			ray_ptheta = (pos[2] * xy_dot - rho2 * vel[2]) / (r_new * r_new * rho);
			ray_pphi = (pos[0] * vel[1] - pos[1] * vel[0]) / rho2;
		} else {
			const DoubleSingle lat = ds_sqrt(vel[0] * vel[0] + vel[1] * vel[1]);
			if (lat.hi > 0.0f) {
				const DoubleSingle phi_new = ds_atan2(vel[1], vel[0]);
				DoubleSingle delta = phi_new - ray_phi;
				delta -= two_pi * ds_floor(delta / two_pi + 0.5f);
				ray_phi += delta;
			}
			ray_ptheta = ((pos[2].hi >= 0.0f) ? lat : -lat) / r_new;
			ray_pphi = DoubleSingle(0.0f, 0.0f);
		}
	}

	template <typename Scalar>
	[[nodiscard]] static bool attempt_analytic_space_skip(
		Scalar& ray_r, Scalar& ray_theta, Scalar& ray_phi,
		Scalar& ray_pr, Scalar& ray_ptheta, Scalar& ray_pphi,
		Scalar space_skip_radius, Scalar escape_radius, Scalar mass
	) noexcept {
		using std::sin;
		using std::cos;
		using std::sqrt;
		using std::acos;
		using std::atan2;
		using std::abs;
		if (ray_r <= space_skip_radius) {
			return false;
		}

		const Scalar sin_t = sin(ray_theta);
		const Scalar cos_t = cos(ray_theta);
		const Scalar sin_p = sin(ray_phi);
		const Scalar cos_p = cos(ray_phi);

		const Scalar px = ray_r * sin_t * cos_p;
		const Scalar py = ray_r * sin_t * sin_p;
		const Scalar pz = ray_r * cos_t;

		const Scalar local_radial = ray_pr / sqrt(std::max(static_cast<Scalar>(1.0f) - static_cast<Scalar>(2.0f) * mass / ray_r, static_cast<Scalar>(1e-6f)));
		Scalar dx = -(local_radial * sin_t * cos_p + ray_r * ray_ptheta * cos_t * cos_p - ray_r * sin_t * ray_pphi * sin_p);
		Scalar dy = -(local_radial * sin_t * sin_p + ray_r * ray_ptheta * cos_t * sin_p + ray_r * sin_t * ray_pphi * cos_p);
		Scalar dz = -(local_radial * cos_t - ray_r * ray_ptheta * sin_t);

		const Scalar dir_norm_sq = dx * dx + dy * dy + dz * dz;
		if (dir_norm_sq <= static_cast<Scalar>(1e-30f)) {
			return false;
		}

		const Scalar cross_x = py * dz - pz * dy;
		const Scalar cross_y = pz * dx - px * dz;
		const Scalar cross_z = px * dy - py * dx;
		const Scalar cross_norm = sqrt(cross_x * cross_x + cross_y * cross_y + cross_z * cross_z);
		const Scalar dir_norm_for_impact = sqrt(dir_norm_sq);
		const Scalar impact_parameter_relative = (dir_norm_for_impact > static_cast<Scalar>(1e-30f)) ? (cross_norm / dir_norm_for_impact) : static_cast<Scalar>(0.0f);
		if (impact_parameter_relative > mass * static_cast<Scalar>(0.05f) && mass > static_cast<Scalar>(0.0f)) {
			const Scalar impact_parameter = impact_parameter_relative;
			const Scalar deflection = std::min((static_cast<Scalar>(4.0f) * mass / std::max(impact_parameter, mass * static_cast<Scalar>(1e-6f))) * (static_cast<Scalar>(1.0f) + static_cast<Scalar>(15.0 * std::numbers::pi / 16.0) * (mass / std::max(impact_parameter, mass * static_cast<Scalar>(1e-6f)))), static_cast<Scalar>(0.6f));
			const Scalar nx = cross_x / cross_norm;
			const Scalar ny = cross_y / cross_norm;
			const Scalar nz = cross_z / cross_norm;
			const Scalar wx = ny * dz - nz * dy;
			const Scalar wy = nz * dx - nx * dz;
			const Scalar wz = nx * dy - ny * dx;
			const Scalar cos_a = cos(deflection);
			const Scalar sin_a = sin(deflection);
			const Scalar rdx = dx * cos_a + wx * sin_a;
			const Scalar rdy = dy * cos_a + wy * sin_a;
			const Scalar rdz = dz * cos_a + wz * sin_a;
			dx = rdx;
			dy = rdy;
			dz = rdz;
		}

		const Scalar p_dot_d = px * dx + py * dy + pz * dz;
		const Scalar p_dot_p = px * px + py * py + pz * pz;

		auto sphere_hit = [&](Scalar radius, Scalar& t_out) noexcept -> bool {
			const Scalar c_coeff = p_dot_p - radius * radius;
			const Scalar b_coeff = static_cast<Scalar>(2.0f) * p_dot_d;
			const Scalar discr = b_coeff * b_coeff - static_cast<Scalar>(4.0f) * dir_norm_sq * c_coeff;
			if (discr < static_cast<Scalar>(0.0f)) {
				return false;
			}
			const Scalar sqrt_discr = sqrt(discr);
			const Scalar q_root = (b_coeff < static_cast<Scalar>(0.0f))
				? (-static_cast<Scalar>(0.5f) * (b_coeff - sqrt_discr))
				: (-static_cast<Scalar>(0.5f) * (b_coeff + sqrt_discr));
			const Scalar t1 = (abs(q_root) > static_cast<Scalar>(1e-30f))
				? (c_coeff / q_root)
				: ((-b_coeff - sqrt_discr) / (static_cast<Scalar>(2.0f) * dir_norm_sq));
			const Scalar t2 = q_root / dir_norm_sq;
			Scalar best = static_cast<Scalar>(-1.0f);
			if (t1 > static_cast<Scalar>(1e-9f)) best = t1;
			if (t2 > static_cast<Scalar>(1e-9f) && (best < static_cast<Scalar>(0.0f) || t2 < best)) best = t2;
			if (best <= static_cast<Scalar>(0.0f)) return false;
			t_out = best;
			return true;
		};

		Scalar t_skip = static_cast<Scalar>(0.0f);
		Scalar t_escape = static_cast<Scalar>(0.0f);
		const bool hits_skip_boundary = sphere_hit(space_skip_radius, t_skip);
		const bool hits_escape = sphere_hit(escape_radius, t_escape);

		Scalar t_leap;
		if (hits_skip_boundary && hits_escape) {
			t_leap = std::min(t_skip, t_escape);
		} else if (hits_skip_boundary) {
			t_leap = t_skip;
		} else if (hits_escape) {
			t_leap = t_escape;
		} else {
			return false;
		}

		if (t_leap <= static_cast<Scalar>(1e-6f)) {
			return false;
		}

		const Scalar new_px = px + t_leap * dx;
		const Scalar new_py = py + t_leap * dy;
		const Scalar new_pz = pz + t_leap * dz;

		const Scalar new_r = sqrt(new_px * new_px + new_py * new_py + new_pz * new_pz);
		if (new_r <= static_cast<Scalar>(1e-9f)) {
			return false;
		}

		const Scalar new_theta = acos(std::clamp(new_pz / new_r, static_cast<Scalar>(-1.0f), static_cast<Scalar>(1.0f)));
		const Scalar new_phi = atan2(new_py, new_px);
		const Scalar new_sin_t = sin(new_theta);
		const Scalar safe_sin_t = (abs(new_sin_t) > static_cast<Scalar>(1e-9f)) ? new_sin_t : ((new_sin_t >= static_cast<Scalar>(0.0f)) ? static_cast<Scalar>(1e-9f) : static_cast<Scalar>(-1e-9f));

		const Scalar new_local_f = std::max(static_cast<Scalar>(1.0f) - static_cast<Scalar>(2.0f) * mass / new_r, static_cast<Scalar>(1e-6f));
		const Scalar inv_dir_len = static_cast<Scalar>(1.0f) / sqrt(dir_norm_sq);
		const Scalar travel_x = dx * inv_dir_len;
		const Scalar travel_y = dy * inv_dir_len;
		const Scalar travel_z = dz * inv_dir_len;
		const Scalar travel_radial = (new_px * travel_x + new_py * travel_y + new_pz * travel_z) / new_r;
		const Scalar inv_sqrt_new_f = static_cast<Scalar>(1.0f) / sqrt(new_local_f);
		const Scalar new_pr = -travel_radial;
		const Scalar new_ptheta = -((travel_radial * (new_pz / new_r) - travel_z) / (new_r * safe_sin_t)) * inv_sqrt_new_f;
		const Scalar r2_sin2 = new_r * new_r * new_sin_t * new_sin_t;
		const Scalar new_pphi = (abs(r2_sin2) > static_cast<Scalar>(1e-12f)) ? (-((new_px * travel_y - new_py * travel_x) / r2_sin2) * inv_sqrt_new_f) : static_cast<Scalar>(0.0f);

		ray_r = new_r;
		ray_theta = new_theta;
		ray_phi = new_phi;
		ray_pr = new_pr;
		ray_ptheta = new_ptheta;
		ray_pphi = new_pphi;
		return true;
	}

	template <typename Scalar = double>
	[[nodiscard]] static std::array<Scalar, 3> spherical_state_to_cartesian_velocity(
		const Scalar& r, const Scalar& theta, const Scalar& phi,
		const Scalar& pr, const Scalar& ptheta, const Scalar& pphi
	) noexcept {
		using std::sin;
		using std::cos;
		const Scalar sin_t = sin(theta);
		const Scalar cos_t = cos(theta);
		const Scalar sin_p = sin(phi);
		const Scalar cos_p = cos(phi);
		const Scalar vx = pr * sin_t * cos_p + r * ptheta * cos_t * cos_p - r * sin_t * pphi * sin_p;
		const Scalar vy = pr * sin_t * sin_p + r * ptheta * cos_t * sin_p + r * sin_t * pphi * cos_p;
		const Scalar vz = pr * cos_t - r * ptheta * sin_t;
		return {vx, vy, vz};
	}

	template <typename VecScalar = double, typename DirScalar = double>
	[[nodiscard]] static std::array<VecScalar, 3> rotate_between_unit_dirs(
		const std::array<VecScalar, 3>& v,
		const std::array<DirScalar, 3>& from_dir,
		const std::array<DirScalar, 3>& to_dir
	) noexcept {
		using std::sqrt;
		const VecScalar f0 = static_cast<VecScalar>(from_dir[0]);
		const VecScalar f1 = static_cast<VecScalar>(from_dir[1]);
		const VecScalar f2 = static_cast<VecScalar>(from_dir[2]);
		const VecScalar t0 = static_cast<VecScalar>(to_dir[0]);
		const VecScalar t1 = static_cast<VecScalar>(to_dir[1]);
		const VecScalar t2 = static_cast<VecScalar>(to_dir[2]);
		const VecScalar ax = f1 * t2 - f2 * t1;
		const VecScalar ay = f2 * t0 - f0 * t2;
		const VecScalar az = f0 * t1 - f1 * t0;
		const VecScalar s2 = ax * ax + ay * ay + az * az;
		if (s2 <= static_cast<VecScalar>(1.0e-18)) {
			return v;
		}
		const VecScalar s = sqrt(s2);
		const VecScalar inv_s = static_cast<VecScalar>(1.0) / s;
		const VecScalar ux = ax * inv_s;
		const VecScalar uy = ay * inv_s;
		const VecScalar uz = az * inv_s;
		const VecScalar one_s = static_cast<VecScalar>(1.0);
		const VecScalar c = std::clamp(f0 * t0 + f1 * t1 + f2 * t2, static_cast<VecScalar>(-1.0), one_s);
		const VecScalar uv = ux * v[0] + uy * v[1] + uz * v[2];
		const VecScalar cx = uy * v[2] - uz * v[1];
		const VecScalar cy = uz * v[0] - ux * v[2];
		const VecScalar cz = ux * v[1] - uy * v[0];
		return {
			v[0] * c + cx * s + ux * (uv * (one_s - c)),
			v[1] * c + cy * s + uy * (uv * (one_s - c)),
			v[2] * c + cz * s + uz * (uv * (one_s - c))
		};
	}

	template <typename Scalar = double>
	static void cartesian_velocity_to_spherical_state(
		const Scalar& r, const Scalar& theta, const Scalar& phi,
		const std::array<Scalar, 3>& v,
		Scalar& pr, Scalar& ptheta, Scalar& pphi
	) noexcept {
		using std::sin;
		using std::cos;
		using std::abs;
		const Scalar sin_t = sin(theta);
		const Scalar cos_t = cos(theta);
		const Scalar sin_p = sin(phi);
		const Scalar cos_p = cos(phi);
		const Scalar eps_s = static_cast<Scalar>(1e-9);
		const Scalar safe_sin_t = (abs(sin_t) > eps_s) ? sin_t : ((sin_t >= static_cast<Scalar>(0.0)) ? eps_s : -eps_s);
		pr = v[0] * sin_t * cos_p + v[1] * sin_t * sin_p + v[2] * cos_t;
		ptheta = (v[0] * cos_t * cos_p + v[1] * cos_t * sin_p - v[2] * sin_t) / std::max(r, eps_s);
		pphi = (-v[0] * sin_p + v[1] * cos_p) / std::max(r * safe_sin_t, eps_s);
	}

	template <typename Scalar = double>
	static void apply_dark_matter_spherical_kick(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& previous_position,
		const Scalar& ray_r, const Scalar& ray_theta, const Scalar& ray_phi,
		Scalar& ray_pr, Scalar& ray_ptheta, Scalar& ray_pphi,
		const Scalar& dt
	) noexcept {
		const double r_d = static_cast<double>(ray_r);
		const double th_d = static_cast<double>(ray_theta);
		const double ph_d = static_cast<double>(ray_phi);
		const auto current_position = spherical_to_cartesian(r_d, th_d, ph_d);
		const auto velocity = spherical_state_to_cartesian_velocity(
			r_d, th_d, ph_d,
			static_cast<double>(ray_pr), static_cast<double>(ray_ptheta), static_cast<double>(ray_pphi)
		);
		const std::array<double, 3> middle{
			0.5 * (previous_position[0] + current_position[0]),
			0.5 * (previous_position[1] + current_position[1]),
			0.5 * (previous_position[2] + current_position[2])
		};
		const auto kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, middle, velocity, static_cast<double>(dt));
		double new_pr = 0.0;
		double new_ptheta = 0.0;
		double new_pphi = 0.0;
		cartesian_velocity_to_spherical_state(r_d, th_d, ph_d, kicked, new_pr, new_ptheta, new_pphi);
		ray_pr = static_cast<Scalar>(new_pr);
		ray_ptheta = static_cast<Scalar>(new_ptheta);
		ray_pphi = static_cast<Scalar>(new_pphi);
	}

	static void accumulate_dark_matter_emission(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& from,
		const std::array<double, 3>& to,
		double& accum_r, double& accum_g, double& accum_b,
		double throughput
	) noexcept {
		if ((params.dark_matter.flags & DarkMatterFieldFlags::VISUALIZATION) == 0U) {
			return;
		}
		const std::array<double, 3> middle{0.5 * (from[0] + to[0]), 0.5 * (from[1] + to[1]), 0.5 * (from[2] + to[2])};
		const double dx = to[0] - from[0];
		const double dy = to[1] - from[1];
		const double dz = to[2] - from[2];
		const auto emission = DarkMatter::DarkMatterLensing::emission(params.dark_matter, middle, std::sqrt(dx * dx + dy * dy + dz * dz));
		accum_r += throughput * emission[0];
		accum_g += throughput * emission[1];
		accum_b += throughput * emission[2];
	}

	[[nodiscard]] static std::array<float, 3> compute_sky_radiance(double dir_x, double dir_y, double dir_z, const GpuCameraPushConstants& params) noexcept {
		if (params.sky.enabled == 0U) {
			return {0.0f, 0.0f, 0.0f};
		}
		const auto sky_settings = params.sky.to_settings();
		if (params.sky_background_source == 0U && params.sky_cache_enabled != 0U && !sky_settings.dynamic_motion) {
			const auto cached = ProceduralSkyCache::instance().current_if_matching(sky_settings, params.sky_cache_resolution);
			if (cached != nullptr) {
				return SkyboxRenderer::sample_cached_sky(
					dir_x, dir_y, dir_z,
					sky_settings,
					params.field_of_view_rad,
					params.time,
					*cached
				);
			}
		}
		return SkyboxRenderer::sample_sky(
			dir_x, dir_y, dir_z,
			sky_settings,
			params.field_of_view_rad,
			params.time,
			params.sky_background_source,
			params.sky_panorama_id,
			params.sky_panorama_quality
		);
	}

	static void fill_bodies_only_sky(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool,
		const std::atomic<bool>* cancel_flag
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		if (width == 0 || height == 0) return;
		const RowWindow rows = resolve_row_window(params);
		const double aspect = static_cast<double>(width) / static_cast<double>(height);
		const auto proj_mode = static_cast<Observer::ProjectionMode>(params.projection_mode);
		const double fov_rad = params.field_of_view_rad;
		const double fwd_x = params.tetrad_e1[1], fwd_y = params.tetrad_e1[2], fwd_z = params.tetrad_e1[3];
		const double rgt_x = params.tetrad_e2[1], rgt_y = params.tetrad_e2[2], rgt_z = params.tetrad_e2[3];
		const double up_x  = params.tetrad_e3[1], up_y  = params.tetrad_e3[2], up_z  = params.tetrad_e3[3];

		auto render_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const double v_raw = 1.0 - (static_cast<double>(y) + 0.5) / static_cast<double>(height) * 2.0;
				const double v_norm = (preserve_allsky && aspect > 2.0) ? (v_raw * (2.0 / aspect)) : v_raw;
				for (size_t x = x_start; x < x_end; ++x) {
					if ((params.render_flags & RenderFlags::CHECKERBOARD_2X) != 0U) {
						const size_t cb_phase = (params.render_flags & RenderFlags::CHECKERBOARD_PHASE) != 0U ? 1U : 0U;
						if (((x + y + cb_phase) & size_t{1}) != 0U) continue;
					}
					const double u_base = (static_cast<double>(x) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
					const double u_norm = is_allsky
						? ((preserve_allsky && aspect < 2.0) ? (u_base * aspect * 0.5) : u_base)
						: (u_base * aspect);
					const auto n_local = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(proj_mode, u_norm, v_norm, fov_rad), params.observer_boost);
					const double dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
					const double dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
					const double dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;
					const auto sky_rgb = compute_sky_radiance(dir_x, dir_y, dir_z, params);
					const auto mapped = ColorTonemapping::apply_tonemapping({static_cast<double>(sky_rgb[0]), static_cast<double>(sky_rgb[1]), static_cast<double>(sky_rgb[2])}, params.tonemapping_mode, params.camera_exposure);
					const size_t idx = (y - rows.first) * width + x;
					if (idx < output_framebuffer.size()) {
						output_framebuffer[idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
					}
				}
			}
		};

		parallel_dispatch_rect(width, height, false, pool, false, cancel_flag, render_rect);
	}

	[[nodiscard]] static std::array<double, 3> compute_tile_ray_direction(
		const GpuCameraPushConstants& params,
		size_t width,
		size_t height,
		double aspect,
		size_t px,
		size_t py
	) noexcept {
		const auto proj_mode = static_cast<Observer::ProjectionMode>(params.projection_mode);
		const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
		const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
		const double v_raw = 1.0 - (static_cast<double>(py) + 0.5) / static_cast<double>(height) * 2.0;
		const double v_norm = (preserve_allsky && aspect > 2.0) ? (v_raw * (2.0 / aspect)) : v_raw;
		const double u_base = (static_cast<double>(px) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
		const double u_norm = is_allsky
			? ((preserve_allsky && aspect < 2.0) ? (u_base * aspect * 0.5) : u_base)
			: (u_base * aspect);
		const auto n_local = Observer::apply_observer_boost(
			Observer::CameraProjector<double>::compute_ray_direction(proj_mode, u_norm, v_norm, params.field_of_view_rad),
			params.observer_boost
		);
		const double fwd_x = params.tetrad_e1[1], fwd_y = params.tetrad_e1[2], fwd_z = params.tetrad_e1[3];
		const double rgt_x = params.tetrad_e2[1], rgt_y = params.tetrad_e2[2], rgt_z = params.tetrad_e2[3];
		const double up_x  = params.tetrad_e3[1], up_y  = params.tetrad_e3[2], up_z  = params.tetrad_e3[3];
		return {
			n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x,
			n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y,
			n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z
		};
	}

	[[nodiscard]] static bool tile_is_pure_far_field_sky(
		const GpuCameraPushConstants& params,
		size_t width,
		size_t height,
		double aspect,
		double r_obs,
		double rh,
		const std::array<double, 3>& er,
		const std::array<double, 3>& eth,
		const std::array<double, 3>& eph,
		bool has_accretion_disk,
		size_t x0,
		size_t x1,
		size_t y0,
		size_t y1
	) noexcept {
		if ((params.render_flags & RenderFlags::ADAPTIVE_TILE_PREPASS) == 0U || has_accretion_disk) {
			return false;
		}
		const double dist_thresh = static_cast<double>(std::max(params.prepass_distance_threshold_rh, 1.0f));
		const double impact_margin = static_cast<double>(std::max(params.prepass_impact_margin_rh, 1.0f));
		if (rh > 0.0 && r_obs < dist_thresh * rh) {
			return false;
		}
		if (rh <= 0.0) {
			return true;
		}
		const size_t mid_x = (x0 + x1) / 2;
		const size_t mid_y = (y0 + y1) / 2;
		const std::array<std::pair<size_t, size_t>, 5> sample_pts{{{x0, y0}, {x1 - 1, y0}, {x0, y1 - 1}, {x1 - 1, y1 - 1}, {mid_x, mid_y}}};
		for (const auto& pt : sample_pts) {
			const auto dir = compute_tile_ray_direction(params, width, height, aspect, pt.first, pt.second);
			const double radial_component = dir[0] * er[0] + dir[1] * er[1] + dir[2] * er[2];
			const double lateral_a = dir[0] * eth[0] + dir[1] * eth[1] + dir[2] * eth[2];
			const double lateral_b = dir[0] * eph[0] + dir[1] * eph[1] + dir[2] * eph[2];
			const double impact_parameter = r_obs * std::sqrt(std::max(lateral_a * lateral_a + lateral_b * lateral_b, 1e-30));
			if (radial_component > -0.05 || impact_parameter < impact_margin * rh) {
				return false;
			}
		}
		return true;
	}

	static void fill_tile_with_analytic_sky(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		const RowWindow& rows,
		size_t width,
		size_t height,
		double aspect,
		double r_obs,
		double theta_obs,
		double phi_obs,
		double m,
		size_t x0,
		size_t x1,
		size_t y0,
		size_t y1
	) noexcept {
		const double sin_to = std::sin(theta_obs);
		const double cos_to = std::cos(theta_obs);
		const double sin_po = std::sin(phi_obs);
		const double cos_po = std::cos(phi_obs);
		const double obs_x = r_obs * sin_to * cos_po;
		const double obs_y = r_obs * sin_to * sin_po;
		const double obs_z = r_obs * cos_to;
		const bool checkerboard_active = (params.render_flags & RenderFlags::CHECKERBOARD_2X) != 0U;
		const size_t cb_phase = (params.render_flags & RenderFlags::CHECKERBOARD_PHASE) != 0U ? 1U : 0U;
		for (size_t y = y0; y < y1; ++y) {
			if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
			if (y < rows.first || y >= rows.last) continue;
			for (size_t x = x0; x < x1; ++x) {
				if (checkerboard_active && (((x + y + cb_phase) & size_t{1}) != 0U)) continue;
				const size_t idx = (y - rows.first) * width + x;
				if (idx >= output_framebuffer.size()) continue;
				const auto dir = compute_tile_ray_direction(params, width, height, aspect, x, y);
				std::array<double, 3> deflected_dir = dir;
				if (m > 1e-6) {
					const double proj = obs_x * dir[0] + obs_y * dir[1] + obs_z * dir[2];
					const double bx = obs_x - proj * dir[0];
					const double by = obs_y - proj * dir[1];
					const double bz = obs_z - proj * dir[2];
					const double b_sq = bx * bx + by * by + bz * bz;
					if (b_sq > 1e-12) {
						const double b_len = std::sqrt(b_sq);
						const double alpha = (4.0 * m / b_len) * (1.0 + (15.0 * std::numbers::pi / 16.0) * (m / b_len));
						const double cos_a = std::cos(alpha);
						const double sin_a = std::sin(alpha);
						const double inv_b = 1.0 / b_len;
						const double b_hat_x = bx * inv_b;
						const double b_hat_y = by * inv_b;
						const double b_hat_z = bz * inv_b;
						deflected_dir[0] = dir[0] * cos_a - b_hat_x * sin_a;
						deflected_dir[1] = dir[1] * cos_a - b_hat_y * sin_a;
						deflected_dir[2] = dir[2] * cos_a - b_hat_z * sin_a;
						const double norm = std::sqrt(deflected_dir[0] * deflected_dir[0] + deflected_dir[1] * deflected_dir[1] + deflected_dir[2] * deflected_dir[2]);
						if (norm > 1e-12) {
							deflected_dir[0] /= norm;
							deflected_dir[1] /= norm;
							deflected_dir[2] /= norm;
						}
					}
				}
				const auto sky_rgb = compute_sky_radiance(deflected_dir[0], deflected_dir[1], deflected_dir[2], params);
				const auto mapped_srgb = ColorTonemapping::apply_tonemapping({static_cast<double>(sky_rgb[0]), static_cast<double>(sky_rgb[1]), static_cast<double>(sky_rgb[2])}, params.tonemapping_mode, params.camera_exposure);
				output_framebuffer[idx] = GpuPixelOutput{
					.r = mapped_srgb[0],
					.g = mapped_srgb[1],
					.b = mapped_srgb[2],
					.a = 1.0f,
					.redshift = 1.0f,
					.affine_parameter = 0.0f,
					.status_flags = PixelFlags::CELESTIAL_HIT,
					.iterations_used = 1
				};
			}
		}
	}
};

}
