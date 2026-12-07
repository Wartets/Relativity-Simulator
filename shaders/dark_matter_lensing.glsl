const float DM_SOLITON_B_F = 0.091;

#ifdef RELATIVISTIC_NATIVE_FP64

const double DM_SOLITON_B = 0.091;

double dm_exp_d(double x) {
	double bounded = clamp(x, -700.0, 700.0);
	double k = floor(bounded / 0.6931471805599453 + 0.5);
	double r = bounded - k * 0.6931471805599453;
	double term = 1.0;
	double sum = 1.0;
	for (int n = 1; n <= 14; ++n) {
		term *= r / double(n);
		sum += term;
	}
	return ldexp(sum, int(k));
}

double dm_log_d(double x) {
	if (x <= 0.0) return -1.0e30;
	double y = double(log(float(x)));
	for (int iteration = 0; iteration < 2; ++iteration) {
		double e = dm_exp_d(y);
		y += 2.0 * (x - e) / (x + e);
	}
	return y;
}

double dm_fraction_nfw(double x) {
	if (x < 0.25) {
		double power = x * x;
		double sign_value = 1.0;
		double sum = 0.0;
		for (int k = 2; k <= 20; ++k) {
			sum += sign_value * power * double(k - 1) / double(k);
			power *= x;
			sign_value = -sign_value;
		}
		return sum;
	}
	return double(log(float(1.0 + x))) - x / (1.0 + x);
}

double dm_fraction_burkert(double x) {
	if (x < 0.6) {
		double x4 = x * x * x * x;
		double p3 = x * x * x;
		double p4 = x4;
		double sum = 0.0;
		for (int j = 0; j < 10; ++j) {
			sum += 2.0 * p3 / double(4 * j + 3) - 2.0 * p4 / double(4 * j + 4);
			p3 *= x4;
			p4 *= x4;
		}
		return sum;
	}
	return double(log(float(1.0 + x))) + 0.5 * double(log(float(1.0 + x * x))) - double(atan(float(x)));
}

double dm_fraction_cored_isothermal(double x) {
	if (x < 0.3) {
		double x2 = x * x;
		double power = x2 * x;
		double sign_value = 1.0;
		double sum = 0.0;
		for (int k = 1; k <= 10; ++k) {
			sum += sign_value * power / double(2 * k + 1);
			power *= x2;
			sign_value = -sign_value;
		}
		return sum;
	}
	return x - double(atan(float(x)));
}

double dm_fraction_einasto(double x, double alpha, double lgamma_s) {
	double s = 3.0 / alpha;
	double y = (2.0 / alpha) * double(pow(float(x), float(alpha)));
	if (y < 1e-30) return 0.0;
	if (y > s + 14.0 * sqrt(s) + 40.0) return 1.0;
	double log_prefactor = s * double(log(float(y))) - y - lgamma_s - double(log(float(s)));
	double term = 1.0;
	double sum = 1.0;
	for (int n = 1; n <= 320; ++n) {
		term *= y / (s + double(n));
		sum += term;
		if (term < 1e-14 * sum) break;
	}
	return min(dm_exp_d(log_prefactor) * sum, 1.0);
}

double dm_fraction_moore(double x) {
	double y = x * sqrt(x);
	if (y < 1e-4) return y * (1.0 - 0.5 * y + y * y / 3.0);
	return dm_log_d(1.0 + y);
}

double dm_fraction_beta_model(double x) {
	if (x < 0.15) {
		double x2 = x * x;
		return x * x2 * (1.0 / 3.0 - x2 * (0.3 - x2 * (15.0 / 56.0 - x2 * 35.0 / 144.0)));
	}
	return dm_log_d(x + sqrt(x * x + 1.0)) - x / sqrt(1.0 + x * x);
}

