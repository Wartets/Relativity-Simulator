const vec2 DS_ZERO = vec2(0.0, 0.0);
const vec2 DS_ONE = vec2(1.0, 0.0);
const vec2 DS_TWO = vec2(2.0, 0.0);
const vec2 DS_HALF = vec2(0.5, 0.0);
const vec2 DS_PI = vec2(3.1415927410125732, -8.742277657347586e-8);
const vec2 DS_HALF_PI = vec2(1.5707963705062866, -4.371138828673793e-8);
const vec2 DS_TWO_PI = vec2(6.2831854820251465, -1.7484555314695172e-7);
const vec2 DS_LN2 = vec2(0.6931471824645996, -1.904654299957768e-9);

vec2 ds_quick_two_sum(float a, float b) {
	precise float s = a + b;
	precise float e = b - (s - a);
	return vec2(s, e);
}

vec2 ds_two_sum(float a, float b) {
	precise float s = a + b;
	precise float v = s - a;
	precise float e = (a - (s - v)) + (b - v);
	return vec2(s, e);
}

vec2 ds_two_prod(float a, float b) {
	precise float p = a * b;
	precise float e = fma(a, b, -p);
	return vec2(p, e);
}

vec2 ds_from_f(float a) {
	return vec2(a, 0.0);
}

vec2 ds_from_u64(uvec2 v) {
	if ((v.y & 0x7FFFFFFFu) == 0u && v.x == 0u) return DS_ZERO;
	int exp_val = int((v.y >> 20u) & 0x7FFu) - 1023;
	if (exp_val == 1024) {
		if ((v.y & 0x000FFFFFu) != 0u || v.x != 0u) return vec2(uintBitsToFloat(0x7FC00000u), 0.0);
		return vec2((v.y & 0x80000000u) != 0u ? -3.4e38 : 3.4e38, 0.0);
	}
	int exp32 = exp_val + 127;
	if (exp32 <= 0) return DS_ZERO;
	if (exp32 >= 255) return vec2((v.y & 0x80000000u) != 0u ? -3.4e38 : 3.4e38, 0.0);
	uint sign_bit = v.y & 0x80000000u;
	uint mant_hi = ((v.y & 0x000FFFFFu) << 3u) | (v.x >> 29u);
	float hi_trunc = uintBitsToFloat(sign_bit | (uint(exp32) << 23u) | mant_hi);
	uint mant_lo = v.x & 0x1FFFFFFFu;
	if (mant_lo == 0u || exp_val < -95 || (exp_val == 127 && mant_hi == 0x7FFFFFu)) {
		return vec2(hi_trunc, 0.0);
	}
	float lo_mag = ldexp(float(mant_lo), exp_val - 52);
	float lo_signed = (sign_bit != 0u) ? -lo_mag : lo_mag;
	return ds_quick_two_sum(hi_trunc, lo_signed);
}

float ds_to_f(vec2 a) {
	return a.x + a.y;
}

vec2 ds_neg(vec2 a) {
	return vec2(-a.x, -a.y);
}

vec2 ds_abs(vec2 a) {
	if (a.x < 0.0 || (a.x == 0.0 && a.y < 0.0)) return vec2(-a.x, -a.y);
	return a;
}

vec2 ds_add(vec2 a, vec2 b) {
	vec2 st = ds_two_sum(a.x, b.x);
	vec2 th = ds_two_sum(a.y, b.y);
	precise float c = st.y + th.x;
	vec2 v = ds_two_sum(st.x, c);
	precise float w = v.y + th.y;
	return ds_two_sum(v.x, w);
}

vec2 ds_sub(vec2 a, vec2 b) {
	return ds_add(a, vec2(-b.x, -b.y));
}

vec2 ds_mul(vec2 a, vec2 b) {
	vec2 p = ds_two_prod(a.x, b.x);
	precise float c = fma(a.x, b.y, fma(a.y, b.x, p.y));
	return ds_two_sum(p.x, c);
}

