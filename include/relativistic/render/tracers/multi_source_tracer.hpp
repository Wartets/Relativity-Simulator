#pragma once

#include "relativistic/dark_matter/dark_matter_field.hpp"
#include "relativistic/metrics/subsidiary_source_field.hpp"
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
#include <span>
#include <vector>

namespace Relativistic::Render {

struct SubsidiarySourceHit {
	bool absorbed{false};
	bool disk_hit{false};
	std::array<float, 3> color{0.0f, 0.0f, 0.0f};
	double opacity{0.0};
	std::array<float, 3> rim_color{0.0f, 0.0f, 0.0f};
};

struct MultiSourceData {
	static constexpr size_t kMaxSources = 16;
	size_t count{0};
	std::array<std::array<double, 4>, kMaxSources> position_mass{};
	std::array<std::array<double, 4>, kMaxSources> axis_spin{};
	std::array<std::array<double, 4>, kMaxSources> frame_x_horizon{};
	std::array<std::array<double, 4>, kMaxSources> frame_y_equatorial{};
	std::array<std::array<double, 2>, kMaxSources> disk_range{};
	std::array<uint32_t, kMaxSources> body_slot{};

	[[nodiscard]] std::array<double, 3> to_local(size_t i, const std::array<double, 3>& d) const noexcept {
		return {
			d[0] * frame_x_horizon[i][0] + d[1] * frame_x_horizon[i][1] + d[2] * frame_x_horizon[i][2],
			d[0] * frame_y_equatorial[i][0] + d[1] * frame_y_equatorial[i][1] + d[2] * frame_y_equatorial[i][2],
			d[0] * axis_spin[i][0] + d[1] * axis_spin[i][1] + d[2] * axis_spin[i][2]
		};
	}

	[[nodiscard]] std::array<double, 3> to_world(size_t i, const std::array<double, 3>& l) const noexcept {
		return {
			l[0] * frame_x_horizon[i][0] + l[1] * frame_y_equatorial[i][0] + l[2] * axis_spin[i][0],
			l[0] * frame_x_horizon[i][1] + l[1] * frame_y_equatorial[i][1] + l[2] * axis_spin[i][1],
			l[0] * frame_x_horizon[i][2] + l[1] * frame_y_equatorial[i][2] + l[2] * axis_spin[i][2]
		};
	}
};

class MultiSourceTracer {
public:
	[[nodiscard]] static std::vector<Metrics::SubsidiarySourceParams> collect_subsidiary_sources(
		std::span<const GpuBodyData> bodies
	) {
		std::vector<Metrics::SubsidiarySourceParams> sources;
		sources.reserve(bodies.size());
		for (const auto& body : bodies) {
			if (body.preset_3d != 8U) continue;
			sources.push_back(Metrics::SubsidiarySourceParams::from_gpu_body(body));
		}
		return sources;
	}

	static void apply_subsidiary_deflection_step(
		double& ray_r, double ray_theta, double ray_phi,
		double& ray_pr, double& ray_ptheta, double& ray_pphi,
		double dt,
		const std::vector<Metrics::SubsidiarySourceParams>& sources
	) noexcept {
		if (sources.empty()) return;
		const auto pos = RaytraceCommon::spherical_to_cartesian(ray_r, ray_theta, ray_phi);
		const auto v = RaytraceCommon::spherical_state_to_cartesian_velocity(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi);
		const double speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
		if (speed < 1e-12) return;
		const std::array<double, 3> dir{v[0] / speed, v[1] / speed, v[2] / speed};

		const auto new_dir = Metrics::SubsidiarySourceField::apply_all_source_corrections(pos, dir, std::abs(dt) * speed, sources);
		const std::array<double, 3> new_v{new_dir[0] * speed, new_dir[1] * speed, new_dir[2] * speed};

		double new_pr = 0.0, new_ptheta = 0.0, new_pphi = 0.0;
		RaytraceCommon::cartesian_velocity_to_spherical_state(ray_r, ray_theta, ray_phi, new_v, new_pr, new_ptheta, new_pphi);
		ray_pr = new_pr;
		ray_ptheta = new_ptheta;
		ray_pphi = new_pphi;
	}

