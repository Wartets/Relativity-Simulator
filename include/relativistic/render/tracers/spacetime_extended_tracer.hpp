#pragma once

#include "relativistic/core/math/christoffel.hpp"
#include "relativistic/cosmology/dark_energy_models.hpp"
#include "relativistic/dark_matter/dark_matter_field.hpp"
#include "relativistic/metrics/eddington_finkelstein.hpp"
#include "relativistic/metrics/lemaitre_tolman_bondi.hpp"
#include "relativistic/metrics/painleve_gullstrand.hpp"
#include "relativistic/metrics/vaidya_evaporating.hpp"
#include "relativistic/modified_gravity/teves.hpp"
#include "relativistic/render/accretion_disk/accretion_disk_model.hpp"
#include "relativistic/render/bodies/body_raytracer.hpp"
#include "relativistic/render/color_tonemapping.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/tracers/raytrace_common.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>

namespace Relativistic::Render {

class SpacetimeExtendedTracer {
public:
	static void extended_warp_shape(const GpuCameraPushConstants& params, double rs, double& f, double& df) noexcept {
		const double sigma = std::max(params.warp_wall_sharpness, 1.0e-3);
		const double radius = std::max(params.warp_bubble_radius, 1.0e-3);
		const double tp = std::tanh(sigma * (rs + radius));
		const double tm = std::tanh(sigma * (rs - radius));
		const double tr = std::tanh(sigma * radius);
		f = (tp - tm) / (2.0 * tr);
		df = sigma * ((1.0 - tp * tp) - (1.0 - tm * tm)) / (2.0 * tr);
	}

	[[nodiscard]] static double extended_hubble(const GpuCameraPushConstants& params, double a) noexcept {
		if (params.metric_type == 11U || params.metric_type == 12U) {
			return Cosmology::TabulatedExpansionHistory::hubble(params.cosmology, a);
		}
		const double h0 = std::max(std::sqrt(std::max(params.cosmological_lambda, 0.0) / 2.1), 1.0e-3);
		const double inv_a = 1.0 / std::max(a, 1.0e-6);
		const double inv_a3 = inv_a * inv_a * inv_a;
		return h0 * std::sqrt(9.0e-5 * inv_a3 * inv_a + 0.3 * inv_a3 + 0.7);
	}

	[[nodiscard]] static std::array<double, 4> extended_derivatives(
		const GpuCameraPushConstants& params,
		uint32_t kind,
		const std::array<double, 4>& x,
		const std::array<double, 4>& u,
		std::array<double, 4>& dx
	) noexcept {
		if (kind == 7U) {
			const double a = std::max(x[0], 1.0e-6);
			const double h = extended_hubble(params, a);
			const double speed_sq = u[1] * u[1] + u[2] * u[2] + u[3] * u[3];
			dx = {a * h * u[0], u[1], u[2], u[3]};
			return {-a * a * h * speed_sq, -2.0 * h * u[0] * u[1], -2.0 * h * u[0] * u[2], -2.0 * h * u[0] * u[3]};
		}
		dx = u;
		if (kind == 8U) {
			const double b0 = std::max(params.wormhole_throat, 1.0e-3);
			const double l = x[1];
			const double r2 = l * l + b0 * b0;
			const double r = std::sqrt(r2);
			const double tidal = params.wormhole_tidal_potential;
			const double dphi = tidal * l / (r2 * r);
			const double e2 = std::exp(-2.0 * tidal / r);
			const double sin_t = std::sin(x[2]);
			const double cos_t = std::cos(x[2]);
			const double safe_sin = (std::abs(sin_t) > 1.0e-9) ? sin_t : ((sin_t >= 0.0) ? 1.0e-9 : -1.0e-9);
			const double g = l / r2;
			return {
				-2.0 * dphi * u[0] * u[1],
				-dphi * e2 * u[0] * u[0] + l * u[2] * u[2] + l * sin_t * sin_t * u[3] * u[3],
				-2.0 * g * u[1] * u[2] + sin_t * cos_t * u[3] * u[3],
				-2.0 * g * u[1] * u[3] - 2.0 * (cos_t / safe_sin) * u[2] * u[3]
			};
		}
		const double rs = std::max(std::sqrt(x[1] * x[1] + x[2] * x[2] + x[3] * x[3]), 1.0e-9);
		double f = 0.0;
		double df = 0.0;
		extended_warp_shape(params, rs, f, df);
		const double s = params.warp_velocity * f;
		const double gradient_scale = params.warp_velocity * df / rs;
		const std::array<double, 3> grad{gradient_scale * x[1], gradient_scale * x[2], gradient_scale * x[3]};
		const double ug = u[1] * grad[0] + u[2] * grad[1] + u[3] * grad[2];
		const double term_common = s * u[0] * u[0] - u[0] * u[1];
		const double a_t = ug * (2.0 * s * u[0] - u[1]);
		const double a_x = -ug * u[0] - grad[0] * term_common;
		const double a_y = -grad[1] * term_common;
		const double a_z = -grad[2] * term_common;
		return {a_t + s * a_x, s * a_t - (1.0 - s * s) * a_x, -a_y, -a_z};
	}

