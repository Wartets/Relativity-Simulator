#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)

rvec3 compute_pinhole_ray(real_t u, real_t v, real_t fov) {
	real_t tan_half = R_TAN(fov * 0.5);
	real_t n1 = 1.0;
	real_t n2 = v * tan_half;
	real_t n3 = u * tan_half;
	real_t len = sqrt(n1 * n1 + n2 * n2 + n3 * n3);
	real_t inv_len = (len > 0.0) ? (1.0 / len) : 1.0;
	return rvec3(n1 * inv_len, n2 * inv_len, n3 * inv_len);
}

rvec3 compute_fisheye_stereographic_ray(real_t u, real_t v, real_t fov) {
	real_t max_fov = clamp(fov * real_t(1.6), real_t(0.1), real_t(260.0 * 0.017453292519943295));
	real_t r = sqrt(u * u + v * v);
	if (r < 1e-15) return rvec3(1.0, 0.0, 0.0);
	real_t half_max_fov = max_fov * 0.5;
	real_t tan_half_max_fov = R_TAN(half_max_fov * 0.5);
	real_t theta = 2.0 * R_ATAN2(r * tan_half_max_fov, real_t(1.0));
	rvec2 sc = R_SINCOS(theta);
	real_t sin_t = sc.x;
	real_t cos_t = sc.y;
	real_t n1 = cos_t;
	real_t n2 = v * (sin_t / r);
	real_t n3 = u * (sin_t / r);
	real_t len = sqrt(n1 * n1 + n2 * n2 + n3 * n3);
	real_t inv_len = (len > 0.0) ? (1.0 / len) : 1.0;
	return rvec3(n1 * inv_len, n2 * inv_len, n3 * inv_len);
}

rvec3 compute_fisheye_equidistant_ray(real_t u, real_t v, real_t fov) {
	real_t r = sqrt(u * u + v * v);
	if (r < 1e-15) return rvec3(1.0, 0.0, 0.0);
	real_t theta = min(r * fov * 0.5, R_PI);
	rvec2 sc = R_SINCOS(theta);
	real_t sin_t = sc.x;
	real_t cos_t = sc.y;
	real_t n1 = cos_t;
	real_t n2 = v * (sin_t / r);
	real_t n3 = u * (sin_t / r);
	real_t len = sqrt(n1 * n1 + n2 * n2 + n3 * n3);
	real_t inv_len = (len > 0.0) ? (1.0 / len) : 1.0;
	return rvec3(n1 * inv_len, n2 * inv_len, n3 * inv_len);
}

rvec3 compute_fisheye_orthographic_ray(real_t u, real_t v, real_t fov) {
	real_t r = sqrt(u * u + v * v);
	real_t half_fov = clamp(fov * real_t(0.5), real_t(0.01), R_PI * real_t(0.499));
	rvec2 sc_half = R_SINCOS(half_fov);
	real_t sin_half_fov = sc_half.x;
	real_t sin_t = clamp(r * sin_half_fov, real_t(0.0), real_t(1.0));
	real_t cos_t = sqrt(max(real_t(1.0) - sin_t * sin_t, real_t(0.0)));
	if (r < 1e-15) return rvec3(1.0, 0.0, 0.0);
	real_t n1 = cos_t;
	real_t n2 = v * (sin_t / r);
	real_t n3 = u * (sin_t / r);
	real_t len = sqrt(n1 * n1 + n2 * n2 + n3 * n3);
	real_t inv_len = (len > 0.0) ? (1.0 / len) : 1.0;
	return rvec3(n1 * inv_len, n2 * inv_len, n3 * inv_len);
}

rvec3 compute_panini_cylindrical_ray(real_t u, real_t v, real_t fov) {
	real_t d = 1.0;
	real_t tan_h = R_TAN(fov * 0.5);
	real_t px = u * tan_h;
	real_t py = v * tan_h;
	real_t s = (d + 1.0) / (d + sqrt(max(1.0 + (1.0 - d * d) * px * px / ((d + 1.0) * (d + 1.0)), 1e-15)));
	real_t sin_phi = (px * s) / (d + 1.0);
	real_t cos_phi = sqrt(max(1.0 - sin_phi * sin_phi, 0.0));
	real_t n1 = cos_phi;
	real_t n2 = py;
	real_t n3 = sin_phi;
	real_t len = sqrt(n1 * n1 + n2 * n2 + n3 * n3);
	real_t inv_len = (len > 0.0) ? (1.0 / len) : 1.0;
	return rvec3(n1 * inv_len, n2 * inv_len, n3 * inv_len);
}

