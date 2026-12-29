#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)

real_t g_ltb_present = 0.0;

struct SphericalMetric {
	rvec3 g;
	rvec3 dg_t;
	rvec3 dg_r;
	real_t s;
	real_t ds_t;
	real_t ds_r;
	bool regular;
};

struct LtbShell {
	real_t radius;
	real_t velocity;
	real_t curvature;
	bool regular;
};

struct LtbState {
	real_t radius;
	real_t velocity;
	real_t radius_r;
	real_t velocity_r;
	real_t radius_rr;
	real_t curvature;
	real_t curvature_r;
	bool regular;
};

real_t ltb_eta_minus_trig(real_t eta, real_t s) {
	real_t e2 = eta * eta;
	if (e2 < 0.04) {
		return eta * e2 / 6.0 * (1.0 + s * e2 / 20.0 * (1.0 + s * e2 / 42.0 * (1.0 + s * e2 / 72.0)));
	}
	if (s > 0.0) {
		return 0.5 * (R_EXP(eta) - R_EXP(-eta)) - eta;
	}
	rvec2 sc = R_SINCOS(eta);
	return eta - sc.x;
}

real_t ltb_one_minus_trig(real_t eta, real_t s) {
	real_t e2 = eta * eta;
	if (e2 < 0.04) {
		return 0.5 * e2 * (1.0 + s * e2 / 12.0 * (1.0 + s * e2 / 30.0 * (1.0 + s * e2 / 56.0)));
	}
	if (s > 0.0) {
		return 0.5 * (R_EXP(eta) + R_EXP(-eta)) - 1.0;
	}
	rvec2 sc = R_SINCOS(eta);
	return 1.0 - sc.y;
}

real_t ltb_solve_eta(real_t y, real_t s) {
	if (!(y > 0.0)) return 0.0;
	real_t bound = R_CBRT(6.0 * y);
	real_t eta = (s > 0.0) ? min(bound, R_LOG(2.0 * y + 2.0 * bound + 1.0)) : R_PI;
	for (int i = 0; i < 40; ++i) {
		real_t slope = ltb_one_minus_trig(eta, s);
		if (slope < 1.0e-18) break;
		real_t update = (ltb_eta_minus_trig(eta, s) - y) / slope;
		eta = max(eta - update, 0.0);
#ifdef RELATIVISTIC_FP32
		if (abs(update) < 1.0e-7 * max(eta, 1.0e-3)) break;
#else
		if (abs(update) < 1.0e-14 * max(eta, 1.0e-3)) break;
#endif
	}
	return eta;
}

real_t ltb_omega(real_t r) {
	real_t width = max(real_t(pc.cosmology.ltb_void_width), 1.0e-9);
	real_t radius = real_t(pc.cosmology.ltb_void_radius);
	real_t inner = real_t(pc.cosmology.ltb_omega_inner);
	real_t outer = real_t(pc.cosmology.ltb_omega_outer);
	real_t step_value = (1.0 - R_TANH((r - radius) / (2.0 * width))) / (1.0 + R_TANH(radius / (2.0 * width)));
	return outer + (inner - outer) * step_value;
}

real_t ltb_omega_derivative(real_t r) {
	real_t width = max(real_t(pc.cosmology.ltb_void_width), 1.0e-9);
	real_t radius = real_t(pc.cosmology.ltb_void_radius);
	real_t t = R_TANH((r - radius) / (2.0 * width));
	real_t norm = 1.0 + R_TANH(radius / (2.0 * width));
	return (real_t(pc.cosmology.ltb_omega_inner) - real_t(pc.cosmology.ltb_omega_outer)) * (-(1.0 - t * t) / (2.0 * width)) / norm;
}

real_t ltb_age(real_t omega) {
	real_t h0 = real_t(pc.cosmology.ltb_hubble0);
	real_t d = 1.0 - omega;
	if (abs(d) < 1.0e-9) return 2.0 / (3.0 * h0);
	real_t c = (2.0 - omega) / omega;
	if (d > 0.0) {
		real_t eta = R_LOG(max(c, 1.0) + sqrt(max(c * c - 1.0, 0.0)));
		return omega / (2.0 * h0 * d * sqrt(d)) * ltb_eta_minus_trig(eta, 1.0);
	}
	real_t eta = R_ACOS(clamp(c, -1.0, 1.0));
	for (int i = 0; i < 2; ++i) {
		rvec2 sc = R_SINCOS(eta);
		if (abs(sc.x) > 1.0e-6) eta += (sc.y - c) / sc.x;
	}
	return omega / (2.0 * h0 * (-d) * sqrt(-d)) * ltb_eta_minus_trig(clamp(eta, 0.0, R_TWO_PI), -1.0);
}

LtbShell ltb_shell(real_t r, real_t t) {
	real_t h0 = real_t(pc.cosmology.ltb_hubble0);
	real_t omega = ltb_omega(r);
	real_t d = 1.0 - omega;
	LtbShell shell;
	shell.radius = 1.0e-9;
	shell.velocity = 0.0;
	shell.curvature = h0 * h0 * d * r * r;
	shell.regular = false;
	real_t tau = t - (g_ltb_present - ltb_age(omega));
	if (!(tau > 1.0e-9)) return shell;
	real_t areal;
	if (abs(d) < 1.0e-9) {
		areal = r * R_CBRT(2.25 * h0 * h0 * tau * tau);
	} else if (d > 0.0) {
		real_t scale = omega / (2.0 * h0 * d * sqrt(d));
		real_t eta = ltb_solve_eta(tau / scale, 1.0);
		areal = r * omega / (2.0 * d) * ltb_one_minus_trig(eta, 1.0);
	} else {
		real_t scale = omega / (2.0 * h0 * (-d) * sqrt(-d));
		real_t eta = ltb_solve_eta(min(tau / scale, R_PI), -1.0);
		areal = r * omega / (2.0 * (-d)) * ltb_one_minus_trig(eta, -1.0);
	}
	shell.radius = max(areal, 1.0e-12);
	shell.velocity = sqrt(max(h0 * h0 * omega * r * r * r / shell.radius + shell.curvature, 0.0));
	shell.regular = true;
	return shell;
}

LtbState ltb_state(real_t r, real_t t) {
	real_t h0 = real_t(pc.cosmology.ltb_hubble0);
#ifdef RELATIVISTIC_FP32
	real_t h = 1.5e-2 * max(r, 1.0);
#else
	real_t h = 5.0e-3 * max(r, 1.0);
#endif
	real_t rc = max(r, 2.0 * h);
	LtbShell center = ltb_shell(rc, t);
	LtbShell plus = ltb_shell(rc + h, t);
	LtbShell minus = ltb_shell(rc - h, t);
	LtbShell at_point = (r >= 2.0 * h) ? center : ltb_shell(max(r, 1.0e-9), t);
	LtbState state;
	state.regular = at_point.regular && center.regular && plus.regular && minus.regular;
	state.radius = at_point.radius;
	state.velocity = at_point.velocity;
	state.curvature = at_point.curvature;
	real_t rs = max(r, 1.0e-9);
	real_t omega = ltb_omega(rs);
	state.curvature_r = h0 * h0 * (-ltb_omega_derivative(rs) * rs * rs + 2.0 * (1.0 - omega) * rs);
	state.radius_r = (plus.radius - minus.radius) / (2.0 * h);
	state.velocity_r = (plus.velocity - minus.velocity) / (2.0 * h);
	state.radius_rr = (plus.radius - 2.0 * center.radius + minus.radius) / (h * h);
	return state;
}

real_t ltb_comoving_radius(real_t areal_target, real_t t) {
	real_t r = areal_target;
	for (int i = 0; i < 8; ++i) {
		LtbState state = ltb_state(r, t);
		if (!state.regular || abs(state.radius_r) < 1.0e-9) break;
		real_t update = (state.radius - areal_target) / state.radius_r;
		r = max(r - update, 1.0e-6);
#ifdef RELATIVISTIC_FP32
		if (abs(update) < 1.0e-6 * max(r, 1.0)) break;
#else
		if (abs(update) < 1.0e-10 * max(r, 1.0)) break;
#endif
	}
	return r;
}

real_t spherical_mass_at(real_t v) {
	real_t m0 = max(PC_REAL(metric_mass), 1.0e-4);
	real_t cubed = m0 * m0 * m0 - 3.0 * real_t(pc.cosmology.evaporation_rate) * v;
	return max(R_CBRT(max(cubed, 1.0e-12)), 1.0e-4);
}

