#pragma once

#include "relativistic/core/kerr_schild_null_integrator.hpp"
#include "relativistic/core/math/christoffel.hpp"
#include "relativistic/core/spherical_planar_null_integrator.hpp"
#include "relativistic/dark_matter/dark_matter_field.hpp"
#include "relativistic/metrics/kerr.hpp"
#include "relativistic/metrics/kerr_invariants.hpp"
#include "relativistic/metrics/kerr_newman.hpp"
#include "relativistic/metrics/null_cone_quantum.hpp"
#include "relativistic/metrics/reissner_nordstrom.hpp"
#include "relativistic/metrics/schwarzschild_de_sitter.hpp"
#include "relativistic/observer/observer_tetrad.hpp"
#include "relativistic/optics/carter_ray_classifier.hpp"
#include "relativistic/render/accretion_disk/accretion_disk_model.hpp"
#include "relativistic/render/bodies/body_raytracer.hpp"
#include "relativistic/render/color_tonemapping.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/tracers/multi_source_tracer.hpp"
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

class ExactGeodesicTracer {
private:
	template <typename ComputeScalar>
	[[nodiscard]] static Core::FourVector<ComputeScalar> kerr_newman_analytic_acc(
		const Core::FourVector<ComputeScalar>& xs,
		const Core::FourVector<ComputeScalar>& us,
		ComputeScalar mass,
		ComputeScalar a,
		ComputeScalar rq2
	) noexcept {
		using std::abs;
		using std::cos;
		using std::max;
		using std::sin;
		const ComputeScalar zero_s = static_cast<ComputeScalar>(0.0);
		const ComputeScalar one_s = static_cast<ComputeScalar>(1.0);
		const ComputeScalar two_s = static_cast<ComputeScalar>(2.0);
		const ComputeScalar half_s = static_cast<ComputeScalar>(0.5);

		const ComputeScalar r = xs(1);
		const ComputeScalar theta = xs(2);
		const ComputeScalar sin_t = sin(theta);
		const ComputeScalar cos_t = cos(theta);
		const ComputeScalar sin2_t = sin_t * sin_t;
		const ComputeScalar cos2_t = cos_t * cos_t;
		const ComputeScalar safe_r = max(r, static_cast<ComputeScalar>(1e-12));
		const ComputeScalar inv_r = one_s / safe_r;
		const ComputeScalar inv_r2 = inv_r * inv_r;
		const ComputeScalar r2 = safe_r * safe_r;
		const ComputeScalar a2 = a * a;
		const ComputeScalar au = a * inv_r;
		const ComputeScalar au2 = au * au;
		const ComputeScalar mu = mass * inv_r;
		const ComputeScalar rho2_r2 = max(one_s + au2 * cos2_t, static_cast<ComputeScalar>(1e-12));
		const ComputeScalar inv_rho2_r2 = one_s / rho2_r2;
		const ComputeScalar inv_rho4_r4 = inv_rho2_r2 * inv_rho2_r2;
		const ComputeScalar delta = safe_r * safe_r - two_s * mass * safe_r + a2 + rq2;
		const ComputeScalar delta_r2 = delta * inv_r2;
		const ComputeScalar eps_30 = static_cast<ComputeScalar>(std::is_same_v<ComputeScalar, float> ? 1e-15 : 1e-30);
		const ComputeScalar safe_delta_r2 = (abs(delta_r2) > eps_30) ? delta_r2 : ((delta_r2 >= zero_s) ? eps_30 : -eps_30);
		const ComputeScalar inv_delta_r2 = one_s / safe_delta_r2;
		const ComputeScalar inv_rho2_delta_r4 = inv_rho2_r2 * inv_delta_r2;
		const ComputeScalar two_mr_minus_q2_r2 = two_s * mu - rq2 * inv_r2;
		const ComputeScalar r2pa2_r2 = one_s + au2;

		const ComputeScalar d1_ratio = (two_s * mu * rho2_r2 - two_s * two_mr_minus_q2_r2) * inv_r * inv_rho4_r4;
		const ComputeScalar d1_g00 = d1_ratio;
		const ComputeScalar d1_g03 = -a * sin2_t * d1_ratio;
		const ComputeScalar d1_delta_r = two_s * (one_s - mu);
		const ComputeScalar d1_g11 = (two_s * delta_r2 - rho2_r2 * d1_delta_r) * inv_r * (inv_delta_r2 * inv_delta_r2);
		const ComputeScalar d1_g22 = two_s * safe_r;
		const ComputeScalar sigma_r4 = r2pa2_r2 * r2pa2_r2 - au2 * delta_r2 * sin2_t;
		const ComputeScalar d1_sigma_r3 = static_cast<ComputeScalar>(4.0) * r2pa2_r2 - au2 * d1_delta_r * sin2_t;
		const ComputeScalar d1_g33 = safe_r * sin2_t * (d1_sigma_r3 * rho2_r2 - two_s * sigma_r4) * inv_rho4_r4;

		const ComputeScalar sin_cos = sin_t * cos_t;
		const ComputeScalar d2_rho2_r2 = -two_s * au2 * sin_cos;
		const ComputeScalar d2_g00 = -two_mr_minus_q2_r2 * d2_rho2_r2 * inv_rho4_r4;
		const ComputeScalar d2_g03 = -a * two_mr_minus_q2_r2 * (two_s * sin_cos * rho2_r2 - sin2_t * d2_rho2_r2) * inv_rho4_r4;
		const ComputeScalar d2_g11 = d2_rho2_r2 * inv_delta_r2;
		const ComputeScalar d2_g22 = -two_s * a2 * sin_cos;
		const ComputeScalar d2_sigma_r4 = -two_s * au2 * delta_r2 * sin_cos;
		const ComputeScalar d2_term_r6 = two_s * sin_cos * sigma_r4 * rho2_r2 + sin2_t * d2_sigma_r4 * rho2_r2 - sigma_r4 * sin2_t * d2_rho2_r2;
		const ComputeScalar d2_g33 = r2 * d2_term_r6 * inv_rho4_r4;

		const ComputeScalar inv_g00 = -sigma_r4 * inv_rho2_delta_r4;
		const ComputeScalar inv_g03 = -(two_mr_minus_q2_r2 * a * inv_r2) * inv_rho2_delta_r4;
		const ComputeScalar inv_g11 = delta_r2 * inv_rho2_r2;
		const ComputeScalar inv_g22 = inv_r2 * inv_rho2_r2;
		const ComputeScalar safe_sin2_t = max(sin2_t, static_cast<ComputeScalar>(1e-12));
		const ComputeScalar inv_g33 = (delta_r2 - au2 * sin2_t) * inv_r2 * (inv_rho2_delta_r4 / safe_sin2_t);

		const ComputeScalar p0 = us(0);
		const ComputeScalar p1 = us(1);
		const ComputeScalar p2 = us(2);
		const ComputeScalar p3 = us(3);

		const ComputeScalar term0 = d1_g00 * p1 * p0 + d2_g00 * p2 * p0 + d1_g03 * p1 * p3 + d2_g03 * p2 * p3;
		const ComputeScalar term1 = -half_s * (d1_g00 * p0 * p0 + d1_g11 * p1 * p1 + d1_g22 * p2 * p2 + d1_g33 * p3 * p3 + two_s * d1_g03 * p0 * p3) + d1_g11 * p1 * p1 + d2_g11 * p2 * p1;
		const ComputeScalar term2 = -half_s * (d2_g00 * p0 * p0 + d2_g11 * p1 * p1 + d2_g22 * p2 * p2 + d2_g33 * p3 * p3 + two_s * d2_g03 * p0 * p3) + d1_g22 * p1 * p2 + d2_g22 * p2 * p2;
		const ComputeScalar term3 = d1_g03 * p1 * p0 + d2_g03 * p2 * p0 + d1_g33 * p1 * p3 + d2_g33 * p2 * p3;

		Core::FourVector<ComputeScalar> acc;
		acc(0) = -(inv_g00 * term0 + inv_g03 * term3);
		acc(1) = -inv_g11 * term1;
		acc(2) = -inv_g22 * term2;
		acc(3) = -(inv_g03 * term0 + inv_g33 * term3);
		return acc;
	}

public:
	template <typename MetricType, typename ComputeScalar = double>
		requires Metrics::SpacetimeMetric<MetricType, ComputeScalar>
	[[nodiscard]] static GpuPixelOutput trace_exact_photon(
		const MetricType& metric,
		ComputeScalar n1, ComputeScalar n2, ComputeScalar n3,
		ComputeScalar r_obs, ComputeScalar theta_obs, ComputeScalar phi_obs,
		ComputeScalar m, ComputeScalar rs, ComputeScalar rh, ComputeScalar isco,
		ComputeScalar escape_radius, uint32_t max_steps,
		bool has_accretion_disk,
		double turbulence_aa_factor,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies = {},
		std::span<const uint32_t> body_candidates = {},
		const BodyRaytracer::BodyBvh* body_bvh = nullptr,
		const ComplexSceneGpuData* complex_scene = nullptr
	) noexcept {
		const ComputeScalar zero_s = static_cast<ComputeScalar>(0.0);
		const auto tetrad = Observer::ObserverTetrad<ComputeScalar>::make_zamo(metric, Core::FourVector<ComputeScalar>(zero_s, r_obs, theta_obs, phi_obs));

		Core::FourVector<ComputeScalar> x(zero_s, r_obs, theta_obs, phi_obs);
		Core::FourVector<ComputeScalar> u = tetrad.construct_light_ray(-n1, -n2, -n3);

		const double m_d = static_cast<double>(m);
		const double disk_spin = (params.metric_type == 4U) ? 0.0 : std::clamp(params.metric_spin, -0.999 * m_d, 0.999 * m_d);
		const double disk_inner = static_cast<double>(isco) * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * m_d, disk_inner * 1.05);

