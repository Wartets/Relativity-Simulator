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
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <type_traits>

namespace Relativistic::Render {

class SpacetimeExtendedTracer {
private:
	template <typename Scalar>
	[[nodiscard]] static Scalar ltb_eta_minus_trig(const Scalar& eta, const Scalar& s) noexcept {
		using std::exp;
		using std::sin;
		const Scalar e2 = eta * eta;
		if (e2 < static_cast<Scalar>(0.04)) {
			const Scalar one_s = static_cast<Scalar>(1.0);
			return eta * e2 / static_cast<Scalar>(6.0) * (one_s + s * e2 / static_cast<Scalar>(20.0) * (one_s + s * e2 / static_cast<Scalar>(42.0) * (one_s + s * e2 / static_cast<Scalar>(72.0))));
		}
		if (s > static_cast<Scalar>(0.0)) {
			return static_cast<Scalar>(0.5) * (exp(eta) - exp(-eta)) - eta;
		}
		return eta - sin(eta);
	}

	template <typename Scalar>
	[[nodiscard]] static Scalar ltb_one_minus_trig(const Scalar& eta, const Scalar& s) noexcept {
		using std::cos;
		using std::exp;
		const Scalar e2 = eta * eta;
		if (e2 < static_cast<Scalar>(0.04)) {
			const Scalar one_s = static_cast<Scalar>(1.0);
			return static_cast<Scalar>(0.5) * e2 * (one_s + s * e2 / static_cast<Scalar>(12.0) * (one_s + s * e2 / static_cast<Scalar>(30.0) * (one_s + s * e2 / static_cast<Scalar>(56.0))));
		}
		if (s > static_cast<Scalar>(0.0)) {
			return static_cast<Scalar>(0.5) * (exp(eta) + exp(-eta)) - static_cast<Scalar>(1.0);
		}
		return static_cast<Scalar>(1.0) - cos(eta);
	}

	template <typename Scalar>
	[[nodiscard]] static Scalar ltb_solve_eta(const Scalar& y, const Scalar& s) noexcept {
		using std::abs;
		using std::cbrt;
		using std::log;
		using std::max;
		using std::min;
		const Scalar zero_s = static_cast<Scalar>(0.0);
		if (!(y > zero_s)) return zero_s;
		const Scalar two_s = static_cast<Scalar>(2.0);
		const Scalar bound = cbrt(static_cast<Scalar>(6.0) * y);
		Scalar eta = (s > zero_s) ? min(bound, log(two_s * y + two_s * bound + static_cast<Scalar>(1.0))) : static_cast<Scalar>(std::numbers::pi_v<double>);
		for (int i = 0; i < 40; ++i) {
			const Scalar slope = ltb_one_minus_trig(eta, s);
			if (slope < static_cast<Scalar>(1.0e-18)) break;
			const Scalar update = (ltb_eta_minus_trig(eta, s) - y) / slope;
			eta = max(eta - update, zero_s);
			if (abs(update) < static_cast<Scalar>(1.0e-14) * max(eta, static_cast<Scalar>(1.0e-3))) break;
		}
		return eta;
	}

	template <typename Scalar>
	[[nodiscard]] static Scalar ltb_omega(const Scalar& r, const GpuCameraPushConstants& params) noexcept {
		using std::max;
		using std::tanh;
		const Scalar one_s = static_cast<Scalar>(1.0);
		const Scalar two_s = static_cast<Scalar>(2.0);
		const Scalar width = max(static_cast<Scalar>(params.cosmology.ltb_void_width), static_cast<Scalar>(1.0e-9));
		const Scalar radius = static_cast<Scalar>(params.cosmology.ltb_void_radius);
		const Scalar inner = static_cast<Scalar>(params.cosmology.ltb_omega_inner);
		const Scalar outer = static_cast<Scalar>(params.cosmology.ltb_omega_outer);
		const Scalar step_val = (one_s - tanh((r - radius) / (two_s * width))) / (one_s + tanh(radius / (two_s * width)));
		return outer + (inner - outer) * step_val;
	}

	template <typename Scalar>
	[[nodiscard]] static Scalar ltb_omega_derivative(const Scalar& r, const GpuCameraPushConstants& params) noexcept {
		using std::max;
		using std::tanh;
		const Scalar one_s = static_cast<Scalar>(1.0);
		const Scalar two_s = static_cast<Scalar>(2.0);
		const Scalar width = max(static_cast<Scalar>(params.cosmology.ltb_void_width), static_cast<Scalar>(1.0e-9));
		const Scalar radius = static_cast<Scalar>(params.cosmology.ltb_void_radius);
		const Scalar t = tanh((r - radius) / (two_s * width));
		const Scalar norm = one_s + tanh(radius / (two_s * width));
		return (static_cast<Scalar>(params.cosmology.ltb_omega_inner) - static_cast<Scalar>(params.cosmology.ltb_omega_outer)) * (-(one_s - t * t) / (two_s * width)) / norm;
	}

	template <typename Scalar>
	[[nodiscard]] static Scalar ltb_age(const Scalar& omega, const GpuCameraPushConstants& params) noexcept {
		using std::abs;
		using std::acos;
		using std::clamp;
		using std::cos;
		using std::log;
		using std::max;
		using std::sin;
		using std::sqrt;
		const Scalar zero_s = static_cast<Scalar>(0.0);
		const Scalar one_s = static_cast<Scalar>(1.0);
		const Scalar two_s = static_cast<Scalar>(2.0);
		const Scalar h0 = static_cast<Scalar>(params.cosmology.ltb_hubble0);
		const Scalar d = one_s - omega;
		if (abs(d) < static_cast<Scalar>(1.0e-9)) return two_s / (static_cast<Scalar>(3.0) * h0);
		const Scalar c = (two_s - omega) / omega;
		if (d > zero_s) {
			const Scalar eta = log(max(c, one_s) + sqrt(max(c * c - one_s, zero_s)));
			return omega / (two_s * h0 * d * sqrt(d)) * ltb_eta_minus_trig(eta, one_s);
		}
		Scalar eta = acos(clamp(c, static_cast<Scalar>(-1.0), one_s));
		for (int i = 0; i < 2; ++i) {
			const Scalar sin_eta = sin(eta);
			if (abs(sin_eta) > static_cast<Scalar>(1.0e-6)) {
				eta += (cos(eta) - c) / sin_eta;
			}
		}
		const Scalar two_pi = static_cast<Scalar>(2.0 * std::numbers::pi_v<double>);
		return omega / (two_s * h0 * (-d) * sqrt(-d)) * ltb_eta_minus_trig(clamp(eta, zero_s, two_pi), static_cast<Scalar>(-1.0));
	}