	[[nodiscard]] static GpuPixelOutput trace_extended_photon(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& ray_dir,
		std::span<const GpuBodyData> bodies
	) noexcept {
		const uint32_t kind = (params.metric_type == 11U || params.metric_type == 12U) ? 7U : params.metric_type;
		const double pi = std::numbers::pi_v<double>;
		const double obs_r = std::max(params.observer_position[1], 1.0e-6);
		const double obs_th = std::clamp(params.observer_position[2], 0.001, pi - 0.001);
		const double obs_ph = params.observer_position[3];
		const auto obs_cart = RaytraceCommon::spherical_to_cartesian(obs_r, obs_th, obs_ph);
		const double sin_t = std::sin(obs_th);
		const double cos_t = std::cos(obs_th);
		const double sin_p = std::sin(obs_ph);
		const double cos_p = std::cos(obs_ph);
		const std::array<double, 3> er{sin_t * cos_p, sin_t * sin_p, cos_t};
		const std::array<double, 3> eth{cos_t * cos_p, cos_t * sin_p, -sin_t};
		const std::array<double, 3> eph{-sin_p, cos_p, 0.0};
		const auto dot3 = [](const std::array<double, 3>& a, const std::array<double, 3>& b) noexcept {
			return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		};
		const double b0 = std::max(params.wormhole_throat, 1.0e-3);

		std::array<double, 4> x{0.0, obs_cart[0], obs_cart[1], obs_cart[2]};
		std::array<double, 4> u{-1.0, ray_dir[0], ray_dir[1], ray_dir[2]};
		if (kind == 8U) {
			const double r_areal = std::max(obs_r, b0 * 1.0001);
			const double l0 = std::sqrt(std::max(r_areal * r_areal - b0 * b0, 0.0));
			x = {0.0, l0, obs_th, obs_ph};
			u = {-std::exp(params.wormhole_tidal_potential / r_areal), dot3(ray_dir, er), dot3(ray_dir, eth) / r_areal, dot3(ray_dir, eph) / (r_areal * sin_t)};
		} else if (kind == 9U) {
			double wf = 0.0;
			double wdf = 0.0;
			extended_warp_shape(params, std::sqrt(dot3(obs_cart, obs_cart)), wf, wdf);
			u[1] -= params.warp_velocity * wf;
		} else {
			x[0] = 1.0;
		}

		const auto to_cartesian = [&](const std::array<double, 4>& state) noexcept -> std::array<double, 3> {
			if (kind == 8U) {
				return RaytraceCommon::spherical_to_cartesian(std::sqrt(state[1] * state[1] + b0 * b0), state[2], state[3]);
			}
			return {state[1], state[2], state[3]};
		};

		std::array<double, 3> accum{0.0, 0.0, 0.0};
		double throughput = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;
		double redshift = 1.0;
		bool exited = false;
		const bool bodies_traced = ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty();
		const bool dark_matter_active = (kind != 8U) && DarkMatter::DarkMatterLensing::is_active(params.dark_matter);
		const double escape = std::max(params.escape_radius, 1.0);
		const double warp_radius = std::max(params.warp_bubble_radius, 1.0e-3);
		const double warp_sigma = std::max(params.warp_wall_sharpness, 1.0e-3);
		const double far_scale = params.far_field_step_scale;
		std::array<double, 3> prev_cart = to_cartesian(x);
		bool prev_valid = (kind != 8U) || (x[1] > 0.0);

		for (uint32_t step = 0; step < params.max_integration_steps && throughput > 0.01; ++step) {
			iters = step + 1;
			const double radius_xyz = std::sqrt(x[1] * x[1] + x[2] * x[2] + x[3] * x[3]);
			if (kind == 8U && std::abs(x[1]) >= escape) {
				exited = true;
				break;
			}
			if (kind == 9U && radius_xyz >= escape) {
				exited = true;
				break;
			}
			if (kind == 7U) {
				if (x[0] < 1.0e-3) {
					status = PixelFlags::HORIZON_ABSORBED;
					throughput = 0.0;
					break;
				}
				if (radius_xyz >= escape) {
					exited = true;
					break;
				}
			}

			double dt = 0.0;
			if (kind == 8U) {
				const double r_areal = std::sqrt(x[1] * x[1] + b0 * b0);
				const double pole_guard = std::clamp(std::abs(std::sin(x[2])) * 12.0 * params.pole_guard_precision_scale, 0.02, 1.0);
				const double far_factor = 1.0 + (far_scale - 1.0) * std::clamp((r_areal - 20.0 * b0) / std::max(80.0 * b0, 1.0e-9), 0.0, 1.0);
				dt = std::clamp(params.step_size_factor * std::sqrt(r_areal * b0) * far_factor, params.min_step_size, params.max_step_size * far_scale) * pole_guard;
			} else if (kind == 9U) {
				const double wall_scale = std::abs(radius_xyz - warp_radius) + 1.0 / warp_sigma;
				const double far_factor = 1.0 + (far_scale - 1.0) * std::clamp((radius_xyz - 3.0 * warp_radius) / std::max(10.0 * warp_radius, 1.0e-9), 0.0, 1.0);
				dt = std::clamp(params.step_size_factor * wall_scale * far_factor, params.min_step_size, params.max_step_size * far_scale);
			} else {
				const double h = extended_hubble(params, x[0]);
				const double speed = std::max(std::sqrt(u[1] * u[1] + u[2] * u[2] + u[3] * u[3]), 1.0e-9);
				const double spatial_step = params.step_size_factor * 30.0 / speed;
				const double time_step = 0.03 / std::max(h * std::abs(u[0]), 1.0e-12);
				dt = std::clamp(std::min(spatial_step, time_step), 1.0e-9, params.max_step_size * far_scale);
			}
			if (dark_matter_active) {
				const double speed = std::max(std::sqrt(u[1] * u[1] + u[2] * u[2] + u[3] * u[3]), 1.0);
				dt = std::min(dt, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, prev_cart) / speed);
			}

			std::array<double, 4> k1x{}, k2x{}, k3x{}, k4x{}, xs{}, us{};
			const auto k1u = extended_derivatives(params, kind, x, u, k1x);
			for (size_t i = 0; i < 4; ++i) {
				xs[i] = x[i] + 0.5 * dt * k1x[i];
				us[i] = u[i] + 0.5 * dt * k1u[i];
			}
			const auto k2u = extended_derivatives(params, kind, xs, us, k2x);
			for (size_t i = 0; i < 4; ++i) {
				xs[i] = x[i] + 0.5 * dt * k2x[i];
				us[i] = u[i] + 0.5 * dt * k2u[i];
			}
			const auto k3u = extended_derivatives(params, kind, xs, us, k3x);
			for (size_t i = 0; i < 4; ++i) {
				xs[i] = x[i] + dt * k3x[i];
				us[i] = u[i] + dt * k3u[i];
			}
			const auto k4u = extended_derivatives(params, kind, xs, us, k4x);
			const double sixth = dt / 6.0;
			for (size_t i = 0; i < 4; ++i) {
				x[i] += sixth * (k1x[i] + 2.0 * k2x[i] + 2.0 * k3x[i] + k4x[i]);
				u[i] += sixth * (k1u[i] + 2.0 * k2u[i] + 2.0 * k3u[i] + k4u[i]);
			}

			if (!std::isfinite(x[0]) || !std::isfinite(x[1]) || !std::isfinite(x[2]) || !std::isfinite(x[3])
				|| !std::isfinite(u[0]) || !std::isfinite(u[1]) || !std::isfinite(u[2]) || !std::isfinite(u[3])) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			if (kind == 8U) {
				if (x[2] < 0.0) {
					x[2] = -x[2];
					x[3] += pi;
					u[2] = -u[2];
				} else if (x[2] > pi) {
					x[2] = 2.0 * pi - x[2];
					x[3] += pi;
					u[2] = -u[2];
				}
			}

			const std::array<double, 3> cart = to_cartesian(x);
			if (dark_matter_active) {
				const std::array<double, 3> middle{0.5 * (prev_cart[0] + cart[0]), 0.5 * (prev_cart[1] + cart[1]), 0.5 * (prev_cart[2] + cart[2])};
				std::array<double, 3> shift{0.0, 0.0, 0.0};
				if (kind == 9U) {
					double wf = 0.0;
					double wdf = 0.0;
					extended_warp_shape(params, std::sqrt(x[1] * x[1] + x[2] * x[2] + x[3] * x[3]), wf, wdf);
					shift[0] = params.warp_velocity * wf;
				}
				const std::array<double, 3> view{u[1] + shift[0], u[2] + shift[1], u[3] + shift[2]};
				const auto kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, middle, view, dt);
				u[1] = kicked[0] - shift[0];
				u[2] = kicked[1] - shift[1];
				u[3] = kicked[2] - shift[2];
				RaytraceCommon::accumulate_dark_matter_emission(params, prev_cart, cart, accum[0], accum[1], accum[2], throughput);
			}

