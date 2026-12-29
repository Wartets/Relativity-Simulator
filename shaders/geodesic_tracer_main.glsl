#ifndef ENABLE_EXTENDED_METRICS
#define ENABLE_EXTENDED_METRICS 1
#endif
#ifndef ENABLE_COMPLEX_GEOMETRY
#define ENABLE_COMPLEX_GEOMETRY 1
#endif

#include "common_bindings.glsl"
layout(constant_id = 0) const uint SPEC_SPECIALIZED = 0u;
layout(constant_id = 1) const uint SPEC_METRIC_TYPE = 1u;
layout(constant_id = 2) const uint SPEC_HAS_DARK_MATTER = 1u;
layout(constant_id = 3) const uint SPEC_HAS_JET = 1u;
layout(constant_id = 4) const uint SPEC_HYDRO_DISK_MODEL = 0u;
layout(constant_id = 5) const uint SPEC_HAS_PRIMARY_DISK = 1u;
layout(constant_id = 6) const uint SPEC_HAS_BODIES = 1u;
layout(constant_id = 7) const uint SPEC_HAS_COMPLEX_BODIES = 1u;

uint effective_metric_type() {
	return (SPEC_SPECIALIZED != 0u) ? SPEC_METRIC_TYPE : pc.metric_type;
}
#ifdef RELATIVISTIC_DOUBLE_SINGLE
#include "double_single_math.glsl"
#endif
#include "procedural_noise.glsl"
#include "color_spectral.glsl"
#include "skybox_procedural.glsl"
#include "body_shading_common.glsl"
#include "camera_projection.glsl"
#include "accretion_jet_radiative.glsl"
#include "dark_matter_lensing.glsl"
#if ENABLE_COMPLEX_GEOMETRY
#include "body_complex_geometry.glsl"
#endif
#include "body_intersection_pipeline.glsl"
#include "multi_source_tracer.glsl"
#if ENABLE_EXTENDED_METRICS
#include "spacetime_extended_tracer.glsl"
#include "spacetime_teves_metric.glsl"
#include "spacetime_spherical_tracer.glsl"
#include "spacetime_quantum_tracer.glsl"
#endif

#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)

#ifdef RELATIVISTIC_NATIVE_FP64
#define RT_ACCUM dvec3
#define RT_DIST double
#define RT_HI(x) (x)
#define RT_TO_F(x) float(x)
#define RT_FROM_F(x) double(x)
#define RT_FROM_C(x) double(x)
#define RT_FROM_DIST(x) (x)
#define RT_AS_DIST(x) (x)
#define RT_DIST_FROM_U64(f) pc.f
#define RT_V3_FROM_ACC(v) dvec3(v)
#define RT_SPIN_EPS double(1e-12)
#define RT_KN_EPS double(1e-9)
#define RT_CHARGE_EPS double(1e-18)
#define RT_DIR_EPS double(1e-18)
#define RT_SEG_EPS double(1e-12)
#define RT_POLE_SAFE_EPS double(1e-9)
#define RT_VEL_EPS double(1e-12)
#else
#define RT_ACCUM vec3
#define RT_DIST float
#define RT_HI(x) (x)
#define RT_TO_F(x) (x)
#define RT_FROM_F(x) (x)
#define RT_FROM_C(x) float(x)
#define RT_FROM_DIST(x) (x)
#define RT_AS_DIST(x) (x)
#define RT_DIST_FROM_U64(f) f64(pc.f)
#define RT_V3_FROM_ACC(v) (v)
#define RT_SPIN_EPS 1e-6
#define RT_KN_EPS 1e-6
#define RT_CHARGE_EPS 1e-12
#define RT_DIR_EPS 1e-12
#define RT_SEG_EPS 1e-6
#define RT_POLE_SAFE_EPS 1e-6
#define RT_VEL_EPS 1e-9
#endif

#define RT_SCALAR real_t
#define RT_VEC3 rvec3
#define RT_VEC4 rvec4
#define RT_ZERO real_t(0.0)
#define RT_ONE real_t(1.0)
#define RT_TWO real_t(2.0)
#define RT_HALF real_t(0.5)
#define RT_PI R_PI
#define RT_HALF_PI R_HALF_PI
#define RT_TWO_PI R_TWO_PI
#define RT_V3_ZERO rvec3(0.0)
#define RT_V3(x, y, z) rvec3(x, y, z)
#define RT_V4(x, y, z, w) rvec4(x, y, z, w)
#define RT_ADD(a, b) ((a) + (b))
#define RT_SUB(a, b) ((a) - (b))
#define RT_MUL(a, b) ((a) * (b))
#define RT_DIV(a, b) ((a) / (b))
#define RT_NEG(a) (-(a))
#define RT_ABS(a) abs(a)
#define RT_SQRT(a) sqrt(a)
#define RT_MAX(a, b) max(a, b)
#define RT_MIN(a, b) min(a, b)
#define RT_CLAMP(v, lo, hi) clamp(v, lo, hi)
#define RT_GE(a, b) ((a) >= (b))
#define RT_GT(a, b) ((a) > (b))
#define RT_V3_ADD(a, b) ((a) + (b))
#define RT_V3_SUB(a, b) ((a) - (b))
#define RT_V3_NEG(a) (-(a))
#define RT_V3_SCALE(a, s) ((a) * (s))
#define RT_V3_DOT(a, b) dot(a, b)
#define RT_V3_LEN(a) length(a)
#define RT_V3_LEN2(a) dot(a, a)
#define RT_V3_NORM(a) normalize(a)
#define RT_V3_X(v) ((v).x)
#define RT_V3_Y(v) ((v).y)
#define RT_V3_Z(v) ((v).z)
#define RT_DM_POS(v) (v)
#define RT_FROM_U64(f) PC_REAL(f)
#define RT_OBS_R() PC_OBS_POS().y
#define RT_OBS_TH() PC_OBS_POS().z
#define RT_OBS_PH() PC_OBS_POS().w
#define RT_TETRAD_E1() PC_TETRAD_E1().yzw
#define RT_TETRAD_E2() PC_TETRAD_E2().yzw
#define RT_TETRAD_E3() PC_TETRAD_E3().yzw
#define RT_RAY_DIR(m, u, v, f) compute_ray_direction(m, u, v, f)
#define RT_APPLY_BOOST(n) apply_observer_boost(n, PC_OBS_BOOST())
#define RT_SPH_TO_CART(r, th, ph) spherical_to_cartesian(r, th, ph)
#define RT_TRACE_MS(d, a, s, i, z) trace_multi_source(d, a, s, i, z)
#define RT_TRACE_SPH(d, a, s, i, z) trace_spherical_spacetime(d, a, s, i, z)
#define RT_TRACE_EXT(d, a, s, i, z) trace_extended_metric(d, a, s, i, z)
#define RT_TRACE_QM(d, a, s, i, z) trace_null_cone_quantum_black_hole(d, a, s, i, z)
#define RT_KERR_ISCO(m, a) kerr_isco_radius_prograde_retrograde(m, a)
#define RT_KN_DELTA(r, m, a, q2) kerr_newman_delta(r, m, a, q2)
#define RT_KN_ZAMO(r, th, m, a, q2, g00, g03, g11, g22, g33, e0t, e0p, e1r, e2t, e3p) kerr_newman_zamo_frame(r, th, m, a, q2, g00, g03, g11, g22, g33, e0t, e0p, e1r, e2t, e3p)
#define RT_KS_INIT_MOM(x, m, a, d) ks_initial_momentum(x, m, a, d)
#define RT_KS_RK4(x, p, dt, m, a) ks_rk4_step(x, p, dt, m, a)
#define RT_KS_RHS(x, p, m, a, v, dp) ks_rhs(x, p, m, a, v, dp)
#define RT_KN_RK4(r, th, ph, u, dt, m, a, q2) kerr_newman_rk4_step(r, th, ph, u, dt, m, a, q2)
#define RT_SCHW_STEP(r, th, ph, pr, pth, pph, dt, rs) schwarzschild_null_step(r, th, ph, pr, pth, pph, dt, rs)
#define RT_SPACE_SKIP(r, th, ph, pr, pth, pph, sr, er, m) attempt_analytic_space_skip(r, th, ph, pr, pth, pph, sr, er, m)
#define RT_SUB_DEFLECT(r, th, ph, pr, pth, pph, dt) apply_subsidiary_deflection(r, th, ph, pr, pth, pph, dt)
#define RT_DM_KICK(pos, vel, dt) dark_matter_kick(pos, vel, dt)
#define RT_DM_APPLY_SPH(prev, r, th, ph, pr, pth, pph, dt) dark_matter_apply_spherical(prev, r, th, ph, pr, pth, pph, dt)
#define RT_SUB_INTERSECT(s, e, c, op, absb) intersect_subsidiary_sources(s, e, c, op, absb)
#define RT_DISK_REDSHIFT(m, a, r, l) disk_redshift(m, a, r, l)

#else