	template <typename Scalar>
	static void ltb_shell(
		const Scalar& r, const Scalar& t, const Scalar& present_time, const GpuCameraPushConstants& params,
		Scalar& out_radius, Scalar& out_velocity, Scalar& out_curvature, bool& out_regular
	) noexcept {
		using std::abs;
		using std::cbrt;
		using std::max;
		using std::min;
		using std::sqrt;
		const Scalar zero_s = static_cast<Scalar>(0.0);
		const Scalar one_s = static_cast<Scalar>(1.0);
		const Scalar two_s = static_cast<Scalar>(2.0);
		const Scalar h0 = static_cast<Scalar>(params.cosmology.ltb_hubble0);
		const Scalar omega = ltb_omega(r, params);
		const Scalar d = one_s - omega;
		out_radius = static_cast<Scalar>(1.0e-9);
		out_velocity = zero_s;
		out_curvature = h0 * h0 * d * r * r;
		out_regular = false;
		const Scalar tau = t - (present_time - ltb_age(omega, params));
		if (!(tau > static_cast<Scalar>(1.0e-9))) return;
		Scalar areal = zero_s;
		if (abs(d) < static_cast<Scalar>(1.0e-9)) {
			areal = r * cbrt(static_cast<Scalar>(2.25) * h0 * h0 * tau * tau);
		} else if (d > zero_s) {
			const Scalar scale = omega / (two_s * h0 * d * sqrt(d));
			const Scalar eta = ltb_solve_eta(tau / scale, one_s);
			areal = r * omega / (two_s * d) * ltb_one_minus_trig(eta, one_s);
		} else {
			const Scalar scale = omega / (two_s * h0 * (-d) * sqrt(-d));
			const Scalar eta = ltb_solve_eta(min(tau / scale, static_cast<Scalar>(std::numbers::pi_v<double>)), static_cast<Scalar>(-1.0));
			areal = r * omega / (two_s * (-d)) * ltb_one_minus_trig(eta, static_cast<Scalar>(-1.0));
		}
		out_radius = max(areal, static_cast<Scalar>(1.0e-12));
		out_velocity = sqrt(max(h0 * h0 * omega * r * r * r / out_radius + out_curvature, zero_s));
		out_regular = true;
	}

	template <typename MetricType, typename ComputeScalar>
	[[nodiscard]] static Core::FourVector<ComputeScalar> spherical_analytic_acc(
		const MetricType& metric,
		const Core::FourVector<ComputeScalar>& xs,
		const Core::FourVector<ComputeScalar>& us,
		const GpuCameraPushConstants& params,
		ComputeScalar ltb_present
	) noexcept {
		using std::abs;
		using std::exp;
		using std::max;
		using std::sqrt;
		const ComputeScalar zero_s = static_cast<ComputeScalar>(0.0);
		const ComputeScalar one_s = static_cast<ComputeScalar>(1.0);
		const ComputeScalar two_s = static_cast<ComputeScalar>(2.0);
		const ComputeScalar half_s = static_cast<ComputeScalar>(0.5);

		const ComputeScalar t = xs(0);
		const ComputeScalar rr = max(abs(xs(1)), static_cast<ComputeScalar>(1.0e-9));

		ComputeScalar g0 = -one_s;
		ComputeScalar g1 = zero_s;
		ComputeScalar g2 = one_s;
		ComputeScalar dg_t0 = zero_s;
		ComputeScalar dg_t1 = zero_s;
		ComputeScalar dg_t2 = zero_s;
		ComputeScalar dg_r0 = zero_s;
		ComputeScalar dg_r1 = zero_s;
		ComputeScalar dg_r2 = zero_s;
		ComputeScalar s = rr;
		ComputeScalar ds_t = zero_s;
		ComputeScalar ds_r = one_s;

		if constexpr (std::is_same_v<MetricType, Metrics::LemaitreTolmanBondiMetric<ComputeScalar>>) {
			const ComputeScalar h0 = static_cast<ComputeScalar>(params.cosmology.ltb_hubble0);
			const ComputeScalar h = static_cast<ComputeScalar>(5.0e-3) * max(rr, one_s);
			const ComputeScalar rc = max(rr, two_s * h);
			ComputeScalar c_r, c_v, c_k, p_r, p_v, p_k, m_r, m_v, m_k, a_r, a_v, a_k;
			bool c_ok, p_ok, m_ok, a_ok;
			ltb_shell(rc, t, ltb_present, params, c_r, c_v, c_k, c_ok);
			ltb_shell(rc + h, t, ltb_present, params, p_r, p_v, p_k, p_ok);
			ltb_shell(rc - h, t, ltb_present, params, m_r, m_v, m_k, m_ok);
			if (rr >= two_s * h) {
				a_r = c_r; a_v = c_v; a_k = c_k;
			} else {
				ltb_shell(rr, t, ltb_present, params, a_r, a_v, a_k, a_ok);
			}
			const ComputeScalar omega = ltb_omega(rr, params);
			const ComputeScalar curvature_r = h0 * h0 * (-ltb_omega_derivative(rr, params) * rr * rr + two_s * (one_s - omega) * rr);
			const ComputeScalar radius_r = (p_r - m_r) / (two_s * h);
			const ComputeScalar velocity_r = (p_v - m_v) / (two_s * h);
			const ComputeScalar radius_rr = (p_r - two_s * c_r + m_r) / (h * h);
			const ComputeScalar one_plus_k = max(one_s + a_k, static_cast<ComputeScalar>(1.0e-9));
			g0 = -one_s;
			g1 = zero_s;
			g2 = radius_r * radius_r / one_plus_k;
			dg_t2 = two_s * radius_r * velocity_r / one_plus_k;
			dg_r2 = two_s * radius_r * radius_rr / one_plus_k - radius_r * radius_r * curvature_r / (one_plus_k * one_plus_k);
			s = a_r;
			ds_t = a_v;
			ds_r = radius_r;
		} else if constexpr (std::is_same_v<MetricType, ModifiedGravity::TeVeSSpacetimeMetric<ComputeScalar>>) {
			const ComputeScalar horizon = static_cast<ComputeScalar>(metric.schwarzschild_radius());
			const ComputeScalar phi = static_cast<ComputeScalar>(metric.scalar_field_phi(rr));
			const ComputeScalar dphi = static_cast<ComputeScalar>(metric.d_phi_dr(rr));
			const ComputeScalar factor = max(one_s - horizon / rr, static_cast<ComputeScalar>(1.0e-12));
			const ComputeScalar dfactor = horizon / (rr * rr);
			const ComputeScalar conformal_plus = exp(two_s * phi);
			const ComputeScalar conformal_minus = one_s / conformal_plus;
			g0 = -conformal_plus * factor;
			g1 = zero_s;
			g2 = conformal_minus / factor;
			dg_r0 = -conformal_plus * (two_s * dphi * factor + dfactor);
			dg_r2 = conformal_minus * (-two_s * dphi / factor - dfactor / (factor * factor));
			const ComputeScalar shrink = sqrt(conformal_minus);
			s = rr * shrink;
			ds_r = shrink * (one_s - rr * dphi);
		} else if constexpr (std::is_same_v<MetricType, Metrics::VaidyaEvaporatingMetric<ComputeScalar>>) {
			const ComputeScalar mass = static_cast<ComputeScalar>(metric.mass_at(t));
			const ComputeScalar rate = -static_cast<ComputeScalar>(params.cosmology.evaporation_rate) / (mass * mass);
			g0 = -(one_s - two_s * mass / rr);
			g1 = one_s;
			g2 = zero_s;
			dg_t0 = two_s * rate / rr;
			dg_r0 = -two_s * mass / (rr * rr);
		} else if constexpr (std::is_same_v<MetricType, Metrics::EddingtonFinkelsteinMetric<ComputeScalar>>) {
			const ComputeScalar rs = two_s * static_cast<ComputeScalar>(std::max(params.metric_mass, 1.0e-4));
			g0 = -(one_s - rs / rr);
			g1 = one_s;
			g2 = zero_s;
			dg_r0 = -rs / (rr * rr);
		} else if constexpr (std::is_same_v<MetricType, Metrics::PainleveGullstrandMetric<ComputeScalar>>) {
			const ComputeScalar rs = two_s * static_cast<ComputeScalar>(std::max(params.metric_mass, 1.0e-4));
			g0 = -(one_s - rs / rr);
			g1 = sqrt(rs / rr);
			g2 = one_s;
			dg_r0 = -rs / (rr * rr);
			dg_r1 = -half_s * sqrt(rs) / (rr * sqrt(rr));
		}

		ComputeScalar det = g0 * g2 - g1 * g1;
		const ComputeScalar eps_30 = static_cast<ComputeScalar>(1e-30);
		if (abs(det) < eps_30) {
			det = (det < zero_s) ? -eps_30 : eps_30;
		}
		const ComputeScalar inv[3] = {g2 / det, -g1 / det, g0 / det};
		const ComputeScalar d[2][3] = {
			{dg_t0, dg_t1, dg_t2},
			{dg_r0, dg_r1, dg_r2}
		};
		const ComputeScalar kv[2] = {us(0), us(1)};
		const ComputeScalar ds[2] = {ds_t, ds_r};
		const ComputeScalar safe_s = max(s, static_cast<ComputeScalar>(1e-12));
		const ComputeScalar k3 = us(3);
		const ComputeScalar centrifugal = safe_s * k3 * k3;

		Core::FourVector<ComputeScalar> acc;
		acc.zero();
		for (int a = 0; a < 2; ++a) {
			ComputeScalar sum = zero_s;
			for (int b = 0; b < 2; ++b) {
				for (int c = 0; c < 2; ++c) {
					ComputeScalar gamma_sum = zero_s;
					for (int e = 0; e < 2; ++e) {
						gamma_sum += inv[a + e] * (d[b][e + c] + d[c][e + b] - d[e][b + c]);
					}
					sum -= half_s * gamma_sum * kv[b] * kv[c];
				}
				sum += centrifugal * inv[a + b] * ds[b];
			}
			acc(static_cast<size_t>(a)) = sum;
		}
		acc(3) = -(two_s * k3 / safe_s) * (kv[0] * ds_t + kv[1] * ds_r);
		return acc;
	}

public:
	template <typename Scalar = double>
	static void extended_warp_shape(const GpuCameraPushConstants& params, const Scalar& rs, Scalar& f, Scalar& df) noexcept {
		using std::tanh;
		const Scalar one_s = static_cast<Scalar>(1.0);
		const Scalar two_s = static_cast<Scalar>(2.0);
		const Scalar sigma = static_cast<Scalar>(std::max(params.warp_wall_sharpness, 1.0e-3));
		const Scalar radius = static_cast<Scalar>(std::max(params.warp_bubble_radius, 1.0e-3));
		const Scalar tp = tanh(sigma * (rs + radius));
		const Scalar tm = tanh(sigma * (rs - radius));
		const Scalar tr = tanh(sigma * radius);
		f = (tp - tm) / (two_s * tr);
		df = sigma * ((one_s - tp * tp) - (one_s - tm * tm)) / (two_s * tr);
	}

