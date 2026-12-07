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
#include <cstdint>
#include <numbers>
#include <span>
#include <type_traits>

namespace Relativistic::Render {

class ExactGeodesicTracer {
public:
	template <typename MetricType>
		requires Metrics::SpacetimeMetric<MetricType, double>
	[[nodiscard]] static GpuPixelOutput trace_exact_photon(
		const MetricType& metric,
		double n1, double n2, double n3,
		double r_obs, double theta_obs, double phi_obs,
		double m, double rs, double rh, double isco,
		double escape_radius, uint32_t max_steps,
		bool has_accretion_disk,
		double turbulence_aa_factor,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies = {},
		std::span<const uint32_t> body_candidates = {}
	) noexcept {
		const auto tetrad = Observer::ObserverTetrad<double>::make_zamo(metric, Core::FourVector<double>(0.0, r_obs, theta_obs, phi_obs));

		Core::FourVector<double> x(0.0, r_obs, theta_obs, phi_obs);
		Core::FourVector<double> u = tetrad.construct_light_ray(-n1, -n2, -n3);

		const double disk_spin = (params.metric_type == 4U) ? 0.0 : std::clamp(params.metric_spin, -0.999 * m, 0.999 * m);
		const double disk_inner = isco * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * m, disk_inner * 1.05);

		if constexpr (std::is_same_v<MetricType, Metrics::KerrMetric<double>>) {
			const auto invariants = Metrics::compute_kerr_invariants_bl(metric, x, u);
			const double xi = invariants.angular_momentum_z / std::max(std::abs(invariants.energy), 1e-12);
			const double eta = invariants.carter_constant / std::max(invariants.energy * invariants.energy, 1e-24);
			const auto phase_result = Optics::CarterPhaseClassifier<double>::classify(m, metric.spin(), r_obs, rh, disk_outer, xi, eta, u(1) < 0.0);
			if (phase_result.phase == Optics::GeodesicPhaseClass::CertainAbsorption) {
				return GpuPixelOutput{
					.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 1.0f,
					.redshift = 0.0f, .affine_parameter = 0.0f,
					.status_flags = PixelFlags::HORIZON_ABSORBED, .iterations_used = 0
				};
			}
		}

		auto compute_acc = [&](const Core::FourVector<double>& xs, const Core::FourVector<double>& us) noexcept -> Core::FourVector<double> {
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
				const double effective_skip_r = has_accretion_disk
					? std::max(params.space_skip_radius_scale * m, disk_outer * 1.05)
					: std::max(params.space_skip_radius_scale * m, rh * 2.0);
				if (x(1) > effective_skip_r) {
					const auto skip_origin = RaytraceCommon::spherical_to_cartesian(x(1), x(2), x(3));
					if (RaytraceCommon::attempt_analytic_space_skip(x(1), x(2), x(3), u(1), u(2), u(3), effective_skip_r, escape_radius, m)) {
						if (!bodies.empty()) {
							const auto skip_hit = BodyRaytracer::evaluate_3d_body_segment(skip_origin, RaytraceCommon::spherical_to_cartesian(x(1), x(2), x(3)), bodies, params, body_candidates);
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

			const double cur_r = x(1);
			const double rh_scale = std::max(rh, 0.02 * m);
			const double r_scale = std::max(cur_r - rh, 0.02 * m);
			const double pole_guard = std::clamp(std::abs(std::sin(x(2))) * 12.0 * params.pole_guard_precision_scale, 0.02, 1.0);
			const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((cur_r - 20.0 * rh_scale) / (80.0 * rh_scale), 0.0, 1.0);
			double dt_magnitude = std::clamp(params.step_size_factor * std::sqrt(cur_r * r_scale) * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale) * pole_guard;
			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, RaytraceCommon::spherical_to_cartesian(x(1), x(2), x(3))));
			}
			const double dt = -dt_magnitude;

			const double prev_r = x(1);
			const double prev_theta = x(2);
			const double prev_phi = x(3);

			const auto k1_x = u;
			const auto k1_u = compute_acc(x, u);

			Core::FourVector<double> x2 = x, u2 = u;
			for (size_t i = 0; i < 4; ++i) {
				x2(i) += 0.5 * dt * k1_x(i);
				u2(i) += 0.5 * dt * k1_u(i);
			}
			const auto k2_x = u2;
			const auto k2_u = compute_acc(x2, u2);

			Core::FourVector<double> x3 = x, u3 = u;
			for (size_t i = 0; i < 4; ++i) {
				x3(i) += 0.5 * dt * k2_x(i);
				u3(i) += 0.5 * dt * k2_u(i);
			}
			const auto k3_x = u3;
			const auto k3_u = compute_acc(x3, u3);

			Core::FourVector<double> x4 = x, u4 = u;
			for (size_t i = 0; i < 4; ++i) {
				x4(i) += dt * k3_x(i);
				u4(i) += dt * k3_u(i);
			}
			const auto k4_x = u4;
			const auto k4_u = compute_acc(x4, u4);

			const double sixth_dt = dt / 6.0;
			for (size_t i = 0; i < 4; ++i) {
				x(i) += sixth_dt * (k1_x(i) + 2.0 * k2_x(i) + 2.0 * k3_x(i) + k4_x(i));
				u(i) += sixth_dt * (k1_u(i) + 2.0 * k2_u(i) + 2.0 * k3_u(i) + k4_u(i));
			}

			if (!std::isfinite(x(1)) || !std::isfinite(x(2)) || !std::isfinite(x(3)) || !std::isfinite(u(1)) || !std::isfinite(u(2)) || !std::isfinite(u(3))) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				const auto dm_from = RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi);
				RaytraceCommon::apply_dark_matter_spherical_kick(params, dm_from, x(1), x(2), x(3), u(1), u(2), u(3), dt);
				RaytraceCommon::accumulate_dark_matter_emission(params, dm_from, RaytraceCommon::spherical_to_cartesian(x(1), x(2), x(3)), accum_r, accum_g, accum_b, throughput);
			}