	[[nodiscard]] static SubsidiarySourceHit evaluate_subsidiary_spacetime_sources(
		const std::array<double, 3>& seg_start,
		const std::array<double, 3>& seg_end,
		const std::vector<Metrics::SubsidiarySourceParams>& sources,
		double time
	) noexcept {
		SubsidiarySourceHit result{};
		for (const auto& source : sources) {
			if (Metrics::SubsidiarySourceField::segment_crosses_horizon(seg_start, seg_end, source)) {
				result.absorbed = true;
				return result;
			}

			const double seg_dx = seg_end[0] - seg_start[0];
			const double seg_dy = seg_end[1] - seg_start[1];
			const double seg_dz = seg_end[2] - seg_start[2];
			const double seg_len_sq = seg_dx * seg_dx + seg_dy * seg_dy + seg_dz * seg_dz;
			if (seg_len_sq > 1e-24 && source.horizon_radius > 0.0) {
				const auto rim_start = source.to_local({seg_start[0] - source.position[0], seg_start[1] - source.position[1], seg_start[2] - source.position[2]});
				const auto rim_delta = source.to_local({seg_dx, seg_dy, seg_dz});
				const double inverse_equatorial = 1.0 / std::max(source.equatorial_horizon_radius, 1e-12);
				const double inverse_polar = 1.0 / std::max(source.horizon_radius, 1e-12);
				const double sx = rim_start[0] * inverse_equatorial;
				const double sy = rim_start[1] * inverse_equatorial;
				const double sz = rim_start[2] * inverse_polar;
				const double dxs = rim_delta[0] * inverse_equatorial;
				const double dys = rim_delta[1] * inverse_equatorial;
				const double dzs = rim_delta[2] * inverse_polar;
				const double scaled_len_sq = std::max(dxs * dxs + dys * dys + dzs * dzs, 1e-30);
				const double t_closest = std::clamp(-(sx * dxs + sy * dys + sz * dzs) / scaled_len_sq, 0.0, 1.0);
				const double cx = sx + t_closest * dxs;
				const double cy = sy + t_closest * dys;
				const double cz = sz + t_closest * dzs;
				const double d_closest = std::sqrt(cx * cx + cy * cy + cz * cz);
				const double rim_band = 0.12;
				if (d_closest > 1.0 && d_closest < 1.0 + rim_band) {
					const double ring = 1.0 - (d_closest - 1.0) / rim_band;
					const double rim_intensity = ring * ring * std::min(std::sqrt(seg_len_sq) / (rim_band * source.equatorial_horizon_radius), 1.0) * 0.35;
					result.rim_color[0] += static_cast<float>(rim_intensity);
					result.rim_color[1] += static_cast<float>(rim_intensity * 0.75);
					result.rim_color[2] += static_cast<float>(rim_intensity * 0.45);
				}
			}

			const auto crossing = Metrics::SubsidiarySourceField::segment_crosses_disk(seg_start, seg_end, source);
			if (crossing.has_value()) {
				const auto shaded = AccretionDiskModel::shade(source.disk, DiskSurfacePoint{
					.mass = source.mass, .spin = source.spin,
					.inner_radius = source.disk_inner_radius, .outer_radius = source.disk_outer_radius,
					.radius = crossing->radius, .azimuth = crossing->azimuth, .redshift = crossing->redshift,
					.time = time, .detail_scale = 1.0
				});
				result.disk_hit = true;
				result.color = shaded.radiance;
				result.opacity = shaded.opacity;
				return result;
			}
			if (Metrics::SubsidiarySourceField::segment_is_captured(seg_start, seg_end, source)) {
				result.absorbed = true;
				return result;
			}
		}
		return result;
	}

	[[nodiscard]] static MultiSourceData build_multi_source_data(
		const GpuCameraPushConstants& pc,
		std::span<const GpuBodyData> bodies
	) noexcept {
		MultiSourceData ms;
		const bool primary_allowed = (pc.metric_type == 1U || pc.metric_type == 2U || pc.metric_type == 3U);
		if (pc.metric_type != 0U && !primary_allowed) {
			return ms;
		}
		if (primary_allowed && pc.metric_mass > 0.0) {
			const double m = pc.metric_mass;
			const double a = (pc.metric_type == 1U) ? 0.0 : std::clamp(pc.metric_spin, -0.999 * m, 0.999 * m);
			const double rh = m + std::sqrt(std::max(m * m - a * a, 0.0));
			const double isco = RaytraceCommon::kerr_isco_radius(m, a);
			const double inner = isco * static_cast<double>(std::max(pc.primary_disk.inner_radius_scale, 1.0f));
			const double outer = std::max(static_cast<double>(pc.primary_disk.outer_radius_mass_units) * m, inner * 1.05);
			const bool primary_disk_on = pc.primary_disk.enabled > 0.5f && pc.hydro_disk.model != 2U;

			ms.position_mass[0] = {0.0, 0.0, 0.0, m};
			ms.axis_spin[0] = {0.0, 0.0, 1.0, a};
			ms.frame_x_horizon[0] = {1.0, 0.0, 0.0, rh};
			ms.frame_y_equatorial[0] = {0.0, 1.0, 0.0, std::sqrt(rh * rh + a * a)};
			ms.disk_range[0] = primary_disk_on ? std::array<double, 2>{inner, outer} : std::array<double, 2>{-1.0, -1.0};
			ms.body_slot[0] = 0xFFFFFFFFU;
			ms.count = 1;
		}

		for (size_t bi = 0; bi < bodies.size() && ms.count < MultiSourceData::kMaxSources; ++bi) {
			if (bodies[bi].preset_3d != 8U) continue;
			const double mb = std::max(bodies[bi].mass, 1e-9);
			const double ab = std::clamp(bodies[bi].spin_parameter, -0.9999, 0.9999) * mb;
			const double rhb = mb + std::sqrt(std::max(mb * mb - ab * ab, 0.0));

			const double axis_len = std::sqrt(bodies[bi].spin_axis[0] * bodies[bi].spin_axis[0] + bodies[bi].spin_axis[1] * bodies[bi].spin_axis[1] + bodies[bi].spin_axis[2] * bodies[bi].spin_axis[2]);
			const std::array<double, 3> axis = (axis_len > 1e-12)
				? std::array<double, 3>{bodies[bi].spin_axis[0] / axis_len, bodies[bi].spin_axis[1] / axis_len, bodies[bi].spin_axis[2] / axis_len}
				: std::array<double, 3>{0.0, 0.0, 1.0};

			const std::array<double, 3> helper = (std::abs(axis[2]) < 0.9) ? std::array<double, 3>{0.0, 0.0, 1.0} : std::array<double, 3>{1.0, 0.0, 0.0};
			std::array<double, 3> fx{
				helper[1] * axis[2] - helper[2] * axis[1],
				helper[2] * axis[0] - helper[0] * axis[2],
				helper[0] * axis[1] - helper[1] * axis[0]
			};
			const double fx_len = std::sqrt(fx[0] * fx[0] + fx[1] * fx[1] + fx[2] * fx[2]);
			fx = {fx[0] / fx_len, fx[1] / fx_len, fx[2] / fx_len};
			const std::array<double, 3> fy{
				axis[1] * fx[2] - axis[2] * fx[1],
				axis[2] * fx[0] - axis[0] * fx[2],
				axis[0] * fx[1] - axis[1] * fx[0]
			};

			const double isco_b = RaytraceCommon::kerr_isco_radius(mb, ab);
			const double inner_b = isco_b * static_cast<double>(std::max(bodies[bi].disk.inner_radius_scale, 1.0f));
			const double outer_b = std::max(static_cast<double>(bodies[bi].disk.outer_radius_mass_units) * mb, inner_b * 1.05);

			ms.position_mass[ms.count] = {bodies[bi].position[0], bodies[bi].position[1], bodies[bi].position[2], mb};
			ms.axis_spin[ms.count] = {axis[0], axis[1], axis[2], ab};
			ms.frame_x_horizon[ms.count] = {fx[0], fx[1], fx[2], rhb};
			ms.frame_y_equatorial[ms.count] = {fy[0], fy[1], fy[2], std::sqrt(rhb * rhb + ab * ab)};
			ms.disk_range[ms.count] = (bodies[bi].disk.enabled > 0.5f) ? std::array<double, 2>{inner_b, outer_b} : std::array<double, 2>{-1.0, -1.0};
			ms.body_slot[ms.count] = static_cast<uint32_t>(bi);
			++ms.count;
		}
		return ms;
	}