double dm_fraction_soliton(double x) {
	if (x < 0.3) {
		double x2 = x * x;
		return x * x2 * (1.0 / 3.0 - x2 * (8.0 * DM_SOLITON_B / 5.0 - x2 * 36.0 * DM_SOLITON_B * DM_SOLITON_B / 7.0));
	}
	double theta = double(atan(float(sqrt(DM_SOLITON_B) * x)));
	dvec2 sc = precise_sincos(theta);
	double s = sc.x;
	double c = sc.y;
	double c2 = c * c;
	double c_odd = c;
	double current = theta;
	double i12 = 0.0;
	for (int n = 2; n <= 14; n += 2) {
		current = c_odd * s / double(n) + double(n - 1) / double(n) * current;
		if (n == 12) i12 = current;
		c_odd *= c2;
	}
	return (current - i12) / (DM_SOLITON_B * sqrt(DM_SOLITON_B));
}

double dm_enclosed_fraction(uint profile, double x, double shape, double lgamma_s) {
	if (x <= 0.0) return 0.0;
	if (profile == 0u) return dm_fraction_nfw(x);
	if (profile == 1u) {
		double u = x / (1.0 + x);
		return u * u;
	}
	if (profile == 2u) return dm_fraction_burkert(x);
	if (profile == 3u) return dm_fraction_einasto(x, shape, lgamma_s);
	if (profile == 4u) {
		double q = 1.0 + x * x;
		return x * x * x / (q * sqrt(q));
	}
	if (profile == 5u) return dm_fraction_cored_isothermal(x);
	if (profile == 6u) return x;
	if (profile == 7u) return double(pow(float(x / (1.0 + x)), float(3.0 - shape)));
	if (profile == 9u) return x / (1.0 + x);
	if (profile == 10u) return dm_fraction_moore(x);
	if (profile == 11u) return dm_fraction_soliton(x);
	if (profile == 12u) return dm_fraction_beta_model(x);
	return 1.0;
}

double dm_fraction_derivative(uint profile, double x, double shape, double lgamma_s) {
	if (x <= 0.0) return 0.0;
	if (profile == 0u) {
		double u = 1.0 + x;
		return x / (u * u);
	}
	if (profile == 1u) {
		double u = 1.0 + x;
		return 2.0 * x / (u * u * u);
	}
	if (profile == 2u) return 2.0 * x * x / ((1.0 + x) * (1.0 + x * x));
	if (profile == 3u) {
		double s = 3.0 / shape;
		double y = (2.0 / shape) * double(pow(float(x), float(shape)));
		if (y < 1e-30 || y > s + 14.0 * sqrt(s) + 120.0) return 0.0;
		double log_value = (s - 1.0) * double(log(float(y))) - y - lgamma_s;
		return dm_exp_d(log_value) * 2.0 * double(pow(float(x), float(shape - 1.0)));
	}
	if (profile == 4u) {
		double q = 1.0 + x * x;
		return 3.0 * x * x / (q * q * sqrt(q));
	}
	if (profile == 5u) return x * x / (1.0 + x * x);
	if (profile == 6u) return 1.0;
	if (profile == 7u) {
		double k = 3.0 - shape;
		double u = x / (1.0 + x);
		double v = 1.0 + x;
		return k * double(pow(float(u), float(k - 1.0))) / (v * v);
	}
	if (profile == 9u) {
		double v = 1.0 + x;
		return 1.0 / (v * v);
	}
	if (profile == 10u) return 1.5 * sqrt(x) / (1.0 + x * sqrt(x));
	if (profile == 11u) {
		double q = 1.0 + DM_SOLITON_B * x * x;
		double q2 = q * q;
		double q4 = q2 * q2;
		return x * x / (q4 * q4);
	}
	if (profile == 12u) {
		double q = 1.0 + x * x;
		return x * x / (q * sqrt(q));
	}
	return 0.0;
}

dvec3 dm_halo_local(DarkMatterHalo halo, dvec3 position) {
	dvec3 rel = position - dvec3(double(halo.position_x), double(halo.position_y), double(halo.position_z));
	return dvec3(
		rel.x * double(halo.basis[0]) + rel.y * double(halo.basis[1]) + rel.z * double(halo.basis[2]),
		rel.x * double(halo.basis[3]) + rel.y * double(halo.basis[4]) + rel.z * double(halo.basis[5]),
		rel.x * double(halo.basis[6]) + rel.y * double(halo.basis[7]) + rel.z * double(halo.basis[8])
	);
}