vec2 ds_div(vec2 a, vec2 b) {
	float safe_bx = (abs(b.x) > 1.0e-38) ? b.x : ((b.x >= 0.0) ? 1.0e-38 : -1.0e-38);
	vec2 safe_b = (abs(b.x) > 1.0e-38) ? b : vec2(safe_bx, 0.0);
	float q1 = a.x / safe_bx;
	vec2 r = ds_sub(a, ds_mul(safe_b, vec2(q1, 0.0)));
	float q2 = r.x / safe_bx;
	vec2 r2 = ds_sub(r, ds_mul(safe_b, vec2(q2, 0.0)));
	float q3 = r2.x / safe_bx;
	return ds_add(ds_quick_two_sum(q1, q2), vec2(q3, 0.0));
}

vec2 ds_sqrt(vec2 a) {
	if (a.x <= 0.0) return DS_ZERO;
	float s = sqrt(a.x);
	vec2 s_ds = vec2(s, 0.0);
	vec2 diff = ds_sub(a, ds_mul(s_ds, s_ds));
	float diff_f = diff.x / (2.0 * s);
	return ds_quick_two_sum(s, diff_f);
}

bool ds_lt(vec2 a, vec2 b) {
	return (a.x < b.x) || (a.x == b.x && a.y < b.y);
}

bool ds_le(vec2 a, vec2 b) {
	return (a.x < b.x) || (a.x == b.x && a.y <= b.y);
}

bool ds_gt(vec2 a, vec2 b) {
	return !ds_le(a, b);
}

bool ds_ge(vec2 a, vec2 b) {
	return !ds_lt(a, b);
}

bool ds_eq(vec2 a, vec2 b) {
	return a.x == b.x && a.y == b.y;
}

bool ds_ne(vec2 a, vec2 b) {
	return a.x != b.x || a.y != b.y;
}

vec2 ds_sign(vec2 a) {
	if (a.x > 0.0 || (a.x == 0.0 && a.y > 0.0)) return DS_ONE;
	if (a.x < 0.0 || (a.x == 0.0 && a.y < 0.0)) return vec2(-1.0, 0.0);
	return DS_ZERO;
}

vec2 ds_inversesqrt(vec2 a) {
	return ds_div(DS_ONE, ds_sqrt(a));
}

vec2 ds_min(vec2 a, vec2 b) {
	return ds_lt(a, b) ? a : b;
}

vec2 ds_max(vec2 a, vec2 b) {
	return ds_gt(a, b) ? a : b;
}

vec2 ds_clamp(vec2 v, vec2 lo, vec2 hi) {
	return ds_min(ds_max(v, lo), hi);
}

vec2 ds_mix(vec2 a, vec2 b, vec2 t) {
	return ds_add(a, ds_mul(ds_sub(b, a), t));
}

vec2 ds_smoothstep(vec2 e0, vec2 e1, vec2 x) {
	vec2 denom = ds_max(ds_sub(e1, e0), vec2(1e-30, 0.0));
	vec2 t = ds_clamp(ds_div(ds_sub(x, e0), denom), DS_ZERO, DS_ONE);
	return ds_mul(ds_mul(t, t), ds_sub(vec2(3.0, 0.0), ds_mul(DS_TWO, t)));
}

bool ds_isnan(vec2 a) {
	return isnan(a.x) || isnan(a.y);
}

bool ds_isinf(vec2 a) {
	return isinf(a.x) || isinf(a.y);
}

bool ds_bad(vec2 a) {
	return ds_isnan(a) || ds_isinf(a);
}

bool ds_isfinite(vec2 a) {
	return !ds_bad(a);
}

vec2 ds_floor(vec2 a) {
	float f_hi = floor(a.x);
	if (f_hi == a.x) {
		return ds_two_sum(f_hi, floor(a.y));
	}
	return vec2(f_hi, 0.0);
}

vec2 ds_ceil(vec2 a) {
	vec2 f = ds_floor(a);
	return ds_lt(f, a) ? ds_add(f, DS_ONE) : f;
}

