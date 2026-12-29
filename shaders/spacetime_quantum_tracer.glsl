#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)

void evaluate_null_cone_quantum_potentials(
	real_t r, real_t mass, real_t gamma_0, real_t alpha_loop, real_t chi_anom, real_t l_planck,
	out real_t A, out real_t B, out real_t dA_dr, out real_t dB_dr, out real_t r0
) {
	real_t r_safe = max(r, real_t(1.0e-12));
	real_t lp = max(l_planck, real_t(1.0e-8));
	r0 = sqrt(max(2.0 * gamma_0, real_t(1.0e-6))) * lp;
	real_t ratio_lp = r_safe / lp;
	real_t term_log = (ratio_lp > real_t(1.0e15)) ? (2.0 * R_LOG(ratio_lp)) : R_LOG(1.0 + ratio_lp * ratio_lp);
	real_t deriv_log = (ratio_lp > real_t(1.0e15)) ? real_t(2.0) : (2.0 * ratio_lp * ratio_lp / (1.0 + ratio_lp * ratio_lp));
	real_t k_log = 212.0 / (45.0 * R_PI);

	real_t f0;
	real_t df0_dr;
	real_t psi_A;
	real_t psi_B;
	real_t dpsi_A_dr;
	real_t dpsi_B_dr;

	if (r0 <= r_safe) {
		real_t inv_r = 1.0 / r_safe;
		real_t q = r0 * inv_r;
		real_t q2 = q * q;
		real_t q3 = q2 * q;
		real_t q5 = q3 * q2;
		real_t d0 = 1.0 + q3;
		real_t d5 = 1.0 + q5;
		real_t m_r = mass * inv_r;
		real_t lp_r = lp * inv_r;
		real_t lp_r2 = lp_r * lp_r;
		real_t scale = lp_r2 / d5;
		real_t dscale = scale * inv_r;

		f0 = 1.0 - (2.0 * m_r) / d0;
		df0_dr = -(2.0 * m_r * inv_r) * (2.0 * q3 - 1.0) / (d0 * d0);
		psi_A = (-alpha_loop + k_log * m_r * term_log) * scale;
		psi_B = psi_A + chi_anom * m_r * scale;
		dpsi_A_dr = (-alpha_loop * ((3.0 * q5 - 2.0) / d5) + k_log * m_r * (((2.0 * q5 - 3.0) / d5) * term_log + deriv_log)) * dscale;
		dpsi_B_dr = dpsi_A_dr + chi_anom * m_r * ((2.0 * q5 - 3.0) / d5) * dscale;
	} else {
		real_t inv_r0 = 1.0 / r0;
		real_t iq = r_safe * inv_r0;
		real_t iq2 = iq * iq;
		real_t iq3 = iq2 * iq;
		real_t iq5 = iq3 * iq2;
		real_t d0 = iq3 + 1.0;
		real_t d5 = iq5 + 1.0;
		real_t m_r0 = mass * inv_r0;
		real_t lp_r0 = lp * inv_r0;
		real_t lp_r0_2 = lp_r0 * lp_r0;
		real_t scale = lp_r0_2 / d5;
		real_t dscale = scale * inv_r0;

		f0 = 1.0 - (2.0 * m_r0 * iq2) / d0;
		df0_dr = -(2.0 * m_r0 * inv_r0 * iq) * (2.0 - iq3) / (d0 * d0);
		psi_A = (-alpha_loop * iq3 + k_log * m_r0 * iq2 * term_log) * scale;
		psi_B = psi_A + chi_anom * m_r0 * iq2 * scale;
		dpsi_A_dr = (-alpha_loop * iq2 * ((3.0 - 2.0 * iq5) / d5) + k_log * m_r0 * iq * (((2.0 - 3.0 * iq5) / d5) * term_log + deriv_log)) * dscale;
		dpsi_B_dr = dpsi_A_dr + chi_anom * m_r0 * iq * ((2.0 - 3.0 * iq5) / d5) * dscale;
	}

	A = f0 * (1.0 + psi_A);
	B = f0 * (1.0 + psi_B);
	dA_dr = df0_dr * (1.0 + psi_A) + f0 * dpsi_A_dr;
	dB_dr = df0_dr * (1.0 + psi_B) + f0 * dpsi_B_dr;
}

real_t quantum_black_hole_outer_horizon(real_t mass, real_t gamma_0, real_t l_planck) {
	real_t r0 = sqrt(max(2.0 * gamma_0, real_t(1.0e-6))) * max(l_planck, real_t(1.0e-8));
	real_t rs = 2.0 * max(mass, real_t(1.0e-9));
	real_t q = r0 / rs;
	real_t q3 = q * q * q;
	if (27.0 * q3 >= 4.0) return 0.0;
	real_t arg = clamp(1.0 - 13.5 * q3, real_t(-1.0), real_t(1.0));
	real_t phi = R_ACOS(arg);
	return (rs / 3.0) * (1.0 + 2.0 * R_COS(phi / 3.0));
}