double dm_halo_radius(DarkMatterHalo halo, dvec3 local_position) {
	double qy = max(double(halo.axis_ratio_y), 0.05);
	double qz = max(double(halo.axis_ratio_z), 0.05);
	return length(dvec3(local_position.x, local_position.y / qy, local_position.z / qz));
}

dvec3 dm_halo_acceleration(DarkMatterHalo halo, dvec3 position) {
	dvec3 local_position = dm_halo_local(halo, position);
	double m = dm_halo_radius(halo, local_position);
	if (m < 1e-12) return dvec3(0.0);
	double qy = max(double(halo.axis_ratio_y), 0.05);
	double qz = max(double(halo.axis_ratio_z), 0.05);
	double a = max(double(halo.scale_radius), 1e-9);
	double truncation = double(halo.truncation_radius);
	double reach = (truncation > 0.0) ? min(m, truncation) : m;
	double enclosed = double(halo.mass_norm) * dm_enclosed_fraction(halo.profile, reach / a, double(halo.shape), double(halo.shape_aux));
	double softening = double(halo.softening);
	double denominator = m * m + softening * softening;
	double magnitude = enclosed * m / (denominator * sqrt(denominator));
	dvec3 local_acceleration = -magnitude * dvec3(local_position.x, local_position.y / (qy * qy), local_position.z / (qz * qz)) / m;
	dvec3 axis_x = dvec3(double(halo.basis[0]), double(halo.basis[1]), double(halo.basis[2]));
	dvec3 axis_y = dvec3(double(halo.basis[3]), double(halo.basis[4]), double(halo.basis[5]));
	dvec3 axis_z = dvec3(double(halo.basis[6]), double(halo.basis[7]), double(halo.basis[8]));
	return (local_acceleration.x * axis_x + local_acceleration.y * axis_y + local_acceleration.z * axis_z) * double(halo.lens_scale);
}

dvec3 dm_total_acceleration(dvec3 position) {
	dvec3 total = dvec3(0.0);
	uint count = min(pc.dark_matter.halo_count, 64u);
	for (uint i = 0u; i < count; ++i) {
		DarkMatterHalo halo = pc.dark_matter.halos[i];
		if ((halo.flags & 2u) == 0u) continue;
		total += dm_halo_acceleration(halo, position);
	}
	return total;
}

dvec3 dark_matter_kick(dvec3 position, dvec3 velocity, double dt) {
	double speed_sq = dot(velocity, velocity);
	if (speed_sq < 1e-24) return velocity;
	double speed = sqrt(speed_sq);
	dvec3 direction = velocity / speed;
	dvec3 g = dm_total_acceleration(position) * double(pc.dark_matter.lensing_strength);
	dvec3 g_perp = g - dot(g, direction) * direction;
	double angle = 2.0 * length(g_perp) * abs(dt) * speed;
	if (angle < 1e-18) return velocity;
	double limiter = (angle > 0.2) ? (0.2 / angle) : 1.0;
	dvec3 kicked = velocity + dt * 2.0 * speed_sq * limiter * g_perp;
	double kicked_length = length(kicked);
	return (kicked_length > 1e-18) ? kicked * (speed / kicked_length) : velocity;
}