real_t spherical_horizon_radius(uint kind, real_t t) {
	if (kind == 13u) return 2.0 * spherical_mass_at(t);
	if (kind == 14u || kind == 15u || kind == 16u) return 2.0 * max(PC_REAL(metric_mass), 1.0e-4);
	return 0.0;
}

SphericalMetric spherical_metric_at(uint kind, real_t t, real_t r) {
	SphericalMetric m;
	m.g = rvec3(-1.0, 0.0, 1.0);
	m.dg_t = rvec3(0.0);
	m.dg_r = rvec3(0.0);
	m.s = max(abs(r), 1.0e-9);
	m.ds_t = 0.0;
	m.ds_r = 1.0;
	m.regular = true;
	if (kind == 10u) {
		LtbState state = ltb_state(m.s, t);
		real_t one = max(1.0 + state.curvature, 1.0e-9);
		m.regular = state.regular;
		m.g = rvec3(-1.0, 0.0, state.radius_r * state.radius_r / one);
		m.dg_t = rvec3(0.0, 0.0, 2.0 * state.radius_r * state.velocity_r / one);
		m.dg_r = rvec3(0.0, 0.0, 2.0 * state.radius_r * state.radius_rr / one - state.radius_r * state.radius_r * state.curvature_r / (one * one));
		m.s = state.radius;
		m.ds_t = state.velocity;
		m.ds_r = state.radius_r;
		return m;
	}
	if (kind == 16u) {
		real_t coordinate_radius = m.s;
		teves_spherical_terms(coordinate_radius, m.g, m.dg_r, m.s, m.ds_r);
		return m;
	}
	real_t rr = m.s;
	real_t mass0 = max(PC_REAL(metric_mass), 1.0e-4);
	if (kind == 13u) {
		real_t mass = spherical_mass_at(t);
		real_t rate = -real_t(pc.cosmology.evaporation_rate) / (mass * mass);
		m.g = rvec3(-(1.0 - 2.0 * mass / rr), 1.0, 0.0);
		m.dg_t = rvec3(2.0 * rate / rr, 0.0, 0.0);
		m.dg_r = rvec3(-2.0 * mass / (rr * rr), 0.0, 0.0);
	} else if (kind == 14u) {
		real_t rs = 2.0 * mass0;
		m.g = rvec3(-(1.0 - rs / rr), 1.0, 0.0);
		m.dg_r = rvec3(-rs / (rr * rr), 0.0, 0.0);
	} else {
		real_t rs = 2.0 * mass0;
		m.g = rvec3(-(1.0 - rs / rr), sqrt(rs / rr), 1.0);
		m.dg_r = rvec3(-rs / (rr * rr), -0.5 * sqrt(rs) / (rr * sqrt(rr)), 0.0);
	}
	return m;
}

real_t spherical_dot(rvec3 g, rvec2 a, rvec2 b) {
	return g.x * a.x * b.x + g.y * (a.x * b.y + a.y * b.x) + g.z * a.y * b.y;
}

void spherical_frame(SphericalMetric m, out rvec2 u, out rvec2 e) {
	real_t gtt = min(m.g.x, -1.0e-12);
	real_t ut = 1.0 / sqrt(-gtt);
	real_t er = 1.0 / sqrt(max(m.g.z - m.g.y * m.g.y / gtt, 1.0e-12));
	u = rvec2(ut, 0.0);
	e = rvec2(-m.g.y * er / gtt, er);
}

void spherical_plane_dirs(real_t psi, rvec3 e_radial, rvec3 e_tangent, out rvec3 radial_hat, out rvec3 tangent_hat) {
	real_t reduced = psi - R_TWO_PI * floor(psi / R_TWO_PI + 0.5);
	rvec2 sc = R_SINCOS(reduced);
	radial_hat = sc.y * e_radial + sc.x * e_tangent;
	tangent_hat = -sc.x * e_radial + sc.y * e_tangent;
}

void spherical_rhs(uint kind, real_t t, real_t r, rvec2 k, real_t l, out rvec2 dk, out real_t dpsi, out bool regular) {
	SphericalMetric m = spherical_metric_at(kind, t, r);
	regular = m.regular;
	real_t det = m.g.x * m.g.z - m.g.y * m.g.y;
	if (abs(det) < 1.0e-30) det = (det < 0.0) ? -1.0e-30 : 1.0e-30;
	rvec3 inv = rvec3(m.g.z, -m.g.y, m.g.x) / det;
	rvec3 d[2];
	d[0] = m.dg_t;
	d[1] = m.dg_r;
	real_t kv[2];
	kv[0] = k.x;
	kv[1] = k.y;
	real_t ds[2];
	ds[0] = m.ds_t;
	ds[1] = m.ds_r;
	real_t s = max(m.s, 1.0e-12);
	real_t centrifugal = l * l / (s * s * s);
	real_t acc[2];
	for (int a = 0; a < 2; ++a) {
		real_t sum = 0.0;
		for (int b = 0; b < 2; ++b) {
			for (int c = 0; c < 2; ++c) {
				real_t gamma_sum = 0.0;
				for (int e = 0; e < 2; ++e) {
					gamma_sum += inv[a + e] * (d[b][e + c] + d[c][e + b] - d[e][b + c]);
				}
				sum -= 0.5 * gamma_sum * kv[b] * kv[c];
			}
			sum += centrifugal * inv[a + b] * ds[b];
		}
		acc[a] = sum;
	}
	dk = rvec2(acc[0], acc[1]);
	dpsi = l / (s * s);
}

bool spherical_rk4(uint kind, inout real_t t, inout real_t r, inout real_t psi, inout rvec2 k, real_t l, real_t h) {
	rvec2 x0 = rvec2(t, r);
	rvec2 dk1;
	rvec2 dk2;
	rvec2 dk3;
	rvec2 dk4;
	real_t dp1;
	real_t dp2;
	real_t dp3;
	real_t dp4;
	bool ok1;
	bool ok2;
	bool ok3;
	bool ok4;
	spherical_rhs(kind, x0.x, x0.y, k, l, dk1, dp1, ok1);
	rvec2 x2 = x0 + 0.5 * h * k;
	rvec2 k2 = k + 0.5 * h * dk1;
	spherical_rhs(kind, x2.x, x2.y, k2, l, dk2, dp2, ok2);
	rvec2 x3 = x0 + 0.5 * h * k2;
	rvec2 k3 = k + 0.5 * h * dk2;
	spherical_rhs(kind, x3.x, x3.y, k3, l, dk3, dp3, ok3);
	rvec2 x4 = x0 + h * k3;
	rvec2 k4 = k + h * dk3;
	spherical_rhs(kind, x4.x, x4.y, k4, l, dk4, dp4, ok4);
	real_t sixth = h / 6.0;
	rvec2 advanced = x0 + sixth * (k + 2.0 * k2 + 2.0 * k3 + k4);
	k += sixth * (dk1 + 2.0 * dk2 + 2.0 * dk3 + dk4);
	psi += sixth * (dp1 + 2.0 * dp2 + 2.0 * dp3 + dp4);
	t = advanced.x;
	r = advanced.y;
	return ok1 && ok2 && ok3 && ok4;
}