void trace_null_cone_quantum_black_hole(
	rvec3 ray_dir, out rvec3 accum_out, out uint status_out, out uint iters_out, out real_t redshift_out,
	out bool out_need_body, out BodyHitGeom out_body_geom, out real_t out_body_throughput,
	out bool out_need_sky, out rvec3 out_sky_dir, out real_t out_sky_throughput
) {
	out_need_body = false;
	out_body_throughput = 0.0;
	out_need_sky = false;
	out_sky_dir = ray_dir;
	out_sky_throughput = 0.0;
	real_t mass = max(PC_REAL(metric_mass), 1.0e-9);
	real_t gamma_0 = max(PC_REAL(quantum_gamma0), 1.0e-6);
	real_t alpha_loop = max(PC_REAL(quantum_alpha_loop), 0.0);
	real_t chi_anom = PC_REAL(quantum_chi_anom);
	real_t l_planck = max(PC_REAL(quantum_l_planck), 1.0e-8);

	real_t r0;
	real_t a_test, b_test, da_test, db_test;
	evaluate_null_cone_quantum_potentials(10.0 * mass, mass, gamma_0, alpha_loop, chi_anom, l_planck, a_test, b_test, da_test, db_test, r0);
	real_t rh = quantum_black_hole_outer_horizon(mass, gamma_0, l_planck);
	bool has_horizon = (rh > 0.0);

	rvec4 obs_pos = PC_OBS_POS();
	real_t r_safe_floor = has_horizon ? (rh * 1.02) : (r0 * 1.05);
	real_t obs_r = max(obs_pos.y, r_safe_floor);
	real_t obs_th = clamp(obs_pos.z, real_t(0.001), R_PI - real_t(0.001));
	real_t obs_ph = obs_pos.w;

	rvec2 sc_th = R_SINCOS(obs_th);
	real_t sin_to = sc_th.x;
	real_t cos_to = sc_th.y;
	rvec2 sc_ph = R_SINCOS(obs_ph);
	real_t sin_po = sc_ph.x;
	real_t cos_po = sc_ph.y;

	rvec3 er = rvec3(sin_to * cos_po, sin_to * sin_po, cos_to);
	rvec3 eth = rvec3(cos_to * cos_po, cos_to * sin_po, -sin_to);
	rvec3 eph = rvec3(-sin_po, cos_po, 0.0);

	real_t n_r = dot(ray_dir, er);
	real_t n_th = dot(ray_dir, eth);
	real_t n_ph = dot(ray_dir, eph);
	real_t tangential = sqrt(max(n_th * n_th + n_ph * n_ph, 0.0));

	rvec3 e_tangent = eth;
	if (tangential > 1.0e-12) {
		e_tangent = (n_th * eth + n_ph * eph) / tangential;
	}
	rvec3 orbit_normal = cross(er, e_tangent);

	real_t a_obs, b_obs, da_obs, db_obs;
	evaluate_null_cone_quantum_potentials(obs_r, mass, gamma_0, alpha_loop, chi_anom, l_planck, a_obs, b_obs, da_obs, db_obs, r0);

	real_t E_cons = 1.0;
	real_t L_orbit = obs_r * tangential / sqrt(max(a_obs, 1.0e-12));
	real_t p_r = -n_r / sqrt(max(a_obs * b_obs, 1.0e-12));
	real_t r = obs_r;
	real_t psi = 0.0;

	real_t lp_over_m = l_planck / mass;
	real_t lp2_over_m2 = lp_over_m * lp_over_m;
	real_t isco_shift = lp2_over_m2 * ((11.0 * alpha_loop) / 72.0 + (53.0 / (135.0 * R_PI)) * (R_LOG(max(6.0 * mass / l_planck, 1.0)) - 17.0 / 36.0));
	real_t isco = max(6.0 * mass * (1.0 - isco_shift), max(rh * 1.05, r0 * 1.05));
	real_t disk_inner = isco * real_t(max(pc.primary_disk.inner_radius_scale, 1.0));
	real_t disk_outer = max(real_t(pc.primary_disk.outer_radius_mass_units) * mass, disk_inner * 1.05);
	bool has_disk = (pc.primary_disk.enabled > 0.5);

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
	bool bodies_traced = ((pc.render_flags & (1u << 12)) != 0u) && pc.body_count > 0u && ((pc.render_flags & (1u << 17)) == 0u);
	bool dark_matter_present = pc.dark_matter.halo_count > 0u && pc.dark_matter.flags != 0u;
	rvec3 obs_cart = obs_r * er;
	real_t angular_pixel_size = PC_REAL(field_of_view_rad) / max(real_t(pc.screen_width), 1.0);
	bool qm_pending_body = false;
	BodyHitGeom qm_body_geom;
	real_t qm_body_throughput = 0.0;

	for (uint step = 0u; step < pc.max_integration_steps && throughput > 0.01; ++step) {
		iters = step + 1u;

		if (isnan(r) || isinf(r) || isnan(p_r) || isinf(p_r) || isnan(psi) || isinf(psi)) {
			status |= 1u;
			throughput = 0.0;
			break;
		}
		if (has_horizon && r <= rh * 1.0001) {
			status |= 1u;
			throughput = 0.0;
			break;
		}
		if (!has_horizon && r <= r0 * 0.1) {
			status |= 1u;
			throughput = 0.0;
			break;
		}
		if (r >= escape_r) {
			status |= 2u;
			break;
		}

		real_t r_horizon_ref = has_horizon ? rh : r0;
		real_t r_scale = max(r - r_horizon_ref, 0.02 * mass);
		real_t far_factor = 1.0 + (far_scale - 1.0) * clamp((r - 20.0 * r_horizon_ref) / max(80.0 * r_horizon_ref, 1.0e-9), 0.0, 1.0);
		real_t dt_mag = clamp(step_factor * sqrt(r * r_scale) * far_factor, min_step, max_step * far_factor);
		real_t dt = -dt_mag;

		real_t prev_r = r;
		real_t prev_psi = psi;

		real_t A_eval, B_eval, dA_eval, dB_eval;
		evaluate_null_cone_quantum_potentials(r, mass, gamma_0, alpha_loop, chi_anom, l_planck, A_eval, B_eval, dA_eval, dB_eval, r0);

		real_t safe_A1 = (abs(A_eval) > 1.0e-12) ? A_eval : ((A_eval >= 0.0) ? 1.0e-12 : -1.0e-12);
		real_t safe_r1 = max(r, 1.0e-9);
		real_t r2_1 = safe_r1 * safe_r1;
		real_t r3_1 = r2_1 * safe_r1;
		real_t k1_r = B_eval * p_r;
		real_t k1_psi = L_orbit / r2_1;
		real_t k1_p = -0.5 * ((dA_eval / (safe_A1 * safe_A1)) * (E_cons * E_cons) + dB_eval * (p_r * p_r) - (2.0 * L_orbit * L_orbit) / r3_1);

		real_t r2 = max(r + 0.5 * dt * k1_r, 1.0e-9);
		real_t p2 = p_r + 0.5 * dt * k1_p;
		evaluate_null_cone_quantum_potentials(r2, mass, gamma_0, alpha_loop, chi_anom, l_planck, A_eval, B_eval, dA_eval, dB_eval, r0);
		real_t safe_A2 = (abs(A_eval) > 1.0e-12) ? A_eval : ((A_eval >= 0.0) ? 1.0e-12 : -1.0e-12);
		real_t r2_2 = r2 * r2;
		real_t r3_2 = r2_2 * r2;
		real_t k2_r = B_eval * p2;
		real_t k2_psi = L_orbit / r2_2;
		real_t k2_p = -0.5 * ((dA_eval / (safe_A2 * safe_A2)) * (E_cons * E_cons) + dB_eval * (p2 * p2) - (2.0 * L_orbit * L_orbit) / r3_2);

		real_t r3 = max(r + 0.5 * dt * k2_r, 1.0e-9);
		real_t p3 = p_r + 0.5 * dt * k2_p;
		evaluate_null_cone_quantum_potentials(r3, mass, gamma_0, alpha_loop, chi_anom, l_planck, A_eval, B_eval, dA_eval, dB_eval, r0);
		real_t safe_A3 = (abs(A_eval) > 1.0e-12) ? A_eval : ((A_eval >= 0.0) ? 1.0e-12 : -1.0e-12);
		real_t r2_3 = r3 * r3;
		real_t r3_3 = r2_3 * r3;
		real_t k3_r = B_eval * p3;
		real_t k3_psi = L_orbit / r2_3;
		real_t k3_p = -0.5 * ((dA_eval / (safe_A3 * safe_A3)) * (E_cons * E_cons) + dB_eval * (p3 * p3) - (2.0 * L_orbit * L_orbit) / r3_3);

		real_t r4 = max(r + dt * k3_r, 1.0e-9);
		real_t p4 = p_r + dt * k3_p;
		evaluate_null_cone_quantum_potentials(r4, mass, gamma_0, alpha_loop, chi_anom, l_planck, A_eval, B_eval, dA_eval, dB_eval, r0);
		real_t safe_A4 = (abs(A_eval) > 1.0e-12) ? A_eval : ((A_eval >= 0.0) ? 1.0e-12 : -1.0e-12);
		real_t r2_4 = r4 * r4;
		real_t r3_4 = r2_4 * r4;
		real_t k4_r = B_eval * p4;
		real_t k4_psi = L_orbit / r2_4;
		real_t k4_p = -0.5 * ((dA_eval / (safe_A4 * safe_A4)) * (E_cons * E_cons) + dB_eval * (p4 * p4) - (2.0 * L_orbit * L_orbit) / r3_4);

		real_t sixth = dt / 6.0;
		r += sixth * (k1_r + 2.0 * k2_r + 2.0 * k3_r + k4_r);
		psi += sixth * (k1_psi + 2.0 * k2_psi + 2.0 * k3_psi + k4_psi);
		p_r += sixth * (k1_p + 2.0 * k2_p + 2.0 * k3_p + k4_p);

		if (isnan(r) || isinf(r) || isnan(p_r) || isinf(p_r) || isnan(psi) || isinf(psi)) {
			status |= 1u;
			throughput = 0.0;
			break;
		}

		if (r < 0.0) {
			r = -r;
			p_r = -p_r;
			psi += R_PI;
		}

		rvec2 sc_prev = R_SINCOS(prev_psi);
		rvec3 from_cart = prev_r * (sc_prev.y * er + sc_prev.x * e_tangent);
		rvec2 sc_curr = R_SINCOS(psi);
		rvec3 to_cart = r * (sc_curr.y * er + sc_curr.x * e_tangent);

		if (dark_matter_present) {
			rvec3 dm_middle = 0.5 * (from_cart + to_cart);
			rvec3 seg_vel = (to_cart - from_cart) / abs(dt);
			rvec3 kicked_vel = dark_matter_kick(dm_middle, seg_vel, dt);
			p_r = dot(kicked_vel, normalize(to_cart)) / max(B_eval, 1.0e-6);
			accum += throughput * rvec3(dark_matter_emission(dm_middle, length(to_cart - from_cart)));
		}

		if (bodies_traced) {
			rvec3 seg_vec = to_cart - from_cart;
			real_t seg_len = length(seg_vec);
			if (seg_len > 1.0e-12) {
				vec4 seg_limb;
				rvec3 seg_dir = seg_vec / seg_len;
				rvec3 bent_dir = seg_dir;
				bool seg_hit = intersect_bodies_geom(from_cart, seg_dir, seg_len, qm_body_geom, seg_limb, bent_dir);
				if (seg_limb.a < 0.9999) {
					accum += throughput * rvec3(seg_limb.rgb);
					throughput *= real_t(seg_limb.a);
				}
				if (seg_hit) {
					qm_pending_body = true;
					qm_body_throughput = throughput;
					status |= 16u;
					throughput = 0.0;
					break;
				}
				if (dot(bent_dir - seg_dir, bent_dir - seg_dir) > real_t(R_DIR_BENT_EPS)) {
					real_t A_b, B_b, dA_b, dB_b;
					evaluate_null_cone_quantum_potentials(r, mass, gamma_0, alpha_loop, chi_anom, l_planck, A_b, B_b, dA_b, dB_b, r0);
					rvec3 radial_hat = sc_curr.y * er + sc_curr.x * e_tangent;
					rvec3 tangent_hat = -sc_curr.x * er + sc_curr.y * e_tangent;
					real_t v_r_b = B_b * p_r;
					real_t v_t_b = L_orbit / max(r, real_t(1.0e-9));
					real_t spd_b = sqrt(v_r_b * v_r_b + v_t_b * v_t_b);
					real_t dot_r = dot(bent_dir, radial_hat);
					real_t dot_t = dot(bent_dir, tangent_hat);
					real_t proj_n = sqrt(dot_r * dot_r + dot_t * dot_t);
					if (spd_b > 1.0e-12 && proj_n > 1.0e-12) {
						p_r = -(dot_r / proj_n) * spd_b / max(B_b, real_t(1.0e-12));
						L_orbit = -(dot_t / proj_n) * spd_b * r;
					}
				}
			}
		}

		if (has_disk && from_cart.z * to_cart.z <= 0.0) {
			real_t z_span = abs(from_cart.z) + abs(to_cart.z);
			real_t s_cross = (z_span > 1.0e-15) ? (abs(from_cart.z) / z_span) : 0.5;
			rvec3 cross_cart = from_cart + s_cross * (to_cart - from_cart);
			real_t r_cross = length(cross_cart.xy);

			if (r_cross >= disk_inner && r_cross <= disk_outer && (!has_horizon || r_cross > rh * 1.02)) {
				status |= 4u;
				real_t l_over_e = L_orbit * orbit_normal.z / max(abs(E_cons), 1.0e-12);
				real_t g_doppler = disk_redshift(mass, 0.0, r_cross, l_over_e);
				redshift_rec = g_doppler;
				real_t azimuth = R_ATAN2(cross_cart.y, cross_cart.x);
				real_t nt_base = (pc.hydro_disk.model == 1u) ? nt_base_temperature(r_cross, mass, 0.0) : -1.0;
				real_t view_distance = max(length(obs_cart - cross_cart), 1.0e-9);
				real_t detail = clamp((2.0 * (has_horizon ? rh : r0) / view_distance) / max(angular_pixel_size * 24.0, 1.0e-9), 0.0, 1.0);
				vec3 disk_col;
				real_t disk_op;
				disk_shade_with_base(pc.primary_disk, mass, 0.0, disk_inner, disk_outer, r_cross, azimuth, g_doppler, time_val, detail, nt_base, disk_col, disk_op);
				accum += throughput * rvec3(disk_col);
				throughput *= (1.0 - disk_op);
			}
		}

		if (pc.jet.enabled > 0.5) {
			vec3 jet_rgb;
			real_t jet_transmittance;
			if (jet_integrate_segment(from_cart, to_cart, jet_rgb, jet_transmittance)) {
				accum += throughput * rvec3(jet_rgb);
				throughput *= jet_transmittance;
				status |= 32u;
			}
		}
	}

	if ((status & 3u) == 0u && has_horizon && r < 3.0 * (2.0 * mass)) {
		throughput = 0.0;
	}

	if ((status & 2u) != 0u || throughput > 0.01) {
		rvec2 sc_exit = R_SINCOS(psi);
		real_t cos_psi = sc_exit.y;
		real_t sin_psi = sc_exit.x;
		rvec3 radial_hat = cos_psi * er + sin_psi * e_tangent;
		rvec3 tangent_hat = -sin_psi * er + cos_psi * e_tangent;

		real_t A_exit, B_exit, da_exit, db_exit;
		evaluate_null_cone_quantum_potentials(r, mass, gamma_0, alpha_loop, chi_anom, l_planck, A_exit, B_exit, da_exit, db_exit, r0);
		real_t v_r = B_exit * p_r;
		real_t v_t = L_orbit / max(r, 1.0e-9);
		rvec3 exit_dir = -(v_r * radial_hat + v_t * tangent_hat);
		real_t exit_len = length(exit_dir);
		rvec3 norm_exit = (exit_len > 1.0e-12) ? (exit_dir / exit_len) : rvec3(0.0, 0.0, 1.0);

		bool exit_body_hit = false;
		if (bodies_traced) {
			vec4 exit_limb;
			rvec3 exit_origin = r * (cos_psi * er + sin_psi * e_tangent);
			exit_body_hit = intersect_bodies_geom(exit_origin, norm_exit, 1.0e30, qm_body_geom, exit_limb, norm_exit);
			if (exit_limb.a < 0.9999) {
				accum += throughput * rvec3(exit_limb.rgb);
				throughput *= real_t(exit_limb.a);
			}
			if (exit_body_hit) {
				qm_pending_body = true;
				qm_body_throughput = throughput;
				status |= 16u;
			}
		}
		if (!exit_body_hit) {
			out_need_sky = true;
			out_sky_dir = norm_exit;
			out_sky_throughput = throughput;
			status |= 2u;
		}
	}

	if (qm_pending_body) {
		out_need_body = true;
		out_body_geom = qm_body_geom;
		out_body_throughput = qm_body_throughput;
	}

	accum_out = accum;
	status_out = status;
	iters_out = iters;
	redshift_out = redshift_rec;
}