vec2 ds_fract(vec2 a) {
	return ds_sub(a, ds_floor(a));
}

vec2 ds_mod(vec2 a, vec2 b) {
	return ds_sub(a, ds_mul(b, ds_floor(ds_div(a, b))));
}

vec2 ds_exp(vec2 x) {
	if (x.x < -87.5) return DS_ZERO;
	if (x.x > 88.0) return vec2(3.4e38, 0.0);
	float kf = floor(x.x / 0.6931471805599453 + 0.5);
	vec2 r = ds_sub(x, ds_mul(vec2(kf, 0.0), DS_LN2));
	vec2 term = DS_ONE;
	vec2 sum = DS_ONE;
	for (int n = 1; n <= 14; ++n) {
		term = ds_div(ds_mul(term, r), vec2(float(n), 0.0));
		sum = ds_add(sum, term);
	}
	int ki = int(kf);
	return vec2(ldexp(sum.x, ki), ldexp(sum.y, ki));
}

vec2 ds_log(vec2 x) {
	if (x.x <= 0.0) return vec2(-1.0e30, 0.0);
	int e = 0;
	frexp(x.x, e);
	vec2 xn = vec2(ldexp(x.x, -e), ldexp(x.y, -e));
	vec2 y = vec2(log(xn.x), 0.0);
	for (int i = 0; i < 2; ++i) {
		vec2 ev = ds_exp(y);
		y = ds_add(y, ds_div(ds_mul(DS_TWO, ds_sub(xn, ev)), ds_add(xn, ev)));
	}
	return ds_add(y, ds_mul(vec2(float(e), 0.0), DS_LN2));
}

vec2 ds_pow(vec2 base, vec2 exponent) {
	return ds_exp(ds_mul(exponent, ds_log(ds_max(base, vec2(1e-30, 0.0)))));
}

vec2 ds_cbrt(vec2 x) {
	if (x.x == 0.0 && x.y == 0.0) return DS_ZERO;
	float sgn = (x.x < 0.0) ? -1.0 : 1.0;
	vec2 ax = ds_abs(x);
	vec2 y = vec2(sgn * pow(ax.x, 1.0 / 3.0), 0.0);
	for (int i = 0; i < 2; ++i) {
		vec2 y2 = ds_mul(y, y);
		y = ds_sub(y, ds_div(ds_sub(ds_mul(y2, y), x), ds_mul(vec2(3.0, 0.0), y2)));
	}
	return y;
}

void ds_sincos(vec2 theta, out vec2 s_out, out vec2 c_out) {
	if (abs(theta.x) > 1.0e4) {
		theta = ds_sub(theta, ds_mul(DS_TWO_PI, ds_floor(ds_add(ds_div(theta, DS_TWO_PI), DS_HALF))));
	}
	float q1 = floor(theta.x * 0.6366197723675814 + 0.5);
	vec2 r = ds_sub(theta, ds_mul(vec2(q1, 0.0), DS_HALF_PI));
	float q2 = floor(r.x * 0.6366197723675814 + 0.5);
	r = ds_sub(r, ds_mul(vec2(q2, 0.0), DS_HALF_PI));
	int quad = (int(q1) + int(q2)) & 3;
	vec2 r2 = ds_mul(r, r);

	vec2 s = ds_sub(DS_ONE, ds_div(r2, vec2(156.0, 0.0)));
	s = ds_sub(DS_ONE, ds_mul(ds_div(r2, vec2(110.0, 0.0)), s));
	s = ds_sub(DS_ONE, ds_mul(ds_div(r2, vec2(72.0, 0.0)), s));
	s = ds_sub(DS_ONE, ds_mul(ds_div(r2, vec2(42.0, 0.0)), s));
	s = ds_sub(DS_ONE, ds_mul(ds_div(r2, vec2(20.0, 0.0)), s));
	s = ds_sub(DS_ONE, ds_mul(ds_div(r2, vec2(6.0, 0.0)), s));
	s = ds_mul(r, s);

	vec2 c = ds_sub(DS_ONE, ds_div(r2, vec2(182.0, 0.0)));
	c = ds_sub(DS_ONE, ds_mul(ds_div(r2, vec2(132.0, 0.0)), c));
	c = ds_sub(DS_ONE, ds_mul(ds_div(r2, vec2(90.0, 0.0)), c));
	c = ds_sub(DS_ONE, ds_mul(ds_div(r2, vec2(56.0, 0.0)), c));
	c = ds_sub(DS_ONE, ds_mul(ds_div(r2, vec2(30.0, 0.0)), c));
	c = ds_sub(DS_ONE, ds_mul(ds_div(r2, vec2(12.0, 0.0)), c));
	c = ds_sub(DS_ONE, ds_mul(ds_div(r2, DS_TWO), c));

	if (quad == 0) {
		s_out = s; c_out = c;
	} else if (quad == 1) {
		s_out = c; c_out = ds_neg(s);
	} else if (quad == 2) {
		s_out = ds_neg(s); c_out = ds_neg(c);
	} else {
		s_out = ds_neg(c); c_out = s;
	}
}