			const bool cart_valid = (kind != 8U) || (x[1] > 0.0);
			if (bodies_traced && prev_valid && cart_valid) {
				const double seg_dx = cart[0] - prev_cart[0];
				const double seg_dy = cart[1] - prev_cart[1];
				const double seg_dz = cart[2] - prev_cart[2];
				const double seg_len = std::sqrt(seg_dx * seg_dx + seg_dy * seg_dy + seg_dz * seg_dz);
				if (seg_len > 1.0e-12) {
					const std::array<double, 3> seg_dir{seg_dx / seg_len, seg_dy / seg_len, seg_dz / seg_len};
					const auto segment_hit = BodyRaytracer::evaluate_3d_bodies(prev_cart, seg_dir, bodies, params, {}, seg_len + 1e-6);
					if (segment_hit.atmosphere_limb[3] < 0.9999f) {
						accum[0] += throughput * static_cast<double>(segment_hit.atmosphere_limb[0]);
						accum[1] += throughput * static_cast<double>(segment_hit.atmosphere_limb[1]);
						accum[2] += throughput * static_cast<double>(segment_hit.atmosphere_limb[2]);
						throughput *= static_cast<double>(segment_hit.atmosphere_limb[3]);
					}
					if (segment_hit.hit) {
						accum[0] += throughput * static_cast<double>(segment_hit.color.r);
						accum[1] += throughput * static_cast<double>(segment_hit.color.g);
						accum[2] += throughput * static_cast<double>(segment_hit.color.b);
						status |= PixelFlags::BODY_SURFACE_HIT;
						throughput = 0.0;
						break;
					}
					if (segment_hit.dir_refracted) {
						if (kind == 8U) {
							const double r_ar = std::sqrt(x[1] * x[1] + b0 * b0);
							const double sw = std::sin(x[2]);
							const double cw = std::cos(x[2]);
							const double spw = std::sin(x[3]);
							const double cpw = std::cos(x[3]);
							const std::array<double, 3> erw{sw * cpw, sw * spw, cw};
							const std::array<double, 3> ethw{cw * cpw, cw * spw, -sw};
							const std::array<double, 3> ephw{-spw, cpw, 0.0};
							const double dr_d = (x[1] / r_ar) * u[1];
							const std::array<double, 3> vw{
								dr_d * erw[0] + (r_ar * u[2]) * ethw[0] + (r_ar * sw * u[3]) * ephw[0],
								dr_d * erw[1] + (r_ar * u[2]) * ethw[1] + (r_ar * sw * u[3]) * ephw[1],
								dr_d * erw[2] + (r_ar * u[2]) * ethw[2] + (r_ar * sw * u[3]) * ephw[2]
							};
							const auto vn = RaytraceCommon::rotate_between_unit_dirs(vw, seg_dir, segment_hit.refracted_dir);
							const double safe_sw = (std::abs(sw) > 1.0e-9) ? sw : ((sw >= 0.0) ? 1.0e-9 : -1.0e-9);
							u[1] = dot3(vn, erw) * (r_ar / std::max(x[1], 1.0e-9));
							u[2] = dot3(vn, ethw) / r_ar;
							u[3] = dot3(vn, ephw) / (r_ar * safe_sw);
						} else {
							const auto un = RaytraceCommon::rotate_between_unit_dirs({u[1], u[2], u[3]}, seg_dir, segment_hit.refracted_dir);
							u[1] = un[0];
							u[2] = un[1];
							u[3] = un[2];
						}
					}
				}
			}
			prev_cart = cart;
			prev_valid = cart_valid;
		}