void dark_matter_apply_spherical(dvec3 previous_position, double ray_r, double ray_th, double ray_phi, inout double ray_pr, inout double ray_pth, inout double ray_pphi, double dt) {
	dvec3 current_position = spherical_to_cartesian(ray_r, ray_th, ray_phi);
	dvec2 sincos_th = precise_sincos(ray_th);
	double sin_t = sincos_th.x;
	double cos_t = sincos_th.y;
	float phi_f = float(ray_phi);
	double sin_p = double(sin(phi_f));
	double cos_p = double(cos(phi_f));
	dvec3 velocity = dvec3(
		ray_pr * sin_t * cos_p + ray_r * ray_pth * cos_t * cos_p - ray_r * sin_t * ray_pphi * sin_p,
		ray_pr * sin_t * sin_p + ray_r * ray_pth * cos_t * sin_p + ray_r * sin_t * ray_pphi * cos_p,
		ray_pr * cos_t - ray_r * ray_pth * sin_t
	);
	dvec3 kicked = dark_matter_kick(0.5 * (previous_position + current_position), velocity, dt);
	double safe_sin_t = (abs(sin_t) > 1e-9) ? sin_t : ((sin_t >= 0.0) ? 1e-9 : -1e-9);
	ray_pr = kicked.x * sin_t * cos_p + kicked.y * sin_t * sin_p + kicked.z * cos_t;
	ray_pth = (kicked.x * cos_t * cos_p + kicked.y * cos_t * sin_p - kicked.z * sin_t) / max(ray_r, 1e-9);
	ray_pphi = (-kicked.x * sin_p + kicked.y * cos_p) / max(ray_r * safe_sin_t, 1e-9);
}

double dark_matter_step_limit(dvec3 position) {
	double limit = 1.0e30;
	uint count = min(pc.dark_matter.halo_count, 64u);
	for (uint i = 0u; i < count; ++i) {
		DarkMatterHalo halo = pc.dark_matter.halos[i];
		if ((halo.flags & 6u) == 0u) continue;
		double m = dm_halo_radius(halo, dm_halo_local(halo, position));
		double a = max(double(halo.scale_radius), 1e-9);
		limit = min(limit, max(double(pc.dark_matter.step_fraction) * max(m, 0.5 * a), 1e-4));
	}
	return limit;
}

vec3 dark_matter_emission(dvec3 position, double segment_length) {
	vec3 total = vec3(0.0);
	if ((pc.dark_matter.flags & 2u) == 0u) return total;
	uint count = min(pc.dark_matter.halo_count, 64u);
	uint mode = uint(max(pc.dark_matter.visual_mode, 0.0) + 0.5);
	for (uint i = 0u; i < count; ++i) {
		DarkMatterHalo halo = pc.dark_matter.halos[i];
		if ((halo.flags & 4u) == 0u) continue;
		double m = dm_halo_radius(halo, dm_halo_local(halo, position));
		double truncation = double(halo.truncation_radius);
		double a = max(double(halo.scale_radius), 1e-9);
		double column;
		if (mode == 0u) {
			if (truncation > 0.0 && m > truncation) continue;
			double x = max(m / a, 1e-6);
			double density = dm_fraction_derivative(halo.profile, x, double(halo.shape), double(halo.shape_aux)) / (x * x);
			column = density * segment_length / a;
		} else {
			double reach = (truncation > 0.0) ? min(m, truncation) : m;
			double enclosed = double(halo.mass_norm) * dm_enclosed_fraction(halo.profile, reach / a, double(halo.shape), double(halo.shape_aux));
			double softening = double(halo.softening);
			double denominator = max(m * m + softening * softening, 1e-24);
			double field_strength = enclosed * m / (denominator * sqrt(denominator));
			double norm = max(double(halo.mass_norm), 1e-30);
			double ratio = (mode == 1u) ? (field_strength * a * a / norm) : (field_strength * m * a / norm);
			column = ratio * segment_length / a;
		}
		column = column / (1.0 + column);
		total += vec3(halo.tint_r, halo.tint_g, halo.tint_b) * float(column * double(halo.visual_gain));
	}
	return total * pc.dark_matter.visual_intensity;
}

#else

float dm_fraction_nfw(float x) {
	if (x < 0.25) {
		float power = x * x, sign_v = 1.0, sum = 0.0;
		for (int k = 2; k <= 16; ++k) { sum += sign_v * power * float(k - 1) / float(k); power *= x; sign_v = -sign_v; }
		return sum;
	}
	return log(1.0 + x) - x / (1.0 + x);
}