vec2 ds_sin(vec2 theta) {
	vec2 s;
	vec2 c;
	ds_sincos(theta, s, c);
	return s;
}

vec2 ds_cos(vec2 theta) {
	vec2 s;
	vec2 c;
	ds_sincos(theta, s, c);
	return c;
}

vec2 ds_atan2(vec2 y, vec2 x) {
	vec2 ay = ds_abs(y);
	vec2 ax = ds_abs(x);
	if (!(ax.x + ay.x >= 1e-30)) return DS_ZERO;
	int ex = 0;
	int ey = 0;
	frexp(max(ax.x, 1e-30), ex);
	frexp(max(ay.x, 1e-30), ey);
	int scale_exp = max(ex, ey);
	vec2 xs = vec2(ldexp(x.x, -scale_exp), ldexp(x.y, -scale_exp));
	vec2 ys = vec2(ldexp(y.x, -scale_exp), ldexp(y.y, -scale_exp));
	vec2 angle = vec2(atan(ys.x, xs.x), 0.0);
	for (int i = 0; i < 2; ++i) {
		vec2 s;
		vec2 c;
		ds_sincos(angle, s, c);
		vec2 res = ds_sub(ds_mul(xs, s), ds_mul(ys, c));
		vec2 slope = ds_add(ds_mul(xs, c), ds_mul(ys, s));
		if (abs(slope.x) > 1e-30) {
			angle = ds_sub(angle, ds_div(res, slope));
		}
	}
	return angle;
}

vec2 ds_acos(vec2 x) {
	vec2 xc = ds_clamp(x, vec2(-1.0, 0.0), DS_ONE);
	return ds_atan2(ds_sqrt(ds_max(ds_sub(DS_ONE, ds_mul(xc, xc)), DS_ZERO)), xc);
}

vec2 ds_asin(vec2 x) {
	vec2 xc = ds_clamp(x, vec2(-1.0, 0.0), DS_ONE);
	return ds_atan2(xc, ds_sqrt(ds_max(ds_sub(DS_ONE, ds_mul(xc, xc)), DS_ZERO)));
}

vec2 ds_tan(vec2 x) {
	vec2 s;
	vec2 c;
	ds_sincos(x, s, c);
	vec2 safe_c = (abs(c.x) > 1e-30) ? c : vec2(c.x >= 0.0 ? 1e-30 : -1e-30, 0.0);
	return ds_div(s, safe_c);
}