			if (x(2) < 0.0) {
				x(2) = -x(2);
				x(3) += std::numbers::pi_v<double>;
				u(2) = -u(2);
			} else if (x(2) > std::numbers::pi_v<double>) {
				x(2) = 2.0 * std::numbers::pi_v<double> - x(2);
				x(3) += std::numbers::pi_v<double>;
				u(2) = -u(2);
			}

			if (!bodies.empty()) {
				const double seg_x0 = prev_r * std::sin(prev_theta) * std::cos(prev_phi);
				const double seg_y0 = prev_r * std::sin(prev_theta) * std::sin(prev_phi);
				const double seg_z0 = prev_r * std::cos(prev_theta);
				const double seg_x1 = x(1) * std::sin(x(2)) * std::cos(x(3));
				const double seg_y1 = x(1) * std::sin(x(2)) * std::sin(x(3));
				const double seg_z1 = x(1) * std::cos(x(2));
				const double seg_dx = seg_x1 - seg_x0;
				const double seg_dy = seg_y1 - seg_y0;
				const double seg_dz = seg_z1 - seg_z0;
				const double seg_len = std::sqrt(seg_dx * seg_dx + seg_dy * seg_dy + seg_dz * seg_dz);
				if (seg_len > 1e-12) {
					const std::array<double, 3> seg_orig{seg_x0, seg_y0, seg_z0};
					const std::array<double, 3> seg_dir{seg_dx / seg_len, seg_dy / seg_len, seg_dz / seg_len};
					const auto seg_hit = BodyRaytracer::evaluate_3d_bodies(seg_orig, seg_dir, bodies, params, body_candidates);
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
						const double local_r = std::sqrt(std::max(g_bend(1, 1), 0.0)) * u(1);
						const double local_th = std::sqrt(std::max(g_bend(2, 2), 0.0)) * u(2);
						const double local_ph = std::sqrt(std::max(g_bend(3, 3), 0.0)) * u(3);
						const double local_speed = std::sqrt(local_r * local_r + local_th * local_th + local_ph * local_ph);
						if (local_speed > 1e-12) {
							const double sin_tb = std::sin(x(2));
							const double cos_tb = std::cos(x(2));
							const double sin_pb = std::sin(x(3));
							const double cos_pb = std::cos(x(3));
							const auto& rd = seg_hit.refracted_dir;
							const double nr_new = -(rd[0] * sin_tb * cos_pb + rd[1] * sin_tb * sin_pb + rd[2] * cos_tb) * local_speed;
							const double nth_new = -(rd[0] * cos_tb * cos_pb + rd[1] * cos_tb * sin_pb - rd[2] * sin_tb) * local_speed;
							const double nph_new = -(-rd[0] * sin_pb + rd[1] * cos_pb) * local_speed;
							u(1) = nr_new / std::sqrt(std::max(g_bend(1, 1), 1e-12));
							u(2) = nth_new / std::sqrt(std::max(g_bend(2, 2), 1e-12));
							u(3) = nph_new / std::sqrt(std::max(g_bend(3, 3), 1e-12));
						}
					}
				}
			}

			const double mid_plane = std::numbers::pi_v<double> * 0.5;
			if (has_accretion_disk && disk_profile.enabled > 0.5f && RaytraceCommon::uses_fishbone_moncrief_disk(params)) {
				const double torus_sin = std::sin(x(2));
				RaytraceCommon::accumulate_fishbone_moncrief_segment(
					params, disk_profile, m, disk_spin, disk_inner, disk_outer,
					RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi), RaytraceCommon::spherical_to_cartesian(x(1), x(2), x(3)),
					u(3) * (x(1) * x(1) * torus_sin * torus_sin),
					accum_r, accum_g, accum_b, throughput, redshift_rec, status
				);
			}
			RaytraceCommon::accumulate_jet_segment(params, RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi), RaytraceCommon::spherical_to_cartesian(x(1), x(2), x(3)), accum_r, accum_g, accum_b, throughput, status);
			if (has_accretion_disk && disk_profile.enabled > 0.5f && !RaytraceCommon::uses_fishbone_moncrief_disk(params) && (prev_theta - mid_plane) * (x(2) - mid_plane) <= 0.0) {
				const double d_th_span = std::abs(x(2) - prev_theta);
				const double s_cross = (d_th_span > 1e-12) ? std::clamp(std::abs(prev_theta - mid_plane) / d_th_span, 0.0, 1.0) : 0.5;
				const double r_cross = prev_r + s_cross * (x(1) - prev_r);
				const double phi_cross = prev_phi + s_cross * (x(3) - prev_phi);

				if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > rh * 1.02) {
					const auto g_cross = metric.metric_tensor(x);
					const double p_t_cross = g_cross(0, 0) * u(0) + g_cross(0, 3) * u(3);
					const double p_phi_cross = g_cross(0, 3) * u(0) + g_cross(3, 3) * u(3);
					const double l_over_e = -p_phi_cross / std::min(p_t_cross, -1e-12);
					RaytraceCommon::accumulate_thin_disk_crossing(
						params, disk_profile, m, disk_spin, disk_inner, disk_outer,
						r_cross, phi_cross, l_over_e, turbulence_aa_factor,
						accum_r, accum_g, accum_b, throughput, redshift_rec, status
					);
				}
			}
		}

		if (rh > 0.0 && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && x(1) < 3.0 * rs) {
			throughput = 0.0;
		}

		if ((status & PixelFlags::CELESTIAL_HIT) != 0U || throughput > 0.01) {
			const auto g_exit = metric.metric_tensor(x);
			const auto exit_direction = RaytraceCommon::local_frame_to_travel_direction(
				x(2), x(3),
				std::sqrt(std::max(g_exit(1, 1), 0.0)) * u(1),
				std::sqrt(std::max(g_exit(2, 2), 0.0)) * u(2),
				std::sqrt(std::max(g_exit(3, 3), 0.0)) * u(3)
			);
			bool exit_body_hit = false;
			std::array<double, 3> sky_exit_dir = exit_direction;
			if (!bodies.empty()) {
				const auto exit_origin = RaytraceCommon::spherical_to_cartesian(x(1), x(2), x(3));
				const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(exit_origin, exit_direction, bodies, params, body_candidates);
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

	[[nodiscard]] static GpuPixelOutput trace_kerr_schild_photon(
		double m, double a_spin,
		double n_r, double n_th, double n_ph,
		double r_obs, double theta_obs, double phi_obs,
		double rs, double rh, double isco,
		double escape_radius, uint32_t max_steps,
		bool has_accretion_disk,
		double turbulence_aa_factor,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies = {},
		std::span<const uint32_t> body_candidates = {}
	) noexcept {
		const double sin_to = std::sin(theta_obs);
		const double cos_to = std::cos(theta_obs);
		const double sin_po = std::sin(phi_obs);
		const double cos_po = std::cos(phi_obs);
		const std::array<double, 3> outward{
			n_r * sin_to * cos_po + n_th * cos_to * cos_po - n_ph * sin_po,
			n_r * sin_to * sin_po + n_th * cos_to * sin_po + n_ph * cos_po,
			n_r * cos_to - n_th * sin_to
		};

		Core::KerrSchildNullState<double> state;
		state.position = Core::kerr_schild_position_from_boyer_lindquist(r_obs, theta_obs, phi_obs, a_spin);
		state.momentum = Core::kerr_schild_initial_momentum(state.position, m, a_spin, outward);
		const double angular_momentum_z = state.position[0] * state.momentum[1] - state.position[1] * state.momentum[0];

		const double disk_spin = std::clamp(a_spin, -0.999 * m, 0.999 * m);
		const double disk_inner = isco * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * m, disk_inner * 1.05);

		auto point = Core::boyer_lindquist_from_kerr_schild(state.position, a_spin, phi_obs);

		double accum_r = 0.0, accum_g = 0.0, accum_b = 0.0;
		double throughput = 1.0;
		double redshift_rec = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;

		for (uint32_t step = 0; step < max_steps && throughput > 0.01; ++step) {
			iters = step + 1;

			if (point.r <= rh * 1.0001) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (point.r >= escape_radius) {
				status = PixelFlags::CELESTIAL_HIT;
				break;
			}

			const double r_scale = std::max(point.r - rh, 0.02 * m);
			const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((point.r - 20.0 * rh) / (80.0 * rh), 0.0, 1.0);
			double dt_magnitude = std::clamp(params.step_size_factor * std::sqrt(point.r * r_scale) * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, RaytraceCommon::spherical_to_cartesian(point.r, point.theta, point.phi)));
			}
			const double dt = -dt_magnitude;

			const auto previous = point;
			Core::step_kerr_schild_null_rk4(state, dt, m, a_spin);

			if (!std::isfinite(state.position[0]) || !std::isfinite(state.position[1]) || !std::isfinite(state.position[2])
				|| !std::isfinite(state.momentum[0]) || !std::isfinite(state.momentum[1]) || !std::isfinite(state.momentum[2])) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				const auto dm_from = RaytraceCommon::spherical_to_cartesian(previous.r, previous.theta, previous.phi);
				const std::array<double, 3> dm_to{state.position[0], state.position[1], state.position[2]};
				const std::array<double, 3> dm_middle{0.5 * (dm_from[0] + dm_to[0]), 0.5 * (dm_from[1] + dm_to[1]), 0.5 * (dm_from[2] + dm_to[2])};
				const auto dm_kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, dm_middle, {state.momentum[0], state.momentum[1], state.momentum[2]}, dt);
				state.momentum[0] = dm_kicked[0];
				state.momentum[1] = dm_kicked[1];
				state.momentum[2] = dm_kicked[2];
				RaytraceCommon::accumulate_dark_matter_emission(params, dm_from, dm_to, accum_r, accum_g, accum_b, throughput);
			}

			point = Core::boyer_lindquist_from_kerr_schild(state.position, a_spin, previous.phi);

			if (!bodies.empty()) {
				const auto seg_from = RaytraceCommon::spherical_to_cartesian(previous.r, previous.theta, previous.phi);
				const auto seg_to = RaytraceCommon::spherical_to_cartesian(point.r, point.theta, point.phi);
				const double seg_dx = seg_to[0] - seg_from[0];
				const double seg_dy = seg_to[1] - seg_from[1];
				const double seg_dz = seg_to[2] - seg_from[2];
				const double seg_len = std::sqrt(seg_dx * seg_dx + seg_dy * seg_dy + seg_dz * seg_dz);
				if (seg_len > 1e-12) {
					const std::array<double, 3> seg_dir{seg_dx / seg_len, seg_dy / seg_len, seg_dz / seg_len};
					const auto segment_hit = BodyRaytracer::evaluate_3d_bodies(seg_from, seg_dir, bodies, params, body_candidates, seg_len + 1e-6);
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

			const double mid_plane = std::numbers::pi_v<double> * 0.5;
			if (has_accretion_disk && disk_profile.enabled > 0.5f && RaytraceCommon::uses_fishbone_moncrief_disk(params)) {
				RaytraceCommon::accumulate_fishbone_moncrief_segment(
					params, disk_profile, m, disk_spin, disk_inner, disk_outer,
					RaytraceCommon::spherical_to_cartesian(previous.r, previous.theta, previous.phi), RaytraceCommon::spherical_to_cartesian(point.r, point.theta, point.phi),
					angular_momentum_z,
					accum_r, accum_g, accum_b, throughput, redshift_rec, status
				);
			}
			RaytraceCommon::accumulate_jet_segment(params, RaytraceCommon::spherical_to_cartesian(previous.r, previous.theta, previous.phi), RaytraceCommon::spherical_to_cartesian(point.r, point.theta, point.phi), accum_r, accum_g, accum_b, throughput, status);
			if (has_accretion_disk && disk_profile.enabled > 0.5f && !RaytraceCommon::uses_fishbone_moncrief_disk(params) && (previous.theta - mid_plane) * (point.theta - mid_plane) <= 0.0) {
				const double span = std::abs(point.theta - previous.theta);
				const double s_cross = (span > 1e-12) ? std::clamp(std::abs(previous.theta - mid_plane) / span, 0.0, 1.0) : 0.5;
				const double r_cross = previous.r + s_cross * (point.r - previous.r);
				const double phi_cross = previous.phi + s_cross * (point.phi - previous.phi);

				if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > rh * 1.02) {
					RaytraceCommon::accumulate_thin_disk_crossing(
						params, disk_profile, m, disk_spin, disk_inner, disk_outer,
						r_cross, phi_cross, angular_momentum_z, turbulence_aa_factor,
						accum_r, accum_g, accum_b, throughput, redshift_rec, status
					);
				}
			}
		}

		if ((status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && point.r < 3.0 * rs) {
			throughput = 0.0;
		}

		if ((status & PixelFlags::CELESTIAL_HIT) != 0U || throughput > 0.01) {
			const auto velocity = Core::kerr_schild_null_derivatives(state, m, a_spin).position;
			const double speed = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2]);
			const double inverse_speed = (speed > 1e-12) ? (1.0 / speed) : 1.0;
			const std::array<double, 3> exit_direction{-velocity[0] * inverse_speed, -velocity[1] * inverse_speed, -velocity[2] * inverse_speed};

			bool exit_body_hit = false;
			std::array<double, 3> sky_exit_dir = exit_direction;
			if (!bodies.empty()) {
				const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(RaytraceCommon::spherical_to_cartesian(point.r, point.theta, point.phi), exit_direction, bodies, params, body_candidates);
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

	template <typename MetricType>
		requires Metrics::SpacetimeMetric<MetricType, double>
	[[nodiscard]] static GpuPixelOutput trace_planar_photon(
		const MetricType& metric,
		double n_r, double n_th, double n_ph,
		double r_obs, double theta_obs, double phi_obs,
		double m, double rs, double rh, double isco,
		double escape_radius, uint32_t max_steps,
		bool has_accretion_disk,
		double turbulence_aa_factor,
		const GpuDiskProfile& disk_profile,
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyData> bodies = {},
		std::span<const uint32_t> body_candidates = {}
	) noexcept {
		const double half_pi = std::numbers::pi_v<double> * 0.5;
		const double sin_to = std::sin(theta_obs);
		const double cos_to = std::cos(theta_obs);
		const double sin_po = std::sin(phi_obs);
		const double cos_po = std::cos(phi_obs);
		const std::array<double, 3> e_r{sin_to * cos_po, sin_to * sin_po, cos_to};
		const std::array<double, 3> e_th{cos_to * cos_po, cos_to * sin_po, -sin_to};
		const std::array<double, 3> e_ph{-sin_po, cos_po, 0.0};

		const double tangential = std::hypot(n_th, n_ph);
		std::array<double, 3> e_t = e_th;
		if (tangential > 1e-12) {
			for (size_t i = 0; i < 3; ++i) {
				e_t[i] = (n_th * e_th[i] + n_ph * e_ph[i]) / tangential;
			}
		}
		const std::array<double, 3> orbit_normal{
			e_r[1] * e_t[2] - e_r[2] * e_t[1],
			e_r[2] * e_t[0] - e_r[0] * e_t[2],
			e_r[0] * e_t[1] - e_r[1] * e_t[0]
		};

		const auto observer_metric = metric.metric_tensor(Core::FourVector<double>(0.0, r_obs, half_pi, 0.0));
		const double lapse_obs = std::max(-observer_metric(0, 0), 1e-12);
		const double g_rr_obs = std::max(observer_metric(1, 1), 1e-12);
		const double g_pp_obs = std::max(observer_metric(3, 3), 1e-12);

		Core::PlanarNullState<double> state{
			r_obs, 0.0,
			1.0 / std::sqrt(lapse_obs),
			-n_r / std::sqrt(g_rr_obs),
			-tangential / std::sqrt(g_pp_obs)
		};
		const double inverse_energy = 1.0 / (lapse_obs * state.ut);
		state.ut *= inverse_energy;
		state.ur *= inverse_energy;
		state.upsi *= inverse_energy;
		const double angular_momentum = g_pp_obs * state.upsi;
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

		const double disk_inner = isco * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * m, disk_inner * 1.05);

		double accum_r = 0.0, accum_g = 0.0, accum_b = 0.0;
		double throughput = 1.0;
		double redshift_rec = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;

		for (uint32_t step = 0; step < max_steps && throughput > 0.01; ++step) {
			iters = step + 1;

			const auto g = metric.metric_tensor(Core::FourVector<double>(0.0, state.r, half_pi, 0.0));
			const double lapse = -g(0, 0);

			if (rh > 0.0 && state.r <= rh * 1.0001) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (rh <= 0.0 && state.r <= 1e-4 * m) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}
			if (lapse <= 1e-9) {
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

			const double rh_scale = std::max(rh, 0.02 * m);
			const double r_scale = std::max(state.r - rh, 0.02 * m);
			const double far_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((state.r - 20.0 * rh_scale) / (80.0 * rh_scale), 0.0, 1.0);
			double dt_magnitude = std::clamp(params.step_size_factor * std::sqrt(state.r * r_scale) * far_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale);
			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, position_at(state.r, state.psi)));
			}
			const double dt = -dt_magnitude;

			const auto previous = state;
			Core::step_planar_null_rk4(metric, state, dt);

			if (!std::isfinite(state.r) || !std::isfinite(state.psi) || !std::isfinite(state.ur) || !std::isfinite(state.upsi) || state.r <= 0.0) {
				status = PixelFlags::HORIZON_ABSORBED;
				throughput = 0.0;
				break;
			}

			if (DarkMatter::DarkMatterLensing::is_active(params.dark_matter)) {
				const auto dm_from = position_at(previous.r, previous.psi);
				const auto dm_to = position_at(state.r, state.psi);
				const std::array<double, 3> dm_middle{0.5 * (dm_from[0] + dm_to[0]), 0.5 * (dm_from[1] + dm_to[1]), 0.5 * (dm_from[2] + dm_to[2])};
				const double dm_cos = std::cos(state.psi);
				const double dm_sin = std::sin(state.psi);
				std::array<double, 3> dm_radial{}, dm_tangent{}, dm_velocity{};
				for (size_t i = 0; i < 3; ++i) {
					dm_radial[i] = dm_cos * e_r[i] + dm_sin * e_t[i];
					dm_tangent[i] = -dm_sin * e_r[i] + dm_cos * e_t[i];
					dm_velocity[i] = state.ur * dm_radial[i] + state.r * state.upsi * dm_tangent[i];
				}
				const auto dm_kicked = DarkMatter::DarkMatterLensing::kick(params.dark_matter, dm_middle, dm_velocity, dt);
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
				state.ur = dm_radial_speed;
				if (state.r > 1e-12) {
					state.upsi = dm_tangential_speed / state.r;
				}
				RaytraceCommon::accumulate_dark_matter_emission(params, dm_from, dm_to, accum_r, accum_g, accum_b, throughput);
			}

			const auto from = position_at(previous.r, previous.psi);
			const auto to = position_at(state.r, state.psi);

			if (!bodies.empty()) {
				const auto segment_hit = BodyRaytracer::evaluate_3d_body_segment(from, to, bodies, params, body_candidates);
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
					const auto g_bend = metric.metric_tensor(Core::FourVector<double>(0.0, state.r, half_pi, 0.0));
					const double v_r = std::sqrt(std::max(g_bend(1, 1), 0.0)) * state.ur;
					const double v_t = std::sqrt(std::max(g_bend(3, 3), 0.0)) * state.upsi;
					const double spd = std::hypot(v_r, v_t);
					if (spd > 1e-12) {
						const double cos_psi = std::cos(state.psi);
						const double sin_psi = std::sin(state.psi);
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
							state.ur = (-dot_r / proj_norm) * spd / std::sqrt(std::max(g_bend(1, 1), 1e-12));
							state.upsi = (-dot_t / proj_norm) * spd / std::sqrt(std::max(g_bend(3, 3), 1e-12));
						}
					}
				}
			}

			if (has_accretion_disk && disk_profile.enabled > 0.5f && RaytraceCommon::uses_fishbone_moncrief_disk(params)) {
				RaytraceCommon::accumulate_fishbone_moncrief_segment(
					params, disk_profile, m, 0.0, disk_inner, disk_outer,
					from, to, angular_momentum_z,
					accum_r, accum_g, accum_b, throughput, redshift_rec, status
				);
			}
			RaytraceCommon::accumulate_jet_segment(params, from, to, accum_r, accum_g, accum_b, throughput, status);
			if (has_accretion_disk && disk_profile.enabled > 0.5f && !RaytraceCommon::uses_fishbone_moncrief_disk(params) && from[2] * to[2] <= 0.0) {
				const double z_span = std::abs(from[2]) + std::abs(to[2]);
				const double s_cross = (z_span > 1e-15) ? (std::abs(from[2]) / z_span) : 0.5;
				const double r_cross = previous.r + s_cross * (state.r - previous.r);
				const double psi_cross = previous.psi + s_cross * (state.psi - previous.psi);

				if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > rh * 1.02) {
					const auto cross_position = position_at(r_cross, psi_cross);
					const double azimuth = std::atan2(cross_position[1], cross_position[0]);
					RaytraceCommon::accumulate_thin_disk_crossing(
						params, disk_profile, m, 0.0, disk_inner, disk_outer,
						r_cross, azimuth, angular_momentum_z, turbulence_aa_factor,
						accum_r, accum_g, accum_b, throughput, redshift_rec, status
					);
				}
			}
		}

		if (rh > 0.0 && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && state.r < 3.0 * rs) {
			throughput = 0.0;
		}

		if ((status & PixelFlags::CELESTIAL_HIT) != 0U || throughput > 0.01) {
			const auto g_exit = metric.metric_tensor(Core::FourVector<double>(0.0, state.r, half_pi, 0.0));
			const double radial_speed = std::sqrt(std::max(g_exit(1, 1), 0.0)) * state.ur;
			const double tangential_speed = std::sqrt(std::max(g_exit(3, 3), 0.0)) * state.upsi;
			const double cos_psi = std::cos(state.psi);
			const double sin_psi = std::sin(state.psi);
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
				const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(position_at(state.r, state.psi), exit_direction, bodies, params, body_candidates);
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
		const MultiSourceData* multi_sources = nullptr
	) noexcept {
		if (multi_sources != nullptr) {
			if (multi_sources->count > 1 || (multi_sources->count == 1 && multi_sources->body_slot[0] != 0xFFFFFFFFU)) {
				const double sin_to = std::sin(theta_obs);
				const double cos_to = std::cos(theta_obs);
				const double sin_po = std::sin(phi_obs);
				const double cos_po = std::cos(phi_obs);
				const std::array<double, 3> cart_dir{
					n1 * sin_to * cos_po + n2 * cos_to * cos_po - n3 * sin_po,
					n1 * sin_to * sin_po + n2 * cos_to * sin_po + n3 * cos_po,
					n1 * cos_to - n2 * sin_to
				};
				return MultiSourceTracer::trace_multi_source(*multi_sources, cart_dir, r_obs, theta_obs, phi_obs, params, disk_profile, bodies, body_candidates);
			}
		} else {
			MultiSourceData ms = MultiSourceTracer::build_multi_source_data(params, bodies);
			if (ms.count > 1 || (ms.count == 1 && ms.body_slot[0] != 0xFFFFFFFFU)) {
				const double sin_to = std::sin(theta_obs);
				const double cos_to = std::cos(theta_obs);
				const double sin_po = std::sin(phi_obs);
				const double cos_po = std::cos(phi_obs);
				const std::array<double, 3> cart_dir{
					n1 * sin_to * cos_po + n2 * cos_to * cos_po - n3 * sin_po,
					n1 * sin_to * sin_po + n2 * cos_to * sin_po + n3 * cos_po,
					n1 * cos_to - n2 * sin_to
				};
				return MultiSourceTracer::trace_multi_source(ms, cart_dir, r_obs, theta_obs, phi_obs, params, disk_profile, bodies, body_candidates);
			}
		}
		if (metric_type == 4U) {
			const Metrics::ReissnerNordstromMetric<double> metric(m, charge, 1.0, 1.0, 1.0);
			const double rh = metric.outer_horizon_radius();
			const double isco = RaytraceCommon::kerr_isco_radius(m, 0.0);
			return trace_planar_photon(metric, n1, n2, n3, r_obs, theta_obs, phi_obs, m, rs, rh, isco, escape_radius, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
		}
		if (metric_type == 5U) {
			const Metrics::KerrNewmanMetric<double> metric(m, a_spin, charge, 1.0, 1.0, 1.0);
			const double rh = metric.outer_horizon_radius();
			const double isco = RaytraceCommon::kerr_isco_radius(m, a_spin);
			return trace_exact_photon(metric, n1, n2, n3, r_obs, theta_obs, phi_obs, m, rs, rh, isco, escape_radius, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
		}
		if (metric_type == 2U || metric_type == 3U) {
			const double kerr_horizon = m + std::sqrt(std::max(m * m - a_spin * a_spin, 0.0));
			return trace_kerr_schild_photon(m, a_spin, n1, n2, n3, r_obs, theta_obs, phi_obs, rs, kerr_horizon, RaytraceCommon::kerr_isco_radius(m, a_spin), escape_radius, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
		}
		if (metric_type == 6U) {
			const Metrics::SchwarzschildDeSitterMetric<double> de_sitter_metric(m, params.cosmological_lambda, 1.0, 1.0);
			double de_sitter_horizon = rs;
			for (int iteration = 0; iteration < 48; ++iteration) {
				const double lapse = de_sitter_metric.lapse_function(de_sitter_horizon);
				const double slope = rs / (de_sitter_horizon * de_sitter_horizon) - 2.0 * params.cosmological_lambda * de_sitter_horizon / 3.0;
				if (std::abs(slope) < 1e-30) break;
				de_sitter_horizon -= lapse / slope;
			}
			if (!std::isfinite(de_sitter_horizon) || de_sitter_horizon <= 0.0) {
				de_sitter_horizon = rs;
			}
			return trace_planar_photon(de_sitter_metric, n1, n2, n3, r_obs, theta_obs, phi_obs, m, rs, de_sitter_horizon, RaytraceCommon::kerr_isco_radius(m, 0.0), escape_radius, max_steps, false, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
		}
		if (metric_type == 17U) {
			const Metrics::NullConeQuantumMetric<double> quantum_metric(
				m,
				params.quantum_gamma0,
				params.quantum_alpha_loop,
				params.quantum_chi_anom,
				params.quantum_l_planck,
				params.speed_of_light,
				params.gravitational_constant,
				1.0
			);
			const double rh_quantum = quantum_metric.has_horizon() ? quantum_metric.outer_horizon_radius() : (0.1 * quantum_metric.core_radius());
			const double isco_quantum = quantum_metric.isco_radius();
			return trace_planar_photon(quantum_metric, n1, n2, n3, r_obs, theta_obs, phi_obs, m, rs, rh_quantum, isco_quantum, escape_radius, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
		}
		const double effective_spin = (metric_type == 2U || metric_type == 3U || metric_type == 5U) ? a_spin : 0.0;
		const Metrics::KerrMetric<double> metric(m, effective_spin, 1.0, 1.0);
		const double rh = metric.outer_horizon_radius();
		const double isco = RaytraceCommon::kerr_isco_radius(m, effective_spin);
		return trace_exact_photon(metric, n1, n2, n3, r_obs, theta_obs, phi_obs, m, rs, rh, isco, escape_radius, max_steps, has_accretion_disk, turbulence_aa_factor, disk_profile, params, bodies, body_candidates);
	}
};

}
