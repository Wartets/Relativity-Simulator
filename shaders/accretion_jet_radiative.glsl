#ifdef RELATIVISTIC_NATIVE_FP64

double disk_cbrt_d(double x) {
	if (x == 0.0) return 0.0;
	float xf = float(x);
	float sign_x = (xf < 0.0) ? -1.0 : 1.0;
	double y = double(sign_x * pow(abs(xf), 1.0 / 3.0));
	for (int iteration = 0; iteration < 2; ++iteration) {
		y -= (y * y * y - x) / (3.0 * y * y);
	}
	return y;
}

double disk_exp_d(double x) {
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

double disk_log_d(double x) {
	if (x <= 0.0) return -1.0e30;
	double y = double(log(float(x)));
	for (int iteration = 0; iteration < 2; ++iteration) {
		double e = disk_exp_d(y);
		y += 2.0 * (x - e) / (x + e);
	}
	return y;
}

double disk_kerr_isco(double mass, double a) {
	double a_star = clamp(a / mass, -0.9999999, 0.9999999);
	double abs_a = abs(a_star);
	double orbit_sign = (a_star >= 0.0) ? -1.0 : 1.0;
	double cbrt_term = disk_cbrt_d(max(1.0 - abs_a * abs_a, 0.0));
	double z1 = 1.0 + cbrt_term * (disk_cbrt_d(1.0 + abs_a) + disk_cbrt_d(1.0 - abs_a));
	double z2 = sqrt(3.0 * abs_a * abs_a + z1 * z1);
	double r_isco_over_m = 3.0 + z2 + orbit_sign * sqrt(max((3.0 - z1) * (3.0 + z1 + 2.0 * z2), 0.0));
	return r_isco_over_m * mass;
}

void disk_orbital_frame(double mass, double spin, double radius, out double omega, out double dilation) {
	double spin_magnitude = abs(spin);
	double sqrt_mass = sqrt(max(mass, 1e-12));
	double sqrt_radius = sqrt(max(radius, 1e-12));
	double radius_pow_1_5 = radius * sqrt_radius;
	double angular = sqrt_mass / (radius_pow_1_5 + spin_magnitude * sqrt_mass);
	double bracket = max(radius_pow_1_5 - 3.0 * mass * sqrt_radius + 2.0 * spin_magnitude * sqrt_mass, 1e-9);
	omega = (spin < 0.0) ? -angular : angular;
	dilation = (radius_pow_1_5 + spin_magnitude * sqrt_mass) / (sqrt(radius_pow_1_5) * sqrt(bracket));
}

double disk_redshift(double mass, double spin, double radius, double angular_momentum_ratio) {
	double omega;
	double dilation;
	disk_orbital_frame(mass, spin, radius, omega, dilation);
	double denominator = dilation * (1.0 - omega * angular_momentum_ratio);
	return (abs(denominator) > 1e-9) ? clamp(1.0 / denominator, 0.05, 4.0) : 1.0;
}

double disk_reduce_angle(double angle) {
	const double two_pi = 6.283185307179586;
	return angle - two_pi * floor(angle / two_pi);
}

double disk_reduce_product_cycles(double rate_cycles_per_unit, double duration, out double cycle_index_wrapped) {
	double product = rate_cycles_per_unit * duration;
	if (isnan(product) || isinf(product)) {
		cycle_index_wrapped = 0.0;
		return 0.0;
	}
	double whole = floor(product);
	double residual = fma(rate_cycles_per_unit, duration, -whole);
	double frac_floor = floor(residual);
	double frac = residual - frac_floor;
	double wrapped_whole = whole - 256.0 * floor(whole / 256.0) + frac_floor;
	if (frac >= 1.0) {
		frac -= 1.0;
		wrapped_whole += 1.0;
	}
	cycle_index_wrapped = wrapped_whole - 256.0 * floor(wrapped_whole / 256.0);
	return frac;
}

void disk_shade_with_base(DiskProfile disk, double mass_in, double spin, double inner_in, double outer_in, double radius_in, double azimuth, double redshift_in, double time, double detail_scale, double base_override, out vec3 radiance, out double opacity) {
	double mass = max(mass_in, 1e-9);
	double radius = max(radius_in, 1e-9);
	double inner = max(inner_in, 1e-9);
	double outer = max(outer_in, inner * 1.0001);

	float u = float(clamp(inner / radius, 1e-4, 1.0));
	float boundary = max(1.0 - disk.zero_torque_strength * sqrt(u), 0.0);
	float base = (base_override >= 0.0) ? float(base_override) : (pow(u, disk.temperature_exponent) * pow(boundary, 0.25) * disk.temperature_normalization);

	float softness = max(disk.edge_softness, 0.05);
	float mass_f = float(mass);
	float envelope = disk_smooth_unit(float(radius - inner) / (0.8 * softness * mass_f)) * disk_smooth_unit(float(outer - radius) / (1.5 * softness * mass_f));

	const double two_pi_d = 6.283185307179586;
	double rotation = double(disk.rotation_speed_scale) * time;
	double omega_r;
	double omega_ref;
	double omega_in_raw;
	double unused_dilation;
	disk_orbital_frame(mass, spin, radius, omega_r, unused_dilation);
	disk_orbital_frame(mass, spin, sqrt(inner * outer), omega_ref, unused_dilation);
	disk_orbital_frame(mass, spin, inner, omega_in_raw, unused_dilation);
	double omega_in = max(abs(omega_in_raw), 1e-12);

	double unused_pattern_cycle;
	double pattern_cycles = disk_reduce_product_cycles(omega_ref / two_pi_d, rotation, unused_pattern_cycle);
	double pattern_phase = disk_reduce_angle(azimuth - pattern_cycles * two_pi_d);

	double shear_period = PI_D / omega_in;
	double shear_omega = omega_r - omega_ref;
	double cycle0;
	double phase0 = disk_reduce_product_cycles(1.0 / shear_period, rotation, cycle0);
	double phase1 = phase0 + 0.5;
	double cycle1 = cycle0;
	if (phase1 >= 1.0) {
		phase1 -= 1.0;
		cycle1 += 1.0;
		if (cycle1 >= 256.0) {
			cycle1 -= 256.0;
		}
	}

	const double golden_angle = 2.39996322972865332;
	double theta0 = disk_reduce_angle(pattern_phase - shear_omega * (phase0 - 0.5) * shear_period + cycle0 * golden_angle);
	double theta1 = disk_reduce_angle(pattern_phase - shear_omega * (phase1 - 0.5) * shear_period + cycle1 * golden_angle);

	float w0 = 0.5 - 0.5 * cos(float(two_pi_d * phase0));
	float w1 = 1.0 - w0;
	float blend_norm = 1.0 / max(sqrt(w0 * w0 + w1 * w1), 1e-5);

	float log_ratio = log(float(max(radius / inner, 1.0)));
	float log_span = max(log(float(max(outer / inner, 1.0001))), 1e-4);
	float radial_coordinate = log_ratio / log_span;

	float ring_wave = 0.5 + 0.5 * cos(TWO_PI_F * disk.ring_frequency * radial_coordinate);
	float ring_sharpness = max(disk.ring_sharpness, 1.0);
	float ring = max(1.0 + disk.ring_amplitude * (pow(ring_wave, ring_sharpness) * sqrt(PI_F * ring_sharpness) - 1.0), 0.0);

	float arms = floor(disk.spiral_arm_count + 0.5);
	float spiral = (arms > 0.5) ? max(1.0 + disk.spiral_amplitude * cos(arms * (float(pattern_phase) - disk.spiral_pitch * log_ratio)), 0.0) : 1.0;

	float shear_cos0 = cos(float(theta0));
	float shear_sin0 = sin(float(theta0));
	float shear_cos1 = cos(float(theta1));
	float shear_sin1 = sin(float(theta1));
	int octaves = clamp(int(disk.turbulence_octaves + 0.5), 1, 6);
	uint seed = uint(max(disk.noise_seed, 0.0));
	float detail = float(clamp(detail_scale, 0.0, 1.0));

	float turbulence = 1.0;
	if (disk.turbulence_amplitude * detail > 1e-6) {
		float turb0 = (w0 > 1e-5) ? disk_fractal_noise(vec3(log_ratio * disk.turbulence_scale * disk.radial_stretch, shear_cos0 * disk.turbulence_scale, shear_sin0 * disk.turbulence_scale), octaves, seed) : 0.0;
		float turb1 = (w1 > 1e-5) ? disk_fractal_noise(vec3(log_ratio * disk.turbulence_scale * disk.radial_stretch, shear_cos1 * disk.turbulence_scale, shear_sin1 * disk.turbulence_scale), octaves, seed) : 0.0;
		float turbulence_noise = (w0 * turb0 + w1 * turb1) * blend_norm;
		turbulence = exp(1.5 * disk.turbulence_amplitude * detail * turbulence_noise);
	}

	float grain = 1.0;
	if (disk.grain_amplitude * detail > 1e-6) {
		float grain0 = (w0 > 1e-5) ? disk_value_noise(vec3(log_ratio * disk.grain_scale * disk.radial_stretch, shear_cos0 * disk.grain_scale, shear_sin0 * disk.grain_scale), seed + 104729u) : 0.0;
		float grain1 = (w1 > 1e-5) ? disk_value_noise(vec3(log_ratio * disk.grain_scale * disk.radial_stretch, shear_cos1 * disk.grain_scale, shear_sin1 * disk.grain_scale), seed + 104729u) : 0.0;
		float grain_noise = (w0 * grain0 + w1 * grain1) * blend_norm;
		grain = max(1.0 + disk.grain_amplitude * detail * grain_noise, 0.0);
	}

	float flux_modulation = clamp(ring * spiral * turbulence * grain, 0.0, 8.0);
	float temperature_span = max(disk.peak_temperature_k - disk.floor_temperature_k, 0.0);
	float local_temperature = (disk.floor_temperature_k + temperature_span * base) * pow(max(flux_modulation, 1e-4), 0.25);
	float redshift = float(max(redshift_in, 1e-3));

	vec3 color = disk_grade_emission(disk, disk_blackbody_rgb(local_temperature * redshift, disk.reference_luminance), disk.brightness * pow(redshift, disk.extra_beaming_exponent) * envelope);

	radiance = color;
	opacity = double(clamp(envelope * 0.95 * disk.opacity_scale * clamp(sqrt(min(flux_modulation, 1.0)), 0.15, 1.0), 0.0, 0.98));
}

void disk_shade(DiskProfile disk, double mass_in, double spin, double inner_in, double outer_in, double radius_in, double azimuth, double redshift_in, double time, double detail_scale, out vec3 radiance, out double opacity) {
	disk_shade_with_base(disk, mass_in, spin, inner_in, outer_in, radius_in, azimuth, redshift_in, time, detail_scale, -1.0, radiance, opacity);
}

double nt_page_thorne_f(double x, double x0, double a_star) {
	if (x < x0) return 0.0;
	double psi = double(acos(float(clamp(a_star, -1.0, 1.0)))) / 3.0;
	double roots[3];
	roots[0] = 2.0 * double(cos(float(psi - 1.0471975511965976)));
	roots[1] = 2.0 * double(cos(float(psi + 1.0471975511965976)));
	roots[2] = -2.0 * double(cos(float(psi)));
	for (int i = 0; i < 3; ++i) {
		for (int iteration = 0; iteration < 3; ++iteration) {
			double slope = 3.0 * roots[i] * roots[i] - 3.0;
			if (abs(slope) > 1e-9) {
				roots[i] -= (roots[i] * roots[i] * roots[i] - 3.0 * roots[i] + 2.0 * a_star) / slope;
			}
		}
	}
	double value = x - x0;
	if (abs(a_star) > 1e-15) {
		value -= 1.5 * a_star * disk_log_d(x / x0);
	}
	for (int i = 0; i < 3; ++i) {
		double xi = roots[i];
		if (i == 1 && abs(xi) <= 1e-12) continue;
		double xj = roots[(i + 1) % 3];
		double xk = roots[(i + 2) % 3];
		double denominator = xi * (xi - xj) * (xi - xk);
		if (abs(denominator) < 1e-30) continue;
		double coefficient = 3.0 * (xi - a_star) * (xi - a_star) / denominator;
		double argument = max((x - xi) / (x0 - xi), 1e-30);
		value -= coefficient * disk_log_d(argument);
	}
	return max(value, 0.0);
}

double nt_base_temperature(double radius, double mass, double spin) {
	double a_star = clamp(spin / mass, -0.999999999, 0.999999999);
	double r_isco = disk_kerr_isco(mass, a_star * mass);
	double x0 = sqrt(r_isco / mass);
	double x = sqrt(radius / mass);
	double f_value = nt_page_thorne_f(x, x0, a_star);
	double denominator = x * (x * x * x + a_star);
	if (denominator <= 1e-24) return 0.0;
	double flux = max(3.0 * mass / (8.0 * PI_D * radius * radius * radius) * (f_value / denominator), 0.0);
	double ratio = flux / max(double(pc.hydro_disk.flux_peak), 1e-300lf);
	return double(pow(float(ratio), 0.25)) * double(pc.hydro_disk.rate_factor);
}

double fm_potential(double radius, double cos_theta, double mass, double spin, double specific_l, double horizon) {
	if (radius <= horizon * 1.0001) return 1.0e30;
	double cos2 = cos_theta * cos_theta;
	double sin2 = max(1.0 - cos2, 1e-30);
	double r2 = radius * radius;
	double a2 = spin * spin;
	double rho2 = r2 + a2 * cos2;
	double delta = r2 - 2.0 * mass * radius + a2;
	double sigma = (r2 + a2) * (r2 + a2) - a2 * delta * sin2;
	double denominator = sigma * sin2 - 4.0 * mass * radius * spin * specific_l * sin2 - specific_l * specific_l * (delta - a2 * sin2);
	if (denominator <= 0.0 || delta <= 0.0) return 1.0e30;
	double u_t_squared = rho2 * delta * sin2 / denominator;
	return 0.5 * double(log(float(max(u_t_squared, 1e-30))));
}

void fm_orbital_frame(double radius, double cos_theta, double potential, double mass, double spin, double specific_l, out double omega, out double dilation) {
	double cos2 = cos_theta * cos_theta;
	double sin2 = max(1.0 - cos2, 1e-30);
	double r2 = radius * radius;
	double a2 = spin * spin;
	double rho2 = r2 + a2 * cos2;
	double delta = r2 - 2.0 * mass * radius + a2;
	double sigma = (r2 + a2) * (r2 + a2) - a2 * delta * sin2;
	double u_t_lower = -double(exp(float(potential)));
	double u_phi_lower = -specific_l * u_t_lower;
	double inverse_tt = -sigma / (rho2 * delta);
	double inverse_tphi = -(2.0 * mass * radius * spin) / (rho2 * delta);
	double inverse_phiphi = (delta - a2 * sin2) / (rho2 * delta * sin2);
	double u_t = inverse_tt * u_t_lower + inverse_tphi * u_phi_lower;
	double u_phi = inverse_tphi * u_t_lower + inverse_phiphi * u_phi_lower;
	dilation = u_t;
	omega = (u_t > 1e-12) ? (u_phi / u_t) : 0.0;
}

void torus_integrate_segment(dvec3 from_pos, dvec3 to_pos, double l_ratio, double mass, double spin, out vec3 radiance, out double opacity, out double redshift_average) {
	radiance = vec3(0.0);
	opacity = 0.0;
	redshift_average = 1.0;
	if ((pc.hydro_disk.flags & 1u) == 0u) return;

	dvec3 delta = to_pos - from_pos;
	double length_sq = dot(delta, delta);
	if (length_sq < 1e-24) return;
	double outer_bound = double(pc.hydro_disk.outer_bound);
	double inner_bound = double(pc.hydro_disk.inner_bound);
	double b = dot(from_pos, delta) / length_sq;
	double c = (dot(from_pos, from_pos) - outer_bound * outer_bound) / length_sq;
	double discriminant = b * b - c;
	if (discriminant <= 0.0) return;
	double root = sqrt(discriminant);
	double t_begin = clamp(-b - root, 0.0, 1.0);
	double t_end = clamp(-b + root, 0.0, 1.0);
	if (t_end <= t_begin) return;

	double clipped_length = sqrt(length_sq) * (t_end - t_begin);
	double density = max(double(pc.hydro_disk.sampling_density), 0.1);
	int sample_count = clamp(int(ceil(clipped_length * density / mass)), 1, 64);
	double step_length = clipped_length / double(sample_count);
	double horizon = mass + sqrt(max(mass * mass - spin * spin, 0.0));
	double specific_l = double(pc.hydro_disk.specific_angular_momentum);
	double potential_inner = double(pc.hydro_disk.potential_inner);
	float kappa = pc.hydro_disk.optical_depth_scale * max(pc.primary_disk.opacity_scale, 0.0);
	float exponent = 1.0 / max(pc.hydro_disk.adiabatic_index - 1.0, 1e-3);
	float enthalpy_span = max(pc.hydro_disk.max_enthalpy - 1.0, 1e-12);
	float depth_per_sample = float(step_length / mass);
	float peak_temperature = pc.primary_disk.peak_temperature_k;
	float floor_temperature = pc.primary_disk.floor_temperature_k;

	float transmittance = 1.0;
	float weight_sum = 0.0;
	float redshift_sum = 0.0;
	vec3 accumulated = vec3(0.0);
	for (int i = 0; i < sample_count; ++i) {
		double t = t_begin + (t_end - t_begin) * ((double(i) + 0.5) / double(sample_count));
		dvec3 sample_pos = from_pos + t * delta;
		double sample_radius = length(sample_pos);
		if (sample_radius < inner_bound || sample_radius > outer_bound) continue;
		double cos_theta = clamp(sample_pos.z / sample_radius, -1.0, 1.0);
		double potential = fm_potential(sample_radius, cos_theta, mass, spin, specific_l, horizon);
		if (potential >= potential_inner) continue;
		float enthalpy = exp(float(potential_inner - potential));
		if (enthalpy <= 1.0) continue;
		float ratio = clamp((enthalpy - 1.0) / enthalpy_span, 0.0, 1.0);
		float optical_depth = kappa * pow(ratio, exponent) * depth_per_sample;
		if (optical_depth < 1e-12) continue;

		double omega;
		double dilation;
		fm_orbital_frame(sample_radius, cos_theta, potential, mass, spin, specific_l, omega, dilation);
		if (dilation <= 1e-12) continue;
		double denominator = dilation * (1.0 - omega * l_ratio);
		float redshift = (abs(denominator) > 1e-9) ? float(clamp(1.0 / denominator, 0.05, 4.0)) : 1.0;

		float step_transmittance = exp(-optical_depth);
		float weight = transmittance * (1.0 - step_transmittance);
		if (weight > 1e-6) {
			float temperature = floor_temperature + (peak_temperature - floor_temperature) * ratio;
			vec3 linear_color = disk_blackbody_rgb_strided(temperature * redshift, pc.primary_disk.reference_luminance, 2);
			accumulated += weight * disk_grade_emission(pc.primary_disk, linear_color, pc.primary_disk.brightness * pow(redshift, pc.primary_disk.extra_beaming_exponent));
		}
		weight_sum += weight;
		redshift_sum += weight * redshift;
		transmittance *= step_transmittance;
		if (transmittance < 0.002) break;
	}

	radiance = accumulated;
	opacity = double(1.0 - transmittance);
	redshift_average = (weight_sum > 1e-30) ? double(redshift_sum / weight_sum) : 1.0;
}

double jet_pow(double base, double exponent) {
	return disk_exp_d(exponent * disk_log_d(max(base, 1.0e-30)));
}

double jet_smooth_unit(double x) {
	double t = clamp(x, 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t);
}

double jet_field_index() {
	if (pc.jet.geometry > 2.5) return 2.0;
	if (pc.jet.geometry > 1.5) return max(double(pc.jet.field_line_index), 0.25);
	return 1.0;
}

void jet_shape(double theta, out double value, out double derivative) {
	double h = theta * 0.25;
	double h2 = h * h;
	double sh = h * (1.0 - h2 * (1.0 / 6.0 - h2 * (1.0 / 120.0 - h2 * (1.0 / 5040.0 - h2 / 362880.0))));
	double ch = 1.0 - h2 * (0.5 - h2 * (1.0 / 24.0 - h2 * (1.0 / 720.0 - h2 / 40320.0)));
	double s2 = 2.0 * sh * ch;
	double c2 = 1.0 - 2.0 * sh * sh;
	double s = 2.0 * s2 * c2;
	double c = 1.0 - 2.0 * s2 * s2;
	if (pc.jet.geometry > 2.5) {
		value = 0.5 * s * s;
		derivative = s * c;
	} else if (pc.jet.geometry > 0.5) {
		double sign = (c > 0.0) ? 1.0 : ((c < 0.0) ? -1.0 : 0.0);
		value = 1.0 - abs(c);
		derivative = s * sign;
	} else {
		value = 1.0 - c;
		derivative = s;
	}
}

double jet_footpoint_angle(double ratio) {
	if (pc.jet.geometry > 2.5) return double(asin(float(sqrt(clamp(2.0 * ratio, 0.0, 1.0)))));
	if (pc.jet.geometry > 0.5) return double(acos(float(clamp(1.0 - ratio, 0.0, 1.0))));
	return double(acos(float(clamp(1.0 - ratio, -1.0, 1.0))));
}

void jet_field_and_frame(double r, double theta, out dvec3 field, out double footpoint, out double omega_field, out double lapse, out double dragging, out double phi_radius) {
	double m = double(pc.jet.mass);
	double a = double(pc.jet.spin);
	double r_h = double(pc.jet.horizon_radius);
	double nu = jet_field_index();
	double norm = jet_pow(r_h, 2.0 - nu);
	double h = theta * 0.25;
	double h2 = h * h;
	double sh = h * (1.0 - h2 * (1.0 / 6.0 - h2 * (1.0 / 120.0 - h2 * (1.0 / 5040.0 - h2 / 362880.0))));
	double ch = 1.0 - h2 * (0.5 - h2 * (1.0 / 24.0 - h2 * (1.0 / 720.0 - h2 / 40320.0)));
	double s2 = 2.0 * sh * ch;
	double c2 = 1.0 - 2.0 * sh * sh;
	double sin_t = max(2.0 * s2 * c2, 1.0e-6);
	double cos_t = 1.0 - 2.0 * s2 * s2;
	double a2 = a * a;
	double r2 = r * r;
	double rho2 = r2 + a2 * cos_t * cos_t;
	double rho = sqrt(rho2);
	double delta = max(r2 - 2.0 * m * r + a2, 1.0e-12);
	double sigma = (r2 + a2) * (r2 + a2) - a2 * delta * sin_t * sin_t;
	phi_radius = sqrt(max(sigma * sin_t * sin_t / rho2, 1.0e-30));
	lapse = max(sqrt(rho2 * delta / sigma), 1.0e-9);
	dragging = 2.0 * m * a * r / sigma;

	double value;
	double derivative;
	jet_shape(theta, value, derivative);
	double r_pow = jet_pow(r, nu);
	double d_theta = norm * r_pow * derivative;
	double d_r = nu * norm * r_pow * value / r;
	double ratio = jet_pow(r / r_h, nu) * value;
	footpoint = jet_footpoint_angle(ratio);
	double foot_sin = double(sin(float(footpoint)));
	double omega_h = double(pc.jet.horizon_angular_velocity);
	if (pc.jet.angular_velocity_law > 0.5) {
		omega_field = double(pc.jet.fixed_angular_velocity) / m;
	} else {
		omega_field = omega_h * double(pc.jet.angular_velocity_fraction) * (1.0 - double(pc.jet.angular_velocity_variation) * foot_sin * foot_sin);
	}
	double foot_value;
	double foot_derivative;
	jet_shape(footpoint, foot_value, foot_derivative);
	double hemisphere = (pc.jet.geometry < 0.5) ? 1.0 : ((cos_t >= 0.0) ? 1.0 : -1.0);
	double horizon_sq = r_h * r_h + a2;
	double znajek = (omega_field - omega_h) * horizon_sq * foot_sin / (horizon_sq - a2 * foot_sin * foot_sin);
	double toroidal = double(pc.jet.toroidal_field_scale) * znajek * norm * jet_pow(r_h, nu) * abs(foot_derivative) * hemisphere;
	double scale = 1.0 / (rho * phi_radius);
	field = dvec3(d_theta * scale, -d_r * sqrt(delta) * scale, toroidal / phi_radius);
}

double jet_emission_weight(double r, double footpoint) {
	double folded = min(footpoint, PI_D - footpoint);
	double inner = double(pc.jet.inner_radius);
	double outer = double(pc.jet.outer_radius);
	double soft = max(double(pc.jet.footpoint_softness), 1.0e-3);
	double radial_in = jet_smooth_unit((r - inner) / max(0.25 * inner, 1.0e-9));
	double radial_out = jet_smooth_unit((outer - r) / max(0.25 * outer, 1.0e-9));
	double angular = 1.0 - jet_smooth_unit((folded - (double(pc.jet.footpoint_edge) - soft)) / (2.0 * soft));
	return radial_in * radial_out * angular;
}

double jet_lorentz_factor(double r) {
	double span = max(double(pc.jet.acceleration_radius), 1.0e-9);
	double x = jet_pow(max(r - double(pc.jet.inner_radius), 0.0) / span, max(double(pc.jet.acceleration_index), 1.0e-3));
	double inner = double(pc.jet.lorentz_inner);
	return inner + (double(pc.jet.lorentz_max) - inner) * x / (1.0 + x);
}

bool jet_plasma_state(double r, double theta, dvec3 photon, out double weight, out double log_electron_density, out double field_tesla, out double cos_pitch, out double doppler) {
	weight = 0.0;
	log_electron_density = -600.0;
	field_tesla = 0.0;
	cos_pitch = 0.0;
	doppler = 1.0;
	if (r < double(pc.jet.inner_radius) || r > double(pc.jet.outer_radius)) return false;
	double theta_c = clamp(theta, 1.0e-4, PI_D - 1.0e-4);
	dvec3 field;
	double footpoint;
	double omega_field;
	double lapse;
	double dragging;
	double phi_radius;
	jet_field_and_frame(r, theta_c, field, footpoint, omega_field, lapse, dragging, phi_radius);
	weight = jet_emission_weight(r, footpoint);
	if (weight <= 1.0e-6) return false;

	double gamma_target = jet_lorentz_factor(r);
	double speed = sqrt(max(1.0 - 1.0 / (gamma_target * gamma_target), 0.0));
	double b_pol = length(field.xy);
	dvec3 pol_dir = (b_pol > 1.0e-12) ? dvec3(field.xy / b_pol, 0.0) : dvec3(1.0, 0.0, 0.0);
	if (pol_dir.x < 0.0) pol_dir = -pol_dir;

	bool relativistic_flow = pc.jet.doppler_enabled > 0.5;
	double rotation = (omega_field - dragging) * phi_radius / lapse;
	double rotation_cap = 0.9 * speed;
	double beta_phi = double(pc.jet.rotation_coupling) * clamp(rotation, -rotation_cap, rotation_cap);
	double beta_pol = sqrt(max(speed * speed - beta_phi * beta_phi, 0.0));
	dvec3 beta = dvec3(beta_pol * pol_dir.x, beta_pol * pol_dir.y, beta_phi);
	if (!relativistic_flow) beta = dvec3(0.0);
	double beta_sq = dot(beta, beta);
	double beta_mag = sqrt(beta_sq);
	double gamma_flow = 1.0 / sqrt(max(1.0 - beta_sq, 1.0e-9));
	dvec3 field_comoving = field / gamma_flow + (gamma_flow / (gamma_flow + 1.0)) * beta * dot(beta, field);
	dvec3 photon_comoving = photon;
	if (beta_mag > 1.0e-9) {
		dvec3 beta_hat = beta / beta_mag;
		double parallel = dot(photon, beta_hat);
		dvec3 perpendicular = photon - parallel * beta_hat;
		double denominator = 1.0 - beta_mag * parallel;
		photon_comoving = ((parallel - beta_mag) / denominator) * beta_hat + (1.0 / (gamma_flow * denominator)) * perpendicular;
	}

	doppler = relativistic_flow ? 1.0 / (gamma_flow * (1.0 - dot(beta, photon))) : 1.0;
	if (pc.jet.redshift_enabled > 0.5) doppler *= lapse;
	doppler = clamp(doppler, 1.0e-3, 1.0e3);

	double field_mag = length(field_comoving);
	if (field_mag <= 1.0e-12) return false;
	cos_pitch = clamp(dot(photon_comoving, field_comoving) / (max(length(photon_comoving), 1.0e-12) * field_mag), -1.0, 1.0);
	field_tesla = field_mag * double(pc.jet.horizon_field_tesla);
	double log_sigma = disk_log_d(max(double(pc.jet.magnetization), 1.0e-30)) + double(pc.jet.magnetization_index) * disk_log_d(max(r / double(pc.jet.horizon_radius), 1.0e-30));
	log_sigma = max(log_sigma, disk_log_d(1.0e-6));
	log_electron_density = disk_log_d(max(double(pc.jet.electron_density_constant), 1.0e-30)) + 2.0 * disk_log_d(max(field_tesla, 1.0e-30)) - log_sigma;
	return true;
}

vec3 jet_polarization_color(float x) {
	return vec3(clamp(2.0 * x, 0.0, 1.0), clamp(1.0 - abs(2.0 * x - 1.0), 0.0, 1.0), clamp(1.0 - 2.0 * x, 0.0, 1.0));
}

bool jet_integrate_segment(dvec3 from_pos, dvec3 to_pos, out vec3 radiance, out double transmittance) {
	radiance = vec3(0.0);
	transmittance = 1.0;
	dvec3 delta = to_pos - from_pos;
	double segment_length = length(delta);
	if (segment_length < 1.0e-12) return false;
	double inner = double(pc.jet.inner_radius);
	double outer = double(pc.jet.outer_radius);
	if (max(length(from_pos), length(to_pos)) < inner) return false;
	double t_closest = clamp(-dot(from_pos, delta) / (segment_length * segment_length), 0.0, 1.0);
	if (length(from_pos + t_closest * delta) > outer) return false;

	double mass = max(double(pc.jet.mass), 1.0e-9);
	int sample_count = clamp(int(ceil(segment_length / mass * double(pc.jet.sampling_density))), 1, max(int(pc.jet.max_samples + 0.5), 1));
	double step_length = segment_length / double(sample_count);
	double step_meters = step_length * double(pc.jet.meters_per_unit);
	double log_step_meters = disk_log_d(max(step_meters, 1.0e-30));
	dvec3 photon = -delta / segment_length;
	double nu_obs = double(pc.jet.observing_frequency_hz);
	double p = double(pc.jet.power_law_index);
	double log_non_thermal = disk_log_d(max(double(pc.jet.non_thermal_fraction), 1.0e-30));
	double log_abs_scale = disk_log_d(max(double(pc.jet.absorption_scale), 1.0e-30));
	double coherence = double(pc.jet.polarization_coherence);
	vec3 tint = vec3(pc.jet.tint_r, pc.jet.tint_g, pc.jet.tint_b);
	uint display = uint(pc.jet.display_mode + 0.5);
	bool any_emission = false;

	for (int i = 0; i < sample_count; ++i) {
		double t = (double(i) + 0.5) / double(sample_count);
		dvec3 pos = from_pos + t * delta;
		double r = length(pos);
		if (r < inner || r > outer) continue;
		double theta = double(acos(float(clamp(pos.z / r, -1.0, 1.0))));
		double rho = length(pos.xy);
		dvec3 e_r = pos / r;
		dvec3 e_phi = (rho > 1.0e-12) ? dvec3(-pos.y / rho, pos.x / rho, 0.0) : dvec3(0.0, 1.0, 0.0);
		dvec3 e_theta = cross(e_phi, e_r);
		dvec3 photon_local = dvec3(dot(photon, e_r), dot(photon, e_theta), dot(photon, e_phi));

		double weight;
		double log_electron_density;
		double field_tesla;
		double cos_pitch;
		double doppler;
		if (!jet_plasma_state(r, theta, photon_local, weight, log_electron_density, field_tesla, cos_pitch, doppler)) continue;

		double nu_emit = nu_obs / doppler;
		double sin_pitch = max(sqrt(max(1.0 - cos_pitch * cos_pitch, 0.0)), 1.0e-4);
		double log_weight = disk_log_d(max(weight, 1.0e-30));
		double log_field_total = disk_log_d(max(field_tesla, 1.0e-30));
		double log_field = disk_log_d(max(field_tesla * sin_pitch, 1.0e-30));
		double log_nu = disk_log_d(nu_emit);
		double log_doppler = disk_log_d(doppler);
		double log_density = log_electron_density + log_weight + log_non_thermal;

		double log_tau = double(pc.jet.log_absorptivity_constant) + log_density + 0.5 * (p + 4.0) * log_field - 0.5 * (p + 4.0) * log_nu + log_abs_scale - log_doppler + log_step_meters;
		double tau = (pc.jet.absorption_scale > 0.0) ? disk_exp_d(min(log_tau, 600.0)) : 0.0;
		double step_transmittance = disk_exp_d(-min(tau, 600.0));
		double effective_scale = (tau < 1.0e-4) ? (1.0 - 0.5 * tau) : ((1.0 - step_transmittance) / tau);
		double log_intensity = double(pc.jet.log_emissivity_constant) - double(pc.jet.log_reference_intensity) + log_density + 0.5 * (p + 1.0) * log_field - 0.5 * (p - 1.0) * log_nu + 2.0 * log_doppler + log_step_meters;
		double step_intensity = disk_exp_d(clamp(log_intensity, -600.0, 600.0)) * effective_scale * double(pc.jet.brightness);

		double depolarization = 1.0;
		if (pc.jet.faraday_constant > 0.0 && pc.jet.faraday_scale > 0.0 && abs(cos_pitch) > 1.0e-30) {
			double log_fd = disk_log_d(double(pc.jet.faraday_constant)) + disk_log_d(double(pc.jet.faraday_scale)) + log_electron_density + log_weight + log_field_total + disk_log_d(abs(cos_pitch)) - 2.0 * log_nu - log_doppler + log_step_meters;
			if (log_fd > 30.0) {
				depolarization = 0.0;
			} else if (log_fd > -10.0) {
				double faraday_depth = disk_exp_d(log_fd);
				depolarization = (faraday_depth > 1.0e-4) ? double(abs(sin(float(faraday_depth)) / float(faraday_depth))) : 1.0;
			}
		}
		double polarization_fraction = clamp(double(pc.jet.polarization_fraction) * depolarization * coherence, 0.0, 1.0);

		vec3 color;
		if (display == 1u) {
			color = tint * float(step_intensity * polarization_fraction);
		} else if (display == 2u) {
			color = jet_polarization_color(float(polarization_fraction)) * float(step_intensity);
		} else {
			color = tint * float(step_intensity);
		}
		radiance += float(transmittance) * color;
		transmittance *= step_transmittance;
		any_emission = true;
	}
	return any_emission;
}

#else

#ifndef RELATIVISTIC_FP32
void disk_orbital_frame_ds(vec2 mass, vec2 spin, vec2 radius, out vec2 omega, out vec2 dilation) {
	vec2 spin_mag = ds_abs(spin);
	vec2 sqrt_m = ds_sqrt(ds_max(mass, vec2(1e-12, 0.0)));
	vec2 sqrt_r = ds_sqrt(ds_max(radius, vec2(1e-12, 0.0)));
	vec2 r15 = ds_mul(radius, sqrt_r);
	vec2 term = ds_add(r15, ds_mul(spin_mag, sqrt_m));
	vec2 angular = ds_div(sqrt_m, term);
	vec2 bracket = ds_max(ds_add(ds_sub(r15, ds_mul(vec2(3.0, 0.0), ds_mul(mass, sqrt_r))), ds_mul(DS_TWO, ds_mul(spin_mag, sqrt_m))), vec2(1e-9, 0.0));
	omega = (spin.x < 0.0) ? ds_neg(angular) : angular;
	dilation = ds_div(term, ds_mul(ds_sqrt(r15), ds_sqrt(bracket)));
}

float disk_redshift_ds(vec2 mass, vec2 spin, vec2 radius, vec2 angular_momentum_ratio) {
	vec2 omega;
	vec2 dilation;
	disk_orbital_frame_ds(mass, spin, radius, omega, dilation);
	vec2 denominator = ds_mul(dilation, ds_sub(DS_ONE, ds_mul(omega, angular_momentum_ratio)));
	return (abs(denominator.x) > 1e-9) ? clamp(1.0 / denominator.x, 0.05, 4.0) : 1.0;
}
#endif

void disk_orbital_frame(float mass, float spin, float radius, out float omega, out float dilation) {
	float spin_mag = abs(spin);
	float sqrt_m = sqrt(max(mass, 1e-12));
	float sqrt_r = sqrt(max(radius, 1e-12));
	float r15 = radius * sqrt_r;
	float term = r15 + spin_mag * sqrt_m;
	float angular = sqrt_m / term;
	float bracket = max(r15 - 3.0 * mass * sqrt_r + 2.0 * spin_mag * sqrt_m, 1e-9);
	omega = (spin < 0.0) ? -angular : angular;
	dilation = term / (sqrt(r15) * sqrt(bracket));
}

float disk_redshift(float mass, float spin, float radius, float angular_momentum_ratio) {
	float omega;
	float dilation;
	disk_orbital_frame(mass, spin, radius, omega, dilation);
	float denominator = dilation * (1.0 - omega * angular_momentum_ratio);
	return (abs(denominator) > 1e-9) ? clamp(1.0 / denominator, 0.05, 4.0) : 1.0;
}

float disk_reduce_angle(float angle) {
	return angle - TWO_PI_F * floor(angle / TWO_PI_F);
}

float disk_reduce_product_cycles(float rate_cycles_per_unit, float duration, out float cycle_index_wrapped) {
	float product = rate_cycles_per_unit * duration;
	if (isnan(product) || isinf(product)) {
		cycle_index_wrapped = 0.0;
		return 0.0;
	}
	float whole = floor(product);
	float residual = fma(rate_cycles_per_unit, duration, -whole);
	float frac_floor = floor(residual);
	float frac = residual - frac_floor;
	float wrapped_whole = whole - 256.0 * floor(whole / 256.0) + frac_floor;
	if (frac >= 1.0) {
		frac -= 1.0;
		wrapped_whole += 1.0;
	}
	cycle_index_wrapped = wrapped_whole - 256.0 * floor(wrapped_whole / 256.0);
	return frac;
}

void disk_shade_with_base(DiskProfile disk, float mass_in, float spin, float inner_in, float outer_in, float radius_in, float azimuth, float redshift_in, float time, float detail_scale, float base_override, out vec3 radiance, out float opacity) {
	float mass = max(mass_in, 1e-9);
	float radius = max(radius_in, 1e-9);
	float inner = max(inner_in, 1e-9);
	float outer = max(outer_in, inner * 1.0001);

	float u = clamp(inner / radius, 1e-4, 1.0);
	float boundary = max(1.0 - disk.zero_torque_strength * sqrt(u), 0.0);
	float base = (base_override >= 0.0) ? base_override : (pow(u, disk.temperature_exponent) * pow(boundary, 0.25) * disk.temperature_normalization);

	float softness = max(disk.edge_softness, 0.05);
	float envelope = disk_smooth_unit((radius - inner) / (0.8 * softness * mass)) * disk_smooth_unit((outer - radius) / (1.5 * softness * mass));

	float rotation = disk.rotation_speed_scale * time;
	float omega_r;
	float omega_ref;
	float omega_in_raw;
	float unused_dil;
	disk_orbital_frame(mass, spin, radius, omega_r, unused_dil);
	disk_orbital_frame(mass, spin, sqrt(inner * outer), omega_ref, unused_dil);
	disk_orbital_frame(mass, spin, inner, omega_in_raw, unused_dil);
	float omega_in = max(abs(omega_in_raw), 1e-12);

	float unused_pattern_cycle;
	float pattern_cycles = disk_reduce_product_cycles(omega_ref / TWO_PI_F, rotation, unused_pattern_cycle);
	float pattern_phase = disk_reduce_angle(azimuth - pattern_cycles * TWO_PI_F);

	float shear_period = PI_F / omega_in;
	float shear_omega = omega_r - omega_ref;
	float cycle0;
	float phase0 = disk_reduce_product_cycles(1.0 / shear_period, rotation, cycle0);
	float phase1 = phase0 + 0.5;
	float cycle1 = cycle0;
	if (phase1 >= 1.0) {
		phase1 -= 1.0;
		cycle1 += 1.0;
		if (cycle1 >= 256.0) {
			cycle1 -= 256.0;
		}
	}

	const float golden_angle = 2.39996322972865332;
	float theta0 = disk_reduce_angle(pattern_phase - shear_omega * (phase0 - 0.5) * shear_period + cycle0 * golden_angle);
	float theta1 = disk_reduce_angle(pattern_phase - shear_omega * (phase1 - 0.5) * shear_period + cycle1 * golden_angle);

	float w0 = 0.5 - 0.5 * cos(TWO_PI_F * phase0);
	float w1 = 1.0 - w0;
	float blend_norm = 1.0 / max(sqrt(w0 * w0 + w1 * w1), 1e-5);

	float log_ratio = log(max(radius / inner, 1.0));
	float log_span = max(log(max(outer / inner, 1.0001)), 1e-4);
	float radial_coordinate = log_ratio / log_span;

	float ring_wave = 0.5 + 0.5 * cos(TWO_PI_F * disk.ring_frequency * radial_coordinate);
	float ring_sharpness = max(disk.ring_sharpness, 1.0);
	float ring = max(1.0 + disk.ring_amplitude * (pow(ring_wave, ring_sharpness) * sqrt(PI_F * ring_sharpness) - 1.0), 0.0);

	float arms = floor(disk.spiral_arm_count + 0.5);
	float spiral = (arms > 0.5) ? max(1.0 + disk.spiral_amplitude * cos(arms * (pattern_phase - disk.spiral_pitch * log_ratio)), 0.0) : 1.0;

	float shear_cos0 = cos(theta0);
	float shear_sin0 = sin(theta0);
	float shear_cos1 = cos(theta1);
	float shear_sin1 = sin(theta1);
	int octaves = clamp(int(disk.turbulence_octaves + 0.5), 1, 6);
	uint seed = uint(max(disk.noise_seed, 0.0));
	float detail = clamp(detail_scale, 0.0, 1.0);

	float turbulence = 1.0;
	if (disk.turbulence_amplitude * detail > 1e-6) {
		float turb0 = (w0 > 1e-5) ? disk_fractal_noise(vec3(log_ratio * disk.turbulence_scale * disk.radial_stretch, shear_cos0 * disk.turbulence_scale, shear_sin0 * disk.turbulence_scale), octaves, seed) : 0.0;
		float turb1 = (w1 > 1e-5) ? disk_fractal_noise(vec3(log_ratio * disk.turbulence_scale * disk.radial_stretch, shear_cos1 * disk.turbulence_scale, shear_sin1 * disk.turbulence_scale), octaves, seed) : 0.0;
		float turbulence_noise = (w0 * turb0 + w1 * turb1) * blend_norm;
		turbulence = exp(1.5 * disk.turbulence_amplitude * detail * turbulence_noise);
	}

	float grain = 1.0;
	if (disk.grain_amplitude * detail > 1e-6) {
		float grain0 = (w0 > 1e-5) ? disk_value_noise(vec3(log_ratio * disk.grain_scale * disk.radial_stretch, shear_cos0 * disk.grain_scale, shear_sin0 * disk.grain_scale), seed + 104729u) : 0.0;
		float grain1 = (w1 > 1e-5) ? disk_value_noise(vec3(log_ratio * disk.grain_scale * disk.radial_stretch, shear_cos1 * disk.grain_scale, shear_sin1 * disk.grain_scale), seed + 104729u) : 0.0;
		float grain_noise = (w0 * grain0 + w1 * grain1) * blend_norm;
		grain = max(1.0 + disk.grain_amplitude * detail * grain_noise, 0.0);
	}

	float flux_modulation = clamp(ring * spiral * turbulence * grain, 0.0, 8.0);
	float temperature_span = max(disk.peak_temperature_k - disk.floor_temperature_k, 0.0);
	float local_temperature = (disk.floor_temperature_k + temperature_span * base) * pow(max(flux_modulation, 1e-4), 0.25);
	float redshift = max(redshift_in, 1e-3);

	radiance = disk_grade_emission(disk, disk_blackbody_rgb(local_temperature * redshift, disk.reference_luminance), disk.brightness * pow(redshift, disk.extra_beaming_exponent) * envelope);
	opacity = clamp(envelope * 0.95 * disk.opacity_scale * clamp(sqrt(min(flux_modulation, 1.0)), 0.15, 1.0), 0.0, 0.98);
}

void disk_shade(DiskProfile disk, float mass_in, float spin, float inner_in, float outer_in, float radius_in, float azimuth, float redshift_in, float time, float detail_scale, out vec3 radiance, out float opacity) {
	disk_shade_with_base(disk, mass_in, spin, inner_in, outer_in, radius_in, azimuth, redshift_in, time, detail_scale, -1.0, radiance, opacity);
}

float disk_kerr_isco_f(float mass, float a) {
	float a_star = clamp(a / mass, -0.999999, 0.999999);
	float abs_a = abs(a_star);
	float orbit_sign = (a_star >= 0.0) ? -1.0 : 1.0;
	float cbrt_term = pow(max(1.0 - abs_a * abs_a, 0.0), 1.0 / 3.0);
	float z1 = 1.0 + cbrt_term * (pow(1.0 + abs_a, 1.0 / 3.0) + pow(1.0 - abs_a, 1.0 / 3.0));
	float z2 = sqrt(3.0 * abs_a * abs_a + z1 * z1);
	return (3.0 + z2 + orbit_sign * sqrt(max((3.0 - z1) * (3.0 + z1 + 2.0 * z2), 0.0))) * mass;
}

float disk_kerr_isco(float mass, float a) {
	return disk_kerr_isco_f(mass, a);
}

float nt_page_thorne_f(float x, float x0, float a_star) {
	if (x < x0) return 0.0;
	float psi = acos(clamp(a_star, -1.0, 1.0)) / 3.0;
	float roots[3];
	roots[0] = 2.0 * cos(psi - 1.0471975511965976);
	roots[1] = 2.0 * cos(psi + 1.0471975511965976);
	roots[2] = -2.0 * cos(psi);
	for (int i = 0; i < 3; ++i) {
		for (int iteration = 0; iteration < 3; ++iteration) {
			float slope = 3.0 * roots[i] * roots[i] - 3.0;
			if (abs(slope) > 1e-7) roots[i] -= (roots[i] * roots[i] * roots[i] - 3.0 * roots[i] + 2.0 * a_star) / slope;
		}
	}
	float value = x - x0;
	if (abs(a_star) > 1e-7) value -= 1.5 * a_star * log(x / x0);
	for (int i = 0; i < 3; ++i) {
		float xi = roots[i];
		if (i == 1 && abs(xi) <= 1e-6) continue;
		float xj = roots[(i + 1) % 3];
		float xk = roots[(i + 2) % 3];
		float denominator = xi * (xi - xj) * (xi - xk);
		if (abs(denominator) < 1e-18) continue;
		float coefficient = 3.0 * (xi - a_star) * (xi - a_star) / denominator;
		value -= coefficient * log(max((x - xi) / (x0 - xi), 1e-20));
	}
	return max(value, 0.0);
}

float nt_base_temperature(float radius, float mass, float spin) {
	float a_star = clamp(spin / mass, -0.99999, 0.99999);
	float r_isco = disk_kerr_isco_f(mass, a_star * mass);
	float x0 = sqrt(r_isco / mass);
	float x = sqrt(radius / mass);
	float f_value = nt_page_thorne_f(x, x0, a_star);
	float denominator = x * (x * x * x + a_star);
	if (denominator <= 1e-18) return 0.0;
	float flux = max(3.0 * mass / (8.0 * PI_F * radius * radius * radius) * (f_value / denominator), 0.0);
	return pow(flux / max(pc.hydro_disk.flux_peak, 1e-30), 0.25) * pc.hydro_disk.rate_factor;
}

float fm_potential(float radius, float cos_theta, float mass, float spin, float specific_l, float horizon) {
	if (radius <= horizon * 1.0001) return 1.0e30;
	float cos2 = cos_theta * cos_theta;
	float sin2 = max(1.0 - cos2, 1e-20);
	float r2 = radius * radius;
	float a2 = spin * spin;
	float rho2 = r2 + a2 * cos2;
	float delta = r2 - 2.0 * mass * radius + a2;
	float sigma = (r2 + a2) * (r2 + a2) - a2 * delta * sin2;
	float denominator = sigma * sin2 - 4.0 * mass * radius * spin * specific_l * sin2 - specific_l * specific_l * (delta - a2 * sin2);
	if (denominator <= 0.0 || delta <= 0.0) return 1.0e30;
	return 0.5 * log(max(rho2 * delta * sin2 / denominator, 1e-30));
}

void fm_orbital_frame(float radius, float cos_theta, float potential, float mass, float spin, float specific_l, out float omega, out float dilation) {
	float cos2 = cos_theta * cos_theta;
	float sin2 = max(1.0 - cos2, 1e-20);
	float r2 = radius * radius;
	float a2 = spin * spin;
	float rho2 = r2 + a2 * cos2;
	float delta = r2 - 2.0 * mass * radius + a2;
	float sigma = (r2 + a2) * (r2 + a2) - a2 * delta * sin2;
	float u_t_lower = -exp(potential);
	float u_phi_lower = -specific_l * u_t_lower;
	float inverse_tt = -sigma / (rho2 * delta);
	float inverse_tphi = -(2.0 * mass * radius * spin) / (rho2 * delta);
	float inverse_phiphi = (delta - a2 * sin2) / (rho2 * delta * sin2);
	float u_t = inverse_tt * u_t_lower + inverse_tphi * u_phi_lower;
	float u_phi = inverse_tphi * u_t_lower + inverse_phiphi * u_phi_lower;
	dilation = u_t;
	omega = (u_t > 1e-12) ? (u_phi / u_t) : 0.0;
}

void torus_integrate_segment(vec3 from_pos, vec3 to_pos, float l_ratio, float mass, float spin, out vec3 radiance, out float opacity, out float redshift_average) {
	radiance = vec3(0.0);
	opacity = 0.0;
	redshift_average = 1.0;
	if ((pc.hydro_disk.flags & 1u) == 0u) return;

	vec3 delta = to_pos - from_pos;
	float length_sq = dot(delta, delta);
	if (length_sq < 1e-20) return;
	float outer_bound = pc.hydro_disk.outer_bound;
	float inner_bound = pc.hydro_disk.inner_bound;
	float b = dot(from_pos, delta) / length_sq;
	float c = (dot(from_pos, from_pos) - outer_bound * outer_bound) / length_sq;
	float discriminant = b * b - c;
	if (discriminant <= 0.0) return;
	float root = sqrt(discriminant);
	float t_begin = clamp(-b - root, 0.0, 1.0);
	float t_end = clamp(-b + root, 0.0, 1.0);
	if (t_end <= t_begin) return;

	float clipped_length = sqrt(length_sq) * (t_end - t_begin);
	float density = max(pc.hydro_disk.sampling_density, 0.1);
	int sample_count = clamp(int(ceil(clipped_length * density / mass)), 1, 64);
	float step_length = clipped_length / float(sample_count);
	float horizon = mass + sqrt(max(mass * mass - spin * spin, 0.0));
	float specific_l = pc.hydro_disk.specific_angular_momentum;
	float potential_inner = pc.hydro_disk.potential_inner;
	float kappa = pc.hydro_disk.optical_depth_scale * max(pc.primary_disk.opacity_scale, 0.0);
	float exponent = 1.0 / max(pc.hydro_disk.adiabatic_index - 1.0, 1e-3);
	float enthalpy_span = max(pc.hydro_disk.max_enthalpy - 1.0, 1e-12);
	float depth_per_sample = step_length / mass;
	float peak_temperature = pc.primary_disk.peak_temperature_k;
	float floor_temperature = pc.primary_disk.floor_temperature_k;

	float transmittance = 1.0;
	float weight_sum = 0.0;
	float redshift_sum = 0.0;
	vec3 accumulated = vec3(0.0);
	for (int i = 0; i < sample_count; ++i) {
		float t = t_begin + (t_end - t_begin) * ((float(i) + 0.5) / float(sample_count));
		vec3 sample_pos = from_pos + t * delta;
		float sample_radius = length(sample_pos);
		if (sample_radius < inner_bound || sample_radius > outer_bound) continue;
		float cos_theta = clamp(sample_pos.z / sample_radius, -1.0, 1.0);
		float potential = fm_potential(sample_radius, cos_theta, mass, spin, specific_l, horizon);
		if (potential >= potential_inner) continue;
		float enthalpy = exp(potential_inner - potential);
		if (enthalpy <= 1.0) continue;
		float ratio = clamp((enthalpy - 1.0) / enthalpy_span, 0.0, 1.0);
		float optical_depth = kappa * pow(ratio, exponent) * depth_per_sample;
		if (optical_depth < 1e-12) continue;
		float omega;
		float dilation;
		fm_orbital_frame(sample_radius, cos_theta, potential, mass, spin, specific_l, omega, dilation);
		if (dilation <= 1e-12) continue;
		float denominator = dilation * (1.0 - omega * l_ratio);
		float redshift = (abs(denominator) > 1e-7) ? clamp(1.0 / denominator, 0.05, 4.0) : 1.0;
		float step_transmittance = exp(-optical_depth);
		float weight = transmittance * (1.0 - step_transmittance);
		if (weight > 1e-6) {
			float temperature = floor_temperature + (peak_temperature - floor_temperature) * ratio;
			accumulated += weight * disk_grade_emission(pc.primary_disk, disk_blackbody_rgb_strided(temperature * redshift, pc.primary_disk.reference_luminance, 2), pc.primary_disk.brightness * pow(redshift, pc.primary_disk.extra_beaming_exponent));
		}
		weight_sum += weight;
		redshift_sum += weight * redshift;
		transmittance *= step_transmittance;
		if (transmittance < 0.002) break;
	}
	radiance = accumulated;
	opacity = 1.0 - transmittance;
	redshift_average = (weight_sum > 1e-30) ? (redshift_sum / weight_sum) : 1.0;
}

#ifndef RELATIVISTIC_FP32
void torus_integrate_segment(ds_vec3 from_ds, ds_vec3 to_ds, float l_ratio, float mass, float spin, out vec3 radiance, out float opacity, out float redshift_average) {
	torus_integrate_segment(dsv3_to_vec3(from_ds), dsv3_to_vec3(to_ds), l_ratio, mass, spin, radiance, opacity, redshift_average);
}
#endif

float jet_smooth_unit(float x) {
	float t = clamp(x, 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t);
}

float jet_field_index() {
	if (pc.jet.geometry > 2.5) return 2.0;
	if (pc.jet.geometry > 1.5) return max(pc.jet.field_line_index, 0.25);
	return 1.0;
}

void jet_shape(float theta, out float value, out float derivative) {
	float s = sin(theta);
	float c = cos(theta);
	if (pc.jet.geometry > 2.5) { value = 0.5 * s * s; derivative = s * c; }
	else if (pc.jet.geometry > 0.5) { value = 1.0 - abs(c); derivative = s * ((c > 0.0) ? 1.0 : ((c < 0.0) ? -1.0 : 0.0)); }
	else { value = 1.0 - c; derivative = s; }
}

float jet_footpoint_angle(float ratio) {
	if (pc.jet.geometry > 2.5) return asin(sqrt(clamp(2.0 * ratio, 0.0, 1.0)));
	if (pc.jet.geometry > 0.5) return acos(clamp(1.0 - ratio, 0.0, 1.0));
	return acos(clamp(1.0 - ratio, -1.0, 1.0));
}

void jet_field_and_frame(float r, float theta, out vec3 field, out float footpoint, out float omega_field, out float lapse, out float dragging, out float phi_radius) {
	float m = pc.jet.mass;
	float a = pc.jet.spin;
	float r_h = pc.jet.horizon_radius;
	float nu = jet_field_index();
	float norm = pow(r_h, 2.0 - nu);
	float sin_t = max(sin(theta), 1e-6);
	float cos_t = cos(theta);
	float a2 = a * a;
	float r2 = r * r;
	float rho2 = r2 + a2 * cos_t * cos_t;
	float rho = sqrt(rho2);
	float delta = max(r2 - 2.0 * m * r + a2, 1e-12);
	float sigma = (r2 + a2) * (r2 + a2) - a2 * delta * sin_t * sin_t;
	phi_radius = sqrt(max(sigma * sin_t * sin_t / rho2, 1e-30));
	lapse = max(sqrt(rho2 * delta / sigma), 1e-9);
	dragging = 2.0 * m * a * r / sigma;
	float value;
	float derivative;
	jet_shape(theta, value, derivative);
	float r_pow = pow(r, nu);
	float d_theta = norm * r_pow * derivative;
	float d_r = nu * norm * r_pow * value / r;
	footpoint = jet_footpoint_angle(pow(r / r_h, nu) * value);
	float foot_sin = sin(footpoint);
	float omega_h = pc.jet.horizon_angular_velocity;
	omega_field = (pc.jet.angular_velocity_law > 0.5) ? (pc.jet.fixed_angular_velocity / m) : (omega_h * pc.jet.angular_velocity_fraction * (1.0 - pc.jet.angular_velocity_variation * foot_sin * foot_sin));
	float fv;
	float fd;
	jet_shape(footpoint, fv, fd);
	float hemisphere = (pc.jet.geometry < 0.5) ? 1.0 : ((cos_t >= 0.0) ? 1.0 : -1.0);
	float horizon_sq = r_h * r_h + a2;
	float znajek = (omega_field - omega_h) * horizon_sq * foot_sin / (horizon_sq - a2 * foot_sin * foot_sin);
	float toroidal = pc.jet.toroidal_field_scale * znajek * norm * pow(r_h, nu) * abs(fd) * hemisphere;
	float scale = 1.0 / (rho * phi_radius);
	field = vec3(d_theta * scale, -d_r * sqrt(delta) * scale, toroidal / phi_radius);
}

bool jet_integrate_segment(vec3 from_pos, vec3 to_pos, out vec3 radiance, out float transmittance) {
	radiance = vec3(0.0);
	transmittance = 1.0;
	vec3 delta = to_pos - from_pos;
	float segment_length = length(delta);
	if (segment_length < 1e-12) return false;
	float inner = pc.jet.inner_radius;
	float outer = pc.jet.outer_radius;
	if (max(length(from_pos), length(to_pos)) < inner) return false;
	float t_closest = clamp(-dot(from_pos, delta) / (segment_length * segment_length), 0.0, 1.0);
	if (length(from_pos + t_closest * delta) > outer) return false;

	float mass = max(pc.jet.mass, 1e-9);
	int sample_count = clamp(int(ceil(segment_length / mass * pc.jet.sampling_density)), 1, max(int(pc.jet.max_samples + 0.5), 1));
	float step_length = segment_length / float(sample_count);
	float step_meters = step_length * pc.jet.meters_per_unit;
	vec3 photon = -delta / segment_length;
	float nu_obs = pc.jet.observing_frequency_hz;
	float p = pc.jet.power_law_index;
		float log_step_meters = log(max(step_meters, 1e-30));
	float log_non_thermal = log(max(pc.jet.non_thermal_fraction, 1e-30));
	float log_abs_scale = log(max(pc.jet.absorption_scale, 1e-30));
	vec3 tint = vec3(pc.jet.tint_r, pc.jet.tint_g, pc.jet.tint_b);
	uint display = uint(pc.jet.display_mode + 0.5);
	bool any_emission = false;

	for (int i = 0; i < sample_count; ++i) {
		vec3 pos = from_pos + ((float(i) + 0.5) / float(sample_count)) * delta;
		float r = length(pos);
		if (r < inner || r > outer) continue;
		float theta = clamp(acos(clamp(pos.z / r, -1.0, 1.0)), 1e-4, PI_F - 1e-4);
		float rho = length(pos.xy);
		vec3 e_r = pos / r;
		vec3 e_phi = (rho > 1e-12) ? vec3(-pos.y / rho, pos.x / rho, 0.0) : vec3(0.0, 1.0, 0.0);
		vec3 e_theta = cross(e_phi, e_r);
		vec3 photon_local = vec3(dot(photon, e_r), dot(photon, e_theta), dot(photon, e_phi));

		vec3 field;
		float footpoint;
		float omega_field;
		float lapse;
		float dragging;
		float phi_radius;
		jet_field_and_frame(r, theta, field, footpoint, omega_field, lapse, dragging, phi_radius);
		float folded = min(footpoint, PI_F - footpoint);
		float soft = max(pc.jet.footpoint_softness, 1e-3);
		float weight = jet_smooth_unit((r - inner) / max(0.25 * inner, 1e-9)) * jet_smooth_unit((outer - r) / max(0.25 * outer, 1e-9)) * (1.0 - jet_smooth_unit((folded - (pc.jet.footpoint_edge - soft)) / (2.0 * soft)));
		if (weight <= 1e-6) continue;

		float x_acc = pow(max(r - inner, 0.0) / max(pc.jet.acceleration_radius, 1e-9), max(pc.jet.acceleration_index, 1e-3));
		float gamma_target = pc.jet.lorentz_inner + (pc.jet.lorentz_max - pc.jet.lorentz_inner) * x_acc / (1.0 + x_acc);
		float speed = sqrt(max(1.0 - 1.0 / (gamma_target * gamma_target), 0.0));
		float b_pol = length(field.xy);
		vec3 pol_dir = (b_pol > 1e-12) ? vec3(field.xy / b_pol, 0.0) : vec3(1.0, 0.0, 0.0);
		if (pol_dir.x < 0.0) pol_dir = -pol_dir;

		bool rel_flow = pc.jet.doppler_enabled > 0.5;
		float rot_cap = 0.9 * speed;
		float beta_phi = pc.jet.rotation_coupling * clamp((omega_field - dragging) * phi_radius / lapse, -rot_cap, rot_cap);
		float beta_pol = sqrt(max(speed * speed - beta_phi * beta_phi, 0.0));
		vec3 beta = rel_flow ? vec3(beta_pol * pol_dir.x, beta_pol * pol_dir.y, beta_phi) : vec3(0.0);
		float beta_sq = dot(beta, beta);
		float beta_mag = sqrt(beta_sq);
		float gamma_flow = 1.0 / sqrt(max(1.0 - beta_sq, 1e-9));
		vec3 field_co = field / gamma_flow + (gamma_flow / (gamma_flow + 1.0)) * beta * dot(beta, field);
		vec3 photon_co = photon_local;
		if (beta_mag > 1e-9) {
			vec3 bh = beta / beta_mag;
			float par = dot(photon_local, bh);
			float denom = 1.0 - beta_mag * par;
			photon_co = ((par - beta_mag) / denom) * bh + (1.0 / (gamma_flow * denom)) * (photon_local - par * bh);
		}
		float doppler = rel_flow ? (1.0 / (gamma_flow * (1.0 - dot(beta, photon_local)))) : 1.0;
		if (pc.jet.redshift_enabled > 0.5) doppler *= lapse;
		doppler = clamp(doppler, 1e-3, 1e3);
		float field_mag = length(field_co);
		if (field_mag <= 1e-12) continue;
		float cos_pitch = clamp(dot(photon_co, field_co) / (max(length(photon_co), 1e-12) * field_mag), -1.0, 1.0);
		float field_tesla = field_mag * pc.jet.horizon_field_tesla;
		float log_sigma = max(log(max(pc.jet.magnetization, 1e-30)) + pc.jet.magnetization_index * log(max(r / pc.jet.horizon_radius, 1e-30)), log(1e-6));
		float log_field_total = log(max(field_tesla, 1e-30));
		float log_edens = log(max(pc.jet.electron_density_constant, 1e-30)) + 2.0 * log_field_total - log_sigma;
		float nu_emit = nu_obs / doppler;
		float sin_pitch = max(sqrt(max(1.0 - cos_pitch * cos_pitch, 0.0)), 1e-4);
		float log_weight = log(max(weight, 1e-30));
		float log_f = log(max(field_tesla * sin_pitch, 1e-30));
		float log_nu = log(nu_emit);
		float log_doppler = log(doppler);
		float log_d = log_edens + log_weight + log_non_thermal;
		float log_tau = pc.jet.log_absorptivity_constant + log_d + 0.5 * (p + 4.0) * log_f - 0.5 * (p + 4.0) * log_nu + log_abs_scale - log_doppler + log_step_meters;
		float tau = (pc.jet.absorption_scale > 0.0) ? exp(clamp(log_tau, -85.0, 85.0)) : 0.0;
		float step_tr = exp(-min(tau, 85.0));
		float eff_scale = (tau < 1e-4) ? (1.0 - 0.5 * tau) : ((1.0 - step_tr) / tau);
		float log_int = pc.jet.log_emissivity_constant - pc.jet.log_reference_intensity + log_d + 0.5 * (p + 1.0) * log_f - 0.5 * (p - 1.0) * log_nu + 2.0 * log_doppler + log_step_meters;
		float step_int = exp(clamp(log_int, -85.0, 85.0)) * eff_scale * pc.jet.brightness;
		float depol = 1.0;
		if (pc.jet.faraday_constant > 0.0 && pc.jet.faraday_scale > 0.0 && abs(cos_pitch) > 1e-30) {
			float log_fd = log(pc.jet.faraday_constant) + log(pc.jet.faraday_scale) + log_edens + log_weight + log_field_total + log(abs(cos_pitch)) - 2.0 * log_nu - log_doppler + log_step_meters;
			if (log_fd > 18.0) {
				depol = 0.0;
			} else if (log_fd > -10.0) {
				float fd = exp(log_fd);
				depol = (fd > 1e-4) ? abs(sin(fd) / fd) : 1.0;
			}
		}
		float pf = clamp(pc.jet.polarization_fraction * depol * pc.jet.polarization_coherence, 0.0, 1.0);
		vec3 col = (display == 1u) ? (tint * step_int * pf) : ((display == 2u) ? vec3(clamp(2.0 * pf, 0.0, 1.0), clamp(1.0 - abs(2.0 * pf - 1.0), 0.0, 1.0), clamp(1.0 - 2.0 * pf, 0.0, 1.0)) * step_int : (tint * step_int));
		radiance += transmittance * col;
		transmittance *= step_tr;
		any_emission = true;
	}
	return any_emission;
}

#ifndef RELATIVISTIC_FP32
bool jet_integrate_segment(ds_vec3 from_ds, ds_vec3 to_ds, out vec3 radiance, out float transmittance) {
	return jet_integrate_segment(dsv3_to_vec3(from_ds), dsv3_to_vec3(to_ds), radiance, transmittance);
}
#endif

#endif
