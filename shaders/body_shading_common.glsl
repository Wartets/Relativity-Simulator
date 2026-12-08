vec3 body_center_f(uint bi) {
	return BODY_VEC3(bodies[bi].position_xy, bodies[bi].position_zw);
}

vec3 body_primary_color(uint bi) {
	return BODY_VEC3(bodies[bi].color_primary_xy, bodies[bi].color_primary_zw);
}

vec3 body_emission_color(uint bi) {
	if (bodies[bi].emission_color_mode == 1u) return vec3(bodies[bi].emission_color_r, bodies[bi].emission_color_g, bodies[bi].emission_color_b);
	if (bodies[bi].emission_color_mode == 2u) return body_blackbody_rgb(BODY_F(bodies[bi].temperature));
	return body_primary_color(bi);
}

float wrapped_diffuse(float ndl, float softness) {
	float w = clamp(softness, 0.0, 1.0);
	return clamp((ndl + w) / (1.0 + w), 0.0, 1.0);
}

float atmo_shell_fraction_f(uint bi) {
	return clamp(bodies[bi].atmosphere_scale_height * 5.5, 0.03, 0.75);
}

void atmo_density_and_deriv_f(float alt_norm, uint profile_type, float sh, float gamma, out float rho, out float drho_dh) {
	float h = max(alt_norm, 0.0);
	float safe_sh = max(sh, 1e-4);
	if (profile_type == 1u) {
		float g_m1 = max(gamma - 1.0, 0.05);
		float base = 1.0 - (g_m1 / gamma) * (h / safe_sh);
		if (base > 0.0) {
			rho = pow(base, 1.0 / g_m1);
			drho_dh = -(1.0 / (gamma * safe_sh)) * pow(base, (2.0 - gamma) / g_m1);
		} else {
			rho = 0.0;
			drho_dh = 0.0;
		}
		return;
	}
	rho = exp(-h / safe_sh);
	drho_dh = -rho / safe_sh;
}

float atmo_profile_column_factor_f(uint profile_type, float adiabatic_index) {
	if (profile_type == 1u) return clamp(sqrt(adiabatic_index / max(adiabatic_index - 1.0, 0.05)) * 0.65, 0.5, 2.2);
	return 1.0;
}

vec3 shade_photographic_surface(uint bi, float phi, float cos_t, float sun, float vdn, float footprint_pixels, vec3 fallback, out vec3 emissive) {
	emissive = vec3(0.0);
	uint mode = bodies[bi].surface_texture_mode;
	uint catalog_id = (mode >= 13u) ? (mode - 13u) : 0u;
	vec2 uv = vec2(fract((phi + PI_F) * (1.0 / TWO_PI_F)), clamp(acos(clamp(cos_t, -1.0, 1.0)) * (1.0 / PI_F), 0.0, 1.0));
	float safe_footprint = (footprint_pixels == footprint_pixels) ? clamp(footprint_pixels, 1e-3, 1.0e6) : 1.0;
	float grazing_lod = -0.5 * log2(clamp(vdn, 0.05, 1.0));

	if (catalog_id == 0u) {
		uint variant = bodies[bi].earth_map_variant;
		vec3 day_rgb = fallback;
		vec3 night_rgb = vec3(0.0);
		if (variant != 1u && pc.earth_day_width > 0u) {
			day_rgb = textureLod(celestial_samplers[0], uv, clamp(log2(max(float(pc.earth_day_width) / safe_footprint, 1.0)) + grazing_lod, 0.0, 16.0)).rgb;
		}
		if (variant != 0u && pc.earth_night_width > 0u) {
			night_rgb = textureLod(celestial_samplers[14], uv, clamp(log2(max(float(pc.earth_night_width) / safe_footprint, 1.0)) + grazing_lod, 0.0, 16.0)).rgb;
		}
		if (variant == 0u) return day_rgb;
		if (variant == 1u) { emissive = night_rgb; return vec3(0.0); }
		float softness = clamp(bodies[bi].earth_terminator_softness, 0.0, 1.0);
		float half_width = 0.04 + 0.46 * softness;
		float blend_t = clamp((sun + half_width) / (2.0 * half_width), 0.0, 1.0);
		float day_weight = blend_t * blend_t * (3.0 - 2.0 * blend_t);
		emissive = night_rgb * (1.0 - day_weight);
		return day_rgb * day_weight;
	}

	uint sampler_idx = min(catalog_id, 13u);
	float tex_width = float(max(pc.body_texture_widths[sampler_idx], 1u));
	float lod = clamp(log2(max(tex_width / safe_footprint, 1.0)) + grazing_lod, 0.0, 16.0);
	vec3 sampled = textureLod(celestial_samplers[sampler_idx], uv, lod).rgb;
	if (catalog_id == 1u) emissive = sampled * 1.5;
	return sampled;
}