		if (exited) {
			std::array<double, 3> sky_dir{};
			if (kind == 8U) {
				sky_dir = RaytraceCommon::spherical_to_cartesian(1.0, x[2], x[3]);
			} else {
				const double length = std::max(std::sqrt(u[1] * u[1] + u[2] * u[2] + u[3] * u[3]), 1.0e-12);
				sky_dir = {u[1] / length, u[2] / length, u[3] / length};
			}
			bool exit_body_hit = false;
			if (bodies_traced && (kind != 8U || x[1] > 0.0)) {
				const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(prev_cart, sky_dir, bodies, params, {});
				if (exit_hit.atmosphere_limb[3] < 0.9999f) {
					accum[0] += throughput * static_cast<double>(exit_hit.atmosphere_limb[0]);
					accum[1] += throughput * static_cast<double>(exit_hit.atmosphere_limb[1]);
					accum[2] += throughput * static_cast<double>(exit_hit.atmosphere_limb[2]);
					throughput *= static_cast<double>(exit_hit.atmosphere_limb[3]);
				}
				if (exit_hit.dir_refracted) {
					sky_dir = exit_hit.refracted_dir;
				}
				if (exit_hit.hit) {
					accum[0] += throughput * static_cast<double>(exit_hit.color.r);
					accum[1] += throughput * static_cast<double>(exit_hit.color.g);
					accum[2] += throughput * static_cast<double>(exit_hit.color.b);
					status |= PixelFlags::BODY_SURFACE_HIT;
					exit_body_hit = true;
				}
			}
			if (!exit_body_hit) {
				auto sky = RaytraceCommon::compute_sky_radiance(sky_dir[0], sky_dir[1], sky_dir[2], params);
				if (kind == 8U && x[1] < 0.0) {
					sky = {sky[2], sky[1], sky[0]};
				}
				if (kind == 7U) {
					const float a = static_cast<float>(x[0]);
					sky = {sky[0] * a * a, sky[1] * a * a * a, sky[2] * a * a * a * a};
					redshift = x[0];
				}
				accum[0] += throughput * static_cast<double>(sky[0]);
				accum[1] += throughput * static_cast<double>(sky[1]);
				accum[2] += throughput * static_cast<double>(sky[2]);
				status |= PixelFlags::CELESTIAL_HIT;
			}
		}