	template <typename Scalar = double>
	[[nodiscard]] static Scalar extended_hubble(const GpuCameraPushConstants& params, const Scalar& a) noexcept {
		using std::sqrt;
		if (params.metric_type == 11U || params.metric_type == 12U) {
			return static_cast<Scalar>(Cosmology::TabulatedExpansionHistory::hubble(params.cosmology, static_cast<double>(a)));
		}
		const Scalar h0 = static_cast<Scalar>(std::max(std::sqrt(std::max(params.cosmological_lambda, 0.0) / 2.1), 1.0e-3));
		const Scalar inv_a = static_cast<Scalar>(1.0) / std::max(a, static_cast<Scalar>(1.0e-6));
		const Scalar inv_a3 = inv_a * inv_a * inv_a;
		return h0 * sqrt(static_cast<Scalar>(9.0e-5) * inv_a3 * inv_a + static_cast<Scalar>(0.3) * inv_a3 + static_cast<Scalar>(0.7));
	}

	template <typename Scalar = double>
	[[nodiscard]] static std::array<Scalar, 4> extended_derivatives(
		const GpuCameraPushConstants& params,
		uint32_t kind,
		const std::array<Scalar, 4>& x,
		const std::array<Scalar, 4>& u,
		std::array<Scalar, 4>& dx
	) noexcept {
		using std::sqrt;
		using std::exp;
		using std::sin;
		using std::cos;
		using std::abs;
		const Scalar two_s = static_cast<Scalar>(2.0);
		if (kind == 7U) {
			const Scalar a = std::max(x[0], static_cast<Scalar>(1.0e-6));
			const Scalar h = extended_hubble<Scalar>(params, a);
			const Scalar speed_sq = u[1] * u[1] + u[2] * u[2] + u[3] * u[3];
			dx = {a * h * u[0], u[1], u[2], u[3]};
			return {-a * a * h * speed_sq, -two_s * h * u[0] * u[1], -two_s * h * u[0] * u[2], -two_s * h * u[0] * u[3]};
		}
		dx = u;
		if (kind == 8U) {
			const Scalar b0 = static_cast<Scalar>(std::max(params.wormhole_throat, 1.0e-3));
			const Scalar l = x[1];
			const Scalar r2 = l * l + b0 * b0;
			const Scalar r = sqrt(r2);
			const Scalar tidal = static_cast<Scalar>(params.wormhole_tidal_potential);
			const Scalar dphi = tidal * l / (r2 * r);
			const Scalar e2 = exp(-two_s * tidal / r);
			const Scalar sin_t = sin(x[2]);
			const Scalar cos_t = cos(x[2]);
			const Scalar eps_s = static_cast<Scalar>(1.0e-9);
			const Scalar safe_sin = (abs(sin_t) > eps_s) ? sin_t : ((sin_t >= static_cast<Scalar>(0.0)) ? eps_s : -eps_s);
			const Scalar g = l / r2;
			return {
				-two_s * dphi * u[0] * u[1],
				-dphi * e2 * u[0] * u[0] + l * u[2] * u[2] + l * sin_t * sin_t * u[3] * u[3],
				-two_s * g * u[1] * u[2] + sin_t * cos_t * u[3] * u[3],
				-two_s * g * u[1] * u[3] - two_s * (cos_t / safe_sin) * u[2] * u[3]
			};
		}
		const Scalar rs = std::max(sqrt(x[1] * x[1] + x[2] * x[2] + x[3] * x[3]), static_cast<Scalar>(1.0e-9));
		Scalar f{};
		Scalar df{};
		extended_warp_shape<Scalar>(params, rs, f, df);
		const Scalar wv = static_cast<Scalar>(params.warp_velocity);
		const Scalar s = wv * f;
		const Scalar gradient_scale = wv * df / rs;
		const std::array<Scalar, 3> grad{gradient_scale * x[1], gradient_scale * x[2], gradient_scale * x[3]};
		const Scalar ug = u[1] * grad[0] + u[2] * grad[1] + u[3] * grad[2];
		const Scalar term_common = s * u[0] * u[0] - u[0] * u[1];
		const Scalar a_t = ug * (two_s * s * u[0] - u[1]);
		const Scalar a_x = -ug * u[0] - grad[0] * term_common;
		const Scalar a_y = -grad[1] * term_common;
		const Scalar a_z = -grad[2] * term_common;
		return {a_t + s * a_x, s * a_t - (static_cast<Scalar>(1.0) - s * s) * a_x, -a_y, -a_z};
	}