vec3 shade_body_surface(uint bi, vec3 nrm, float sun_facing, float view_dot_n, out vec3 emissive, out float city_speckle, out float layer_cover, float earth_footprint_pixels) {
	emissive = vec3(0.0);
	city_speckle = 0.0;
	layer_cover = 0.0;
	vec3 c1 = BODY_VEC3(bodies[bi].color_primary_xy, bodies[bi].color_primary_zw);
	vec3 c2 = BODY_VEC3(bodies[bi].color_secondary_xy, bodies[bi].color_secondary_zw);
	vec3 c3 = vec3(BODY_F(bodies[bi].color_tertiary_r), BODY_F(bodies[bi].color_tertiary_g), BODY_F(bodies[bi].color_tertiary_b));
	float detail = max(BODY_F(bodies[bi].texture_detail_scale), 0.1);
	float noise_scale = max(BODY_F(bodies[bi].noise_scale), 0.1) * detail;
	float roughness = clamp(BODY_F(bodies[bi].noise_roughness), 0.05, 1.0);
	uint octaves = clamp(pc.body_noise_octaves, 1u, 6u);
	float cos_t = clamp(nrm.z, -1.0, 1.0);
	float theta = acos(cos_t);
	float sin_th = sin(theta);
	float phi = (dot(nrm.xy, nrm.xy) > 1e-18) ? atan(nrm.y, nrm.x) : 0.0;
	vec3 sp = vec3(sin_th * cos(phi), sin_th * sin(phi), cos_t) * noise_scale;
	bool is_photo = (bodies[bi].surface_texture_mode >= 13u);
	float n_val = is_photo ? 0.0 : surface_fbm(sp, octaves, roughness);
	float n_sec = is_photo ? 0.0 : surface_fbm(sp * 2.3 + vec3(11.0, -7.0, 3.0), octaves, roughness);
	float vdn = view_dot_n;
	float sun = sun_facing;
	uint mode = bodies[bi].surface_texture_mode;
	float emission_base = BODY_F(bodies[bi].emission_intensity);
	vec3 col = c1;

	if (mode == 0u) {
		if (n_val < 0.0) {
			float t = clamp((n_val + 1.0) * 0.5, 0.0, 1.0);
			col = vec3(0.02 + 0.05 * t, 0.15 + 0.25 * t, 0.5 + 0.4 * t) + pow(vdn, 32.0) * vec3(0.8, 0.8, 0.9);
		} else {
			col = mix(c1, c2, clamp(n_val * 2.0, 0.0, 1.0));
		}
	} else if (mode == 1u) {
		col = c1;
	} else if (mode == 2u) {
		float t = clamp((n_val + 1.0) * 0.5, 0.0, 1.0);
		vec3 mid = (c1 + c2) * 0.5;
		col = (t < 0.5) ? mix(c1, mid, t * 2.0) : mix(mid, c2, (t - 0.5) * 2.0);
	} else if (mode == 3u) {
		col = mix(c1, c2, clamp((sin(theta * 16.0 + n_val * 4.0) + 1.0) * 0.5, 0.0, 1.0));
	} else if (mode == 4u) {
		float crater = (n_val > 0.25) ? 0.65 : 1.0;
		float rim = (n_val > 0.2 && n_val < 0.3) ? 1.25 : 1.0;
		col = mix(c1 * crater * rim, c2, clamp((n_sec + 1.0) * 0.35, 0.0, 1.0) * 0.3);
	} else if (mode == 5u) {
		col = (c1 * pow(abs(n_val), 0.6) + vec3(0.25, 0.18, 0.08)) * (0.4 + 0.6 * vdn) * max(emission_base, 1.5);
	} else if (mode == 6u) {
		float streak = clamp(sin(phi * 6.0 + n_val * 5.0 + n_sec * 3.0) * 0.5 + 0.5, 0.0, 1.0);
		float heat = clamp(abs(n_sec) * 1.4, 0.0, 1.0);
		col = vec3((0.95 + 0.35 * heat) * (0.55 + 0.45 * streak), (0.55 + 0.25 * heat) * (0.55 + 0.45 * streak), (0.20 + 0.10 * heat) * (0.35 + 0.25 * streak)) * max(emission_base, 1.0);
	} else if (mode == 7u) {
		float vein_sharp = pow(abs(sin((sp.x + sp.y + sp.z) * 3.0 + n_val * 8.0 * detail)), 0.15);
		col = mix(c1, c2, clamp((n_sec + 1.0) * 0.5, 0.0, 1.0)) * vein_sharp + c3 * (1.0 - vein_sharp);
	} else if (mode == 8u) {
		float band = sin(theta * (10.0 + detail * 6.0) + n_val * 2.5);
		col = mix(mix(c1, c2, clamp((band + 1.0) * 0.5, 0.0, 1.0)), c3, pow(abs(cos_t), 3.0) * clamp(BODY_F(bodies[bi].polar_cap_strength), 0.0, 1.0));
		if (BODY_F(bodies[bi].ring_system_enabled) > 0.5) col *= (1.0 - pow(clamp(1.0 - abs(theta - 1.5707963) * 3.5, 0.0, 1.0), 2.0) * 0.35);
	} else if (mode == 9u) {
		col = mix(mix(c1, c2, pow(clamp(1.0 - abs(n_val) * 2.2, 0.0, 1.0), 6.0)), c3, clamp((n_sec + 1.0) * 0.25, 0.0, 0.5));
	} else if (mode == 10u) {
		col = mix(mix(c1, c3 * 2.2, pow(clamp(1.0 - abs(n_val) * 1.8, 0.0, 1.0), 4.0)), c2, clamp((n_sec + 1.0) * 0.5, 0.0, 1.0) * 0.3);
	} else if (mode == 11u) {
		col = mix(c1, c2, clamp((n_val + 1.0) * 0.5, 0.0, 1.0));
		city_speckle = clamp((n_sec + 1.0) * 0.5, 0.0, 1.0);
	} else if (mode == 12u) {
		float t1 = clamp((surface_fbm(sp * 0.5, 3u, 0.6) + 1.0) * 0.5, 0.0, 1.0);
		float t2 = clamp((surface_fbm(sp * 1.7 + vec3(5.0, 0.0, -5.0), 3u, 0.6) + 1.0) * 0.5, 0.0, 1.0);
		col = c1 * (1.0 - t1) * (1.0 - t2) + c2 * t1 * (1.0 - t2) + c3 * t2;
	} else if (mode >= 13u) {
		col = shade_photographic_surface(bi, phi, cos_t, sun, vdn, earth_footprint_pixels, c1, emissive);
	} else {
		col = mix(c1, c2, clamp((n_val + 1.0) * 0.5, 0.0, 1.0));
	}

	if (mode != 8u && !is_photo) {
		float polar_strength = clamp(BODY_F(bodies[bi].polar_cap_strength), 0.0, 1.0);
		if (polar_strength > 0.0) col = mix(col, c3, pow(abs(cos_t), 3.0) * polar_strength);
		if (BODY_F(bodies[bi].ring_system_enabled) > 0.5) col *= (1.0 - pow(clamp(1.0 - abs(theta - 1.5707963) * 3.5, 0.0, 1.0), 2.0) * 0.35);
	}
	if (mode != 11u && !is_photo && BODY_F(bodies[bi].night_side_light_intensity) > 0.0) {
		float cluster = smoothstep(0.30, 0.78, (n_sec + 1.0) * 0.5);
		if (mode == 0u) cluster *= smoothstep(0.02, 0.20, n_val);
		city_speckle = cluster;
	}

	uint layer_total = min(bodies[bi].surface_layer_count, 16u);
	float time_f = SKY_F(pc.time);
	for (uint li = 0u; li < layer_total; ++li) {
		if (bodies[bi].surface_layers[li].ids_b.x == 0u) continue;
		vec4 lc = bodies[bi].surface_layers[li].color;
		vec4 pa = bodies[bi].surface_layers[li].params_a;
		vec4 pb = bodies[bi].surface_layers[li].params_b;
		uvec4 ia = bodies[bi].surface_layers[li].ids_a;
		uint layer_octaves = clamp(bodies[bi].surface_layers[li].ids_b.y, 1u, 10u);
		if (pa.x <= 0.0) continue;

		uint raw_seed = ia.w;
		bool packed = (raw_seed & 0xF0000000u) == 0xA0000000u;
		uint terrace_level = packed ? ((raw_seed >> 16u) & 0xFu) : 0u;
		bool invert_pattern = packed && (((raw_seed >> 24u) & 1u) != 0u);
		bool invert_mask = packed && (((raw_seed >> 25u) & 1u) != 0u);
		uint ridge_mode = packed ? ((raw_seed >> 26u) & 0x3u) : 0u;

		float layer_phi = phi + pb.z * time_f;
		vec3 lp = vec3(sin_th * cos(layer_phi), sin_th * sin(layer_phi), cos_t);
		float v = surface_pattern_value(ia.x, lp, theta, layer_phi, pa.y, layer_octaves, raw_seed);
		if (ridge_mode == 1u) v = v * v;
		else if (ridge_mode == 2u) v = v * v * v * v;
		else if (ridge_mode == 3u) v = sqrt(max(v, 0.0));
		if (invert_pattern) v = 1.0 - v;
		v = clamp((v - 0.5) * pa.z + 0.5, 0.0, 1.0);
		if (terrace_level > 0u) {
			float steps = float(terrace_level + 1u);
			v = floor(v * steps) / steps;
		}
		v = smoothstep(pa.w, pa.w + max(pb.x, 0.001), v);
		float m = surface_mask_value(ia.z, cos_t, sun, vdn, pb.y);
		if (invert_mask) m = 1.0 - m;
		float a = clamp(pa.x * m * v, 0.0, 1.0);
		if ((ia.y == 0u || ia.y == 2u) && pb.w <= 0.001) {
			emissive *= (1.0 - a);
			layer_cover = clamp(layer_cover + a * (1.0 - layer_cover), 0.0, 1.0);
		}
		col = surface_apply_blend(ia.y, col, lc.rgb, a);
		emissive += lc.rgb * (a * pb.w);
	}
	return col;
}