float dm_fraction_burkert(float x) {
	if (x < 0.6) {
		float x4 = x * x * x * x, p3 = x * x * x, p4 = x4, sum = 0.0;
		for (int j = 0; j < 8; ++j) { sum += 2.0 * p3 / float(4 * j + 3) - 2.0 * p4 / float(4 * j + 4); p3 *= x4; p4 *= x4; }
		return sum;
	}
	return log(1.0 + x) + 0.5 * log(1.0 + x * x) - atan(x);
}

float dm_fraction_cored_isothermal(float x) {
	if (x < 0.3) {
		float x2 = x * x, power = x2 * x, sign_v = 1.0, sum = 0.0;
		for (int k = 1; k <= 8; ++k) { sum += sign_v * power / float(2 * k + 1); power *= x2; sign_v = -sign_v; }
		return sum;
	}
	return x - atan(x);
}

float dm_fraction_einasto(float x, float alpha, float lgamma_s) {
	float s = 3.0 / alpha, y = (2.0 / alpha) * pow(x, alpha);
	if (y < 1e-30) return 0.0;
	if (y > s + 14.0 * sqrt(s) + 40.0) return 1.0;
	float lp = s * log(y) - y - lgamma_s - log(s), term = 1.0, sum = 1.0;
	for (int n = 1; n <= 160; ++n) { term *= y / (s + float(n)); sum += term; if (term < 1e-12 * sum) break; }
	return min(exp(lp) * sum, 1.0);
}

float dm_fraction_soliton(float x) {
	if (x < 0.3) { float x2 = x * x; return x * x2 * (1.0 / 3.0 - x2 * (8.0 * DM_SOLITON_B_F / 5.0 - x2 * 36.0 * DM_SOLITON_B_F * DM_SOLITON_B_F / 7.0)); }
	float theta = atan(sqrt(DM_SOLITON_B_F) * x), s = sin(theta), c = cos(theta), c2 = c * c, c_odd = c, cur = theta, i12 = 0.0;
	for (int n = 2; n <= 14; n += 2) { cur = c_odd * s / float(n) + float(n - 1) / float(n) * cur; if (n == 12) i12 = cur; c_odd *= c2; }
	return (cur - i12) / (DM_SOLITON_B_F * sqrt(DM_SOLITON_B_F));
}

float dm_enclosed_fraction(uint profile, float x, float shape, float lgamma_s) {
	if (x <= 0.0) return 0.0;
	if (profile == 0u) return dm_fraction_nfw(x);
	if (profile == 1u) { float u = x / (1.0 + x); return u * u; }
	if (profile == 2u) return dm_fraction_burkert(x);
	if (profile == 3u) return dm_fraction_einasto(x, shape, lgamma_s);
	if (profile == 4u) { float q = 1.0 + x * x; return x * x * x / (q * sqrt(q)); }
	if (profile == 5u) return dm_fraction_cored_isothermal(x);
	if (profile == 6u) return x;
	if (profile == 7u) return pow(x / (1.0 + x), 3.0 - shape);
	if (profile == 9u) return x / (1.0 + x);
	if (profile == 10u) { float y = x * sqrt(x); return (y < 1e-4) ? y * (1.0 - 0.5 * y + y * y / 3.0) : log(1.0 + y); }
	if (profile == 11u) return dm_fraction_soliton(x);
	if (profile == 12u) return (x < 0.15) ? (x * x * x * (1.0 / 3.0 - x * x * (0.3 - x * x * 15.0 / 56.0))) : (log(x + sqrt(x * x + 1.0)) - x / sqrt(1.0 + x * x));
	return 1.0;
}