#define RT_SCALAR vec2
#define RT_VEC3 ds_vec3
#define RT_VEC4 ds_vec4
#define RT_ACCUM vec3
#define RT_DIST float
#define RT_HI(x) ds_to_f(x)
#define RT_TO_F(x) ds_to_f(x)
#define RT_FROM_F(x) ds_from_f(x)
#define RT_FROM_C(x) vec2(float(x), 0.0)
#define RT_FROM_DIST(x) ds_from_f(x)
#define RT_AS_DIST(x) ds_to_f(x)
#define RT_DIST_FROM_U64(f) f64(pc.f)
#define RT_V3_FROM_ACC(v) (v)
#define RT_SPIN_EPS 1e-12
#define RT_KN_EPS 1e-9
#define RT_CHARGE_EPS 1e-18
#define RT_DIR_EPS 1e-18
#define RT_SEG_EPS 1e-12
#define RT_POLE_SAFE_EPS 1e-9
#define RT_VEL_EPS 1e-12
#define RT_ZERO DS_ZERO
#define RT_ONE DS_ONE
#define RT_TWO DS_TWO
#define RT_HALF DS_HALF
#define RT_PI DS_PI
#define RT_HALF_PI DS_HALF_PI
#define RT_TWO_PI DS_TWO_PI
#define RT_V3_ZERO dsv3_zero()
#define RT_V3(x, y, z) dsv3(x, y, z)
#define RT_V4(x, y, z, w) dsv4(x, y, z, w)
#define RT_ADD(a, b) ds_add(a, b)
#define RT_SUB(a, b) ds_sub(a, b)
#define RT_MUL(a, b) ds_mul(a, b)
#define RT_DIV(a, b) ds_div(a, b)
#define RT_NEG(a) ds_neg(a)
#define RT_ABS(a) ds_abs(a)
#define RT_SQRT(a) ds_sqrt(a)
#define RT_MAX(a, b) ds_max(a, b)
#define RT_MIN(a, b) ds_min(a, b)
#define RT_CLAMP(v, lo, hi) ds_clamp(v, lo, hi)
#define RT_GE(a, b) ds_ge(a, b)
#define RT_GT(a, b) ds_gt(a, b)
#define RT_V3_ADD(a, b) dsv3_add(a, b)
#define RT_V3_SUB(a, b) dsv3_sub(a, b)
#define RT_V3_NEG(a) dsv3_neg(a)
#define RT_V3_SCALE(a, s) dsv3_scale(a, s)
#define RT_V3_DOT(a, b) dsv3_dot(a, b)
#define RT_V3_LEN(a) dsv3_len(a)
#define RT_V3_LEN2(a) dsv3_len2(a)
#define RT_V3_NORM(a) dsv3_norm(a)
#define RT_V3_X(v) ((v).x)
#define RT_V3_Y(v) ((v).y)
#define RT_V3_Z(v) ((v).z)
#define RT_DM_POS(v) dsv3_to_vec3(v)
#define RT_FROM_U64(f) ds_from_u64(pc.f)
#define RT_OBS_R() ds_from_u64(pc.observer_position_xy.zw)
#define RT_OBS_TH() ds_from_u64(pc.observer_position_zw.xy)
#define RT_OBS_PH() ds_from_u64(pc.observer_position_zw.zw)
#define RT_TETRAD_E1() dsv3(ds_from_u64(pc.tetrad_e1_xy.zw), ds_from_u64(pc.tetrad_e1_zw.xy), ds_from_u64(pc.tetrad_e1_zw.zw))
#define RT_TETRAD_E2() dsv3(ds_from_u64(pc.tetrad_e2_xy.zw), ds_from_u64(pc.tetrad_e2_zw.xy), ds_from_u64(pc.tetrad_e2_zw.zw))
#define RT_TETRAD_E3() dsv3(ds_from_u64(pc.tetrad_e3_xy.zw), ds_from_u64(pc.tetrad_e3_zw.xy), ds_from_u64(pc.tetrad_e3_zw.zw))
#define RT_RAY_DIR(m, u, v, f) compute_ray_direction_ds(m, u, v, f)
#define RT_APPLY_BOOST(n) apply_observer_boost_ds(n, dsv3(ds_from_u64(pc.observer_boost_xy.xy), ds_from_u64(pc.observer_boost_xy.zw), ds_from_u64(pc.observer_boost_zw.xy)))
#define RT_SPH_TO_CART(r, th, ph) spherical_to_cartesian_ds(r, th, ph)
#define RT_TRACE_MS(d, a, s, i, z) trace_multi_source_ds(d, a, s, i, z)
#define RT_TRACE_SPH(d, a, s, i, z) trace_spherical_spacetime_ds(d, a, s, i, z)
#define RT_TRACE_EXT(d, a, s, i, z) trace_extended_metric_ds(d, a, s, i, z)
#define RT_TRACE_QM(d, a, s, i, z) trace_null_cone_quantum_black_hole_ds(d, a, s, i, z)
#define RT_KERR_ISCO(m, a) kerr_isco_ds(m, a)
#define RT_KN_DELTA(r, m, a, q2) kerr_newman_delta_ds(r, m, a, q2)
#define RT_KN_ZAMO(r, th, m, a, q2, g00, g03, g11, g22, g33, e0t, e0p, e1r, e2t, e3p) kerr_newman_zamo_frame_ds(r, th, m, a, q2, g00, g03, g11, g22, g33, e0t, e0p, e1r, e2t, e3p)
#define RT_KS_INIT_MOM(x, m, a, d) ks_initial_momentum_ds(x, m, a, d)
#define RT_KS_RK4(x, p, dt, m, a) ks_rk4_step_ds(x, p, dt, m, a)
#define RT_KS_RHS(x, p, m, a, v, dp) ks_rhs_ds(x, p, m, a, v, dp)
#define RT_KN_RK4(r, th, ph, u, dt, m, a, q2) kerr_newman_rk4_step_ds(r, th, ph, u, dt, m, a, q2)
#define RT_SCHW_STEP(r, th, ph, pr, pth, pph, dt, rs) schwarzschild_null_step_ds(r, th, ph, pr, pth, pph, dt, rs)
#define RT_SPACE_SKIP(r, th, ph, pr, pth, pph, sr, er, m) attempt_analytic_space_skip_ds(r, th, ph, pr, pth, pph, sr, er, m)
#define RT_SUB_DEFLECT(r, th, ph, pr, pth, pph, dt) apply_subsidiary_deflection_ds(r, th, ph, pr, pth, pph, dt)
#define RT_DM_KICK(pos, vel, dt) dark_matter_kick_ds(pos, vel, dt)
#define RT_DM_APPLY_SPH(prev, r, th, ph, pr, pth, pph, dt) dark_matter_apply_spherical_ds(prev, r, th, ph, pr, pth, pph, dt)
#define RT_SUB_INTERSECT(s, e, c, op, absb) intersect_subsidiary_sources_ds(s, e, c, op, absb)
#define RT_DISK_REDSHIFT(m, a, r, l) disk_redshift_ds(m, a, r, l)

#endif

void rt_sincos(RT_SCALAR angle, out RT_SCALAR s_out, out RT_SCALAR c_out) {
#ifdef RELATIVISTIC_NATIVE_FP64
	double red = angle - R_TWO_PI * floor((angle + R_PI) / R_TWO_PI);
	dvec2 sc = sincos_wide(red);
	s_out = sc.x;
	c_out = sc.y;
#elif defined(RELATIVISTIC_FP32)
	s_out = sin(angle);
	c_out = cos(angle);
#else
	ds_sincos(angle, s_out, c_out);
#endif
}

RT_VEC3 rt_ks_initial_pos(RT_SCALAR r_obs, RT_SCALAR sin_to, RT_SCALAR cos_to, RT_SCALAR sin_po, RT_SCALAR cos_po, RT_SCALAR a_spin) {
	RT_SCALAR x_comp = RT_MUL(RT_SUB(RT_MUL(r_obs, cos_po), RT_MUL(a_spin, sin_po)), sin_to);
	RT_SCALAR y_comp = RT_MUL(RT_ADD(RT_MUL(r_obs, sin_po), RT_MUL(a_spin, cos_po)), sin_to);
	RT_SCALAR z_comp = RT_MUL(r_obs, cos_to);
	return RT_V3(x_comp, y_comp, z_comp);
}

void rt_ks_to_bl(RT_VEC3 ks_pos, RT_SCALAR a_spin, inout RT_SCALAR ray_r, inout RT_SCALAR ray_th, inout RT_SCALAR ray_phi) {
	RT_SCALAR ks_a2 = RT_MUL(a_spin, a_spin);
	RT_SCALAR ks_diff = RT_SUB(RT_V3_LEN2(ks_pos), ks_a2);
	RT_SCALAR ks_z2 = RT_MUL(ks_pos.z, ks_pos.z);
	RT_SCALAR ks_disc = RT_SQRT(RT_ADD(RT_MUL(ks_diff, ks_diff), RT_MUL(RT_FROM_C(4.0), RT_MUL(ks_a2, ks_z2))));
	RT_SCALAR ks_r2_raw = (RT_AS_DIST(ks_diff) >= RT_DIST(0.0))
		? RT_MUL(RT_HALF, RT_ADD(ks_diff, ks_disc))
		: RT_DIV(RT_MUL(RT_TWO, RT_MUL(ks_a2, ks_z2)), RT_MAX(RT_SUB(ks_disc, ks_diff), RT_FROM_C(1e-30)));
	RT_SCALAR ks_r2 = RT_MAX(ks_r2_raw, RT_FROM_C(1e-24));
	ray_r = RT_SQRT(ks_r2);
#ifdef RELATIVISTIC_DOUBLE_SINGLE
	ray_th = ds_atan2(ds_sqrt(ds_max(ds_sub(ks_r2, ks_z2), DS_ZERO)), ks_pos.z);
	vec2 ks_phi = ds_sub(ds_atan2(ks_pos.y, ks_pos.x), ds_atan2(a_spin, ray_r));
	vec2 ks_delta = ds_sub(ks_phi, ray_phi);
	ks_delta = ds_sub(ks_delta, ds_mul(DS_TWO_PI, ds_floor(ds_add(ds_div(ks_delta, DS_TWO_PI), DS_HALF))));
	ray_phi = ds_add(ray_phi, ks_delta);
#else
	ray_th = R_ATAN2(sqrt(max(ks_r2 - ks_z2, RT_ZERO)), ks_pos.z);
	RT_SCALAR ks_phi = R_ATAN2(ks_pos.y, ks_pos.x) - R_ATAN2(a_spin, ray_r);
	RT_SCALAR ks_delta = ks_phi - ray_phi;
	ks_delta -= RT_TWO_PI * floor(ks_delta / RT_TWO_PI + RT_HALF);
	ray_phi += ks_delta;
#endif
}

