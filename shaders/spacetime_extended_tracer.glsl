#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)

void warp_shape(real_t rs, out real_t f, out real_t df) {
	real_t sigma = max(PC_REAL(warp_wall_sharpness), 1.0e-3);
	real_t radius = max(PC_REAL(warp_bubble_radius), 1.0e-3);
	real_t tp = R_TANH(sigma * (rs + radius));
	real_t tm = R_TANH(sigma * (rs - radius));
	real_t tr = R_TANH(sigma * radius);
	f = (tp - tm) / (2.0 * tr);
	df = sigma * ((1.0 - tp * tp) - (1.0 - tm * tm)) / (2.0 * tr);
}

real_t tabulated_hubble(real_t a) {
	uint n = min(pc.cosmology.table_size, 192u);
	if (n < 2u) return real_t(max(pc.cosmology.hubble0, 1.0e-6f));
	real_t log_min = real_t(pc.cosmology.table_log_a_min);
	real_t span = max(real_t(pc.cosmology.table_log_a_max) - log_min, real_t(1.0e-9));
	real_t x = clamp((R_LOG(max(a, real_t(1.0e-6))) - log_min) / span, real_t(0.0), real_t(1.0)) * real_t(n - 1u);
	uint i0 = min(uint(x), n - 2u);
	real_t f = x - real_t(i0);
	real_t log_e = real_t(pc.cosmology.log_hubble[i0]) * (real_t(1.0) - f) + real_t(pc.cosmology.log_hubble[i0 + 1u]) * f;
	return real_t(pc.cosmology.hubble0) * R_EXP(log_e);
}

real_t flrw_hubble(real_t a) {
	uint eff_m = effective_metric_type();
	if (eff_m == 11u || eff_m == 12u) {
		return tabulated_hubble(a);
	}
	real_t h0 = max(sqrt(max(PC_REAL(cosmological_lambda), 0.0) / 2.1), 1.0e-3);
	real_t inv_a = 1.0 / max(a, 1.0e-6);
	real_t inv_a3 = inv_a * inv_a * inv_a;
	return h0 * sqrt(9.0e-5 * inv_a3 * inv_a + 0.3 * inv_a3 + 0.7);
}

rvec4 warp_acceleration(rvec3 x, rvec4 u) {
	real_t rs = max(length(x), 1.0e-9);
	real_t f;
	real_t df;
	warp_shape(rs, f, df);
	real_t s = PC_REAL(warp_velocity) * f;
	rvec3 grad = (PC_REAL(warp_velocity) * df / rs) * x;
	real_t ut = u.x;
	rvec3 us = u.yzw;
	real_t ug = dot(us, grad);
	real_t term_common = s * ut * ut - ut * us.x;
	real_t a_t = ug * (2.0 * s * ut - us.x);
	real_t a_x = -ug * ut - grad.x * term_common;
	real_t a_y = -grad.y * term_common;
	real_t a_z = -grad.z * term_common;
	return rvec4(a_t + s * a_x, s * a_t - (1.0 - s * s) * a_x, -a_y, -a_z);
}

rvec4 wormhole_acceleration(rvec4 x, rvec4 u) {
	real_t b0 = max(PC_REAL(wormhole_throat), 1.0e-3);
	real_t l = x.y;
	real_t r2 = l * l + b0 * b0;
	real_t r = sqrt(r2);
	real_t tidal = PC_REAL(wormhole_tidal_potential);
	real_t dphi = tidal * l / (r2 * r);
	real_t e2 = R_EXP(-2.0 * tidal / r);
	rvec2 sc = R_SINCOS(x.z);
	real_t sin_t = sc.x;
	real_t cos_t = sc.y;
	real_t safe_sin = (abs(sin_t) > 1.0e-9) ? sin_t : ((sin_t >= 0.0) ? 1.0e-9 : -1.0e-9);
	real_t g = l / r2;
	return rvec4(
		-2.0 * dphi * u.x * u.y,
		-dphi * e2 * u.x * u.x + l * u.z * u.z + l * sin_t * sin_t * u.w * u.w,
		-2.0 * g * u.y * u.z + sin_t * cos_t * u.w * u.w,
		-2.0 * g * u.y * u.w - 2.0 * (cos_t / safe_sin) * u.z * u.w
	);
}

void ext_derivative(uint kind, rvec4 x, rvec4 u, out rvec4 dx, out rvec4 du) {
	if (kind == 7u) {
		real_t a = max(x.x, 1.0e-6);
		real_t h = flrw_hubble(a);
		real_t speed_sq = dot(u.yzw, u.yzw);
		dx = rvec4(a * h * u.x, u.yzw);
		du = rvec4(-a * a * h * speed_sq, -2.0 * h * u.x * u.yzw);
	} else if (kind == 8u) {
		dx = u;
		du = wormhole_acceleration(x, u);
	} else {
		dx = u;
		du = warp_acceleration(x.yzw, u);
	}
}