float dm_fraction_derivative(uint profile, float x, float shape, float lgamma_s) {
	if (x <= 0.0) return 0.0;
	if (profile == 0u) { float u = 1.0 + x; return x / (u * u); }
	if (profile == 1u) { float u = 1.0 + x; return 2.0 * x / (u * u * u); }
	if (profile == 2u) return 2.0 * x * x / ((1.0 + x) * (1.0 + x * x));
	if (profile == 3u) {
		float s = 3.0 / shape, y = (2.0 / shape) * pow(x, shape);
		if (y < 1e-30 || y > s + 14.0 * sqrt(s) + 80.0) return 0.0;
		return exp((s - 1.0) * log(y) - y - lgamma_s) * 2.0 * pow(x, shape - 1.0);
	}
	if (profile == 4u) { float q = 1.0 + x * x; return 3.0 * x * x / (q * q * sqrt(q)); }
	if (profile == 5u) return x * x / (1.0 + x * x);
	if (profile == 6u) return 1.0;
	if (profile == 7u) { float k = 3.0 - shape, v = 1.0 + x; return k * pow(x / v, k - 1.0) / (v * v); }
	if (profile == 9u) { float v = 1.0 + x; return 1.0 / (v * v); }
	if (profile == 10u) return 1.5 * sqrt(x) / (1.0 + x * sqrt(x));
	if (profile == 11u) { float q = 1.0 + DM_SOLITON_B_F * x * x, q4 = q * q * q * q; return x * x / (q4 * q4); }
	if (profile == 12u) { float q = 1.0 + x * x; return x * x / (q * sqrt(q)); }
	return 0.0;
}

vec3 dm_halo_local(DarkMatterHalo halo, vec3 position) {
	vec3 rel = position - vec3(halo.position_x, halo.position_y, halo.position_z);
	return vec3(
		rel.x * halo.basis[0] + rel.y * halo.basis[1] + rel.z * halo.basis[2],
		rel.x * halo.basis[3] + rel.y * halo.basis[4] + rel.z * halo.basis[5],
		rel.x * halo.basis[6] + rel.y * halo.basis[7] + rel.z * halo.basis[8]
	);
}

float dm_halo_radius(DarkMatterHalo halo, vec3 local_pos) {
	return length(vec3(local_pos.x, local_pos.y / max(halo.axis_ratio_y, 0.05), local_pos.z / max(halo.axis_ratio_z, 0.05)));
}

vec3 dm_total_acceleration(vec3 position) {
	vec3 total = vec3(0.0);
	uint count = min(pc.dark_matter.halo_count, 64u);
	for (uint i = 0u; i < count; ++i) {
		DarkMatterHalo halo = pc.dark_matter.halos[i];
		if ((halo.flags & 2u) == 0u) continue;
		vec3 local_pos = dm_halo_local(halo, position);
		float m = dm_halo_radius(halo, local_pos);
		if (m < 1e-12) continue;
		float qy = max(halo.axis_ratio_y, 0.05), qz = max(halo.axis_ratio_z, 0.05), a = max(halo.scale_radius, 1e-9);
		float reach = (halo.truncation_radius > 0.0) ? min(m, halo.truncation_radius) : m;
		float enclosed = halo.mass_norm * dm_enclosed_fraction(halo.profile, reach / a, halo.shape, halo.shape_aux);
		float denom = m * m + halo.softening * halo.softening;
		float mag = enclosed * m / (denom * sqrt(denom));
		vec3 la = -mag * vec3(local_pos.x, local_pos.y / (qy * qy), local_pos.z / (qz * qz)) / m;
		vec3 ax = vec3(halo.basis[0], halo.basis[1], halo.basis[2]);
		vec3 ay = vec3(halo.basis[3], halo.basis[4], halo.basis[5]);
		vec3 az = vec3(halo.basis[6], halo.basis[7], halo.basis[8]);
		total += (la.x * ax + la.y * ay + la.z * az) * halo.lens_scale;
	}
	return total;
}

vec3 dark_matter_kick(vec3 position, vec3 velocity, float dt) {
	float speed_sq = dot(velocity, velocity);
	if (speed_sq < 1e-24) return velocity;
	float speed = sqrt(speed_sq);
	vec3 direction = velocity / speed;
	vec3 g = dm_total_acceleration(position) * pc.dark_matter.lensing_strength;
	vec3 g_perp = g - dot(g, direction) * direction;
	float angle = 2.0 * length(g_perp) * abs(dt) * speed;
	if (angle < 1e-18) return velocity;
	float limiter = (angle > 0.2) ? (0.2 / angle) : 1.0;
	vec3 kicked = velocity + dt * 2.0 * speed_sq * limiter * g_perp;
	float kicked_len = length(kicked);
	return (kicked_len > 1e-18) ? (kicked * (speed / kicked_len)) : velocity;
}