#else

void evaluate_null_cone_quantum_potentials_ds(
	vec2 r, vec2 mass, vec2 gamma_0, vec2 alpha_loop, vec2 chi_anom, vec2 l_planck,
	out vec2 A, out vec2 B, out vec2 dA_dr, out vec2 dB_dr, out vec2 r0
) {
	vec2 r_safe = ds_max(r, vec2(1e-12, 0.0));
	vec2 lp = ds_max(l_planck, vec2(1e-8, 0.0));
	r0 = ds_mul(ds_sqrt(ds_max(ds_mul(DS_TWO, gamma_0), vec2(1e-6, 0.0))), lp);
	vec2 ratio_lp = ds_div(r_safe, lp);
	vec2 ratio_lp2 = ds_mul(ratio_lp, ratio_lp);
	vec2 term_log = (ratio_lp.x > 1.0e15) ? ds_mul(DS_TWO, ds_log(ratio_lp)) : ds_log(ds_add(DS_ONE, ratio_lp2));
	vec2 deriv_log = (ratio_lp.x > 1.0e15) ? DS_TWO : ds_div(ds_mul(DS_TWO, ratio_lp2), ds_add(DS_ONE, ratio_lp2));
	vec2 k_log = ds_div(vec2(212.0, 0.0), ds_mul(vec2(45.0, 0.0), DS_PI));

	vec2 f0, df0_dr, psi_A, psi_B, dpsi_A, dpsi_B;
	if (ds_le(r0, r_safe)) {
		vec2 inv_r = ds_div(DS_ONE, r_safe);
		vec2 q = ds_mul(r0, inv_r), q2 = ds_mul(q, q), q3 = ds_mul(q2, q), q5 = ds_mul(q3, q2);
		vec2 d0 = ds_add(DS_ONE, q3), d5 = ds_add(DS_ONE, q5);
		vec2 m_r = ds_mul(mass, inv_r), lp_r = ds_mul(lp, inv_r), lp_r2 = ds_mul(lp_r, lp_r);
		vec2 scale = ds_div(lp_r2, d5), dscale = ds_mul(scale, inv_r);
		f0 = ds_sub(DS_ONE, ds_div(ds_mul(DS_TWO, m_r), d0));
		df0_dr = ds_neg(ds_div(ds_mul(ds_mul(DS_TWO, ds_mul(m_r, inv_r)), ds_sub(ds_mul(DS_TWO, q3), DS_ONE)), ds_mul(d0, d0)));
		psi_A = ds_mul(ds_add(ds_neg(alpha_loop), ds_mul(ds_mul(k_log, m_r), term_log)), scale);
		psi_B = ds_add(psi_A, ds_mul(ds_mul(chi_anom, m_r), scale));
		vec2 t1 = ds_mul(alpha_loop, ds_div(ds_sub(ds_mul(vec2(3.0, 0.0), q5), DS_TWO), d5));
		vec2 t2 = ds_mul(ds_mul(k_log, m_r), ds_add(ds_mul(ds_div(ds_sub(ds_mul(DS_TWO, q5), vec2(3.0, 0.0)), d5), term_log), deriv_log));
		dpsi_A = ds_mul(ds_sub(t2, t1), dscale);
		dpsi_B = ds_add(dpsi_A, ds_mul(ds_mul(chi_anom, m_r), ds_mul(ds_div(ds_sub(ds_mul(DS_TWO, q5), vec2(3.0, 0.0)), d5), dscale)));
	} else {
		vec2 inv_r0 = ds_div(DS_ONE, r0);
		vec2 iq = ds_mul(r_safe, inv_r0), iq2 = ds_mul(iq, iq), iq3 = ds_mul(iq2, iq), iq5 = ds_mul(iq3, iq2);
		vec2 d0 = ds_add(iq3, DS_ONE), d5 = ds_add(iq5, DS_ONE);
		vec2 m_r0 = ds_mul(mass, inv_r0), lp_r0 = ds_mul(lp, inv_r0), lp_r0_2 = ds_mul(lp_r0, lp_r0);
		vec2 scale = ds_div(lp_r0_2, d5), dscale = ds_mul(scale, inv_r0);
		f0 = ds_sub(DS_ONE, ds_div(ds_mul(DS_TWO, ds_mul(m_r0, iq2)), d0));
		df0_dr = ds_neg(ds_div(ds_mul(ds_mul(DS_TWO, ds_mul(m_r0, ds_mul(inv_r0, iq))), ds_sub(DS_TWO, iq3)), ds_mul(d0, d0)));
		psi_A = ds_mul(ds_add(ds_neg(ds_mul(alpha_loop, iq3)), ds_mul(ds_mul(k_log, ds_mul(m_r0, iq2)), term_log)), scale);
		psi_B = ds_add(psi_A, ds_mul(ds_mul(chi_anom, ds_mul(m_r0, iq2)), scale));
		vec2 t1 = ds_mul(ds_mul(alpha_loop, iq2), ds_div(ds_sub(vec2(3.0, 0.0), ds_mul(DS_TWO, iq5)), d5));
		vec2 t2 = ds_mul(ds_mul(k_log, ds_mul(m_r0, iq)), ds_add(ds_mul(ds_div(ds_sub(DS_TWO, ds_mul(vec2(3.0, 0.0), iq5)), d5), term_log), deriv_log));
		dpsi_A = ds_mul(ds_sub(t2, t1), dscale);
		dpsi_B = ds_add(dpsi_A, ds_mul(ds_mul(chi_anom, ds_mul(m_r0, iq)), ds_mul(ds_div(ds_sub(DS_TWO, ds_mul(vec2(3.0, 0.0), iq5)), d5), dscale)));
	}

	vec2 op_A = ds_add(DS_ONE, psi_A), op_B = ds_add(DS_ONE, psi_B);
	A = ds_mul(f0, op_A); B = ds_mul(f0, op_B);
	dA_dr = ds_add(ds_mul(df0_dr, op_A), ds_mul(f0, dpsi_A));
	dB_dr = ds_add(ds_mul(df0_dr, op_B), ds_mul(f0, dpsi_B));
}