void ext_rk4(uint kind, inout rvec4 x, inout rvec4 u, real_t dt) {
	rvec4 k1x;
	rvec4 k1u;
	rvec4 k2x;
	rvec4 k2u;
	rvec4 k3x;
	rvec4 k3u;
	rvec4 k4x;
	rvec4 k4u;
	ext_derivative(kind, x, u, k1x, k1u);
	ext_derivative(kind, x + 0.5 * dt * k1x, u + 0.5 * dt * k1u, k2x, k2u);
	ext_derivative(kind, x + 0.5 * dt * k2x, u + 0.5 * dt * k2u, k3x, k3u);
	ext_derivative(kind, x + dt * k3x, u + dt * k3u, k4x, k4u);
	real_t sixth = dt / 6.0;
	x += sixth * (k1x + 2.0 * k2x + 2.0 * k3x + k4x);
	u += sixth * (k1u + 2.0 * k2u + 2.0 * k3u + k4u);
}

rvec3 ext_cartesian(uint kind, rvec4 x, real_t b0) {
	if (kind == 8u) {
		return spherical_to_cartesian(sqrt(x.y * x.y + b0 * b0), x.z, x.w);
	}
	return x.yzw;
}

void trace_extended_metric(
	rvec3 ray_dir, out rvec3 accum_out, out uint status_out, out uint iters_out, out real_t redshift_out,
	out bool out_need_body, out BodyHitGeom out_body_geom, out real_t out_body_throughput,
	out bool out_need_sky, out rvec3 out_sky_dir, out real_t out_sky_throughput,
	out uint out_sky_post_mode, out float out_sky_scale
) {
	out_need_body = false;
	out_body_throughput = 0.0;
	out_need_sky = false;
	out_sky_dir = ray_dir;
	out_sky_throughput = 0.0;
	out_sky_post_mode = 0u;
	out_sky_scale = 1.0;
	uint eff_m = effective_metric_type();
	uint kind = (eff_m == 11u || eff_m == 12u) ? 7u : eff_m;
	rvec4 obs_pos = PC_OBS_POS();
	real_t obs_r = max(obs_pos.y, 1.0e-6);
	real_t obs_th = clamp(obs_pos.z, 0.001, R_PI - 0.001);
	real_t obs_ph = obs_pos.w;
	rvec3 obs_cart = spherical_to_cartesian(obs_r, obs_th, obs_ph);
	rvec2 sc_obs = R_SINCOS(obs_th);
	rvec2 sc_po = R_SINCOS(obs_ph);
	rvec3 er = rvec3(sc_obs.x * sc_po.y, sc_obs.x * sc_po.x, sc_obs.y);
	rvec3 eth = rvec3(sc_obs.y * sc_po.y, sc_obs.y * sc_po.x, -sc_obs.x);
	rvec3 eph = rvec3(-sc_po.x, sc_po.y, 0.0);
	real_t b0 = max(PC_REAL(wormhole_throat), 1.0e-3);

	rvec4 x = rvec4(0.0, obs_cart);
	rvec4 u = rvec4(-1.0, ray_dir);
	if (kind == 8u) {
		real_t r_areal = max(obs_r, b0 * 1.0001);
		real_t l0 = sqrt(max(r_areal * r_areal - b0 * b0, 0.0));
		x = rvec4(0.0, l0, obs_th, obs_ph);
		u = rvec4(-R_EXP(PC_REAL(wormhole_tidal_potential) / r_areal), dot(ray_dir, er), dot(ray_dir, eth) / r_areal, dot(ray_dir, eph) / (r_areal * sc_obs.x));
	} else if (kind == 9u) {
		real_t wf;
		real_t wdf;
		warp_shape(length(obs_cart), wf, wdf);
		u = rvec4(-1.0, ray_dir.x - PC_REAL(warp_velocity) * wf, ray_dir.y, ray_dir.z);
	} else {
		x = rvec4(1.0, obs_cart);
	}

	rvec3 accum = rvec3(0.0);
	real_t throughput = 1.0;
	uint status = 0u;
	uint iters = 0u;
	real_t redshift = 1.0;
	bool exited = false;
	bool bodies_traced = ((pc.render_flags & (1u << 12)) != 0u) && pc.body_count > 0u;
	bool dark_matter_active = pc.dark_matter.halo_count > 0u && pc.dark_matter.flags != 0u && kind != 8u;
	real_t escape = max(PC_REAL(escape_radius), 1.0);
	real_t warp_radius = max(PC_REAL(warp_bubble_radius), 1.0e-3);
	real_t warp_sigma = max(PC_REAL(warp_wall_sharpness), 1.0e-3);
	real_t far_scale = PC_REAL(far_field_step_scale);
	real_t step_factor = PC_REAL(step_size_factor);
	real_t min_step = PC_REAL(min_step_size);
	real_t max_step = PC_REAL(max_step_size);
	real_t pole_scale = PC_REAL(pole_guard_precision_scale);
	rvec3 prev_cart = ext_cartesian(kind, x, b0);
	bool prev_valid = (kind != 8u) || (x.y > 0.0);
	bool ext_pending_body = false;
	BodyHitGeom ext_body_geom;
	real_t ext_body_throughput = 0.0;

	for (uint step = 0u; step < pc.max_integration_steps && throughput > 0.01; ++step) {
		iters = step + 1u;
		real_t radius_xyz = length(x.yzw);
		if (kind == 8u && abs(x.y) >= escape) {
			exited = true;
			break;
		}
		if (kind == 9u && radius_xyz >= escape) {
			exited = true;
			break;
		}
		if (kind == 7u) {
			if (x.x < 1.0e-3) {
				status = 1u;
				throughput = 0.0;
				break;
			}
			if (radius_xyz >= escape) {
				exited = true;
				break;
			}
		}

		real_t dt_mag;
		if (kind == 8u) {
			real_t r_areal = sqrt(x.y * x.y + b0 * b0);
			rvec2 sc = R_SINCOS(x.z);
			real_t pole_guard = clamp(abs(sc.x) * 12.0 * pole_scale, 0.02, 1.0);
			real_t far_factor = 1.0 + (far_scale - 1.0) * clamp((r_areal - 20.0 * b0) / max(80.0 * b0, 1.0e-9), 0.0, 1.0);
			dt_mag = clamp(step_factor * sqrt(r_areal * b0) * far_factor, min_step, max_step * far_scale) * pole_guard;
		} else if (kind == 9u) {
			real_t wall_scale = abs(radius_xyz - warp_radius) + 1.0 / warp_sigma;
			real_t far_factor = 1.0 + (far_scale - 1.0) * clamp((radius_xyz - 3.0 * warp_radius) / max(10.0 * warp_radius, 1.0e-9), 0.0, 1.0);
			dt_mag = clamp(step_factor * wall_scale * far_factor, min_step, max_step * far_scale);
		} else {
			real_t h = flrw_hubble(x.x);
			real_t speed = max(length(u.yzw), 1.0e-9);
			real_t spatial_step = step_factor * 30.0 / speed;
			real_t time_step = 0.03 / max(h * abs(u.x), 1.0e-12);
			dt_mag = clamp(min(spatial_step, time_step), 1.0e-9, max_step * far_scale);
		}
		if (dark_matter_active) {
			dt_mag = min(dt_mag, dark_matter_step_limit(prev_cart) / max(length(u.yzw), 1.0));
		}

		ext_rk4(kind, x, u, dt_mag);

		if (any(isnan(x)) || any(isinf(x)) || any(isnan(u)) || any(isinf(u))) {
			status = 1u;
			throughput = 0.0;
			break;
		}

		if (kind == 8u) {
			if (x.z < 0.0) {
				x.z = -x.z;
				x.w += R_PI;
				u.z = -u.z;
			} else if (x.z > R_PI) {
				x.z = 2.0 * R_PI - x.z;
				x.w += R_PI;
				u.z = -u.z;
			}
		}

		rvec3 cart = ext_cartesian(kind, x, b0);
		if (dark_matter_active) {
			rvec3 middle = 0.5 * (prev_cart + cart);
			if (kind == 9u) {
				real_t wf;
				real_t wdf;
				warp_shape(length(x.yzw), wf, wdf);
				rvec3 shift = rvec3(PC_REAL(warp_velocity) * wf, 0.0, 0.0);
				u = rvec4(u.x, dark_matter_kick(middle, u.yzw + shift, dt_mag) - shift);
			} else {
				u = rvec4(u.x, dark_matter_kick(middle, u.yzw, dt_mag));
			}
			accum += throughput * rvec3(dark_matter_emission(middle, length(cart - prev_cart)));
		}

		bool cart_valid = (kind != 8u) || (x.y > 0.0);
		if (bodies_traced && prev_valid && cart_valid) {
			rvec3 segment = cart - prev_cart;
			real_t segment_length = length(segment);
			if (segment_length > 1.0e-12) {
				vec4 seg_limb;
				rvec3 seg_dir = segment / segment_length;
				rvec3 bent_dir = seg_dir;
				bool seg_hit = intersect_bodies_geom(prev_cart, seg_dir, segment_length, ext_body_geom, seg_limb, bent_dir);
				if (seg_limb.a < 0.9999) {
					accum += throughput * rvec3(seg_limb.rgb);
					throughput *= real_t(seg_limb.a);
				}
				if (seg_hit) {
					ext_pending_body = true;
					ext_body_throughput = throughput;
					status |= 16u;
					throughput = 0.0;
					break;
				}
				if (dot(bent_dir - seg_dir, bent_dir - seg_dir) > real_t(R_DIR_BENT_EPS)) {
					if (kind == 8u) {
						real_t r_ar = sqrt(x.y * x.y + b0 * b0);
						rvec2 sc_t = R_SINCOS(x.z);
						rvec2 sc_p = R_SINCOS(x.w);
						rvec3 er_w = rvec3(sc_t.x * sc_p.y, sc_t.x * sc_p.x, sc_t.y);
						rvec3 eth_w = rvec3(sc_t.y * sc_p.y, sc_t.y * sc_p.x, -sc_t.x);
						rvec3 eph_w = rvec3(-sc_p.x, sc_p.y, 0.0);
						real_t dr_d = (x.y / r_ar) * u.y;
						rvec3 v_w = dr_d * er_w + (r_ar * u.z) * eth_w + (r_ar * sc_t.x * u.w) * eph_w;
						rvec3 v_new = rotate_between_unit_dirs(v_w, seg_dir, bent_dir);
						real_t safe_sin = (abs(sc_t.x) > 1.0e-9) ? sc_t.x : ((sc_t.x >= 0.0) ? real_t(1.0e-9) : real_t(-1.0e-9));
						u.y = dot(v_new, er_w) * (r_ar / max(x.y, real_t(1.0e-9)));
						u.z = dot(v_new, eth_w) / r_ar;
						u.w = dot(v_new, eph_w) / (r_ar * safe_sin);
					} else {
						u.yzw = rotate_between_unit_dirs(u.yzw, seg_dir, bent_dir);
					}
				}
			}
		}
		prev_cart = cart;
		prev_valid = cart_valid;
	}

	if (exited) {
		rvec3 sky_dir = (kind == 8u) ? spherical_to_cartesian(1.0, x.z, x.w) : (u.yzw / max(length(u.yzw), 1.0e-12));
		bool exit_body_hit = false;
		if (bodies_traced && (kind != 8u || x.y > 0.0)) {
			vec4 exit_limb;
			exit_body_hit = intersect_bodies_geom(prev_cart, sky_dir, 1.0e30, ext_body_geom, exit_limb, sky_dir);
			if (exit_limb.a < 0.9999) {
				accum += throughput * rvec3(exit_limb.rgb);
				throughput *= real_t(exit_limb.a);
			}
			if (exit_body_hit) {
				ext_pending_body = true;
				ext_body_throughput = throughput;
				status |= 16u;
			}
		}
		if (!exit_body_hit) {
			out_need_sky = true;
			out_sky_dir = sky_dir;
			out_sky_throughput = throughput;
			if (kind == 8u && x.y < 0.0) {
				out_sky_post_mode = 1u;
			}
			if (kind == 7u) {
				out_sky_post_mode = 2u;
				out_sky_scale = float(x.x);
				redshift = x.x;
			}
			status |= 2u;
		}
	}

	if (ext_pending_body) {
		out_need_body = true;
		out_body_geom = ext_body_geom;
		out_body_throughput = ext_body_throughput;
	}

	accum_out = accum;
	status_out = status;
	iters_out = iters;
	redshift_out = redshift;
}