#ifndef RELATIVISTIC_FP32
ds_vec3 dark_matter_kick_ds(ds_vec3 position, ds_vec3 velocity, vec2 dt) {
	vec3 vel_f = dsv3_to_vec3(velocity);
	float speed_sq = dot(vel_f, vel_f);
	if (speed_sq < 1e-24) return velocity;
	float speed = sqrt(speed_sq);
	vec3 direction = vel_f / speed;
	vec3 g = dm_total_acceleration(dsv3_to_vec3(position)) * pc.dark_matter.lensing_strength;
	vec3 g_perp = g - dot(g, direction) * direction;
	float angle = 2.0 * length(g_perp) * abs(dt.x) * speed;
	if (angle < 1e-18) return velocity;
	float limiter = (angle > 0.2) ? (0.2 / angle) : 1.0;
	ds_vec3 kicked = dsv3_add(velocity, dsv3_scale(dsv3_from_vec3(g_perp), ds_mul(dt, ds_from_f(2.0 * speed_sq * limiter))));
	vec2 k_len = dsv3_len(kicked);
	return (k_len.x > 1e-18) ? dsv3_scale(kicked, ds_div(ds_from_f(speed), k_len)) : velocity;
}

void dark_matter_apply_spherical_ds(ds_vec3 prev_pos, vec2 ray_r, vec2 ray_th, vec2 ray_phi, inout vec2 ray_pr, inout vec2 ray_pth, inout vec2 ray_pphi, vec2 dt) {
	ds_vec3 curr_pos = spherical_to_cartesian_ds(ray_r, ray_th, ray_phi);
	vec2 sin_t, cos_t, sin_p, cos_p;
	ds_sincos(ray_th, sin_t, cos_t);
	ds_sincos(ray_phi, sin_p, cos_p);
	vec2 r_pth = ds_mul(ray_r, ray_pth), r_st_pphi = ds_mul(ds_mul(ray_r, sin_t), ray_pphi);
	ds_vec3 vel = dsv3(
		ds_sub(ds_add(ds_mul(ray_pr, ds_mul(sin_t, cos_p)), ds_mul(r_pth, ds_mul(cos_t, cos_p))), ds_mul(r_st_pphi, sin_p)),
		ds_add(ds_add(ds_mul(ray_pr, ds_mul(sin_t, sin_p)), ds_mul(r_pth, ds_mul(cos_t, sin_p))), ds_mul(r_st_pphi, cos_p)),
		ds_sub(ds_mul(ray_pr, cos_t), ds_mul(r_pth, sin_t))
	);
	ds_vec3 kicked = dark_matter_kick_ds(dsv3_scale(dsv3_add(prev_pos, curr_pos), DS_HALF), vel, dt);
	vec2 safe_st = (abs(sin_t.x) > 1e-9) ? sin_t : vec2(sin_t.x >= 0.0 ? 1e-9 : -1e-9, 0.0);
	ray_pr = ds_add(ds_add(ds_mul(kicked.x, ds_mul(sin_t, cos_p)), ds_mul(kicked.y, ds_mul(sin_t, sin_p))), ds_mul(kicked.z, cos_t));
	ray_pth = ds_div(ds_sub(ds_add(ds_mul(kicked.x, ds_mul(cos_t, cos_p)), ds_mul(kicked.y, ds_mul(cos_t, sin_p))), ds_mul(kicked.z, sin_t)), ds_max(ray_r, vec2(1e-9, 0.0)));
	ray_pphi = ds_div(ds_add(ds_mul(ds_neg(kicked.x), sin_p), ds_mul(kicked.y, cos_p)), ds_max(ds_mul(ray_r, safe_st), vec2(1e-9, 0.0)));
}
#else
void dark_matter_apply_spherical(vec3 previous_position, float ray_r, float ray_th, float ray_phi, inout float ray_pr, inout float ray_pth, inout float ray_pphi, float dt) {
	float sin_t = sin(ray_th);
	float cos_t = cos(ray_th);
	float sin_p = sin(ray_phi);
	float cos_p = cos(ray_phi);
	vec3 current_position = vec3(ray_r * sin_t * cos_p, ray_r * sin_t * sin_p, ray_r * cos_t);
	vec3 velocity = vec3(
		ray_pr * sin_t * cos_p + ray_r * ray_pth * cos_t * cos_p - ray_r * sin_t * ray_pphi * sin_p,
		ray_pr * sin_t * sin_p + ray_r * ray_pth * cos_t * sin_p + ray_r * sin_t * ray_pphi * cos_p,
		ray_pr * cos_t - ray_r * ray_pth * sin_t
	);
	vec3 kicked = dark_matter_kick(0.5 * (previous_position + current_position), velocity, dt);
	float safe_sin_t = (abs(sin_t) > 1e-9) ? sin_t : ((sin_t >= 0.0) ? 1e-9 : -1e-9);
	ray_pr = kicked.x * sin_t * cos_p + kicked.y * sin_t * sin_p + kicked.z * cos_t;
	ray_pth = (kicked.x * cos_t * cos_p + kicked.y * cos_t * sin_p - kicked.z * sin_t) / max(ray_r, 1e-9);
	ray_pphi = (-kicked.x * sin_p + kicked.y * cos_p) / max(ray_r * safe_sin_t, 1e-9);
}
#endif

