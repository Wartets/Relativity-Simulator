#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)

rvec3 schwarzschild_null_accel(rvec3 pos, real_t angular_momentum_sq, real_t rs) {
#ifdef RELATIVISTIC_FP32
	real_t r2 = max(dot(pos, pos), 1e-12);
#else
	real_t r2 = max(dot(pos, pos), 1e-30);
#endif
	real_t inv_r2 = 1.0 / r2;
	real_t r = sqrt(r2);
	return pos * (-1.5 * rs * (angular_momentum_sq * inv_r2) * inv_r2 / r);
}

void schwarzschild_null_step(inout real_t ray_r, inout real_t ray_th, inout real_t ray_phi, inout real_t ray_pr, inout real_t ray_pth, inout real_t ray_pphi, real_t dt, real_t rs) {
	rvec2 sc_th = R_SINCOS(ray_th);
	real_t phi_reduced = ray_phi - R_TWO_PI * floor((ray_phi + R_PI) / R_TWO_PI);
	rvec2 sc_ph = R_SINCOS(phi_reduced);
	real_t sin_t = sc_th.x;
	real_t cos_t = sc_th.y;
	real_t sin_p = sc_ph.x;
	real_t cos_p = sc_ph.y;

	rvec3 pos = ray_r * rvec3(sin_t * cos_p, sin_t * sin_p, cos_t);
	rvec3 vel = rvec3(
		ray_pr * sin_t * cos_p + ray_r * ray_pth * cos_t * cos_p - ray_r * sin_t * ray_pphi * sin_p,
		ray_pr * sin_t * sin_p + ray_r * ray_pth * cos_t * sin_p + ray_r * sin_t * ray_pphi * cos_p,
		ray_pr * cos_t - ray_r * ray_pth * sin_t
	);

	rvec3 angular = cross(pos, vel);
	real_t h2 = dot(angular, angular);
	real_t half_dt = 0.5 * dt;

	rvec3 k1x = vel;
	rvec3 k1v = schwarzschild_null_accel(pos, h2, rs);
	rvec3 p1 = pos + half_dt * k1x;
	rvec3 v1 = vel + half_dt * k1v;
	rvec3 k2x = v1;
	rvec3 k2v = schwarzschild_null_accel(p1, h2, rs);
	rvec3 p2 = pos + half_dt * k2x;
	rvec3 v2 = vel + half_dt * k2v;
	rvec3 k3x = v2;
	rvec3 k3v = schwarzschild_null_accel(p2, h2, rs);
	rvec3 p3 = pos + dt * k3x;
	rvec3 v3 = vel + dt * k3v;
	rvec3 k4x = v3;
	rvec3 k4v = schwarzschild_null_accel(p3, h2, rs);

	real_t sixth = dt / 6.0;
	pos += sixth * (k1x + 2.0 * k2x + 2.0 * k3x + k4x);
	vel += sixth * (k1v + 2.0 * k2v + 2.0 * k3v + k4v);

	real_t rho2 = pos.x * pos.x + pos.y * pos.y;
	real_t rho = sqrt(rho2);
	real_t r_new = sqrt(rho2 + pos.z * pos.z);
#ifdef RELATIVISTIC_FP32
	if (r_new < 1e-12) {
#else
	if (r_new < 1e-30) {
#endif
		return;
	}

	ray_r = r_new;
	ray_th = R_ATAN2(rho, pos.z);
	ray_pr = dot(pos, vel) / r_new;
	if (rho > R_RHO_POLE_EPS * r_new) {
		real_t phi_new = R_ATAN2(pos.y, pos.x);
		real_t delta = phi_new - ray_phi;
		delta -= R_TWO_PI * floor(delta / R_TWO_PI + 0.5);
		ray_phi += delta;
		ray_pth = (pos.z * (pos.x * vel.x + pos.y * vel.y) - rho2 * vel.z) / (r_new * r_new * rho);
		ray_pphi = (pos.x * vel.y - pos.y * vel.x) / rho2;
	} else {
		real_t lateral_speed = sqrt(vel.x * vel.x + vel.y * vel.y);
		if (lateral_speed > 0.0) {
			real_t phi_new = R_ATAN2(vel.y, vel.x);
			real_t delta = phi_new - ray_phi;
			delta -= R_TWO_PI * floor(delta / R_TWO_PI + 0.5);
			ray_phi += delta;
		}
		ray_pth = ((pos.z >= 0.0) ? lateral_speed : -lateral_speed) / r_new;
		ray_pphi = 0.0;
	}
}

bool attempt_analytic_space_skip(inout real_t ray_r, inout real_t ray_th, inout real_t ray_phi, inout real_t ray_pr, inout real_t ray_pth, inout real_t ray_pphi, real_t space_skip_radius, real_t escape_radius, real_t mass) {
	if (ray_r <= space_skip_radius) {
		return false;
	}

	rvec2 sincos_th = R_SINCOS(ray_th);
	rvec2 sincos_ph = R_SINCOS(ray_phi);
	real_t sin_t = sincos_th.x;
	real_t cos_t = sincos_th.y;
	real_t sin_p = sincos_ph.x;
	real_t cos_p = sincos_ph.y;

	real_t px = ray_r * sin_t * cos_p;
	real_t py = ray_r * sin_t * sin_p;
	real_t pz = ray_r * cos_t;

	real_t local_radial = ray_pr / sqrt(max(1.0 - 2.0 * mass / ray_r, 1e-6));
	real_t dx = -(local_radial * sin_t * cos_p + ray_r * ray_pth * cos_t * cos_p - ray_r * sin_t * ray_pphi * sin_p);
	real_t dy = -(local_radial * sin_t * sin_p + ray_r * ray_pth * cos_t * sin_p + ray_r * sin_t * ray_pphi * cos_p);
	real_t dz = -(local_radial * cos_t - ray_r * ray_pth * sin_t);

	real_t dir_norm_sq = dx * dx + dy * dy + dz * dz;
	if (dir_norm_sq <= 1e-30) {
		return false;
	}

	real_t cross_x = py * dz - pz * dy;
	real_t cross_y = pz * dx - px * dz;
	real_t cross_z = px * dy - py * dx;
	real_t cross_norm = sqrt(cross_x * cross_x + cross_y * cross_y + cross_z * cross_z);
	real_t dir_norm_for_impact = sqrt(dir_norm_sq);
	real_t impact_parameter_relative = (dir_norm_for_impact > 1e-30) ? (cross_norm / dir_norm_for_impact) : 0.0;
	if (impact_parameter_relative > mass * 0.05 && mass > 0.0) {
		real_t impact_parameter = max(impact_parameter_relative, mass * 1e-6);
		real_t deflection = min((4.0 * mass / impact_parameter) * (1.0 + real_t(15.0 * 3.14159265358979323846 / 16.0) * (mass / impact_parameter)), real_t(0.6));
		real_t nx = cross_x / cross_norm;
		real_t ny = cross_y / cross_norm;
		real_t nz = cross_z / cross_norm;
		real_t wx = ny * dz - nz * dy;
		real_t wy = nz * dx - nx * dz;
		real_t wz = nx * dy - ny * dx;
		rvec2 sc_a = R_SINCOS(deflection);
		real_t rdx = dx * sc_a.y + wx * sc_a.x;
		real_t rdy = dy * sc_a.y + wy * sc_a.x;
		real_t rdz = dz * sc_a.y + wz * sc_a.x;
		dx = rdx;
		dy = rdy;
		dz = rdz;
	}

	real_t p_dot_d = px * dx + py * dy + pz * dz;
	real_t p_dot_p = px * px + py * py + pz * pz;

	real_t t_skip = -1.0;
	{
		real_t c_coeff = p_dot_p - space_skip_radius * space_skip_radius;
		real_t b_coeff = 2.0 * p_dot_d;
		real_t discr = b_coeff * b_coeff - 4.0 * dir_norm_sq * c_coeff;
		if (discr >= 0.0) {
			real_t sqrt_discr = sqrt(discr);
			real_t q_root = (b_coeff < 0.0) ? (-0.5 * (b_coeff - sqrt_discr)) : (-0.5 * (b_coeff + sqrt_discr));
			real_t t1 = (abs(q_root) > 1e-30) ? (c_coeff / q_root) : ((-b_coeff - sqrt_discr) / (2.0 * dir_norm_sq));
			real_t t2 = q_root / dir_norm_sq;
			if (t1 > 1e-9) t_skip = t1;
			if (t2 > 1e-9 && (t_skip < 0.0 || t2 < t_skip)) t_skip = t2;
		}
	}

	real_t t_escape = -1.0;
	{
		real_t c_coeff = p_dot_p - escape_radius * escape_radius;
		real_t b_coeff = 2.0 * p_dot_d;
		real_t discr = b_coeff * b_coeff - 4.0 * dir_norm_sq * c_coeff;
		if (discr >= 0.0) {
			real_t sqrt_discr = sqrt(discr);
			real_t q_root = (b_coeff < 0.0) ? (-0.5 * (b_coeff - sqrt_discr)) : (-0.5 * (b_coeff + sqrt_discr));
			real_t t1 = (abs(q_root) > 1e-30) ? (c_coeff / q_root) : ((-b_coeff - sqrt_discr) / (2.0 * dir_norm_sq));
			real_t t2 = q_root / dir_norm_sq;
			if (t1 > 1e-9) t_escape = t1;
			if (t2 > 1e-9 && (t_escape < 0.0 || t2 < t_escape)) t_escape = t2;
		}
	}

	real_t t_leap;
	if (t_skip > 0.0 && t_escape > 0.0) {
		t_leap = min(t_skip, t_escape);
	} else if (t_skip > 0.0) {
		t_leap = t_skip;
	} else if (t_escape > 0.0) {
		t_leap = t_escape;
	} else {
		return false;
	}

	if (t_leap <= 1e-6) {
		return false;
	}

	real_t new_px = px + t_leap * dx;
	real_t new_py = py + t_leap * dy;
	real_t new_pz = pz + t_leap * dz;

	real_t new_r = sqrt(new_px * new_px + new_py * new_py + new_pz * new_pz);
	if (new_r <= 1e-9) {
		return false;
	}

	real_t new_cos_theta_f = clamp(new_pz / new_r, -1.0, 1.0);
	real_t new_theta = R_ACOS(new_cos_theta_f);
	real_t new_phi = R_ATAN2(new_py, new_px);

	rvec2 sincos_new_th = R_SINCOS(new_theta);
	real_t new_sin_t = sincos_new_th.x;
	real_t safe_sin_t = (abs(new_sin_t) > 1e-9) ? new_sin_t : ((new_sin_t >= 0.0) ? 1e-9 : -1e-9);

	real_t new_local_f = max(1.0 - 2.0 * mass / new_r, 1e-6);
	real_t inv_dir_len = 1.0 / sqrt(dir_norm_sq);
	real_t travel_x = dx * inv_dir_len;
	real_t travel_y = dy * inv_dir_len;
	real_t travel_z = dz * inv_dir_len;
	real_t travel_radial = (new_px * travel_x + new_py * travel_y + new_pz * travel_z) / new_r;
	real_t inv_sqrt_new_f = 1.0 / sqrt(new_local_f);
	real_t new_pr = -travel_radial;
	real_t new_ptheta = -((travel_radial * (new_pz / new_r) - travel_z) / (new_r * safe_sin_t)) * inv_sqrt_new_f;
	real_t r2_sin2 = new_r * new_r * new_sin_t * new_sin_t;
	real_t new_pphi = (abs(r2_sin2) > 1e-12) ? (-((new_px * travel_y - new_py * travel_x) / r2_sin2) * inv_sqrt_new_f) : 0.0;

	ray_r = new_r;
	ray_th = new_theta;
	ray_phi = new_phi;
	ray_pr = new_pr;
	ray_pth = new_ptheta;
	ray_pphi = new_pphi;
	return true;
}

real_t kerr_newman_delta(real_t r, real_t mass, real_t a, real_t rq2) {
	return r * r - 2.0 * mass * r + a * a + rq2;
}

real_t kerr_isco_radius_prograde_retrograde(real_t mass, real_t a) {
	return disk_kerr_isco(mass, a);
}

void kerr_newman_zamo_frame(
	real_t r, real_t theta, real_t mass, real_t a, real_t rq2,
	out real_t g00, out real_t g03, out real_t g11, out real_t g22, out real_t g33,
	out real_t e0_t, out real_t e0_phi, out real_t e1_r, out real_t e2_th, out real_t e3_phi
) {
	rvec2 sc = R_SINCOS(theta);
	real_t sin_t = sc.x;
	real_t cos_t = sc.y;
	real_t sin2_t = sin_t * sin_t;
	real_t cos2_t = cos_t * cos_t;
	real_t safe_r = max(r, real_t(1e-12));
	real_t inv_r = 1.0 / safe_r;
	real_t inv_r2 = inv_r * inv_r;
	real_t r2 = safe_r * safe_r;
	real_t au = a * inv_r;
	real_t au2 = au * au;
	real_t rho2_r2 = max(1.0 + au2 * cos2_t, real_t(1e-12));
	real_t delta = kerr_newman_delta(safe_r, mass, a, rq2);
	real_t delta_r2 = delta * inv_r2;
	real_t safe_delta_r2 = (abs(delta_r2) > real_t(1e-30)) ? delta_r2 : ((delta_r2 >= 0.0) ? real_t(1e-30) : real_t(-1e-30));
	real_t two_mr_minus_q2_r2 = 2.0 * mass * inv_r - rq2 * inv_r2;
	real_t r2pa2_r2 = 1.0 + au2;
	real_t sigma_r4 = r2pa2_r2 * r2pa2_r2 - au2 * delta_r2 * sin2_t;

	g00 = -(1.0 - two_mr_minus_q2_r2 / rho2_r2);
	g03 = -(two_mr_minus_q2_r2 * a * sin2_t) / rho2_r2;
	g11 = rho2_r2 / safe_delta_r2;
	g22 = r2 * rho2_r2;
	g33 = (sigma_r4 * r2 * sin2_t) / rho2_r2;

	real_t omega = -g03 / max(g33, 1e-30);
	real_t lapse_sq = -(g00 + omega * g03);
	real_t alpha = sqrt(max(lapse_sq, 1e-30));
	e0_t = 1.0 / alpha;
	e0_phi = omega / alpha;
	e1_r = 1.0 / sqrt(max(g11, 1e-30));
	e2_th = 1.0 / sqrt(max(g22, 1e-30));
	e3_phi = 1.0 / sqrt(max(g33, 1e-30));
}

rvec4 kerr_newman_geodesic_derivative(rvec4 u, real_t r, real_t theta, real_t mass, real_t a, real_t rq2) {
	rvec2 sc = R_SINCOS(theta);
	real_t sin_t = sc.x;
	real_t cos_t = sc.y;
	real_t sin2_t = sin_t * sin_t;
	real_t cos2_t = cos_t * cos_t;
	real_t safe_r = max(r, real_t(1e-12));
	real_t inv_r = 1.0 / safe_r;
	real_t inv_r2 = inv_r * inv_r;
	real_t r2 = safe_r * safe_r;
	real_t a2 = a * a;
	real_t au = a * inv_r;
	real_t au2 = au * au;
	real_t mu = mass * inv_r;
	real_t rho2_r2 = max(1.0 + au2 * cos2_t, real_t(1e-12));
	real_t inv_rho2_r2 = 1.0 / rho2_r2;
	real_t inv_rho4_r4 = inv_rho2_r2 * inv_rho2_r2;
	real_t delta = kerr_newman_delta(safe_r, mass, a, rq2);
	real_t delta_r2 = delta * inv_r2;
#ifdef RELATIVISTIC_FP32
	real_t delta_eps = 1e-15;
#else
	real_t delta_eps = real_t(1e-30);
#endif
	real_t safe_delta_r2 = (abs(delta_r2) > delta_eps) ? delta_r2 : ((delta_r2 >= 0.0) ? delta_eps : -delta_eps);
	real_t inv_delta_r2 = 1.0 / safe_delta_r2;
	real_t inv_rho2_delta_r4 = inv_rho2_r2 * inv_delta_r2;
	real_t two_mr_minus_q2_r2 = 2.0 * mu - rq2 * inv_r2;
	real_t r2pa2_r2 = 1.0 + au2;

	real_t d1_ratio = (2.0 * mu * rho2_r2 - 2.0 * two_mr_minus_q2_r2) * inv_r * inv_rho4_r4;
	real_t d1_g00 = d1_ratio;
	real_t d1_g03 = -a * sin2_t * d1_ratio;
	real_t d1_delta_r = 2.0 * (1.0 - mu);
	real_t d1_g11 = (2.0 * delta_r2 - rho2_r2 * d1_delta_r) * inv_r * (inv_delta_r2 * inv_delta_r2);
	real_t d1_g22 = 2.0 * safe_r;
	real_t sigma_r4 = r2pa2_r2 * r2pa2_r2 - au2 * delta_r2 * sin2_t;
	real_t d1_sigma_r3 = 4.0 * r2pa2_r2 - au2 * d1_delta_r * sin2_t;
	real_t d1_g33 = safe_r * sin2_t * (d1_sigma_r3 * rho2_r2 - 2.0 * sigma_r4) * inv_rho4_r4;

	real_t sin_cos = sin_t * cos_t;
	real_t d2_rho2_r2 = -2.0 * au2 * sin_cos;
	real_t d2_g00 = -two_mr_minus_q2_r2 * d2_rho2_r2 * inv_rho4_r4;
	real_t d2_g03 = -a * two_mr_minus_q2_r2 * (2.0 * sin_cos * rho2_r2 - sin2_t * d2_rho2_r2) * inv_rho4_r4;
	real_t d2_g11 = d2_rho2_r2 * inv_delta_r2;
	real_t d2_g22 = -2.0 * a2 * sin_cos;
	real_t d2_sigma_r4 = -2.0 * au2 * delta_r2 * sin_cos;
	real_t d2_term_r6 = 2.0 * sin_cos * sigma_r4 * rho2_r2 + sin2_t * d2_sigma_r4 * rho2_r2 - sigma_r4 * sin2_t * d2_rho2_r2;
	real_t d2_g33 = r2 * d2_term_r6 * inv_rho4_r4;

	real_t inv_g00 = -sigma_r4 * inv_rho2_delta_r4;
	real_t inv_g03 = -(two_mr_minus_q2_r2 * a * inv_r2) * inv_rho2_delta_r4;
	real_t inv_g11 = delta_r2 * inv_rho2_r2;
	real_t inv_g22 = inv_r2 * inv_rho2_r2;
	real_t safe_sin2_t = max(sin2_t, 1e-12);
	real_t inv_g33 = (delta_r2 - au2 * sin2_t) * inv_r2 * (inv_rho2_delta_r4 / safe_sin2_t);

	real_t p0 = u.x, p1 = u.y, p2 = u.z, p3 = u.w;

	real_t term0 = d1_g00 * p1 * p0 + d2_g00 * p2 * p0 + d1_g03 * p1 * p3 + d2_g03 * p2 * p3;
	real_t term1 = -0.5 * (d1_g00 * p0 * p0 + d1_g11 * p1 * p1 + d1_g22 * p2 * p2 + d1_g33 * p3 * p3 + 2.0 * d1_g03 * p0 * p3) + d1_g11 * p1 * p1 + d2_g11 * p2 * p1;
	real_t term2 = -0.5 * (d2_g00 * p0 * p0 + d2_g11 * p1 * p1 + d2_g22 * p2 * p2 + d2_g33 * p3 * p3 + 2.0 * d2_g03 * p0 * p3) + d1_g22 * p1 * p2 + d2_g22 * p2 * p2;
	real_t term3 = d1_g03 * p1 * p0 + d2_g03 * p2 * p0 + d1_g33 * p1 * p3 + d2_g33 * p2 * p3;

	rvec4 acc;
	acc.x = -(inv_g00 * term0 + inv_g03 * term3);
	acc.y = -inv_g11 * term1;
	acc.z = -inv_g22 * term2;
	acc.w = -(inv_g03 * term0 + inv_g33 * term3);
	return acc;
}

void kerr_newman_rk4_step(inout real_t ray_r, inout real_t ray_th, inout real_t ray_phi, inout rvec4 u, real_t dt, real_t mass, real_t a, real_t rq2) {
	real_t half_dt = 0.5 * dt;

	rvec3 x0 = rvec3(ray_r, ray_th, ray_phi);
	rvec4 u0 = u;

	rvec3 k1x = rvec3(u0.y, u0.z, u0.w);
	rvec4 k1u = kerr_newman_geodesic_derivative(u0, x0.x, x0.y, mass, a, rq2);

	rvec3 x1 = x0 + half_dt * k1x;
	rvec4 u1 = u0 + half_dt * k1u;
	rvec3 k2x = rvec3(u1.y, u1.z, u1.w);
	rvec4 k2u = kerr_newman_geodesic_derivative(u1, x1.x, x1.y, mass, a, rq2);

	rvec3 x2 = x0 + half_dt * k2x;
	rvec4 u2 = u0 + half_dt * k2u;
	rvec3 k3x = rvec3(u2.y, u2.z, u2.w);
	rvec4 k3u = kerr_newman_geodesic_derivative(u2, x2.x, x2.y, mass, a, rq2);

	rvec3 x3 = x0 + dt * k3x;
	rvec4 u3 = u0 + dt * k3u;
	rvec3 k4x = rvec3(u3.y, u3.z, u3.w);
	rvec4 k4u = kerr_newman_geodesic_derivative(u3, x3.x, x3.y, mass, a, rq2);

	real_t sixth = dt / 6.0;
	rvec3 x_new = x0 + sixth * (k1x + 2.0 * k2x + 2.0 * k3x + k4x);
	rvec4 u_new = u0 + sixth * (k1u + 2.0 * k2u + 2.0 * k3u + k4u);
	ray_r = x_new.x;
	ray_th = x_new.y;
	ray_phi = x_new.z;
	u = u_new;
}

real_t subsidiary_step_guard(rvec3 pos) {
	if (pc.body_count == 0u) return 1.0;
	real_t nearest_ratio = 1.0e30;
	for (uint bi = 0u; bi < pc.body_count; ++bi) {
		if (bodies[bi].preset_3d != 8u) continue;
		real_t m_b = max(BODY_REAL(bi, mass), 1e-9);
		real_t a_star = clamp(BODY_REAL(bi, spin_parameter), -0.9999, 0.9999);
		real_t a_spin = a_star * m_b;
		real_t rh_b = m_b + sqrt(max(m_b * m_b - a_spin * a_spin, 0.0));
		rvec3 bpos = BODY_POS_R(bi);
		rvec3 guard_axis = source_spin_axis(bi);
		rvec3 guard_fx;
		rvec3 guard_fy;
		source_frame(guard_axis, guard_fx, guard_fy);
		rvec3 guard_rel = pos - bpos;
		real_t guard_equatorial = sqrt(rh_b * rh_b + a_spin * a_spin);
		nearest_ratio = min(nearest_ratio, length(rvec3(dot(guard_rel, guard_fx) / guard_equatorial, dot(guard_rel, guard_fy) / guard_equatorial, dot(guard_rel, guard_axis) / max(rh_b, 1e-9))));
	}
	if (nearest_ratio > 1.0e29) return 1.0;
	return clamp(nearest_ratio / 8.0, 0.03, 1.0);
}

void apply_subsidiary_deflection(inout real_t ray_r, real_t ray_th, real_t ray_phi, inout real_t ray_pr, inout real_t ray_pth, inout real_t ray_pphi, real_t dt) {
	if (pc.body_count == 0u) return;

	rvec3 pos = spherical_to_cartesian(ray_r, ray_th, ray_phi);
	rvec2 sc_th = R_SINCOS(ray_th);
	rvec2 sc_ph = R_SINCOS(ray_phi);
	real_t sin_t = sc_th.x;
	real_t cos_t = sc_th.y;
	real_t sin_p = sc_ph.x;
	real_t cos_p = sc_ph.y;

	rvec3 v = rvec3(
		ray_pr * sin_t * cos_p + ray_r * ray_pth * cos_t * cos_p - ray_r * sin_t * ray_pphi * sin_p,
		ray_pr * sin_t * sin_p + ray_r * ray_pth * cos_t * sin_p + ray_r * sin_t * ray_pphi * cos_p,
		ray_pr * cos_t - ray_r * ray_pth * sin_t
	);
	real_t speed = length(v);
	if (speed < 1e-12) return;
	rvec3 dir = v / speed;
	bool any_correction = false;

	for (uint bi = 0u; bi < pc.body_count; ++bi) {
		if (bodies[bi].preset_3d != 8u) continue;
		rvec3 bpos = BODY_POS_R(bi);
		real_t m = max(BODY_REAL(bi, mass), 1e-9);
		real_t a_star = clamp(BODY_REAL(bi, spin_parameter), -0.9999, 0.9999);
		real_t a_spin = a_star * m;
		real_t rh = m + sqrt(max(m * m - a_spin * a_spin, 0.0));

		rvec3 rel = pos - bpos;
		real_t r_len = length(rel);
		rvec3 deflection_axis = source_spin_axis(bi);
		rvec3 deflection_fx;
		rvec3 deflection_fy;
		source_frame(deflection_axis, deflection_fx, deflection_fy);
		real_t horizon_equatorial = sqrt(rh * rh + a_spin * a_spin);
		rvec3 scaled_rel = rvec3(dot(rel, deflection_fx) / horizon_equatorial, dot(rel, deflection_fy) / horizon_equatorial, dot(rel, deflection_axis) / rh);
		if (length(scaled_rel) < 1.5) continue;
		if (r_len > m * 2000.0) continue;

		real_t proj = dot(rel, dir);
		rvec3 perp = rel - proj * dir;
		real_t impact_param = length(perp);
		if (impact_param < rh * 0.1) continue;

		real_t cross_x = rel.y * dir.z - rel.z * dir.y;
		real_t cross_y = rel.z * dir.x - rel.x * dir.z;
		real_t cross_z = rel.x * dir.y - rel.y * dir.x;
		real_t cross_norm = sqrt(cross_x * cross_x + cross_y * cross_y + cross_z * cross_z);
		if (cross_norm < 1e-12) continue;
		rvec3 n_axis = rvec3(cross_x, cross_y, cross_z) / cross_norm;

		real_t monopole_term = 2.0 * m * impact_param;
		real_t gravitomagnetic_term = -2.0 * a_spin * m * dot(deflection_axis, n_axis);
		real_t quadrupole_term = 5.890486225480862 * m * m;
		real_t total_deflection = min(max(monopole_term + gravitomagnetic_term + quadrupole_term, 0.0) * abs(dt) * speed / (r_len * r_len * r_len), 0.5);
		if (total_deflection < 1e-14) continue;

		real_t wx = n_axis.y * dir.z - n_axis.z * dir.y;
		real_t wy = n_axis.z * dir.x - n_axis.x * dir.z;
		real_t wz = n_axis.x * dir.y - n_axis.y * dir.x;

		rvec2 sc_a = R_SINCOS(total_deflection);
		rvec3 new_dir = dir * sc_a.y + rvec3(wx, wy, wz) * sc_a.x;
		real_t new_len = length(new_dir);
		if (new_len > 1e-12) {
			dir = new_dir / new_len;
			any_correction = true;
		}
	}

	if (!any_correction) return;

	rvec3 new_v = dir * speed;
	real_t safe_sin_t = (abs(sin_t) > 1e-9) ? sin_t : ((sin_t >= 0.0) ? 1e-9 : -1e-9);
	ray_pr = new_v.x * sin_t * cos_p + new_v.y * sin_t * sin_p + new_v.z * cos_t;
	ray_pth = (new_v.x * cos_t * cos_p + new_v.y * cos_t * sin_p - new_v.z * sin_t) / max(ray_r, 1e-9);
	ray_pphi = (-new_v.x * sin_p + new_v.y * cos_p) / max(ray_r * safe_sin_t, 1e-9);
}

void ks_field(rvec3 x, real_t mass, real_t a, out real_t r, out real_t h, out rvec3 k) {
	real_t a2 = a * a;
	real_t z2 = x.z * x.z;
	real_t diff = dot(x, x) - a2;
	real_t disc = sqrt(diff * diff + 4.0 * a2 * z2);
	real_t r2_raw = (diff >= 0.0) ? (0.5 * (diff + disc)) : (2.0 * a2 * z2 / max(disc - diff, real_t(1e-30)));
	real_t r2 = max(r2_raw, real_t(1e-12));
	r = sqrt(r2);
	real_t u = 1.0 / r;
	real_t u2 = u * u;
	real_t azu = a * x.z * u2;
	real_t den_r4 = 1.0 + azu * azu;
	real_t au = a * u;
	real_t rpa_r2 = 1.0 + au * au;
	h = (mass * u) / den_r4;
	k = rvec3((x.x * u + au * (x.y * u)) / rpa_r2, (x.y * u - au * (x.x * u)) / rpa_r2, x.z * u);
}

void ks_source_terms(rvec3 x, rvec3 p, real_t mass, real_t a, out rvec3 dx, out rvec3 dp) {
	real_t r;
	real_t h;
	rvec3 k;
	ks_field(x, mass, a, r, h, k);
	real_t u = 1.0 / r;
	real_t u2 = u * u;
	real_t xu = x.x * u;
	real_t yu = x.y * u;
	real_t zu = x.z * u;
	real_t au = a * u;
	real_t azu = a * x.z * u2;
	real_t den_r4 = 1.0 + azu * azu;
	real_t inv_den_r4 = 1.0 / den_r4;
	real_t rpa_r2 = 1.0 + au * au;
	real_t inv_rpa2_r4 = 1.0 / (rpa_r2 * rpa_r2);
	real_t s = dot(k, p) + 1.0;

	dx = -2.0 * h * s * k;

	rvec3 dr = rvec3(xu * inv_den_r4, yu * inv_den_r4, rpa_r2 * zu * inv_den_r4);
	real_t bracket_r4 = 3.0 * azu * azu - 1.0;
	rvec3 dh = (mass * dr * inv_den_r4) * (u2 * bracket_r4 * inv_den_r4);
	dh.z -= (2.0 * mass * au * au * zu * inv_den_r4) * (u2 * inv_den_r4);

	real_t nx_r2 = xu + au * yu;
	real_t ny_r2 = yu - au * xu;
	rvec3 dk_dot_p;
	dk_dot_p.x = (((dr.x * xu + 1.0) * rpa_r2 - 2.0 * nx_r2 * dr.x) * u * inv_rpa2_r4) * p.x
		+ (((dr.x * yu - au) * rpa_r2 - 2.0 * ny_r2 * dr.x) * u * inv_rpa2_r4) * p.y
		+ (-zu * u * dr.x) * p.z;
	dk_dot_p.y = (((dr.y * xu + au) * rpa_r2 - 2.0 * nx_r2 * dr.y) * u * inv_rpa2_r4) * p.x
		+ (((dr.y * yu + 1.0) * rpa_r2 - 2.0 * ny_r2 * dr.y) * u * inv_rpa2_r4) * p.y
		+ (-zu * u * dr.y) * p.z;
	dk_dot_p.z = (((dr.z * xu) * rpa_r2 - 2.0 * nx_r2 * dr.z) * u * inv_rpa2_r4) * p.x
		+ (((dr.z * yu) * rpa_r2 - 2.0 * ny_r2 * dr.z) * u * inv_rpa2_r4) * p.y
		+ ((1.0 - zu * dr.z) * u) * p.z;

	dp = dh * s * s + 2.0 * h * s * dk_dot_p;
}

void ks_rhs(rvec3 x, rvec3 p, real_t mass, real_t a, out rvec3 dx, out rvec3 dp) {
	rvec3 perturbation;
	ks_source_terms(x, p, mass, a, perturbation, dp);
	dx = p + perturbation;
}

void ks_rk4_step(inout rvec3 x, inout rvec3 p, real_t dt, real_t mass, real_t a) {
	rvec3 k1x;
	rvec3 k1p;
	rvec3 k2x;
	rvec3 k2p;
	rvec3 k3x;
	rvec3 k3p;
	rvec3 k4x;
	rvec3 k4p;
	ks_rhs(x, p, mass, a, k1x, k1p);
	real_t p_mag = length(p);
	real_t dp_mag = length(k1p);
	if (abs(dt) * dp_mag > 0.35 * max(p_mag, real_t(1.0))) {
		dt = sign(dt) * (0.35 * max(p_mag, real_t(1.0)) / max(dp_mag, real_t(1e-30)));
	}
	ks_rhs(x + 0.5 * dt * k1x, p + 0.5 * dt * k1p, mass, a, k2x, k2p);
	ks_rhs(x + 0.5 * dt * k2x, p + 0.5 * dt * k2p, mass, a, k3x, k3p);
	ks_rhs(x + dt * k3x, p + dt * k3p, mass, a, k4x, k4p);
	real_t sixth = dt / 6.0;
	x += sixth * (k1x + 2.0 * k2x + 2.0 * k3x + k4x);
	p += sixth * (k1p + 2.0 * k2p + 2.0 * k3p + k4p);
}

real_t ks_metric_dot(rvec4 a, rvec4 b, real_t h, rvec3 k) {
	real_t la = a.x + dot(k, a.yzw);
	real_t lb = b.x + dot(k, b.yzw);
	return -a.x * b.x + dot(a.yzw, b.yzw) + 2.0 * h * la * lb;
}

rvec3 ks_initial_momentum(rvec3 x, real_t mass, real_t a, rvec3 outward) {
	real_t r;
	real_t h;
	rvec3 k;
	ks_field(x, mass, a, r, h, k);
	real_t u0 = 1.0 / sqrt(max(1.0 - 2.0 * h, 1e-6));
	real_t shift = 2.0 * h * u0 * u0;
	rvec4 e1 = rvec4(shift * k.x, 1.0, 0.0, 0.0);
	rvec4 e2 = rvec4(shift * k.y, 0.0, 1.0, 0.0);
	rvec4 e3 = rvec4(shift * k.z, 0.0, 0.0, 1.0);
	e1 /= sqrt(max(ks_metric_dot(e1, e1, h, k), 1e-30));
	e2 -= ks_metric_dot(e2, e1, h, k) * e1;
	e2 /= sqrt(max(ks_metric_dot(e2, e2, h, k), 1e-30));
	e3 -= ks_metric_dot(e3, e1, h, k) * e1;
	e3 -= ks_metric_dot(e3, e2, h, k) * e2;
	e3 /= sqrt(max(ks_metric_dot(e3, e3, h, k), 1e-30));
	rvec4 v = rvec4(u0, 0.0, 0.0, 0.0) - outward.x * e1 - outward.y * e2 - outward.z * e3;
	real_t lv = v.x + dot(k, v.yzw);
	real_t pt = -v.x + 2.0 * h * lv;
	rvec3 p = v.yzw + 2.0 * h * lv * k;
	return p / max(-pt, 1e-12);
}

const uint MS_MAX = 16u;

shared rvec4 ms_position_mass[MS_MAX];
shared rvec4 ms_axis_spin[MS_MAX];
shared rvec4 ms_frame_x_horizon[MS_MAX];
shared rvec4 ms_frame_y_equatorial[MS_MAX];
shared rvec2 ms_disk_range[MS_MAX];
shared uint ms_body_slot[MS_MAX];
shared uint ms_source_count;

real_t ms_potential_cache[MS_MAX];
rvec3 ms_direction_cache[MS_MAX];

rvec3 ms_to_local(uint i, rvec3 d) {
	return rvec3(dot(d, ms_frame_x_horizon[i].xyz), dot(d, ms_frame_y_equatorial[i].xyz), dot(d, ms_axis_spin[i].xyz));
}

rvec3 ms_to_world(uint i, rvec3 l) {
	return l.x * ms_frame_x_horizon[i].xyz + l.y * ms_frame_y_equatorial[i].xyz + l.z * ms_axis_spin[i].xyz;
}

void ms_build_sources() {
	ms_source_count = 0u;
	bool primary_allowed = (pc.metric_type == 1u || pc.metric_type == 2u || pc.metric_type == 3u);
	if (pc.metric_type != 0u && !primary_allowed) {
		return;
	}
	uint count = 0u;
	real_t raw_mass = PC_REAL(metric_mass);
	if (primary_allowed && raw_mass > 0.0) {
		real_t m = raw_mass;
		real_t a = (pc.metric_type == 1u) ? 0.0 : clamp(PC_REAL(metric_spin), -0.999 * m, 0.999 * m);
		real_t rh = m + sqrt(max(m * m - a * a, 0.0));
		real_t isco = kerr_isco_radius_prograde_retrograde(m, a);
		real_t inner = isco * real_t(max(pc.primary_disk.inner_radius_scale, 1.0));
		real_t outer = max(real_t(pc.primary_disk.outer_radius_mass_units) * m, inner * 1.05);
		bool primary_disk_on = pc.primary_disk.enabled > 0.5 && pc.hydro_disk.model != 2u;
		ms_position_mass[0] = rvec4(0.0, 0.0, 0.0, m);
		ms_axis_spin[0] = rvec4(0.0, 0.0, 1.0, a);
		ms_frame_x_horizon[0] = rvec4(1.0, 0.0, 0.0, rh);
		ms_frame_y_equatorial[0] = rvec4(0.0, 1.0, 0.0, sqrt(rh * rh + a * a));
		ms_disk_range[0] = primary_disk_on ? rvec2(inner, outer) : rvec2(-1.0, -1.0);
		ms_body_slot[0] = 0xFFFFFFFFu;
		count = 1u;
	}
	for (uint bi = 0u; bi < pc.body_count && count < MS_MAX; ++bi) {
		if (bodies[bi].preset_3d != 8u) continue;
		real_t mb = max(BODY_REAL(bi, mass), 1e-9);
		real_t ab = clamp(BODY_REAL(bi, spin_parameter), -0.9999, 0.9999) * mb;
		real_t rhb = mb + sqrt(max(mb * mb - ab * ab, 0.0));
		rvec3 axis = source_spin_axis(bi);
		rvec3 fx;
		rvec3 fy;
		source_frame(axis, fx, fy);
		real_t isco_b = kerr_isco_radius_prograde_retrograde(mb, ab);
		real_t inner_b = isco_b * real_t(max(bodies[bi].disk.inner_radius_scale, 1.0));
		real_t outer_b = max(real_t(bodies[bi].disk.outer_radius_mass_units) * mb, inner_b * 1.05);
		ms_position_mass[count] = rvec4(body_center(bi), mb);
		ms_axis_spin[count] = rvec4(axis, ab);
		ms_frame_x_horizon[count] = rvec4(fx, rhb);
		ms_frame_y_equatorial[count] = rvec4(fy, sqrt(rhb * rhb + ab * ab));
		ms_disk_range[count] = (bodies[bi].disk.enabled > 0.5) ? rvec2(inner_b, outer_b) : rvec2(-1.0, -1.0);
		ms_body_slot[count] = bi;
		++count;
	}
	ms_source_count = count;
}

void ms_source_terms(uint i, rvec3 x, rvec3 p, out rvec3 ddx, out rvec3 ddp) {
	rvec4 pm = ms_position_mass[i];
	rvec3 local_dx;
	rvec3 local_dp;
	ks_source_terms(ms_to_local(i, x - pm.xyz), ms_to_local(i, p), pm.w, ms_axis_spin[i].w, local_dx, local_dp);
	ddx = ms_to_world(i, local_dx);
	ddp = ms_to_world(i, local_dp);
}

void ms_rhs(rvec3 x, rvec3 p, out rvec3 dx, out rvec3 dp) {
	dx = p;
	dp = rvec3(0.0);
	for (uint i = 0u; i < ms_source_count; ++i) {
		rvec3 ddx;
		rvec3 ddp;
		ms_source_terms(i, x, p, ddx, ddp);
		dx += ddx;
		dp += ddp;
	}
}

bool ms_inside_horizon(rvec3 x);

bool ms_rk4_step(inout rvec3 x, inout rvec3 p, inout real_t dt) {
	rvec3 k1x;
	rvec3 k1p;
	rvec3 k2x;
	rvec3 k2p;
	rvec3 k3x;
	rvec3 k3p;
	rvec3 k4x;
	rvec3 k4p;
	ms_rhs(x, p, k1x, k1p);
	real_t p_mag = length(p);
	real_t dp_mag = length(k1p);
	if (abs(dt) * dp_mag > 0.35 * max(p_mag, real_t(1.0))) {
		dt = sign(dt) * (0.35 * max(p_mag, real_t(1.0)) / max(dp_mag, real_t(1e-30)));
	}
	rvec3 x2 = x + 0.5 * dt * k1x;
	rvec3 p2 = p + 0.5 * dt * k1p;
	if (any(isnan(x2)) || any(isinf(x2)) || ms_inside_horizon(x2)) return false;
	ms_rhs(x2, p2, k2x, k2p);
	rvec3 x3 = x + 0.5 * dt * k2x;
	rvec3 p3 = p + 0.5 * dt * k2p;
	if (any(isnan(x3)) || any(isinf(x3)) || ms_inside_horizon(x3)) return false;
	ms_rhs(x3, p3, k3x, k3p);
	rvec3 x4 = x + dt * k3x;
	rvec3 p4 = p + dt * k3p;
	if (any(isnan(x4)) || any(isinf(x4)) || ms_inside_horizon(x4)) return false;
	ms_rhs(x4, p4, k4x, k4p);
	real_t sixth = dt / 6.0;
	x += sixth * (k1x + 2.0 * k2x + 2.0 * k3x + k4x);
	p += sixth * (k1p + 2.0 * k2p + 2.0 * k3p + k4p);
	return true;
}

real_t ms_metric_dot(rvec4 a, rvec4 b, uint count) {
	real_t value = -a.x * b.x + dot(a.yzw, b.yzw);
	for (uint i = 0u; i < count; ++i) {
		real_t la = a.x + dot(ms_direction_cache[i], a.yzw);
		real_t lb = b.x + dot(ms_direction_cache[i], b.yzw);
		value += 2.0 * ms_potential_cache[i] * la * lb;
	}
	return value;
}

rvec4 ms_lift(rvec3 v, real_t inverse_lapse_sq, uint count) {
	real_t shift = 0.0;
	for (uint i = 0u; i < count; ++i) {
		shift += ms_potential_cache[i] * dot(ms_direction_cache[i], v);
	}
	return rvec4(2.0 * shift * inverse_lapse_sq, v);
}

rvec3 ms_initial_momentum(rvec3 x, rvec3 outward) {
	uint count = ms_source_count;
	real_t potential_sum = 0.0;
	for (uint i = 0u; i < count; ++i) {
		real_t radius;
		real_t potential;
		rvec3 local_direction;
		ks_field(ms_to_local(i, x - ms_position_mass[i].xyz), ms_position_mass[i].w, ms_axis_spin[i].w, radius, potential, local_direction);
		ms_potential_cache[i] = potential;
		ms_direction_cache[i] = ms_to_world(i, local_direction);
		potential_sum += potential;
	}
	real_t inverse_lapse_sq = 1.0 / max(1.0 - 2.0 * potential_sum, 1e-6);
	real_t u0 = sqrt(inverse_lapse_sq);
	rvec4 e1 = ms_lift(rvec3(1.0, 0.0, 0.0), inverse_lapse_sq, count);
	rvec4 e2 = ms_lift(rvec3(0.0, 1.0, 0.0), inverse_lapse_sq, count);
	rvec4 e3 = ms_lift(rvec3(0.0, 0.0, 1.0), inverse_lapse_sq, count);
	e1 /= sqrt(max(ms_metric_dot(e1, e1, count), 1e-30));
	e2 -= ms_metric_dot(e2, e1, count) * e1;
	e2 /= sqrt(max(ms_metric_dot(e2, e2, count), 1e-30));
	e3 -= ms_metric_dot(e3, e1, count) * e1;
	e3 -= ms_metric_dot(e3, e2, count) * e2;
	e3 /= sqrt(max(ms_metric_dot(e3, e3, count), 1e-30));
	rvec4 v = rvec4(u0, 0.0, 0.0, 0.0) - outward.x * e1 - outward.y * e2 - outward.z * e3;
	rvec3 momentum = v.yzw;
	real_t time_component = -v.x;
	for (uint i = 0u; i < count; ++i) {
		real_t lv = v.x + dot(ms_direction_cache[i], v.yzw);
		time_component += 2.0 * ms_potential_cache[i] * lv;
		momentum += 2.0 * ms_potential_cache[i] * lv * ms_direction_cache[i];
	}
	return momentum / max(-time_component, 1e-12);
}

bool ms_inside_horizon(rvec3 x) {
	for (uint i = 0u; i < ms_source_count; ++i) {
		rvec3 l = ms_to_local(i, x - ms_position_mass[i].xyz);
		real_t a = ms_axis_spin[i].w;
		real_t a2 = a * a;
		real_t z2 = l.z * l.z;
		real_t diff = dot(l, l) - a2;
		real_t disc = sqrt(diff * diff + 4.0 * a2 * z2);
		real_t r2_raw = (diff >= 0.0) ? (0.5 * (diff + disc)) : (2.0 * a2 * z2 / max(disc - diff, real_t(1e-30)));
		real_t r2 = max(r2_raw, real_t(1e-24));
		real_t r = sqrt(r2);
		real_t rh = ms_frame_x_horizon[i].w;
		if (r <= rh * 1.0005 || (r2 - 2.0 * ms_position_mass[i].w * r + a2) <= 0.0) return true;
	}
	return false;
}

bool ms_horizon_entry(uint i, rvec3 from, rvec3 to, out real_t t) {
	t = 2.0;
	rvec3 origin = ms_position_mass[i].xyz;
	real_t inverse_eq = 1.0 / max(ms_frame_y_equatorial[i].w * 1.0005, 1e-12);
	real_t inverse_pol = 1.0 / max(ms_frame_x_horizon[i].w * 1.0005, 1e-12);
	rvec3 ls = ms_to_local(i, from - origin);
	rvec3 le = ms_to_local(i, to - origin);
	rvec3 s = rvec3(ls.x * inverse_eq, ls.y * inverse_eq, ls.z * inverse_pol);
	rvec3 e = rvec3(le.x * inverse_eq, le.y * inverse_eq, le.z * inverse_pol);
	rvec3 d = e - s;
	real_t c = dot(s, s) - 1.0;
	if (c <= 0.0) {
		t = 0.0;
		return true;
	}
	real_t qa = dot(d, d);
	if (qa <= 1e-30) {
		if (dot(e, e) <= 1.0) {
			t = 0.5;
			return true;
		}
		return false;
	}
	real_t qb = 2.0 * dot(s, d);
	real_t discriminant = qb * qb - 4.0 * qa * c;
	if (discriminant >= 0.0) {
		real_t sqrt_disc = sqrt(discriminant);
		real_t t1 = (-qb - sqrt_disc) / (2.0 * qa);
		real_t t2 = (-qb + sqrt_disc) / (2.0 * qa);
		if (t1 >= 0.0 && t1 <= 1.0) {
			t = t1;
			return true;
		}
		if (t2 >= 0.0 && t2 <= 1.0) {
			t = t2;
			return true;
		}
	}
	if (dot(e, e) <= 1.0) {
		t = clamp(-qb / (2.0 * qa), real_t(0.0), real_t(1.0));
		return true;
	}
	return false;
}

bool ms_disk_crossing(uint i, rvec3 from, rvec3 to, rvec3 p_from, rvec3 p_to, out real_t t, out real_t radius, out real_t azimuth, out real_t lz) {
	t = 2.0;
	radius = 0.0;
	azimuth = 0.0;
	lz = 0.0;
	rvec2 range = ms_disk_range[i];
	if (range.x < 0.0) return false;
	rvec3 origin = ms_position_mass[i].xyz;
	rvec3 ls = ms_to_local(i, from - origin);
	rvec3 le = ms_to_local(i, to - origin);
	real_t dz = le.z - ls.z;
	if (ls.z * le.z > 0.0 || abs(dz) <= 1.0e-15) return false;
	real_t s = clamp(abs(ls.z) / abs(dz), real_t(0.0), real_t(1.0));
	rvec3 c = ls + s * (le - ls);
	real_t spin = ms_axis_spin[i].w;
	real_t r = sqrt(max(c.x * c.x + c.y * c.y - spin * spin, 0.0));
	if (r < range.x || r > range.y || r <= ms_frame_x_horizon[i].w * 1.02) return false;
	rvec3 pl = ms_to_local(i, p_from + s * (p_to - p_from));
	t = s;
	radius = r;
	azimuth = R_ATAN2(c.y, c.x) - R_ATAN2(spin, max(r, real_t(1e-12)));
	real_t pl_mag = length(pl);
	lz = (c.x * pl.y - c.y * pl.x) / max(pl_mag, 1e-30);
	return true;
}

void trace_multi_source(
	rvec3 ray_dir, out rvec3 accum_out, out uint status_out, out uint iters_out, out real_t redshift_out,
	out bool out_need_body, out BodyHitGeom out_body_geom, out real_t out_body_throughput,
	out bool out_need_sky, out rvec3 out_sky_dir, out real_t out_sky_throughput
) {
	out_need_body = false;
	out_body_throughput = 0.0;
	out_need_sky = false;
	out_sky_dir = ray_dir;
	out_sky_throughput = 0.0;
	rvec4 obs_pos = PC_OBS_POS();
	real_t obs_r = max(obs_pos.y, 1.0e-6);
	real_t obs_th = clamp(obs_pos.z, real_t(0.001), R_PI - real_t(0.001));
	rvec3 origin = spherical_to_cartesian(obs_r, obs_th, obs_pos.w);
	rvec3 x = origin;
	rvec3 accum = rvec3(0.0);
	real_t throughput = 1.0;
	uint status = 0u;
	uint iters = 0u;
	real_t redshift = 1.0;
	bool escaped = false;

	if (ms_inside_horizon(x)) {
		accum_out = accum;
		status_out = 1u;
		iters_out = 0u;
		redshift_out = 0.0;
		return;
	}

	rvec3 p = ms_initial_momentum(x, ray_dir);
	bool has_primary_source = (ms_source_count > 0u && ms_body_slot[0] == 0xFFFFFFFFu);
	bool bodies_traced = ((pc.render_flags & (1u << 12)) != 0u) && pc.body_count > 0u;
	bool dark_matter_enabled = pc.dark_matter.halo_count > 0u && pc.dark_matter.flags != 0u;
	bool torus_enabled = has_primary_source && pc.primary_disk.enabled > 0.5 && pc.hydro_disk.model == 2u;
	bool jet_enabled = has_primary_source && pc.jet.enabled > 0.5;
	real_t primary_mass = has_primary_source ? ms_position_mass[0].w : 0.0;
	real_t primary_spin = has_primary_source ? ms_axis_spin[0].w : 0.0;
	real_t angular_pixel_size = PC_REAL(field_of_view_rad) / max(real_t(pc.screen_width), 1.0);
	real_t crossing_t[MS_MAX];
	real_t c_rad[MS_MAX];
	real_t c_az[MS_MAX];
	real_t c_lz[MS_MAX];

	real_t escape_r = PC_REAL(escape_radius);
	real_t min_step = PC_REAL(min_step_size);
	real_t max_step = PC_REAL(max_step_size);
	real_t step_factor = PC_REAL(step_size_factor);
	real_t far_scale = PC_REAL(far_field_step_scale);
	real_t time_val = PC_REAL(time);

	for (uint step = 0u; step < pc.max_integration_steps && throughput > 0.01; ++step) {
		iters = step + 1u;
		if (length(x) >= escape_r) {
			escaped = true;
			break;
		}

		if (ms_inside_horizon(x)) {
			status |= 1u;
			throughput = 0.0;
			break;
		}

		real_t scale = 1.0e30;
		real_t min_r_dist = 1.0e30;
		real_t far_blend = 1.0;
		for (uint i = 0u; i < ms_source_count; ++i) {
			rvec4 pm_i = ms_position_mass[i];
			real_t rh_i = ms_frame_x_horizon[i].w;
			rvec3 l = ms_to_local(i, x - pm_i.xyz);
			real_t a = ms_axis_spin[i].w;
			real_t a2 = a * a;
			real_t z2 = l.z * l.z;
			real_t diff = dot(l, l) - a2;
			real_t disc = sqrt(diff * diff + 4.0 * a2 * z2);
			real_t r2_raw = (diff >= 0.0) ? (0.5 * (diff + disc)) : (2.0 * a2 * z2 / max(disc - diff, real_t(1e-30)));
			real_t r2 = max(r2_raw, real_t(1e-24));
			real_t r = sqrt(r2);
			real_t r_dist = max(r - rh_i, 1.0e-5 * pm_i.w);
			min_r_dist = min(min_r_dist, r_dist);
			scale = min(scale, sqrt(r * r_dist));
			scale = min(scale, 0.35 * r_dist);
			far_blend = min(far_blend, clamp((r - 20.0 * rh_i) / max(80.0 * rh_i, 1e-9), real_t(0.0), real_t(1.0)));
		}
		real_t far_factor = 1.0 + (far_scale - 1.0) * far_blend;
		real_t local_min_step = min(min_step, 0.15 * min_r_dist);
		real_t dt_mag = clamp(step_factor * scale * far_factor, local_min_step, max_step * far_factor);
		if (dark_matter_enabled) {
			dt_mag = min(dt_mag, dark_matter_step_limit(x));
		}
		real_t dt = -dt_mag;

		rvec3 x_prev = x;
		rvec3 p_prev = p;
		if (!ms_rk4_step(x, p, dt)) {
			status |= 1u;
			throughput = 0.0;
			break;
		}

		if (any(isnan(x)) || any(isinf(x)) || any(isnan(p)) || any(isinf(p))) {
			status |= 1u;
			throughput = 0.0;
			break;
		}

		if (dark_matter_enabled) {
			rvec3 middle = 0.5 * (x_prev + x);
			p = dark_matter_kick(middle, p, dt);
			accum += throughput * rvec3(dark_matter_emission(middle, length(x - x_prev)));
		}

		rvec3 segment = x - x_prev;
		real_t segment_length = length(segment);
		if (segment_length <= 1.0e-12) continue;

		real_t absorb_t = 2.0;
		for (uint i = 0u; i < ms_source_count; ++i) {
			real_t horizon_t;
			if (ms_horizon_entry(i, x_prev, x, horizon_t)) {
				absorb_t = min(absorb_t, horizon_t);
			}
			real_t crossing_param;
			real_t crossing_radius;
			real_t crossing_azimuth;
			real_t crossing_lz;
			if (ms_disk_crossing(i, x_prev, x, p_prev, p, crossing_param, crossing_radius, crossing_azimuth, crossing_lz)) {
				crossing_t[i] = crossing_param;
				c_rad[i] = crossing_radius;
				c_az[i] = crossing_azimuth;
				c_lz[i] = crossing_lz;
			} else {
				crossing_t[i] = -1.0;
			}
		}

		real_t body_t = 2.0;
		BodyHitGeom ms_body_geom;
		if (bodies_traced) {
			vec4 segment_limb;
			rvec3 seg_dir = segment / segment_length;
			rvec3 bent_dir = seg_dir;
			if (intersect_bodies_geom(x_prev, seg_dir, segment_length, ms_body_geom, segment_limb, bent_dir)) {
				body_t = ms_body_geom.t / segment_length;
			} else if (dot(bent_dir - seg_dir, bent_dir - seg_dir) > real_t(R_DIR_BENT_EPS)) {
				p = rotate_between_unit_dirs(p, seg_dir, bent_dir);
			}
			if (segment_limb.a < 0.9999) {
				accum += throughput * rvec3(segment_limb.rgb);
				throughput *= real_t(segment_limb.a);
			}
		}

		real_t limit_t = min(absorb_t, body_t);
		real_t clip_t = min(limit_t, real_t(1.0));
		if (clip_t > 0.0 && (torus_enabled || jet_enabled)) {
			rvec3 x_clipped = (clip_t < 1.0) ? (x_prev + clip_t * segment) : x;
			if (torus_enabled) {
				real_t torus_ratio = x_prev.x * p_prev.y - x_prev.y * p_prev.x;
				vec3 torus_rgb;
				real_t torus_opacity;
				real_t torus_redshift;
				torus_integrate_segment(x_prev, x_clipped, torus_ratio, primary_mass, primary_spin, torus_rgb, torus_opacity, torus_redshift);
				if (torus_opacity > 1e-6) {
					status |= 4u;
					redshift = torus_redshift;
					accum += throughput * rvec3(torus_rgb);
					throughput *= (1.0 - torus_opacity);
				}
			}
			if (jet_enabled && throughput > 0.01) {
				vec3 jet_rgb;
				real_t jet_transmittance;
				if (jet_integrate_segment(x_prev, x_clipped, jet_rgb, jet_transmittance)) {
					accum += throughput * rvec3(jet_rgb);
					throughput *= jet_transmittance;
					status |= 32u;
				}
			}
		}

		for (uint pass = 0u; pass < ms_source_count && throughput > 0.01; ++pass) {
			uint pick = MS_MAX;
			real_t best = limit_t;
			for (uint i = 0u; i < ms_source_count; ++i) {
				if (crossing_t[i] >= 0.0 && crossing_t[i] < best) {
					best = crossing_t[i];
					pick = i;
				}
			}
			if (pick == MS_MAX) break;
			crossing_t[pick] = -1.0;

			real_t r_c = c_rad[pick];
			real_t az_c = c_az[pick];
			real_t lz_c = c_lz[pick];

			rvec4 pm = ms_position_mass[pick];
			real_t spin_s = ms_axis_spin[pick].w;
			rvec2 range = ms_disk_range[pick];
			real_t g_doppler = disk_redshift(pm.w, spin_s, r_c, lz_c);
			real_t view_distance = max(length(origin - pm.xyz), 1.0e-9);
			real_t detail = clamp((2.0 * ms_frame_x_horizon[pick].w / view_distance) / max(angular_pixel_size * 24.0, 1.0e-9), real_t(0.0), real_t(1.0));
			vec3 shaded_rgb;
			real_t shaded_opacity;
			if (ms_body_slot[pick] == 0xFFFFFFFFu) {
				real_t nt_base = (pc.hydro_disk.model == 1u) ? nt_base_temperature(r_c, pm.w, spin_s) : -1.0;
				disk_shade_with_base(pc.primary_disk, pm.w, spin_s, range.x, range.y, r_c, az_c, g_doppler, time_val, detail, nt_base, shaded_rgb, shaded_opacity);
			} else {
				disk_shade(bodies[ms_body_slot[pick]].disk, pm.w, spin_s, range.x, range.y, r_c, az_c, g_doppler, time_val, detail, shaded_rgb, shaded_opacity);
			}
			redshift = g_doppler;
			status |= 4u;
			accum += throughput * rvec3(shaded_rgb);
			throughput *= (1.0 - shaded_opacity);
		}

		if (throughput > 0.01 && body_t <= absorb_t && body_t <= 1.0) {
			out_need_body = true;
			out_body_geom = ms_body_geom;
			out_body_throughput = throughput;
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
		for (uint i = 0u; i < ms_source_count; ++i) {
			rvec3 l = ms_to_local(i, x - ms_position_mass[i].xyz);
			real_t a = ms_axis_spin[i].w;
			real_t a2 = a * a;
			real_t z2 = l.z * l.z;
			real_t diff = dot(l, l) - a2;
			real_t disc = sqrt(diff * diff + 4.0 * a2 * z2);
			real_t r2_raw = (diff >= 0.0) ? (0.5 * (diff + disc)) : (2.0 * a2 * z2 / max(disc - diff, real_t(1e-30)));
			real_t r = sqrt(max(r2_raw, real_t(1e-24)));
			if (r < 6.0 * ms_position_mass[i].w) {
				throughput = 0.0;
			}
		}
	}

	if (escaped || throughput > 0.01) {
		rvec3 flow;
		rvec3 unused_momentum;
		ms_rhs(x, p, flow, unused_momentum);
		rvec3 dir_out = -flow / max(length(flow), 1.0e-12);
		bool exit_body_hit = false;
		if (bodies_traced) {
			BodyHitGeom exit_geom;
			vec4 exit_limb;
			exit_body_hit = intersect_bodies_geom(x, dir_out, 1e30, exit_geom, exit_limb, dir_out);
			if (exit_limb.a < 0.9999) {
				accum += throughput * rvec3(exit_limb.rgb);
				throughput *= real_t(exit_limb.a);
			}
			if (exit_body_hit) {
				out_need_body = true;
				out_body_geom = exit_geom;
				out_body_throughput = throughput;
				status |= 16u;
			}
		}
		if (!exit_body_hit) {
			out_need_sky = true;
			out_sky_dir = dir_out;
			out_sky_throughput = throughput;
			status |= 2u;
		}
	}

	accum_out = accum;
	status_out = status;
	iters_out = iters;
	redshift_out = redshift;
}

#else

bool attempt_analytic_space_skip_ds(
	inout vec2 ray_r, inout vec2 ray_th, inout vec2 ray_phi,
	inout vec2 ray_pr, inout vec2 ray_pth, inout vec2 ray_pphi,
	vec2 space_skip_radius, vec2 escape_radius, vec2 mass
) {
	if (ds_le(ray_r, space_skip_radius)) return false;
	vec2 sin_t, cos_t, sin_p, cos_p;
	ds_sincos(ray_th, sin_t, cos_t);
	ds_sincos(ray_phi, sin_p, cos_p);

	vec2 px = ds_mul(ray_r, ds_mul(sin_t, cos_p));
	vec2 py = ds_mul(ray_r, ds_mul(sin_t, sin_p));
	vec2 pz = ds_mul(ray_r, cos_t);

	vec2 local_radial = ds_div(ray_pr, ds_sqrt(ds_max(ds_sub(DS_ONE, ds_div(ds_mul(DS_TWO, mass), ray_r)), vec2(1e-6, 0.0))));
	vec2 r_pth = ds_mul(ray_r, ray_pth);
	vec2 r_st_pphi = ds_mul(ds_mul(ray_r, sin_t), ray_pphi);
	vec2 dx = ds_neg(ds_sub(ds_add(ds_mul(local_radial, ds_mul(sin_t, cos_p)), ds_mul(r_pth, ds_mul(cos_t, cos_p))), ds_mul(r_st_pphi, sin_p)));
	vec2 dy = ds_neg(ds_add(ds_add(ds_mul(local_radial, ds_mul(sin_t, sin_p)), ds_mul(r_pth, ds_mul(cos_t, sin_p))), ds_mul(r_st_pphi, cos_p)));
	vec2 dz = ds_neg(ds_sub(ds_mul(local_radial, cos_t), ds_mul(r_pth, sin_t)));

	vec2 dir_norm_sq = ds_add(ds_add(ds_mul(dx, dx), ds_mul(dy, dy)), ds_mul(dz, dz));
	if (dir_norm_sq.x <= 1e-30) return false;

	vec2 cross_x = ds_sub(ds_mul(py, dz), ds_mul(pz, dy));
	vec2 cross_y = ds_sub(ds_mul(pz, dx), ds_mul(px, dz));
	vec2 cross_z = ds_sub(ds_mul(px, dy), ds_mul(py, dx));
	vec2 cross_norm = ds_sqrt(ds_add(ds_add(ds_mul(cross_x, cross_x), ds_mul(cross_y, cross_y)), ds_mul(cross_z, cross_z)));
	vec2 dir_norm = ds_sqrt(dir_norm_sq);
	vec2 impact_rel = (dir_norm.x > 1e-30) ? ds_div(cross_norm, dir_norm) : DS_ZERO;
	if (impact_rel.x > mass.x * 0.05 && mass.x > 0.0) {
		vec2 impact_p = ds_max(impact_rel, ds_mul(mass, vec2(1e-6, 0.0)));
		vec2 ratio_mb = ds_div(mass, impact_p);
		vec2 pn2_factor = ds_add(DS_ONE, ds_mul(vec2(2.945243112740431, 0.0), ratio_mb));
		vec2 defl = ds_min(ds_mul(ds_mul(vec2(4.0, 0.0), ratio_mb), pn2_factor), vec2(0.6, 0.0));
		vec2 nx = ds_div(cross_x, cross_norm), ny = ds_div(cross_y, cross_norm), nz = ds_div(cross_z, cross_norm);
		vec2 wx = ds_sub(ds_mul(ny, dz), ds_mul(nz, dy));
		vec2 wy = ds_sub(ds_mul(nz, dx), ds_mul(nx, dz));
		vec2 wz = ds_sub(ds_mul(nx, dy), ds_mul(ny, dx));
		vec2 sin_a, cos_a;
		ds_sincos(defl, sin_a, cos_a);
		dx = ds_add(ds_mul(dx, cos_a), ds_mul(wx, sin_a));
		dy = ds_add(ds_mul(dy, cos_a), ds_mul(wy, sin_a));
		dz = ds_add(ds_mul(dz, cos_a), ds_mul(wz, sin_a));
	}

	vec2 p_dot_d = ds_add(ds_add(ds_mul(px, dx), ds_mul(py, dy)), ds_mul(pz, dz));
	vec2 p_dot_p = ds_add(ds_add(ds_mul(px, px), ds_mul(py, py)), ds_mul(pz, pz));
	vec2 two_a = ds_mul(DS_TWO, dir_norm_sq);
	vec2 b_coeff = ds_mul(DS_TWO, p_dot_d);

	vec2 t_skip = vec2(-1.0, 0.0);
	{
		vec2 c_c = ds_sub(p_dot_p, ds_mul(space_skip_radius, space_skip_radius));
		vec2 discr = ds_sub(ds_mul(b_coeff, b_coeff), ds_mul(ds_mul(vec2(4.0, 0.0), dir_norm_sq), c_c));
		if (discr.x >= 0.0) {
			vec2 sd = ds_sqrt(discr);
			vec2 t1 = ds_div(ds_sub(ds_neg(b_coeff), sd), two_a);
			vec2 t2 = ds_div(ds_add(ds_neg(b_coeff), sd), two_a);
			if (t1.x > 1e-9) t_skip = t1;
			if (t2.x > 1e-9 && (t_skip.x < 0.0 || ds_lt(t2, t_skip))) t_skip = t2;
		}
	}

	vec2 t_escape = vec2(-1.0, 0.0);
	{
		vec2 c_c = ds_sub(p_dot_p, ds_mul(escape_radius, escape_radius));
		vec2 discr = ds_sub(ds_mul(b_coeff, b_coeff), ds_mul(ds_mul(vec2(4.0, 0.0), dir_norm_sq), c_c));
		if (discr.x >= 0.0) {
			vec2 sd = ds_sqrt(discr);
			vec2 t1 = ds_div(ds_sub(ds_neg(b_coeff), sd), two_a);
			vec2 t2 = ds_div(ds_add(ds_neg(b_coeff), sd), two_a);
			if (t1.x > 1e-9) t_escape = t1;
			if (t2.x > 1e-9 && (t_escape.x < 0.0 || ds_lt(t2, t_escape))) t_escape = t2;
		}
	}

	vec2 t_leap = (t_skip.x > 0.0 && t_escape.x > 0.0) ? ds_min(t_skip, t_escape) : ((t_skip.x > 0.0) ? t_skip : t_escape);
	if (t_leap.x <= 1e-6) return false;

	vec2 new_px = ds_add(px, ds_mul(t_leap, dx));
	vec2 new_py = ds_add(py, ds_mul(t_leap, dy));
	vec2 new_pz = ds_add(pz, ds_mul(t_leap, dz));
	vec2 new_r = ds_sqrt(ds_add(ds_add(ds_mul(new_px, new_px), ds_mul(new_py, new_py)), ds_mul(new_pz, new_pz)));
	if (new_r.x <= 1e-9) return false;

	vec2 new_theta = ds_acos(ds_div(new_pz, new_r));
	vec2 new_phi = ds_atan2(new_py, new_px);
	vec2 new_sin_t = ds_sin(new_theta);
	vec2 safe_sin_t = (abs(new_sin_t.x) > 1e-9) ? new_sin_t : vec2(new_sin_t.x >= 0.0 ? 1e-9 : -1e-9, 0.0);

	vec2 new_local_f = ds_max(ds_sub(DS_ONE, ds_div(ds_mul(DS_TWO, mass), new_r)), vec2(1e-6, 0.0));
	vec2 inv_dir_len = ds_div(DS_ONE, ds_sqrt(dir_norm_sq));
	vec2 tx = ds_mul(dx, inv_dir_len), ty = ds_mul(dy, inv_dir_len), tz = ds_mul(dz, inv_dir_len);
	vec2 tr = ds_div(ds_add(ds_add(ds_mul(new_px, tx), ds_mul(new_py, ty)), ds_mul(new_pz, tz)), new_r);
	vec2 inv_sqf = ds_div(DS_ONE, ds_sqrt(new_local_f));
	vec2 new_pr = ds_neg(tr);
	vec2 new_pth = ds_mul(ds_neg(ds_div(ds_sub(ds_mul(tr, ds_div(new_pz, new_r)), tz), ds_mul(new_r, safe_sin_t))), inv_sqf);
	vec2 r2_sin2 = ds_mul(ds_mul(new_r, new_r), ds_mul(new_sin_t, new_sin_t));
	vec2 new_pphi = (abs(r2_sin2.x) > 1e-12) ? ds_mul(ds_neg(ds_div(ds_sub(ds_mul(new_px, ty), ds_mul(new_py, tx)), r2_sin2)), inv_sqf) : DS_ZERO;

	ray_r = new_r; ray_th = new_theta; ray_phi = new_phi;
	ray_pr = new_pr; ray_pth = new_pth; ray_pphi = new_pphi;
	return true;
}

ds_vec3 schwarzschild_null_accel_ds(ds_vec3 pos, vec2 h2, vec2 rs) {
	vec2 r2 = ds_max(dsv3_len2(pos), vec2(1e-30, 0.0));
	vec2 r = ds_sqrt(r2);
	vec2 coeff = ds_div(ds_mul(vec2(-1.5, 0.0), ds_mul(rs, h2)), ds_mul(ds_mul(r2, r2), r));
	return dsv3_scale(pos, coeff);
}

void schwarzschild_null_step_ds(
	inout vec2 ray_r, inout vec2 ray_th, inout vec2 ray_phi,
	inout vec2 ray_pr, inout vec2 ray_pth, inout vec2 ray_pphi,
	vec2 dt, vec2 rs
) {
	vec2 sin_t, cos_t;
	ds_sincos(ray_th, sin_t, cos_t);
	vec2 phi_red = ds_sub(ray_phi, ds_mul(DS_TWO_PI, ds_floor(ds_div(ds_add(ray_phi, DS_PI), DS_TWO_PI))));
	vec2 sin_p, cos_p;
	ds_sincos(phi_red, sin_p, cos_p);

	ds_vec3 pos = dsv3_scale(dsv3(ds_mul(sin_t, cos_p), ds_mul(sin_t, sin_p), cos_t), ray_r);
	vec2 r_pth = ds_mul(ray_r, ray_pth);
	vec2 r_st_pphi = ds_mul(ds_mul(ray_r, sin_t), ray_pphi);
	ds_vec3 vel = dsv3(
		ds_sub(ds_add(ds_mul(ray_pr, ds_mul(sin_t, cos_p)), ds_mul(r_pth, ds_mul(cos_t, cos_p))), ds_mul(r_st_pphi, sin_p)),
		ds_add(ds_add(ds_mul(ray_pr, ds_mul(sin_t, sin_p)), ds_mul(r_pth, ds_mul(cos_t, sin_p))), ds_mul(r_st_pphi, cos_p)),
		ds_sub(ds_mul(ray_pr, cos_t), ds_mul(r_pth, sin_t))
	);

	ds_vec3 ang = dsv3_cross(pos, vel);
	vec2 h2 = dsv3_len2(ang);
	vec2 half_dt = ds_mul(DS_HALF, dt);

	ds_vec3 k1x = vel, k1v = schwarzschild_null_accel_ds(pos, h2, rs);
	ds_vec3 p1 = dsv3_add(pos, dsv3_scale(k1x, half_dt)), v1 = dsv3_add(vel, dsv3_scale(k1v, half_dt));
	ds_vec3 k2x = v1, k2v = schwarzschild_null_accel_ds(p1, h2, rs);
	ds_vec3 p2 = dsv3_add(pos, dsv3_scale(k2x, half_dt)), v2 = dsv3_add(vel, dsv3_scale(k2v, half_dt));
	ds_vec3 k3x = v2, k3v = schwarzschild_null_accel_ds(p2, h2, rs);
	ds_vec3 p3 = dsv3_add(pos, dsv3_scale(k3x, dt)), v3 = dsv3_add(vel, dsv3_scale(k3v, dt));
	ds_vec3 k4x = v3, k4v = schwarzschild_null_accel_ds(p3, h2, rs);

	vec2 sixth = ds_div(dt, vec2(6.0, 0.0));
	pos = dsv3_add(pos, dsv3_scale(dsv3_add(dsv3_add(k1x, k4x), dsv3_scale(dsv3_add(k2x, k3x), DS_TWO)), sixth));
	vel = dsv3_add(vel, dsv3_scale(dsv3_add(dsv3_add(k1v, k4v), dsv3_scale(dsv3_add(k2v, k3v), DS_TWO)), sixth));

	vec2 rho2 = ds_add(ds_mul(pos.x, pos.x), ds_mul(pos.y, pos.y));
	vec2 rho = ds_sqrt(rho2);
	vec2 r_new = ds_sqrt(ds_add(rho2, ds_mul(pos.z, pos.z)));
	if (r_new.x < 1e-30) return;

	ray_r = r_new;
	ray_th = ds_atan2(rho, pos.z);
	ray_pr = ds_div(dsv3_dot(pos, vel), r_new);
	if (rho.x > 1e-10 * r_new.x) {
		vec2 phi_new = ds_atan2(pos.y, pos.x);
		vec2 delta = ds_sub(phi_new, ray_phi);
		delta = ds_sub(delta, ds_mul(DS_TWO_PI, ds_floor(ds_add(ds_div(delta, DS_TWO_PI), DS_HALF))));
		ray_phi = ds_add(ray_phi, delta);
		vec2 xy_dot = ds_add(ds_mul(pos.x, vel.x), ds_mul(pos.y, vel.y));
		ray_pth = ds_div(ds_sub(ds_mul(pos.z, xy_dot), ds_mul(rho2, vel.z)), ds_mul(ds_mul(r_new, r_new), rho));
		ray_pphi = ds_div(ds_sub(ds_mul(pos.x, vel.y), ds_mul(pos.y, vel.x)), rho2);
	} else {
		vec2 lat = ds_sqrt(ds_add(ds_mul(vel.x, vel.x), ds_mul(vel.y, vel.y)));
		if (lat.x > 0.0) {
			vec2 phi_new = ds_atan2(vel.y, vel.x);
			vec2 delta = ds_sub(phi_new, ray_phi);
			delta = ds_sub(delta, ds_mul(DS_TWO_PI, ds_floor(ds_add(ds_div(delta, DS_TWO_PI), DS_HALF))));
			ray_phi = ds_add(ray_phi, delta);
		}
		ray_pth = ds_div((pos.z.x >= 0.0) ? lat : ds_neg(lat), r_new);
		ray_pphi = DS_ZERO;
	}
}

vec2 kerr_newman_delta_ds(vec2 r, vec2 mass, vec2 a, vec2 rq2) {
	return ds_add(ds_sub(ds_mul(r, r), ds_mul(DS_TWO, ds_mul(mass, r))), ds_add(ds_mul(a, a), rq2));
}

vec2 kerr_isco_ds(vec2 mass, vec2 a) {
	vec2 a_star = ds_clamp(ds_div(a, mass), vec2(-0.9999999, 0.0), vec2(0.9999999, 0.0));
	vec2 abs_a = ds_abs(a_star);
	vec2 orbit_sign = (a_star.x >= 0.0) ? vec2(-1.0, 0.0) : DS_ONE;
	vec2 cbrt_term = ds_cbrt(ds_max(ds_sub(DS_ONE, ds_mul(abs_a, abs_a)), DS_ZERO));
	vec2 z1 = ds_add(DS_ONE, ds_mul(cbrt_term, ds_add(ds_cbrt(ds_add(DS_ONE, abs_a)), ds_cbrt(ds_sub(DS_ONE, abs_a)))));
	vec2 z2 = ds_sqrt(ds_add(ds_mul(vec2(3.0, 0.0), ds_mul(abs_a, abs_a)), ds_mul(z1, z1)));
	vec2 t_inner = ds_mul(ds_sub(vec2(3.0, 0.0), z1), ds_add(vec2(3.0, 0.0), ds_add(z1, ds_mul(DS_TWO, z2))));
	vec2 r_isco_over_m = ds_add(ds_add(vec2(3.0, 0.0), z2), ds_mul(orbit_sign, ds_sqrt(ds_max(t_inner, DS_ZERO))));
	return ds_mul(r_isco_over_m, mass);
}

void kerr_newman_zamo_frame_ds(
	vec2 r, vec2 theta, vec2 mass, vec2 a, vec2 rq2,
	out vec2 g00, out vec2 g03, out vec2 g11, out vec2 g22, out vec2 g33,
	out vec2 e0_t, out vec2 e0_phi, out vec2 e1_r, out vec2 e2_th, out vec2 e3_phi
) {
	vec2 sin_t;
	vec2 cos_t;
	ds_sincos(theta, sin_t, cos_t);
	vec2 sin2_t = ds_mul(sin_t, sin_t);
	vec2 cos2_t = ds_mul(cos_t, cos_t);
	vec2 safe_r = ds_max(r, vec2(1e-12, 0.0));
	vec2 inv_r = ds_div(DS_ONE, safe_r);
	vec2 inv_r2 = ds_mul(inv_r, inv_r);
	vec2 r2 = ds_mul(safe_r, safe_r);
	vec2 au = ds_mul(a, inv_r);
	vec2 au2 = ds_mul(au, au);
	vec2 rho2_r2 = ds_max(ds_add(DS_ONE, ds_mul(au2, cos2_t)), vec2(1e-12, 0.0));
	vec2 delta = kerr_newman_delta_ds(safe_r, mass, a, rq2);
	vec2 delta_r2 = ds_mul(delta, inv_r2);
	vec2 safe_delta_r2 = (abs(delta_r2.x) > 1e-30) ? delta_r2 : vec2(delta_r2.x >= 0.0 ? 1e-30 : -1e-30, 0.0);
	vec2 two_mr_minus_q2_r2 = ds_sub(ds_mul(DS_TWO, ds_mul(mass, inv_r)), ds_mul(rq2, inv_r2));
	vec2 r2pa2_r2 = ds_add(DS_ONE, au2);
	vec2 sigma_r4 = ds_sub(ds_mul(r2pa2_r2, r2pa2_r2), ds_mul(ds_mul(au2, delta_r2), sin2_t));

	g00 = ds_neg(ds_sub(DS_ONE, ds_div(two_mr_minus_q2_r2, rho2_r2)));
	g03 = ds_neg(ds_div(ds_mul(ds_mul(two_mr_minus_q2_r2, a), sin2_t), rho2_r2));
	g11 = ds_div(rho2_r2, safe_delta_r2);
	g22 = ds_mul(r2, rho2_r2);
	g33 = ds_div(ds_mul(ds_mul(sigma_r4, r2), sin2_t), rho2_r2);

	vec2 omega = ds_neg(ds_div(g03, ds_max(g33, vec2(1e-30, 0.0))));
	vec2 lapse_sq = ds_neg(ds_add(g00, ds_mul(omega, g03)));
	vec2 alpha = ds_sqrt(ds_max(lapse_sq, vec2(1e-30, 0.0)));
	e0_t = ds_div(DS_ONE, alpha);
	e0_phi = ds_div(omega, alpha);
	e1_r = ds_div(DS_ONE, ds_sqrt(ds_max(g11, vec2(1e-30, 0.0))));
	e2_th = ds_div(DS_ONE, ds_sqrt(ds_max(g22, vec2(1e-30, 0.0))));
	e3_phi = ds_div(DS_ONE, ds_sqrt(ds_max(g33, vec2(1e-30, 0.0))));
}

ds_vec4 kerr_newman_geodesic_derivative_ds(ds_vec4 u, vec2 r, vec2 theta, vec2 mass, vec2 a, vec2 rq2) {
	vec2 sin_t;
	vec2 cos_t;
	ds_sincos(theta, sin_t, cos_t);
	vec2 sin2_t = ds_mul(sin_t, sin_t);
	vec2 cos2_t = ds_mul(cos_t, cos_t);
	vec2 safe_r = ds_max(r, vec2(1e-12, 0.0));
	vec2 inv_r = ds_div(DS_ONE, safe_r);
	vec2 inv_r2 = ds_mul(inv_r, inv_r);
	vec2 r2 = ds_mul(safe_r, safe_r);
	vec2 a2 = ds_mul(a, a);
	vec2 au = ds_mul(a, inv_r);
	vec2 au2 = ds_mul(au, au);
	vec2 mu = ds_mul(mass, inv_r);
	vec2 rho2_r2 = ds_max(ds_add(DS_ONE, ds_mul(au2, cos2_t)), vec2(1e-12, 0.0));
	vec2 inv_rho2_r2 = ds_div(DS_ONE, rho2_r2);
	vec2 inv_rho4_r4 = ds_mul(inv_rho2_r2, inv_rho2_r2);
	vec2 delta = kerr_newman_delta_ds(safe_r, mass, a, rq2);
	vec2 delta_r2 = ds_mul(delta, inv_r2);
	vec2 safe_delta_r2 = (abs(delta_r2.x) > 1e-30) ? delta_r2 : vec2(delta_r2.x >= 0.0 ? 1e-30 : -1e-30, 0.0);
	vec2 inv_delta_r2 = ds_div(DS_ONE, safe_delta_r2);
	vec2 inv_rho2_delta_r4 = ds_mul(inv_rho2_r2, inv_delta_r2);
	vec2 two_mr_minus_q2_r2 = ds_sub(ds_mul(DS_TWO, mu), ds_mul(rq2, inv_r2));
	vec2 r2pa2_r2 = ds_add(DS_ONE, au2);

	vec2 d1_ratio = ds_mul(ds_mul(ds_sub(ds_mul(ds_mul(DS_TWO, mu), rho2_r2), ds_mul(DS_TWO, two_mr_minus_q2_r2)), inv_r), inv_rho4_r4);
	vec2 d1_g00 = d1_ratio;
	vec2 d1_g03 = ds_neg(ds_mul(ds_mul(a, sin2_t), d1_ratio));
	vec2 d1_delta_r = ds_mul(DS_TWO, ds_sub(DS_ONE, mu));
	vec2 d1_g11 = ds_mul(ds_mul(ds_sub(ds_mul(DS_TWO, delta_r2), ds_mul(rho2_r2, d1_delta_r)), inv_r), ds_mul(inv_delta_r2, inv_delta_r2));
	vec2 d1_g22 = ds_mul(DS_TWO, safe_r);
	vec2 sigma_r4 = ds_sub(ds_mul(r2pa2_r2, r2pa2_r2), ds_mul(ds_mul(au2, delta_r2), sin2_t));
	vec2 d1_sigma_r3 = ds_sub(ds_mul(vec2(4.0, 0.0), r2pa2_r2), ds_mul(ds_mul(au2, d1_delta_r), sin2_t));
	vec2 d1_g33 = ds_mul(ds_mul(safe_r, sin2_t), ds_mul(ds_sub(ds_mul(d1_sigma_r3, rho2_r2), ds_mul(DS_TWO, sigma_r4)), inv_rho4_r4));

	vec2 sin_cos = ds_mul(sin_t, cos_t);
	vec2 d2_rho2_r2 = ds_mul(ds_mul(vec2(-2.0, 0.0), au2), sin_cos);
	vec2 d2_g00 = ds_mul(ds_neg(ds_mul(two_mr_minus_q2_r2, d2_rho2_r2)), inv_rho4_r4);
	vec2 d2_g03 = ds_neg(ds_mul(ds_mul(a, two_mr_minus_q2_r2), ds_mul(ds_sub(ds_mul(ds_mul(DS_TWO, sin_cos), rho2_r2), ds_mul(sin2_t, d2_rho2_r2)), inv_rho4_r4)));
	vec2 d2_g11 = ds_mul(d2_rho2_r2, inv_delta_r2);
	vec2 d2_g22 = ds_mul(ds_mul(vec2(-2.0, 0.0), a2), sin_cos);
	vec2 d2_sigma_r4 = ds_mul(ds_mul(vec2(-2.0, 0.0), au2), ds_mul(delta_r2, sin_cos));
	vec2 d2_term_r6 = ds_sub(ds_add(ds_mul(ds_mul(DS_TWO, sin_cos), ds_mul(sigma_r4, rho2_r2)), ds_mul(sin2_t, ds_mul(d2_sigma_r4, rho2_r2))), ds_mul(ds_mul(sigma_r4, sin2_t), d2_rho2_r2));
	vec2 d2_g33 = ds_mul(r2, ds_mul(d2_term_r6, inv_rho4_r4));

	vec2 inv_g00 = ds_neg(ds_mul(sigma_r4, inv_rho2_delta_r4));
	vec2 inv_g03 = ds_neg(ds_mul(ds_mul(two_mr_minus_q2_r2, ds_mul(a, inv_r2)), inv_rho2_delta_r4));
	vec2 inv_g11 = ds_mul(delta_r2, inv_rho2_r2);
	vec2 inv_g22 = ds_mul(inv_r2, inv_rho2_r2);
	vec2 safe_sin2_t = ds_max(sin2_t, vec2(1e-12, 0.0));
	vec2 inv_g33 = ds_mul(ds_mul(ds_sub(delta_r2, ds_mul(au2, sin2_t)), inv_r2), ds_div(inv_rho2_delta_r4, safe_sin2_t));

	vec2 p0 = u.x;
	vec2 p1 = u.y;
	vec2 p2 = u.z;
	vec2 p3 = u.w;

	vec2 term0 = ds_add(ds_add(ds_mul(d1_g00, ds_mul(p1, p0)), ds_mul(d2_g00, ds_mul(p2, p0))), ds_add(ds_mul(d1_g03, ds_mul(p1, p3)), ds_mul(d2_g03, ds_mul(p2, p3))));
	vec2 sum_d1 = ds_add(ds_add(ds_mul(d1_g00, ds_mul(p0, p0)), ds_mul(d1_g11, ds_mul(p1, p1))), ds_add(ds_mul(d1_g22, ds_mul(p2, p2)), ds_add(ds_mul(d1_g33, ds_mul(p3, p3)), ds_mul(DS_TWO, ds_mul(d1_g03, ds_mul(p0, p3))))));
	vec2 term1 = ds_add(ds_mul(vec2(-0.5, 0.0), sum_d1), ds_add(ds_mul(d1_g11, ds_mul(p1, p1)), ds_mul(d2_g11, ds_mul(p2, p1))));
	vec2 sum_d2 = ds_add(ds_add(ds_mul(d2_g00, ds_mul(p0, p0)), ds_mul(d2_g11, ds_mul(p1, p1))), ds_add(ds_mul(d2_g22, ds_mul(p2, p2)), ds_add(ds_mul(d2_g33, ds_mul(p3, p3)), ds_mul(DS_TWO, ds_mul(d2_g03, ds_mul(p0, p3))))));
	vec2 term2 = ds_add(ds_mul(vec2(-0.5, 0.0), sum_d2), ds_add(ds_mul(d1_g22, ds_mul(p1, p2)), ds_mul(d2_g22, ds_mul(p2, p2))));
	vec2 term3 = ds_add(ds_add(ds_mul(d1_g03, ds_mul(p1, p0)), ds_mul(d2_g03, ds_mul(p2, p0))), ds_add(ds_mul(d1_g33, ds_mul(p1, p3)), ds_mul(d2_g33, ds_mul(p2, p3))));

	ds_vec4 acc;
	acc.x = ds_neg(ds_add(ds_mul(inv_g00, term0), ds_mul(inv_g03, term3)));
	acc.y = ds_neg(ds_mul(inv_g11, term1));
	acc.z = ds_neg(ds_mul(inv_g22, term2));
	acc.w = ds_neg(ds_add(ds_mul(inv_g03, term0), ds_mul(inv_g33, term3)));
	return acc;
}

void kerr_newman_rk4_step_ds(inout vec2 ray_r, inout vec2 ray_th, inout vec2 ray_phi, inout ds_vec4 u, vec2 dt, vec2 mass, vec2 a, vec2 rq2) {
	vec2 half_dt = ds_mul(DS_HALF, dt);
	ds_vec3 x0 = dsv3(ray_r, ray_th, ray_phi);
	ds_vec4 u0 = u;

	ds_vec3 k1x = dsv3(u0.y, u0.z, u0.w);
	ds_vec4 k1u = kerr_newman_geodesic_derivative_ds(u0, x0.x, x0.y, mass, a, rq2);

	ds_vec3 x1 = dsv3_add(x0, dsv3_scale(k1x, half_dt));
	ds_vec4 u1 = dsv4_add(u0, dsv4_scale(k1u, half_dt));
	ds_vec3 k2x = dsv3(u1.y, u1.z, u1.w);
	ds_vec4 k2u = kerr_newman_geodesic_derivative_ds(u1, x1.x, x1.y, mass, a, rq2);

	ds_vec3 x2 = dsv3_add(x0, dsv3_scale(k2x, half_dt));
	ds_vec4 u2 = dsv4_add(u0, dsv4_scale(k2u, half_dt));
	ds_vec3 k3x = dsv3(u2.y, u2.z, u2.w);
	ds_vec4 k3u = kerr_newman_geodesic_derivative_ds(u2, x2.x, x2.y, mass, a, rq2);

	ds_vec3 x3 = dsv3_add(x0, dsv3_scale(k3x, dt));
	ds_vec4 u3 = dsv4_add(u0, dsv4_scale(k3u, dt));
	ds_vec3 k4x = dsv3(u3.y, u3.z, u3.w);
	ds_vec4 k4u = kerr_newman_geodesic_derivative_ds(u3, x3.x, x3.y, mass, a, rq2);

	vec2 sixth = ds_div(dt, vec2(6.0, 0.0));
	ds_vec3 x_new = dsv3_add(x0, dsv3_scale(dsv3_add(dsv3_add(k1x, k4x), dsv3_scale(dsv3_add(k2x, k3x), DS_TWO)), sixth));
	ds_vec4 u_new = dsv4_add(u0, dsv4_scale(dsv4_add(dsv4_add(k1u, k4u), dsv4_scale(dsv4_add(k2u, k3u), DS_TWO)), sixth));
	ray_r = x_new.x; ray_th = x_new.y; ray_phi = x_new.z;
	u = u_new;
}

void ks_field_ds(ds_vec3 x, vec2 mass, vec2 a, out vec2 r, out vec2 h, out ds_vec3 k) {
	vec2 a2 = ds_mul(a, a);
	vec2 z2 = ds_mul(x.z, x.z);
	vec2 diff = ds_sub(dsv3_len2(x), a2);
	vec2 disc = ds_sqrt(ds_add(ds_mul(diff, diff), ds_mul(vec2(4.0, 0.0), ds_mul(a2, z2))));
	vec2 r2_raw = (diff.x >= 0.0)
		? ds_mul(DS_HALF, ds_add(diff, disc))
		: ds_div(ds_mul(DS_TWO, ds_mul(a2, z2)), ds_max(ds_sub(disc, diff), vec2(1e-30, 0.0)));
	vec2 r2 = ds_max(r2_raw, vec2(1e-12, 0.0));
	r = ds_sqrt(r2);
	vec2 u = ds_div(DS_ONE, r);
	vec2 u2 = ds_mul(u, u);
	vec2 azu = ds_mul(ds_mul(a, x.z), u2);
	vec2 den_r4 = ds_add(DS_ONE, ds_mul(azu, azu));
	vec2 au = ds_mul(a, u);
	vec2 rpa_r2 = ds_add(DS_ONE, ds_mul(au, au));
	h = ds_div(ds_mul(mass, u), den_r4);
	vec2 xu = ds_mul(x.x, u);
	vec2 yu = ds_mul(x.y, u);
	k = dsv3(ds_div(ds_add(xu, ds_mul(au, yu)), rpa_r2), ds_div(ds_sub(yu, ds_mul(au, xu)), rpa_r2), ds_mul(x.z, u));
}

void ks_source_terms_ds(ds_vec3 x, ds_vec3 p, vec2 mass, vec2 a, out ds_vec3 dx, out ds_vec3 dp) {
	vec2 r, h;
	ds_vec3 k;
	ks_field_ds(x, mass, a, r, h, k);
	vec2 u = ds_div(DS_ONE, r);
	vec2 u2 = ds_mul(u, u);
	vec2 xu = ds_mul(x.x, u), yu = ds_mul(x.y, u), zu = ds_mul(x.z, u), au = ds_mul(a, u);
	vec2 azu = ds_mul(ds_mul(a, x.z), u2);
	vec2 den_r4 = ds_add(DS_ONE, ds_mul(azu, azu));
	vec2 inv_den_r4 = ds_div(DS_ONE, den_r4);
	vec2 rpa_r2 = ds_add(DS_ONE, ds_mul(au, au));
	vec2 inv_rpa2_r4 = ds_div(DS_ONE, ds_mul(rpa_r2, rpa_r2));
	vec2 s = ds_add(dsv3_dot(k, p), DS_ONE);
	dx = dsv3_scale(k, ds_mul(vec2(-2.0, 0.0), ds_mul(h, s)));

	ds_vec3 dr = dsv3(ds_mul(xu, inv_den_r4), ds_mul(yu, inv_den_r4), ds_mul(ds_mul(rpa_r2, zu), inv_den_r4));
	vec2 bracket_r4 = ds_sub(ds_mul(vec2(3.0, 0.0), ds_mul(azu, azu)), DS_ONE);
	ds_vec3 dh = dsv3_scale(dr, ds_mul(ds_mul(mass, inv_den_r4), ds_mul(u2, ds_mul(bracket_r4, inv_den_r4))));
	dh.z = ds_sub(dh.z, ds_mul(ds_mul(ds_mul(DS_TWO, mass), ds_mul(ds_mul(au, au), ds_mul(zu, inv_den_r4))), ds_mul(u2, inv_den_r4)));

	vec2 nx_r2 = ds_add(xu, ds_mul(au, yu));
	vec2 ny_r2 = ds_sub(yu, ds_mul(au, xu));
	vec2 u_inv_rpa2 = ds_mul(u, inv_rpa2_r4);
	vec2 dk0 = ds_add(ds_add(
		ds_mul(ds_mul(ds_sub(ds_mul(ds_add(ds_mul(dr.x, xu), DS_ONE), rpa_r2), ds_mul(DS_TWO, ds_mul(nx_r2, dr.x))), u_inv_rpa2), p.x),
		ds_mul(ds_mul(ds_sub(ds_mul(ds_sub(ds_mul(dr.x, yu), au), rpa_r2), ds_mul(DS_TWO, ds_mul(ny_r2, dr.x))), u_inv_rpa2), p.y)),
		ds_mul(ds_neg(ds_mul(ds_mul(zu, u), dr.x)), p.z));
	vec2 dk1 = ds_add(ds_add(
		ds_mul(ds_mul(ds_sub(ds_mul(ds_add(ds_mul(dr.y, xu), au), rpa_r2), ds_mul(DS_TWO, ds_mul(nx_r2, dr.y))), u_inv_rpa2), p.x),
		ds_mul(ds_mul(ds_sub(ds_mul(ds_add(ds_mul(dr.y, yu), DS_ONE), rpa_r2), ds_mul(DS_TWO, ds_mul(ny_r2, dr.y))), u_inv_rpa2), p.y)),
		ds_mul(ds_neg(ds_mul(ds_mul(zu, u), dr.y)), p.z));
	vec2 dk2 = ds_add(ds_add(
		ds_mul(ds_mul(ds_sub(ds_mul(ds_mul(dr.z, xu), rpa_r2), ds_mul(DS_TWO, ds_mul(nx_r2, dr.z))), u_inv_rpa2), p.x),
		ds_mul(ds_mul(ds_sub(ds_mul(ds_mul(dr.z, yu), rpa_r2), ds_mul(DS_TWO, ds_mul(ny_r2, dr.z))), u_inv_rpa2), p.y)),
		ds_mul(ds_mul(ds_sub(DS_ONE, ds_mul(zu, dr.z)), u), p.z));
	dp = dsv3_add(dsv3_scale(dh, ds_mul(s, s)), dsv3_scale(dsv3(dk0, dk1, dk2), ds_mul(DS_TWO, ds_mul(h, s))));
}

void ks_rhs_ds(ds_vec3 x, ds_vec3 p, vec2 mass, vec2 a, out ds_vec3 dx, out ds_vec3 dp) {
	ds_vec3 pert;
	ks_source_terms_ds(x, p, mass, a, pert, dp);
	dx = dsv3_add(p, pert);
}

void ks_rk4_step_ds(inout ds_vec3 x, inout ds_vec3 p, vec2 dt, vec2 mass, vec2 a) {
	ds_vec3 k1x, k1p, k2x, k2p, k3x, k3p, k4x, k4p;
	ks_rhs_ds(x, p, mass, a, k1x, k1p);
	vec2 p_mag = dsv3_len(p);
	vec2 dp_mag = dsv3_len(k1p);
	vec2 p_bound = ds_mul(vec2(0.35, 0.0), ds_max(p_mag, DS_ONE));
	if (ds_gt(ds_mul(ds_abs(dt), dp_mag), p_bound)) {
		vec2 lim = ds_div(p_bound, ds_max(dp_mag, vec2(1e-30, 0.0)));
		dt = (dt.x < 0.0) ? ds_neg(lim) : lim;
	}
	vec2 hdt = ds_mul(DS_HALF, dt);
	ks_rhs_ds(dsv3_add(x, dsv3_scale(k1x, hdt)), dsv3_add(p, dsv3_scale(k1p, hdt)), mass, a, k2x, k2p);
	ks_rhs_ds(dsv3_add(x, dsv3_scale(k2x, hdt)), dsv3_add(p, dsv3_scale(k2p, hdt)), mass, a, k3x, k3p);
	ks_rhs_ds(dsv3_add(x, dsv3_scale(k3x, dt)), dsv3_add(p, dsv3_scale(k3p, dt)), mass, a, k4x, k4p);
	vec2 sixth = ds_div(dt, vec2(6.0, 0.0));
	x = dsv3_add(x, dsv3_scale(dsv3_add(dsv3_add(k1x, k4x), dsv3_scale(dsv3_add(k2x, k3x), DS_TWO)), sixth));
	p = dsv3_add(p, dsv3_scale(dsv3_add(dsv3_add(k1p, k4p), dsv3_scale(dsv3_add(k2p, k3p), DS_TWO)), sixth));
}

vec2 ks_metric_dot_ds(ds_vec4 a, ds_vec4 b, vec2 h, ds_vec3 k) {
	vec2 la = ds_add(a.x, dsv3_dot(k, dsv3(a.y, a.z, a.w)));
	vec2 lb = ds_add(b.x, dsv3_dot(k, dsv3(b.y, b.z, b.w)));
	return ds_add(ds_sub(dsv3_dot(dsv3(a.y, a.z, a.w), dsv3(b.y, b.z, b.w)), ds_mul(a.x, b.x)), ds_mul(DS_TWO, ds_mul(h, ds_mul(la, lb))));
}

ds_vec3 ks_initial_momentum_ds(ds_vec3 x, vec2 mass, vec2 a, ds_vec3 outward) {
	vec2 r, h;
	ds_vec3 k;
	ks_field_ds(x, mass, a, r, h, k);
	vec2 u0 = ds_div(DS_ONE, ds_sqrt(ds_max(ds_sub(DS_ONE, ds_mul(DS_TWO, h)), vec2(1e-6, 0.0))));
	vec2 shift = ds_mul(DS_TWO, ds_mul(h, ds_mul(u0, u0)));
	ds_vec4 e1 = dsv4(ds_mul(shift, k.x), DS_ONE, DS_ZERO, DS_ZERO);
	ds_vec4 e2 = dsv4(ds_mul(shift, k.y), DS_ZERO, DS_ONE, DS_ZERO);
	ds_vec4 e3 = dsv4(ds_mul(shift, k.z), DS_ZERO, DS_ZERO, DS_ONE);
	e1 = dsv4_scale(e1, ds_div(DS_ONE, ds_sqrt(ds_max(ks_metric_dot_ds(e1, e1, h, k), vec2(1e-30, 0.0)))));
	e2 = dsv4_sub(e2, dsv4_scale(e1, ks_metric_dot_ds(e2, e1, h, k)));
	e2 = dsv4_scale(e2, ds_div(DS_ONE, ds_sqrt(ds_max(ks_metric_dot_ds(e2, e2, h, k), vec2(1e-30, 0.0)))));
	e3 = dsv4_sub(e3, dsv4_scale(e1, ks_metric_dot_ds(e3, e1, h, k)));
	e3 = dsv4_sub(e3, dsv4_scale(e2, ks_metric_dot_ds(e3, e2, h, k)));
	e3 = dsv4_scale(e3, ds_div(DS_ONE, ds_sqrt(ds_max(ks_metric_dot_ds(e3, e3, h, k), vec2(1e-30, 0.0)))));
	ds_vec4 v = dsv4_sub(dsv4(u0, DS_ZERO, DS_ZERO, DS_ZERO), dsv4_add(dsv4_scale(e1, outward.x), dsv4_add(dsv4_scale(e2, outward.y), dsv4_scale(e3, outward.z))));
	vec2 lv = ds_add(v.x, dsv3_dot(k, dsv3(v.y, v.z, v.w)));
	vec2 pt = ds_add(ds_neg(v.x), ds_mul(DS_TWO, ds_mul(h, lv)));
	ds_vec3 p = dsv3_add(dsv3(v.y, v.z, v.w), dsv3_scale(k, ds_mul(DS_TWO, ds_mul(h, lv))));
	return dsv3_scale(p, ds_div(DS_ONE, ds_max(ds_neg(pt), vec2(1e-12, 0.0))));
}

float subsidiary_step_guard(vec3 pos) {
	if (pc.body_count == 0u) return 1.0;
	float nearest_ratio = 1e30;
	for (uint bi = 0u; bi < pc.body_count; ++bi) {
		if (bodies[bi].preset_3d != 8u) continue;
		float m_b = max(f64(bodies[bi].mass), 1e-9);
		float a_spin = clamp(f64(bodies[bi].spin_parameter), -0.9999, 0.9999) * m_b;
		float rh_b = m_b + sqrt(max(m_b * m_b - a_spin * a_spin, 0.0));
		ds_vec3 g_ax = source_spin_axis_ds(bi);
		ds_vec3 g_fx, g_fy;
		source_frame_ds(g_ax, g_fx, g_fy);
		vec3 rel = pos - body_center_f(bi);
		float eq_r = sqrt(rh_b * rh_b + a_spin * a_spin);
		nearest_ratio = min(nearest_ratio, length(vec3(dot(rel, dsv3_to_vec3(g_fx)) / eq_r, dot(rel, dsv3_to_vec3(g_fy)) / eq_r, dot(rel, dsv3_to_vec3(g_ax)) / max(rh_b, 1e-9))));
	}
	if (nearest_ratio > 1e29) return 1.0;
	return clamp(nearest_ratio / 8.0, 0.03, 1.0);
}

void apply_subsidiary_deflection_ds(inout vec2 ray_r, vec2 ray_th, vec2 ray_phi, inout vec2 ray_pr, inout vec2 ray_pth, inout vec2 ray_pphi, vec2 dt) {
	if (pc.body_count == 0u) return;
	ds_vec3 pos_ds = spherical_to_cartesian_ds(ray_r, ray_th, ray_phi);
	vec2 sin_t, cos_t, sin_p, cos_p;
	ds_sincos(ray_th, sin_t, cos_t);
	ds_sincos(ray_phi, sin_p, cos_p);
	float st = sin_t.x, ct = cos_t.x, sp = sin_p.x, cp = cos_p.x;
	vec3 v = vec3(
		ray_pr.x * st * cp + ray_r.x * ray_pth.x * ct * cp - ray_r.x * st * ray_pphi.x * sp,
		ray_pr.x * st * sp + ray_r.x * ray_pth.x * ct * sp + ray_r.x * st * ray_pphi.x * cp,
		ray_pr.x * ct - ray_r.x * ray_pth.x * st
	);
	float speed = length(v);
	if (speed < 1e-12) return;
	vec3 dir = v / speed;
	bool any_corr = false;

	for (uint bi = 0u; bi < pc.body_count; ++bi) {
		if (bodies[bi].preset_3d != 8u) continue;
		float m = max(f64(bodies[bi].mass), 1e-9);
		float a_spin = clamp(f64(bodies[bi].spin_parameter), -0.9999, 0.9999) * m;
		float rh = m + sqrt(max(m * m - a_spin * a_spin, 0.0));
		vec3 rel = dsv3_to_vec3(dsv3_sub(pos_ds, body_center_ds(bi)));
		float r_len = length(rel);
		ds_vec3 d_ax = source_spin_axis_ds(bi);
		ds_vec3 d_fx, d_fy;
		source_frame_ds(d_ax, d_fx, d_fy);
		vec3 ax_f = dsv3_to_vec3(d_ax);
		float eq_r = sqrt(rh * rh + a_spin * a_spin);
		if (length(vec3(dot(rel, dsv3_to_vec3(d_fx)) / eq_r, dot(rel, dsv3_to_vec3(d_fy)) / eq_r, dot(rel, ax_f) / rh)) < 1.5 || r_len > m * 2000.0) continue;
		float impact = length(rel - dot(rel, dir) * dir);
		if (impact < rh * 0.1) continue;
		vec3 cr = cross(rel, dir);
		float cn = length(cr);
		if (cn < 1e-12) continue;
		vec3 n_ax = cr / cn;
		float tot_d = min(max(2.0 * m * impact - 2.0 * a_spin * m * dot(ax_f, n_ax) + 5.890486225 * m * m, 0.0) * abs(dt.x) * speed / (r_len * r_len * r_len), 0.5);
		if (tot_d < 1e-14) continue;
		dir = normalize(dir * cos(tot_d) + cross(n_ax, dir) * sin(tot_d));
		any_corr = true;
	}
	if (!any_corr) return;
	ds_vec3 nv = dsv3_from_vec3(dir * speed);
	vec2 safe_st = (abs(sin_t.x) > 1e-9) ? sin_t : vec2(sin_t.x >= 0.0 ? 1e-9 : -1e-9, 0.0);
	ray_pr = ds_add(ds_add(ds_mul(nv.x, ds_mul(sin_t, cos_p)), ds_mul(nv.y, ds_mul(sin_t, sin_p))), ds_mul(nv.z, cos_t));
	ray_pth = ds_div(ds_sub(ds_add(ds_mul(nv.x, ds_mul(cos_t, cos_p)), ds_mul(nv.y, ds_mul(cos_t, sin_p))), ds_mul(nv.z, sin_t)), ds_max(ray_r, vec2(1e-9, 0.0)));
	ray_pphi = ds_div(ds_add(ds_mul(ds_neg(nv.x), sin_p), ds_mul(nv.y, cos_p)), ds_max(ds_mul(ray_r, safe_st), vec2(1e-9, 0.0)));
}

const uint MS_MAX = 16u;
shared ds_vec4 ms_position_mass[MS_MAX];
shared ds_vec4 ms_axis_spin[MS_MAX];
shared ds_vec4 ms_frame_x_horizon[MS_MAX];
shared ds_vec4 ms_frame_y_equatorial[MS_MAX];
shared vec2 ms_disk_inner[MS_MAX];
shared vec2 ms_disk_outer[MS_MAX];
shared uint ms_body_slot[MS_MAX];
shared uint ms_source_count;

vec2 ms_potential_cache[MS_MAX];
ds_vec3 ms_direction_cache[MS_MAX];

ds_vec3 ms_to_local(uint i, ds_vec3 d) {
	ds_vec3 fx = dsv3(ms_frame_x_horizon[i].x, ms_frame_x_horizon[i].y, ms_frame_x_horizon[i].z);
	ds_vec3 fy = dsv3(ms_frame_y_equatorial[i].x, ms_frame_y_equatorial[i].y, ms_frame_y_equatorial[i].z);
	ds_vec3 fz = dsv3(ms_axis_spin[i].x, ms_axis_spin[i].y, ms_axis_spin[i].z);
	return dsv3(dsv3_dot(d, fx), dsv3_dot(d, fy), dsv3_dot(d, fz));
}

ds_vec3 ms_to_world(uint i, ds_vec3 l) {
	ds_vec3 fx = dsv3(ms_frame_x_horizon[i].x, ms_frame_x_horizon[i].y, ms_frame_x_horizon[i].z);
	ds_vec3 fy = dsv3(ms_frame_y_equatorial[i].x, ms_frame_y_equatorial[i].y, ms_frame_y_equatorial[i].z);
	ds_vec3 fz = dsv3(ms_axis_spin[i].x, ms_axis_spin[i].y, ms_axis_spin[i].z);
	return dsv3_add(dsv3_scale(fx, l.x), dsv3_add(dsv3_scale(fy, l.y), dsv3_scale(fz, l.z)));
}

void ms_build_sources() {
	ms_source_count = 0u;
	bool primary_allowed = (pc.metric_type == 1u || pc.metric_type == 2u || pc.metric_type == 3u);
	if (pc.metric_type != 0u && !primary_allowed) return;
	vec2 raw_mass = ds_from_u64(pc.metric_mass);
	uint count = 0u;
	if (primary_allowed && raw_mass.x > 0.0) {
		vec2 m = raw_mass;
		vec2 a = (pc.metric_type == 1u) ? DS_ZERO : ds_clamp(ds_from_u64(pc.metric_spin), ds_mul(vec2(-0.999, 0.0), m), ds_mul(vec2(0.999, 0.0), m));
		vec2 rh = ds_add(m, ds_sqrt(ds_max(ds_sub(ds_mul(m, m), ds_mul(a, a)), DS_ZERO)));
		vec2 isco = kerr_isco_ds(m, a);
		vec2 inner = ds_mul(isco, ds_from_f(max(pc.primary_disk.inner_radius_scale, 1.0)));
		vec2 outer = ds_max(ds_mul(ds_from_f(pc.primary_disk.outer_radius_mass_units), m), ds_mul(inner, vec2(1.05, 0.0)));
		bool pd_on = pc.primary_disk.enabled > 0.5 && pc.hydro_disk.model != 2u;
		ms_position_mass[0] = dsv4(DS_ZERO, DS_ZERO, DS_ZERO, m);
		ms_axis_spin[0] = dsv4(DS_ZERO, DS_ZERO, DS_ONE, a);
		ms_frame_x_horizon[0] = dsv4(DS_ONE, DS_ZERO, DS_ZERO, rh);
		ms_frame_y_equatorial[0] = dsv4(DS_ZERO, DS_ONE, DS_ZERO, ds_sqrt(ds_add(ds_mul(rh, rh), ds_mul(a, a))));
		ms_disk_inner[0] = pd_on ? inner : vec2(-1.0, 0.0);
		ms_disk_outer[0] = pd_on ? outer : vec2(-1.0, 0.0);
		ms_body_slot[0] = 0xFFFFFFFFu;
		count = 1u;
	}
	for (uint bi = 0u; bi < pc.body_count && count < MS_MAX; ++bi) {
		if (bodies[bi].preset_3d != 8u) continue;
		vec2 mb = ds_max(ds_from_u64(bodies[bi].mass), vec2(1e-9, 0.0));
		vec2 ab = ds_mul(ds_clamp(ds_from_u64(bodies[bi].spin_parameter), vec2(-0.9999, 0.0), vec2(0.9999, 0.0)), mb);
		vec2 rhb = ds_add(mb, ds_sqrt(ds_max(ds_sub(ds_mul(mb, mb), ds_mul(ab, ab)), DS_ZERO)));
		ds_vec3 axis = source_spin_axis_ds(bi);
		ds_vec3 fx, fy;
		source_frame_ds(axis, fx, fy);
		vec2 isco_b = kerr_isco_ds(mb, ab);
		vec2 inner_b = ds_mul(isco_b, ds_from_f(max(bodies[bi].disk.inner_radius_scale, 1.0)));
		vec2 outer_b = ds_max(ds_mul(ds_from_f(bodies[bi].disk.outer_radius_mass_units), mb), ds_mul(inner_b, vec2(1.05, 0.0)));
		ds_vec3 bc = body_center_ds(bi);
		ms_position_mass[count] = dsv4(bc.x, bc.y, bc.z, mb);
		ms_axis_spin[count] = dsv4(axis.x, axis.y, axis.z, ab);
		ms_frame_x_horizon[count] = dsv4(fx.x, fx.y, fx.z, rhb);
		ms_frame_y_equatorial[count] = dsv4(fy.x, fy.y, fy.z, ds_sqrt(ds_add(ds_mul(rhb, rhb), ds_mul(ab, ab))));
		bool d_on = bodies[bi].disk.enabled > 0.5;
		ms_disk_inner[count] = d_on ? inner_b : vec2(-1.0, 0.0);
		ms_disk_outer[count] = d_on ? outer_b : vec2(-1.0, 0.0);
		ms_body_slot[count] = bi;
		++count;
	}
	ms_source_count = count;
}

void ms_rhs_ds(ds_vec3 x, ds_vec3 p, out ds_vec3 dx, out ds_vec3 dp) {
	dx = p;
	dp = dsv3_zero();
	for (uint i = 0u; i < ms_source_count; ++i) {
		ds_vec4 pm = ms_position_mass[i];
		ds_vec3 ldx, ldp;
		ks_source_terms_ds(ms_to_local(i, dsv3_sub(x, dsv3(pm.x, pm.y, pm.z))), ms_to_local(i, p), pm.w, ms_axis_spin[i].w, ldx, ldp);
		dx = dsv3_add(dx, ms_to_world(i, ldx));
		dp = dsv3_add(dp, ms_to_world(i, ldp));
	}
}

bool ms_inside_horizon_ds(ds_vec3 x);

bool ms_rk4_step_ds(inout ds_vec3 x, inout ds_vec3 p, inout vec2 dt) {
	ds_vec3 k1x, k1p, k2x, k2p, k3x, k3p, k4x, k4p;
	ms_rhs_ds(x, p, k1x, k1p);
	vec2 p_mag = dsv3_len(p);
	vec2 dp_mag = dsv3_len(k1p);
	vec2 p_bound = ds_mul(vec2(0.35, 0.0), ds_max(p_mag, DS_ONE));
	if (ds_gt(ds_mul(ds_abs(dt), dp_mag), p_bound)) {
		vec2 lim = ds_div(p_bound, ds_max(dp_mag, vec2(1e-30, 0.0)));
		dt = (dt.x < 0.0) ? ds_neg(lim) : lim;
	}
	vec2 hdt = ds_mul(DS_HALF, dt);
	ds_vec3 x2 = dsv3_add(x, dsv3_scale(k1x, hdt));
	ds_vec3 p2 = dsv3_add(p, dsv3_scale(k1p, hdt));
	if (dsv3_bad(x2) || ms_inside_horizon_ds(x2)) return false;
	ms_rhs_ds(x2, p2, k2x, k2p);
	ds_vec3 x3 = dsv3_add(x, dsv3_scale(k2x, hdt));
	ds_vec3 p3 = dsv3_add(p, dsv3_scale(k2p, hdt));
	if (dsv3_bad(x3) || ms_inside_horizon_ds(x3)) return false;
	ms_rhs_ds(x3, p3, k3x, k3p);
	ds_vec3 x4 = dsv3_add(x, dsv3_scale(k3x, dt));
	ds_vec3 p4 = dsv3_add(p, dsv3_scale(k3p, dt));
	if (dsv3_bad(x4) || ms_inside_horizon_ds(x4)) return false;
	ms_rhs_ds(x4, p4, k4x, k4p);
	vec2 sixth = ds_div(dt, vec2(6.0, 0.0));
	x = dsv3_add(x, dsv3_scale(dsv3_add(dsv3_add(k1x, k4x), dsv3_scale(dsv3_add(k2x, k3x), DS_TWO)), sixth));
	p = dsv3_add(p, dsv3_scale(dsv3_add(dsv3_add(k1p, k4p), dsv3_scale(dsv3_add(k2p, k3p), DS_TWO)), sixth));
	return true;
}

vec2 ms_metric_dot_ds(ds_vec4 a, ds_vec4 b, uint count) {
	ds_vec3 av = dsv3(a.y, a.z, a.w), bv = dsv3(b.y, b.z, b.w);
	vec2 val = ds_sub(dsv3_dot(av, bv), ds_mul(a.x, b.x));
	for (uint i = 0u; i < count; ++i) {
		vec2 la = ds_add(a.x, dsv3_dot(ms_direction_cache[i], av));
		vec2 lb = ds_add(b.x, dsv3_dot(ms_direction_cache[i], bv));
		val = ds_add(val, ds_mul(DS_TWO, ds_mul(ms_potential_cache[i], ds_mul(la, lb))));
	}
	return val;
}

ds_vec4 ms_lift_ds(ds_vec3 v, vec2 inv_l2, uint count) {
	vec2 shift = DS_ZERO;
	for (uint i = 0u; i < count; ++i) shift = ds_add(shift, ds_mul(ms_potential_cache[i], dsv3_dot(ms_direction_cache[i], v)));
	return dsv4(ds_mul(DS_TWO, ds_mul(shift, inv_l2)), v.x, v.y, v.z);
}

ds_vec3 ms_initial_momentum_ds(ds_vec3 x, ds_vec3 outward) {
	uint count = ms_source_count;
	vec2 pot_sum = DS_ZERO;
	for (uint i = 0u; i < count; ++i) {
		vec2 rad, pot;
		ds_vec3 ld;
		ds_vec4 pm = ms_position_mass[i];
		ks_field_ds(ms_to_local(i, dsv3_sub(x, dsv3(pm.x, pm.y, pm.z))), pm.w, ms_axis_spin[i].w, rad, pot, ld);
		ms_potential_cache[i] = pot;
		ms_direction_cache[i] = ms_to_world(i, ld);
		pot_sum = ds_add(pot_sum, pot);
	}
	vec2 inv_l2 = ds_div(DS_ONE, ds_max(ds_sub(DS_ONE, ds_mul(DS_TWO, pot_sum)), vec2(1e-6, 0.0)));
	vec2 u0 = ds_sqrt(inv_l2);
	ds_vec4 e1 = ms_lift_ds(dsv3(DS_ONE, DS_ZERO, DS_ZERO), inv_l2, count);
	ds_vec4 e2 = ms_lift_ds(dsv3(DS_ZERO, DS_ONE, DS_ZERO), inv_l2, count);
	ds_vec4 e3 = ms_lift_ds(dsv3(DS_ZERO, DS_ZERO, DS_ONE), inv_l2, count);
	e1 = dsv4_scale(e1, ds_div(DS_ONE, ds_sqrt(ds_max(ms_metric_dot_ds(e1, e1, count), vec2(1e-30, 0.0)))));
	e2 = dsv4_sub(e2, dsv4_scale(e1, ms_metric_dot_ds(e2, e1, count)));
	e2 = dsv4_scale(e2, ds_div(DS_ONE, ds_sqrt(ds_max(ms_metric_dot_ds(e2, e2, count), vec2(1e-30, 0.0)))));
	e3 = dsv4_sub(e3, dsv4_scale(e1, ms_metric_dot_ds(e3, e1, count)));
	e3 = dsv4_sub(e3, dsv4_scale(e2, ms_metric_dot_ds(e3, e2, count)));
	e3 = dsv4_scale(e3, ds_div(DS_ONE, ds_sqrt(ds_max(ms_metric_dot_ds(e3, e3, count), vec2(1e-30, 0.0)))));
	ds_vec4 v = dsv4_sub(dsv4(u0, DS_ZERO, DS_ZERO, DS_ZERO), dsv4_add(dsv4_scale(e1, outward.x), dsv4_add(dsv4_scale(e2, outward.y), dsv4_scale(e3, outward.z))));
	ds_vec3 vv = dsv3(v.y, v.z, v.w);
	ds_vec3 mom = vv;
	vec2 tc = ds_neg(v.x);
	for (uint i = 0u; i < count; ++i) {
		vec2 lv = ds_add(v.x, dsv3_dot(ms_direction_cache[i], vv));
		vec2 two_p_lv = ds_mul(DS_TWO, ds_mul(ms_potential_cache[i], lv));
		tc = ds_add(tc, two_p_lv);
		mom = dsv3_add(mom, dsv3_scale(ms_direction_cache[i], two_p_lv));
	}
	return dsv3_scale(mom, ds_div(DS_ONE, ds_max(ds_neg(tc), vec2(1e-12, 0.0))));
}

bool ms_inside_horizon_ds(ds_vec3 x) {
	for (uint i = 0u; i < ms_source_count; ++i) {
		ds_vec4 pm = ms_position_mass[i];
		ds_vec3 l = ms_to_local(i, dsv3_sub(x, dsv3(pm.x, pm.y, pm.z)));
		vec2 a = ms_axis_spin[i].w, a2 = ds_mul(a, a), z2 = ds_mul(l.z, l.z);
		vec2 diff = ds_sub(dsv3_len2(l), a2);
		vec2 disc = ds_sqrt(ds_add(ds_mul(diff, diff), ds_mul(vec2(4.0, 0.0), ds_mul(a2, z2))));
		vec2 r2_raw = (diff.x >= 0.0) ? ds_mul(DS_HALF, ds_add(diff, disc)) : ds_div(ds_mul(DS_TWO, ds_mul(a2, z2)), ds_max(ds_sub(disc, diff), vec2(1e-30, 0.0)));
		vec2 r2 = ds_max(r2_raw, vec2(1e-24, 0.0));
		vec2 r = ds_sqrt(r2), rh = ms_frame_x_horizon[i].w;
		if (r.x <= rh.x * 1.0005 || (ds_add(ds_sub(r2, ds_mul(DS_TWO, ds_mul(pm.w, r))), a2)).x <= 0.0) return true;
	}
	return false;
}

bool ms_horizon_entry_ds(uint i, ds_vec3 from, ds_vec3 to, out vec2 t) {
	t = vec2(2.0, 0.0);
	ds_vec4 pm = ms_position_mass[i];
	ds_vec3 orig = dsv3(pm.x, pm.y, pm.z);
	vec2 inv_eq = ds_div(DS_ONE, ds_max(ds_mul(ms_frame_y_equatorial[i].w, vec2(1.0005, 0.0)), vec2(1.0e-12, 0.0)));
	vec2 inv_pol = ds_div(DS_ONE, ds_max(ds_mul(ms_frame_x_horizon[i].w, vec2(1.0005, 0.0)), vec2(1.0e-12, 0.0)));
	ds_vec3 ls = ms_to_local(i, dsv3_sub(from, orig));
	ds_vec3 le = ms_to_local(i, dsv3_sub(to, orig));
	ds_vec3 s = dsv3(ds_mul(ls.x, inv_eq), ds_mul(ls.y, inv_eq), ds_mul(ls.z, inv_pol));
	ds_vec3 e = dsv3(ds_mul(le.x, inv_eq), ds_mul(le.y, inv_eq), ds_mul(le.z, inv_pol));
	ds_vec3 d = dsv3_sub(e, s);
	vec2 c = ds_sub(dsv3_len2(s), DS_ONE);
	if (c.x <= 0.0) { t = DS_ZERO; return true; }
	vec2 qa = dsv3_len2(d);
	if (qa.x <= 1.0e-30) { if (ds_le(dsv3_len2(e), DS_ONE)) { t = DS_HALF; return true; } return false; }
	vec2 qb = ds_mul(DS_TWO, dsv3_dot(s, d));
	vec2 discr = ds_sub(ds_mul(qb, qb), ds_mul(vec2(4.0, 0.0), ds_mul(qa, c)));
	vec2 two_qa = ds_mul(DS_TWO, qa);
	if (discr.x >= 0.0) {
		vec2 sd = ds_sqrt(discr);
		vec2 t1 = ds_div(ds_sub(ds_neg(qb), sd), two_qa);
		vec2 t2 = ds_div(ds_add(ds_neg(qb), sd), two_qa);
		if (t1.x >= 0.0 && ds_le(t1, DS_ONE)) { t = t1; return true; }
		if (t2.x >= 0.0 && ds_le(t2, DS_ONE)) { t = t2; return true; }
	}
	if (ds_le(dsv3_len2(e), DS_ONE)) { t = ds_clamp(ds_div(ds_neg(qb), two_qa), DS_ZERO, DS_ONE); return true; }
	return false;
}

bool ms_disk_crossing_ds(uint i, ds_vec3 from, ds_vec3 to, ds_vec3 p_from, ds_vec3 p_to, out vec2 t, out vec2 radius, out vec2 azimuth, out vec2 lz) {
	t = vec2(2.0, 0.0); radius = DS_ZERO; azimuth = DS_ZERO; lz = DS_ZERO;
	if (ms_disk_inner[i].x < 0.0) return false;
	ds_vec4 pm = ms_position_mass[i];
	ds_vec3 orig = dsv3(pm.x, pm.y, pm.z);
	ds_vec3 ls = ms_to_local(i, dsv3_sub(from, orig));
	ds_vec3 le = ms_to_local(i, dsv3_sub(to, orig));
	vec2 dz = ds_sub(le.z, ls.z);
	if (ls.z.x * le.z.x > 0.0 || abs(dz.x) <= 1.0e-15) return false;
	vec2 s = ds_clamp(ds_div(ds_abs(ls.z), ds_abs(dz)), DS_ZERO, DS_ONE);
	ds_vec3 c = dsv3_add(ls, dsv3_scale(dsv3_sub(le, ls), s));
	vec2 spin = ms_axis_spin[i].w;
	vec2 r = ds_sqrt(ds_max(ds_sub(ds_add(ds_mul(c.x, c.x), ds_mul(c.y, c.y)), ds_mul(spin, spin)), DS_ZERO));
	if (ds_lt(r, ms_disk_inner[i]) || ds_gt(r, ms_disk_outer[i]) || ds_le(r, ds_mul(ms_frame_x_horizon[i].w, vec2(1.02, 0.0)))) return false;
	ds_vec3 pl = ms_to_local(i, dsv3_add(p_from, dsv3_scale(dsv3_sub(p_to, p_from), s)));
	t = s; radius = r;
	azimuth = ds_sub(ds_atan2(c.y, c.x), ds_atan2(spin, ds_max(r, vec2(1.0e-12, 0.0))));
	lz = ds_div(ds_sub(ds_mul(c.x, pl.y), ds_mul(c.y, pl.x)), ds_max(dsv3_len(pl), vec2(1.0e-30, 0.0)));
	return true;
}

void trace_multi_source_ds(
	ds_vec3 ray_dir, out vec3 accum_out, out uint status_out, out uint iters_out, out float redshift_out,
	out bool out_need_body, out BodyHitGeom out_body_geom, out float out_body_throughput,
	out bool out_need_sky, out ds_vec3 out_sky_dir, out float out_sky_throughput
) {
	out_need_body = false;
	out_body_throughput = 0.0;
	out_need_sky = false;
	out_sky_dir = ray_dir;
	out_sky_throughput = 0.0;
	vec2 obs_r = ds_max(ds_from_u64(pc.observer_position_xy.zw), vec2(1e-6, 0.0));
	vec2 obs_th = ds_clamp(ds_from_u64(pc.observer_position_zw.xy), vec2(0.001, 0.0), ds_sub(DS_PI, vec2(0.001, 0.0)));
	ds_vec3 origin = spherical_to_cartesian_ds(obs_r, obs_th, ds_from_u64(pc.observer_position_zw.zw));
	ds_vec3 x = origin;
	vec3 accum = vec3(0.0);
	float throughput = 1.0, redshift = 1.0;
	uint status = 0u, iters = 0u;
	bool escaped = false;
	if (ms_inside_horizon_ds(x)) { accum_out = accum; status_out = 1u; iters_out = 0u; redshift_out = 0.0; return; }

	ds_vec3 p = ms_initial_momentum_ds(x, ray_dir);
	bool has_primary_source = (ms_source_count > 0u && ms_body_slot[0] == 0xFFFFFFFFu);
	bool bodies_traced = ((SPEC_SPECIALIZED == 0u) || (SPEC_HAS_BODIES != 0u)) && ((pc.render_flags & (1u << 12)) != 0u) && pc.body_count > 0u;
	bool dm_on = ((SPEC_SPECIALIZED == 0u) || (SPEC_HAS_DARK_MATTER != 0u)) && pc.dark_matter.halo_count > 0u && pc.dark_matter.flags != 0u;
	uint eff_hydro = (SPEC_SPECIALIZED != 0u) ? SPEC_HYDRO_DISK_MODEL : pc.hydro_disk.model;
	bool eff_pd = ((SPEC_SPECIALIZED == 0u) || (SPEC_HAS_PRIMARY_DISK != 0u)) && (pc.primary_disk.enabled > 0.5);
	bool torus_on = has_primary_source && eff_pd && eff_hydro == 2u;
	bool jet_on = has_primary_source && ((SPEC_SPECIALIZED == 0u) || (SPEC_HAS_JET != 0u)) && (pc.jet.enabled > 0.5);
	float p_mass = has_primary_source ? ms_position_mass[0].w.x : 0.0;
	float p_spin = has_primary_source ? ms_axis_spin[0].w.x : 0.0;
	float ang_px = f64(pc.field_of_view_rad) / max(float(pc.screen_width), 1.0);
	vec2 escape_r_ds = ds_from_u64(pc.escape_radius);
	vec2 min_st_ds = ds_from_u64(pc.min_step_size);
	vec2 max_st_ds = ds_from_u64(pc.max_step_size);
	vec2 step_f_ds = ds_from_u64(pc.step_size_factor);
	vec2 far_sc_ds = ds_from_u64(pc.far_field_step_scale);
	float time_f = f64(pc.time);
	vec2 crossing_t[MS_MAX], c_rad[MS_MAX], c_az[MS_MAX], c_lz[MS_MAX];

	for (uint step = 0u; step < pc.max_integration_steps && throughput > 0.01; ++step) {
		iters = step + 1u;
		if (ds_ge(dsv3_len(x), escape_r_ds)) { escaped = true; break; }
		if (ms_inside_horizon_ds(x)) { status |= 1u; throughput = 0.0; break; }

		vec2 scale_ds = vec2(1.0e30, 0.0);
		vec2 min_r_dist_ds = vec2(1.0e30, 0.0);
		vec2 far_blend_ds = DS_ONE;
		for (uint i = 0u; i < ms_source_count; ++i) {
			ds_vec4 pm_i = ms_position_mass[i];
			vec2 rh_i = ms_frame_x_horizon[i].w;
			vec2 a = ms_axis_spin[i].w;
			vec2 a2 = ds_mul(a, a);
			ds_vec3 l = ms_to_local(i, dsv3_sub(x, dsv3(pm_i.x, pm_i.y, pm_i.z)));
			vec2 z2 = ds_mul(l.z, l.z);
			vec2 diff = ds_sub(dsv3_len2(l), a2);
			vec2 disc = ds_sqrt(ds_add(ds_mul(diff, diff), ds_mul(vec2(4.0, 0.0), ds_mul(a2, z2))));
			vec2 r2_raw = (diff.x >= 0.0) ? ds_mul(DS_HALF, ds_add(diff, disc)) : ds_div(ds_mul(DS_TWO, ds_mul(a2, z2)), ds_max(ds_sub(disc, diff), vec2(1.0e-30, 0.0)));
			vec2 r2 = ds_max(r2_raw, vec2(1.0e-24, 0.0));
			vec2 r = ds_sqrt(r2);
			vec2 r_dist = ds_max(ds_sub(r, rh_i), ds_mul(vec2(1.0e-5, 0.0), pm_i.w));
			min_r_dist_ds = ds_min(min_r_dist_ds, r_dist);
			scale_ds = ds_min(scale_ds, ds_min(ds_sqrt(ds_mul(r, r_dist)), ds_mul(vec2(0.35, 0.0), r_dist)));
			vec2 far_denom = ds_max(ds_mul(vec2(80.0, 0.0), rh_i), vec2(1.0e-9, 0.0));
			far_blend_ds = ds_min(far_blend_ds, ds_clamp(ds_div(ds_sub(r, ds_mul(vec2(20.0, 0.0), rh_i)), far_denom), DS_ZERO, DS_ONE));
		}
		vec2 far_factor_ds = ds_add(DS_ONE, ds_mul(ds_sub(far_sc_ds, DS_ONE), far_blend_ds));
		vec2 local_min_st_ds = ds_min(min_st_ds, ds_mul(vec2(0.15, 0.0), min_r_dist_ds));
		vec2 dt_mag_ds = ds_clamp(ds_mul(ds_mul(step_f_ds, scale_ds), far_factor_ds), local_min_st_ds, ds_mul(max_st_ds, far_factor_ds));
		if (dm_on) dt_mag_ds = ds_min(dt_mag_ds, ds_from_f(dark_matter_step_limit(dsv3_to_vec3(x))));
		vec2 dt = ds_neg(dt_mag_ds);

		ds_vec3 x_prev = x, p_prev = p;
		if (!ms_rk4_step_ds(x, p, dt)) { status |= 1u; throughput = 0.0; break; }
		if (dsv3_bad(x) || dsv3_bad(p)) { status |= 1u; throughput = 0.0; break; }
		if (dm_on) {
			ds_vec3 mid = dsv3_scale(dsv3_add(x_prev, x), DS_HALF);
			p = dark_matter_kick_ds(mid, p, dt);
			accum += throughput * dark_matter_emission(dsv3_to_vec3(mid), dsv3_len(dsv3_sub(x, x_prev)).x);
		}
		ds_vec3 seg = dsv3_sub(x, x_prev);
		float seg_len = dsv3_len(seg).x;
		if (seg_len <= 1e-12) continue;

		vec2 absorb_t = vec2(2.0, 0.0);
		for (uint i = 0u; i < ms_source_count; ++i) {
			vec2 ht;
			if (ms_horizon_entry_ds(i, x_prev, x, ht)) absorb_t = ds_min(absorb_t, ht);
			vec2 ct, cr, caz, clz;
			if (ms_disk_crossing_ds(i, x_prev, x, p_prev, p, ct, cr, caz, clz)) {
				crossing_t[i] = ct; c_rad[i] = cr; c_az[i] = caz; c_lz[i] = clz;
			} else crossing_t[i] = vec2(-1.0, 0.0);
		}
		vec2 body_t = vec2(2.0, 0.0);
		BodyHitGeom ms_body_geom;
		if (bodies_traced) {
			vec4 seg_limb;
			ds_vec3 seg_dir = dsv3_scale(seg, ds_div(DS_ONE, dsv3_len(seg)));
			ds_vec3 bent_dir = seg_dir;
			if (intersect_bodies_geom(x_prev, seg_dir, seg_len, ms_body_geom, seg_limb, bent_dir)) {
				body_t = ds_div(ms_body_geom.t_ds, dsv3_len(seg));
			} else if (dsv3_len2(dsv3_sub(bent_dir, seg_dir)).x > float(R_DIR_BENT_EPS)) {
				p = rotate_between_unit_dirs_ds(p, seg_dir, bent_dir);
			}
			if (seg_limb.a < 0.9999) {
				accum += throughput * seg_limb.rgb;
				throughput *= seg_limb.a;
			}
		}
		vec2 limit_t = ds_min(absorb_t, body_t);
		vec2 clip_t = ds_min(limit_t, DS_ONE);
		if (clip_t.x > 0.0 && (torus_on || jet_on)) {
			ds_vec3 x_clipped = ds_lt(clip_t, DS_ONE) ? dsv3_add(x_prev, dsv3_scale(seg, clip_t)) : x;
			if (torus_on) {
				vec3 xp = dsv3_to_vec3(x_prev), pp = dsv3_to_vec3(p_prev);
				vec3 torus_rgb; float torus_op, torus_z;
				torus_integrate_segment(x_prev, x_clipped, xp.x * pp.y - xp.y * pp.x, p_mass, p_spin, torus_rgb, torus_op, torus_z);
				if (torus_op > 1e-6) { status |= 4u; redshift = torus_z; accum += throughput * torus_rgb; throughput *= (1.0 - torus_op); }
			}
			if (jet_on && throughput > 0.01) {
				vec3 jet_rgb; float jet_tr;
				if (jet_integrate_segment(x_prev, x_clipped, jet_rgb, jet_tr)) { accum += throughput * jet_rgb; throughput *= jet_tr; status |= 32u; }
			}
		}
		for (uint pass = 0u; pass < ms_source_count && throughput > 0.01; ++pass) {
			uint pick = MS_MAX; vec2 best = limit_t;
			for (uint i = 0u; i < ms_source_count; ++i) if (crossing_t[i].x >= 0.0 && ds_lt(crossing_t[i], best)) { best = crossing_t[i]; pick = i; }
			if (pick == MS_MAX) break;
			crossing_t[pick] = vec2(-1.0, 0.0);
			ds_vec4 pm = ms_position_mass[pick];
			float spin_s = ms_axis_spin[pick].w.x;
			vec2 r_c = c_rad[pick], az_c = c_az[pick], lz_c = c_lz[pick];
			float g_dop = disk_redshift_ds(pm.w, ms_axis_spin[pick].w, r_c, lz_c);
			float vd = max(dsv3_len(dsv3_sub(origin, dsv3(pm.x, pm.y, pm.z))).x, 1e-9);
			float detail = clamp((2.0 * ms_frame_x_horizon[pick].w.x / vd) / max(ang_px * 24.0, 1e-9), 0.0, 1.0);
			vec3 s_rgb; float s_op;
			if (ms_body_slot[pick] == 0xFFFFFFFFu) {
				float nt_base = (pc.hydro_disk.model == 1u) ? nt_base_temperature(r_c.x, pm.w.x, spin_s) : -1.0;
				disk_shade_with_base(pc.primary_disk, pm.w.x, spin_s, ms_disk_inner[0].x, ms_disk_outer[0].x, r_c.x, az_c.x, g_dop, time_f, detail, nt_base, s_rgb, s_op);
			} else {
				disk_shade(bodies[ms_body_slot[pick]].disk, pm.w.x, spin_s, ms_disk_inner[pick].x, ms_disk_outer[pick].x, r_c.x, az_c.x, g_dop, time_f, detail, s_rgb, s_op);
			}
			redshift = g_dop; status |= 4u; accum += throughput * s_rgb; throughput *= (1.0 - s_op);
		}
		if (throughput > 0.01 && ds_le(body_t, absorb_t) && ds_le(body_t, DS_ONE)) { out_need_body = true; out_body_geom = ms_body_geom; out_body_throughput = throughput; status |= 16u; throughput = 0.0; break; }
		if (ds_le(absorb_t, DS_ONE)) { status |= 1u; throughput = 0.0; break; }
	}
	if (!escaped && (status & 1u) == 0u && throughput > 0.01) {
		for (uint i = 0u; i < ms_source_count; ++i) {
			ds_vec4 pm = ms_position_mass[i];
			vec3 l = dsv3_to_vec3(ms_to_local(i, dsv3_sub(x, dsv3(pm.x, pm.y, pm.z))));
			float a = ms_axis_spin[i].w.x, a2 = a * a, z2 = l.z * l.z, diff = dot(l, l) - a2;
			float disc = sqrt(diff * diff + 4.0 * a2 * z2);
			float r2_raw = (diff >= 0.0) ? (0.5 * (diff + disc)) : (2.0 * a2 * z2 / max(disc - diff, 1e-30));
			if (sqrt(max(r2_raw, 1e-24)) < 6.0 * pm.w.x) throughput = 0.0;
		}
	}
	if (escaped || throughput > 0.01) {
		ds_vec3 flow, unused_m;
		ms_rhs_ds(x, p, flow, unused_m);
		ds_vec3 dir_out = dsv3_norm(dsv3_neg(flow));
		bool exit_hit = false;
		if (bodies_traced) {
			BodyHitGeom exit_geom;
			vec4 exit_limb;
			exit_hit = intersect_bodies_geom(x, dir_out, 1e30, exit_geom, exit_limb, dir_out);
			if (exit_limb.a < 0.9999) { accum += throughput * exit_limb.rgb; throughput *= exit_limb.a; }
			if (exit_hit) { out_need_body = true; out_body_geom = exit_geom; out_body_throughput = throughput; status |= 16u; }
		}
		if (!exit_hit) { out_need_sky = true; out_sky_dir = dir_out; out_sky_throughput = throughput; status |= 2u; }
	}
	accum_out = accum; status_out = status; iters_out = iters; redshift_out = redshift;
}

#endif