void trace_spherical_spacetime(
	rvec3 ray_dir, out rvec3 accum_out, out uint status_out, out uint iters_out, out real_t redshift_out,
	out bool out_need_body, out BodyHitGeom out_body_geom, out real_t out_body_throughput,
	out bool out_need_sky, out rvec3 out_sky_dir, out real_t out_sky_throughput
) {
	out_need_body = false;
	out_body_throughput = 0.0;
	out_need_sky = false;
	out_sky_dir = ray_dir;
	out_sky_throughput = 0.0;
	uint kind = effective_metric_type();
	real_t mass = max(PC_REAL(metric_mass), 1.0e-4);
	rvec4 obs_pos = PC_OBS_POS();
	real_t obs_r = max(obs_pos.y, 1.0e-6);
	real_t obs_th = clamp(obs_pos.z, 0.001, R_PI - 0.001);
	real_t obs_ph = obs_pos.w;
	rvec3 obs_cart = spherical_to_cartesian(obs_r, obs_th, obs_ph);
	rvec3 e_radial = obs_cart / max(length(obs_cart), 1.0e-12);
	rvec3 direction = ray_dir / max(length(ray_dir), 1.0e-12);
	real_t n_radial = dot(direction, e_radial);
	rvec3 lateral = direction - n_radial * e_radial;
	real_t n_tangent = length(lateral);
	rvec3 e_tangent;
	if (n_tangent > 1.0e-12) {
		e_tangent = lateral / n_tangent;
	} else {
		rvec3 helper = (abs(e_radial.z) < 0.9) ? rvec3(0.0, 0.0, 1.0) : rvec3(1.0, 0.0, 0.0);
		e_tangent = normalize(cross(helper, e_radial));
		n_tangent = 0.0;
	}
	rvec3 plane_normal = cross(e_radial, e_tangent);

	real_t t = 0.0;
	real_t r = obs_r;
	g_ltb_present = 0.0;
	if (kind == 10u) {
		g_ltb_present = max(ltb_age(real_t(pc.cosmology.ltb_omega_inner)), ltb_age(real_t(pc.cosmology.ltb_omega_outer)));
		t = g_ltb_present;
		r = ltb_comoving_radius(obs_r, t);
	} else if (kind == 16u) {
		r = teves_coordinate_radius(obs_r);
	}

	SphericalMetric start = spherical_metric_at(kind, t, r);
	rvec2 start_u;
	rvec2 start_e;
	spherical_frame(start, start_u, start_e);
	rvec2 k = -start_u + n_radial * start_e;
	real_t l = start.s * n_tangent;
	real_t psi = 0.0;

	bool has_disk = (kind >= 13u) && pc.primary_disk.enabled > 0.5;
	real_t disk_inner = 6.0 * mass * real_t(max(pc.primary_disk.inner_radius_scale, 1.0));
	real_t disk_outer = max(real_t(pc.primary_disk.outer_radius_mass_units) * mass, disk_inner * 1.05);
	bool bodies_traced = ((pc.render_flags & (1u << 12)) != 0u) && pc.body_count > 0u && ((pc.render_flags & (1u << 17)) == 0u);
	bool dark_active = pc.dark_matter.halo_count > 0u && pc.dark_matter.flags != 0u;
	bool need_cart = bodies_traced || has_disk || dark_active;

	real_t escape_r = PC_REAL(escape_radius);
	real_t step_factor = PC_REAL(step_size_factor);
	real_t min_step = PC_REAL(min_step_size);
	real_t max_step = PC_REAL(max_step_size);
	real_t far_scale = PC_REAL(far_field_step_scale);
	real_t time_val = PC_REAL(time);
	rvec3 accum = rvec3(0.0);
	real_t throughput = 1.0;
	uint status = 0u;
	uint iters = 0u;
	real_t redshift_rec = 1.0;
	bool exited = false;
	rvec3 prev_cart = obs_cart;
	bool sph_pending_body = false;
	BodyHitGeom sph_body_geom;
	real_t sph_body_throughput = 0.0;

	for (uint step = 0u; step < pc.max_integration_steps && throughput > 0.01; ++step) {
		iters = step + 1u;
		SphericalMetric current = spherical_metric_at(kind, t, r);
		if (!current.regular) {
			status = 1u;
			throughput = 0.0;
			break;
		}
		real_t horizon = spherical_horizon_radius(kind, t);
		if (horizon > 0.0 && r <= horizon * 1.0001) {
			status = 1u;
			throughput = 0.0;
			break;
		}
		if (current.s >= escape_r) {
			exited = true;
			break;
		}

		real_t dt_mag;
		if (horizon > 0.0) {
			real_t r_scale = max(r - horizon, 0.02 * mass);
			real_t far_factor = 1.0 + (far_scale - 1.0) * clamp((r - 20.0 * horizon) / max(80.0 * horizon, 1.0e-9), 0.0, 1.0);
			dt_mag = clamp(step_factor * sqrt(r * r_scale) * far_factor, min_step, max_step * far_scale);
		} else {
			real_t hubble = abs(current.ds_t) / max(current.s, 1.0e-9);
			real_t scale = min(current.s, 0.1 / max(hubble, 1.0e-6));
			dt_mag = clamp(step_factor * scale, min_step, max_step * far_scale);
		}
		if (dark_active) {
			dt_mag = min(dt_mag, dark_matter_step_limit(prev_cart));
		}

		rvec2 k_before = k;
		bool regular = spherical_rk4(kind, t, r, psi, k, l, dt_mag);
		if (!regular || any(isnan(k)) || any(isinf(k)) || isnan(r) || isinf(r) || isnan(psi) || isinf(psi)) {
			status = 1u;
			throughput = 0.0;
			break;
		}
		if (r < 0.0) {
			r = -r;
			k.y = -k.y;
			psi += R_PI;
		}

		if (need_cart) {
			SphericalMetric after = spherical_metric_at(kind, t, r);
			rvec3 radial_hat;
			rvec3 tangent_hat;
			spherical_plane_dirs(psi, e_radial, e_tangent, radial_hat, tangent_hat);
			rvec3 cart = after.s * radial_hat;

			if (dark_active) {
				rvec3 middle = 0.5 * (prev_cart + cart);
				accum += throughput * rvec3(dark_matter_emission(middle, length(cart - prev_cart)));
				rvec2 frame_u;
				rvec2 frame_e;
				spherical_frame(after, frame_u, frame_e);
				real_t omega = spherical_dot(after.g, k, frame_u);
				real_t radial_part = spherical_dot(after.g, k, frame_e);
				real_t tangent_part = l / max(after.s, 1.0e-12);
				real_t norm = length(rvec2(radial_part, tangent_part));
				if (norm > 1.0e-12) {
					rvec3 look = (radial_part * radial_hat + tangent_part * tangent_hat) / norm;
					rvec3 kicked = dark_matter_kick(middle, look, dt_mag);
					rvec2 plane = rvec2(dot(kicked, radial_hat), dot(kicked, tangent_hat));
					real_t plane_norm = length(plane);
					if (plane_norm > 1.0e-12) {
						real_t new_radial = omega * plane.x / plane_norm;
						real_t new_tangent = omega * plane.y / plane_norm;
						k = -omega * frame_u + new_radial * frame_e;
						l = after.s * new_tangent;
					}
				}
			}

			if (bodies_traced) {
				rvec3 segment = cart - prev_cart;
				real_t segment_length = length(segment);
				if (segment_length > 1.0e-12) {
					vec4 seg_limb;
					rvec3 seg_dir = segment / segment_length;
					rvec3 bent_dir = seg_dir;
					bool seg_hit = intersect_bodies_geom(prev_cart, seg_dir, segment_length, sph_body_geom, seg_limb, bent_dir);
					if (seg_limb.a < 0.9999) {
						accum += throughput * rvec3(seg_limb.rgb);
						throughput *= real_t(seg_limb.a);
					}
					if (seg_hit) {
						sph_pending_body = true;
						sph_body_throughput = throughput;
						status |= 16u;
						throughput = 0.0;
						break;
					}
					if (dot(bent_dir - seg_dir, bent_dir - seg_dir) > real_t(R_DIR_BENT_EPS)) {
						rvec2 frame_u;
						rvec2 frame_e;
						spherical_frame(after, frame_u, frame_e);
						real_t omega = spherical_dot(after.g, k, frame_u);
						rvec2 plane = rvec2(dot(bent_dir, radial_hat), dot(bent_dir, tangent_hat));
						real_t plane_norm = length(plane);
						if (plane_norm > 1.0e-12) {
							real_t new_radial = omega * plane.x / plane_norm;
							real_t new_tangent = omega * plane.y / plane_norm;
							k = -omega * frame_u + new_radial * frame_e;
							l = after.s * new_tangent;
						}
					}
				}
			}

			if (has_disk) {
				real_t energy = max(abs(current.g.x * k_before.x + current.g.y * k_before.y), 1.0e-12);
				real_t l_over_e = -l * plane_normal.z / energy;
				if (pc.hydro_disk.model == 2u) {
					vec3 torus_rgb;
					real_t torus_opacity;
					real_t torus_redshift;
					torus_integrate_segment(prev_cart, cart, l_over_e, mass, 0.0, torus_rgb, torus_opacity, torus_redshift);
					if (torus_opacity > 1.0e-6) {
						status |= 4u;
						redshift_rec = torus_redshift;
						accum += throughput * rvec3(torus_rgb);
						throughput *= (1.0 - torus_opacity);
					}
				} else if (prev_cart.z * cart.z <= 0.0) {
					real_t z_span = abs(prev_cart.z) + abs(cart.z);
					real_t s_cross = (z_span > 1.0e-15) ? abs(prev_cart.z) / z_span : 0.5;
					rvec3 cross_pos = prev_cart + s_cross * (cart - prev_cart);
					real_t r_cross = length(cross_pos.xy);
					if (r_cross >= disk_inner && r_cross <= disk_outer && r_cross > horizon * 1.02) {
						real_t azimuth = R_ATAN2(cross_pos.y, cross_pos.x);
						real_t g_doppler = disk_redshift(mass, 0.0, r_cross, l_over_e);
						real_t nt_base = (pc.hydro_disk.model == 1u) ? nt_base_temperature(r_cross, mass, 0.0) : -1.0;
						vec3 shaded_rgb;
						real_t shaded_opacity;
						disk_shade_with_base(pc.primary_disk, mass, 0.0, disk_inner, disk_outer, r_cross, azimuth, g_doppler, time_val, 1.0, nt_base, shaded_rgb, shaded_opacity);
						status |= 4u;
						redshift_rec = g_doppler;
						accum += throughput * rvec3(shaded_rgb);
						throughput *= (1.0 - shaded_opacity);
					}
				}
			}
			if (((SPEC_SPECIALIZED == 0u) || (SPEC_HAS_JET != 0u)) && pc.jet.enabled > 0.5 && kind >= 13u) {
				vec3 jet_rgb;
				real_t jet_tr;
				if (jet_integrate_segment(prev_cart, cart, jet_rgb, jet_tr)) {
					accum += throughput * rvec3(jet_rgb);
					throughput *= jet_tr;
					status |= 32u;
				}
			}
			prev_cart = cart;
		}
	}

	if (exited) {
		SphericalMetric final_metric = spherical_metric_at(kind, t, r);
		rvec2 final_u;
		rvec2 final_e;
		spherical_frame(final_metric, final_u, final_e);
		real_t omega = spherical_dot(final_metric.g, k, final_u);
		real_t radial_part = spherical_dot(final_metric.g, k, final_e);
		real_t tangent_part = l / max(final_metric.s, 1.0e-12);
		real_t norm = max(length(rvec2(radial_part, tangent_part)), 1.0e-12);
		rvec3 radial_hat;
		rvec3 tangent_hat;
		spherical_plane_dirs(psi, e_radial, e_tangent, radial_hat, tangent_hat);
		rvec3 sky_dir = (radial_part * radial_hat + tangent_part * tangent_hat) / norm;
		bool exit_body_hit = false;
		if (bodies_traced) {
			vec4 exit_limb;
			exit_body_hit = intersect_bodies_geom(prev_cart, sky_dir, 1.0e30, sph_body_geom, exit_limb, sky_dir);
			if (exit_limb.a < 0.9999) {
				accum += throughput * rvec3(exit_limb.rgb);
				throughput *= real_t(exit_limb.a);
			}
			if (exit_body_hit) {
				sph_pending_body = true;
				sph_body_throughput = throughput;
				status |= 16u;
			}
		}
		if (!exit_body_hit) {
			out_need_sky = true;
			out_sky_dir = sky_dir;
			out_sky_throughput = throughput;
			status |= 2u;
		}
		if (kind == 10u) {
			redshift_rec = 1.0 / max(omega, 1.0e-6);
		}
	}

	if (sph_pending_body) {
		out_need_body = true;
		out_body_geom = sph_body_geom;
		out_body_throughput = sph_body_throughput;
	}

	accum_out = accum;
	status_out = status;
	iters_out = iters;
	redshift_out = redshift_rec;
}

