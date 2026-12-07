#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)

void teves_scalar_profile(real_t r, out real_t phi, out real_t dphi) {
	real_t mass = max(PC_REAL(metric_mass), 1.0e-4);
	real_t critical_acceleration = max(PC_REAL(teves_critical_acceleration), 1.0e-12);
	real_t transition_radius = sqrt(mass / critical_acceleration);
	real_t amplitude = 0.5 * sqrt(mass * critical_acceleration);
	real_t x = max(r, 1.0e-9) / transition_radius;
	real_t root = sqrt(1.0 + 4.0 * x * x);
	real_t bracket = -4.0 * x / (root + 1.0) + 2.0 * R_LOG(2.0 * x + root);
	phi = amplitude * bracket;
	dphi = amplitude * 4.0 / ((root + 1.0) * transition_radius);
}

void teves_spherical_terms(real_t r, out rvec3 g, out rvec3 dg_r, out real_t s, out real_t ds_r) {
	real_t horizon = 2.0 * max(PC_REAL(metric_mass), 1.0e-4);
	real_t radius = max(r, 1.0e-9);
	real_t phi;
	real_t dphi;
	teves_scalar_profile(radius, phi, dphi);
	real_t factor = max(1.0 - horizon / radius, 1.0e-12);
	real_t dfactor = horizon / (radius * radius);
	real_t conformal_plus = R_EXP(2.0 * phi);
	real_t conformal_minus = 1.0 / conformal_plus;
	g = rvec3(-conformal_plus * factor, 0.0, conformal_minus / factor);
	dg_r = rvec3(
		-conformal_plus * (2.0 * dphi * factor + dfactor),
		0.0,
		conformal_minus * (-2.0 * dphi / factor - dfactor / (factor * factor))
	);
	real_t shrink = sqrt(conformal_minus);
	s = radius * shrink;
	ds_r = shrink * (1.0 - radius * dphi);
}

real_t teves_coordinate_radius(real_t areal) {
	real_t lower = 2.0 * max(PC_REAL(metric_mass), 1.0e-4) * 1.0002;
	real_t coordinate = max(areal, lower);
	for (int iteration = 0; iteration < 12; ++iteration) {
		rvec3 g;
		rvec3 dg;
		real_t s;
		real_t ds;
		teves_spherical_terms(coordinate, g, dg, s, ds);
		if (!(ds > 1.0e-9)) break;
		real_t update = (s - areal) / ds;
		coordinate = max(coordinate - update, lower);
		if (abs(update) < 1.0e-12 * max(coordinate, 1.0)) break;
	}
	return coordinate;
}

#else

void teves_scalar_profile_ds(vec2 r, out vec2 phi, out vec2 dphi) {
	vec2 mass = ds_max(ds_from_u64(pc.metric_mass), vec2(1e-4, 0.0));
	vec2 crit_a = ds_max(ds_from_u64(pc.teves_critical_acceleration), vec2(1e-12, 0.0));
	vec2 tr = ds_sqrt(ds_div(mass, crit_a));
	vec2 amp = ds_mul(DS_HALF, ds_sqrt(ds_mul(mass, crit_a)));
	vec2 x = ds_div(ds_max(r, vec2(1e-9, 0.0)), tr);
	vec2 root = ds_sqrt(ds_add(DS_ONE, ds_mul(vec2(4.0, 0.0), ds_mul(x, x))));
	vec2 rp1 = ds_add(root, DS_ONE);
	vec2 bracket = ds_add(ds_div(ds_mul(vec2(-4.0, 0.0), x), rp1), ds_mul(DS_TWO, ds_log(ds_add(ds_mul(DS_TWO, x), root))));
	phi = ds_mul(amp, bracket);
	dphi = ds_div(ds_mul(amp, vec2(4.0, 0.0)), ds_mul(rp1, tr));
}

void teves_spherical_terms_ds(vec2 r, out vec2 g0, out vec2 g2, out vec2 dg0, out vec2 dg2, out vec2 s, out vec2 ds_r) {
	vec2 horizon = ds_mul(DS_TWO, ds_max(ds_from_u64(pc.metric_mass), vec2(1e-4, 0.0)));
	vec2 rad = ds_max(r, vec2(1e-9, 0.0));
	vec2 phi, dphi;
	teves_scalar_profile_ds(rad, phi, dphi);
	vec2 factor = ds_max(ds_sub(DS_ONE, ds_div(horizon, rad)), vec2(1e-12, 0.0));
	vec2 dfactor = ds_div(horizon, ds_mul(rad, rad));
	vec2 c_plus = ds_exp(ds_mul(DS_TWO, phi));
	vec2 c_minus = ds_div(DS_ONE, c_plus);
	g0 = ds_neg(ds_mul(c_plus, factor));
	g2 = ds_div(c_minus, factor);
	dg0 = ds_neg(ds_mul(c_plus, ds_add(ds_mul(DS_TWO, ds_mul(dphi, factor)), dfactor)));
	dg2 = ds_mul(c_minus, ds_sub(ds_div(ds_mul(vec2(-2.0, 0.0), dphi), factor), ds_div(dfactor, ds_mul(factor, factor))));
	vec2 shrink = ds_sqrt(c_minus);
	s = ds_mul(rad, shrink);
	ds_r = ds_mul(shrink, ds_sub(DS_ONE, ds_mul(rad, dphi)));
}

vec2 teves_coordinate_radius_ds(vec2 areal) {
	vec2 lower = ds_mul(ds_mul(DS_TWO, ds_max(ds_from_u64(pc.metric_mass), vec2(1e-4, 0.0))), vec2(1.0002, 0.0));
	vec2 coord = ds_max(areal, lower);
	for (int it = 0; it < 12; ++it) {
		vec2 g0, g2, dg0, dg2, s, ds_r;
		teves_spherical_terms_ds(coord, g0, g2, dg0, dg2, s, ds_r);
		if (ds_r.x <= 1e-9) break;
		vec2 upd = ds_div(ds_sub(s, areal), ds_r);
		coord = ds_max(ds_sub(coord, upd), lower);
		if (abs(upd.x) < 1e-10 * max(coord.x, 1.0)) break;
	}
	return coord;
}

#endif