	static void ks_field(const std::array<double, 3>& x, double mass, double a, double& r, double& h, std::array<double, 3>& k) noexcept {
		const double a2 = a * a;
		const double z2 = x[2] * x[2];
		const double diff = (x[0] * x[0] + x[1] * x[1] + x[2] * x[2]) - a2;
		const double r2 = std::max(0.5 * (diff + std::sqrt(diff * diff + 4.0 * a2 * z2)), 1e-24);
		r = std::sqrt(r2);
		const double den = r2 * r2 + a2 * z2;
		const double rpa = r2 + a2;
		h = mass * r2 * r / den;
		k = {(r * x[0] + a * x[1]) / rpa, (r * x[1] - a * x[0]) / rpa, x[2] / r};
	}

	static void ks_source_terms(const std::array<double, 3>& x, const std::array<double, 3>& p, double mass, double a, std::array<double, 3>& dx, std::array<double, 3>& dp) noexcept {
		double r, h;
		std::array<double, 3> k;
		ks_field(x, mass, a, r, h, k);
		const double a2 = a * a;
		const double z2 = x[2] * x[2];
		const double r2 = r * r;
		const double r3 = r2 * r;
		const double r4 = r2 * r2;
		const double den = r4 + a2 * z2;
		const double den2 = den * den;
		const double rpa = r2 + a2;
		const double inv_rpa2 = 1.0 / (rpa * rpa);
		const double s = k[0] * p[0] + k[1] * p[1] + k[2] * p[2] + 1.0;

		dx = {-2.0 * h * s * k[0], -2.0 * h * s * k[1], -2.0 * h * s * k[2]};

		const std::array<double, 3> dr{r3 * x[0] / den, r3 * x[1] / den, r * rpa * x[2] / den};
		const double bracket = 3.0 * a2 * z2 - r4;
		const std::array<double, 3> dh{
			mass * dr[0] * r2 * bracket / den2,
			mass * dr[1] * r2 * bracket / den2,
			mass * dr[2] * r2 * bracket / den2 - 2.0 * mass * a2 * r3 * x[2] / den2
		};

		const double nx = r * x[0] + a * x[1];
		const double ny = r * x[1] - a * x[0];
		std::array<double, 3> dk_dot_p;
		dk_dot_p[0] = (((dr[0] * x[0] + r) * rpa - nx * 2.0 * r * dr[0]) * inv_rpa2) * p[0]
			+ (((dr[0] * x[1] - a) * rpa - ny * 2.0 * r * dr[0]) * inv_rpa2) * p[1]
			+ (-x[2] * dr[0] / r2) * p[2];
		dk_dot_p[1] = (((dr[1] * x[0] + a) * rpa - nx * 2.0 * r * dr[1]) * inv_rpa2) * p[0]
			+ (((dr[1] * x[1] + r) * rpa - ny * 2.0 * r * dr[1]) * inv_rpa2) * p[1]
			+ (-x[2] * dr[1] / r2) * p[2];
		dk_dot_p[2] = (((dr[2] * x[0]) * rpa - nx * 2.0 * r * dr[2]) * inv_rpa2) * p[0]
			+ (((dr[2] * x[1]) * rpa - ny * 2.0 * r * dr[2]) * inv_rpa2) * p[1]
			+ ((r - x[2] * dr[2]) / r2) * p[2];

		dp = {
			dh[0] * s * s + 2.0 * h * s * dk_dot_p[0],
			dh[1] * s * s + 2.0 * h * s * dk_dot_p[1],
			dh[2] * s * s + 2.0 * h * s * dk_dot_p[2]
		};
	}