vec2 ds_tanh(vec2 x) {
	if (x.x > 40.0) return DS_ONE;
	if (x.x < -40.0) return vec2(-1.0, 0.0);
	if (abs(x.x) < 0.02) {
		vec2 x2 = ds_mul(x, x);
		vec2 c1 = ds_div(DS_ONE, vec2(3.0, 0.0));
		vec2 c2 = ds_div(DS_TWO, vec2(15.0, 0.0));
		vec2 c3 = ds_div(vec2(17.0, 0.0), vec2(315.0, 0.0));
		vec2 poly = ds_sub(c2, ds_mul(x2, c3));
		poly = ds_sub(c1, ds_mul(x2, poly));
		poly = ds_sub(DS_ONE, ds_mul(x2, poly));
		return ds_mul(x, poly);
	}
	vec2 e2 = ds_exp(ds_mul(DS_TWO, x));
	return ds_sub(DS_ONE, ds_div(DS_TWO, ds_add(e2, DS_ONE)));
}

struct ds_vec2 {
	vec2 x;
	vec2 y;
};

struct ds_vec3 {
	vec2 x;
	vec2 y;
	vec2 z;
};

struct ds_vec4 {
	vec2 x;
	vec2 y;
	vec2 z;
	vec2 w;
};

ds_vec2 dsv2(vec2 x, vec2 y) {
	ds_vec2 r;
	r.x = x; r.y = y;
	return r;
}

ds_vec2 dsv2_zero() {
	return dsv2(DS_ZERO, DS_ZERO);
}

ds_vec2 dsv2_from_vec2(vec2 v) {
	return dsv2(ds_from_f(v.x), ds_from_f(v.y));
}

vec2 dsv2_to_vec2(ds_vec2 v) {
	return vec2(ds_to_f(v.x), ds_to_f(v.y));
}

ds_vec2 ds_sincos_pair(vec2 theta) {
	vec2 s;
	vec2 c;
	ds_sincos(theta, s, c);
	return dsv2(s, c);
}

ds_vec2 dsv2_add(ds_vec2 a, ds_vec2 b) {
	return dsv2(ds_add(a.x, b.x), ds_add(a.y, b.y));
}

ds_vec2 dsv2_sub(ds_vec2 a, ds_vec2 b) {
	return dsv2(ds_sub(a.x, b.x), ds_sub(a.y, b.y));
}

ds_vec2 dsv2_neg(ds_vec2 a) {
	return dsv2(ds_neg(a.x), ds_neg(a.y));
}

ds_vec2 dsv2_scale(ds_vec2 a, vec2 s) {
	return dsv2(ds_mul(a.x, s), ds_mul(a.y, s));
}

ds_vec2 dsv2_div(ds_vec2 a, vec2 s) {
	return dsv2(ds_div(a.x, s), ds_div(a.y, s));
}

ds_vec2 dsv2_mul_comp(ds_vec2 a, ds_vec2 b) {
	return dsv2(ds_mul(a.x, b.x), ds_mul(a.y, b.y));
}

ds_vec2 dsv2_div_comp(ds_vec2 a, ds_vec2 b) {
	return dsv2(ds_div(a.x, b.x), ds_div(a.y, b.y));
}

ds_vec2 dsv2_abs(ds_vec2 a) {
	return dsv2(ds_abs(a.x), ds_abs(a.y));
}

ds_vec2 dsv2_min(ds_vec2 a, ds_vec2 b) {
	return dsv2(ds_min(a.x, b.x), ds_min(a.y, b.y));
}

ds_vec2 dsv2_max(ds_vec2 a, ds_vec2 b) {
	return dsv2(ds_max(a.x, b.x), ds_max(a.y, b.y));
}

ds_vec2 dsv2_clamp(ds_vec2 v, ds_vec2 lo, ds_vec2 hi) {
	return dsv2(ds_clamp(v.x, lo.x, hi.x), ds_clamp(v.y, lo.y, hi.y));
}

ds_vec2 dsv2_mix(ds_vec2 a, ds_vec2 b, vec2 t) {
	return dsv2(ds_mix(a.x, b.x, t), ds_mix(a.y, b.y, t));
}

ds_vec2 dsv2_mix(ds_vec2 a, ds_vec2 b, ds_vec2 t) {
	return dsv2(ds_mix(a.x, b.x, t.x), ds_mix(a.y, b.y, t.y));
}