#else

vec2 g_ltb_present_ds = DS_ZERO;

struct SphericalMetricDS {
	vec2 g0;
	vec2 g1;
	vec2 g2;
	vec2 dg_t0;
	vec2 dg_t1;
	vec2 dg_t2;
	vec2 dg_r0;
	vec2 dg_r1;
	vec2 dg_r2;
	vec2 s;
	vec2 ds_t;
	vec2 ds_r;
	bool regular;
};

vec2 ltb_eta_minus_trig_ds(vec2 eta, vec2 s) {
	vec2 e2 = ds_mul(eta, eta);
	if (e2.x < 0.04) {
		vec2 t3 = ds_add(DS_ONE, ds_div(ds_mul(s, e2), vec2(72.0, 0.0)));
		vec2 t2 = ds_add(DS_ONE, ds_mul(ds_div(ds_mul(s, e2), vec2(42.0, 0.0)), t3));
		vec2 t1 = ds_add(DS_ONE, ds_mul(ds_div(ds_mul(s, e2), vec2(20.0, 0.0)), t2));
		return ds_mul(ds_div(ds_mul(eta, e2), vec2(6.0, 0.0)), t1);
	}
	if (s.x > 0.0) {
		return ds_sub(ds_mul(DS_HALF, ds_sub(ds_exp(eta), ds_exp(ds_neg(eta)))), eta);
	}
	return ds_sub(eta, ds_sin(eta));
}

vec2 ltb_one_minus_trig_ds(vec2 eta, vec2 s) {
	vec2 e2 = ds_mul(eta, eta);
	if (e2.x < 0.04) {
		vec2 t3 = ds_add(DS_ONE, ds_div(ds_mul(s, e2), vec2(56.0, 0.0)));
		vec2 t2 = ds_add(DS_ONE, ds_mul(ds_div(ds_mul(s, e2), vec2(30.0, 0.0)), t3));
		vec2 t1 = ds_add(DS_ONE, ds_mul(ds_div(ds_mul(s, e2), vec2(12.0, 0.0)), t2));
		return ds_mul(ds_mul(DS_HALF, e2), t1);
	}
	if (s.x > 0.0) {
		return ds_sub(ds_mul(DS_HALF, ds_add(ds_exp(eta), ds_exp(ds_neg(eta)))), DS_ONE);
	}
	return ds_sub(DS_ONE, ds_cos(eta));
}

vec2 ltb_solve_eta_ds(vec2 y, vec2 s) {
	if (!(y.x > 0.0)) return DS_ZERO;
	vec2 bound = ds_cbrt(ds_mul(vec2(6.0, 0.0), y));
	vec2 log_arg = ds_add(ds_add(ds_mul(DS_TWO, y), ds_mul(DS_TWO, bound)), DS_ONE);
	vec2 eta = (s.x > 0.0) ? ds_min(bound, ds_log(log_arg)) : DS_PI;
	for (int i = 0; i < 40; ++i) {
		vec2 slope = ltb_one_minus_trig_ds(eta, s);
		if (slope.x < 1.0e-18) break;
		vec2 upd = ds_div(ds_sub(ltb_eta_minus_trig_ds(eta, s), y), slope);
		eta = ds_max(ds_sub(eta, upd), DS_ZERO);
		if (abs(upd.x) < 1.0e-14 * max(eta.x, 1.0e-3)) break;
	}
	return eta;
}

vec2 ltb_omega_ds(vec2 r) {
	vec2 w = ds_max(ds_from_f(pc.cosmology.ltb_void_width), vec2(1.0e-9, 0.0));
	vec2 rad = ds_from_f(pc.cosmology.ltb_void_radius);
	vec2 inner = ds_from_f(pc.cosmology.ltb_omega_inner);
	vec2 outer = ds_from_f(pc.cosmology.ltb_omega_outer);
	vec2 two_w = ds_mul(DS_TWO, w);
	vec2 sv = ds_div(ds_sub(DS_ONE, ds_tanh(ds_div(ds_sub(r, rad), two_w))), ds_add(DS_ONE, ds_tanh(ds_div(rad, two_w))));
	return ds_add(outer, ds_mul(ds_sub(inner, outer), sv));
}

vec2 ltb_omega_derivative_ds(vec2 r) {
	vec2 w = ds_max(ds_from_f(pc.cosmology.ltb_void_width), vec2(1.0e-9, 0.0));
	vec2 rad = ds_from_f(pc.cosmology.ltb_void_radius);
	vec2 inner = ds_from_f(pc.cosmology.ltb_omega_inner);
	vec2 outer = ds_from_f(pc.cosmology.ltb_omega_outer);
	vec2 two_w = ds_mul(DS_TWO, w);
	vec2 t = ds_tanh(ds_div(ds_sub(r, rad), two_w));
	vec2 norm = ds_add(DS_ONE, ds_tanh(ds_div(rad, two_w)));
	vec2 dt_dr = ds_div(ds_neg(ds_sub(DS_ONE, ds_mul(t, t))), two_w);
	return ds_div(ds_mul(ds_sub(inner, outer), dt_dr), norm);
}