#else

void warp_shape_ds(vec2 rs, out vec2 f, out vec2 df) {
	vec2 sigma = ds_max(ds_from_u64(pc.warp_wall_sharpness), vec2(1e-3, 0.0));
	vec2 radius = ds_max(ds_from_u64(pc.warp_bubble_radius), vec2(1e-3, 0.0));
	vec2 tp = ds_tanh(ds_mul(sigma, ds_add(rs, radius)));
	vec2 tm = ds_tanh(ds_mul(sigma, ds_sub(rs, radius)));
	vec2 tr = ds_tanh(ds_mul(sigma, radius));
	vec2 two_tr = ds_mul(DS_TWO, tr);
	f = ds_div(ds_sub(tp, tm), two_tr);
	df = ds_div(ds_mul(sigma, ds_sub(ds_sub(DS_ONE, ds_mul(tp, tp)), ds_sub(DS_ONE, ds_mul(tm, tm)))), two_tr);
}

vec2 flrw_hubble_ds(vec2 a) {
	uint eff_m = effective_metric_type();
	if (eff_m == 11u || eff_m == 12u) {
		uint n = min(pc.cosmology.table_size, 192u);
		if (n < 2u) return ds_from_f(max(pc.cosmology.hubble0, 1.0e-6));
		vec2 log_min = ds_from_f(pc.cosmology.table_log_a_min);
		vec2 span = ds_max(ds_sub(ds_from_f(pc.cosmology.table_log_a_max), log_min), vec2(1.0e-9, 0.0));
		vec2 norm_a = ds_clamp(ds_div(ds_sub(ds_log(ds_max(a, vec2(1.0e-6, 0.0))), log_min), span), DS_ZERO, DS_ONE);
		vec2 x = ds_mul(norm_a, ds_from_f(float(n - 1u)));
		uint i0 = min(uint(max(x.x, 0.0)), n - 2u);
		vec2 f = ds_sub(x, ds_from_f(float(i0)));
		vec2 log_e = ds_mix(ds_from_f(pc.cosmology.log_hubble[i0]), ds_from_f(pc.cosmology.log_hubble[i0 + 1u]), f);
		return ds_mul(ds_from_f(pc.cosmology.hubble0), ds_exp(log_e));
	}
	vec2 h0 = ds_max(ds_sqrt(ds_div(ds_max(ds_from_u64(pc.cosmological_lambda), DS_ZERO), vec2(2.1, 0.0))), vec2(1e-3, 0.0));
	vec2 inv_a = ds_div(DS_ONE, ds_max(a, vec2(1e-6, 0.0)));
	vec2 inv_a3 = ds_mul(inv_a, ds_mul(inv_a, inv_a));
	return ds_mul(h0, ds_sqrt(ds_add(ds_mul(vec2(9.0e-5, 0.0), ds_mul(inv_a3, inv_a)), ds_add(ds_mul(vec2(0.3, 0.0), inv_a3), vec2(0.7, 0.0)))));
}