void rt_bend_velocity_spherical(RT_VEC3 bent_dir, RT_SCALAR ray_r, RT_SCALAR ray_th, RT_SCALAR ray_phi, inout RT_SCALAR ray_pr, inout RT_SCALAR ray_pth, inout RT_SCALAR ray_pphi) {
	RT_SCALAR st;
	RT_SCALAR ct;
	RT_SCALAR sp;
	RT_SCALAR cp;
	rt_sincos(ray_th, st, ct);
	rt_sincos(ray_phi, sp, cp);
	RT_SCALAR r_pth = RT_MUL(ray_r, ray_pth);
	RT_SCALAR r_st_pph = RT_MUL(RT_MUL(ray_r, st), ray_pphi);
	RT_VEC3 v_cur = RT_V3(
		RT_SUB(RT_ADD(RT_MUL(ray_pr, RT_MUL(st, cp)), RT_MUL(r_pth, RT_MUL(ct, cp))), RT_MUL(r_st_pph, sp)),
		RT_ADD(RT_ADD(RT_MUL(ray_pr, RT_MUL(st, sp)), RT_MUL(r_pth, RT_MUL(ct, sp))), RT_MUL(r_st_pph, cp)),
		RT_SUB(RT_MUL(ray_pr, ct), RT_MUL(r_pth, st))
	);
	RT_SCALAR v_spd = RT_V3_LEN(v_cur);
	if (RT_AS_DIST(v_spd) > RT_DIST(RT_VEL_EPS)) {
		RT_VEC3 v_new = RT_V3_SCALE(bent_dir, v_spd);
		RT_SCALAR pole_eps = RT_FROM_C(RT_POLE_SAFE_EPS);
		RT_SCALAR safe_st = (abs(RT_AS_DIST(st)) > RT_DIST(RT_POLE_SAFE_EPS)) ? st : ((RT_AS_DIST(st) >= RT_DIST(0.0)) ? pole_eps : RT_NEG(pole_eps));
		RT_SCALAR safe_r = RT_MAX(ray_r, RT_FROM_C(RT_POLE_SAFE_EPS));
		RT_SCALAR safe_r_st = RT_MAX(RT_MUL(ray_r, safe_st), RT_FROM_C(RT_POLE_SAFE_EPS));
		ray_pr = RT_ADD(RT_ADD(RT_MUL(RT_V3_X(v_new), RT_MUL(st, cp)), RT_MUL(RT_V3_Y(v_new), RT_MUL(st, sp))), RT_MUL(RT_V3_Z(v_new), ct));
		ray_pth = RT_DIV(RT_SUB(RT_ADD(RT_MUL(RT_V3_X(v_new), RT_MUL(ct, cp)), RT_MUL(RT_V3_Y(v_new), RT_MUL(ct, sp))), RT_MUL(RT_V3_Z(v_new), st)), safe_r);
		ray_pphi = RT_DIV(RT_ADD(RT_MUL(RT_NEG(RT_V3_X(v_new)), sp), RT_MUL(RT_V3_Y(v_new), cp)), safe_r_st);
	}
}

RT_SCALAR rt_sds_lapse(RT_SCALAR r, RT_SCALAR rs, RT_SCALAR lambda) {
	RT_SCALAR safe_r = RT_MAX(r, RT_FROM_C(1e-12));
	RT_SCALAR one_minus_rs_r = RT_SUB(RT_ONE, RT_DIV(rs, safe_r));
	RT_SCALAR lambda_term = RT_DIV(RT_MUL(lambda, RT_MUL(safe_r, safe_r)), RT_FROM_C(3.0));
	return RT_SUB(one_minus_rs_r, lambda_term);
}

bool rt_carter_certain_absorption(
	RT_SCALAR m_in, RT_SCALAR a_in, RT_SCALAR q2_in,
	RT_SCALAR r_obs_in, RT_SCALAR rh_in,
	RT_SCALAR xi_in, RT_SCALAR eta_in
) {
	if (RT_HI(r_obs_in) <= RT_HI(rh_in)) return true;
	RT_SCALAR inv_m = RT_DIV(RT_ONE, RT_MAX(m_in, RT_FROM_C(1e-12)));
	RT_SCALAR inv_m2 = RT_MUL(inv_m, inv_m);
	RT_SCALAR m = RT_ONE;
	RT_SCALAR a = RT_MUL(a_in, inv_m);
	RT_SCALAR q2 = RT_MUL(q2_in, inv_m2);
	RT_SCALAR r_obs = RT_MUL(r_obs_in, inv_m);
	RT_SCALAR rh = RT_MUL(rh_in, inv_m);
	RT_SCALAR xi = RT_MUL(xi_in, inv_m);
	RT_SCALAR eta = RT_MUL(eta_in, inv_m2);

	RT_SCALAR a2 = RT_MUL(a, a);
	RT_SCALAR xi_m_a = RT_SUB(xi, a);
	RT_SCALAR k_const = RT_ADD(eta, RT_MUL(xi_m_a, xi_m_a));
	if (RT_HI(k_const) <= RT_DIST(1e-12)) return true;

	RT_SCALAR xi2 = RT_MUL(xi, xi);
	RT_SCALAR p_coef = RT_SUB(RT_ADD(xi2, eta), a2);
	RT_SCALAR four = RT_FROM_C(4.0);
	RT_SCALAR two_mk = RT_MUL(RT_TWO, k_const);

	if (RT_HI(p_coef) <= RT_DIST(0.0)) {
		RT_SCALAR rh2 = RT_MUL(rh, rh);
		RT_SCALAR t_h = RT_SUB(RT_ADD(rh2, a2), RT_MUL(a, xi));
		return RT_HI(RT_MUL(t_h, t_h)) > RT_DIST(1e-12);
	}

	RT_SCALAR r_star = RT_SQRT(RT_DIV(p_coef, RT_FROM_C(6.0)));
	RT_SCALAR r_star3 = RT_MUL(r_star, RT_MUL(r_star, r_star));
	RT_SCALAR deriv_star = RT_SUB(RT_ADD(RT_MUL(four, r_star3), two_mk), RT_MUL(RT_TWO, RT_MUL(p_coef, r_star)));
	if (RT_HI(deriv_star) > RT_DIST(0.0)) {
		RT_SCALAR rh2 = RT_MUL(rh, rh);
		RT_SCALAR t_h = RT_SUB(RT_ADD(rh2, a2), RT_MUL(a, xi));
		return RT_HI(RT_MUL(t_h, t_h)) > RT_DIST(1e-12);
	}

	RT_SCALAR r_lo = RT_MAX(r_star, rh);
	if (RT_HI(r_lo) >= RT_HI(r_obs)) {
		RT_SCALAR r2 = RT_MUL(r_obs, r_obs);
		RT_SCALAR t_c = RT_SUB(RT_ADD(r2, a2), RT_MUL(a, xi));
		RT_SCALAR delta_c = RT_ADD(RT_SUB(r2, RT_MUL(RT_TWO, RT_MUL(m, r_obs))), RT_ADD(a2, q2));
		RT_SCALAR rad_pot = RT_SUB(RT_MUL(t_c, t_c), RT_MUL(delta_c, k_const));
#ifdef RELATIVISTIC_FP32
		return RT_HI(rad_pot) > RT_DIST(1e-5);
#else
		return RT_HI(rad_pot) > RT_DIST(1e-9);
#endif
	}

	RT_SCALAR r_hi = r_obs;
	for (int it = 0; it < 20; ++it) {
		RT_SCALAR r_mid = RT_MUL(RT_HALF, RT_ADD(r_lo, r_hi));
		RT_SCALAR r_mid3 = RT_MUL(r_mid, RT_MUL(r_mid, r_mid));
		RT_SCALAR d_mid = RT_SUB(RT_ADD(RT_MUL(four, r_mid3), two_mk), RT_MUL(RT_TWO, RT_MUL(p_coef, r_mid)));
		if (RT_HI(d_mid) < RT_DIST(0.0)) {
			r_lo = r_mid;
		} else {
			r_hi = r_mid;
		}
	}
	RT_SCALAR r_min = RT_MUL(RT_HALF, RT_ADD(r_lo, r_hi));
	RT_SCALAR r2 = RT_MUL(r_min, r_min);
	RT_SCALAR t_min = RT_SUB(RT_ADD(r2, a2), RT_MUL(a, xi));
	RT_SCALAR delta_min = RT_ADD(RT_SUB(r2, RT_MUL(RT_TWO, RT_MUL(m, r_min))), RT_ADD(a2, q2));
	RT_SCALAR rad_pot_min = RT_SUB(RT_MUL(t_min, t_min), RT_MUL(delta_min, k_const));
#ifdef RELATIVISTIC_FP32
	return RT_HI(rad_pot_min) > RT_DIST(1e-4);
#else
	return RT_HI(rad_pot_min) > RT_DIST(1e-6);
#endif
}

RT_VEC3 rt_schwarzschild_exit_dir(RT_SCALAR ray_r, RT_SCALAR ray_th, RT_SCALAR ray_phi, RT_SCALAR ray_pr, RT_SCALAR ray_pth, RT_SCALAR ray_pphi, RT_SCALAR rs, RT_SCALAR sds_lambda) {
	RT_SCALAR st;
	RT_SCALAR ct;
	RT_SCALAR sp;
	RT_SCALAR cp;
	rt_sincos(ray_th, st, ct);
	rt_sincos(ray_phi, sp, cp);
	RT_SCALAR er_v = RT_DIV(ray_pr, RT_SQRT(RT_MAX(rt_sds_lapse(ray_r, rs, sds_lambda), RT_FROM_C(1e-6))));
	RT_SCALAR r_pth = RT_MUL(ray_r, ray_pth);
	RT_SCALAR r_st_pph = RT_MUL(RT_MUL(ray_r, st), ray_pphi);
	RT_VEC3 dir = RT_V3_NEG(RT_V3(
		RT_SUB(RT_ADD(RT_MUL(er_v, RT_MUL(st, cp)), RT_MUL(r_pth, RT_MUL(ct, cp))), RT_MUL(r_st_pph, sp)),
		RT_ADD(RT_ADD(RT_MUL(er_v, RT_MUL(st, sp)), RT_MUL(r_pth, RT_MUL(ct, sp))), RT_MUL(r_st_pph, cp)),
		RT_SUB(RT_MUL(er_v, ct), RT_MUL(r_pth, st))
	));
	RT_SCALAR p_len = RT_V3_LEN(dir);
	if (RT_AS_DIST(p_len) <= RT_DIST(1e-12)) {
		return RT_V3(RT_ONE, RT_ZERO, RT_ZERO);
	}
	return RT_V3_SCALE(dir, RT_DIV(RT_ONE, p_len));
}

shared uint shared_persistent_chunk;