	static void ms_rhs(const MultiSourceData& ms, const std::array<double, 3>& x, const std::array<double, 3>& p, std::array<double, 3>& dx, std::array<double, 3>& dp) noexcept {
		dx = p;
		dp = {0.0, 0.0, 0.0};
		for (size_t i = 0; i < ms.count; ++i) {
			const std::array<double, 3> local_x = ms.to_local(i, {x[0] - ms.position_mass[i][0], x[1] - ms.position_mass[i][1], x[2] - ms.position_mass[i][2]});
			const std::array<double, 3> local_p = ms.to_local(i, p);
			std::array<double, 3> local_dx, local_dp;
			ks_source_terms(local_x, local_p, ms.position_mass[i][3], ms.axis_spin[i][3], local_dx, local_dp);
			const std::array<double, 3> world_dx = ms.to_world(i, local_dx);
			const std::array<double, 3> world_dp = ms.to_world(i, local_dp);
			dx[0] += world_dx[0]; dx[1] += world_dx[1]; dx[2] += world_dx[2];
			dp[0] += world_dp[0]; dp[1] += world_dp[1]; dp[2] += world_dp[2];
		}
	}

	static void ms_rk4_step(const MultiSourceData& ms, std::array<double, 3>& x, std::array<double, 3>& p, double dt) noexcept {
		std::array<double, 3> k1x, k1p, k2x, k2p, k3x, k3p, k4x, k4p;
		ms_rhs(ms, x, p, k1x, k1p);
		ms_rhs(ms, {x[0] + 0.5 * dt * k1x[0], x[1] + 0.5 * dt * k1x[1], x[2] + 0.5 * dt * k1x[2]}, {p[0] + 0.5 * dt * k1p[0], p[1] + 0.5 * dt * k1p[1], p[2] + 0.5 * dt * k1p[2]}, k2x, k2p);
		ms_rhs(ms, {x[0] + 0.5 * dt * k2x[0], x[1] + 0.5 * dt * k2x[1], x[2] + 0.5 * dt * k2x[2]}, {p[0] + 0.5 * dt * k2p[0], p[1] + 0.5 * dt * k2p[1], p[2] + 0.5 * dt * k2p[2]}, k3x, k3p);
		ms_rhs(ms, {x[0] + dt * k3x[0], x[1] + dt * k3x[1], x[2] + dt * k3x[2]}, {p[0] + dt * k3p[0], p[1] + dt * k3p[1], p[2] + dt * k3p[2]}, k4x, k4p);
		const double sixth = dt / 6.0;
		for (int i = 0; i < 3; ++i) {
			x[i] += sixth * (k1x[i] + 2.0 * k2x[i] + 2.0 * k3x[i] + k4x[i]);
			p[i] += sixth * (k1p[i] + 2.0 * k2p[i] + 2.0 * k3p[i] + k4p[i]);
		}
	}

	[[nodiscard]] static double ms_metric_dot(
		const std::array<double, MultiSourceData::kMaxSources>& pot,
		const std::array<std::array<double, 3>, MultiSourceData::kMaxSources>& dir,
		size_t count,
		const std::array<double, 4>& a,
		const std::array<double, 4>& b
	) noexcept {
		double value = -a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
		for (size_t i = 0; i < count; ++i) {
			const double la = a[0] + dir[i][0] * a[1] + dir[i][1] * a[2] + dir[i][2] * a[3];
			const double lb = b[0] + dir[i][0] * b[1] + dir[i][1] * b[2] + dir[i][2] * b[3];
			value += 2.0 * pot[i] * la * lb;
		}
		return value;
	}

	[[nodiscard]] static std::array<double, 4> ms_lift(
		const std::array<double, MultiSourceData::kMaxSources>& pot,
		const std::array<std::array<double, 3>, MultiSourceData::kMaxSources>& dir,
		size_t count,
		const std::array<double, 3>& v,
		double inverse_lapse_sq
	) noexcept {
		double shift = 0.0;
		for (size_t i = 0; i < count; ++i) {
			shift += pot[i] * (dir[i][0] * v[0] + dir[i][1] * v[1] + dir[i][2] * v[2]);
		}
		return {2.0 * shift * inverse_lapse_sq, v[0], v[1], v[2]};
	}