float dark_matter_step_limit(vec3 position) {
	float limit = 1e30;
	uint count = min(pc.dark_matter.halo_count, 64u);
	for (uint i = 0u; i < count; ++i) {
		DarkMatterHalo halo = pc.dark_matter.halos[i];
		if ((halo.flags & 6u) == 0u) continue;
		float m = dm_halo_radius(halo, dm_halo_local(halo, position));
		limit = min(limit, max(pc.dark_matter.step_fraction * max(m, 0.5 * max(halo.scale_radius, 1e-9)), 1e-4));
	}
	return limit;
}

vec3 dark_matter_emission(vec3 position, float segment_length) {
	vec3 total = vec3(0.0);
	if ((pc.dark_matter.flags & 2u) == 0u) return total;
	uint count = min(pc.dark_matter.halo_count, 64u);
	uint mode = uint(max(pc.dark_matter.visual_mode, 0.0) + 0.5);
	for (uint i = 0u; i < count; ++i) {
		DarkMatterHalo halo = pc.dark_matter.halos[i];
		if ((halo.flags & 4u) == 0u) continue;
		float m = dm_halo_radius(halo, dm_halo_local(halo, position)), a = max(halo.scale_radius, 1e-9), column;
		if (mode == 0u) {
			if (halo.truncation_radius > 0.0 && m > halo.truncation_radius) continue;
			float x = max(m / a, 1e-6);
			column = (dm_fraction_derivative(halo.profile, x, halo.shape, halo.shape_aux) / (x * x)) * segment_length / a;
		} else {
			float reach = (halo.truncation_radius > 0.0) ? min(m, halo.truncation_radius) : m;
			float enclosed = halo.mass_norm * dm_enclosed_fraction(halo.profile, reach / a, halo.shape, halo.shape_aux);
			float denom = max(m * m + halo.softening * halo.softening, 1e-24);
			float field_str = enclosed * m / (denom * sqrt(denom));
			float ratio = (mode == 1u) ? (field_str * a * a / max(halo.mass_norm, 1e-30)) : (field_str * m * a / max(halo.mass_norm, 1e-30));
			column = ratio * segment_length / a;
		}
		total += vec3(halo.tint_r, halo.tint_g, halo.tint_b) * ((column / (1.0 + column)) * halo.visual_gain);
	}
	return total * pc.dark_matter.visual_intensity;
}

#endif