vec2 dsv2_dot(ds_vec2 a, ds_vec2 b) {
	return ds_add(ds_mul(a.x, b.x), ds_mul(a.y, b.y));
}

vec2 dsv2_len2(ds_vec2 a) {
	return dsv2_dot(a, a);
}

vec2 dsv2_len(ds_vec2 a) {
	return ds_sqrt(dsv2_len2(a));
}

ds_vec2 dsv2_norm(ds_vec2 a) {
	vec2 l = dsv2_len(a);
	if (l.x <= 1e-30) return dsv2(DS_ONE, DS_ZERO);
	return dsv2_scale(a, ds_div(DS_ONE, l));
}

bool dsv2_isnan(ds_vec2 a) {
	return ds_isnan(a.x) || ds_isnan(a.y);
}

bool dsv2_isinf(ds_vec2 a) {
	return ds_isinf(a.x) || ds_isinf(a.y);
}

bool dsv2_bad(ds_vec2 a) {
	return dsv2_isnan(a) || dsv2_isinf(a);
}

ds_vec3 dsv3(vec2 x, vec2 y, vec2 z) {
	ds_vec3 r;
	r.x = x; r.y = y; r.z = z;
	return r;
}

ds_vec3 dsv3_zero() {
	return dsv3(DS_ZERO, DS_ZERO, DS_ZERO);
}

ds_vec3 dsv3_from_vec3(vec3 v) {
	return dsv3(ds_from_f(v.x), ds_from_f(v.y), ds_from_f(v.z));
}

vec3 dsv3_to_vec3(ds_vec3 v) {
	return vec3(ds_to_f(v.x), ds_to_f(v.y), ds_to_f(v.z));
}

ds_vec3 dsv3_add(ds_vec3 a, ds_vec3 b) {
	return dsv3(ds_add(a.x, b.x), ds_add(a.y, b.y), ds_add(a.z, b.z));
}

ds_vec3 dsv3_sub(ds_vec3 a, ds_vec3 b) {
	return dsv3(ds_sub(a.x, b.x), ds_sub(a.y, b.y), ds_sub(a.z, b.z));
}

ds_vec3 dsv3_neg(ds_vec3 a) {
	return dsv3(ds_neg(a.x), ds_neg(a.y), ds_neg(a.z));
}

ds_vec3 dsv3_scale(ds_vec3 a, vec2 s) {
	return dsv3(ds_mul(a.x, s), ds_mul(a.y, s), ds_mul(a.z, s));
}

vec2 dsv3_dot(ds_vec3 a, ds_vec3 b) {
	return ds_add(ds_add(ds_mul(a.x, b.x), ds_mul(a.y, b.y)), ds_mul(a.z, b.z));
}

ds_vec3 dsv3_cross(ds_vec3 a, ds_vec3 b) {
	return dsv3(
		ds_sub(ds_mul(a.y, b.z), ds_mul(a.z, b.y)),
		ds_sub(ds_mul(a.z, b.x), ds_mul(a.x, b.z)),
		ds_sub(ds_mul(a.x, b.y), ds_mul(a.y, b.x))
	);
}

vec2 dsv3_len2(ds_vec3 a) {
	return dsv3_dot(a, a);
}

vec2 dsv3_len(ds_vec3 a) {
	return ds_sqrt(dsv3_len2(a));
}

ds_vec3 dsv3_norm(ds_vec3 a) {
	vec2 l = dsv3_len(a);
	if (l.x <= 1e-30) return dsv3(DS_ONE, DS_ZERO, DS_ZERO);
	vec2 inv = ds_div(DS_ONE, l);
	return dsv3_scale(a, inv);
}

ds_vec3 dsv3_div(ds_vec3 a, vec2 s) {
	return dsv3(ds_div(a.x, s), ds_div(a.y, s), ds_div(a.z, s));
}

ds_vec3 dsv3_mul_comp(ds_vec3 a, ds_vec3 b) {
	return dsv3(ds_mul(a.x, b.x), ds_mul(a.y, b.y), ds_mul(a.z, b.z));
}