	[[nodiscard]] static std::array<double, 3> ms_initial_momentum(const MultiSourceData& ms, const std::array<double, 3>& x, const std::array<double, 3>& outward) noexcept {
		std::array<double, MultiSourceData::kMaxSources> potential_cache{};
		std::array<std::array<double, 3>, MultiSourceData::kMaxSources> direction_cache{};
		double potential_sum = 0.0;
		for (size_t i = 0; i < ms.count; ++i) {
			double r, h;
			std::array<double, 3> k;
			const std::array<double, 3> local_x = ms.to_local(i, {x[0] - ms.position_mass[i][0], x[1] - ms.position_mass[i][1], x[2] - ms.position_mass[i][2]});
			ks_field(local_x, ms.position_mass[i][3], ms.axis_spin[i][3], r, h, k);
			potential_cache[i] = h;
			direction_cache[i] = ms.to_world(i, k);
			potential_sum += h;
		}
		const double inverse_lapse_sq = 1.0 / std::max(1.0 - 2.0 * potential_sum, 1e-6);
		const double u0 = std::sqrt(inverse_lapse_sq);
		auto e1 = ms_lift(potential_cache, direction_cache, ms.count, {1.0, 0.0, 0.0}, inverse_lapse_sq);
		auto e2 = ms_lift(potential_cache, direction_cache, ms.count, {0.0, 1.0, 0.0}, inverse_lapse_sq);
		auto e3 = ms_lift(potential_cache, direction_cache, ms.count, {0.0, 0.0, 1.0}, inverse_lapse_sq);

		const double e1_norm = std::sqrt(std::max(ms_metric_dot(potential_cache, direction_cache, ms.count, e1, e1), 1e-30));
		for (int j = 0; j < 4; ++j) e1[j] /= e1_norm;

		const double e2_dot_e1 = ms_metric_dot(potential_cache, direction_cache, ms.count, e2, e1);
		for (int j = 0; j < 4; ++j) e2[j] -= e2_dot_e1 * e1[j];
		const double e2_norm = std::sqrt(std::max(ms_metric_dot(potential_cache, direction_cache, ms.count, e2, e2), 1e-30));
		for (int j = 0; j < 4; ++j) e2[j] /= e2_norm;

		const double e3_dot_e1 = ms_metric_dot(potential_cache, direction_cache, ms.count, e3, e1);
		const double e3_dot_e2 = ms_metric_dot(potential_cache, direction_cache, ms.count, e3, e2);
		for (int j = 0; j < 4; ++j) e3[j] -= e3_dot_e1 * e1[j] + e3_dot_e2 * e2[j];
		const double e3_norm = std::sqrt(std::max(ms_metric_dot(potential_cache, direction_cache, ms.count, e3, e3), 1e-30));
		for (int j = 0; j < 4; ++j) e3[j] /= e3_norm;

		const std::array<double, 4> v = {
			u0 - outward[0] * e1[0] - outward[1] * e2[0] - outward[2] * e3[0],
			-outward[0] * e1[1] - outward[1] * e2[1] - outward[2] * e3[1],
			-outward[0] * e1[2] - outward[1] * e2[2] - outward[2] * e3[2],
			-outward[0] * e1[3] - outward[1] * e2[3] - outward[2] * e3[3]
		};

		std::array<double, 3> momentum = {v[1], v[2], v[3]};
		double time_component = -v[0];
		for (size_t i = 0; i < ms.count; ++i) {
			const double lv = v[0] + direction_cache[i][0] * v[1] + direction_cache[i][1] * v[2] + direction_cache[i][2] * v[3];
			time_component += 2.0 * potential_cache[i] * lv;
			momentum[0] += 2.0 * potential_cache[i] * lv * direction_cache[i][0];
			momentum[1] += 2.0 * potential_cache[i] * lv * direction_cache[i][1];
			momentum[2] += 2.0 * potential_cache[i] * lv * direction_cache[i][2];
		}
		const double inv_pt = 1.0 / std::max(-time_component, 1e-12);
		return {momentum[0] * inv_pt, momentum[1] * inv_pt, momentum[2] * inv_pt};
	}

	[[nodiscard]] static bool ms_inside_horizon(const MultiSourceData& ms, const std::array<double, 3>& x) noexcept {
		for (size_t i = 0; i < ms.count; ++i) {
			const auto l = ms.to_local(i, {x[0] - ms.position_mass[i][0], x[1] - ms.position_mass[i][1], x[2] - ms.position_mass[i][2]});
			const double a = ms.axis_spin[i][3];
			const double a2 = a * a;
			const double diff = (l[0] * l[0] + l[1] * l[1] + l[2] * l[2]) - a2;
			const double r2 = std::max(0.5 * (diff + std::sqrt(diff * diff + 4.0 * a2 * l[2] * l[2])), 1e-24);
			const double r = std::sqrt(r2);
			const double rh = ms.frame_x_horizon[i][3];
			if (r <= rh * 1.0001 || (r2 - 2.0 * ms.position_mass[i][3] * r + a2) <= 0.0) return true;
		}
		return false;
	}

	static bool ms_horizon_entry(const MultiSourceData& ms, size_t i, const std::array<double, 3>& from, const std::array<double, 3>& to, double& t) noexcept {
		t = 2.0;
		const double inverse_eq = 1.0 / std::max(ms.frame_y_equatorial[i][3] * 1.0001, 1e-12);
		const double inverse_pol = 1.0 / std::max(ms.frame_x_horizon[i][3] * 1.0001, 1e-12);
		const auto ls = ms.to_local(i, {from[0] - ms.position_mass[i][0], from[1] - ms.position_mass[i][1], from[2] - ms.position_mass[i][2]});
		const auto le = ms.to_local(i, {to[0] - ms.position_mass[i][0], to[1] - ms.position_mass[i][1], to[2] - ms.position_mass[i][2]});
		const std::array<double, 3> s{ls[0] * inverse_eq, ls[1] * inverse_eq, ls[2] * inverse_pol};
		const std::array<double, 3> e{le[0] * inverse_eq, le[1] * inverse_eq, le[2] * inverse_pol};
		const std::array<double, 3> d{e[0] - s[0], e[1] - s[1], e[2] - s[2]};
		const double c = s[0] * s[0] + s[1] * s[1] + s[2] * s[2] - 1.0;
		if (c <= 0.0) { t = 0.0; return true; }
		const double qa = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
		if (qa <= 1e-30) {
			if (e[0] * e[0] + e[1] * e[1] + e[2] * e[2] <= 1.0) {
				t = 0.5;
				return true;
			}
			return false;
		}
		const double qb = 2.0 * (s[0] * d[0] + s[1] * d[1] + s[2] * d[2]);
		const double discriminant = qb * qb - 4.0 * qa * c;
		if (discriminant >= 0.0) {
			const double sqrt_disc = std::sqrt(discriminant);
			const double t1 = (-qb - sqrt_disc) / (2.0 * qa);
			const double t2 = (-qb + sqrt_disc) / (2.0 * qa);
			if (t1 >= 0.0 && t1 <= 1.0) { t = t1; return true; }
			if (t2 >= 0.0 && t2 <= 1.0) { t = t2; return true; }
		}
		if (e[0] * e[0] + e[1] * e[1] + e[2] * e[2] <= 1.0) {
			t = std::clamp(-qb / (2.0 * qa), 0.0, 1.0);
			return true;
		}
		return false;
	}