vec2 ltb_age_ds(vec2 omega) {
	vec2 h0 = ds_from_f(pc.cosmology.ltb_hubble0);
	vec2 d = ds_sub(DS_ONE, omega);
	if (abs(d.x) < 1.0e-9) return ds_div(DS_TWO, ds_mul(vec2(3.0, 0.0), h0));
	vec2 c = ds_div(ds_sub(DS_TWO, omega), omega);
	if (d.x > 0.0) {
		vec2 eta = ds_log(ds_add(ds_max(c, DS_ONE), ds_sqrt(ds_max(ds_sub(ds_mul(c, c), DS_ONE), DS_ZERO))));
		vec2 denom = ds_mul(ds_mul(DS_TWO, h0), ds_mul(d, ds_sqrt(d)));
		return ds_mul(ds_div(omega, denom), ltb_eta_minus_trig_ds(eta, DS_ONE));
	}
	vec2 eta = ds_acos(ds_clamp(c, vec2(-1.0, 0.0), DS_ONE));
	for (int i = 0; i < 2; ++i) {
		vec2 s_eta;
		vec2 c_eta;
		ds_sincos(eta, s_eta, c_eta);
		if (abs(s_eta.x) > 1.0e-6) {
			eta = ds_add(eta, ds_div(ds_sub(c_eta, c), s_eta));
		}
	}
	vec2 neg_d = ds_neg(d);
	vec2 denom = ds_mul(ds_mul(DS_TWO, h0), ds_mul(neg_d, ds_sqrt(neg_d)));
	return ds_mul(ds_div(omega, denom), ltb_eta_minus_trig_ds(ds_clamp(eta, DS_ZERO, DS_TWO_PI), vec2(-1.0, 0.0)));
}

void ltb_shell_ds(vec2 r, vec2 t, out vec2 radius, out vec2 velocity, out vec2 curvature, out bool regular) {
	vec2 h0 = ds_from_f(pc.cosmology.ltb_hubble0);
	vec2 omega = ltb_omega_ds(r);
	vec2 d = ds_sub(DS_ONE, omega);
	radius = vec2(1.0e-9, 0.0);
	velocity = DS_ZERO;
	vec2 h0_2 = ds_mul(h0, h0);
	vec2 r2 = ds_mul(r, r);
	curvature = ds_mul(h0_2, ds_mul(d, r2));
	regular = false;
	vec2 tau = ds_sub(t, ds_sub(g_ltb_present_ds, ltb_age_ds(omega)));
	if (!(tau.x > 1.0e-9)) return;
	vec2 areal;
	if (abs(d.x) < 1.0e-9) {
		areal = ds_mul(r, ds_cbrt(ds_mul(ds_mul(vec2(2.25, 0.0), h0_2), ds_mul(tau, tau))));
	} else if (d.x > 0.0) {
		vec2 scale = ds_div(omega, ds_mul(ds_mul(DS_TWO, h0), ds_mul(d, ds_sqrt(d))));
		vec2 eta = ltb_solve_eta_ds(ds_div(tau, scale), DS_ONE);
		areal = ds_mul(ds_div(ds_mul(r, omega), ds_mul(DS_TWO, d)), ltb_one_minus_trig_ds(eta, DS_ONE));
	} else {
		vec2 neg_d = ds_neg(d);
		vec2 scale = ds_div(omega, ds_mul(ds_mul(DS_TWO, h0), ds_mul(neg_d, ds_sqrt(neg_d))));
		vec2 eta = ltb_solve_eta_ds(ds_min(ds_div(tau, scale), DS_PI), vec2(-1.0, 0.0));
		areal = ds_mul(ds_div(ds_mul(r, omega), ds_mul(DS_TWO, neg_d)), ltb_one_minus_trig_ds(eta, vec2(-1.0, 0.0)));
	}
	radius = ds_max(areal, vec2(1.0e-12, 0.0));
	velocity = ds_sqrt(ds_max(ds_add(ds_div(ds_mul(ds_mul(h0_2, omega), ds_mul(r2, r)), radius), curvature), DS_ZERO));
	regular = true;
}

void ltb_state_ds(vec2 r, vec2 t, out vec2 rad, out vec2 vel, out vec2 rad_r, out vec2 vel_r, out vec2 rad_rr, out vec2 curv, out vec2 curv_r, out bool regular) {
	vec2 h0 = ds_from_f(pc.cosmology.ltb_hubble0);
	vec2 h = ds_mul(vec2(5.0e-3, 0.0), ds_max(r, DS_ONE));
	vec2 rc = ds_max(r, ds_mul(DS_TWO, h));
	vec2 c_r, c_v, c_k, p_r, p_v, p_k, m_r, m_v, m_k, a_r, a_v, a_k;
	bool c_ok, p_ok, m_ok, a_ok;
	ltb_shell_ds(rc, t, c_r, c_v, c_k, c_ok);
	ltb_shell_ds(ds_add(rc, h), t, p_r, p_v, p_k, p_ok);
	ltb_shell_ds(ds_sub(rc, h), t, m_r, m_v, m_k, m_ok);
	if (ds_ge(r, ds_mul(DS_TWO, h))) {
		a_r = c_r; a_v = c_v; a_k = c_k; a_ok = c_ok;
	} else {
		ltb_shell_ds(ds_max(r, vec2(1.0e-9, 0.0)), t, a_r, a_v, a_k, a_ok);
	}
	regular = a_ok && c_ok && p_ok && m_ok;
	rad = a_r;
	vel = a_v;
	curv = a_k;
	vec2 rs = ds_max(r, vec2(1.0e-9, 0.0));
	vec2 omega = ltb_omega_ds(rs);
	vec2 d_omega = ltb_omega_derivative_ds(rs);
	vec2 h0_2 = ds_mul(h0, h0);
	curv_r = ds_mul(h0_2, ds_add(ds_neg(ds_mul(d_omega, ds_mul(rs, rs))), ds_mul(ds_mul(DS_TWO, ds_sub(DS_ONE, omega)), rs)));
	vec2 two_h = ds_mul(DS_TWO, h);
	rad_r = ds_div(ds_sub(p_r, m_r), two_h);
	vel_r = ds_div(ds_sub(p_v, m_v), two_h);
	rad_rr = ds_div(ds_add(ds_sub(p_r, ds_mul(DS_TWO, c_r)), m_r), ds_mul(h, h));
}

vec2 ltb_comoving_radius_ds(vec2 areal_target, vec2 t) {
	vec2 r = areal_target;
	for (int i = 0; i < 8; ++i) {
		vec2 rad, vel, rr, vr, rrr, k, kr;
		bool ok;
		ltb_state_ds(r, t, rad, vel, rr, vr, rrr, k, kr, ok);
		if (!ok || abs(rr.x) < 1.0e-9) break;
		vec2 upd = ds_div(ds_sub(rad, areal_target), rr);
		r = ds_max(ds_sub(r, upd), vec2(1.0e-6, 0.0));
		if (abs(upd.x) < 1.0e-10 * max(r.x, 1.0)) break;
	}
	return r;
}

vec2 spherical_mass_at_ds(vec2 v) {
	vec2 m0 = ds_max(ds_from_u64(pc.metric_mass), vec2(1e-4, 0.0));
	vec2 cubed = ds_sub(ds_mul(m0, ds_mul(m0, m0)), ds_mul(vec2(3.0, 0.0), ds_mul(ds_from_f(pc.cosmology.evaporation_rate), v)));
	return ds_max(ds_cbrt(ds_max(cubed, vec2(1e-12, 0.0))), vec2(1e-4, 0.0));
}

vec2 spherical_horizon_radius_ds(uint kind, vec2 t) {
	if (kind == 13u) return ds_mul(DS_TWO, spherical_mass_at_ds(t));
	if (kind == 14u || kind == 15u || kind == 16u) return ds_mul(DS_TWO, ds_max(ds_from_u64(pc.metric_mass), vec2(1.0e-4, 0.0)));
	return DS_ZERO;
}

