vec3 apply_tonemapping(vec3 linear_color, uint mode, float exposure_ev) {
	vec3 col = max(linear_color * exp2(exposure_ev), vec3(0.0));
	if (mode == 1u) {
		col = clamp((col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14), 0.0, 1.0);
	} else if (mode == 2u) {
		float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
		if (lum > 0.0) {
			float mapped_lum = log(1.0 + lum * 100.0) * 0.108572457;
			col = clamp(col * clamp(mapped_lum / lum, 0.0, 1.0), 0.0, 1.0);
		} else {
			col = vec3(0.0);
		}
	} else if (mode == 3u) {
		col = (col * (1.0 + col * 0.04)) / (1.0 + col);
	} else {
		col = clamp(col, 0.0, 1.0);
	}
	vec3 lo = 12.92 * col;
	vec3 hi = 1.055 * pow(col, vec3(1.0 / 2.4)) - 0.055;
	return mix(hi, lo, lessThanEqual(col, vec3(0.0031308)));
}

vec3 apply_hue_saturation(vec3 rgb, float hue_shift_rad, float saturation) {
	if (hue_shift_rad == 0.0 && saturation == 1.0) return rgb;
	float r = rgb.r, g = rgb.g, b = rgb.b;
	float max_c = max(r, max(g, b));
	float min_c = min(r, min(g, b));
	float delta = max_c - min_c;
	float h = 0.0;
	if (delta > 1e-8) {
		if (max_c == r) h = mod((g - b) / delta, 6.0);
		else if (max_c == g) h = (b - r) / delta + 2.0;
		else h = (r - g) / delta + 4.0;
		h *= 60.0;
		if (h < 0.0) h += 360.0;
	}
	float s_val = (max_c > 1e-8) ? (delta / max_c) : 0.0;
	float v_val = max_c;
	h += hue_shift_rad * (180.0 / PI_F);
	h = mod(h, 360.0);
	if (h < 0.0) h += 360.0;
	float s_new = clamp(s_val * saturation, 0.0, 1.0);
	float c_val = v_val * s_new;
	float x_val = c_val * (1.0 - abs(mod(h / 60.0, 2.0) - 1.0));
	float m_val = v_val - c_val;
	float r2 = 0.0, g2 = 0.0, b2 = 0.0;
	if (h < 60.0) { r2 = c_val; g2 = x_val; }
	else if (h < 120.0) { r2 = x_val; g2 = c_val; }
	else if (h < 180.0) { g2 = c_val; b2 = x_val; }
	else if (h < 240.0) { g2 = x_val; b2 = c_val; }
	else if (h < 300.0) { r2 = x_val; b2 = c_val; }
	else { r2 = c_val; b2 = x_val; }
	return vec3(r2 + m_val, g2 + m_val, b2 + m_val);
}

float cie_gaussian_component(float x, float alpha, float mu, float sigma1, float sigma2) {
	float sigma = (x < mu) ? sigma1 : sigma2;
	float t = (x - mu) / sigma;
	return alpha * exp(-0.5 * t * t);
}

float cie_x_bar(float lambda_nm) {
	return cie_gaussian_component(lambda_nm, 1.056, 599.8, 37.9, 31.0)
		+ cie_gaussian_component(lambda_nm, 0.362, 442.0, 16.0, 26.7)
		- cie_gaussian_component(lambda_nm, 0.065, 501.1, 20.4, 26.2);
}

float cie_y_bar(float lambda_nm) {
	return cie_gaussian_component(lambda_nm, 0.821, 568.8, 46.9, 40.5)
		+ cie_gaussian_component(lambda_nm, 0.286, 530.9, 16.3, 31.1);
}

float cie_z_bar(float lambda_nm) {
	return cie_gaussian_component(lambda_nm, 1.217, 437.0, 11.8, 36.0)
		+ cie_gaussian_component(lambda_nm, 0.681, 459.0, 26.0, 13.8);
}

shared vec3 cie_weight_table[33];

vec3 disk_blackbody_lut(float temperature_k, float reference_luminance) {
	float t = clamp(temperature_k, 300.0, 400000.0);
	const float log_min = 5.703782474656201;
	const float inv_log_span = 0.13897695817802916;
	uint lut_n = max(pc.spectral_lut_size, 2u);
	float pos = clamp((log(t) - log_min) * inv_log_span, 0.0, 1.0) * float(lut_n - 1u);
	int i0 = min(int(pos), int(lut_n) - 2);
	float frac = pos - float(i0);
	vec3 c0 = texelFetch(spectral_lut_sampler, ivec2(i0, 0), 0).rgb;
	vec3 c1 = texelFetch(spectral_lut_sampler, ivec2(i0 + 1, 0), 0).rgb;
	vec3 rgb = mix(c0, c1, frac) / max(reference_luminance, 1e-30);
	return max(rgb, vec3(0.0));
}

vec3 disk_blackbody_rgb_strided(float temperature_k, float reference_luminance, int stride) {
	if (pc.spectral_lut_enabled != 0u && pc.spectral_lut_size >= 2u) {
		return disk_blackbody_lut(temperature_k, reference_luminance);
	}
	float t = clamp(temperature_k, 300.0, 400000.0);
	vec3 xyz = vec3(0.0);
	for (int i = 0; i <= 32; i += stride) {
		float lambda_um = (380.0 + float(i) * (400.0 / 32.0)) * 1e-3;
		float exponent = 14387.76877 / (lambda_um * t);
		if (exponent > 80.0) continue;
		float lambda_sq = lambda_um * lambda_um;
		float radiance = 1.0 / (lambda_sq * lambda_sq * lambda_um * (exp(exponent) - 1.0));
		xyz += float(stride) * radiance * cie_weight_table[i];
	}
	xyz /= max(reference_luminance, 1e-30);
	vec3 rgb = vec3(
		3.2404542 * xyz.x - 1.5371385 * xyz.y - 0.4985314 * xyz.z,
		-0.9692660 * xyz.x + 1.8760108 * xyz.y + 0.0415560 * xyz.z,
		0.0556434 * xyz.x - 0.2040259 * xyz.y + 1.0572252 * xyz.z
	);
	return max(rgb, vec3(0.0));
}

vec3 disk_blackbody_rgb(float temperature_k, float reference_luminance) {
	return disk_blackbody_rgb_strided(temperature_k, reference_luminance, 1);
}

vec3 body_blackbody_rgb(float temp_k) {
	float t = clamp(temp_k, 800.0, 40000.0) * 0.01;
	float r = 255.0;
	float g = 0.0;
	float b = 0.0;
	if (t <= 66.0) {
		g = 99.4708025861 * log(max(t, 1.0)) - 161.1195681661;
		b = (t <= 19.0) ? 0.0 : (138.5177312231 * log(max(t - 10.0, 1.0)) - 305.0447927307);
	} else {
		r = 329.698727446 * pow(t - 60.0, -0.1332047592);
		g = 288.1221695283 * pow(t - 60.0, -0.0755148492);
		b = 255.0;
	}
	return clamp(vec3(r, g, b) / 255.0, vec3(0.0), vec3(1.0));
}