		if constexpr (std::is_same_v<MetricType, Metrics::KerrMetric<ComputeScalar>>) {
			const bool can_early_out = bodies.empty()
				&& !DarkMatter::DarkMatterLensing::is_active(params.dark_matter)
				&& (params.jet.enabled < 0.5f)
				&& (!has_accretion_disk || disk_profile.enabled < 0.5f || static_cast<double>(r_obs) < disk_inner);
			if (can_early_out) {
				const auto invariants = Metrics::compute_kerr_invariants_bl(metric, x, u);
				const ComputeScalar xi = invariants.angular_momentum_z / std::max(std::abs(invariants.energy), static_cast<ComputeScalar>(1e-12));
				const ComputeScalar eta = invariants.carter_constant / std::max(invariants.energy * invariants.energy, static_cast<ComputeScalar>(1e-24));
				const auto phase_result = Optics::CarterPhaseClassifier<ComputeScalar>::classify(
					m, metric.spin(), r_obs, rh, static_cast<ComputeScalar>(disk_outer), xi, eta, u(1) < zero_s
				);
				if (phase_result.phase == Optics::GeodesicPhaseClass::CertainAbsorption) {
					return GpuPixelOutput{
						.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 1.0f,
						.redshift = 0.0f, .affine_parameter = 0.0f,
						.status_flags = PixelFlags::HORIZON_ABSORBED, .iterations_used = 0
					};
				}
			}
		}

		const bool use_analytic_christoffel = (params.cpu_analytic_christoffel != 0U);
		auto compute_acc = [&](const Core::FourVector<ComputeScalar>& xs, const Core::FourVector<ComputeScalar>& us) noexcept -> Core::FourVector<ComputeScalar> {
			if (use_analytic_christoffel) {
				if constexpr (std::is_same_v<MetricType, Metrics::KerrNewmanMetric<ComputeScalar>> || std::is_same_v<MetricType, Metrics::KerrMetric<ComputeScalar>>) {
					const ComputeScalar a_s = static_cast<ComputeScalar>(disk_spin);
					const ComputeScalar q2_s = std::is_same_v<MetricType, Metrics::KerrNewmanMetric<ComputeScalar>>
						? static_cast<ComputeScalar>(params.metric_charge * params.metric_charge)
						: static_cast<ComputeScalar>(0.0);
					return kerr_newman_analytic_acc<ComputeScalar>(xs, us, m, a_s, q2_s);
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
					sum -= static_cast<ComputeScalar>(gamma(mu, alpha, alpha)) * u_a * u_a;
					for (size_t beta = alpha + 1; beta < 4; ++beta) {
						const ComputeScalar u_b = us(beta);
						if (u_b != static_cast<ComputeScalar>(0.0)) {
							sum -= static_cast<ComputeScalar>(2.0) * static_cast<ComputeScalar>(gamma(mu, alpha, beta)) * u_a * u_b;
						}
					}
				}
				acc(mu) = sum;
			}
			return acc;
		};

		double accum_r = 0.0, accum_g = 0.0, accum_b = 0.0;
		double throughput = 1.0;
		double redshift_rec = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;