ds_vec3 dsv3_div_comp(ds_vec3 a, ds_vec3 b) {
	return dsv3(ds_div(a.x, b.x), ds_div(a.y, b.y), ds_div(a.z, b.z));
}

ds_vec3 dsv3_abs(ds_vec3 a) {
	return dsv3(ds_abs(a.x), ds_abs(a.y), ds_abs(a.z));
}

ds_vec3 dsv3_min(ds_vec3 a, ds_vec3 b) {
	return dsv3(ds_min(a.x, b.x), ds_min(a.y, b.y), ds_min(a.z, b.z));
}

ds_vec3 dsv3_max(ds_vec3 a, ds_vec3 b) {
	return dsv3(ds_max(a.x, b.x), ds_max(a.y, b.y), ds_max(a.z, b.z));
}

ds_vec3 dsv3_clamp(ds_vec3 v, ds_vec3 lo, ds_vec3 hi) {
	return dsv3(ds_clamp(v.x, lo.x, hi.x), ds_clamp(v.y, lo.y, hi.y), ds_clamp(v.z, lo.z, hi.z));
}

ds_vec3 dsv3_mix(ds_vec3 a, ds_vec3 b, vec2 t) {
	return dsv3(ds_mix(a.x, b.x, t), ds_mix(a.y, b.y, t), ds_mix(a.z, b.z, t));
}

ds_vec3 dsv3_mix(ds_vec3 a, ds_vec3 b, ds_vec3 t) {
	return dsv3(ds_mix(a.x, b.x, t.x), ds_mix(a.y, b.y, t.y), ds_mix(a.z, b.z, t.z));
}

bool dsv3_isnan(ds_vec3 a) {
	return ds_isnan(a.x) || ds_isnan(a.y) || ds_isnan(a.z);
}

bool dsv3_isinf(ds_vec3 a) {
	return ds_isinf(a.x) || ds_isinf(a.y) || ds_isinf(a.z);
}

bool dsv3_bad(ds_vec3 a) {
	return dsv3_isnan(a) || dsv3_isinf(a);
}

ds_vec4 dsv4(vec2 x, vec2 y, vec2 z, vec2 w) {
	ds_vec4 r;
	r.x = x; r.y = y; r.z = z; r.w = w;
	return r;
}

ds_vec4 dsv4_add(ds_vec4 a, ds_vec4 b) {
	return dsv4(ds_add(a.x, b.x), ds_add(a.y, b.y), ds_add(a.z, b.z), ds_add(a.w, b.w));
}

ds_vec4 dsv4_sub(ds_vec4 a, ds_vec4 b) {
	return dsv4(ds_sub(a.x, b.x), ds_sub(a.y, b.y), ds_sub(a.z, b.z), ds_sub(a.w, b.w));
}

ds_vec4 dsv4_scale(ds_vec4 a, vec2 s) {
	return dsv4(ds_mul(a.x, s), ds_mul(a.y, s), ds_mul(a.z, s), ds_mul(a.w, s));
}

ds_vec4 dsv4_zero() {
	return dsv4(DS_ZERO, DS_ZERO, DS_ZERO, DS_ZERO);
}

ds_vec4 dsv4_from_vec4(vec4 v) {
	return dsv4(ds_from_f(v.x), ds_from_f(v.y), ds_from_f(v.z), ds_from_f(v.w));
}

vec4 dsv4_to_vec4(ds_vec4 v) {
	return vec4(ds_to_f(v.x), ds_to_f(v.y), ds_to_f(v.z), ds_to_f(v.w));
}

ds_vec4 dsv4_neg(ds_vec4 a) {
	return dsv4(ds_neg(a.x), ds_neg(a.y), ds_neg(a.z), ds_neg(a.w));
}

ds_vec4 dsv4_div(ds_vec4 a, vec2 s) {
	return dsv4(ds_div(a.x, s), ds_div(a.y, s), ds_div(a.z, s), ds_div(a.w, s));
}