ds_vec4 warp_acceleration_ds(ds_vec3 x, ds_vec4 u) {
	vec2 rs = ds_max(dsv3_len(x), vec2(1e-9, 0.0));
	vec2 f, df;
	warp_shape_ds(rs, f, df);
	vec2 wv = ds_from_u64(pc.warp_velocity);
	vec2 s = ds_mul(wv, f);
	ds_vec3 grad = dsv3_scale(x, ds_div(ds_mul(wv, df), rs));
	vec2 ut = u.x;
	ds_vec3 us = dsv3(u.y, u.z, u.w);
	vec2 ug = dsv3_dot(us, grad);
	vec2 term_common = ds_sub(ds_mul(s, ds_mul(ut, ut)), ds_mul(ut, us.x));
	vec2 a_t = ds_mul(ug, ds_sub(ds_mul(DS_TWO, ds_mul(s, ut)), us.x));
	vec2 a_x = ds_sub(ds_neg(ds_mul(ug, ut)), ds_mul(grad.x, term_common));
	vec2 a_y = ds_neg(ds_mul(grad.y, term_common));
	vec2 a_z = ds_neg(ds_mul(grad.z, term_common));
	return dsv4(ds_add(a_t, ds_mul(s, a_x)), ds_sub(ds_mul(s, a_t), ds_mul(ds_sub(DS_ONE, ds_mul(s, s)), a_x)), ds_neg(a_y), ds_neg(a_z));
}