vec2 quantum_black_hole_outer_horizon_ds(vec2 mass, vec2 gamma_0, vec2 l_planck) {
	vec2 lp = ds_max(l_planck, vec2(1e-8, 0.0));
	vec2 r0 = ds_mul(ds_sqrt(ds_max(ds_mul(DS_TWO, gamma_0), vec2(1e-6, 0.0))), lp);
	vec2 rs = ds_mul(DS_TWO, ds_max(mass, vec2(1e-9, 0.0)));
	vec2 q = ds_div(r0, rs);
	vec2 q3 = ds_mul(q, ds_mul(q, q));
	if (27.0 * q3.x >= 4.0) return DS_ZERO;
	vec2 arg = ds_clamp(ds_sub(DS_ONE, ds_mul(vec2(13.5, 0.0), q3)), vec2(-1.0, 0.0), DS_ONE);
	vec2 phi = ds_acos(arg);
	return ds_mul(ds_div(rs, vec2(3.0, 0.0)), ds_add(DS_ONE, ds_mul(DS_TWO, ds_cos(ds_div(phi, vec2(3.0, 0.0))))));
}

void trace_null_cone_quantum_black_hole_ds(
	ds_vec3 ray_dir, out vec3 accum_out, out uint status_out, out uint iters_out, out float redshift_out,
	out bool out_need_body, out BodyHitGeom out_body_geom, out float out_body_throughput,
	out bool out_need_sky, out ds_vec3 out_sky_dir, out float out_sky_throughput
) {
	out_need_body = false;
	out_body_throughput = 0.0;
	out_need_sky = false;
	out_sky_dir = ray_dir;
	out_sky_throughput = 0.0;
	vec2 mass = ds_max(ds_from_u64(pc.metric_mass), vec2(1e-9, 0.0));
	vec2 gamma_0 = ds_max(ds_from_u64(pc.quantum_gamma0), vec2(1e-6, 0.0));
	vec2 alpha_loop = ds_max(ds_from_u64(pc.quantum_alpha_loop), DS_ZERO);
	vec2 chi_anom = ds_from_u64(pc.quantum_chi_anom);
	vec2 l_planck = ds_max(ds_from_u64(pc.quantum_l_planck), vec2(1e-8, 0.0));

	vec2 r0, at, bt, dat, dbt;
	evaluate_null_cone_quantum_potentials_ds(ds_mul(vec2(10.0, 0.0), mass), mass, gamma_0, alpha_loop, chi_anom, l_planck, at, bt, dat, dbt, r0);
	vec2 rh = quantum_black_hole_outer_horizon_ds(mass, gamma_0, l_planck);
	bool has_horizon = (rh.x > 0.0);

	vec2 r_floor = has_horizon ? ds_mul(rh, vec2(1.02, 0.0)) : ds_mul(r0, vec2(1.05, 0.0));
	vec2 obs_r = ds_max(ds_from_u64(pc.observer_position_xy.zw), r_floor);
	vec2 obs_th = ds_clamp(ds_from_u64(pc.observer_position_zw.xy), vec2(0.001, 0.0), ds_sub(DS_PI, vec2(0.001, 0.0)));
	vec2 obs_ph = ds_from_u64(pc.observer_position_zw.zw);
	vec2 sin_to, cos_to, sin_po, cos_po;
	ds_sincos(obs_th, sin_to, cos_to);
	ds_sincos(obs_ph, sin_po, cos_po);
	ds_vec3 er = dsv3(ds_mul(sin_to, cos_po), ds_mul(sin_to, sin_po), cos_to);
	ds_vec3 eth = dsv3(ds_mul(cos_to, cos_po), ds_mul(cos_to, sin_po), ds_neg(sin_to));
	ds_vec3 eph = dsv3(ds_neg(sin_po), cos_po, DS_ZERO);

	vec2 n_r = dsv3_dot(ray_dir, er), n_th = dsv3_dot(ray_dir, eth), n_ph = dsv3_dot(ray_dir, eph);
	vec2 tangential = ds_sqrt(ds_max(ds_add(ds_mul(n_th, n_th), ds_mul(n_ph, n_ph)), DS_ZERO));
	ds_vec3 e_tangent = (tangential.x > 1e-12) ? dsv3_scale(dsv3_add(dsv3_scale(eth, n_th), dsv3_scale(eph, n_ph)), ds_div(DS_ONE, tangential)) : eth;
	ds_vec3 orbit_normal = dsv3_cross(er, e_tangent);

	vec2 a_obs, b_obs, da_obs, db_obs;
	evaluate_null_cone_quantum_potentials_ds(obs_r, mass, gamma_0, alpha_loop, chi_anom, l_planck, a_obs, b_obs, da_obs, db_obs, r0);
	vec2 L_orbit = ds_div(ds_mul(obs_r, tangential), ds_sqrt(ds_max(a_obs, vec2(1e-12, 0.0))));
	vec2 p_r = ds_div(ds_neg(n_r), ds_sqrt(ds_max(ds_mul(a_obs, b_obs), vec2(1e-12, 0.0))));
	vec2 r = obs_r, psi = DS_ZERO;

	float lp_m = l_planck.x / mass.x;
	float isco_shift = lp_m * lp_m * ((11.0 * alpha_loop.x) / 72.0 + (53.0 / (135.0 * PI_F)) * (log(max(6.0 * mass.x / l_planck.x, 1.0)) - 17.0 / 36.0));
	float isco = max(6.0 * mass.x * (1.0 - isco_shift), max(rh.x * 1.05, r0.x * 1.05));
	float disk_inner = isco * max(pc.primary_disk.inner_radius_scale, 1.0);
	float disk_outer = max(pc.primary_disk.outer_radius_mass_units * mass.x, disk_inner * 1.05);
	bool has_disk = (pc.primary_disk.enabled > 0.5);

	vec3 accum = vec3(0.0);
	float throughput = 1.0, redshift_rec = 1.0;
	uint status = 0u, iters = 0u;
	bool bodies_traced = ((pc.render_flags & (1u << 12)) != 0u) && pc.body_count > 0u && ((pc.render_flags & (1u << 17)) == 0u);
	bool dm_present = pc.dark_matter.halo_count > 0u && pc.dark_matter.flags != 0u;
	ds_vec3 obs_cart = dsv3_scale(er, obs_r);
	float escape_r = f64(pc.escape_radius), step_f = f64(pc.step_size_factor), min_st = f64(pc.min_step_size), max_st = f64(pc.max_step_size), far_sc = f64(pc.far_field_step_scale), time_f = f64(pc.time);
	float ang_px = f64(pc.field_of_view_rad) / max(float(pc.screen_width), 1.0);

	for (uint step = 0u; step < pc.max_integration_steps && throughput > 0.01; ++step) {
		iters = step + 1u;
		if (ds_isnan(r) || ds_isinf(r) || ds_isnan(p_r) || ds_isinf(p_r) || ds_isnan(psi) || ds_isinf(psi)) { status |= 1u; throughput = 0.0; break; }
		if (has_horizon && r.x <= rh.x * 1.0001) { status |= 1u; throughput = 0.0; break; }
		if (!has_horizon && r.x <= r0.x * 0.1) { status |= 1u; throughput = 0.0; break; }
		if (r.x >= escape_r) { status |= 2u; break; }

		float r_ref = has_horizon ? rh.x : r0.x;
		float r_sc = max(r.x - r_ref, 0.02 * mass.x);
		float ff = 1.0 + (far_sc - 1.0) * clamp((r.x - 20.0 * r_ref) / max(80.0 * r_ref, 1e-9), 0.0, 1.0);
		vec2 dt = ds_from_f(-clamp(step_f * sqrt(r.x * r_sc) * ff, min_st, max_st * far_sc));
		vec2 hdt = ds_mul(DS_HALF, dt);

		vec2 prev_r = r, prev_psi = psi;
		vec2 Ae, Be, dAe, dBe;
		evaluate_null_cone_quantum_potentials_ds(r, mass, gamma_0, alpha_loop, chi_anom, l_planck, Ae, Be, dAe, dBe, r0);
		vec2 sA1 = (abs(Ae.x) > 1e-12) ? Ae : vec2(Ae.x >= 0.0 ? 1e-12 : -1e-12, 0.0);
		vec2 sr1 = ds_max(r, vec2(1e-9, 0.0)), r21 = ds_mul(sr1, sr1), r31 = ds_mul(r21, sr1);
		vec2 k1r = ds_mul(Be, p_r), k1psi = ds_div(L_orbit, r21);
		vec2 k1p = ds_mul(vec2(-0.5, 0.0), ds_sub(ds_add(ds_div(dAe, ds_mul(sA1, sA1)), ds_mul(dBe, ds_mul(p_r, p_r))), ds_div(ds_mul(DS_TWO, ds_mul(L_orbit, L_orbit)), r31)));

		vec2 r2 = ds_max(ds_add(r, ds_mul(hdt, k1r)), vec2(1e-9, 0.0)), p2 = ds_add(p_r, ds_mul(hdt, k1p));
		evaluate_null_cone_quantum_potentials_ds(r2, mass, gamma_0, alpha_loop, chi_anom, l_planck, Ae, Be, dAe, dBe, r0);
		vec2 sA2 = (abs(Ae.x) > 1e-12) ? Ae : vec2(Ae.x >= 0.0 ? 1e-12 : -1e-12, 0.0);
		vec2 r22 = ds_mul(r2, r2), r32 = ds_mul(r22, r2);
		vec2 k2r = ds_mul(Be, p2), k2psi = ds_div(L_orbit, r22);
		vec2 k2p = ds_mul(vec2(-0.5, 0.0), ds_sub(ds_add(ds_div(dAe, ds_mul(sA2, sA2)), ds_mul(dBe, ds_mul(p2, p2))), ds_div(ds_mul(DS_TWO, ds_mul(L_orbit, L_orbit)), r32)));

		vec2 r3 = ds_max(ds_add(r, ds_mul(hdt, k2r)), vec2(1e-9, 0.0)), p3 = ds_add(p_r, ds_mul(hdt, k2p));
		evaluate_null_cone_quantum_potentials_ds(r3, mass, gamma_0, alpha_loop, chi_anom, l_planck, Ae, Be, dAe, dBe, r0);
		vec2 sA3 = (abs(Ae.x) > 1e-12) ? Ae : vec2(Ae.x >= 0.0 ? 1e-12 : -1e-12, 0.0);
		vec2 r23 = ds_mul(r3, r3), r33 = ds_mul(r23, r3);
		vec2 k3r = ds_mul(Be, p3), k3psi = ds_div(L_orbit, r23);
		vec2 k3p = ds_mul(vec2(-0.5, 0.0), ds_sub(ds_add(ds_div(dAe, ds_mul(sA3, sA3)), ds_mul(dBe, ds_mul(p3, p3))), ds_div(ds_mul(DS_TWO, ds_mul(L_orbit, L_orbit)), r33)));

		vec2 r4 = ds_max(ds_add(r, ds_mul(dt, k3r)), vec2(1e-9, 0.0)), p4 = ds_add(p_r, ds_mul(dt, k3p));
		evaluate_null_cone_quantum_potentials_ds(r4, mass, gamma_0, alpha_loop, chi_anom, l_planck, Ae, Be, dAe, dBe, r0);
		vec2 sA4 = (abs(Ae.x) > 1e-12) ? Ae : vec2(Ae.x >= 0.0 ? 1e-12 : -1e-12, 0.0);
		vec2 r24 = ds_mul(r4, r4), r34 = ds_mul(r24, r4);
		vec2 k4r = ds_mul(Be, p4), k4psi = ds_div(L_orbit, r24);
		vec2 k4p = ds_mul(vec2(-0.5, 0.0), ds_sub(ds_add(ds_div(dAe, ds_mul(sA4, sA4)), ds_mul(dBe, ds_mul(p4, p4))), ds_div(ds_mul(DS_TWO, ds_mul(L_orbit, L_orbit)), r34)));

		vec2 sixth = ds_div(dt, vec2(6.0, 0.0));
		r = ds_add(r, ds_mul(sixth, ds_add(ds_add(k1r, k4r), ds_mul(DS_TWO, ds_add(k2r, k3r)))));
		psi = ds_add(psi, ds_mul(sixth, ds_add(ds_add(k1psi, k4psi), ds_mul(DS_TWO, ds_add(k2psi, k3psi)))));
		p_r = ds_add(p_r, ds_mul(sixth, ds_add(ds_add(k1p, k4p), ds_mul(DS_TWO, ds_add(k2p, k3p)))));

		if (ds_isnan(r) || ds_isinf(r) || ds_isnan(p_r) || ds_isinf(p_r) || ds_isnan(psi) || ds_isinf(psi)) { status |= 1u; throughput = 0.0; break; }
		if (r.x < 0.0) { r = ds_neg(r); p_r = ds_neg(p_r); psi = ds_add(psi, DS_PI); }

		vec2 sp0, cp0, sp1, cp1;
		ds_sincos(prev_psi, sp0, cp0);
		ds_sincos(psi, sp1, cp1);
		ds_vec3 from_c = dsv3_scale(dsv3_add(dsv3_scale(er, cp0), dsv3_scale(e_tangent, sp0)), prev_r);
		ds_vec3 to_c = dsv3_scale(dsv3_add(dsv3_scale(er, cp1), dsv3_scale(e_tangent, sp1)), r);

		if (dm_present) {
			ds_vec3 dm_mid = dsv3_scale(dsv3_add(from_c, to_c), DS_HALF);
			ds_vec3 seg_vel = dsv3_scale(dsv3_sub(to_c, from_c), ds_from_f(1.0 / abs(dt.x)));
			ds_vec3 kv = dark_matter_kick_ds(dm_mid, seg_vel, dt);
			p_r = ds_div(dsv3_dot(kv, dsv3_norm(to_c)), ds_max(Be, vec2(1e-6, 0.0)));
			accum += throughput * dark_matter_emission(dsv3_to_vec3(dm_mid), dsv3_len(dsv3_sub(to_c, from_c)).x);
		}
		if (bodies_traced) {
			ds_vec3 seg = dsv3_sub(to_c, from_c);
			float slen = dsv3_len(seg).x;
			if (slen > 1e-12) {
				BodyHitGeom qm_geom; vec4 seg_limb;
				ds_vec3 seg_dir = dsv3_scale(seg, ds_div(DS_ONE, dsv3_len(seg)));
				ds_vec3 bent_dir = seg_dir;
				bool seg_hit = intersect_bodies_geom(from_c, seg_dir, slen, qm_geom, seg_limb, bent_dir);
				if (seg_limb.a < 0.9999) { accum += throughput * seg_limb.rgb; throughput *= seg_limb.a; }
				if (seg_hit) { out_need_body = true; out_body_geom = qm_geom; out_body_throughput = throughput; status |= 16u; throughput = 0.0; break; }
				if (dsv3_len2(dsv3_sub(bent_dir, seg_dir)).x > float(R_DIR_BENT_EPS)) {
					vec2 Ab, Bb, dAb, dBb;
					evaluate_null_cone_quantum_potentials_ds(r, mass, gamma_0, alpha_loop, chi_anom, l_planck, Ab, Bb, dAb, dBb, r0);
					ds_vec3 rh_b = dsv3_add(dsv3_scale(er, cp1), dsv3_scale(e_tangent, sp1));
					ds_vec3 th_b = dsv3_add(dsv3_scale(er, ds_neg(sp1)), dsv3_scale(e_tangent, cp1));
					vec2 vr_b = ds_mul(Bb, p_r), vt_b = ds_div(L_orbit, ds_max(r, vec2(1e-9, 0.0)));
					vec2 spd_b = ds_sqrt(ds_add(ds_mul(vr_b, vr_b), ds_mul(vt_b, vt_b)));
					vec2 dr_b = dsv3_dot(bent_dir, rh_b), dt_b = dsv3_dot(bent_dir, th_b);
					vec2 pn_b = ds_sqrt(ds_add(ds_mul(dr_b, dr_b), ds_mul(dt_b, dt_b)));
					if (spd_b.x > 1e-12 && pn_b.x > 1e-12) {
						p_r = ds_div(ds_mul(ds_neg(ds_div(dr_b, pn_b)), spd_b), ds_max(Bb, vec2(1e-12, 0.0)));
						L_orbit = ds_mul(ds_mul(ds_neg(ds_div(dt_b, pn_b)), spd_b), r);
					}
				}
			}
		}
		if (has_disk && from_c.z.x * to_c.z.x <= 0.0) {
			float zp = abs(from_c.z.x), zc = abs(to_c.z.x);
			float s_cr = (zp + zc > 1e-12) ? (zp / (zp + zc)) : 0.5;
			vec3 cp = dsv3_to_vec3(from_c) + s_cr * (dsv3_to_vec3(to_c) - dsv3_to_vec3(from_c));
			float r_cr = length(cp.xy);
			if (r_cr >= disk_inner && r_cr <= disk_outer && (!has_horizon || r_cr > rh.x * 1.02)) {
				status |= 4u;
				vec2 l_over_e = ds_mul(L_orbit, orbit_normal.z);
				float g_dop = disk_redshift_ds(mass, DS_ZERO, ds_from_f(r_cr), l_over_e);
				redshift_rec = g_dop;
				float az = atan(cp.y, cp.x), nt_base = (pc.hydro_disk.model == 1u) ? nt_base_temperature(r_cr, mass.x, 0.0) : -1.0;
				float vd = max(length(dsv3_to_vec3(obs_cart) - cp), 1e-9);
				float detail = clamp((2.0 * r_ref / vd) / max(ang_px * 24.0, 1e-9), 0.0, 1.0);
				vec3 dc; float dop;
				disk_shade_with_base(pc.primary_disk, mass.x, 0.0, disk_inner, disk_outer, r_cr, az, g_dop, time_f, detail, nt_base, dc, dop);
				accum += throughput * dc; throughput *= (1.0 - dop);
			}
		}
		if (pc.jet.enabled > 0.5) {
			vec3 jet_rgb; float jet_tr;
			if (jet_integrate_segment(from_c, to_c, jet_rgb, jet_tr)) { accum += throughput * jet_rgb; throughput *= jet_tr; status |= 32u; }
		}
	}

	if ((status & 3u) == 0u && has_horizon && r.x < 6.0 * mass.x) throughput = 0.0;
	if ((status & 2u) != 0u || throughput > 0.01) {
		vec2 sp, cp;
		ds_sincos(psi, sp, cp);
		ds_vec3 rh = dsv3_add(dsv3_scale(er, cp), dsv3_scale(e_tangent, sp));
		ds_vec3 th = dsv3_add(dsv3_scale(er, ds_neg(sp)), dsv3_scale(e_tangent, cp));
		vec2 Ax, Bx, dAx, dBx;
		evaluate_null_cone_quantum_potentials_ds(r, mass, gamma_0, alpha_loop, chi_anom, l_planck, Ax, Bx, dAx, dBx, r0);
		vec2 vr = ds_mul(Bx, p_r), vt = ds_div(L_orbit, ds_max(r, vec2(1e-9, 0.0)));
		ds_vec3 norm_exit = dsv3_norm(dsv3_neg(dsv3_add(dsv3_scale(rh, vr), dsv3_scale(th, vt))));
		bool exit_hit = false;
		if (bodies_traced) {
			BodyHitGeom exit_geom; vec4 exit_limb;
			exit_hit = intersect_bodies_geom(dsv3_scale(rh, r), norm_exit, 1e30, exit_geom, exit_limb, norm_exit);
			if (exit_limb.a < 0.9999) { accum += throughput * exit_limb.rgb; throughput *= exit_limb.a; }
			if (exit_hit) { out_need_body = true; out_body_geom = exit_geom; out_body_throughput = throughput; status |= 16u; }
		}
		if (!exit_hit) { out_need_sky = true; out_sky_dir = norm_exit; out_sky_throughput = throughput; status |= 2u; }
	}
	accum_out = accum; status_out = status; iters_out = iters; redshift_out = redshift_rec;
}

#endif