rvec3 compute_hammer_aitoff_ray(real_t u, real_t v, real_t fov) {
	real_t zoom = (60.0 * 0.017453292519943295) / max(fov, 0.01);
	real_t sqrt2 = 1.4142135623730951;
	real_t x = clamp(u * zoom * sqrt2, -sqrt2, sqrt2);
	real_t y = clamp(v * zoom * sqrt2 * 0.5, -sqrt2 * 0.5, sqrt2 * 0.5);
	real_t z = sqrt(max(1.0 - (x * x * 0.25) - (y * y), 1e-15));
	real_t phi = 2.0 * R_ATAN2(z * x, 2.0 * (2.0 * z * z - 1.0));
	real_t clamped_zy = clamp(z * y * sqrt2, real_t(-1.0), real_t(1.0));
	real_t theta = (R_PI * real_t(0.5)) - R_ASIN(clamped_zy);
	rvec2 sct = R_SINCOS(theta);
	rvec2 scp = R_SINCOS(phi);
	return rvec3(sct.x * scp.y, sct.y, sct.x * scp.x);
}

rvec3 compute_equirectangular_360_ray(real_t u, real_t v, real_t fov) {
	real_t fov_scale = fov / real_t(60.0 * 0.017453292519943295);
	real_t phi = u * R_PI * fov_scale;
	real_t theta = clamp((R_PI * real_t(0.5)) - v * (R_PI * real_t(0.5)) * fov_scale, real_t(0.0001), R_PI - real_t(0.0001));
	rvec2 sct = R_SINCOS(theta);
	rvec2 scp = R_SINCOS(phi);
	real_t n1 = sct.x * scp.y;
	real_t n2 = sct.y;
	real_t n3 = sct.x * scp.x;
	real_t len = sqrt(n1 * n1 + n2 * n2 + n3 * n3);
	real_t inv_len = (len > 0.0) ? (1.0 / len) : 1.0;
	return rvec3(n1 * inv_len, n2 * inv_len, n3 * inv_len);
}

rvec3 compute_ray_direction(uint mode, real_t u, real_t v, real_t fov) {
	if (mode == 2u) return compute_fisheye_stereographic_ray(u, v, fov);
	if (mode == 3u) return compute_equirectangular_360_ray(u, v, fov);
	if (mode == 4u) return compute_fisheye_equidistant_ray(u, v, fov);
	if (mode == 5u) return compute_fisheye_orthographic_ray(u, v, fov);
	if (mode == 6u) return compute_panini_cylindrical_ray(u, v, fov);
	if (mode == 7u) return compute_hammer_aitoff_ray(u, v, fov);
	return compute_pinhole_ray(u, v, fov);
}

rvec3 apply_observer_boost(rvec3 n, rvec4 boost) {
	rvec3 b = boost.xyz;
	real_t b2 = dot(b, b);
	if (b2 <= 1.0e-12) return n;
	real_t b_mag = sqrt(min(b2, 0.9999999));
	real_t gamma = 1.0 / sqrt(1.0 - b_mag * b_mag);
	real_t b_dot_n = dot(b, n);
	real_t denom = gamma * (1.0 - b_dot_n);
	if (abs(denom) < 1.0e-12) return n;
	real_t factor = (gamma - 1.0) / b2;
	rvec3 n_prime = (n + (factor * b_dot_n - gamma) * b) / denom;
	real_t len = length(n_prime);
	return (len > 1.0e-12) ? (n_prime / len) : n;
}

#else

ds_vec3 compute_pinhole_ray_ds(vec2 u, vec2 v, vec2 fov) {
	vec2 half_fov = ds_mul(fov, DS_HALF);
	vec2 s;
	vec2 c;
	ds_sincos(half_fov, s, c);
	vec2 tan_half = ds_div(s, ds_max(c, vec2(1e-12, 0.0)));
	return dsv3_norm(dsv3(DS_ONE, ds_mul(v, tan_half), ds_mul(u, tan_half)));
}

ds_vec3 apply_observer_boost_ds(ds_vec3 n, ds_vec3 b) {
	vec2 b2 = dsv3_len2(b);
	if (b2.x <= 1.0e-12) return n;
	vec2 b_mag = ds_sqrt(ds_min(b2, vec2(0.99999999, 0.0)));
	vec2 gamma = ds_div(DS_ONE, ds_sqrt(ds_sub(DS_ONE, ds_mul(b_mag, b_mag))));
	vec2 b_dot_n = dsv3_dot(b, n);
	vec2 denom = ds_mul(gamma, ds_sub(DS_ONE, b_dot_n));
	if (abs(denom.x) < 1.0e-12) return n;
	vec2 factor = ds_div(ds_sub(gamma, DS_ONE), b2);
	ds_vec3 n_prime = dsv3_scale(dsv3_add(n, dsv3_scale(b, ds_sub(ds_mul(factor, b_dot_n), gamma))), ds_div(DS_ONE, denom));
	return dsv3_norm(n_prime);
}