ds_vec4 wormhole_acceleration_ds(ds_vec4 x, ds_vec4 u) {
	vec2 b0 = ds_max(ds_from_u64(pc.wormhole_throat), vec2(1e-3, 0.0));
	vec2 l = x.y;
	vec2 r2 = ds_add(ds_mul(l, l), ds_mul(b0, b0));
	vec2 r = ds_sqrt(r2);
	vec2 tidal = ds_from_u64(pc.wormhole_tidal_potential);
	vec2 dphi = ds_div(ds_mul(tidal, l), ds_mul(r2, r));
	vec2 e2 = ds_exp(ds_div(ds_mul(vec2(-2.0, 0.0), tidal), r));
	vec2 sin_t, cos_t;
	ds_sincos(x.z, sin_t, cos_t);
	vec2 safe_sin = (abs(sin_t.x) > 1e-9) ? sin_t : vec2(sin_t.x >= 0.0 ? 1e-9 : -1e-9, 0.0);
	vec2 g = ds_div(l, r2);
	vec2 sin2_t = ds_mul(sin_t, sin_t);
	return dsv4(
		ds_mul(vec2(-2.0, 0.0), ds_mul(dphi, ds_mul(u.x, u.y))),
		ds_add(ds_neg(ds_mul(ds_mul(dphi, e2), ds_mul(u.x, u.x))), ds_add(ds_mul(l, ds_mul(u.z, u.z)), ds_mul(ds_mul(l, sin2_t), ds_mul(u.w, u.w)))),
		ds_add(ds_mul(vec2(-2.0, 0.0), ds_mul(g, ds_mul(u.y, u.z))), ds_mul(ds_mul(sin_t, cos_t), ds_mul(u.w, u.w))),
		ds_sub(ds_mul(vec2(-2.0, 0.0), ds_mul(g, ds_mul(u.y, u.w))), ds_mul(ds_mul(DS_TWO, ds_div(cos_t, safe_sin)), ds_mul(u.z, u.w)))
	);
}

void ext_derivative_ds(uint kind, ds_vec4 x, ds_vec4 u, out ds_vec4 dx, out ds_vec4 du) {
	if (kind == 7u) {
		vec2 a = ds_max(x.x, vec2(1e-6, 0.0));
		vec2 h = flrw_hubble_ds(a);
		ds_vec3 us = dsv3(u.y, u.z, u.w);
		vec2 speed_sq = dsv3_len2(us);
		dx = dsv4(ds_mul(a, ds_mul(h, u.x)), u.y, u.z, u.w);
		ds_vec3 dus = dsv3_scale(us, ds_mul(vec2(-2.0, 0.0), ds_mul(h, u.x)));
		du = dsv4(ds_neg(ds_mul(ds_mul(a, a), ds_mul(h, speed_sq))), dus.x, dus.y, dus.z);
	} else if (kind == 8u) {
		dx = u;
		du = wormhole_acceleration_ds(x, u);
	} else {
		dx = u;
		du = warp_acceleration_ds(dsv3(x.y, x.z, x.w), u);
	}
}

void ext_rk4_ds(uint kind, inout ds_vec4 x, inout ds_vec4 u, vec2 dt) {
	vec2 hdt = ds_mul(DS_HALF, dt);
	ds_vec4 k1x, k1u, k2x, k2u, k3x, k3u, k4x, k4u;
	ext_derivative_ds(kind, x, u, k1x, k1u);
	ext_derivative_ds(kind, dsv4_add(x, dsv4_scale(k1x, hdt)), dsv4_add(u, dsv4_scale(k1u, hdt)), k2x, k2u);
	ext_derivative_ds(kind, dsv4_add(x, dsv4_scale(k2x, hdt)), dsv4_add(u, dsv4_scale(k2u, hdt)), k3x, k3u);
	ext_derivative_ds(kind, dsv4_add(x, dsv4_scale(k3x, dt)), dsv4_add(u, dsv4_scale(k3u, dt)), k4x, k4u);
	vec2 sixth = ds_div(dt, vec2(6.0, 0.0));
	x = dsv4_add(x, dsv4_scale(dsv4_add(dsv4_add(k1x, k4x), dsv4_scale(dsv4_add(k2x, k3x), DS_TWO)), sixth));
	u = dsv4_add(u, dsv4_scale(dsv4_add(dsv4_add(k1u, k4u), dsv4_scale(dsv4_add(k2u, k3u), DS_TWO)), sixth));
}