SphericalMetricDS spherical_metric_at_ds(uint kind, vec2 t, vec2 r) {
	SphericalMetricDS m;
	m.g0 = vec2(-1.0, 0.0); m.g1 = DS_ZERO; m.g2 = DS_ONE;
	m.dg_t0 = DS_ZERO; m.dg_t1 = DS_ZERO; m.dg_t2 = DS_ZERO;
	m.dg_r0 = DS_ZERO; m.dg_r1 = DS_ZERO; m.dg_r2 = DS_ZERO;
	m.s = ds_max(ds_abs(r), vec2(1e-9, 0.0));
	m.ds_t = DS_ZERO; m.ds_r = DS_ONE; m.regular = true;
	if (kind == 10u) {
		vec2 rad, vel, rr, vr, rrr, k, kr;
		bool ok;
		ltb_state_ds(m.s, t, rad, vel, rr, vr, rrr, k, kr, ok);
		vec2 one = ds_max(ds_add(DS_ONE, k), vec2(1.0e-9, 0.0));
		vec2 one2 = ds_mul(one, one);
		vec2 rr2 = ds_mul(rr, rr);
		m.regular = ok;
		m.g2 = ds_div(rr2, one);
		m.dg_t2 = ds_div(ds_mul(DS_TWO, ds_mul(rr, vr)), one);
		m.dg_r2 = ds_sub(ds_div(ds_mul(DS_TWO, ds_mul(rr, rrr)), one), ds_div(ds_mul(rr2, kr), one2));
		m.s = rad;
		m.ds_t = vel;
		m.ds_r = rr;
		return m;
	}
	if (kind == 16u) {
		teves_spherical_terms_ds(m.s, m.g0, m.g2, m.dg_r0, m.dg_r2, m.s, m.ds_r);
		return m;
	}
	vec2 rr = m.s;
	vec2 mass0 = ds_max(ds_from_u64(pc.metric_mass), vec2(1e-4, 0.0));
	if (kind == 13u) {
		vec2 mass = spherical_mass_at_ds(t);
		vec2 rate = ds_neg(ds_div(ds_from_f(pc.cosmology.evaporation_rate), ds_mul(mass, mass)));
		m.g0 = ds_neg(ds_sub(DS_ONE, ds_div(ds_mul(DS_TWO, mass), rr)));
		m.g1 = DS_ONE; m.g2 = DS_ZERO;
		m.dg_t0 = ds_div(ds_mul(DS_TWO, rate), rr);
		m.dg_r0 = ds_neg(ds_div(ds_mul(DS_TWO, mass), ds_mul(rr, rr)));
	} else if (kind == 14u) {
		vec2 rs = ds_mul(DS_TWO, mass0);
		m.g0 = ds_neg(ds_sub(DS_ONE, ds_div(rs, rr)));
		m.g1 = DS_ONE; m.g2 = DS_ZERO;
		m.dg_r0 = ds_neg(ds_div(rs, ds_mul(rr, rr)));
	} else {
		vec2 rs = ds_mul(DS_TWO, mass0);
		m.g0 = ds_neg(ds_sub(DS_ONE, ds_div(rs, rr)));
		m.g1 = ds_sqrt(ds_div(rs, rr)); m.g2 = DS_ONE;
		m.dg_r0 = ds_neg(ds_div(rs, ds_mul(rr, rr)));
		m.dg_r1 = ds_neg(ds_div(ds_mul(DS_HALF, ds_sqrt(rs)), ds_mul(rr, ds_sqrt(rr))));
	}
	return m;
}

vec2 spherical_dot_ds(vec2 g0, vec2 g1, vec2 g2, vec2 a0, vec2 a1, vec2 b0, vec2 b1) {
	return ds_add(ds_add(ds_mul(g0, ds_mul(a0, b0)), ds_mul(g1, ds_add(ds_mul(a0, b1), ds_mul(a1, b0)))), ds_mul(g2, ds_mul(a1, b1)));
}

void spherical_frame_ds(SphericalMetricDS m, out vec2 u0, out vec2 u1, out vec2 e0, out vec2 e1) {
	vec2 gtt = ds_min(m.g0, vec2(-1e-12, 0.0));
	vec2 ut = ds_div(DS_ONE, ds_sqrt(ds_neg(gtt)));
	vec2 er = ds_div(DS_ONE, ds_sqrt(ds_max(ds_sub(m.g2, ds_div(ds_mul(m.g1, m.g1), gtt)), vec2(1e-12, 0.0))));
	u0 = ut; u1 = DS_ZERO;
	e0 = ds_div(ds_neg(ds_mul(m.g1, er)), gtt); e1 = er;
}

void spherical_rhs_ds(uint kind, vec2 t, vec2 r, vec2 k0, vec2 k1, vec2 l, out vec2 dk0, out vec2 dk1, out vec2 dpsi, out bool regular) {
	SphericalMetricDS m = spherical_metric_at_ds(kind, t, r);
	regular = m.regular;
	vec2 det = ds_sub(ds_mul(m.g0, m.g2), ds_mul(m.g1, m.g1));
	if (abs(det.x) < 1e-30) det = vec2(det.x < 0.0 ? -1e-30 : 1e-30, 0.0);
	vec2 inv[3];
	inv[0] = ds_div(m.g2, det); inv[1] = ds_div(ds_neg(m.g1), det); inv[2] = ds_div(m.g0, det);
	vec2 dg[2][3];
	dg[0][0] = m.dg_t0; dg[0][1] = m.dg_t1; dg[0][2] = m.dg_t2;
	dg[1][0] = m.dg_r0; dg[1][1] = m.dg_r1; dg[1][2] = m.dg_r2;
	vec2 kv[2]; kv[0] = k0; kv[1] = k1;
	vec2 dsv[2]; dsv[0] = m.ds_t; dsv[1] = m.ds_r;
	vec2 s = ds_max(m.s, vec2(1e-12, 0.0));
	vec2 cent = ds_div(ds_mul(l, l), ds_mul(s, ds_mul(s, s)));
	vec2 acc[2];
	for (int a = 0; a < 2; ++a) {
		vec2 sum = DS_ZERO;
		for (int b = 0; b < 2; ++b) {
			for (int c = 0; c < 2; ++c) {
				vec2 gs = DS_ZERO;
				for (int e = 0; e < 2; ++e) {
					gs = ds_add(gs, ds_mul(inv[a + e], ds_sub(ds_add(dg[b][e + c], dg[c][e + b]), dg[e][b + c])));
				}
				sum = ds_sub(sum, ds_mul(DS_HALF, ds_mul(gs, ds_mul(kv[b], kv[c]))));
			}
			sum = ds_add(sum, ds_mul(cent, ds_mul(inv[a + b], dsv[b])));
		}
		acc[a] = sum;
	}
	dk0 = acc[0]; dk1 = acc[1];
	dpsi = ds_div(l, ds_mul(s, s));
}

bool spherical_rk4_ds(uint kind, inout vec2 t, inout vec2 r, inout vec2 psi, inout vec2 k0, inout vec2 k1, vec2 l, vec2 h) {
	vec2 t0 = t, r0 = r, h2 = ds_mul(DS_HALF, h);
	vec2 dk10, dk11, dk20, dk21, dk30, dk31, dk40, dk41, dp1, dp2, dp3, dp4;
	bool ok1, ok2, ok3, ok4;
	spherical_rhs_ds(kind, t0, r0, k0, k1, l, dk10, dk11, dp1, ok1);
	vec2 t2 = ds_add(t0, ds_mul(h2, k0)), r2 = ds_add(r0, ds_mul(h2, k1));
	vec2 k20 = ds_add(k0, ds_mul(h2, dk10)), k21 = ds_add(k1, ds_mul(h2, dk11));
	spherical_rhs_ds(kind, t2, r2, k20, k21, l, dk20, dk21, dp2, ok2);
	vec2 t3 = ds_add(t0, ds_mul(h2, k20)), r3 = ds_add(r0, ds_mul(h2, k21));
	vec2 k30 = ds_add(k0, ds_mul(h2, dk20)), k31 = ds_add(k1, ds_mul(h2, dk21));
	spherical_rhs_ds(kind, t3, r3, k30, k31, l, dk30, dk31, dp3, ok3);
	vec2 t4 = ds_add(t0, ds_mul(h, k30)), r4 = ds_add(r0, ds_mul(h, k31));
	vec2 k40 = ds_add(k0, ds_mul(h, dk30)), k41 = ds_add(k1, ds_mul(h, dk31));
	spherical_rhs_ds(kind, t4, r4, k40, k41, l, dk40, dk41, dp4, ok4);
	vec2 sixth = ds_div(h, vec2(6.0, 0.0));
	t = ds_add(t0, ds_mul(sixth, ds_add(ds_add(k0, k40), ds_mul(DS_TWO, ds_add(k20, k30)))));
	r = ds_add(r0, ds_mul(sixth, ds_add(ds_add(k1, k41), ds_mul(DS_TWO, ds_add(k21, k31)))));
	k0 = ds_add(k0, ds_mul(sixth, ds_add(ds_add(dk10, dk40), ds_mul(DS_TWO, ds_add(dk20, dk30)))));
	k1 = ds_add(k1, ds_mul(sixth, ds_add(ds_add(dk11, dk41), ds_mul(DS_TWO, ds_add(dk21, dk31)))));
	psi = ds_add(psi, ds_mul(sixth, ds_add(ds_add(dp1, dp4), ds_mul(DS_TWO, ds_add(dp2, dp3)))));
	return ok1 && ok2 && ok3 && ok4;
}