	static bool ms_disk_crossing(const MultiSourceData& ms, size_t i, const std::array<double, 3>& from, const std::array<double, 3>& to, const std::array<double, 3>& p_from, const std::array<double, 3>& p_to, double& t, double& radius, double& azimuth, double& lz) noexcept {
		t = 2.0; radius = 0.0; azimuth = 0.0; lz = 0.0;
		const double inner = ms.disk_range[i][0];
		const double outer = ms.disk_range[i][1];
		if (inner < 0.0) return false;
		const auto ls = ms.to_local(i, {from[0] - ms.position_mass[i][0], from[1] - ms.position_mass[i][1], from[2] - ms.position_mass[i][2]});
		const auto le = ms.to_local(i, {to[0] - ms.position_mass[i][0], to[1] - ms.position_mass[i][1], to[2] - ms.position_mass[i][2]});
		const double dz = le[2] - ls[2];
		if (ls[2] * le[2] > 0.0 || std::abs(dz) <= 1e-15) return false;
		const double s_ratio = std::clamp(std::abs(ls[2]) / std::abs(dz), 0.0, 1.0);
		const std::array<double, 3> c{ls[0] + s_ratio * (le[0] - ls[0]), ls[1] + s_ratio * (le[1] - ls[1]), ls[2] + s_ratio * (le[2] - ls[2])};
		const double spin = ms.axis_spin[i][3];
		const double r = std::sqrt(std::max(c[0] * c[0] + c[1] * c[1] - spin * spin, 0.0));
		if (r < inner || r > outer || r <= ms.frame_x_horizon[i][3] * 1.02) return false;
		const auto pl = ms.to_local(i, {p_from[0] + s_ratio * (p_to[0] - p_from[0]), p_from[1] + s_ratio * (p_to[1] - p_from[1]), p_from[2] + s_ratio * (p_to[2] - p_from[2])});
		t = s_ratio;
		radius = r;
		azimuth = std::atan2(c[1], c[0]) - std::atan2(spin, r);
		const double pl_mag = std::sqrt(pl[0] * pl[0] + pl[1] * pl[1] + pl[2] * pl[2]);
		lz = (c[0] * pl[1] - c[1] * pl[0]) / std::max(pl_mag, 1e-30);
		return true;
	}

	[[nodiscard]] static GpuPixelOutput trace_multi_source(
		const MultiSourceData& ms,
		const std::array<double, 3>& ray_dir,
		double r_obs, double theta_obs, double phi_obs,
		const GpuCameraPushConstants& params,
		const GpuDiskProfile& disk_profile,
		std::span<const GpuBodyData> bodies,
		std::span<const uint32_t> body_candidates
	) noexcept {
		const std::array<double, 3> origin = RaytraceCommon::spherical_to_cartesian(std::max(r_obs, 1.0e-6), theta_obs, phi_obs);
		std::array<double, 3> x = origin;
		std::array<double, 3> accum = {0.0, 0.0, 0.0};
		double throughput = 1.0;
		uint32_t status = 0;
		uint32_t iters = 0;
		double redshift = 1.0;
		bool escaped = false;

		if (ms_inside_horizon(ms, x)) {
			return GpuPixelOutput{
				.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 1.0f,
				.redshift = 0.0f, .affine_parameter = 0.0f,
				.status_flags = 1u, .iterations_used = 0u
			};
		}

		std::array<double, 3> p = ms_initial_momentum(ms, x, ray_dir);
		const bool has_primary_source = (ms.count > 0 && ms.body_slot[0] == 0xFFFFFFFFU);
		const bool bodies_traced = ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty();
		const bool dark_matter_enabled = DarkMatter::DarkMatterLensing::is_active(params.dark_matter);
		const bool torus_enabled = has_primary_source && (disk_profile.enabled > 0.5f) && RaytraceCommon::uses_fishbone_moncrief_disk(params);
		const bool jet_enabled = has_primary_source && (params.jet.enabled > 0.5f);
		const double primary_mass = has_primary_source ? ms.position_mass[0][3] : 0.0;
		const double primary_spin = has_primary_source ? ms.axis_spin[0][3] : 0.0;
		const double primary_isco = has_primary_source ? RaytraceCommon::kerr_isco_radius(primary_mass, primary_spin) : 0.0;
		const double primary_disk_inner = primary_isco * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double primary_disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * primary_mass, primary_disk_inner * 1.05);
		const double angular_pixel_size = params.field_of_view_rad / std::max(static_cast<double>(params.screen_width), 1.0);
		std::array<double, MultiSourceData::kMaxSources> c_rad{};
		std::array<double, MultiSourceData::kMaxSources> c_az{};
		std::array<double, MultiSourceData::kMaxSources> c_lz{};

		for (uint32_t step = 0; step < params.max_integration_steps && throughput > 0.01; ++step) {
			iters = step + 1;
			if (std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]) >= params.escape_radius) {
				escaped = true;
				break;
			}
			if (ms_inside_horizon(ms, x)) {
				status |= 1u;
				throughput = 0.0;
				break;
			}