	template <typename Scalar = double>
	[[nodiscard]] static GpuPixelOutput trace_extended_photon(
		const GpuCameraPushConstants& params,
		const std::array<Scalar, 3>& ray_dir,
		std::span<const GpuBodyData> bodies,
		const BodyRaytracer::BodyBvh* body_bvh = nullptr,
		const ComplexSceneGpuData* complex_scene = nullptr
	) noexcept {
		using std::sqrt;
		using std::sin;
		using std::cos;
		using std::abs;
		using std::exp;
		using std::isfinite;
		const uint32_t kind = (params.metric_type == 11U || params.metric_type == 12U) ? 7U : params.metric_type;
		const Scalar zero_s = static_cast<Scalar>(0.0);
		const Scalar one_s = static_cast<Scalar>(1.0);
		const Scalar two_s = static_cast<Scalar>(2.0);
		const Scalar half_s = static_cast<Scalar>(0.5);
		const Scalar pi_s = static_cast<Scalar>(std::numbers::pi_v<double>);
		const Scalar obs_r = std::max(static_cast<Scalar>(params.observer_position[1]), static_cast<Scalar>(1.0e-6));
		const Scalar obs_th = std::clamp(static_cast<Scalar>(params.observer_position[2]), static_cast<Scalar>(0.001), pi_s - static_cast<Scalar>(0.001));
		const Scalar obs_ph = static_cast<Scalar>(params.observer_position[3]);
		const auto obs_cart = RaytraceCommon::spherical_to_cartesian<Scalar>(obs_r, obs_th, obs_ph);
		const Scalar sin_t = sin(obs_th);
		const Scalar cos_t = cos(obs_th);
		const Scalar sin_p = sin(obs_ph);
		const Scalar cos_p = cos(obs_ph);
		const std::array<Scalar, 3> er{sin_t * cos_p, sin_t * sin_p, cos_t};
		const std::array<Scalar, 3> eth{cos_t * cos_p, cos_t * sin_p, -sin_t};
		const std::array<Scalar, 3> eph{-sin_p, cos_p, zero_s};
		const auto dot3 = [](const std::array<Scalar, 3>& a, const std::array<Scalar, 3>& b) noexcept -> Scalar {
			return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		};
		const Scalar b0 = static_cast<Scalar>(std::max(params.wormhole_throat, 1.0e-3));

		std::array<Scalar, 4> x{zero_s, obs_cart[0], obs_cart[1], obs_cart[2]};
		std::array<Scalar, 4> u{-one_s, ray_dir[0], ray_dir[1], ray_dir[2]};
		if (kind == 8U) {
			const Scalar r_areal = std::max(obs_r, b0 * static_cast<Scalar>(1.0001));
			const Scalar l0 = sqrt(std::max(r_areal * r_areal - b0 * b0, zero_s));
			x = {zero_s, l0, obs_th, obs_ph};
			u = {-exp(static_cast<Scalar>(params.wormhole_tidal_potential) / r_areal), dot3(ray_dir, er), dot3(ray_dir, eth) / r_areal, dot3(ray_dir, eph) / (r_areal * sin_t)};
		} else if (kind == 9U) {
			Scalar wf{};
			Scalar wdf{};
			extended_warp_shape<Scalar>(params, sqrt(dot3(obs_cart, obs_cart)), wf, wdf);
			u[1] -= static_cast<Scalar>(params.warp_velocity) * wf;
		} else {
			x[0] = one_s;
		}

		const auto to_cartesian = [&](const std::array<Scalar, 4>& state) noexcept -> std::array<double, 3> {
			if (kind == 8U) {
				const double l_d = static_cast<double>(state[1]);
				const double b0_d = static_cast<double>(b0);
				return RaytraceCommon::spherical_to_cartesian(std::sqrt(l_d * l_d + b0_d * b0_d), static_cast<double>(state[2]), static_cast<double>(state[3]));
			}
			return {static_cast<double>(state[1]), static_cast<double>(state[2]), static_cast<double>(state[3])};
		};

		std::array<double, 3> accum{0.0, 0.0, 0.0};
		double throughput = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;
		double redshift = 1.0;
		bool exited = false;
		const bool bodies_traced = ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty();
		const bool dark_matter_active = (kind != 8U) && DarkMatter::DarkMatterLensing::is_active(params.dark_matter);
		const Scalar escape = static_cast<Scalar>(std::max(params.escape_radius, 1.0));
		const double b0_d = static_cast<double>(b0);
		const double warp_radius = std::max(params.warp_bubble_radius, 1.0e-3);
		const double warp_sigma = std::max(params.warp_wall_sharpness, 1.0e-3);
		const double far_scale = params.far_field_step_scale;
		std::array<double, 3> prev_cart = to_cartesian(x);
		bool prev_valid = (kind != 8U) || (x[1] > zero_s);

		for (uint32_t step = 0; step < params.max_integration_steps && throughput > 0.01; ++step) {
			iters = step + 1;
			const Scalar radius_xyz_s = sqrt(x[1] * x[1] + x[2] * x[2] + x[3] * x[3]);
			if (kind == 8U && abs(x[1]) >= escape) {
				exited = true;
				break;
			}
			if (kind == 9U && radius_xyz_s >= escape) {
				exited = true;
				break;
			}
			if (kind == 7U) {
				if (x[0] < static_cast<Scalar>(1.0e-3)) {
					status = PixelFlags::HORIZON_ABSORBED;
					throughput = 0.0;
					break;
				}
				if (radius_xyz_s >= escape) {
					exited = true;
					break;
				}
			}

			double dt_d = 0.0;
			if (kind == 8U) {
				const double x1_d = static_cast<double>(x[1]);
				const double r_areal = std::sqrt(x1_d * x1_d + b0_d * b0_d);
				const double pole_guard = std::clamp(std::abs(std::sin(static_cast<double>(x[2]))) * 12.0 * params.pole_guard_precision_scale, 0.02, 1.0);
				const double far_factor = 1.0 + (far_scale - 1.0) * std::clamp((r_areal - 20.0 * b0_d) / std::max(80.0 * b0_d, 1.0e-9), 0.0, 1.0);
				dt_d = std::clamp(params.step_size_factor * std::sqrt(r_areal * b0_d) * far_factor, params.min_step_size, params.max_step_size * far_scale) * pole_guard;
			} else if (kind == 9U) {
				const double radius_xyz = static_cast<double>(radius_xyz_s);
				const double wall_scale = std::abs(radius_xyz - warp_radius) + 1.0 / warp_sigma;
				const double far_factor = 1.0 + (far_scale - 1.0) * std::clamp((radius_xyz - 3.0 * warp_radius) / std::max(10.0 * warp_radius, 1.0e-9), 0.0, 1.0);
				dt_d = std::clamp(params.step_size_factor * wall_scale * far_factor, params.min_step_size, params.max_step_size * far_scale);
			} else {
				const double h = static_cast<double>(extended_hubble<Scalar>(params, x[0]));
				const double u0_d = static_cast<double>(u[0]);
				const double u1_d = static_cast<double>(u[1]);
				const double u2_d = static_cast<double>(u[2]);
				const double u3_d = static_cast<double>(u[3]);
				const double speed = std::max(std::sqrt(u1_d * u1_d + u2_d * u2_d + u3_d * u3_d), 1.0e-9);
				const double spatial_step = params.step_size_factor * 30.0 / speed;
				const double time_step = 0.03 / std::max(h * std::abs(u0_d), 1.0e-12);
				dt_d = std::clamp(std::min(spatial_step, time_step), 1.0e-9, params.max_step_size * far_scale);
			}
			if (dark_matter_active) {
				const double u1_d = static_cast<double>(u[1]);
				const double u2_d = static_cast<double>(u[2]);
				const double u3_d = static_cast<double>(u[3]);
				const double speed = std::max(std::sqrt(u1_d * u1_d + u2_d * u2_d + u3_d * u3_d), 1.0);
				dt_d = std::min(dt_d, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, prev_cart) / speed);
			}
			const Scalar dt = static_cast<Scalar>(dt_d);
			const Scalar half_dt = half_s * dt;

			std::array<Scalar, 4> k1x{}, k2x{}, k3x{}, k4x{}, xs{}, us{};
			const auto k1u = extended_derivatives<Scalar>(params, kind, x, u, k1x);
			for (size_t i = 0; i < 4; ++i) {
				xs[i] = x[i] + half_dt * k1x[i];
				us[i] = u[i] + half_dt * k1u[i];
			}
			const auto k2u = extended_derivatives<Scalar>(params, kind, xs, us, k2x);
			for (size_t i = 0; i < 4; ++i) {
				xs[i] = x[i] + half_dt * k2x[i];
				us[i] = u[i] + half_dt * k2u[i];
			}
			const auto k3u = extended_derivatives<Scalar>(params, kind, xs, us, k3x);
			for (size_t i = 0; i < 4; ++i) {
				xs[i] = x[i] + dt * k3x[i];
				us[i] = u[i] + dt * k3u[i];
			}
			const auto k4u = extended_derivatives<Scalar>(params, kind, xs, us, k4x);
			const Scalar sixth = dt / static_cast<Scalar>(6.0);
			for (size_t i = 0; i < 4; ++i) {
				x[i] += sixth * (k1x[i] + two_s * k2x[i] + two_s * k3x[i] + k4x[i]);
				u[i] += sixth * (k1u[i] + two_s * k2u[i] + two_s * k3u[i] + k4u[i]);
			}

			if (!isfinite(x[0]) || !isfinite(x[1]) || !isfinite(x[2]) || !isfinite(x[3])
				|| !isfinite(u[0]) || !isfinite(u[1]) || !isfinite(u[2]) || !isfinite(u[3])) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			if (kind == 8U) {
				if (x[2] < zero_s) {
					x[2] = -x[2];
					x[3] += pi_s;
					u[2] = -u[2];
				} else if (x[2] > pi_s) {
					x[2] = two_s * pi_s - x[2];
					x[3] += pi_s;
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
					const double x1_d = static_cast<double>(x[1]);
					const double x2_d = static_cast<double>(x[2]);
					const double x3_d = static_cast<double>(x[3]);
					extended_warp_shape(params, std::sqrt(x1_d * x1_d + x2_d * x2_d + x3_d * x3_d), wf, wdf);
					shift[0] = params.warp_velocity * wf;
				}
				const std::array<double, 3> view{static_cast<double>(u[1]) + shift[0], static_cast<double>(u[2]) + shift[1], static_cast<double>(u[3]) + shift[2]};
				const auto kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, middle, view, dt_d);
				u[1] = static_cast<Scalar>(kicked[0] - shift[0]);
				u[2] = static_cast<Scalar>(kicked[1] - shift[1]);
				u[3] = static_cast<Scalar>(kicked[2] - shift[2]);
				RaytraceCommon::accumulate_dark_matter_emission(params, prev_cart, cart, accum[0], accum[1], accum[2], throughput);
			}