void spherical_plane_dirs_ds(vec2 psi, ds_vec3 er, ds_vec3 et, out ds_vec3 rh, out ds_vec3 th) {
	vec2 red = ds_sub(psi, ds_mul(DS_TWO_PI, ds_floor(ds_add(ds_div(psi, DS_TWO_PI), DS_HALF))));
	vec2 s, c;
	ds_sincos(red, s, c);
	rh = dsv3_add(dsv3_scale(er, c), dsv3_scale(et, s));
	th = dsv3_add(dsv3_scale(er, ds_neg(s)), dsv3_scale(et, c));
}

void trace_spherical_spacetime_ds(
	ds_vec3 ray_dir, out vec3 accum_out, out uint status_out, out uint iters_out, out float redshift_out,
	out bool out_need_body, out BodyHitGeom out_body_geom, out float out_body_throughput,
	out bool out_need_sky, out ds_vec3 out_sky_dir, out float out_sky_throughput
) {
	out_need_body = false;
	out_body_throughput = 0.0;
	out_need_sky = false;
	out_sky_dir = ray_dir;
	out_sky_throughput = 0.0;
	uint kind = effective_metric_type();
	vec2 mass = ds_max(ds_from_u64(pc.metric_mass), vec2(1e-4, 0.0));
	vec2 obs_r = ds_max(ds_from_u64(pc.observer_position_xy.zw), vec2(1e-6, 0.0));
	vec2 obs_th = ds_clamp(ds_from_u64(pc.observer_position_zw.xy), vec2(0.001, 0.0), ds_sub(DS_PI, vec2(0.001, 0.0)));
	vec2 obs_ph = ds_from_u64(pc.observer_position_zw.zw);
	ds_vec3 obs_cart = spherical_to_cartesian_ds(obs_r, obs_th, obs_ph);
	ds_vec3 e_radial = dsv3_norm(obs_cart);
	ds_vec3 direction = dsv3_norm(ray_dir);
	vec2 n_radial = dsv3_dot(direction, e_radial);
	ds_vec3 lateral = dsv3_sub(direction, dsv3_scale(e_radial, n_radial));
	vec2 n_tangent = dsv3_len(lateral);
	ds_vec3 e_tangent;
	if (n_tangent.x > 1e-12) {
		e_tangent = dsv3_scale(lateral, ds_div(DS_ONE, n_tangent));
	} else {
		ds_vec3 helper = (abs(e_radial.z.x) < 0.9) ? dsv3(DS_ZERO, DS_ZERO, DS_ONE) : dsv3(DS_ONE, DS_ZERO, DS_ZERO);
		e_tangent = dsv3_norm(dsv3_cross(helper, e_radial));
		n_tangent = DS_ZERO;
	}
	ds_vec3 plane_normal = dsv3_cross(e_radial, e_tangent);

	vec2 t = DS_ZERO, r = obs_r;
	g_ltb_present_ds = DS_ZERO;
	if (kind == 10u) {
		g_ltb_present_ds = ds_max(ltb_age_ds(ds_from_f(pc.cosmology.ltb_omega_inner)), ltb_age_ds(ds_from_f(pc.cosmology.ltb_omega_outer)));
		t = g_ltb_present_ds;
		r = ltb_comoving_radius_ds(obs_r, t);
	} else if (kind == 16u) {
		r = teves_coordinate_radius_ds(obs_r);
	}

	SphericalMetricDS start = spherical_metric_at_ds(kind, t, r);
	vec2 su0, su1, se0, se1;
	spherical_frame_ds(start, su0, su1, se0, se1);
	vec2 k0 = ds_add(ds_neg(su0), ds_mul(n_radial, se0)), k1 = ds_add(ds_neg(su1), ds_mul(n_radial, se1));
	vec2 l = ds_mul(start.s, n_tangent), psi = DS_ZERO;

	bool has_disk = (kind >= 13u) && pc.primary_disk.enabled > 0.5;
	vec2 disk_inner_ds = ds_mul(ds_mul(vec2(6.0, 0.0), mass), ds_from_f(max(pc.primary_disk.inner_radius_scale, 1.0)));
	vec2 disk_outer_ds = ds_max(ds_mul(ds_from_f(pc.primary_disk.outer_radius_mass_units), mass), ds_mul(disk_inner_ds, vec2(1.05, 0.0)));
	bool bodies_traced = ((pc.render_flags & (1u << 12)) != 0u) && pc.body_count > 0u && ((pc.render_flags & (1u << 17)) == 0u);
	bool dark_active = pc.dark_matter.halo_count > 0u && pc.dark_matter.flags != 0u;
	bool need_cart = bodies_traced || has_disk || dark_active;

	vec2 escape_r_ds = ds_from_u64(pc.escape_radius);
	vec2 step_f_ds = ds_from_u64(pc.step_size_factor);
	vec2 min_st_ds = ds_from_u64(pc.min_step_size);
	vec2 max_st_ds = ds_from_u64(pc.max_step_size);
	vec2 far_sc_ds = ds_from_u64(pc.far_field_step_scale);
	float time_f = f64(pc.time);
	vec3 accum = vec3(0.0);
	float throughput = 1.0, redshift_rec = 1.0;
	uint status = 0u, iters = 0u;
	bool exited = false;
	ds_vec3 prev_cart = obs_cart;

	for (uint step = 0u; step < pc.max_integration_steps && throughput > 0.01; ++step) {
		iters = step + 1u;
		SphericalMetricDS cur = spherical_metric_at_ds(kind, t, r);
		if (!cur.regular) { status = 1u; throughput = 0.0; break; }
		vec2 horizon_ds = spherical_horizon_radius_ds(kind, t);
		if (horizon_ds.x > 0.0 && ds_le(r, ds_mul(horizon_ds, vec2(1.0001, 0.0)))) { status = 1u; throughput = 0.0; break; }
		if (ds_ge(cur.s, escape_r_ds)) { exited = true; break; }

		vec2 dt_mag_ds;
		if (horizon_ds.x > 0.0) {
			vec2 rs_c = ds_max(ds_sub(r, horizon_ds), ds_mul(vec2(0.02, 0.0), mass));
			vec2 far_denom = ds_max(ds_mul(vec2(80.0, 0.0), horizon_ds), vec2(1.0e-9, 0.0));
			vec2 far_blend = ds_clamp(ds_div(ds_sub(r, ds_mul(vec2(20.0, 0.0), horizon_ds)), far_denom), DS_ZERO, DS_ONE);
			vec2 ff = ds_add(DS_ONE, ds_mul(ds_sub(far_sc_ds, DS_ONE), far_blend));
			dt_mag_ds = ds_clamp(ds_mul(ds_mul(step_f_ds, ds_sqrt(ds_mul(r, rs_c))), ff), min_st_ds, ds_mul(max_st_ds, far_sc_ds));
		} else {
			vec2 hub = ds_div(ds_abs(cur.ds_t), ds_max(cur.s, vec2(1.0e-9, 0.0)));
			vec2 sc = ds_min(cur.s, ds_div(vec2(0.1, 0.0), ds_max(hub, vec2(1.0e-6, 0.0))));
			dt_mag_ds = ds_clamp(ds_mul(step_f_ds, sc), min_st_ds, ds_mul(max_st_ds, far_sc_ds));
		}
		if (dark_active) dt_mag_ds = ds_min(dt_mag_ds, ds_from_f(dark_matter_step_limit(dsv3_to_vec3(prev_cart))));

		vec2 kb0 = k0, kb1 = k1;
		bool reg = spherical_rk4_ds(kind, t, r, psi, k0, k1, l, dt_mag_ds);
		if (!reg || ds_isnan(k0) || ds_isinf(k0) || ds_isnan(k1) || ds_isinf(k1) || ds_isnan(r) || ds_isinf(r) || ds_isnan(psi) || ds_isinf(psi)) {
			status = 1u; throughput = 0.0; break;
		}
		if (r.x < 0.0) { r = ds_neg(r); k1 = ds_neg(k1); psi = ds_add(psi, DS_PI); }

		if (need_cart) {
			SphericalMetricDS after = spherical_metric_at_ds(kind, t, r);
			ds_vec3 rh, th;
			spherical_plane_dirs_ds(psi, e_radial, e_tangent, rh, th);
			ds_vec3 cart = dsv3_scale(rh, after.s);
			if (dark_active) {
				ds_vec3 mid = dsv3_scale(dsv3_add(prev_cart, cart), DS_HALF);
				accum += throughput * dark_matter_emission(dsv3_to_vec3(mid), dsv3_len(dsv3_sub(cart, prev_cart)).x);
				vec2 fu0, fu1, fe0, fe1;
				spherical_frame_ds(after, fu0, fu1, fe0, fe1);
				vec2 om = spherical_dot_ds(after.g0, after.g1, after.g2, k0, k1, fu0, fu1);
				vec2 rp = spherical_dot_ds(after.g0, after.g1, after.g2, k0, k1, fe0, fe1);
				vec2 tp = ds_div(l, ds_max(after.s, vec2(1e-12, 0.0)));
				vec2 nrm_ds = ds_sqrt(ds_add(ds_mul(rp, rp), ds_mul(tp, tp)));
				if (nrm_ds.x > 1.0e-12) {
					ds_vec3 look = dsv3_scale(dsv3_add(dsv3_scale(rh, rp), dsv3_scale(th, tp)), ds_div(DS_ONE, nrm_ds));
					ds_vec3 kicked = dark_matter_kick_ds(mid, look, dt_mag_ds);
					vec2 pr = dsv3_dot(kicked, rh), pt = dsv3_dot(kicked, th);
					vec2 pn_ds = ds_sqrt(ds_add(ds_mul(pr, pr), ds_mul(pt, pt)));
					if (pn_ds.x > 1.0e-12) {
						vec2 nr = ds_div(ds_mul(om, pr), pn_ds), nt = ds_div(ds_mul(om, pt), pn_ds);
						k0 = ds_add(ds_neg(ds_mul(om, fu0)), ds_mul(nr, fe0));
						k1 = ds_add(ds_neg(ds_mul(om, fu1)), ds_mul(nr, fe1));
						l = ds_mul(after.s, nt);
					}
				}
			}
			if (bodies_traced) {
				ds_vec3 seg = dsv3_sub(cart, prev_cart);
				float slen = dsv3_len(seg).x;
				if (slen > 1e-12) {
					BodyHitGeom sph_geom; vec4 seg_limb;
					ds_vec3 seg_dir = dsv3_scale(seg, ds_div(DS_ONE, dsv3_len(seg)));
					ds_vec3 bent_dir = seg_dir;
					bool seg_hit = intersect_bodies_geom(prev_cart, seg_dir, slen, sph_geom, seg_limb, bent_dir);
					if (seg_limb.a < 0.9999) { accum += throughput * seg_limb.rgb; throughput *= seg_limb.a; }
					if (seg_hit) { out_need_body = true; out_body_geom = sph_geom; out_body_throughput = throughput; status |= 16u; throughput = 0.0; break; }
					if (dsv3_len2(dsv3_sub(bent_dir, seg_dir)).x > float(R_DIR_BENT_EPS)) {
						vec2 fu0, fu1, fe0, fe1;
						spherical_frame_ds(after, fu0, fu1, fe0, fe1);
						vec2 om = spherical_dot_ds(after.g0, after.g1, after.g2, k0, k1, fu0, fu1);
						vec2 pr = dsv3_dot(bent_dir, rh), pt = dsv3_dot(bent_dir, th);
						vec2 pn_ds = ds_sqrt(ds_add(ds_mul(pr, pr), ds_mul(pt, pt)));
						if (pn_ds.x > 1.0e-12) {
							vec2 nr = ds_div(ds_mul(om, pr), pn_ds), nt = ds_div(ds_mul(om, pt), pn_ds);
							k0 = ds_add(ds_neg(ds_mul(om, fu0)), ds_mul(nr, fe0));
							k1 = ds_add(ds_neg(ds_mul(om, fu1)), ds_mul(nr, fe1));
							l = ds_mul(after.s, nt);
						}
					}
				}
			}
			if (has_disk) {
				vec2 energy = ds_max(ds_abs(ds_add(ds_mul(cur.g0, kb0), ds_mul(cur.g1, kb1))), vec2(1e-12, 0.0));
				vec2 l_over_e = ds_div(ds_neg(ds_mul(l, plane_normal.z)), energy);
				if (pc.hydro_disk.model == 2u) {
					vec3 t_rgb; float t_op, t_z;
					torus_integrate_segment(prev_cart, cart, l_over_e.x, mass.x, 0.0, t_rgb, t_op, t_z);
					if (t_op > 1e-6) { status |= 4u; redshift_rec = t_z; accum += throughput * t_rgb; throughput *= (1.0 - t_op); }
				} else if (prev_cart.z.x * cart.z.x <= 0.0) {
					vec2 zp = ds_abs(prev_cart.z), zc = ds_abs(cart.z);
					vec2 z_span = ds_add(zp, zc);
					vec2 s_cr = (z_span.x > 1.0e-15) ? ds_div(zp, z_span) : DS_HALF;
					ds_vec3 cp_ds = dsv3_add(prev_cart, dsv3_scale(dsv3_sub(cart, prev_cart), s_cr));
					vec2 r_cr_ds = ds_sqrt(ds_add(ds_mul(cp_ds.x, cp_ds.x), ds_mul(cp_ds.y, cp_ds.y)));
					if (ds_ge(r_cr_ds, disk_inner_ds) && ds_le(r_cr_ds, disk_outer_ds) && ds_gt(r_cr_ds, ds_mul(horizon_ds, vec2(1.02, 0.0)))) {
						vec2 az_ds = ds_atan2(cp_ds.y, cp_ds.x);
						float g_dop = disk_redshift_ds(mass, DS_ZERO, r_cr_ds, l_over_e);
						float nt_base = (pc.hydro_disk.model == 1u) ? nt_base_temperature(r_cr_ds.x, mass.x, 0.0) : -1.0;
						vec3 s_rgb; float s_op;
						disk_shade_with_base(pc.primary_disk, mass.x, 0.0, disk_inner_ds.x, disk_outer_ds.x, r_cr_ds.x, az_ds.x, g_dop, time_f, 1.0, nt_base, s_rgb, s_op);
						status |= 4u; redshift_rec = g_dop; accum += throughput * s_rgb; throughput *= (1.0 - s_op);
					}
				}
			}
			if (((SPEC_SPECIALIZED == 0u) || (SPEC_HAS_JET != 0u)) && pc.jet.enabled > 0.5 && kind >= 13u) {
				vec3 jet_rgb;
				float jet_tr;
				if (jet_integrate_segment(prev_cart, cart, jet_rgb, jet_tr)) {
					accum += throughput * jet_rgb;
					throughput *= jet_tr;
					status |= 32u;
				}
			}
			prev_cart = cart;
		}
	}

	if (exited) {
		SphericalMetricDS fm = spherical_metric_at_ds(kind, t, r);
		vec2 fu0, fu1, fe0, fe1;
		spherical_frame_ds(fm, fu0, fu1, fe0, fe1);
		vec2 om = spherical_dot_ds(fm.g0, fm.g1, fm.g2, k0, k1, fu0, fu1);
		vec2 rp = spherical_dot_ds(fm.g0, fm.g1, fm.g2, k0, k1, fe0, fe1);
		vec2 tp = ds_div(l, ds_max(fm.s, vec2(1e-12, 0.0)));
		vec2 nrm = ds_max(ds_sqrt(ds_add(ds_mul(rp, rp), ds_mul(tp, tp))), vec2(1e-12, 0.0));
		ds_vec3 rh, th;
		spherical_plane_dirs_ds(psi, e_radial, e_tangent, rh, th);
		ds_vec3 sky_dir = dsv3_scale(dsv3_add(dsv3_scale(rh, rp), dsv3_scale(th, tp)), ds_div(DS_ONE, nrm));
		bool exit_hit = false;
		if (bodies_traced) {
			BodyHitGeom exit_geom; vec4 exit_limb;
			exit_hit = intersect_bodies_geom(prev_cart, sky_dir, 1.0e30, exit_geom, exit_limb, sky_dir);
			if (exit_limb.a < 0.9999) { accum += throughput * exit_limb.rgb; throughput *= exit_limb.a; }
			if (exit_hit) { out_need_body = true; out_body_geom = exit_geom; out_body_throughput = throughput; status |= 16u; }
		}
		if (!exit_hit) {
			out_need_sky = true;
			out_sky_dir = sky_dir;
			out_sky_throughput = throughput;
			status |= 2u;
		}
		if (kind == 10u) redshift_rec = 1.0 / max(om.x, 1e-6);
	}
	accum_out = accum; status_out = status; iters_out = iters; redshift_out = redshift_rec;
}

#endif