ds_vec3 compute_ray_direction_ds(uint mode, vec2 u, vec2 v, vec2 fov) {
	if (mode == 2u) {
		vec2 max_fov = ds_clamp(ds_mul(fov, vec2(1.6, 0.0)), vec2(0.1, 0.0), vec2(260.0 * 0.0174532925, 0.0));
		vec2 r = ds_sqrt(ds_add(ds_mul(u, u), ds_mul(v, v)));
		if (r.x < 1e-15) return dsv3(DS_ONE, DS_ZERO, DS_ZERO);
		vec2 qf = ds_mul(max_fov, vec2(0.25, 0.0));
		vec2 sq;
		vec2 cq;
		ds_sincos(qf, sq, cq);
		vec2 theta = ds_mul(DS_TWO, ds_atan2(ds_mul(r, sq), cq));
		vec2 st;
		vec2 ct;
		ds_sincos(theta, st, ct);
		vec2 sr = ds_div(st, r);
		return dsv3_norm(dsv3(ct, ds_mul(v, sr), ds_mul(u, sr)));
	}
	if (mode == 3u) {
		vec2 fov_scale = ds_div(fov, vec2(60.0 * 0.0174532925, 0.0));
		vec2 phi = ds_mul(ds_mul(u, DS_PI), fov_scale);
		vec2 theta = ds_clamp(ds_sub(DS_HALF_PI, ds_mul(ds_mul(v, DS_HALF_PI), fov_scale)), vec2(0.0001, 0.0), ds_sub(DS_PI, vec2(0.0001, 0.0)));
		vec2 st;
		vec2 ct;
		ds_sincos(theta, st, ct);
		vec2 sp;
		vec2 cp;
		ds_sincos(phi, sp, cp);
		return dsv3_norm(dsv3(ds_mul(st, cp), ct, ds_mul(st, sp)));
	}
	if (mode == 4u) {
		vec2 r = ds_sqrt(ds_add(ds_mul(u, u), ds_mul(v, v)));
		if (r.x < 1e-15) return dsv3(DS_ONE, DS_ZERO, DS_ZERO);
		vec2 theta = ds_min(ds_mul(r, ds_mul(fov, DS_HALF)), DS_PI);
		vec2 st;
		vec2 ct;
		ds_sincos(theta, st, ct);
		vec2 sr = ds_div(st, r);
		return dsv3_norm(dsv3(ct, ds_mul(v, sr), ds_mul(u, sr)));
	}
	if (mode == 5u) {
		vec2 r = ds_sqrt(ds_add(ds_mul(u, u), ds_mul(v, v)));
		if (r.x < 1e-15) return dsv3(DS_ONE, DS_ZERO, DS_ZERO);
		vec2 hf = ds_clamp(ds_mul(fov, DS_HALF), vec2(0.01, 0.0), ds_mul(DS_PI, vec2(0.499, 0.0)));
		vec2 sin_t = ds_clamp(ds_mul(r, ds_sin(hf)), DS_ZERO, DS_ONE);
		vec2 cos_t = ds_sqrt(ds_max(ds_sub(DS_ONE, ds_mul(sin_t, sin_t)), DS_ZERO));
		vec2 sr = ds_div(sin_t, r);
		return dsv3_norm(dsv3(cos_t, ds_mul(v, sr), ds_mul(u, sr)));
	}
	if (mode == 6u) {
		vec2 hf = ds_mul(fov, DS_HALF);
		vec2 sh;
		vec2 ch;
		ds_sincos(hf, sh, ch);
		vec2 tan_h = ds_div(sh, ds_max(ch, vec2(1e-12, 0.0)));
		vec2 px = ds_mul(u, tan_h);
		vec2 py = ds_mul(v, tan_h);
		vec2 sin_phi = ds_mul(px, DS_HALF);
		vec2 cos_phi = ds_sqrt(ds_max(ds_sub(DS_ONE, ds_mul(sin_phi, sin_phi)), DS_ZERO));
		return dsv3_norm(dsv3(cos_phi, py, sin_phi));
	}
	if (mode == 7u) {
		vec2 zoom = ds_div(vec2(60.0 * 0.0174532925, 0.0), ds_max(fov, vec2(0.01, 0.0)));
		vec2 sqrt2 = ds_sqrt(DS_TWO);
		vec2 x = ds_clamp(ds_mul(ds_mul(u, zoom), sqrt2), ds_neg(sqrt2), sqrt2);
		vec2 half_sqrt2 = ds_mul(sqrt2, DS_HALF);
		vec2 y = ds_clamp(ds_mul(ds_mul(v, zoom), half_sqrt2), ds_neg(half_sqrt2), half_sqrt2);
		vec2 z2 = ds_max(ds_sub(DS_ONE, ds_add(ds_mul(ds_mul(x, x), vec2(0.25, 0.0)), ds_mul(y, y))), vec2(1e-12, 0.0));
		vec2 z = ds_sqrt(z2);
		vec2 phi = ds_mul(DS_TWO, ds_atan2(ds_mul(z, x), ds_mul(DS_TWO, ds_sub(ds_mul(DS_TWO, z2), DS_ONE))));
		vec2 zy_s2 = ds_clamp(ds_mul(ds_mul(z, y), sqrt2), vec2(-1.0, 0.0), DS_ONE);
		vec2 theta = ds_acos(zy_s2);
		vec2 st;
		vec2 ct;
		ds_sincos(theta, st, ct);
		vec2 sp;
		vec2 cp;
		ds_sincos(phi, sp, cp);
		return dsv3_norm(dsv3(ds_mul(st, cp), ct, ds_mul(st, sp)));
	}
	return compute_pinhole_ray_ds(u, v, fov);
}

#endif