			double scale = 1.0e30;
			double far_blend = 1.0;
			for (size_t i = 0; i < ms.count; ++i) {
				const double rh_i = ms.frame_x_horizon[i][3];
				const auto l = ms.to_local(i, {x[0] - ms.position_mass[i][0], x[1] - ms.position_mass[i][1], x[2] - ms.position_mass[i][2]});
				const double a = ms.axis_spin[i][3];
				const double a2 = a * a;
				const double diff = (l[0] * l[0] + l[1] * l[1] + l[2] * l[2]) - a2;
				const double r2 = std::max(0.5 * (diff + std::sqrt(diff * diff + 4.0 * a2 * l[2] * l[2])), 1e-24);
				const double r = std::sqrt(r2);
				const double r_dist = std::max(r - rh_i, 0.005 * ms.position_mass[i][3]);
				scale = std::min(scale, std::sqrt(r * r_dist));
				scale = std::min(scale, std::max(0.35 * r_dist, params.min_step_size));
				far_blend = std::min(far_blend, std::clamp((r - 20.0 * rh_i) / std::max(80.0 * rh_i, 1e-9), 0.0, 1.0));
			}
			const double far_factor = 1.0 + (params.far_field_step_scale - 1.0) * far_blend;
			double dt_mag = std::clamp(params.step_size_factor * scale * far_factor, params.min_step_size, params.max_step_size * far_factor);
			if (dark_matter_enabled) {
				dt_mag = std::min(dt_mag, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, x));
			}
			const double dt = -dt_mag;

			const std::array<double, 3> x_prev = x;
			const std::array<double, 3> p_prev = p;
			ms_rk4_step(ms, x, p, dt);

			if (!std::isfinite(x[0]) || !std::isfinite(x[1]) || !std::isfinite(x[2]) || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) {
				status |= 1u;
				throughput = 0.0;
				break;
			}

			if (dark_matter_enabled) {
				const std::array<double, 3> middle{0.5 * (x_prev[0] + x[0]), 0.5 * (x_prev[1] + x[1]), 0.5 * (x_prev[2] + x[2])};
				p = DarkMatter::DarkMatterLensing::kick(params.dark_matter, middle, p, dt);
				RaytraceCommon::accumulate_dark_matter_emission(params, x_prev, x, accum[0], accum[1], accum[2], throughput);
			}

			const std::array<double, 3> segment = {x[0] - x_prev[0], x[1] - x_prev[1], x[2] - x_prev[2]};
			const double segment_length = std::sqrt(segment[0] * segment[0] + segment[1] * segment[1] + segment[2] * segment[2]);
			if (segment_length <= 1.0e-14) continue;

			double absorb_t = 2.0;
			std::array<double, MultiSourceData::kMaxSources> crossing_t{};
			for (size_t i = 0; i < ms.count; ++i) {
				double horizon_t = 2.0;
				if (ms_horizon_entry(ms, i, x_prev, x, horizon_t)) {
					absorb_t = std::min(absorb_t, horizon_t);
				}
				double crossing_param = 0.0, crossing_radius = 0.0, crossing_azimuth = 0.0, crossing_lz = 0.0;
				if (ms_disk_crossing(ms, i, x_prev, x, p_prev, p, crossing_param, crossing_radius, crossing_azimuth, crossing_lz)) {
					crossing_t[i] = crossing_param;
					c_rad[i] = crossing_radius;
					c_az[i] = crossing_azimuth;
					c_lz[i] = crossing_lz;
				} else {
					crossing_t[i] = -1.0;
				}
			}

			double body_t = 2.0;
			std::array<float, 3> body_color = {0.0f, 0.0f, 0.0f};
			if (bodies_traced) {
				const std::array<double, 3> seg_dir{segment[0] / segment_length, segment[1] / segment_length, segment[2] / segment_length};
				const auto seg_hit = BodyRaytracer::evaluate_3d_bodies(x_prev, seg_dir, bodies, params, body_candidates, segment_length + 1e-6);
				if (seg_hit.atmosphere_limb[3] < 0.9999f) {
					accum[0] += throughput * static_cast<double>(seg_hit.atmosphere_limb[0]);
					accum[1] += throughput * static_cast<double>(seg_hit.atmosphere_limb[1]);
					accum[2] += throughput * static_cast<double>(seg_hit.atmosphere_limb[2]);
					throughput *= static_cast<double>(seg_hit.atmosphere_limb[3]);
				}
				if (seg_hit.hit) {
					body_t = seg_hit.t_hit / segment_length;
					body_color = {seg_hit.color.r, seg_hit.color.g, seg_hit.color.b};
				} else if (seg_hit.dir_refracted) {
					p = RaytraceCommon::rotate_between_unit_dirs(p, seg_dir, seg_hit.refracted_dir);
				}
			}

			const double limit_t = std::min(absorb_t, body_t);
			const double clip_t = std::min(limit_t, 1.0);
			if (clip_t > 0.0 && (torus_enabled || jet_enabled)) {
				const std::array<double, 3> x_clipped = (clip_t < 1.0)
					? std::array<double, 3>{x_prev[0] + clip_t * segment[0], x_prev[1] + clip_t * segment[1], x_prev[2] + clip_t * segment[2]}
					: x;
				if (torus_enabled) {
					const double torus_ratio = x_prev[0] * p_prev[1] - x_prev[1] * p_prev[0];
					RaytraceCommon::accumulate_fishbone_moncrief_segment(
						params, disk_profile, primary_mass, primary_spin, primary_disk_inner, primary_disk_outer,
						x_prev, x_clipped, torus_ratio,
						accum[0], accum[1], accum[2], throughput, redshift, status
					);
				}
				if (jet_enabled && throughput > 0.01) {
					RaytraceCommon::accumulate_jet_segment(params, x_prev, x_clipped, accum[0], accum[1], accum[2], throughput, status);
				}
			}

			for (size_t pass = 0; pass < ms.count && throughput > 0.01; ++pass) {
				size_t pick = MultiSourceData::kMaxSources;
				double best = limit_t;
				for (size_t i = 0; i < ms.count; ++i) {
					if (crossing_t[i] >= 0.0 && crossing_t[i] < best) {
						best = crossing_t[i];
						pick = i;
					}
				}
				if (pick == MultiSourceData::kMaxSources) break;
				crossing_t[pick] = -1.0;

				const double r_c = c_rad[pick];
				const double az_c = c_az[pick];
				const double lz_c = c_lz[pick];

				const double m_b = ms.position_mass[pick][3];
				const double a_b = ms.axis_spin[pick][3];
				const double inner_b = ms.disk_range[pick][0];
				const double outer_b = ms.disk_range[pick][1];
				const double g_doppler = AccretionDiskModel::redshift_at(m_b, a_b, r_c, lz_c);
				const double dx_o = origin[0] - ms.position_mass[pick][0];
				const double dy_o = origin[1] - ms.position_mass[pick][1];
				const double dz_o = origin[2] - ms.position_mass[pick][2];
				const double view_distance = std::max(std::sqrt(dx_o * dx_o + dy_o * dy_o + dz_o * dz_o), 1.0e-9);
				const double detail = std::clamp((2.0 * ms.frame_x_horizon[pick][3] / view_distance) / std::max(angular_pixel_size * 24.0, 1.0e-9), 0.0, 1.0);

				if (ms.body_slot[pick] == 0xFFFFFFFFU) {
					RaytraceCommon::accumulate_thin_disk_crossing(
						params, disk_profile, m_b, a_b, inner_b, outer_b,
						r_c, az_c, lz_c, detail,
						accum[0], accum[1], accum[2], throughput, redshift, status
					);
				} else {
					DiskSurfacePoint dsp{
						.mass = m_b, .spin = a_b, .inner_radius = inner_b, .outer_radius = outer_b,
						.radius = r_c, .azimuth = az_c, .redshift = g_doppler,
						.time = params.time, .detail_scale = detail
					};
					redshift = g_doppler;
					status |= 4u;
					const auto shaded = AccretionDiskModel::shade(bodies[ms.body_slot[pick]].disk, dsp);
					accum[0] += throughput * static_cast<double>(shaded.radiance[0]);
					accum[1] += throughput * static_cast<double>(shaded.radiance[1]);
					accum[2] += throughput * static_cast<double>(shaded.radiance[2]);
					throughput *= (1.0 - shaded.opacity);
				}
			}

			if (throughput > 0.01 && body_t <= absorb_t && body_t <= 1.0) {
				accum[0] += throughput * static_cast<double>(body_color[0]);
				accum[1] += throughput * static_cast<double>(body_color[1]);
				accum[2] += throughput * static_cast<double>(body_color[2]);
				status |= 16u;
				throughput = 0.0;
				break;
			}
			if (absorb_t <= 1.0) {
				status |= 1u;
				throughput = 0.0;
				break;
			}
		}

		if (!escaped && (status & 1u) == 0u && throughput > 0.01) {
			for (size_t i = 0; i < ms.count; ++i) {
				const double dx = x[0] - ms.position_mass[i][0];
				const double dy = x[1] - ms.position_mass[i][1];
				const double dz = x[2] - ms.position_mass[i][2];
				if (std::sqrt(dx * dx + dy * dy + dz * dz) < 6.0 * ms.position_mass[i][3]) {
					throughput = 0.0;
				}
			}
		}

		if (escaped || throughput > 0.01) {
			std::array<double, 3> flow, unused_momentum;
			ms_rhs(ms, x, p, flow, unused_momentum);
			const double flow_len = std::sqrt(flow[0] * flow[0] + flow[1] * flow[1] + flow[2] * flow[2]);
			const std::array<double, 3> dir_out = (flow_len > 1e-12)
				? std::array<double, 3>{-flow[0] / flow_len, -flow[1] / flow_len, -flow[2] / flow_len}
				: std::array<double, 3>{0.0, 0.0, -1.0};

			bool exit_body_hit = false;
			std::array<double, 3> sky_exit_dir = dir_out;
			if (bodies_traced) {
				const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(x, dir_out, bodies, params, body_candidates);
				if (exit_hit.atmosphere_limb[3] < 0.9999f) {
					accum[0] += throughput * static_cast<double>(exit_hit.atmosphere_limb[0]);
					accum[1] += throughput * static_cast<double>(exit_hit.atmosphere_limb[1]);
					accum[2] += throughput * static_cast<double>(exit_hit.atmosphere_limb[2]);
					throughput *= static_cast<double>(exit_hit.atmosphere_limb[3]);
				}
				if (exit_hit.dir_refracted) {
					sky_exit_dir = exit_hit.refracted_dir;
				}
				if (exit_hit.hit) {
					accum[0] += throughput * static_cast<double>(exit_hit.color.r);
					accum[1] += throughput * static_cast<double>(exit_hit.color.g);
					accum[2] += throughput * static_cast<double>(exit_hit.color.b);
					status |= 16u;
					exit_body_hit = true;
				}
			}
			if (!exit_body_hit) {
				const auto sky_rgb = RaytraceCommon::compute_sky_radiance(sky_exit_dir[0], sky_exit_dir[1], sky_exit_dir[2], params);
				accum[0] += throughput * static_cast<double>(sky_rgb[0]);
				accum[1] += throughput * static_cast<double>(sky_rgb[1]);
				accum[2] += throughput * static_cast<double>(sky_rgb[2]);
				status |= 2u;
			}
		}

		const auto mapped = ColorTonemapping::apply_tonemapping(accum, params.tonemapping_mode, params.camera_exposure);
		return GpuPixelOutput{
			.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f,
			.redshift = static_cast<float>(redshift), .affine_parameter = static_cast<float>(iters * 0.05),
			.status_flags = status, .iterations_used = iters
		};
	}
};

}