void main() {
	uint spectral_index = gl_LocalInvocationIndex;
	if (spectral_index < 33u) {
		float spectral_lambda_nm = 380.0 + float(spectral_index) * (400.0 / 32.0);
		float trapezoid_weight = (spectral_index == 0u || spectral_index == 32u) ? 0.5 : 1.0;
		cie_weight_table[spectral_index] = trapezoid_weight * vec3(cie_x_bar(spectral_lambda_nm), cie_y_bar(spectral_lambda_nm), cie_z_bar(spectral_lambda_nm));
	}
	if (gl_LocalInvocationIndex == 0u) {
		ms_build_sources();
	}
	memoryBarrierShared();
	barrier();

	#ifdef RELATIVISTIC_CLUSTER_TILE
	bool use_persistent = false;
	uint tile_dim = 16u;
	uint chunk_stride = 1u;
	uint sub_chunk = 0u;
	uint chunks_x = 1u;
	uint total_chunks = 1u;
#else
	bool use_persistent = (pc.gpu_persistent_queue_enabled != 0u) && (pc.tile_extent_x == 0u);
	uint tile_dim = (pc.gpu_persistent_tile_size == 8u) ? 8u : 16u;
	uint chunk_stride = (tile_dim == 8u) ? 4u : 1u;
	uint sub_chunk = (tile_dim == 8u) ? (gl_LocalInvocationIndex >> 6u) : 0u;
	uint chunks_x = max((pc.screen_width + tile_dim - 1u) / tile_dim, 1u);
	uint chunks_y = max((pc.dispatch_row_count + tile_dim - 1u) / tile_dim, 1u);
	uint total_chunks = chunks_x * chunks_y;
#endif

	while (true) {
		uint chunk_idx = 0u;
		if (use_persistent) {
			if (gl_LocalInvocationIndex == 0u) {
				shared_persistent_chunk = atomicAdd(persistent_next_pixel_index, chunk_stride);
			}
			barrier();
			if (shared_persistent_chunk >= total_chunks) {
				break;
			}
			chunk_idx = shared_persistent_chunk + sub_chunk;
		}
		bool valid_chunk = !use_persistent || (chunk_idx < total_chunks);
#ifdef RELATIVISTIC_CLUSTER_TILE
		uint tile_column = gl_WorkGroupID.x * 16u + gl_LocalInvocationID.x;
		uint px = pc.tile_origin_x + tile_column;
		uint local_row = gl_WorkGroupID.y * 16u + gl_LocalInvocationID.y;
		uint py = pc.tile_origin_y + local_row;
		bool pixel_active = (tile_column < pc.tile_extent_x && local_row < pc.tile_extent_y && px < pc.screen_width && py < pc.screen_height);
		uint pixel_index = local_row * pc.tile_extent_x + tile_column;
#else
		uint px = 0u;
		uint local_row = 0u;
		if (use_persistent) {
			if (tile_dim == 8u) {
				uint sub_local = gl_LocalInvocationIndex & 63u;
				px = (chunk_idx % chunks_x) * 8u + (sub_local & 7u);
				local_row = (chunk_idx / chunks_x) * 8u + (sub_local >> 3u);
			} else {
				px = (chunk_idx % chunks_x) * 16u + gl_LocalInvocationID.x;
				local_row = (chunk_idx / chunks_x) * 16u + gl_LocalInvocationID.y;
			}
		} else {
			px = gl_WorkGroupID.x * 16u + gl_LocalInvocationID.x;
			local_row = gl_WorkGroupID.y * 16u + gl_LocalInvocationID.y;
		}
		uint py = pc.dispatch_row_offset + local_row;
		bool pixel_active = valid_chunk && (px < pc.screen_width && local_row < pc.dispatch_row_count && py < pc.screen_height);
		uint pixel_index = local_row * pc.screen_width + px;
#endif
		if (pixel_active && (pc.render_flags & (1u << 21)) != 0u) {
			uint cb_phase = ((pc.render_flags & (1u << 23)) != 0u) ? 1u : 0u;
			if (((px + py + cb_phase) & 1u) != 0u) {
				pixel_active = false;
			}
		}
		if (pixel_active) {
		RT_SCALAR w_s = RT_FROM_F(float(pc.screen_width));
		RT_SCALAR h_s = RT_FROM_F(float(pc.screen_height));
		RT_SCALAR aspect = RT_DIV(w_s, h_s);
		RT_SCALAR v_raw = RT_SUB(RT_ONE, RT_MUL(RT_DIV(RT_ADD(RT_FROM_F(float(py)), RT_HALF), h_s), RT_TWO));
		bool is_allsky = (pc.projection_mode == 3u || pc.projection_mode == 7u);
		bool preserve_allsky = is_allsky && ((pc.render_flags & (1u << 19)) != 0u);
		RT_SCALAR u_raw = RT_SUB(RT_MUL(RT_DIV(RT_ADD(RT_FROM_F(float(px)), RT_HALF), w_s), RT_TWO), RT_ONE);
		RT_DIST aspect_f = RT_AS_DIST(aspect);
		RT_SCALAR u_coord = is_allsky ? ((preserve_allsky && aspect_f < RT_DIST(2.0)) ? RT_MUL(u_raw, RT_MUL(aspect, RT_HALF)) : u_raw) : RT_MUL(u_raw, aspect);
		RT_SCALAR v_norm = (preserve_allsky && aspect_f > RT_DIST(2.0)) ? RT_MUL(v_raw, RT_DIV(RT_TWO, aspect)) : v_raw;

		RT_SCALAR fov_s = RT_FROM_U64(field_of_view_rad);
		float fov_f = RT_TO_F(fov_s);
		float cam_exp = RT_TO_F(RT_FROM_U64(camera_exposure));
		RT_VEC3 n_local = RT_RAY_DIR(pc.projection_mode, u_coord, v_norm, fov_s);
		n_local = RT_APPLY_BOOST(n_local);

		RT_VEC3 fwd = RT_TETRAD_E1();
		RT_VEC3 rgt = RT_TETRAD_E2();
		RT_VEC3 up = RT_TETRAD_E3();
		RT_VEC3 ray_dir = RT_V3_NORM(RT_V3_ADD(RT_V3_SCALE(fwd, n_local.x), RT_V3_ADD(RT_V3_SCALE(rgt, n_local.z), RT_V3_SCALE(up, n_local.y))));

		uint eff_metric_type = effective_metric_type();
		bool eff_has_bodies = (SPEC_SPECIALIZED != 0u) ? (SPEC_HAS_BODIES != 0u) : true;
		bool subsidiary_sources_present = false;
		if (eff_has_bodies) {
			for (uint sbi = 0u; sbi < pc.body_count; ++sbi) {
				if (bodies[sbi].preset_3d == 8u) {
					subsidiary_sources_present = true;
					break;
				}
			}
		}

		bool dark_matter_active = ((SPEC_SPECIALIZED == 0u) || (SPEC_HAS_DARK_MATTER != 0u)) && pc.dark_matter.halo_count > 0u && pc.dark_matter.flags != 0u;
		bool eff_jet_enabled = ((SPEC_SPECIALIZED == 0u) || (SPEC_HAS_JET != 0u)) && (pc.jet.enabled > 0.5);
		uint eff_hydro_model = (SPEC_SPECIALIZED != 0u) ? SPEC_HYDRO_DISK_MODEL : pc.hydro_disk.model;
		bool eff_primary_disk_enabled = ((SPEC_SPECIALIZED == 0u) || (SPEC_HAS_PRIMARY_DISK != 0u)) && (pc.primary_disk.enabled > 0.5);
		bool early_done = false;
		vec4 flat_limb = vec4(0.0, 0.0, 0.0, 1.0);
		RT_VEC3 flat_bent_dir = ray_dir;
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
		RT_ACCUM final_accum = RT_V3_FROM_ACC(vec3(0.0));
		uint final_status = 0u;
		uint final_iters = 0u;
		RT_DIST final_redshift = RT_DIST(1.0);
		bool final_need_body = false;
		BodyHitGeom final_body_geom;
		RT_DIST final_body_throughput = RT_DIST(0.0);
		bool final_need_sky = false;
		RT_VEC3 final_sky_dir = ray_dir;
		RT_DIST final_sky_throughput = RT_DIST(0.0);
		uint final_sky_post_mode = 0u;
		float final_sky_scale = 1.0;
		bool final_apply_flat_limb = false;
#endif
		{
			RT_VEC3 obs_pos0 = RT_SPH_TO_CART(RT_OBS_R(), RT_OBS_TH(), RT_OBS_PH());
			if (eff_has_bodies && (pc.render_flags & (1u << 12)) != 0u && pc.body_count > 0u && ((eff_metric_type == 0u && !subsidiary_sources_present && !dark_matter_active) || (pc.render_flags & (1u << 17)) != 0u)) {
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
				if (intersect_bodies_geom(obs_pos0, ray_dir, RT_DIST(1e30), final_body_geom, flat_limb, flat_bent_dir)) {
					final_need_body = true;
					final_body_throughput = RT_DIST(1.0);
					final_status = 16u;
					early_done = true;
				}
#else
				vec3 body_color;
				uint body_status;
				RT_DIST body_dist;
				if (intersect_bodies_ext(obs_pos0, ray_dir, RT_DIST(1e30), body_color, body_status, body_dist, flat_limb, flat_bent_dir)) {
					pixels[pixel_index].rgba = vec4(apply_tonemapping(body_color, pc.tonemapping_mode, cam_exp), 1.0);
					pixels[pixel_index].redshift = 1.0;
					pixels[pixel_index].affine_parameter = 0.0;
					pixels[pixel_index].status_flags = body_status;
					pixels[pixel_index].iterations_used = 0u;
					early_done = true;
				}
#endif
			}
			if (!early_done && (pc.render_flags & (1u << 17)) != 0u) {
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
				final_need_sky = true;
				final_sky_dir = flat_bent_dir;
				final_sky_throughput = RT_DIST(1.0);
				final_apply_flat_limb = true;
				final_status = 2u;
				early_done = true;
#else
				vec3 sky_only = compute_sky_radiance(flat_bent_dir);
				pixels[pixel_index].rgba = vec4(apply_tonemapping(flat_limb.rgb + flat_limb.a * sky_only, pc.tonemapping_mode, cam_exp), 1.0);
				pixels[pixel_index].redshift = 1.0;
				pixels[pixel_index].affine_parameter = 0.0;
				pixels[pixel_index].status_flags = 2u;
				pixels[pixel_index].iterations_used = 0u;
				early_done = true;
#endif
			}
		}

		if (!early_done && (pc.render_flags & (1u << 11)) != 0u && pc.tile_extent_x == 0u) {
			uint prepass_tiles_x = (pc.screen_width + 31u) / 32u;
			uint prepass_tile_idx = (py / 32u) * prepass_tiles_x + (px / 32u);
			if (tile_prepass_mask[prepass_tile_idx] != 0u) {
				RT_VEC3 deflected_dir = ray_dir;
				RT_SCALAR prepass_m = RT_FROM_U64(metric_mass);
				if (eff_metric_type >= 1u && eff_metric_type <= 6u && RT_HI(prepass_m) > RT_DIST(1e-6)) {
					RT_VEC3 obs_p = RT_SPH_TO_CART(RT_OBS_R(), RT_OBS_TH(), RT_OBS_PH());
					RT_SCALAR proj = RT_V3_DOT(obs_p, ray_dir);
					RT_VEC3 b_vec = RT_V3_SUB(obs_p, RT_V3_SCALE(ray_dir, proj));
					RT_SCALAR b_sq = RT_V3_LEN2(b_vec);
					if (RT_HI(b_sq) > RT_DIST(1e-12)) {
						RT_SCALAR b_len = RT_SQRT(b_sq);
						RT_SCALAR m_over_b = RT_DIV(prepass_m, b_len);
						RT_SCALAR alpha = RT_MUL(RT_MUL(RT_FROM_C(4.0), m_over_b), RT_ADD(RT_ONE, RT_MUL(RT_FROM_C(2.945243112740431), m_over_b)));
						RT_SCALAR sin_a;
						RT_SCALAR cos_a;
						rt_sincos(alpha, sin_a, cos_a);
						RT_VEC3 b_hat = RT_V3_SCALE(b_vec, RT_DIV(RT_ONE, b_len));
						deflected_dir = RT_V3_NORM(RT_V3_SUB(RT_V3_SCALE(ray_dir, cos_a), RT_V3_SCALE(b_hat, sin_a)));
					}
				}
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
				final_need_sky = true;
				final_sky_dir = deflected_dir;
				final_sky_throughput = RT_DIST(1.0);
				final_status = 2u;
				final_iters = 1u;
				early_done = true;
#else
				vec3 prepass_sky = compute_sky_radiance(deflected_dir);
				pixels[pixel_index].rgba = vec4(apply_tonemapping(prepass_sky, pc.tonemapping_mode, cam_exp), 1.0);
				pixels[pixel_index].redshift = 1.0;
				pixels[pixel_index].affine_parameter = 0.0;
				pixels[pixel_index].status_flags = 2u;
				pixels[pixel_index].iterations_used = 1u;
				early_done = true;
#endif
			}
		}

		if (!early_done && eff_has_bodies && (ms_source_count > 1u || (ms_source_count == 1u && ms_body_slot[0] != 0xFFFFFFFFu))) {
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
			trace_multi_source(ray_dir, final_accum, final_status, final_iters, final_redshift, final_need_body, final_body_geom, final_body_throughput, final_need_sky, final_sky_dir, final_sky_throughput);
			early_done = true;
#else
			RT_ACCUM ms_accum;
			uint ms_status;
			uint ms_iters;
			RT_DIST ms_redshift;
			RT_TRACE_MS(ray_dir, ms_accum, ms_status, ms_iters, ms_redshift);
			pixels[pixel_index].rgba = vec4(apply_tonemapping(vec3(ms_accum), pc.tonemapping_mode, cam_exp), 1.0);
			pixels[pixel_index].redshift = float(ms_redshift);
			pixels[pixel_index].affine_parameter = float(ms_iters) * 0.05;
			pixels[pixel_index].status_flags = ms_status;
			pixels[pixel_index].iterations_used = ms_iters;
			early_done = true;
#endif
		}

		#if ENABLE_EXTENDED_METRICS
		if (!early_done && eff_metric_type >= 10u && eff_metric_type <= 16u && eff_metric_type != 11u && eff_metric_type != 12u) {
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
			trace_spherical_spacetime(ray_dir, final_accum, final_status, final_iters, final_redshift, final_need_body, final_body_geom, final_body_throughput, final_need_sky, final_sky_dir, final_sky_throughput);
			early_done = true;
#else
			RT_ACCUM sph_accum;
			uint sph_status;
			uint sph_iters;
			RT_DIST sph_redshift;
			RT_TRACE_SPH(ray_dir, sph_accum, sph_status, sph_iters, sph_redshift);
			pixels[pixel_index].rgba = vec4(apply_tonemapping(vec3(sph_accum), pc.tonemapping_mode, cam_exp), 1.0);
			pixels[pixel_index].redshift = float(sph_redshift);
			pixels[pixel_index].affine_parameter = float(sph_iters) * 0.05;
			pixels[pixel_index].status_flags = sph_status;
			pixels[pixel_index].iterations_used = sph_iters;
			early_done = true;
#endif
		}

		if (!early_done && ((eff_metric_type >= 7u && eff_metric_type <= 9u) || eff_metric_type == 11u || eff_metric_type == 12u)) {
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
			trace_extended_metric(ray_dir, final_accum, final_status, final_iters, final_redshift, final_need_body, final_body_geom, final_body_throughput, final_need_sky, final_sky_dir, final_sky_throughput, final_sky_post_mode, final_sky_scale);
			early_done = true;
#else
			RT_ACCUM ext_accum;
			uint ext_status;
			uint ext_iters;
			RT_DIST ext_redshift;
			RT_TRACE_EXT(ray_dir, ext_accum, ext_status, ext_iters, ext_redshift);
			pixels[pixel_index].rgba = vec4(apply_tonemapping(vec3(ext_accum), pc.tonemapping_mode, cam_exp), 1.0);
			pixels[pixel_index].redshift = float(ext_redshift);
			pixels[pixel_index].affine_parameter = float(ext_iters) * 0.05;
			pixels[pixel_index].status_flags = ext_status;
			pixels[pixel_index].iterations_used = ext_iters;
			early_done = true;
#endif
		}

		if (!early_done && eff_metric_type == 17u) {
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
			trace_null_cone_quantum_black_hole(ray_dir, final_accum, final_status, final_iters, final_redshift, final_need_body, final_body_geom, final_body_throughput, final_need_sky, final_sky_dir, final_sky_throughput);
			early_done = true;
#else
			RT_ACCUM qm_accum;
			uint qm_status;
			uint qm_iters;
			RT_DIST qm_redshift;
			RT_TRACE_QM(ray_dir, qm_accum, qm_status, qm_iters, qm_redshift);
			pixels[pixel_index].rgba = vec4(apply_tonemapping(vec3(qm_accum), pc.tonemapping_mode, cam_exp), 1.0);
			pixels[pixel_index].redshift = float(qm_redshift);
			pixels[pixel_index].affine_parameter = float(qm_iters) * 0.05;
			pixels[pixel_index].status_flags = qm_status;
			pixels[pixel_index].iterations_used = qm_iters;
			early_done = true;
#endif
		}
#endif

		if (!early_done) {
			RT_SCALAR raw_mass = RT_FROM_U64(metric_mass);
			RT_SCALAR raw_lambda = RT_FROM_U64(cosmological_lambda);
			bool is_sds_with_lambda = (eff_metric_type == 6u) && (abs(RT_HI(raw_lambda)) > RT_DIST(1e-18));
			RT_SCALAR sds_lambda = is_sds_with_lambda ? raw_lambda : RT_ZERO;
			bool is_flat_metric = (eff_metric_type == 0u) || (!is_sds_with_lambda && RT_HI(raw_mass) <= RT_DIST(0.0));
			RT_SCALAR m = is_flat_metric ? RT_ZERO : ((eff_metric_type == 6u && RT_HI(raw_mass) <= RT_DIST(0.0)) ? RT_ZERO : RT_MAX(raw_mass, RT_FROM_C(1e-4)));
			bool spin_metric = !is_flat_metric && (eff_metric_type == 2u || eff_metric_type == 3u || eff_metric_type == 5u);
			RT_SCALAR raw_spin = RT_CLAMP(RT_FROM_U64(metric_spin), RT_MUL(RT_FROM_C(-0.999), m), RT_MUL(RT_FROM_C(0.999), m));
			RT_SCALAR a_spin = spin_metric ? raw_spin : RT_ZERO;
			RT_SCALAR chg = (!is_flat_metric && (eff_metric_type == 4u || eff_metric_type == 5u)) ? RT_FROM_U64(metric_charge) : RT_ZERO;
			RT_SCALAR kn_charge_sq = RT_MUL(chg, chg);
			RT_SCALAR rs = RT_MUL(RT_TWO, m);
			RT_SCALAR m_sq = RT_MUL(m, m);
			RT_SCALAR a_spin_sq = RT_MUL(a_spin, a_spin);
			RT_SCALAR rh = (abs(RT_HI(a_spin)) > RT_SPIN_EPS || RT_HI(kn_charge_sq) > RT_CHARGE_EPS * RT_HI(m_sq))
				? RT_ADD(m, RT_SQRT(RT_MAX(RT_SUB(RT_SUB(m_sq, a_spin_sq), kn_charge_sq), RT_ZERO)))
				: rs;
			if (is_sds_with_lambda && RT_HI(m) > RT_DIST(0.0)) {
				RT_SCALAR sds_rh = rs;
				for (int sds_it = 0; sds_it < 24; ++sds_it) {
					RT_SCALAR sds_lapse = rt_sds_lapse(sds_rh, rs, sds_lambda);
					RT_SCALAR sds_slope = RT_SUB(RT_DIV(rs, RT_MUL(sds_rh, sds_rh)), RT_DIV(RT_MUL(RT_TWO, RT_MUL(sds_lambda, sds_rh)), RT_FROM_C(3.0)));
					if (abs(RT_HI(sds_slope)) < RT_DIST(1e-30)) break;
					sds_rh = RT_SUB(sds_rh, RT_DIV(sds_lapse, sds_slope));
				}
				if (!R_ISBAD(sds_rh) && RT_HI(sds_rh) > RT_DIST(0.0)) {
					rh = sds_rh;
				}
			}

			uint status = 0u;
			uint iters = 0u;
			RT_ACCUM accum = RT_V3_FROM_ACC(vec3(0.0));
			RT_DIST redshift_rec = RT_DIST(1.0);

			bool needs_ray_march = !is_flat_metric
				|| (subsidiary_sources_present && (pc.render_flags & (1u << 12)) != 0u && pc.body_count > 0u && (pc.render_flags & (1u << 17)) == 0u)
				|| (dark_matter_active && (pc.render_flags & (1u << 17)) == 0u);

			if (!needs_ray_march) {
				iters = 1u;
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
				final_need_sky = true;
				final_sky_dir = flat_bent_dir;
				final_sky_throughput = RT_DIST(1.0);
				final_apply_flat_limb = true;
#else
				vec3 sky = compute_sky_radiance(flat_bent_dir);
				accum = RT_V3_FROM_ACC(flat_limb.rgb + flat_limb.a * sky);
#endif
				status |= 2u;
			} else {
				bool has_event_horizon = !is_flat_metric && !(is_sds_with_lambda && RT_HI(m) <= RT_DIST(0.0));
				bool has_accretion_disk = !is_flat_metric && (eff_metric_type == 1u || eff_metric_type == 2u || eff_metric_type == 3u || eff_metric_type == 4u || eff_metric_type == 5u);
				bool use_kerr_newman_metric = (eff_metric_type == 2u || eff_metric_type == 3u || eff_metric_type == 4u || eff_metric_type == 5u)
					&& (abs(RT_HI(a_spin)) > RT_KN_EPS * RT_HI(m) || RT_HI(kn_charge_sq) > RT_CHARGE_EPS * RT_HI(m_sq));
				bool use_kerr_schild = use_kerr_newman_metric && (eff_metric_type == 2u || eff_metric_type == 3u);
				RT_SCALAR isco = use_kerr_newman_metric
					? RT_KERR_ISCO(m, a_spin)
					: ((abs(RT_HI(a_spin)) > RT_SPIN_EPS)
						? RT_MAX(RT_MUL(rh, RT_FROM_C(1.05)), RT_SUB(RT_MUL(RT_FROM_C(6.0), m), RT_MUL(RT_FROM_C(4.0), a_spin)))
						: RT_MUL(RT_FROM_C(6.0), m));
				RT_DIST disk_inner = RT_AS_DIST(isco) * RT_DIST(max(pc.primary_disk.inner_radius_scale, 1.0));
				RT_DIST disk_outer = max(RT_DIST(pc.primary_disk.outer_radius_mass_units) * RT_AS_DIST(m), disk_inner * RT_DIST(1.05));

				RT_SCALAR r_obs = RT_MAX(RT_OBS_R(), RT_MUL(rh, RT_FROM_C(1.02)));
				RT_SCALAR theta_obs = RT_CLAMP(RT_OBS_TH(), RT_FROM_C(0.001), RT_SUB(RT_PI, RT_FROM_C(0.001)));
				RT_SCALAR phi_obs = RT_OBS_PH();

				RT_DIST angular_pixel_size = RT_DIST(fov_f) / max(RT_DIST(pc.screen_width), RT_DIST(1.0));
				RT_DIST bh_angular_diameter = (RT_DIST(2.0) * RT_AS_DIST(rh)) / RT_AS_DIST(r_obs);
				RT_DIST turbulence_aa_factor = clamp(bh_angular_diameter / max(angular_pixel_size * RT_DIST(24.0), RT_DIST(1e-9)), RT_DIST(0.0), RT_DIST(1.0));

				RT_SCALAR sin_to;
				RT_SCALAR cos_to;
				RT_SCALAR sin_po;
				RT_SCALAR cos_po;
				rt_sincos(theta_obs, sin_to, cos_to);
				rt_sincos(phi_obs, sin_po, cos_po);

				RT_VEC3 er = RT_V3(RT_MUL(sin_to, cos_po), RT_MUL(sin_to, sin_po), cos_to);
				RT_VEC3 eth = RT_V3(RT_MUL(cos_to, cos_po), RT_MUL(cos_to, sin_po), RT_NEG(sin_to));
				RT_VEC3 eph = RT_V3(RT_NEG(sin_po), cos_po, RT_ZERO);

				RT_SCALAR n_r = RT_V3_DOT(ray_dir, er);
				RT_SCALAR n_th = RT_V3_DOT(ray_dir, eth);
				RT_SCALAR n_ph = RT_V3_DOT(ray_dir, eph);

				RT_SCALAR ray_r = r_obs;
				RT_SCALAR ray_th = theta_obs;
				RT_SCALAR ray_phi = phi_obs;
				RT_SCALAR ray_pr;
				RT_SCALAR ray_pth;
				RT_SCALAR ray_pphi;
				RT_SCALAR ray_p0 = RT_ONE;
				RT_SCALAR E_cons = RT_ONE;
				RT_SCALAR Lz_cons = RT_ZERO;
				RT_SCALAR carter_xi = RT_ZERO;
				RT_SCALAR carter_eta = RT_ZERO;
				RT_VEC3 ks_pos = RT_V3_ZERO;
				RT_VEC3 ks_mom = RT_V3_ZERO;
				RT_VEC3 ks_vel = RT_V3_NEG(ray_dir);

				if (use_kerr_newman_metric) {
					RT_SCALAR g00;
					RT_SCALAR g03;
					RT_SCALAR g11;
					RT_SCALAR g22;
					RT_SCALAR g33;
					RT_SCALAR e0_t;
					RT_SCALAR e0_phi;
					RT_SCALAR e1_r;
					RT_SCALAR e2_th;
					RT_SCALAR e3_phi;
					RT_KN_ZAMO(r_obs, theta_obs, m, a_spin, kn_charge_sq, g00, g03, g11, g22, g33, e0_t, e0_phi, e1_r, e2_th, e3_phi);
					ray_p0 = e0_t;
					ray_pr = RT_NEG(RT_MUL(n_r, e1_r));
					ray_pth = RT_NEG(RT_MUL(n_th, e2_th));
					ray_pphi = RT_SUB(e0_phi, RT_MUL(n_ph, e3_phi));
					E_cons = RT_NEG(RT_ADD(RT_MUL(g00, ray_p0), RT_MUL(g03, ray_pphi)));
					Lz_cons = RT_ADD(RT_MUL(g03, ray_p0), RT_MUL(g33, ray_pphi));
					RT_SCALAR safe_e = RT_MAX(RT_ABS(E_cons), RT_FROM_C(1e-12));
					carter_xi = RT_DIV(Lz_cons, safe_e);
					RT_SCALAR pth_over_e = RT_DIV(RT_MUL(g22, ray_pth), safe_e);
					RT_SCALAR sin2_to = RT_MAX(RT_MUL(sin_to, sin_to), RT_FROM_C(1e-12));
					carter_eta = RT_ADD(RT_MUL(pth_over_e, pth_over_e), RT_MUL(RT_MUL(cos_to, cos_to), RT_SUB(RT_DIV(RT_MUL(carter_xi, carter_xi), sin2_to), a_spin_sq)));
					if (use_kerr_schild) {
						ks_pos = rt_ks_initial_pos(r_obs, sin_to, cos_to, sin_po, cos_po, a_spin);
						ks_mom = RT_KS_INIT_MOM(ks_pos, m, a_spin, ray_dir);
						E_cons = RT_ONE;
						Lz_cons = RT_SUB(RT_MUL(ks_pos.x, ks_mom.y), RT_MUL(ks_pos.y, ks_mom.x));
					}
				} else {
					RT_SCALAR factor_obs = RT_MAX(rt_sds_lapse(r_obs, rs, sds_lambda), RT_FROM_C(1e-6));
					RT_SCALAR sqrt_factor_obs = RT_SQRT(factor_obs);
					ray_pr = RT_NEG(n_r);
					ray_pth = RT_DIV(RT_NEG(n_th), RT_MUL(r_obs, sqrt_factor_obs));
					ray_pphi = RT_DIV(RT_NEG(n_ph), RT_MUL(RT_MUL(r_obs, sin_to), sqrt_factor_obs));
					Lz_cons = RT_MUL(ray_pphi, RT_MUL(RT_MUL(r_obs, r_obs), RT_MUL(sin_to, sin_to)));
					carter_xi = Lz_cons;
					RT_SCALAR r_ptheta = RT_MUL(RT_MUL(r_obs, r_obs), ray_pth);
					RT_SCALAR sin2_to = RT_MAX(RT_MUL(sin_to, sin_to), RT_FROM_C(1e-12));
					carter_eta = RT_ADD(RT_MUL(r_ptheta, r_ptheta), RT_DIV(RT_MUL(RT_MUL(Lz_cons, Lz_cons), RT_MUL(cos_to, cos_to)), sin2_to));
				}

				RT_DIST throughput = RT_DIST(1.0);
				bool bodies_traced = eff_has_bodies && (pc.render_flags & (1u << 12)) != 0u && pc.body_count > 0u && (pc.render_flags & (1u << 17)) == 0u;
				RT_VEC3 curr_body_cart_pos = bodies_traced ? RT_SPH_TO_CART(ray_r, ray_th, ray_phi) : RT_V3_ZERO;
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
				bool pending_body_shade = false;
				BodyHitGeom pending_body_geom;
				RT_DIST pending_body_throughput = RT_DIST(0.0);
#endif

				bool can_carter_early_out = !is_flat_metric
					&& (eff_metric_type >= 1u && eff_metric_type <= 5u)
					&& (RT_HI(n_r) < RT_DIST(0.0))
					&& !bodies_traced
					&& !dark_matter_active
					&& !subsidiary_sources_present
					&& !eff_jet_enabled
					&& (!has_accretion_disk || !eff_primary_disk_enabled || RT_AS_DIST(r_obs) < disk_inner);
				if (can_carter_early_out && rt_carter_certain_absorption(m, a_spin, kn_charge_sq, r_obs, rh, carter_xi, carter_eta)) {
					status = 1u;
					throughput = RT_DIST(0.0);
					redshift_rec = RT_DIST(0.0);
				}

				uint effective_max_steps = pc.max_integration_steps;
				RT_DIST lod_thresh = RT_DIST_FROM_U64(lod_distance_threshold);
				if ((pc.render_flags & (1u << 9)) != 0u && lod_thresh > RT_DIST(0.0) && RT_AS_DIST(r_obs) > lod_thresh) {
					effective_max_steps = min(pc.max_integration_steps, pc.lod_reduced_steps);
				}

				RT_SCALAR esc_r_s = RT_FROM_U64(escape_radius);
				RT_DIST step_factor = RT_DIST_FROM_U64(step_size_factor);
				RT_DIST min_step = RT_DIST_FROM_U64(min_step_size);
				RT_DIST max_step = RT_DIST_FROM_U64(max_step_size);
				RT_DIST far_scale = RT_DIST_FROM_U64(far_field_step_scale);
				RT_DIST pole_scale = RT_DIST_FROM_U64(pole_guard_precision_scale);
				RT_DIST skip_scale = RT_DIST_FROM_U64(space_skip_radius_scale);
				RT_DIST time_val = RT_DIST_FROM_U64(time);

				for (uint step = 0u; step < effective_max_steps && throughput > RT_DIST(0.01); ++step) {
					iters = step + 1u;

					RT_SCALAR delta_kn = RT_KN_DELTA(ray_r, m, a_spin, kn_charge_sq);
					if (R_ISBAD(ray_r) || R_ISBAD(ray_th) || R_ISBAD(ray_phi) || R_ISBAD(ray_pr) || R_ISBAD(ray_pth) || R_ISBAD(ray_pphi) || R_ISBAD(ray_p0) || R_ISBAD(delta_kn)) {
						status = 1u;
						throughput = RT_DIST(0.0);
						break;
					}
					if (has_event_horizon && (RT_HI(ray_r) <= RT_HI(rh) * RT_DIST(1.0001) || RT_HI(delta_kn) <= RT_DIST(0.0))) {
						status = 1u;
						throughput = RT_DIST(0.0);
						break;
					}
					if (is_sds_with_lambda) {
						RT_SCALAR lapse_cur = rt_sds_lapse(ray_r, rs, sds_lambda);
						if (RT_HI(lapse_cur) <= RT_DIST(1e-9)) {
							if (RT_HI(ray_r) < RT_HI(r_obs)) {
								status = 1u;
								throughput = RT_DIST(0.0);
							} else {
								status = 2u;
							}
							break;
						}
					}
					if (RT_GE(ray_r, esc_r_s)) {
						status = 2u;
						break;
					}

					if (!use_kerr_newman_metric && !is_sds_with_lambda && !subsidiary_sources_present && !dark_matter_active && (pc.render_flags & (1u << 10)) != 0u) {
						RT_DIST eff_skip_d = has_accretion_disk ? max(skip_scale * RT_AS_DIST(m), disk_outer * RT_DIST(1.05)) : max(skip_scale * RT_AS_DIST(m), RT_AS_DIST(rh) * RT_DIST(2.0));
						if (RT_HI(ray_r) > eff_skip_d) {
							RT_VEC3 skip_origin = RT_SPH_TO_CART(ray_r, ray_th, ray_phi);
							if (RT_SPACE_SKIP(ray_r, ray_th, ray_phi, ray_pr, ray_pth, ray_pphi, RT_FROM_DIST(eff_skip_d), esc_r_s, m)) {
								if (bodies_traced) {
									RT_VEC3 next_skip_pos = RT_SPH_TO_CART(ray_r, ray_th, ray_phi);
									RT_VEC3 skip_vector = RT_V3_SUB(next_skip_pos, skip_origin);
									RT_SCALAR skip_length = RT_V3_LEN(skip_vector);
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
									if (RT_HI(skip_length) > RT_SEG_EPS) {
										vec4 skip_limb;
										RT_VEC3 skip_dir = RT_V3_SCALE(skip_vector, RT_DIV(RT_ONE, skip_length));
										RT_VEC3 skip_bent = skip_dir;
										if (intersect_bodies_geom(skip_origin, skip_dir, RT_AS_DIST(skip_length), pending_body_geom, skip_limb, skip_bent)) {
											pending_body_shade = true;
											pending_body_throughput = throughput;
											status |= 16u;
											throughput = RT_DIST(0.0);
											break;
										}
									}
#else
									vec3 skip_color;
									uint skip_status;
									RT_DIST skip_dist;
									if (RT_HI(skip_length) > RT_SEG_EPS && intersect_bodies(skip_origin, RT_V3_SCALE(skip_vector, RT_DIV(RT_ONE, skip_length)), RT_AS_DIST(skip_length), skip_color, skip_status, skip_dist)) {
										accum += throughput * RT_V3_FROM_ACC(skip_color);
										status |= 16u;
										throughput = RT_DIST(0.0);
										break;
									}
#endif
									curr_body_cart_pos = next_skip_pos;
								}
								continue;
							}
						}
					}

					RT_DIST r_scale = max(RT_AS_DIST(ray_r) - RT_AS_DIST(rh), RT_DIST(0.02) * RT_AS_DIST(m));
					RT_SCALAR sin_t_ray;
					RT_SCALAR cos_t_ray;
					rt_sincos(ray_th, sin_t_ray, cos_t_ray);
					RT_DIST pole_guard = (use_kerr_newman_metric && !use_kerr_schild) ? clamp(abs(RT_AS_DIST(sin_t_ray)) * RT_DIST(12.0) * pole_scale, RT_DIST(0.02), RT_DIST(1.0)) : RT_DIST(1.0);
					RT_DIST far_field_factor = RT_DIST(1.0) + (far_scale - RT_DIST(1.0)) * clamp((RT_AS_DIST(ray_r) - RT_DIST(20.0) * RT_AS_DIST(rh)) / max(RT_DIST(80.0) * RT_AS_DIST(rh), RT_DIST(1e-9)), RT_DIST(0.0), RT_DIST(1.0));
					RT_DIST subsidiary_guard = RT_DIST(subsidiary_step_guard(RT_DM_POS(RT_SPH_TO_CART(ray_r, ray_th, ray_phi))));
					RT_DIST dt_magnitude = clamp(step_factor * sqrt(RT_AS_DIST(ray_r) * r_scale) * far_field_factor, min_step, max_step * far_scale) * pole_guard * subsidiary_guard;
					if (dark_matter_active) {
						dt_magnitude = min(dt_magnitude, RT_DIST(dark_matter_step_limit(RT_DM_POS(RT_SPH_TO_CART(ray_r, ray_th, ray_phi)))));
					}
					RT_SCALAR dt = RT_FROM_DIST(-dt_magnitude);

					RT_SCALAR prev_r = ray_r;
					RT_SCALAR prev_th = ray_th;
					RT_SCALAR prev_phi = ray_phi;
					RT_SCALAR prev_pphi = ray_pphi;

					if (use_kerr_newman_metric) {
						RT_VEC4 u_state = RT_V4(ray_p0, ray_pr, ray_pth, ray_pphi);
						if (use_kerr_schild) {
							RT_KS_RK4(ks_pos, ks_mom, dt, m, a_spin);
							RT_VEC3 ks_unused_dp;
							RT_KS_RHS(ks_pos, ks_mom, m, a_spin, ks_vel, ks_unused_dp);
							rt_ks_to_bl(ks_pos, a_spin, ray_r, ray_th, ray_phi);
						} else {
							RT_KN_RK4(ray_r, ray_th, ray_phi, u_state, dt, m, a_spin, kn_charge_sq);
						}
						ray_p0 = u_state.x;
						ray_pr = u_state.y;
						ray_pth = u_state.z;
						ray_pphi = u_state.w;
					} else {
						RT_SCHW_STEP(ray_r, ray_th, ray_phi, ray_pr, ray_pth, ray_pphi, dt, rs);
					}

					if (bodies_traced) {
						RT_SUB_DEFLECT(ray_r, ray_th, ray_phi, ray_pr, ray_pth, ray_pphi, dt);
					}

					if (dark_matter_active) {
						RT_VEC3 dm_previous = RT_SPH_TO_CART(prev_r, prev_th, prev_phi);
						RT_VEC3 dm_current = RT_SPH_TO_CART(ray_r, ray_th, ray_phi);
						RT_VEC3 dm_middle = RT_V3_SCALE(RT_V3_ADD(dm_previous, dm_current), RT_HALF);
						if (use_kerr_schild) {
							ks_mom = RT_DM_KICK(dm_middle, ks_mom, dt);
							RT_VEC3 ks_dm_dp;
							RT_KS_RHS(ks_pos, ks_mom, m, a_spin, ks_vel, ks_dm_dp);
						} else {
							RT_DM_APPLY_SPH(dm_previous, ray_r, ray_th, ray_phi, ray_pr, ray_pth, ray_pphi, dt);
						}
						accum += throughput * RT_V3_FROM_ACC(dark_matter_emission(RT_DM_POS(dm_middle), RT_AS_DIST(RT_V3_LEN(RT_V3_SUB(dm_current, dm_previous)))));
					}

					if (R_ISBAD(ray_r) || R_ISBAD(ray_th) || R_ISBAD(ray_phi) || R_ISBAD(ray_pr) || R_ISBAD(ray_pth) || R_ISBAD(ray_pphi) || R_ISBAD(ray_p0)
						|| (use_kerr_schild && (R_V3_ISBAD(ks_pos) || R_V3_ISBAD(ks_mom) || R_V3_ISBAD(ks_vel)))) {
						status = 1u;
						throughput = RT_DIST(0.0);
						break;
					}

					if (RT_HI(ray_th) < RT_DIST(0.0)) {
						ray_th = RT_NEG(ray_th);
						ray_phi = RT_ADD(ray_phi, RT_PI);
						ray_pth = RT_NEG(ray_pth);
					} else if (RT_GT(ray_th, RT_PI)) {
						ray_th = RT_SUB(RT_TWO_PI, ray_th);
						ray_phi = RT_ADD(ray_phi, RT_PI);
						ray_pth = RT_NEG(ray_pth);
					}

					vec3 body_segment_color = vec3(0.0);
					bool body_segment_hit = false;
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
					BodyHitGeom segment_geom;
#endif
					if (bodies_traced) {
						RT_VEC3 next_body_cart_pos = RT_SPH_TO_CART(ray_r, ray_th, ray_phi);
						RT_VEC3 segment_vector = RT_V3_SUB(next_body_cart_pos, curr_body_cart_pos);
						RT_SCALAR segment_length = RT_V3_LEN(segment_vector);
						if (RT_HI(segment_length) > RT_SEG_EPS) {
							vec4 segment_limb;
							RT_VEC3 segment_dir = RT_V3_SCALE(segment_vector, RT_DIV(RT_ONE, segment_length));
							RT_VEC3 bent_dir = segment_dir;
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
							body_segment_hit = intersect_bodies_geom(curr_body_cart_pos, segment_dir, RT_AS_DIST(segment_length), segment_geom, segment_limb, bent_dir);
#else
							uint segment_status;
							RT_DIST segment_dist;
							body_segment_hit = intersect_bodies_ext(curr_body_cart_pos, segment_dir, RT_AS_DIST(segment_length), body_segment_color, segment_status, segment_dist, segment_limb, bent_dir);
#endif
							if (segment_limb.a < 0.9999) {
								accum += throughput * RT_V3_FROM_ACC(segment_limb.rgb);
								throughput *= RT_DIST(segment_limb.a);
							}
							if (!body_segment_hit && !use_kerr_newman_metric && RT_HI(RT_V3_LEN2(RT_V3_SUB(bent_dir, segment_dir))) > RT_DIR_EPS) {
								rt_bend_velocity_spherical(bent_dir, ray_r, ray_th, ray_phi, ray_pr, ray_pth, ray_pphi);
							}
						}

						vec3 subsidiary_color;
						RT_DIST subsidiary_opacity;
						bool subsidiary_absorbed;
						if (RT_SUB_INTERSECT(curr_body_cart_pos, next_body_cart_pos, subsidiary_color, subsidiary_opacity, subsidiary_absorbed)) {
							if (subsidiary_absorbed) {
								status = 1u;
								throughput = RT_DIST(0.0);
								break;
							}
							accum += throughput * RT_V3_FROM_ACC(subsidiary_color);
							throughput *= (RT_DIST(1.0) - subsidiary_opacity);
						}

						curr_body_cart_pos = next_body_cart_pos;
					}

					if (has_accretion_disk && eff_primary_disk_enabled && eff_hydro_model == 2u) {
						RT_VEC3 torus_from = RT_SPH_TO_CART(prev_r, prev_th, prev_phi);
						RT_VEC3 torus_to = RT_SPH_TO_CART(ray_r, ray_th, ray_phi);
						RT_DIST torus_sin = RT_DIST(sin(RT_TO_F(ray_th)));
						RT_DIST torus_r_val = RT_AS_DIST(ray_r);
						RT_DIST torus_lz = (use_kerr_newman_metric && !use_kerr_schild) ? (RT_AS_DIST(ray_pphi) * torus_r_val * torus_r_val * torus_sin * torus_sin) : RT_AS_DIST(Lz_cons);
						RT_DIST torus_angular_ratio = torus_lz / max(abs(RT_AS_DIST(E_cons)), RT_DIST(1e-12));
						vec3 torus_rgb;
						RT_DIST torus_opacity;
						RT_DIST torus_redshift;
						torus_integrate_segment(torus_from, torus_to, torus_angular_ratio, RT_AS_DIST(m), use_kerr_newman_metric ? RT_AS_DIST(a_spin) : RT_DIST(0.0), torus_rgb, torus_opacity, torus_redshift);
						if (torus_opacity > RT_DIST(1e-6)) {
							status |= 4u;
							redshift_rec = torus_redshift;
							accum += throughput * RT_V3_FROM_ACC(torus_rgb);
							throughput *= (RT_DIST(1.0) - torus_opacity);
						}
					}

					if (eff_jet_enabled) {
						vec3 jet_rgb;
						RT_DIST jet_transmittance;
						if (jet_integrate_segment(RT_SPH_TO_CART(prev_r, prev_th, prev_phi), RT_SPH_TO_CART(ray_r, ray_th, ray_phi), jet_rgb, jet_transmittance)) {
							accum += throughput * RT_V3_FROM_ACC(jet_rgb);
							throughput *= jet_transmittance;
							status |= 32u;
						}
					}

					if (has_accretion_disk && eff_primary_disk_enabled && eff_hydro_model != 2u && RT_HI(RT_SUB(prev_th, RT_HALF_PI)) * RT_HI(RT_SUB(ray_th, RT_HALF_PI)) <= RT_DIST(0.0)) {
						RT_DIST d_th_span = abs(RT_AS_DIST(RT_SUB(ray_th, prev_th)));
						RT_DIST s_cross = (d_th_span > RT_DIST(1e-12)) ? clamp(abs(RT_AS_DIST(RT_SUB(prev_th, RT_HALF_PI))) / d_th_span, RT_DIST(0.0), RT_DIST(1.0)) : RT_DIST(0.5);
						RT_DIST r_cross = RT_AS_DIST(prev_r) + s_cross * (RT_AS_DIST(ray_r) - RT_AS_DIST(prev_r));
						RT_DIST phi_cross = RT_AS_DIST(prev_phi) + s_cross * (RT_AS_DIST(ray_phi) - RT_AS_DIST(prev_phi));
						RT_DIST pphi_cross = RT_AS_DIST(prev_pphi) + s_cross * (RT_AS_DIST(ray_pphi) - RT_AS_DIST(prev_pphi));

						if (r_cross >= disk_inner && r_cross <= disk_outer) {
							status |= 4u;

							RT_DIST lz_at_cross = (use_kerr_newman_metric && !use_kerr_schild && (dark_matter_active || subsidiary_sources_present)) ? (pphi_cross * r_cross * r_cross) : RT_AS_DIST(Lz_cons);
							RT_DIST l_over_e = lz_at_cross / max(abs(RT_AS_DIST(E_cons)), RT_DIST(1e-12));
							RT_DIST g_doppler = RT_DISK_REDSHIFT(m, use_kerr_newman_metric ? a_spin : RT_ZERO, RT_FROM_DIST(r_cross), RT_FROM_DIST(l_over_e));
							redshift_rec = g_doppler;

							vec3 shaded_rgb;
							RT_DIST shaded_opacity;
							RT_DIST disk_spin_used = use_kerr_newman_metric ? RT_AS_DIST(a_spin) : RT_DIST(0.0);
							RT_DIST nt_base = (eff_hydro_model == 1u) ? nt_base_temperature(r_cross, RT_AS_DIST(m), disk_spin_used) : RT_DIST(-1.0);
							disk_shade_with_base(pc.primary_disk, RT_AS_DIST(m), disk_spin_used, disk_inner, disk_outer, r_cross, phi_cross, g_doppler, time_val, turbulence_aa_factor, nt_base, shaded_rgb, shaded_opacity);

							accum += throughput * RT_V3_FROM_ACC(shaded_rgb);
							throughput *= (RT_DIST(1.0) - shaded_opacity);
						}
					}

					if (body_segment_hit && throughput > RT_DIST(0.01)) {
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
						pending_body_shade = true;
						pending_body_geom = segment_geom;
						pending_body_throughput = throughput;
#else
						accum += throughput * RT_V3_FROM_ACC(body_segment_color);
#endif
						status |= 16u;
						throughput = RT_DIST(0.0);
						break;
					}
				}

				if (has_event_horizon && (status & 3u) == 0u && RT_HI(ray_r) < RT_DIST(3.0) * RT_HI(rs)) {
					throughput = RT_DIST(0.0);
				}

				if ((status & 2u) != 0u || throughput > RT_DIST(0.01)) {
					RT_VEC3 dir_out = use_kerr_schild
						? RT_V3_SCALE(RT_V3_NEG(ks_vel), RT_DIV(RT_ONE, RT_MAX(RT_V3_LEN(ks_vel), RT_FROM_C(1e-12))))
						: rt_schwarzschild_exit_dir(ray_r, ray_th, ray_phi, ray_pr, ray_pth, ray_pphi, rs, sds_lambda);

					bool exit_body_hit = false;
					if (bodies_traced) {
						vec4 exit_limb;
						RT_VEC3 exit_origin = RT_SPH_TO_CART(ray_r, ray_th, ray_phi);
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
						exit_body_hit = intersect_bodies_geom(exit_origin, dir_out, RT_DIST(1e30), pending_body_geom, exit_limb, dir_out);
						if (exit_limb.a < 0.9999) {
							accum += throughput * RT_V3_FROM_ACC(exit_limb.rgb);
							throughput *= RT_DIST(exit_limb.a);
						}
						if (exit_body_hit) {
							pending_body_shade = true;
							pending_body_throughput = throughput;
							status |= 16u;
						}
#else
						vec3 exit_color;
						uint exit_status;
						RT_DIST exit_dist;
						exit_body_hit = intersect_bodies_ext(exit_origin, dir_out, RT_DIST(1e30), exit_color, exit_status, exit_dist, exit_limb, dir_out);
						if (exit_limb.a < 0.9999) {
							accum += throughput * RT_V3_FROM_ACC(exit_limb.rgb);
							throughput *= RT_DIST(exit_limb.a);
						}
						if (exit_body_hit) {
							accum += throughput * RT_V3_FROM_ACC(exit_color);
							status |= 16u;
						}
#endif
					}
					if (!exit_body_hit) {
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
						final_need_sky = true;
						final_sky_dir = dir_out;
						final_sky_throughput = throughput;
#else
						accum += throughput * RT_V3_FROM_ACC(compute_sky_radiance(dir_out));
#endif
						status |= 2u;
					}
				}
#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
				if (pending_body_shade) {
					final_need_body = true;
					final_body_geom = pending_body_geom;
					final_body_throughput = pending_body_throughput;
				}
#endif
			}

#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
			final_accum = accum;
			final_status = status;
			final_iters = iters;
			final_redshift = redshift_rec;
#else
			pixels[pixel_index].rgba = vec4(apply_tonemapping(vec3(accum), pc.tonemapping_mode, cam_exp), 1.0);
			pixels[pixel_index].redshift = float(redshift_rec);
			pixels[pixel_index].affine_parameter = float(iters) * 0.05;
			pixels[pixel_index].status_flags = status;
			pixels[pixel_index].iterations_used = iters;
#endif
		}

#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)
		if (final_need_body) {
			final_accum += final_body_throughput * RT_V3_FROM_ACC(shade_body_hit(final_body_geom));
		}
		if (final_need_sky) {
			vec3 sky = compute_sky_radiance(final_sky_dir);
			if (final_sky_post_mode == 1u) {
				sky = sky.bgr;
			} else if (final_sky_post_mode == 2u) {
				float a = final_sky_scale;
				sky *= vec3(a * a, a * a * a, a * a * a * a);
			}
			if (final_apply_flat_limb) {
				final_accum += RT_V3_FROM_ACC(flat_limb.rgb) + final_sky_throughput * RT_V3_FROM_ACC(flat_limb.a * sky);
			} else {
				final_accum += final_sky_throughput * RT_V3_FROM_ACC(sky);
			}
		}
		pixels[pixel_index].rgba = vec4(apply_tonemapping(vec3(final_accum), pc.tonemapping_mode, cam_exp), 1.0);
		pixels[pixel_index].redshift = float(final_redshift);
		pixels[pixel_index].affine_parameter = float(final_iters) * 0.05;
		pixels[pixel_index].status_flags = final_status;
		pixels[pixel_index].iterations_used = final_iters;
#endif
		}
		if (!use_persistent) {
			break;
		}
	}
}