			const bool cart_valid = (kind != 8U) || (x[1] > zero_s);
			if (bodies_traced && prev_valid && cart_valid) {
				const double seg_dx = cart[0] - prev_cart[0];
				const double seg_dy = cart[1] - prev_cart[1];
				const double seg_dz = cart[2] - prev_cart[2];
				const double seg_len = std::sqrt(seg_dx * seg_dx + seg_dy * seg_dy + seg_dz * seg_dz);
				if (seg_len > 1.0e-12) {
					const std::array<double, 3> seg_dir{seg_dx / seg_len, seg_dy / seg_len, seg_dz / seg_len};
					const auto segment_hit = BodyRaytracer::evaluate_3d_bodies(prev_cart, seg_dir, bodies, params, {}, seg_len + 1e-6, body_bvh, complex_scene);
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
							const double x1_d = static_cast<double>(x[1]);
							const double x2_d = static_cast<double>(x[2]);
							const double x3_d = static_cast<double>(x[3]);
							const double r_ar = std::sqrt(x1_d * x1_d + b0_d * b0_d);
							const double sw = std::sin(x2_d);
							const double cw = std::cos(x2_d);
							const double spw = std::sin(x3_d);
							const double cpw = std::cos(x3_d);
							const std::array<double, 3> erw{sw * cpw, sw * spw, cw};
							const std::array<double, 3> ethw{cw * cpw, cw * spw, -sw};
							const std::array<double, 3> ephw{-spw, cpw, 0.0};
							const double dr_d = (x1_d / r_ar) * static_cast<double>(u[1]);
							const double u2_d = static_cast<double>(u[2]);
							const double u3_d = static_cast<double>(u[3]);
							const std::array<double, 3> vw{
								dr_d * erw[0] + (r_ar * u2_d) * ethw[0] + (r_ar * sw * u3_d) * ephw[0],
								dr_d * erw[1] + (r_ar * u2_d) * ethw[1] + (r_ar * sw * u3_d) * ephw[1],
								dr_d * erw[2] + (r_ar * u2_d) * ethw[2] + (r_ar * sw * u3_d) * ephw[2]
							};
							const auto vn = RaytraceCommon::rotate_between_unit_dirs(vw, seg_dir, segment_hit.refracted_dir);
							const double safe_sw = (std::abs(sw) > 1.0e-9) ? sw : ((sw >= 0.0) ? 1.0e-9 : -1.0e-9);
							const auto dot_d = [](const std::array<double, 3>& a, const std::array<double, 3>& b) noexcept {
								return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
							};
							u[1] = static_cast<Scalar>(dot_d(vn, erw) * (r_ar / std::max(x1_d, 1.0e-9)));
							u[2] = static_cast<Scalar>(dot_d(vn, ethw) / r_ar);
							u[3] = static_cast<Scalar>(dot_d(vn, ephw) / (r_ar * safe_sw));
						} else {
							const auto un = RaytraceCommon::rotate_between_unit_dirs(
								std::array<Scalar, 3>{u[1], u[2], u[3]}, seg_dir, segment_hit.refracted_dir
							);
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
				sky_dir = RaytraceCommon::spherical_to_cartesian(1.0, static_cast<double>(x[2]), static_cast<double>(x[3]));
			} else {
				const double u1_d = static_cast<double>(u[1]);
				const double u2_d = static_cast<double>(u[2]);
				const double u3_d = static_cast<double>(u[3]);
				const double length = std::max(std::sqrt(u1_d * u1_d + u2_d * u2_d + u3_d * u3_d), 1.0e-12);
				sky_dir = {u1_d / length, u2_d / length, u3_d / length};
			}
			bool exit_body_hit = false;
			if (bodies_traced && (kind != 8U || x[1] > zero_s)) {
				const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(prev_cart, sky_dir, bodies, params, {}, 1e30, body_bvh, complex_scene);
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
				if (kind == 8U && x[1] < zero_s) {
					sky = {sky[2], sky[1], sky[0]};
				}
				if (kind == 7U) {
					const float a = static_cast<float>(x[0]);
					sky = {sky[0] * a * a, sky[1] * a * a * a, sky[2] * a * a * a * a};
					redshift = static_cast<double>(a);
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

	template <typename MetricType, typename ComputeScalar = double>
		requires Metrics::SpacetimeMetric<MetricType, ComputeScalar>
	[[nodiscard]] static GpuPixelOutput trace_spherical_photon(
		const MetricType& metric,
		double time_origin,
		double radius_origin,
		const std::array<double, 3>& ray_dir,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies,
		const BodyRaytracer::BodyBvh* body_bvh = nullptr,
		const ComplexSceneGpuData* complex_scene = nullptr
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

		const auto make_frame = [](const Core::MetricTensor<ComputeScalar>& g, Core::FourVector<ComputeScalar>& u, Core::FourVector<ComputeScalar>& e) noexcept {
			const ComputeScalar g00 = std::min(g(0, 0), static_cast<ComputeScalar>(-1e-12));
			const ComputeScalar u_t = static_cast<ComputeScalar>(1.0) / std::sqrt(-g00);
			const ComputeScalar e_r = static_cast<ComputeScalar>(1.0) / std::sqrt(std::max(g(1, 1) - g(0, 1) * g(0, 1) / g00, static_cast<ComputeScalar>(1e-12)));
			u.zero();
			e.zero();
			u(0) = u_t;
			e(0) = -g(0, 1) * e_r / g00;
			e(1) = e_r;
		};

		const auto g_dot = [](const Core::MetricTensor<ComputeScalar>& g, const Core::FourVector<ComputeScalar>& a, const Core::FourVector<ComputeScalar>& b) noexcept -> double {
			return static_cast<double>(g(0, 0) * a(0) * b(0) + g(0, 1) * (a(0) * b(1) + a(1) * b(0)) + g(1, 1) * a(1) * b(1) + g(3, 3) * a(3) * b(3));
		};

		const auto horizon_at = [&](double coordinate_time) noexcept -> double {
			if constexpr (requires { metric.mass_at(static_cast<ComputeScalar>(coordinate_time)); }) {
				return 2.0 * static_cast<double>(metric.mass_at(static_cast<ComputeScalar>(coordinate_time)));
			} else if constexpr (requires { metric.schwarzschild_radius(); }) {
				return static_cast<double>(metric.schwarzschild_radius());
			} else {
				return 0.0;
			}
		};

		const bool use_analytic_christoffel = (params.cpu_analytic_christoffel != 0U);
		const ComputeScalar ltb_present = static_cast<ComputeScalar>(time_origin);
		const auto compute_acc = [&](const Core::FourVector<ComputeScalar>& xs, const Core::FourVector<ComputeScalar>& us) noexcept -> Core::FourVector<ComputeScalar> {
			if (use_analytic_christoffel) {
				if constexpr (
					std::is_same_v<MetricType, Metrics::LemaitreTolmanBondiMetric<ComputeScalar>>
					|| std::is_same_v<MetricType, ModifiedGravity::TeVeSSpacetimeMetric<ComputeScalar>>
					|| std::is_same_v<MetricType, Metrics::VaidyaEvaporatingMetric<ComputeScalar>>
					|| std::is_same_v<MetricType, Metrics::EddingtonFinkelsteinMetric<ComputeScalar>>
					|| std::is_same_v<MetricType, Metrics::PainleveGullstrandMetric<ComputeScalar>>
				) {
					return spherical_analytic_acc<MetricType, ComputeScalar>(metric, xs, us, params, ltb_present);
				}
			}
			const auto gamma = Core::compute_christoffel<Core::DerivativeOrder::EighthOrder, MetricType, ComputeScalar>(metric, xs);
			Core::FourVector<ComputeScalar> acc;
			acc.zero();
			for (size_t mu = 0; mu < 4; ++mu) {
				ComputeScalar sum = static_cast<ComputeScalar>(0.0);
				for (size_t alpha = 0; alpha < 4; ++alpha) {
					const ComputeScalar u_a = us(alpha);
					if (u_a == static_cast<ComputeScalar>(0.0)) continue;
					sum -= gamma(mu, alpha, alpha) * u_a * u_a;
					for (size_t beta = alpha + 1; beta < 4; ++beta) {
						const ComputeScalar u_b = us(beta);
						if (u_b != static_cast<ComputeScalar>(0.0)) {
							sum -= static_cast<ComputeScalar>(2.0) * gamma(mu, alpha, beta) * u_a * u_b;
						}
					}
				}
				acc(mu) = sum;
			}
			return acc;
		};

		Core::FourVector<ComputeScalar> x(
			static_cast<ComputeScalar>(time_origin), static_cast<ComputeScalar>(radius_origin),
			static_cast<ComputeScalar>(half_pi), static_cast<ComputeScalar>(0.0)
		);
		const auto g_start = metric.metric_tensor(x);
		Core::FourVector<ComputeScalar> frame_u;
		Core::FourVector<ComputeScalar> frame_e;
		make_frame(g_start, frame_u, frame_e);
		Core::FourVector<ComputeScalar> k;
		k.zero();
		k(0) = -frame_u(0) + static_cast<ComputeScalar>(n_radial) * frame_e(0);
		k(1) = static_cast<ComputeScalar>(n_radial) * frame_e(1);
		k(3) = static_cast<ComputeScalar>(n_tangent) / std::sqrt(std::max(g_start(3, 3), static_cast<ComputeScalar>(1e-24)));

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
			const double x0_d = static_cast<double>(x(0));
			const double x1_d = static_cast<double>(x(1));
			const double areal = std::sqrt(std::max(static_cast<double>(g(3, 3)), 1e-24));

			if constexpr (requires { metric.is_regular(x); }) {
				if (!metric.is_regular(x)) {
					status = PixelFlags::HORIZON_ABSORBED;
					throughput = 0.0;
					break;
				}
			}
			const double horizon = horizon_at(x0_d);
			if (horizon > 0.0 && x1_d <= horizon * 1.0001) {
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
				const double r_scale = std::max(x1_d - horizon, 0.02 * mass);
				const double far_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((x1_d - 20.0 * horizon) / std::max(80.0 * horizon, 1e-9), 0.0, 1.0);
				dt_mag = std::clamp(params.step_size_factor * std::sqrt(x1_d * r_scale) * far_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			} else {
				double hubble = 0.0;
				if constexpr (requires { metric.profile(); }) {
					const auto shell = metric.profile().shell(static_cast<double>(std::max(std::abs(x(1)), static_cast<ComputeScalar>(1e-9))), static_cast<double>(x(0)));
					hubble = static_cast<double>(shell.velocity) / std::max(static_cast<double>(shell.radius), 1e-12);
				}
				const double scale = std::min(areal, 0.1 / std::max(hubble, 1e-6));
				dt_mag = std::clamp(params.step_size_factor * scale, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			}
			if (dark_active) {
				dt_mag = std::min(dt_mag, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, prev_cart));
			}
			const ComputeScalar dt = static_cast<ComputeScalar>(dt_mag);
			const ComputeScalar half_dt = static_cast<ComputeScalar>(0.5) * dt;
			const ComputeScalar two_s = static_cast<ComputeScalar>(2.0);
			const Core::FourVector<ComputeScalar> k_before = k;

			const auto k1_x = k;
			const auto k1_u = compute_acc(x, k);
			Core::FourVector<ComputeScalar> x2 = x;
			Core::FourVector<ComputeScalar> u2 = k;
			for (size_t i = 0; i < 4; ++i) {
				x2(i) += half_dt * k1_x(i);
				u2(i) += half_dt * k1_u(i);
			}
			const auto k2_x = u2;
			const auto k2_u = compute_acc(x2, u2);
			Core::FourVector<ComputeScalar> x3 = x;
			Core::FourVector<ComputeScalar> u3 = k;
			for (size_t i = 0; i < 4; ++i) {
				x3(i) += half_dt * k2_x(i);
				u3(i) += half_dt * k2_u(i);
			}
			const auto k3_x = u3;
			const auto k3_u = compute_acc(x3, u3);
			Core::FourVector<ComputeScalar> x4 = x;
			Core::FourVector<ComputeScalar> u4 = k;
			for (size_t i = 0; i < 4; ++i) {
				x4(i) += dt * k3_x(i);
				u4(i) += dt * k3_u(i);
			}
			const auto k4_x = u4;
			const auto k4_u = compute_acc(x4, u4);
			const ComputeScalar sixth_dt = dt / static_cast<ComputeScalar>(6.0);
			for (size_t i = 0; i < 4; ++i) {
				x(i) += sixth_dt * (k1_x(i) + two_s * k2_x(i) + two_s * k3_x(i) + k4_x(i));
				k(i) += sixth_dt * (k1_u(i) + two_s * k2_u(i) + two_s * k3_u(i) + k4_u(i));
			}
			x(2) = static_cast<ComputeScalar>(half_pi);
			k(2) = static_cast<ComputeScalar>(0.0);

			if (!std::isfinite(x(0)) || !std::isfinite(x(1)) || !std::isfinite(x(3)) || !std::isfinite(k(0)) || !std::isfinite(k(1)) || !std::isfinite(k(3))) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (x(1) < static_cast<ComputeScalar>(0.0)) {
				x(1) = -x(1);
				k(1) = -k(1);
				x(3) += static_cast<ComputeScalar>(pi);
			}

			if (!need_cart) {
				continue;
			}

			const auto g_after = metric.metric_tensor(x);
			const double areal_after = std::sqrt(std::max(static_cast<double>(g_after(3, 3)), 1e-24));
			Vec3 radial_hat{}, tangent_hat{};
			plane_dirs(static_cast<double>(x(3)), radial_hat, tangent_hat);
			const Vec3 cart{areal_after * radial_hat[0], areal_after * radial_hat[1], areal_after * radial_hat[2]};

			if (dark_active) {
				const Vec3 middle{0.5 * (prev_cart[0] + cart[0]), 0.5 * (prev_cart[1] + cart[1]), 0.5 * (prev_cart[2] + cart[2])};
				RaytraceCommon::accumulate_dark_matter_emission(params, prev_cart, cart, accum_r, accum_g, accum_b, throughput);
				Core::FourVector<ComputeScalar> kick_u, kick_e;
				make_frame(g_after, kick_u, kick_e);
				const double omega = g_dot(g_after, k, kick_u);
				const double radial_part = g_dot(g_after, k, kick_e);
				const double tangent_part = static_cast<double>(k(3)) * areal_after;
				const double norm = std::hypot(radial_part, tangent_part);
				if (norm > 1e-12) {
					const Vec3 look{
						(radial_part * radial_hat[0] + tangent_part * tangent_hat[0]) / norm,
						(radial_part * radial_hat[1] + tangent_part * tangent_hat[1]) / norm,
						(radial_part * radial_hat[2] + tangent_part * tangent_hat[2]) / norm
					};
					const auto kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, middle, look, dt_mag);
					const double plane_radial = dot3(kicked, radial_hat);
					const double plane_tangent = dot3(kicked, tangent_hat);
					const double plane_norm = std::hypot(plane_radial, plane_tangent);
					if (plane_norm > 1e-12) {
						const ComputeScalar new_radial = static_cast<ComputeScalar>(omega * plane_radial / plane_norm);
						const ComputeScalar new_tangent = static_cast<ComputeScalar>(omega * plane_tangent / plane_norm);
						k(0) = -static_cast<ComputeScalar>(omega) * kick_u(0) + new_radial * kick_e(0);
						k(1) = new_radial * kick_e(1);
						k(3) = new_tangent / static_cast<ComputeScalar>(areal_after);
					}
				}
			}

			if (bodies_traced) {
				const auto segment_hit = BodyRaytracer::evaluate_3d_body_segment(prev_cart, cart, bodies, params, std::span<const uint32_t>{}, body_bvh, complex_scene);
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
					Core::FourVector<ComputeScalar> bend_u, bend_e;
					make_frame(g_after, bend_u, bend_e);
					const double omega_b = g_dot(g_after, k, bend_u);
					const double plane_r = dot3(segment_hit.refracted_dir, radial_hat);
					const double plane_t = dot3(segment_hit.refracted_dir, tangent_hat);
					const double plane_n = std::hypot(plane_r, plane_t);
					if (plane_n > 1e-12) {
						const ComputeScalar new_r = static_cast<ComputeScalar>(omega_b * plane_r / plane_n);
						const ComputeScalar new_t = static_cast<ComputeScalar>(omega_b * plane_t / plane_n);
						k(0) = -static_cast<ComputeScalar>(omega_b) * bend_u(0) + new_r * bend_e(0);
						k(1) = new_r * bend_e(1);
						k(3) = new_t / static_cast<ComputeScalar>(areal_after);
					}
				}
			}

			if (has_disk) {
				const double energy = std::max(std::abs(static_cast<double>(g(0, 0) * k_before(0) + g(0, 1) * k_before(1))), 1e-12);
				const double l_over_e = -static_cast<double>(g(3, 3) * k_before(3)) * plane_normal[2] / energy;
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
			const double areal_exit = std::sqrt(std::max(static_cast<double>(g_exit(3, 3)), 1e-24));
			Core::FourVector<ComputeScalar> exit_u, exit_e;
			make_frame(g_exit, exit_u, exit_e);
			const double omega = g_dot(g_exit, k, exit_u);
			const double radial_part = g_dot(g_exit, k, exit_e);
			const double tangent_part = static_cast<double>(k(3)) * areal_exit;
			const double norm = std::max(std::hypot(radial_part, tangent_part), 1e-12);
			Vec3 radial_hat{}, tangent_hat{};
			plane_dirs(static_cast<double>(x(3)), radial_hat, tangent_hat);
			Vec3 sky_direction{
				(radial_part * radial_hat[0] + tangent_part * tangent_hat[0]) / norm,
				(radial_part * radial_hat[1] + tangent_part * tangent_hat[1]) / norm,
				(radial_part * radial_hat[2] + tangent_part * tangent_hat[2]) / norm
			};
			bool exit_body_hit = false;
			if (bodies_traced) {
				const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(prev_cart, sky_direction, bodies, params, {}, 1e30, body_bvh, complex_scene);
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

	template <typename Scalar = double>
	[[nodiscard]] static GpuPixelOutput trace_spherical_spacetime_dispatch(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& ray_dir,
		const GpuDiskProfile& disk_profile,
		std::span<const GpuBodyData> bodies,
		const BodyRaytracer::BodyBvh* body_bvh = nullptr,
		const ComplexSceneGpuData* complex_scene = nullptr
	) noexcept {
		using ComputeScalar = std::conditional_t<std::is_same_v<Scalar, DoubleSingle>, double, Scalar>;
		const ComputeScalar mass = static_cast<ComputeScalar>(std::max(params.metric_mass, 1e-4));
		const double radius = std::max(params.observer_position[1], 1e-6);
		const ComputeScalar radius_s = static_cast<ComputeScalar>(radius);
		switch (params.metric_type) {
			case 10U: {
				Cosmology::LtbParameters ltb;
				ltb.hubble0 = static_cast<double>(params.cosmology.ltb_hubble0);
				ltb.void_radius = static_cast<double>(params.cosmology.ltb_void_radius);
				ltb.void_width = static_cast<double>(params.cosmology.ltb_void_width);
				ltb.omega_inner = static_cast<double>(params.cosmology.ltb_omega_inner);
				ltb.omega_outer = static_cast<double>(params.cosmology.ltb_omega_outer);
				ltb.sanitize();
				const Metrics::LemaitreTolmanBondiMetric<ComputeScalar> metric(ltb);
				const ComputeScalar present = metric.present_time();
				ComputeScalar comoving = radius_s;
				for (int iteration = 0; iteration < 8; ++iteration) {
					const auto state = metric.profile().derivatives(static_cast<double>(comoving), static_cast<double>(present));
					const ComputeScalar state_r = static_cast<ComputeScalar>(state.radius);
					const ComputeScalar state_rr = static_cast<ComputeScalar>(state.radius_r);
					if (!state.regular || std::abs(state_rr) < static_cast<ComputeScalar>(1e-9)) break;
					const ComputeScalar update = (state_r - radius_s) / state_rr;
					comoving = std::max(comoving - update, static_cast<ComputeScalar>(1e-6));
					if (std::abs(update) < static_cast<ComputeScalar>(1e-10) * std::max(comoving, static_cast<ComputeScalar>(1.0))) break;
				}
				return trace_spherical_photon<Metrics::LemaitreTolmanBondiMetric<ComputeScalar>, ComputeScalar>(
					metric, static_cast<double>(present), static_cast<double>(comoving), ray_dir, disk_profile, params, bodies, body_bvh, complex_scene
				);
			}
			case 13U: {
				const Metrics::VaidyaEvaporatingMetric<ComputeScalar> metric(mass, static_cast<ComputeScalar>(params.cosmology.evaporation_rate));
				return trace_spherical_photon<Metrics::VaidyaEvaporatingMetric<ComputeScalar>, ComputeScalar>(
					metric, 0.0, radius, ray_dir, disk_profile, params, bodies, body_bvh, complex_scene
				);
			}
			case 14U: {
				const Metrics::EddingtonFinkelsteinMetric<ComputeScalar> metric(mass);
				return trace_spherical_photon<Metrics::EddingtonFinkelsteinMetric<ComputeScalar>, ComputeScalar>(
					metric, 0.0, radius, ray_dir, disk_profile, params, bodies, body_bvh, complex_scene
				);
			}
			case 15U: {
				const Metrics::PainleveGullstrandMetric<ComputeScalar> metric(mass);
				return trace_spherical_photon<Metrics::PainleveGullstrandMetric<ComputeScalar>, ComputeScalar>(
					metric, 0.0, radius, ray_dir, disk_profile, params, bodies, body_bvh, complex_scene
				);
			}
			case 16U: {
				const ComputeScalar critical_acceleration = static_cast<ComputeScalar>(std::max(params.teves_critical_acceleration, 1.0e-12));
				const ModifiedGravity::TeVeSSpacetimeMetric<ComputeScalar> metric(
					mass, critical_acceleration, static_cast<ComputeScalar>(0.01), static_cast<ComputeScalar>(1.0), static_cast<ComputeScalar>(1.0)
				);
				const ComputeScalar lower_bound = metric.schwarzschild_radius() * static_cast<ComputeScalar>(1.0002);
				ComputeScalar coordinate = std::max(radius_s, lower_bound);
				for (int iteration = 0; iteration < 12; ++iteration) {
					const ComputeScalar phi = metric.scalar_field_phi(coordinate);
					const ComputeScalar shrink = std::exp(-phi);
					const ComputeScalar slope = shrink * (static_cast<ComputeScalar>(1.0) - coordinate * metric.d_phi_dr(coordinate));
					if (!(slope > static_cast<ComputeScalar>(1.0e-9))) break;
					const ComputeScalar update = (coordinate * shrink - radius_s) / slope;
					coordinate = std::max(coordinate - update, lower_bound);
					if (std::abs(update) < static_cast<ComputeScalar>(1e-12) * std::max(coordinate, static_cast<ComputeScalar>(1.0))) break;
				}
				return trace_spherical_photon<ModifiedGravity::TeVeSSpacetimeMetric<ComputeScalar>, ComputeScalar>(
					metric, 0.0, static_cast<double>(coordinate), ray_dir, disk_profile, params, bodies, body_bvh, complex_scene
				);
			}
			default:
				return GpuPixelOutput{};
		}
	}
};

}