ds_vec3 ext_cartesian_ds(uint kind, ds_vec4 x, vec2 b0) {
	if (kind == 8u) {
		return spherical_to_cartesian_ds(ds_sqrt(ds_add(ds_mul(x.y, x.y), ds_mul(b0, b0))), x.z, x.w);
	}
	return dsv3(x.y, x.z, x.w);
}

void trace_extended_metric_ds(
	ds_vec3 ray_dir, out vec3 accum_out, out uint status_out, out uint iters_out, out float redshift_out,
	out bool out_need_body, out BodyHitGeom out_body_geom, out float out_body_throughput,
	out bool out_need_sky, out ds_vec3 out_sky_dir, out float out_sky_throughput,
	out uint out_sky_post_mode, out float out_sky_scale
) {
	out_need_body = false;
	out_body_throughput = 0.0;
	out_need_sky = false;
	out_sky_dir = ray_dir;
	out_sky_throughput = 0.0;
	out_sky_post_mode = 0u;
	out_sky_scale = 1.0;
	uint eff_m = effective_metric_type();
	uint kind = (eff_m == 11u || eff_m == 12u) ? 7u : eff_m;
	vec2 obs_r = ds_max(ds_from_u64(pc.observer_position_xy.zw), vec2(1e-6, 0.0));
	vec2 obs_th = ds_clamp(ds_from_u64(pc.observer_position_zw.xy), vec2(0.001, 0.0), ds_sub(DS_PI, vec2(0.001, 0.0)));
	vec2 obs_ph = ds_from_u64(pc.observer_position_zw.zw);
	ds_vec3 obs_cart = spherical_to_cartesian_ds(obs_r, obs_th, obs_ph);
	vec2 sin_to, cos_to, sin_po, cos_po;
	ds_sincos(obs_th, sin_to, cos_to);
	ds_sincos(obs_ph, sin_po, cos_po);
	ds_vec3 er = dsv3(ds_mul(sin_to, cos_po), ds_mul(sin_to, sin_po), cos_to);
	ds_vec3 eth = dsv3(ds_mul(cos_to, cos_po), ds_mul(cos_to, sin_po), ds_neg(sin_to));
	ds_vec3 eph = dsv3(ds_neg(sin_po), cos_po, DS_ZERO);
	vec2 b0 = ds_max(ds_from_u64(pc.wormhole_throat), vec2(1e-3, 0.0));

	ds_vec4 x = dsv4(DS_ZERO, obs_cart.x, obs_cart.y, obs_cart.z);
	ds_vec4 u = dsv4(vec2(-1.0, 0.0), ray_dir.x, ray_dir.y, ray_dir.z);
	if (kind == 8u) {
		vec2 r_areal = ds_max(obs_r, ds_mul(b0, vec2(1.0001, 0.0)));
		vec2 l0 = ds_sqrt(ds_max(ds_sub(ds_mul(r_areal, r_areal), ds_mul(b0, b0)), DS_ZERO));
		x = dsv4(DS_ZERO, l0, obs_th, obs_ph);
		u = dsv4(
			ds_neg(ds_exp(ds_div(ds_from_u64(pc.wormhole_tidal_potential), r_areal))),
			dsv3_dot(ray_dir, er),
			ds_div(dsv3_dot(ray_dir, eth), r_areal),
			ds_div(dsv3_dot(ray_dir, eph), ds_mul(r_areal, sin_to))
		);
	} else if (kind == 9u) {
		vec2 wf, wdf;
		warp_shape_ds(dsv3_len(obs_cart), wf, wdf);
		u = dsv4(vec2(-1.0, 0.0), ds_sub(ray_dir.x, ds_mul(ds_from_u64(pc.warp_velocity), wf)), ray_dir.y, ray_dir.z);
	} else {
		x = dsv4(DS_ONE, obs_cart.x, obs_cart.y, obs_cart.z);
	}

	vec3 accum = vec3(0.0);
	float throughput = 1.0, redshift = 1.0;
	uint status = 0u, iters = 0u;
	bool exited = false;
	bool bodies_traced = ((pc.render_flags & (1u << 12)) != 0u) && pc.body_count > 0u;
	bool dm_active = pc.dark_matter.halo_count > 0u && pc.dark_matter.flags != 0u && kind != 8u;
	vec2 escape_ds = ds_max(ds_from_u64(pc.escape_radius), DS_ONE);
	vec2 warp_r_ds = ds_max(ds_from_u64(pc.warp_bubble_radius), vec2(1.0e-3, 0.0));
	vec2 warp_s_ds = ds_max(ds_from_u64(pc.warp_wall_sharpness), vec2(1.0e-3, 0.0));
	vec2 far_sc_ds = ds_from_u64(pc.far_field_step_scale);
	vec2 step_f_ds = ds_from_u64(pc.step_size_factor);
	vec2 min_st_ds = ds_from_u64(pc.min_step_size);
	vec2 max_st_ds = ds_from_u64(pc.max_step_size);
	vec2 pole_sc_ds = ds_from_u64(pc.pole_guard_precision_scale);
	ds_vec3 prev_cart = ext_cartesian_ds(kind, x, b0);
	bool prev_valid = (kind != 8u) || (x.y.x > 0.0);

	for (uint step = 0u; step < pc.max_integration_steps && throughput > 0.01; ++step) {
		iters = step + 1u;
		vec2 rad_xyz_ds = dsv3_len(dsv3(x.y, x.z, x.w));
		if (kind == 8u && ds_ge(ds_abs(x.y), escape_ds)) { exited = true; break; }
		if (kind == 9u && ds_ge(rad_xyz_ds, escape_ds)) { exited = true; break; }
		if (kind == 7u) {
			if (ds_lt(x.x, vec2(1.0e-3, 0.0))) { status = 1u; throughput = 0.0; break; }
			if (ds_ge(rad_xyz_ds, escape_ds)) { exited = true; break; }
		}

		vec2 dt;
		if (kind == 8u) {
			vec2 r_ar = ds_sqrt(ds_add(ds_mul(x.y, x.y), ds_mul(b0, b0)));
			vec2 pg = ds_clamp(ds_mul(ds_mul(ds_abs(ds_sin(x.z)), vec2(12.0, 0.0)), pole_sc_ds), vec2(0.02, 0.0), DS_ONE);
			vec2 far_denom = ds_max(ds_mul(vec2(80.0, 0.0), b0), vec2(1.0e-9, 0.0));
			vec2 far_blend = ds_clamp(ds_div(ds_sub(r_ar, ds_mul(vec2(20.0, 0.0), b0)), far_denom), DS_ZERO, DS_ONE);
			vec2 ff = ds_add(DS_ONE, ds_mul(ds_sub(far_sc_ds, DS_ONE), far_blend));
			dt = ds_mul(ds_clamp(ds_mul(ds_mul(step_f_ds, ds_sqrt(ds_mul(r_ar, b0))), ff), min_st_ds, ds_mul(max_st_ds, far_sc_ds)), pg);
		} else if (kind == 9u) {
			vec2 ws = ds_add(ds_abs(ds_sub(rad_xyz_ds, warp_r_ds)), ds_div(DS_ONE, warp_s_ds));
			vec2 far_denom = ds_max(ds_mul(vec2(10.0, 0.0), warp_r_ds), vec2(1.0e-9, 0.0));
			vec2 far_blend = ds_clamp(ds_div(ds_sub(rad_xyz_ds, ds_mul(vec2(3.0, 0.0), warp_r_ds)), far_denom), DS_ZERO, DS_ONE);
			vec2 ff = ds_add(DS_ONE, ds_mul(ds_sub(far_sc_ds, DS_ONE), far_blend));
			dt = ds_clamp(ds_mul(ds_mul(step_f_ds, ws), ff), min_st_ds, ds_mul(max_st_ds, far_sc_ds));
		} else {
			vec2 h = flrw_hubble_ds(x.x);
			vec2 spd = ds_max(dsv3_len(dsv3(u.y, u.z, u.w)), vec2(1.0e-9, 0.0));
			vec2 spatial_step = ds_div(ds_mul(step_f_ds, vec2(30.0, 0.0)), spd);
			vec2 time_step = ds_div(vec2(0.03, 0.0), ds_max(ds_mul(h, ds_abs(u.x)), vec2(1.0e-12, 0.0)));
			dt = ds_clamp(ds_min(spatial_step, time_step), vec2(1.0e-9, 0.0), ds_mul(max_st_ds, far_sc_ds));
		}
		if (dm_active) {
			vec2 dm_limit = ds_div(ds_from_f(dark_matter_step_limit(dsv3_to_vec3(prev_cart))), ds_max(dsv3_len(dsv3(u.y, u.z, u.w)), DS_ONE));
			dt = ds_min(dt, dm_limit);
		}

		ext_rk4_ds(kind, x, u, dt);
		if (dsv4_bad(x) || dsv4_bad(u)) { status = 1u; throughput = 0.0; break; }

		if (kind == 8u) {
			if (x.z.x < 0.0) { x.z = ds_neg(x.z); x.w = ds_add(x.w, DS_PI); u.z = ds_neg(u.z); }
			else if (ds_gt(x.z, DS_PI)) { x.z = ds_sub(DS_TWO_PI, x.z); x.w = ds_add(x.w, DS_PI); u.z = ds_neg(u.z); }
		}

		ds_vec3 cart = ext_cartesian_ds(kind, x, b0);
		if (dm_active) {
			ds_vec3 mid = dsv3_scale(dsv3_add(prev_cart, cart), DS_HALF);
			ds_vec3 us = dsv3(u.y, u.z, u.w);
			if (kind == 9u) {
				vec2 wf, wdf;
				warp_shape_ds(dsv3_len(dsv3(x.y, x.z, x.w)), wf, wdf);
				ds_vec3 shift = dsv3(ds_mul(ds_from_u64(pc.warp_velocity), wf), DS_ZERO, DS_ZERO);
				ds_vec3 kicked = dsv3_sub(dark_matter_kick_ds(mid, dsv3_add(us, shift), dt), shift);
				u = dsv4(u.x, kicked.x, kicked.y, kicked.z);
			} else {
				ds_vec3 kicked = dark_matter_kick_ds(mid, us, dt);
				u = dsv4(u.x, kicked.x, kicked.y, kicked.z);
			}
			accum += throughput * dark_matter_emission(dsv3_to_vec3(mid), dsv3_len(dsv3_sub(cart, prev_cart)).x);
		}

		bool cart_valid = (kind != 8u) || (x.y.x > 0.0);
		if (bodies_traced && prev_valid && cart_valid) {
			ds_vec3 seg = dsv3_sub(cart, prev_cart);
			float seg_len = dsv3_len(seg).x;
			if (seg_len > 1e-12) {
				BodyHitGeom ext_geom; vec4 seg_limb;
				ds_vec3 seg_dir = dsv3_scale(seg, ds_div(DS_ONE, dsv3_len(seg)));
				ds_vec3 bent_dir = seg_dir;
				bool seg_hit = intersect_bodies_geom(prev_cart, seg_dir, seg_len, ext_geom, seg_limb, bent_dir);
				if (seg_limb.a < 0.9999) { accum += throughput * seg_limb.rgb; throughput *= seg_limb.a; }
				if (seg_hit) { out_need_body = true; out_body_geom = ext_geom; out_body_throughput = throughput; status |= 16u; throughput = 0.0; break; }
				if (dsv3_len2(dsv3_sub(bent_dir, seg_dir)).x > float(R_DIR_BENT_EPS)) {
					if (kind == 8u) {
						vec2 r_ar = ds_sqrt(ds_add(ds_mul(x.y, x.y), ds_mul(b0, b0)));
						vec2 st_w, ct_w, sp_w, cp_w;
						ds_sincos(x.z, st_w, ct_w);
						ds_sincos(x.w, sp_w, cp_w);
						ds_vec3 er_w = dsv3(ds_mul(st_w, cp_w), ds_mul(st_w, sp_w), ct_w);
						ds_vec3 eth_w = dsv3(ds_mul(ct_w, cp_w), ds_mul(ct_w, sp_w), ds_neg(st_w));
						ds_vec3 eph_w = dsv3(ds_neg(sp_w), cp_w, DS_ZERO);
						ds_vec3 vw = dsv3_add(dsv3_scale(er_w, ds_mul(ds_div(x.y, r_ar), u.y)), dsv3_add(dsv3_scale(eth_w, ds_mul(r_ar, u.z)), dsv3_scale(eph_w, ds_mul(ds_mul(r_ar, st_w), u.w))));
						ds_vec3 vn = rotate_between_unit_dirs_ds(vw, seg_dir, bent_dir);
						vec2 safe_st = (abs(st_w.x) > 1e-9) ? st_w : vec2(st_w.x >= 0.0 ? 1e-9 : -1e-9, 0.0);
						u.y = ds_mul(dsv3_dot(vn, er_w), ds_div(r_ar, ds_max(x.y, vec2(1e-9, 0.0))));
						u.z = ds_div(dsv3_dot(vn, eth_w), r_ar);
						u.w = ds_div(dsv3_dot(vn, eph_w), ds_mul(r_ar, safe_st));
					} else {
						ds_vec3 un = rotate_between_unit_dirs_ds(dsv3(u.y, u.z, u.w), seg_dir, bent_dir);
						u = dsv4(u.x, un.x, un.y, un.z);
					}
				}
			}
		}
		prev_cart = cart;
		prev_valid = cart_valid;
	}

	if (exited) {
		ds_vec3 sky_dir = (kind == 8u) ? spherical_to_cartesian_ds(DS_ONE, x.z, x.w) : dsv3_norm(dsv3(u.y, u.z, u.w));
		bool exit_hit = false;
		if (bodies_traced && (kind != 8u || x.y.x > 0.0)) {
			BodyHitGeom exit_geom; vec4 exit_limb;
			exit_hit = intersect_bodies_geom(prev_cart, sky_dir, 1.0e30, exit_geom, exit_limb, sky_dir);
			if (exit_limb.a < 0.9999) { accum += throughput * exit_limb.rgb; throughput *= exit_limb.a; }
			if (exit_hit) { out_need_body = true; out_body_geom = exit_geom; out_body_throughput = throughput; status |= 16u; }
		}
		if (!exit_hit) {
			out_need_sky = true;
			out_sky_dir = sky_dir;
			out_sky_throughput = throughput;
			if (kind == 8u && x.y.x < 0.0) out_sky_post_mode = 1u;
			if (kind == 7u) {
				out_sky_post_mode = 2u;
				out_sky_scale = x.x.x;
				redshift = x.x.x;
			}
			status |= 2u;
		}
	}
	accum_out = accum; status_out = status; iters_out = iters; redshift_out = redshift;
}

#endif