		for (uint32_t step = 0; step < max_steps && throughput > 0.01; ++step) {
			iters = step + 1;

			if (x(1) <= rh) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (x(1) >= escape_radius) {
				status = PixelFlags::CELESTIAL_HIT;
				break;
			}

			if ((params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U && !DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				const ComputeScalar effective_skip_r = static_cast<ComputeScalar>(has_accretion_disk
					? std::max(params.space_skip_radius_scale * m_d, disk_outer * 1.05)
					: std::max(params.space_skip_radius_scale * m_d, static_cast<double>(rh) * 2.0));
				if (x(1) > effective_skip_r) {
					const auto skip_origin = RaytraceCommon::spherical_to_cartesian(static_cast<double>(x(1)), static_cast<double>(x(2)), static_cast<double>(x(3)));
					if (RaytraceCommon::attempt_analytic_space_skip(x(1), x(2), x(3), u(1), u(2), u(3), effective_skip_r, escape_radius, m)) {
						if (!bodies.empty()) {
							const auto skip_hit = BodyRaytracer::evaluate_3d_body_segment(
								skip_origin,
								RaytraceCommon::spherical_to_cartesian(static_cast<double>(x(1)), static_cast<double>(x(2)), static_cast<double>(x(3))),
								bodies, params, body_candidates, body_bvh, complex_scene
							);
							if (skip_hit.atmosphere_limb[3] < 0.9999f) {
								accum_r += throughput * static_cast<double>(skip_hit.atmosphere_limb[0]);
								accum_g += throughput * static_cast<double>(skip_hit.atmosphere_limb[1]);
								accum_b += throughput * static_cast<double>(skip_hit.atmosphere_limb[2]);
								throughput *= static_cast<double>(skip_hit.atmosphere_limb[3]);
							}
							if (skip_hit.hit) {
								accum_r += throughput * static_cast<double>(skip_hit.color.r);
								accum_g += throughput * static_cast<double>(skip_hit.color.g);
								accum_b += throughput * static_cast<double>(skip_hit.color.b);
								status |= PixelFlags::BODY_SURFACE_HIT;
								throughput = 0.0;
								break;
							}
						}
						continue;
					}
				}
			}

			const double cur_r = static_cast<double>(x(1));
			const double rh_scale = std::max(static_cast<double>(rh), 0.02 * m_d);
			const double r_scale = std::max(cur_r - static_cast<double>(rh), 0.02 * m_d);
			const double pole_guard = std::clamp(std::abs(std::sin(static_cast<double>(x(2)))) * 12.0 * params.pole_guard_precision_scale, 0.02, 1.0);
			const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((cur_r - 20.0 * rh_scale) / (80.0 * rh_scale), 0.0, 1.0);
			double dt_magnitude = std::clamp(params.step_size_factor * std::sqrt(cur_r * r_scale) * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale) * pole_guard;
			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, RaytraceCommon::spherical_to_cartesian(static_cast<double>(x(1)), static_cast<double>(x(2)), static_cast<double>(x(3)))));
			}
			const ComputeScalar dt = static_cast<ComputeScalar>(-dt_magnitude);
			const ComputeScalar half_dt = static_cast<ComputeScalar>(0.5) * dt;
			const ComputeScalar two_s = static_cast<ComputeScalar>(2.0);

			const double prev_r = static_cast<double>(x(1));
			const double prev_theta = static_cast<double>(x(2));
			const double prev_phi = static_cast<double>(x(3));

			const auto k1_x = u;
			const auto k1_u = compute_acc(x, u);

			Core::FourVector<ComputeScalar> x2 = x, u2 = u;
			for (size_t i = 0; i < 4; ++i) {
				x2(i) += half_dt * k1_x(i);
				u2(i) += half_dt * k1_u(i);
			}
			const auto k2_x = u2;
			const auto k2_u = compute_acc(x2, u2);

			Core::FourVector<ComputeScalar> x3 = x, u3 = u;
			for (size_t i = 0; i < 4; ++i) {
				x3(i) += half_dt * k2_x(i);
				u3(i) += half_dt * k2_u(i);
			}
			const auto k3_x = u3;
			const auto k3_u = compute_acc(x3, u3);

			Core::FourVector<ComputeScalar> x4 = x, u4 = u;
			for (size_t i = 0; i < 4; ++i) {
				x4(i) += dt * k3_x(i);
				u4(i) += dt * k3_u(i);
			}
			const auto k4_x = u4;
			const auto k4_u = compute_acc(x4, u4);

			const ComputeScalar sixth_dt = dt / static_cast<ComputeScalar>(6.0);
			for (size_t i = 0; i < 4; ++i) {
				x(i) += sixth_dt * (k1_x(i) + two_s * k2_x(i) + two_s * k3_x(i) + k4_x(i));
				u(i) += sixth_dt * (k1_u(i) + two_s * k2_u(i) + two_s * k3_u(i) + k4_u(i));
			}

			if (!std::isfinite(x(1)) || !std::isfinite(x(2)) || !std::isfinite(x(3)) || !std::isfinite(u(1)) || !std::isfinite(u(2)) || !std::isfinite(u(3))) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				const auto dm_from = RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi);
				RaytraceCommon::apply_dark_matter_spherical_kick(params, dm_from, x(1), x(2), x(3), u(1), u(2), u(3), dt);
				RaytraceCommon::accumulate_dark_matter_emission(params, dm_from, RaytraceCommon::spherical_to_cartesian(static_cast<double>(x(1)), static_cast<double>(x(2)), static_cast<double>(x(3))), accum_r, accum_g, accum_b, throughput);
			}

			const ComputeScalar pi_s = static_cast<ComputeScalar>(std::numbers::pi_v<double>);
			if (x(2) < zero_s) {
				x(2) = -x(2);
				x(3) += pi_s;
				u(2) = -u(2);
			} else if (x(2) > pi_s) {
				x(2) = two_s * pi_s - x(2);
				x(3) += pi_s;
				u(2) = -u(2);
			}

			if (!bodies.empty()) {
				const double seg_x0 = prev_r * std::sin(prev_theta) * std::cos(prev_phi);
				const double seg_y0 = prev_r * std::sin(prev_theta) * std::sin(prev_phi);
				const double seg_z0 = prev_r * std::cos(prev_theta);
				const double x1_d = static_cast<double>(x(1));
				const double x2_d = static_cast<double>(x(2));
				const double x3_d = static_cast<double>(x(3));
				const double seg_x1 = x1_d * std::sin(x2_d) * std::cos(x3_d);
				const double seg_y1 = x1_d * std::sin(x2_d) * std::sin(x3_d);
				const double seg_z1 = x1_d * std::cos(x2_d);
				const double seg_dx = seg_x1 - seg_x0;
				const double seg_dy = seg_y1 - seg_y0;
				const double seg_dz = seg_z1 - seg_z0;
				const double seg_len = std::sqrt(seg_dx * seg_dx + seg_dy * seg_dy + seg_dz * seg_dz);
				if (seg_len > 1e-12) {
					const std::array<double, 3> seg_orig{seg_x0, seg_y0, seg_z0};
					const std::array<double, 3> seg_dir{seg_dx / seg_len, seg_dy / seg_len, seg_dz / seg_len};
					const auto seg_hit = BodyRaytracer::evaluate_3d_bodies(seg_orig, seg_dir, bodies, params, body_candidates, 1e30, body_bvh, complex_scene);
					if (seg_hit.atmosphere_limb[3] < 0.9999f) {
						accum_r += throughput * static_cast<double>(seg_hit.atmosphere_limb[0]);
						accum_g += throughput * static_cast<double>(seg_hit.atmosphere_limb[1]);
						accum_b += throughput * static_cast<double>(seg_hit.atmosphere_limb[2]);
						throughput *= static_cast<double>(seg_hit.atmosphere_limb[3]);
					}
					if (seg_hit.hit && seg_hit.t_hit <= seg_len + 1e-6) {
						accum_r += throughput * static_cast<double>(seg_hit.color.r);
						accum_g += throughput * static_cast<double>(seg_hit.color.g);
						accum_b += throughput * static_cast<double>(seg_hit.color.b);
						status |= PixelFlags::BODY_SURFACE_HIT;
						throughput = 0.0;
						break;
					}
					if (seg_hit.dir_refracted) {
						const auto g_bend = metric.metric_tensor(x);
						const double local_r = std::sqrt(std::max(static_cast<double>(g_bend(1, 1)), 0.0)) * static_cast<double>(u(1));
						const double local_th = std::sqrt(std::max(static_cast<double>(g_bend(2, 2)), 0.0)) * static_cast<double>(u(2));
						const double local_ph = std::sqrt(std::max(static_cast<double>(g_bend(3, 3)), 0.0)) * static_cast<double>(u(3));
						const double local_speed = std::sqrt(local_r * local_r + local_th * local_th + local_ph * local_ph);
						if (local_speed > 1e-12) {
							const double sin_tb = std::sin(static_cast<double>(x(2)));
							const double cos_tb = std::cos(static_cast<double>(x(2)));
							const double sin_pb = std::sin(static_cast<double>(x(3)));
							const double cos_pb = std::cos(static_cast<double>(x(3)));
							const auto& rd = seg_hit.refracted_dir;
							const double nr_new = -(rd[0] * sin_tb * cos_pb + rd[1] * sin_tb * sin_pb + rd[2] * cos_tb) * local_speed;
							const double nth_new = -(rd[0] * cos_tb * cos_pb + rd[1] * cos_tb * sin_pb - rd[2] * sin_tb) * local_speed;
							const double nph_new = -(-rd[0] * sin_pb + rd[1] * cos_pb) * local_speed;
							u(1) = static_cast<ComputeScalar>(nr_new / std::sqrt(std::max(static_cast<double>(g_bend(1, 1)), 1e-12)));
							u(2) = static_cast<ComputeScalar>(nth_new / std::sqrt(std::max(static_cast<double>(g_bend(2, 2)), 1e-12)));
							u(3) = static_cast<ComputeScalar>(nph_new / std::sqrt(std::max(static_cast<double>(g_bend(3, 3)), 1e-12)));
						}
					}
				}
			}

			const double x1_cur = static_cast<double>(x(1));
			const double x2_cur = static_cast<double>(x(2));
			const double x3_cur = static_cast<double>(x(3));
			const double mid_plane = std::numbers::pi_v<double> * 0.5;
			if (has_accretion_disk && disk_profile.enabled > 0.5f && RaytraceCommon::uses_fishbone_moncrief_disk(params)) {
				const double torus_sin = std::sin(x2_cur);
				RaytraceCommon::accumulate_fishbone_moncrief_segment(
					params, disk_profile, m_d, disk_spin, disk_inner, disk_outer,
					RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi), RaytraceCommon::spherical_to_cartesian(x1_cur, x2_cur, x3_cur),
					static_cast<double>(u(3)) * (x1_cur * x1_cur * torus_sin * torus_sin),
					accum_r, accum_g, accum_b, throughput, redshift_rec, status
				);
			}
			RaytraceCommon::accumulate_jet_segment(params, RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi), RaytraceCommon::spherical_to_cartesian(x1_cur, x2_cur, x3_cur), accum_r, accum_g, accum_b, throughput, status);
			if (has_accretion_disk && disk_profile.enabled > 0.5f && !RaytraceCommon::uses_fishbone_moncrief_disk(params) && (prev_theta - mid_plane) * (x2_cur - mid_plane) <= 0.0) {
				const double d_th_span = std::abs(x2_cur - prev_theta);
				const double s_cross = (d_th_span > 1e-12) ? std::clamp(std::abs(prev_theta - mid_plane) / d_th_span, 0.0, 1.0) : 0.5;
				const double r_cross = prev_r + s_cross * (x1_cur - prev_r);
				const double phi_cross = prev_phi + s_cross * (x3_cur - prev_phi);

				if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > static_cast<double>(rh) * 1.02) {
					const auto g_cross = metric.metric_tensor(x);
					const double p_t_cross = static_cast<double>(g_cross(0, 0) * u(0) + g_cross(0, 3) * u(3));
					const double p_phi_cross = static_cast<double>(g_cross(0, 3) * u(0) + g_cross(3, 3) * u(3));
					const double l_over_e = -p_phi_cross / std::min(p_t_cross, -1e-12);
					RaytraceCommon::accumulate_thin_disk_crossing(
						params, disk_profile, m_d, disk_spin, disk_inner, disk_outer,
						r_cross, phi_cross, l_over_e, turbulence_aa_factor,
						accum_r, accum_g, accum_b, throughput, redshift_rec, status
					);
				}
			}
		}

		if (rh > zero_s && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && x(1) < static_cast<ComputeScalar>(3.0) * rs) {
			throughput = 0.0;
		}

		if ((status & PixelFlags::CELESTIAL_HIT) != 0U || throughput > 0.01) {
			const auto g_exit = metric.metric_tensor(x);
			const auto exit_direction = RaytraceCommon::local_frame_to_travel_direction(
				static_cast<double>(x(2)), static_cast<double>(x(3)),
				std::sqrt(std::max(static_cast<double>(g_exit(1, 1)), 0.0)) * static_cast<double>(u(1)),
				std::sqrt(std::max(static_cast<double>(g_exit(2, 2)), 0.0)) * static_cast<double>(u(2)),
				std::sqrt(std::max(static_cast<double>(g_exit(3, 3)), 0.0)) * static_cast<double>(u(3))
			);
			bool exit_body_hit = false;
			std::array<double, 3> sky_exit_dir = exit_direction;
			if (!bodies.empty()) {
				const auto exit_origin = RaytraceCommon::spherical_to_cartesian(static_cast<double>(x(1)), static_cast<double>(x(2)), static_cast<double>(x(3)));
				const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(exit_origin, exit_direction, bodies, params, body_candidates, 1e30, body_bvh, complex_scene);
				if (exit_hit.atmosphere_limb[3] < 0.9999f) {
					accum_r += throughput * static_cast<double>(exit_hit.atmosphere_limb[0]);
					accum_g += throughput * static_cast<double>(exit_hit.atmosphere_limb[1]);
					accum_b += throughput * static_cast<double>(exit_hit.atmosphere_limb[2]);
					throughput *= static_cast<double>(exit_hit.atmosphere_limb[3]);
				}
				if (exit_hit.dir_refracted) {
					sky_exit_dir = exit_hit.refracted_dir;
				}
				if (exit_hit.hit) {
					accum_r += throughput * static_cast<double>(exit_hit.color.r);
					accum_g += throughput * static_cast<double>(exit_hit.color.g);
					accum_b += throughput * static_cast<double>(exit_hit.color.b);
					status |= PixelFlags::BODY_SURFACE_HIT;
					exit_body_hit = true;
				}
			}
			const std::array<float, 3> sky_rgb = exit_body_hit
				? std::array<float, 3>{0.0f, 0.0f, 0.0f}
				: RaytraceCommon::compute_sky_radiance(sky_exit_dir[0], sky_exit_dir[1], sky_exit_dir[2], params);
			accum_r += throughput * static_cast<double>(sky_rgb[0]);
			accum_g += throughput * static_cast<double>(sky_rgb[1]);
			accum_b += throughput * static_cast<double>(sky_rgb[2]);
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

	template <typename ComputeScalar = double>
	[[nodiscard]] static GpuPixelOutput trace_kerr_schild_photon(
		ComputeScalar m, ComputeScalar a_spin,
		ComputeScalar n_r, ComputeScalar n_th, ComputeScalar n_ph,
		ComputeScalar r_obs, ComputeScalar theta_obs, ComputeScalar phi_obs,
		ComputeScalar rs, ComputeScalar rh, ComputeScalar isco,
		ComputeScalar escape_radius, uint32_t max_steps,
		bool has_accretion_disk,
		double turbulence_aa_factor,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies = {},
		std::span<const uint32_t> body_candidates = {},
		const BodyRaytracer::BodyBvh* body_bvh = nullptr,
		const ComplexSceneGpuData* complex_scene = nullptr
	) noexcept {
		const ComputeScalar sin_to = std::sin(theta_obs);
		const ComputeScalar cos_to = std::cos(theta_obs);
		const ComputeScalar sin_po = std::sin(phi_obs);
		const ComputeScalar cos_po = std::cos(phi_obs);
		const std::array<ComputeScalar, 3> outward{
			n_r * sin_to * cos_po + n_th * cos_to * cos_po - n_ph * sin_po,
			n_r * sin_to * sin_po + n_th * cos_to * sin_po + n_ph * cos_po,
			n_r * cos_to - n_th * sin_to
		};

		Core::KerrSchildNullState<ComputeScalar> state;
		state.position = Core::kerr_schild_position_from_boyer_lindquist(r_obs, theta_obs, phi_obs, a_spin);
		state.momentum = Core::kerr_schild_initial_momentum(state.position, m, a_spin, outward);
		const double angular_momentum_z = static_cast<double>(state.position[0] * state.momentum[1] - state.position[1] * state.momentum[0]);

		const double m_d = static_cast<double>(m);
		const double disk_spin = std::clamp(static_cast<double>(a_spin), -0.999 * m_d, 0.999 * m_d);
		const double disk_inner = static_cast<double>(isco) * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * m_d, disk_inner * 1.05);

		auto point = Core::boyer_lindquist_from_kerr_schild(state.position, a_spin, phi_obs);

		double accum_r = 0.0, accum_g = 0.0, accum_b = 0.0;
		double throughput = 1.0;
		double redshift_rec = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;

		for (uint32_t step = 0; step < max_steps && throughput > 0.01; ++step) {
			iters = step + 1;

			const double rh_d = static_cast<double>(rh);
			const double pr_d = static_cast<double>(point.r);
			if (point.r <= rh * static_cast<ComputeScalar>(1.0001)) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (point.r >= escape_radius) {
				status = PixelFlags::CELESTIAL_HIT;
				break;
			}

			const double r_scale = std::max(pr_d - rh_d, 0.02 * m_d);
			const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((pr_d - 20.0 * rh_d) / (80.0 * rh_d), 0.0, 1.0);
			double dt_magnitude = std::clamp(params.step_size_factor * std::sqrt(pr_d * r_scale) * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, RaytraceCommon::spherical_to_cartesian(pr_d, static_cast<double>(point.theta), static_cast<double>(point.phi))));
			}
			const ComputeScalar dt = static_cast<ComputeScalar>(-dt_magnitude);

			const auto previous = point;
			Core::step_kerr_schild_null_rk4(state, dt, m, a_spin);

			if (!std::isfinite(state.position[0]) || !std::isfinite(state.position[1]) || !std::isfinite(state.position[2])
				|| !std::isfinite(state.momentum[0]) || !std::isfinite(state.momentum[1]) || !std::isfinite(state.momentum[2])) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				const auto dm_from = RaytraceCommon::spherical_to_cartesian(static_cast<double>(previous.r), static_cast<double>(previous.theta), static_cast<double>(previous.phi));
				const std::array<double, 3> dm_to{static_cast<double>(state.position[0]), static_cast<double>(state.position[1]), static_cast<double>(state.position[2])};
				const std::array<double, 3> dm_middle{0.5 * (dm_from[0] + dm_to[0]), 0.5 * (dm_from[1] + dm_to[1]), 0.5 * (dm_from[2] + dm_to[2])};
				const auto dm_kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, dm_middle, {static_cast<double>(state.momentum[0]), static_cast<double>(state.momentum[1]), static_cast<double>(state.momentum[2])}, static_cast<double>(dt));
				state.momentum[0] = static_cast<ComputeScalar>(dm_kicked[0]);
				state.momentum[1] = static_cast<ComputeScalar>(dm_kicked[1]);
				state.momentum[2] = static_cast<ComputeScalar>(dm_kicked[2]);
				RaytraceCommon::accumulate_dark_matter_emission(params, dm_from, dm_to, accum_r, accum_g, accum_b, throughput);
			}

			point = Core::boyer_lindquist_from_kerr_schild(state.position, a_spin, previous.phi);

			if (!bodies.empty()) {
				const auto seg_from = RaytraceCommon::spherical_to_cartesian(static_cast<double>(previous.r), static_cast<double>(previous.theta), static_cast<double>(previous.phi));
				const auto seg_to = RaytraceCommon::spherical_to_cartesian(static_cast<double>(point.r), static_cast<double>(point.theta), static_cast<double>(point.phi));
				const double seg_dx = seg_to[0] - seg_from[0];
				const double seg_dy = seg_to[1] - seg_from[1];
				const double seg_dz = seg_to[2] - seg_from[2];
				const double seg_len = std::sqrt(seg_dx * seg_dx + seg_dy * seg_dy + seg_dz * seg_dz);
				if (seg_len > 1e-12) {
					const std::array<double, 3> seg_dir{seg_dx / seg_len, seg_dy / seg_len, seg_dz / seg_len};
					const auto segment_hit = BodyRaytracer::evaluate_3d_bodies(seg_from, seg_dir, bodies, params, body_candidates, seg_len + 1e-6, body_bvh, complex_scene);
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
						state.momentum = RaytraceCommon::rotate_between_unit_dirs(state.momentum, seg_dir, segment_hit.refracted_dir);
					}
				}
			}

			const double prev_r_d = static_cast<double>(previous.r);
			const double prev_th_d = static_cast<double>(previous.theta);
			const double prev_ph_d = static_cast<double>(previous.phi);
			const double cur_r_d = static_cast<double>(point.r);
			const double cur_th_d = static_cast<double>(point.theta);
			const double cur_ph_d = static_cast<double>(point.phi);
			const double mid_plane = std::numbers::pi_v<double> * 0.5;
			if (has_accretion_disk && disk_profile.enabled > 0.5f && RaytraceCommon::uses_fishbone_moncrief_disk(params)) {
				RaytraceCommon::accumulate_fishbone_moncrief_segment(
					params, disk_profile, m_d, disk_spin, disk_inner, disk_outer,
					RaytraceCommon::spherical_to_cartesian(prev_r_d, prev_th_d, prev_ph_d), RaytraceCommon::spherical_to_cartesian(cur_r_d, cur_th_d, cur_ph_d),
					angular_momentum_z,
					accum_r, accum_g, accum_b, throughput, redshift_rec, status
				);
			}
			RaytraceCommon::accumulate_jet_segment(params, RaytraceCommon::spherical_to_cartesian(prev_r_d, prev_th_d, prev_ph_d), RaytraceCommon::spherical_to_cartesian(cur_r_d, cur_th_d, cur_ph_d), accum_r, accum_g, accum_b, throughput, status);
			if (has_accretion_disk && disk_profile.enabled > 0.5f && !RaytraceCommon::uses_fishbone_moncrief_disk(params) && (prev_th_d - mid_plane) * (cur_th_d - mid_plane) <= 0.0) {
				const double span = std::abs(cur_th_d - prev_th_d);
				const double s_cross = (span > 1e-12) ? std::clamp(std::abs(prev_th_d - mid_plane) / span, 0.0, 1.0) : 0.5;
				const double r_cross = prev_r_d + s_cross * (cur_r_d - prev_r_d);
				const double phi_cross = prev_ph_d + s_cross * (cur_ph_d - prev_ph_d);

				if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > static_cast<double>(rh) * 1.02) {
					RaytraceCommon::accumulate_thin_disk_crossing(
						params, disk_profile, m_d, disk_spin, disk_inner, disk_outer,
						r_cross, phi_cross, angular_momentum_z, turbulence_aa_factor,
						accum_r, accum_g, accum_b, throughput, redshift_rec, status
					);
				}
			}
		}

		if ((status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && point.r < static_cast<ComputeScalar>(3.0) * rs) {
			throughput = 0.0;
		}

		if ((status & PixelFlags::CELESTIAL_HIT) != 0U || throughput > 0.01) {
			const auto velocity = Core::kerr_schild_null_derivatives(state, m, a_spin).position;
			const double vx = static_cast<double>(velocity[0]);
			const double vy = static_cast<double>(velocity[1]);
			const double vz = static_cast<double>(velocity[2]);
			const double speed = std::sqrt(vx * vx + vy * vy + vz * vz);
			const double inverse_speed = (speed > 1e-12) ? (1.0 / speed) : 1.0;
			const std::array<double, 3> exit_direction{-vx * inverse_speed, -vy * inverse_speed, -vz * inverse_speed};

			bool exit_body_hit = false;
			std::array<double, 3> sky_exit_dir = exit_direction;
			if (!bodies.empty()) {
				const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(RaytraceCommon::spherical_to_cartesian(static_cast<double>(point.r), static_cast<double>(point.theta), static_cast<double>(point.phi)), exit_direction, bodies, params, body_candidates, 1e30, body_bvh, complex_scene);
				if (exit_hit.atmosphere_limb[3] < 0.9999f) {
					accum_r += throughput * static_cast<double>(exit_hit.atmosphere_limb[0]);
					accum_g += throughput * static_cast<double>(exit_hit.atmosphere_limb[1]);
					accum_b += throughput * static_cast<double>(exit_hit.atmosphere_limb[2]);
					throughput *= static_cast<double>(exit_hit.atmosphere_limb[3]);
				}
				if (exit_hit.dir_refracted) {
					sky_exit_dir = exit_hit.refracted_dir;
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
				const auto sky_rgb = RaytraceCommon::compute_sky_radiance(sky_exit_dir[0], sky_exit_dir[1], sky_exit_dir[2], params);
				accum_r += throughput * static_cast<double>(sky_rgb[0]);
				accum_g += throughput * static_cast<double>(sky_rgb[1]);
				accum_b += throughput * static_cast<double>(sky_rgb[2]);
				status |= PixelFlags::CELESTIAL_HIT;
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

	template <typename MetricType, typename ComputeScalar = double>
		requires Metrics::SpacetimeMetric<MetricType, ComputeScalar>
	[[nodiscard]] static GpuPixelOutput trace_planar_photon(
		const MetricType& metric,
		ComputeScalar n_r, ComputeScalar n_th, ComputeScalar n_ph,
		ComputeScalar r_obs, ComputeScalar theta_obs, ComputeScalar phi_obs,
		ComputeScalar m, ComputeScalar rs, ComputeScalar rh, ComputeScalar isco,
		ComputeScalar escape_radius, uint32_t max_steps,
		bool has_accretion_disk,
		double turbulence_aa_factor,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies = {},
		std::span<const uint32_t> body_candidates = {},
		const BodyRaytracer::BodyBvh* body_bvh = nullptr,
		const ComplexSceneGpuData* complex_scene = nullptr
	) noexcept {
		const ComputeScalar zero_s = static_cast<ComputeScalar>(0.0);
		const ComputeScalar one_s = static_cast<ComputeScalar>(1.0);
		const ComputeScalar half_pi = static_cast<ComputeScalar>(std::numbers::pi_v<double> * 0.5);
		const double theta_obs_d = static_cast<double>(theta_obs);
		const double phi_obs_d = static_cast<double>(phi_obs);
		const double sin_to = std::sin(theta_obs_d);
		const double cos_to = std::cos(theta_obs_d);
		const double sin_po = std::sin(phi_obs_d);
		const double cos_po = std::cos(phi_obs_d);
		const std::array<double, 3> e_r{sin_to * cos_po, sin_to * sin_po, cos_to};
		const std::array<double, 3> e_th{cos_to * cos_po, cos_to * sin_po, -sin_to};
		const std::array<double, 3> e_ph{-sin_po, cos_po, 0.0};

		const double n_th_d = static_cast<double>(n_th);
		const double n_ph_d = static_cast<double>(n_ph);
		const ComputeScalar tangential = std::hypot(n_th, n_ph);
		const double tangential_d = static_cast<double>(tangential);
		std::array<double, 3> e_t = e_th;
		if (tangential_d > 1e-12) {
			for (size_t i = 0; i < 3; ++i) {
				e_t[i] = (n_th_d * e_th[i] + n_ph_d * e_ph[i]) / tangential_d;
			}
		}
		const std::array<double, 3> orbit_normal{
			e_r[1] * e_t[2] - e_r[2] * e_t[1],
			e_r[2] * e_t[0] - e_r[0] * e_t[2],
			e_r[0] * e_t[1] - e_r[1] * e_t[0]
		};

		const auto observer_metric = metric.metric_tensor(Core::FourVector<ComputeScalar>(zero_s, r_obs, half_pi, zero_s));
		const ComputeScalar eps_m = static_cast<ComputeScalar>(1e-12);
		const ComputeScalar lapse_obs = std::max(-observer_metric(0, 0), eps_m);
		const ComputeScalar g_rr_obs = std::max(observer_metric(1, 1), eps_m);
		const ComputeScalar g_pp_obs = std::max(observer_metric(3, 3), eps_m);

		Core::PlanarNullState<ComputeScalar> state{
			r_obs, zero_s,
			one_s / std::sqrt(lapse_obs),
			-n_r / std::sqrt(g_rr_obs),
			-tangential / std::sqrt(g_pp_obs)
		};
		const ComputeScalar inverse_energy = one_s / (lapse_obs * state.ut);
		state.ut *= inverse_energy;
		state.ur *= inverse_energy;
		state.upsi *= inverse_energy;
		const double angular_momentum = static_cast<double>(g_pp_obs * state.upsi);
		const double angular_momentum_z = angular_momentum * orbit_normal[2];

		const auto position_at = [&](double radius, double psi) noexcept -> std::array<double, 3> {
			const double along_radial = radius * std::cos(psi);
			const double along_tangent = radius * std::sin(psi);
			return {
				along_radial * e_r[0] + along_tangent * e_t[0],
				along_radial * e_r[1] + along_tangent * e_t[1],
				along_radial * e_r[2] + along_tangent * e_t[2]
			};
		};

		const double m_d = static_cast<double>(m);
		const double rs_d = static_cast<double>(rs);
		const double rh_d = static_cast<double>(rh);
		const double disk_inner = static_cast<double>(isco) * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * m_d, disk_inner * 1.05);

		double accum_r = 0.0, accum_g = 0.0, accum_b = 0.0;
		double throughput = 1.0;
		double redshift_rec = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;

		for (uint32_t step = 0; step < max_steps && throughput > 0.01; ++step) {
			iters = step + 1;

			const auto g = metric.metric_tensor(Core::FourVector<ComputeScalar>(zero_s, state.r, half_pi, zero_s));
			const ComputeScalar lapse = -g(0, 0);

			if (rh > zero_s && state.r <= rh * static_cast<ComputeScalar>(1.0001)) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (rh <= zero_s && state.r <= static_cast<ComputeScalar>(1e-4) * m) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (lapse <= static_cast<ComputeScalar>(1e-9)) {
				if (state.r < r_obs) {
					status = PixelFlags::HORIZON_ABSORBED;
					throughput = 0.0;
				} else {
					status = PixelFlags::CELESTIAL_HIT;
				}
				break;
			}
			if (state.r >= escape_radius) {
				status = PixelFlags::CELESTIAL_HIT;
				break;
			}

			const double sr_d = static_cast<double>(state.r);
			const double spsi_d = static_cast<double>(state.psi);
			const double rh_scale = std::max(rh_d, 0.02 * m_d);
			const double r_scale = std::max(sr_d - rh_d, 0.02 * m_d);
			const double far_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((sr_d - 20.0 * rh_scale) / (80.0 * rh_scale), 0.0, 1.0);
			double dt_magnitude = std::clamp(params.step_size_factor * std::sqrt(sr_d * r_scale) * far_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, position_at(sr_d, spsi_d)));
			}
			const ComputeScalar dt = static_cast<ComputeScalar>(-dt_magnitude);

			const auto previous = state;
			Core::step_planar_null_rk4(metric, state, dt);

			if (!std::isfinite(state.r) || !std::isfinite(state.psi) || !std::isfinite(state.ur) || !std::isfinite(state.upsi) || state.r <= zero_s) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			const double prev_r_d = static_cast<double>(previous.r);
			const double prev_psi_d = static_cast<double>(previous.psi);
			const double cur_r_d = static_cast<double>(state.r);
			const double cur_psi_d = static_cast<double>(state.psi);
			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				const auto dm_from = position_at(prev_r_d, prev_psi_d);
				const auto dm_to = position_at(cur_r_d, cur_psi_d);
				const std::array<double, 3> dm_middle{0.5 * (dm_from[0] + dm_to[0]), 0.5 * (dm_from[1] + dm_to[1]), 0.5 * (dm_from[2] + dm_to[2])};
				const double dm_cos = std::cos(cur_psi_d);
				const double dm_sin = std::sin(cur_psi_d);
				std::array<double, 3> dm_radial{}, dm_tangent{}, dm_velocity{};
				for (size_t i = 0; i < 3; ++i) {
					dm_radial[i] = dm_cos * e_r[i] + dm_sin * e_t[i];
					dm_tangent[i] = -dm_sin * e_r[i] + dm_cos * e_t[i];
					dm_velocity[i] = static_cast<double>(state.ur) * dm_radial[i] + cur_r_d * static_cast<double>(state.upsi) * dm_tangent[i];
				}
				const auto dm_kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, dm_middle, dm_velocity, static_cast<double>(dt));
				std::array<double, 3> dm_delta{dm_kicked[0] - dm_velocity[0], dm_kicked[1] - dm_velocity[1], dm_kicked[2] - dm_velocity[2]};
				const double dm_normal_component = dm_delta[0] * orbit_normal[0] + dm_delta[1] * orbit_normal[1] + dm_delta[2] * orbit_normal[2];
				double dm_radial_speed = 0.0;
				double dm_tangential_speed = 0.0;
				for (size_t i = 0; i < 3; ++i) {
					dm_delta[i] -= dm_normal_component * orbit_normal[i];
					const double component = dm_velocity[i] + dm_delta[i];
					dm_radial_speed += component * dm_radial[i];
					dm_tangential_speed += component * dm_tangent[i];
				}
				state.ur = static_cast<ComputeScalar>(dm_radial_speed);
				if (cur_r_d > 1e-12) {
					state.upsi = static_cast<ComputeScalar>(dm_tangential_speed / cur_r_d);
				}
				RaytraceCommon::accumulate_dark_matter_emission(params, dm_from, dm_to, accum_r, accum_g, accum_b, throughput);
			}

			const auto from = position_at(prev_r_d, prev_psi_d);
			const auto to = position_at(cur_r_d, cur_psi_d);

			if (!bodies.empty()) {
				const auto segment_hit = BodyRaytracer::evaluate_3d_body_segment(from, to, bodies, params, body_candidates, body_bvh, complex_scene);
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
					const auto g_bend = metric.metric_tensor(Core::FourVector<ComputeScalar>(zero_s, state.r, half_pi, zero_s));
					const double v_r = std::sqrt(std::max(static_cast<double>(g_bend(1, 1)), 0.0)) * static_cast<double>(state.ur);
					const double v_t = std::sqrt(std::max(static_cast<double>(g_bend(3, 3)), 0.0)) * static_cast<double>(state.upsi);
					const double spd = std::hypot(v_r, v_t);
					if (spd > 1e-12) {
						const double cos_psi = std::cos(cur_psi_d);
						const double sin_psi = std::sin(cur_psi_d);
						std::array<double, 3> radial_hat{}, tangent_hat{};
						for (size_t i = 0; i < 3; ++i) {
							radial_hat[i] = cos_psi * e_r[i] + sin_psi * e_t[i];
							tangent_hat[i] = -sin_psi * e_r[i] + cos_psi * e_t[i];
						}
						const auto& rd = segment_hit.refracted_dir;
						const double dot_r = rd[0] * radial_hat[0] + rd[1] * radial_hat[1] + rd[2] * radial_hat[2];
						const double dot_t = rd[0] * tangent_hat[0] + rd[1] * tangent_hat[1] + rd[2] * tangent_hat[2];
						const double proj_norm = std::hypot(dot_r, dot_t);
						if (proj_norm > 1e-12) {
							state.ur = static_cast<ComputeScalar>((-dot_r / proj_norm) * spd / std::sqrt(std::max(static_cast<double>(g_bend(1, 1)), 1e-12)));
							state.upsi = static_cast<ComputeScalar>((-dot_t / proj_norm) * spd / std::sqrt(std::max(static_cast<double>(g_bend(3, 3)), 1e-12)));
						}
					}
				}
			}

			if (has_accretion_disk && disk_profile.enabled > 0.5f && RaytraceCommon::uses_fishbone_moncrief_disk(params)) {
				RaytraceCommon::accumulate_fishbone_moncrief_segment(
					params, disk_profile, m_d, 0.0, disk_inner, disk_outer,
					from, to, angular_momentum_z,
					accum_r, accum_g, accum_b, throughput, redshift_rec, status
				);
			}
			RaytraceCommon::accumulate_jet_segment(params, from, to, accum_r, accum_g, accum_b, throughput, status);
			if (has_accretion_disk && disk_profile.enabled > 0.5f && !RaytraceCommon::uses_fishbone_moncrief_disk(params) && from[2] * to[2] <= 0.0) {
				const double z_span = std::abs(from[2]) + std::abs(to[2]);
				const double s_cross = (z_span > 1e-15) ? (std::abs(from[2]) / z_span) : 0.5;
				const double r_cross = prev_r_d + s_cross * (cur_r_d - prev_r_d);
				const double psi_cross = prev_psi_d + s_cross * (cur_psi_d - prev_psi_d);

				if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > rh_d * 1.02) {
					const auto cross_position = position_at(r_cross, psi_cross);
					const double azimuth = std::atan2(cross_position[1], cross_position[0]);
					RaytraceCommon::accumulate_thin_disk_crossing(
						params, disk_profile, m_d, 0.0, disk_inner, disk_outer,
						r_cross, azimuth, angular_momentum_z, turbulence_aa_factor,
						accum_r, accum_g, accum_b, throughput, redshift_rec, status
					);
				}
			}
		}

		if (rh_d > 0.0 && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && static_cast<double>(state.r) < 3.0 * rs_d) {
			throughput = 0.0;
		}

		if ((status & PixelFlags::CELESTIAL_HIT) != 0U || throughput > 0.01) {
			const auto g_exit = metric.metric_tensor(Core::FourVector<ComputeScalar>(zero_s, state.r, half_pi, zero_s));
			const double radial_speed = std::sqrt(std::max(static_cast<double>(g_exit(1, 1)), 0.0)) * static_cast<double>(state.ur);
			const double tangential_speed = std::sqrt(std::max(static_cast<double>(g_exit(3, 3)), 0.0)) * static_cast<double>(state.upsi);
			const double cos_psi = std::cos(static_cast<double>(state.psi));
			const double sin_psi = std::sin(static_cast<double>(state.psi));
			std::array<double, 3> exit_direction{};
			for (size_t i = 0; i < 3; ++i) {
				exit_direction[i] = -(radial_speed * (cos_psi * e_r[i] + sin_psi * e_t[i]) + tangential_speed * (-sin_psi * e_r[i] + cos_psi * e_t[i]));
			}
			const double length = std::sqrt(exit_direction[0] * exit_direction[0] + exit_direction[1] * exit_direction[1] + exit_direction[2] * exit_direction[2]);
			const double inverse_length = (length > 1e-12) ? (1.0 / length) : 1.0;
			for (double& component : exit_direction) {
				component *= inverse_length;
			}

			bool exit_body_hit = false;
			std::array<double, 3> sky_exit_dir = exit_direction;
			if (!bodies.empty()) {
				const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(position_at(static_cast<double>(state.r), static_cast<double>(state.psi)), exit_direction, bodies, params, body_candidates, 1e30, body_bvh, complex_scene);
				if (exit_hit.atmosphere_limb[3] < 0.9999f) {
					accum_r += throughput * static_cast<double>(exit_hit.atmosphere_limb[0]);
					accum_g += throughput * static_cast<double>(exit_hit.atmosphere_limb[1]);
					accum_b += throughput * static_cast<double>(exit_hit.atmosphere_limb[2]);
					throughput *= static_cast<double>(exit_hit.atmosphere_limb[3]);
				}
				if (exit_hit.dir_refracted) {
					sky_exit_dir = exit_hit.refracted_dir;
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
				const auto sky_rgb = RaytraceCommon::compute_sky_radiance(sky_exit_dir[0], sky_exit_dir[1], sky_exit_dir[2], params);
				accum_r += throughput * static_cast<double>(sky_rgb[0]);
				accum_g += throughput * static_cast<double>(sky_rgb[1]);
				accum_b += throughput * static_cast<double>(sky_rgb[2]);
				status |= PixelFlags::CELESTIAL_HIT;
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
	[[nodiscard]] static GpuPixelOutput trace_exact_photon_dispatch(
		uint32_t metric_type,
		double m, double a_spin, double charge,
		double n1, double n2, double n3,
		double r_obs, double theta_obs, double phi_obs,
		double rs, double escape_radius, uint32_t max_steps,
		bool has_accretion_disk,
		double turbulence_aa_factor,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies = {},
		std::span<const uint32_t> body_candidates = {},
		const MultiSourceData* multi_sources = nullptr,
		const BodyRaytracer::BodyBvh* body_bvh = nullptr,
		const ComplexSceneGpuData* complex_scene = nullptr
	) noexcept {
		auto run_multi_source = [&](const MultiSourceData& ms) noexcept -> GpuPixelOutput {
			const double sin_to = std::sin(theta_obs);
			const double cos_to = std::cos(theta_obs);
			const double sin_po = std::sin(phi_obs);
			const double cos_po = std::cos(phi_obs);
			const std::array<Scalar, 3> cart_dir{
				static_cast<Scalar>(n1 * sin_to * cos_po + n2 * cos_to * cos_po - n3 * sin_po),
				static_cast<Scalar>(n1 * sin_to * sin_po + n2 * cos_to * sin_po + n3 * cos_po),
				static_cast<Scalar>(n1 * cos_to - n2 * sin_to)
			};
			return MultiSourceTracer::trace_multi_source<Scalar>(
				ms, cart_dir, static_cast<Scalar>(r_obs), static_cast<Scalar>(theta_obs), static_cast<Scalar>(phi_obs),
				params, disk_profile, bodies, body_candidates, body_bvh, complex_scene
			);
		};
		if (multi_sources != nullptr) {
			if (multi_sources->count > 1 || (multi_sources->count == 1 && multi_sources->body_slot[0] != 0xFFFFFFFFU)) {
				return run_multi_source(*multi_sources);
			}
		} else {
			MultiSourceData ms = MultiSourceTracer::build_multi_source_data(params, bodies);
			if (ms.count > 1 || (ms.count == 1 && ms.body_slot[0] != 0xFFFFFFFFU)) {
				return run_multi_source(ms);
			}
		}
		using ComputeScalar = std::conditional_t<std::is_same_v<Scalar, DoubleSingle>, double, Scalar>;
		const ComputeScalar m_s = static_cast<ComputeScalar>(m);
		const ComputeScalar a_s = static_cast<ComputeScalar>(a_spin);
		const ComputeScalar c_s = static_cast<ComputeScalar>(charge);
		const ComputeScalar n1_s = static_cast<ComputeScalar>(n1);
		const ComputeScalar n2_s = static_cast<ComputeScalar>(n2);
		const ComputeScalar n3_s = static_cast<ComputeScalar>(n3);
		const ComputeScalar r_s = static_cast<ComputeScalar>(r_obs);
		const ComputeScalar th_s = static_cast<ComputeScalar>(theta_obs);
		const ComputeScalar ph_s = static_cast<ComputeScalar>(phi_obs);
		const ComputeScalar rs_s = static_cast<ComputeScalar>(rs);
		const ComputeScalar esc_s = static_cast<ComputeScalar>(escape_radius);
		const ComputeScalar one_s = static_cast<ComputeScalar>(1.0);
		if (metric_type == 4U) {
			const Metrics::ReissnerNordstromMetric<ComputeScalar> metric(m_s, c_s, one_s, one_s, one_s);
			const ComputeScalar rh = metric.outer_horizon_radius();
			const ComputeScalar isco = static_cast<ComputeScalar>(RaytraceCommon::kerr_isco_radius(m, 0.0));
			return trace_planar_photon<Metrics::ReissnerNordstromMetric<ComputeScalar>, ComputeScalar>(metric, n1_s, n2_s, n3_s, r_s, th_s, ph_s, m_s, rs_s, rh, isco, esc_s, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates, body_bvh, complex_scene);
		}
		if (metric_type == 5U) {
			const Metrics::KerrNewmanMetric<ComputeScalar> metric(m_s, a_s, c_s, one_s, one_s, one_s);
			const ComputeScalar rh = metric.outer_horizon_radius();
			const ComputeScalar isco = static_cast<ComputeScalar>(RaytraceCommon::kerr_isco_radius(m, a_spin));
			return trace_exact_photon<Metrics::KerrNewmanMetric<ComputeScalar>, ComputeScalar>(metric, n1_s, n2_s, n3_s, r_s, th_s, ph_s, m_s, rs_s, rh, isco, esc_s, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates, body_bvh, complex_scene);
		}
		if (metric_type == 2U || metric_type == 3U) {
			const ComputeScalar kerr_horizon = m_s + std::sqrt(std::max(m_s * m_s - a_s * a_s, static_cast<ComputeScalar>(0.0)));
			return trace_kerr_schild_photon<ComputeScalar>(m_s, a_s, n1_s, n2_s, n3_s, r_s, th_s, ph_s, rs_s, kerr_horizon, static_cast<ComputeScalar>(RaytraceCommon::kerr_isco_radius(m, a_spin)), esc_s, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates, body_bvh, complex_scene);
		}
		if (metric_type == 6U) {
			const Metrics::SchwarzschildDeSitterMetric<ComputeScalar> de_sitter_metric(m_s, static_cast<ComputeScalar>(params.cosmological_lambda), one_s, one_s);
			ComputeScalar de_sitter_horizon = rs_s;
			for (int iteration = 0; iteration < 48; ++iteration) {
				const ComputeScalar lapse = de_sitter_metric.lapse_function(de_sitter_horizon);
				const ComputeScalar slope = rs_s / (de_sitter_horizon * de_sitter_horizon) - static_cast<ComputeScalar>(2.0 * params.cosmological_lambda) * de_sitter_horizon / static_cast<ComputeScalar>(3.0);
				if (std::abs(slope) < static_cast<ComputeScalar>(1e-30)) break;
				de_sitter_horizon -= lapse / slope;
			}
			if (!std::isfinite(de_sitter_horizon) || de_sitter_horizon <= static_cast<ComputeScalar>(0.0)) {
				de_sitter_horizon = rs_s;
			}
			return trace_planar_photon<Metrics::SchwarzschildDeSitterMetric<ComputeScalar>, ComputeScalar>(de_sitter_metric, n1_s, n2_s, n3_s, r_s, th_s, ph_s, m_s, rs_s, de_sitter_horizon, static_cast<ComputeScalar>(RaytraceCommon::kerr_isco_radius(m, 0.0)), esc_s, max_steps, false, turbulence_aa_factor, disk_profile, params, bodies, body_candidates, body_bvh, complex_scene);
		}
		if (metric_type == 17U) {
			const Metrics::NullConeQuantumMetric<ComputeScalar> quantum_metric(
				m_s,
				static_cast<ComputeScalar>(params.quantum_gamma0),
				static_cast<ComputeScalar>(params.quantum_alpha_loop),
				static_cast<ComputeScalar>(params.quantum_chi_anom),
				static_cast<ComputeScalar>(params.quantum_l_planck),
				static_cast<ComputeScalar>(params.speed_of_light),
				static_cast<ComputeScalar>(params.gravitational_constant),
				one_s
			);
			const ComputeScalar rh_quantum = quantum_metric.has_horizon() ? quantum_metric.outer_horizon_radius() : (static_cast<ComputeScalar>(0.1) * quantum_metric.core_radius());
			const ComputeScalar isco_quantum = quantum_metric.isco_radius();
			return trace_planar_photon<Metrics::NullConeQuantumMetric<ComputeScalar>, ComputeScalar>(quantum_metric, n1_s, n2_s, n3_s, r_s, th_s, ph_s, m_s, rs_s, rh_quantum, isco_quantum, esc_s, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates, body_bvh, complex_scene);
		}
		const ComputeScalar effective_spin = (metric_type == 2U || metric_type == 3U || metric_type == 5U) ? a_s : static_cast<ComputeScalar>(0.0);
		const Metrics::KerrMetric<ComputeScalar> metric(m_s, effective_spin, one_s, one_s);
		const ComputeScalar rh = metric.outer_horizon_radius();
		const ComputeScalar isco = static_cast<ComputeScalar>(RaytraceCommon::kerr_isco_radius(m, static_cast<double>(effective_spin)));
		return trace_exact_photon<Metrics::KerrMetric<ComputeScalar>, ComputeScalar>(metric, n1_s, n2_s, n3_s, r_s, th_s, ph_s, m_s, rs_s, rh, isco, esc_s, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates, body_bvh, complex_scene);
	}
};

}