		const auto mapped = ColorTonemapping::apply_tonemapping({accum[0], accum[1], accum[2]}, params.tonemapping_mode, params.camera_exposure);
		return GpuPixelOutput{
			.r = mapped[0],
			.g = mapped[1],
			.b = mapped[2],
			.a = 1.0f,
			.redshift = static_cast<float>(redshift),
			.affine_parameter = static_cast<float>(iters * 0.05),
			.status_flags = status,
			.iterations_used = iters
		};
	}

	template <typename MetricType>
		requires Metrics::SpacetimeMetric<MetricType, double>
	[[nodiscard]] static GpuPixelOutput trace_spherical_photon(
		const MetricType& metric,
		double time_origin,
		double radius_origin,
		const std::array<double, 3>& ray_dir,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies
	) noexcept {
		using Vec3 = std::array<double, 3>;
		const double pi = std::numbers::pi_v<double>;
		const double half_pi = 0.5 * pi;
		const auto dot3 = [](const Vec3& a, const Vec3& b) noexcept { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
		const auto cross3 = [](const Vec3& a, const Vec3& b) noexcept -> Vec3 {
			return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
		};
		const auto normalized = [&](const Vec3& v) noexcept -> Vec3 {
			const double length = std::sqrt(dot3(v, v));
			const double inverse = (length > 1e-300) ? (1.0 / length) : 0.0;
			return {v[0] * inverse, v[1] * inverse, v[2] * inverse};
		};

		const double obs_theta = std::clamp(params.observer_position[2], 0.001, pi - 0.001);
		const Vec3 obs_cart = RaytraceCommon::spherical_to_cartesian(std::max(params.observer_position[1], 1.0e-6), obs_theta, params.observer_position[3]);
		const Vec3 e_radial = normalized(obs_cart);
		const Vec3 direction = normalized(ray_dir);
		const double n_radial = dot3(direction, e_radial);
		const Vec3 lateral{direction[0] - n_radial * e_radial[0], direction[1] - n_radial * e_radial[1], direction[2] - n_radial * e_radial[2]};
		double n_tangent = std::sqrt(dot3(lateral, lateral));
		Vec3 e_tangent{0.0, 0.0, 0.0};
		if (n_tangent > 1e-12) {
			e_tangent = normalized(lateral);
		} else {
			n_tangent = 0.0;
			const Vec3 helper = (std::abs(e_radial[2]) < 0.9) ? Vec3{0.0, 0.0, 1.0} : Vec3{1.0, 0.0, 0.0};
			e_tangent = normalized(cross3(helper, e_radial));
		}
		const Vec3 plane_normal = cross3(e_radial, e_tangent);

		const auto plane_dirs = [&](double psi, Vec3& radial_hat, Vec3& tangent_hat) noexcept {
			const double c = std::cos(psi);
			const double s = std::sin(psi);
			for (size_t i = 0; i < 3; ++i) {
				radial_hat[i] = c * e_radial[i] + s * e_tangent[i];
				tangent_hat[i] = -s * e_radial[i] + c * e_tangent[i];
			}
		};

		const auto make_frame = [](const Core::MetricTensor<double>& g, Core::FourVector<double>& u, Core::FourVector<double>& e) noexcept {
			const double g00 = std::min(g(0, 0), -1e-12);
			const double u_t = 1.0 / std::sqrt(-g00);
			const double e_r = 1.0 / std::sqrt(std::max(g(1, 1) - g(0, 1) * g(0, 1) / g00, 1e-12));
			u.zero();
			e.zero();
			u(0) = u_t;
			e(0) = -g(0, 1) * e_r / g00;
			e(1) = e_r;
		};

		const auto g_dot = [](const Core::MetricTensor<double>& g, const Core::FourVector<double>& a, const Core::FourVector<double>& b) noexcept {
			return g(0, 0) * a(0) * b(0) + g(0, 1) * (a(0) * b(1) + a(1) * b(0)) + g(1, 1) * a(1) * b(1) + g(3, 3) * a(3) * b(3);
		};

		const auto horizon_at = [&](double coordinate_time) noexcept -> double {
			if constexpr (requires { metric.mass_at(coordinate_time); }) {
				return 2.0 * metric.mass_at(coordinate_time);
			} else if constexpr (requires { metric.schwarzschild_radius(); }) {
				return metric.schwarzschild_radius();
			} else {
				return 0.0;
			}
		};

		const auto compute_acc = [&](const Core::FourVector<double>& xs, const Core::FourVector<double>& us) noexcept -> Core::FourVector<double> {
			const auto gamma = Core::compute_christoffel<Core::DerivativeOrder::EighthOrder, MetricType, double>(metric, xs);
			Core::FourVector<double> acc;
			acc.zero();
			for (size_t mu = 0; mu < 4; ++mu) {
				double sum = 0.0;
				for (size_t alpha = 0; alpha < 4; ++alpha) {
					const double u_a = us(alpha);
					if (u_a == 0.0) continue;
					sum -= gamma(mu, alpha, alpha) * u_a * u_a;
					for (size_t beta = alpha + 1; beta < 4; ++beta) {
						const double u_b = us(beta);
						if (u_b != 0.0) {
							sum -= 2.0 * gamma(mu, alpha, beta) * u_a * u_b;
						}
					}
				}
				acc(mu) = sum;
			}
			return acc;
		};

		Core::FourVector<double> x(time_origin, radius_origin, half_pi, 0.0);
		const auto g_start = metric.metric_tensor(x);
		Core::FourVector<double> frame_u;
		Core::FourVector<double> frame_e;
		make_frame(g_start, frame_u, frame_e);
		Core::FourVector<double> k;
		k.zero();
		k(0) = -frame_u(0) + n_radial * frame_e(0);
		k(1) = n_radial * frame_e(1);
		k(3) = n_tangent / std::sqrt(std::max(g_start(3, 3), 1e-24));

		const double mass = std::max(params.metric_mass, 1e-4);
		const bool has_disk = horizon_at(time_origin) > 0.0 && disk_profile.enabled > 0.5f;
		const double disk_inner = 6.0 * mass * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * mass, disk_inner * 1.05);
		const bool bodies_traced = ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty();
		const bool dark_active = DarkMatter::DarkMatterLensing::is_active(params.dark_matter);
		const bool need_cart = bodies_traced || has_disk || dark_active;

		double accum_r = 0.0, accum_g = 0.0, accum_b = 0.0;
		double throughput = 1.0;
		double redshift_rec = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;
		bool exited = false;
		Vec3 prev_cart = obs_cart;

		for (uint32_t step = 0; step < params.max_integration_steps && throughput > 0.01; ++step) {
			iters = step + 1;
			const auto g = metric.metric_tensor(x);
			const double areal = std::sqrt(std::max(g(3, 3), 1e-24));

			if constexpr (requires { metric.is_regular(x); }) {
				if (!metric.is_regular(x)) {
					status = PixelFlags::HORIZON_ABSORBED;
					throughput = 0.0;
					break;
				}
			}
			const double horizon = horizon_at(x(0));
			if (horizon > 0.0 && x(1) <= horizon * 1.0001) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (areal >= params.escape_radius) {
				exited = true;
				break;
			}

			double dt_mag = 0.0;
			if (horizon > 0.0) {
				const double r_scale = std::max(x(1) - horizon, 0.02 * mass);
				const double far_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((x(1) - 20.0 * horizon) / std::max(80.0 * horizon, 1e-9), 0.0, 1.0);
				dt_mag = std::clamp(params.step_size_factor * std::sqrt(x(1) * r_scale) * far_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			} else {
				double hubble = 0.0;
				if constexpr (requires { metric.profile(); }) {
					const auto shell = metric.profile().shell(std::max(std::abs(x(1)), 1e-9), x(0));
					hubble = shell.velocity / std::max(shell.radius, 1e-12);
				}
				const double scale = std::min(areal, 0.1 / std::max(hubble, 1e-6));
				dt_mag = std::clamp(params.step_size_factor * scale, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			}
			if (dark_active) {
				dt_mag = std::min(dt_mag, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, prev_cart));
			}
			const double dt = dt_mag;
			const Core::FourVector<double> k_before = k;

			const auto k1_x = k;
			const auto k1_u = compute_acc(x, k);
			Core::FourVector<double> x2 = x;
			Core::FourVector<double> u2 = k;
			for (size_t i = 0; i < 4; ++i) {
				x2(i) += 0.5 * dt * k1_x(i);
				u2(i) += 0.5 * dt * k1_u(i);
			}
			const auto k2_x = u2;
			const auto k2_u = compute_acc(x2, u2);
			Core::FourVector<double> x3 = x;
			Core::FourVector<double> u3 = k;
			for (size_t i = 0; i < 4; ++i) {
				x3(i) += 0.5 * dt * k2_x(i);
				u3(i) += 0.5 * dt * k2_u(i);
			}
			const auto k3_x = u3;
			const auto k3_u = compute_acc(x3, u3);
			Core::FourVector<double> x4 = x;
			Core::FourVector<double> u4 = k;
			for (size_t i = 0; i < 4; ++i) {
				x4(i) += dt * k3_x(i);
				u4(i) += dt * k3_u(i);
			}
			const auto k4_x = u4;
			const auto k4_u = compute_acc(x4, u4);
			const double sixth_dt = dt / 6.0;
			for (size_t i = 0; i < 4; ++i) {
				x(i) += sixth_dt * (k1_x(i) + 2.0 * k2_x(i) + 2.0 * k3_x(i) + k4_x(i));
				k(i) += sixth_dt * (k1_u(i) + 2.0 * k2_u(i) + 2.0 * k3_u(i) + k4_u(i));
			}
			x(2) = half_pi;
			k(2) = 0.0;

			if (!std::isfinite(x(0)) || !std::isfinite(x(1)) || !std::isfinite(x(3)) || !std::isfinite(k(0)) || !std::isfinite(k(1)) || !std::isfinite(k(3))) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (x(1) < 0.0) {
				x(1) = -x(1);
				k(1) = -k(1);
				x(3) += pi;
			}

			if (!need_cart) {
				continue;
			}

			const auto g_after = metric.metric_tensor(x);
			const double areal_after = std::sqrt(std::max(g_after(3, 3), 1e-24));
			Vec3 radial_hat{}, tangent_hat{};
			plane_dirs(x(3), radial_hat, tangent_hat);
			const Vec3 cart{areal_after * radial_hat[0], areal_after * radial_hat[1], areal_after * radial_hat[2]};

			if (dark_active) {
				const Vec3 middle{0.5 * (prev_cart[0] + cart[0]), 0.5 * (prev_cart[1] + cart[1]), 0.5 * (prev_cart[2] + cart[2])};
				RaytraceCommon::accumulate_dark_matter_emission(params, prev_cart, cart, accum_r, accum_g, accum_b, throughput);
				Core::FourVector<double> kick_u, kick_e;
				make_frame(g_after, kick_u, kick_e);
				const double omega = g_dot(g_after, k, kick_u);
				const double radial_part = g_dot(g_after, k, kick_e);
				const double tangent_part = k(3) * areal_after;
				const double norm = std::hypot(radial_part, tangent_part);
				if (norm > 1e-12) {
					const Vec3 look{
						(radial_part * radial_hat[0] + tangent_part * tangent_hat[0]) / norm,
						(radial_part * radial_hat[1] + tangent_part * tangent_hat[1]) / norm,
						(radial_part * radial_hat[2] + tangent_part * tangent_hat[2]) / norm
					};
					const auto kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, middle, look, dt);
					const double plane_radial = dot3(kicked, radial_hat);
					const double plane_tangent = dot3(kicked, tangent_hat);
					const double plane_norm = std::hypot(plane_radial, plane_tangent);
					if (plane_norm > 1e-12) {
						const double new_radial = omega * plane_radial / plane_norm;
						const double new_tangent = omega * plane_tangent / plane_norm;
						k(0) = -omega * kick_u(0) + new_radial * kick_e(0);
						k(1) = new_radial * kick_e(1);
						k(3) = new_tangent / areal_after;
					}
				}
			}

			if (bodies_traced) {
				const auto segment_hit = BodyRaytracer::evaluate_3d_body_segment(prev_cart, cart, bodies, params, std::span<const uint32_t>{});
				if (segment_hit.atmosphere_limb[3] < 0.9999f) {
					accum_r += throughput * static_cast<double>(segment_hit.atmosphere_limb[0]);
					accum_g += throughput * static_cast<double>(segment_hit.atmosphere_limb[1]);
					accum_b += throughput * static_cast<double>(segment_hit.atmosphere_limb[2]);
					throughput *= static_cast<double>(segment_hit.atmosphere_limb[3]);
				}
				if (segment_hit.hit) {
					accum_r += throughput * static_cast<double>(segment_hit.color.r);
					accum_g += throughput * static_cast<double>(segment_hit.color.g);
					accum_b += throughput * static_cast<double>(segment_hit.color.b);
					status |= PixelFlags::BODY_SURFACE_HIT;
					throughput = 0.0;
					break;
				}
				if (segment_hit.dir_refracted) {
					Core::FourVector<double> bend_u, bend_e;
					make_frame(g_after, bend_u, bend_e);
					const double omega_b = g_dot(g_after, k, bend_u);
					const double plane_r = dot3(segment_hit.refracted_dir, radial_hat);
					const double plane_t = dot3(segment_hit.refracted_dir, tangent_hat);
					const double plane_n = std::hypot(plane_r, plane_t);
					if (plane_n > 1e-12) {
						const double new_r = omega_b * plane_r / plane_n;
						const double new_t = omega_b * plane_t / plane_n;
						k(0) = -omega_b * bend_u(0) + new_r * bend_e(0);
						k(1) = new_r * bend_e(1);
						k(3) = new_t / areal_after;
					}
				}
			}

			if (has_disk) {
				const double energy = std::max(std::abs(g(0, 0) * k_before(0) + g(0, 1) * k_before(1)), 1e-12);
				const double l_over_e = -g(3, 3) * k_before(3) * plane_normal[2] / energy;
				if (RaytraceCommon::uses_fishbone_moncrief_disk(params)) {
					RaytraceCommon::accumulate_fishbone_moncrief_segment(params, disk_profile, mass, 0.0, disk_inner, disk_outer, prev_cart, cart, l_over_e, accum_r, accum_g, accum_b, throughput, redshift_rec, status);
				} else if (prev_cart[2] * cart[2] <= 0.0) {
					const double z_span = std::abs(prev_cart[2]) + std::abs(cart[2]);
					const double s_cross = (z_span > 1e-15) ? (std::abs(prev_cart[2]) / z_span) : 0.5;
					const double cross_x = prev_cart[0] + s_cross * (cart[0] - prev_cart[0]);
					const double cross_y = prev_cart[1] + s_cross * (cart[1] - prev_cart[1]);
					const double r_cross = std::hypot(cross_x, cross_y);
					if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > horizon * 1.02) {
						const double azimuth = std::atan2(cross_y, cross_x);
						RaytraceCommon::accumulate_thin_disk_crossing(
							params, disk_profile, mass, 0.0, disk_inner, disk_outer,
							r_cross, azimuth, l_over_e, 1.0,
							accum_r, accum_g, accum_b, throughput, redshift_rec, status
						);
					}
				}
			}
			prev_cart = cart;
		}

		if (exited) {
			const auto g_exit = metric.metric_tensor(x);
			const double areal_exit = std::sqrt(std::max(g_exit(3, 3), 1e-24));
			Core::FourVector<double> exit_u, exit_e;
			make_frame(g_exit, exit_u, exit_e);
			const double omega = g_dot(g_exit, k, exit_u);
			const double radial_part = g_dot(g_exit, k, exit_e);
			const double tangent_part = k(3) * areal_exit;
			const double norm = std::max(std::hypot(radial_part, tangent_part), 1e-12);
			Vec3 radial_hat{}, tangent_hat{};
			plane_dirs(x(3), radial_hat, tangent_hat);
			Vec3 sky_direction{
				(radial_part * radial_hat[0] + tangent_part * tangent_hat[0]) / norm,
				(radial_part * radial_hat[1] + tangent_part * tangent_hat[1]) / norm,
				(radial_part * radial_hat[2] + tangent_part * tangent_hat[2]) / norm
			};
			bool exit_body_hit = false;
			if (bodies_traced) {
				const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(prev_cart, sky_direction, bodies, params, {});
				if (exit_hit.atmosphere_limb[3] < 0.9999f) {
					accum_r += throughput * static_cast<double>(exit_hit.atmosphere_limb[0]);
					accum_g += throughput * static_cast<double>(exit_hit.atmosphere_limb[1]);
					accum_b += throughput * static_cast<double>(exit_hit.atmosphere_limb[2]);
					throughput *= static_cast<double>(exit_hit.atmosphere_limb[3]);
				}
				if (exit_hit.dir_refracted) {
					sky_direction = exit_hit.refracted_dir;
				}
				if (exit_hit.hit) {
					accum_r += throughput * static_cast<double>(exit_hit.color.r);
					accum_g += throughput * static_cast<double>(exit_hit.color.g);
					accum_b += throughput * static_cast<double>(exit_hit.color.b);
					status |= PixelFlags::BODY_SURFACE_HIT;
					exit_body_hit = true;
				}
			}
			if (!exit_body_hit) {
				const auto sky_rgb = RaytraceCommon::compute_sky_radiance(sky_direction[0], sky_direction[1], sky_direction[2], params);
				accum_r += throughput * static_cast<double>(sky_rgb[0]);
				accum_g += throughput * static_cast<double>(sky_rgb[1]);
				accum_b += throughput * static_cast<double>(sky_rgb[2]);
				status |= PixelFlags::CELESTIAL_HIT;
			}
			if constexpr (requires { metric.profile(); }) {
				redshift_rec = 1.0 / std::max(omega, 1e-6);
			}
		}

		const auto mapped_srgb = ColorTonemapping::apply_tonemapping({accum_r, accum_g, accum_b}, params.tonemapping_mode, params.camera_exposure);
		return GpuPixelOutput{
			.r = mapped_srgb[0],
			.g = mapped_srgb[1],
			.b = mapped_srgb[2],
			.a = 1.0f,
			.redshift = static_cast<float>(redshift_rec),
			.affine_parameter = static_cast<float>(iters * 0.05),
			.status_flags = status,
			.iterations_used = iters
		};
	}

	[[nodiscard]] static GpuPixelOutput trace_spherical_spacetime_dispatch(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& ray_dir,
		const GpuDiskProfile& disk_profile,
		std::span<const GpuBodyData> bodies
	) noexcept {
		const double mass = std::max(params.metric_mass, 1e-4);
		const double radius = std::max(params.observer_position[1], 1e-6);
		switch (params.metric_type) {
			case 10U: {
				Cosmology::LtbParameters ltb;
				ltb.hubble0 = static_cast<double>(params.cosmology.ltb_hubble0);
				ltb.void_radius = static_cast<double>(params.cosmology.ltb_void_radius);
				ltb.void_width = static_cast<double>(params.cosmology.ltb_void_width);
				ltb.omega_inner = static_cast<double>(params.cosmology.ltb_omega_inner);
				ltb.omega_outer = static_cast<double>(params.cosmology.ltb_omega_outer);
				ltb.sanitize();
				const Metrics::LemaitreTolmanBondiMetric<double> metric(ltb);
				const double present = metric.present_time();
				double comoving = radius;
				for (int iteration = 0; iteration < 8; ++iteration) {
					const auto state = metric.profile().derivatives(comoving, present);
					if (!state.regular || std::abs(state.radius_r) < 1e-9) break;
					const double update = (state.radius - radius) / state.radius_r;
					comoving = std::max(comoving - update, 1e-6);
					if (std::abs(update) < 1e-10 * std::max(comoving, 1.0)) break;
				}
				return trace_spherical_photon(metric, present, comoving, ray_dir, disk_profile, params, bodies);
			}
			case 13U: {
				const Metrics::VaidyaEvaporatingMetric<double> metric(mass, static_cast<double>(params.cosmology.evaporation_rate));
				return trace_spherical_photon(metric, 0.0, radius, ray_dir, disk_profile, params, bodies);
			}
			case 14U: {
				const Metrics::EddingtonFinkelsteinMetric<double> metric(mass);
				return trace_spherical_photon(metric, 0.0, radius, ray_dir, disk_profile, params, bodies);
			}
			case 15U: {
				const Metrics::PainleveGullstrandMetric<double> metric(mass);
				return trace_spherical_photon(metric, 0.0, radius, ray_dir, disk_profile, params, bodies);
			}
			case 16U: {
				const double critical_acceleration = std::max(params.teves_critical_acceleration, 1.0e-12);
				const ModifiedGravity::TeVeSSpacetimeMetric<double> metric(mass, critical_acceleration, 0.01, 1.0, 1.0);
				const double lower_bound = metric.schwarzschild_radius() * 1.0002;
				double coordinate = std::max(radius, lower_bound);
				for (int iteration = 0; iteration < 12; ++iteration) {
					const double phi = metric.scalar_field_phi(coordinate);
					const double shrink = std::exp(-phi);
					const double slope = shrink * (1.0 - coordinate * metric.d_phi_dr(coordinate));
					if (!(slope > 1.0e-9)) break;
					const double update = (coordinate * shrink - radius) / slope;
					coordinate = std::max(coordinate - update, lower_bound);
					if (std::abs(update) < 1e-12 * std::max(coordinate, 1.0)) break;
				}
				return trace_spherical_photon(metric, 0.0, coordinate, ray_dir, disk_profile, params, bodies);
			}
			default:
				return GpuPixelOutput{};
		}
	}
};

}