ds_vec4 dsv4_mul_comp(ds_vec4 a, ds_vec4 b) {
	return dsv4(ds_mul(a.x, b.x), ds_mul(a.y, b.y), ds_mul(a.z, b.z), ds_mul(a.w, b.w));
}

ds_vec4 dsv4_div_comp(ds_vec4 a, ds_vec4 b) {
	return dsv4(ds_div(a.x, b.x), ds_div(a.y, b.y), ds_div(a.z, b.z), ds_div(a.w, b.w));
}

ds_vec4 dsv4_abs(ds_vec4 a) {
	return dsv4(ds_abs(a.x), ds_abs(a.y), ds_abs(a.z), ds_abs(a.w));
}

ds_vec4 dsv4_min(ds_vec4 a, ds_vec4 b) {
	return dsv4(ds_min(a.x, b.x), ds_min(a.y, b.y), ds_min(a.z, b.z), ds_min(a.w, b.w));
}

ds_vec4 dsv4_max(ds_vec4 a, ds_vec4 b) {
	return dsv4(ds_max(a.x, b.x), ds_max(a.y, b.y), ds_max(a.z, b.z), ds_max(a.w, b.w));
}

ds_vec4 dsv4_clamp(ds_vec4 v, ds_vec4 lo, ds_vec4 hi) {
	return dsv4(ds_clamp(v.x, lo.x, hi.x), ds_clamp(v.y, lo.y, hi.y), ds_clamp(v.z, lo.z, hi.z), ds_clamp(v.w, lo.w, hi.w));
}

ds_vec4 dsv4_mix(ds_vec4 a, ds_vec4 b, vec2 t) {
	return dsv4(ds_mix(a.x, b.x, t), ds_mix(a.y, b.y, t), ds_mix(a.z, b.z, t), ds_mix(a.w, b.w, t));
}

ds_vec4 dsv4_mix(ds_vec4 a, ds_vec4 b, ds_vec4 t) {
	return dsv4(ds_mix(a.x, b.x, t.x), ds_mix(a.y, b.y, t.y), ds_mix(a.z, b.z, t.z), ds_mix(a.w, b.w, t.w));
}

vec2 dsv4_dot(ds_vec4 a, ds_vec4 b) {
	return ds_add(ds_add(ds_mul(a.x, b.x), ds_mul(a.y, b.y)), ds_add(ds_mul(a.z, b.z), ds_mul(a.w, b.w)));
}

vec2 dsv4_len2(ds_vec4 a) {
	return dsv4_dot(a, a);
}

vec2 dsv4_len(ds_vec4 a) {
	return ds_sqrt(dsv4_len2(a));
}

ds_vec4 dsv4_norm(ds_vec4 a) {
	vec2 l = dsv4_len(a);
	if (l.x <= 1e-30) return dsv4(DS_ONE, DS_ZERO, DS_ZERO, DS_ZERO);
	return dsv4_scale(a, ds_div(DS_ONE, l));
}

bool dsv4_isnan(ds_vec4 a) {
	return ds_isnan(a.x) || ds_isnan(a.y) || ds_isnan(a.z) || ds_isnan(a.w);
}

bool dsv4_isinf(ds_vec4 a) {
	return ds_isinf(a.x) || ds_isinf(a.y) || ds_isinf(a.z) || ds_isinf(a.w);
}

bool dsv4_bad(ds_vec4 a) {
	return dsv4_isnan(a) || dsv4_isinf(a);
}

ds_vec3 spherical_to_cartesian_ds(vec2 r, vec2 theta, vec2 phi) {
	vec2 st;
	vec2 ct;
	ds_sincos(theta, st, ct);
	vec2 sp;
	vec2 cp;
	ds_sincos(phi, sp, cp);
	vec2 r_st = ds_mul(r, st);
	return dsv3(ds_mul(r_st, cp), ds_mul(r_st, sp), ds_mul(r, ct));
}
