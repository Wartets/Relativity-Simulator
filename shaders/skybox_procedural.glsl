float sample_distribution_gpu(uint dist_type, float min_val, float max_val, float shape_param, uint hash_val) {
	float u = hash_to_float(hash_val);
	if (min_val >= max_val) return min_val;
	if (dist_type == 1u) {
		float alpha = max(shape_param, 0.05);
		if (abs(alpha - 1.0) < 1e-4) return min_val * pow(max_val / min_val, u);
		float oma = 1.0 - alpha;
		float term = (1.0 - u) * pow(min_val, oma) + u * pow(max_val, oma);
		return clamp(pow(max(term, 1e-15), 1.0 / oma), min_val, max_val);
	}
	if (dist_type == 2u) {
		float lambda = max(shape_param, 0.1);
		float norm = 1.0 - exp(-lambda * (max_val - min_val));
		return min_val - log(max(1.0 - u * norm, 1e-12)) / lambda;
	}
	if (dist_type == 3u) {
		float u2 = max(hash_to_float(hash_val ^ 0x94d049bbu), 1e-12);
		float z = sqrt(-2.0 * log(max(u, 1e-12))) * cos(2.0 * PI_F * u2);
		float log_min = log(max(min_val, 1e-8));
		float log_max = log(max(max_val, 1e-7));
		float mid = 0.5 * (log_min + log_max);
		float spread = clamp(shape_param * 0.35, 0.05, 2.5) * (log_max - log_min);
		return clamp(exp(mid + spread * z), min_val, max_val);
	}
	if (dist_type == 4u) {
		if (u < 0.85) return min_val + (u / 0.85) * (0.12 * (max_val - min_val));
		return min_val + 0.60 * (max_val - min_val) + ((u - 0.85) / 0.15) * 0.40 * (max_val - min_val);
	}
	return min_val + u * (max_val - min_val);
}

float sky_hash_noise_3d(ivec3 p) {
	int n = p.x + p.y * 57 + p.z * 113;
	n = (n << 13) ^ n;
	int m = (n * (n * n * 15731 + 789221) + 1376312589) & 0x7fffffff;
	return 1.0 - float(m) * (1.0 / 1073741824.0);
}

uvec2 sky_u64_mul(uvec2 a, uvec2 b) {
	uint hi;
	uint lo;
	umulExtended(a.x, b.x, hi, lo);
	hi += a.x * b.y + a.y * b.x;
	return uvec2(lo, hi);
}

uvec2 sky_u64_add(uvec2 a, uint b) {
	uint carry;
	uint lo = uaddCarry(a.x, b, carry);
	return uvec2(lo, a.y + carry);
}

uvec2 sky_u64_shr(uvec2 a, uint shift) {
	return uvec2((a.x >> shift) | (a.y << (32u - shift)), a.y >> shift);
}

uvec2 sky_hash_coords(uint r, uint s, uvec2 seed) {
	uvec2 term_r = sky_u64_mul(uvec2(r, 0u), uvec2(0x7f4a7c15u, 0x9e3779b9u));
	uvec2 term_s = sky_u64_mul(uvec2(s, 0u), uvec2(0x1ce4e5b9u, 0xbf58476du));
	uvec2 h = seed ^ term_r ^ term_s;
	h ^= sky_u64_shr(h, 30u);
	h = sky_u64_mul(h, uvec2(0x1ce4e5b9u, 0xbf58476du));
	h ^= sky_u64_shr(h, 27u);
	h = sky_u64_mul(h, uvec2(0x133111ebu, 0x94d049bbu));
	h ^= sky_u64_shr(h, 31u);
	return h;
}

float sky_hash_to_unit(uvec2 h) {
	uint hi21 = h.y & 0x001FFFFFu;
	return (float(hi21) * 4294967296.0 + float(h.x)) * (1.0 / 9007199254740992.0);
}

uint sky_sector_count_for_ring(uint ring, uint total_rings) {
	float z_c = -1.0 + (2.0 * float(ring) + 1.0) / float(total_rings);
	float sin_t = sqrt(max(1.0 - z_c * z_c, 1.0e-6));
	return uint(max(1.0, round(float(total_rings) * PI_F * 0.5 * sin_t)));
}

float sample_distribution_u64(uint dist_type, float min_val, float max_val, float shape_param, uvec2 hash_val) {
	float u = sky_hash_to_unit(hash_val);
	if (min_val >= max_val) return min_val;
	if (dist_type == 1u) {
		float alpha = max(shape_param, 0.05);
		if (abs(alpha - 1.0) < 1e-4) return min_val * pow(max_val / min_val, u);
		float oma = 1.0 - alpha;
		float term = (1.0 - u) * pow(min_val, oma) + u * pow(max_val, oma);
		return clamp(pow(max(term, 1e-15), 1.0 / oma), min_val, max_val);
	}
	if (dist_type == 2u) {
		float lambda = max(shape_param, 0.1);
		float norm = 1.0 - exp(-lambda * (max_val - min_val));
		return min_val - log(max(1.0 - u * norm, 1e-12)) / lambda;
	}
	if (dist_type == 3u) {
		float u2 = max(sky_hash_to_unit(hash_val ^ uvec2(0x133111ebu, 0x94d049bbu)), 1e-12);
		float z = sqrt(-2.0 * log(max(u, 1e-12))) * cos(2.0 * PI_F * u2);
		float log_min = log(max(min_val, 1e-8));
		float log_max = log(max(max_val, 1e-7));
		float mid = 0.5 * (log_min + log_max);
		float spread = clamp(shape_param * 0.35, 0.05, 2.5) * (log_max - log_min);
		return clamp(exp(mid + spread * z), min_val, max_val);
	}
	if (dist_type == 4u) {
		if (u < 0.85) return min_val + (u / 0.85) * (0.12 * (max_val - min_val));
		return min_val + 0.60 * (max_val - min_val) + ((u - 0.85) / 0.15) * 0.40 * (max_val - min_val);
	}
	return min_val + u * (max_val - min_val);
}

float bessel_j1_gpu(float x) {
	float ax = abs(x);
	if (ax < 3.75) {
		float y = (x / 3.75) * (x / 3.75);
		return x * (0.5 + y * (-0.56249985 + y * (0.21093573 + y * (-0.03954289 + y * 0.00443319))));
	}
	float y = 3.75 / ax;
	float f0 = 0.79788456 + y * (-0.00000077 + y * (-0.00552740 + y * 0.00009512));
	float theta0 = ax - 2.35619449 + y * (0.04411179 + y * (-0.00008449 - y * 0.00076126));
	float res = (f0 / sqrt(ax)) * cos(theta0);
	return (x < 0.0) ? -res : res;
}

float evaluate_star_psf_gpu(float theta_sq, float eff_sigma, float eff_sigma_sq, float pixel_footprint, float local_x, float local_y, uint model) {
	float theta = sqrt(max(theta_sq, 0.0));
	if (model == 6u) {
		float tightness = clamp(SKY_F(pc.sky.star_dirac_concentration), 0.1, 0.999);
		float core_w = max(pixel_footprint * (1.0 - tightness) * 0.4, 1e-7);
		return exp(-theta_sq / (2.0 * core_w * core_w));
	}
	if (model == 7u) {
		float core = exp(-theta_sq / (2.0 * eff_sigma_sq));
		float bloom_w = max(eff_sigma * clamp(SKY_F(pc.sky.star_bloom_radius), 1.0, 30.0), pixel_footprint * 3.5);
		return core + SKY_F(pc.sky.star_bloom_intensity) * 1.8 * exp(-theta / bloom_w);
	}
	if (model == 1u) {
		float scale_p = max(SKY_F(pc.sky.star_profile_param), 0.05);
		float gamma_sq = eff_sigma_sq * scale_p;
		return (gamma_sq / (gamma_sq + theta_sq)) + 0.25 * (gamma_sq / (gamma_sq + theta_sq * 0.25));
	}
	if (model == 2u) {
		float beta = clamp(SKY_F(pc.sky.star_profile_param), 1.05, 8.0);
		float scale = max(eff_sigma_sq * SKY_F(pc.sky.star_profile_param2), 1e-10);
		return pow(1.0 + theta_sq / scale, -beta);
	}
	if (model == 3u) {
		float v = PI_F * theta / max(eff_sigma * 0.5, 1e-7);
		if (v < 1e-4) return 1.0;
		float j1 = bessel_j1_gpu(v);
		float airy = (2.0 * j1 / v) * (2.0 * j1 / v);
		return min(airy * max(SKY_F(pc.sky.star_profile_param2), 0.5), 3.0);
	}
	if (model == 4u) {
		float disc_r = max(eff_sigma, pixel_footprint * 0.5);
		float softness = clamp(SKY_F(pc.sky.star_profile_softness), 0.005, 1.0);
		float edge_w = max(pixel_footprint * 0.4, disc_r * softness);
		return 1.0 - clamp((theta - (disc_r - edge_w)) / max(2.0 * edge_w, 1e-7), 0.0, 1.0);
	}
	if (model == 5u) {
		float core = exp(-theta_sq / (2.0 * eff_sigma_sq));
		float angle = atan(local_y, local_x) + SKY_F(pc.sky.star_spike_angle_deg) * (PI_F / 180.0);
		float n_spikes = (pc.sky.star_spike_count == 6u) ? 3.0 : ((pc.sky.star_spike_count == 8u) ? 4.0 : 2.0);
		float cos_sp = abs(cos(n_spikes * angle));
		float beam = pow(cos_sp, 32.0);
		float len = max(eff_sigma * clamp(SKY_F(pc.sky.star_spike_length), 0.5, 60.0), pixel_footprint * 8.0);
		float falloff = exp(-theta / len);
		return core + SKY_F(pc.sky.star_spike_intensity) * 2.5 * beam * falloff;
	}
	return exp(-theta_sq / (2.0 * eff_sigma_sq)) + 0.08 * exp(-theta / (3.5 * max(eff_sigma, 1e-7)));
}

vec3 sample_procedural_stars_gpu(vec3 dir, float fov_rad) {
	float star_density = SKY_F(pc.sky.star_density);
	if (pc.sky.stars_enabled == 0u || star_density <= 0.0) return vec3(0.0);
	float base_density = clamp(star_density, 0.01, 100.0);
	float base_grid_res = clamp(14.0 * sqrt(base_density), 6.0, 96.0);
	float pixel_footprint = max(fov_rad / 1080.0, 1e-6);

	vec3 plane_norm = vec3(pc.sky.nebula_plane_normal[0], pc.sky.nebula_plane_normal[1], pc.sky.nebula_plane_normal[2]);
	float pn_len = length(plane_norm);
	plane_norm = (pn_len > 1e-6) ? (plane_norm / pn_len) : vec3(0.0, 0.4472136, 0.8944272);

	vec3 accum = vec3(0.0);
	uint base_seed = pc.sky.seed;
	vec3 p = dir * base_grid_res;
	ivec3 c = ivec3(floor(p));
	float presence_thresh = clamp(1.0 - base_density * 0.16, 0.01, 0.99);

	for (int dz = -1; dz <= 1; ++dz) {
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				ivec3 cell = c + ivec3(dx, dy, dz);
				uint cell_hash = uint(cell.x * 73856093 ^ cell.y * 19349663 ^ cell.z * 83492791) ^ base_seed;
				if (hash_to_float(cell_hash) <= presence_thresh) continue;

				vec3 offset = vec3(hash_to_float(cell_hash + 11u), hash_to_float(cell_hash + 23u), hash_to_float(cell_hash + 37u));
				vec3 star_dir = normalize(vec3(cell) + offset);

				float gal_conc = SKY_F(pc.sky.star_galactic_concentration);
				if (pc.sky.star_placement_model == 1u) {
					float h_plane = dot(star_dir, plane_norm);
					float p_disk = exp(-abs(h_plane) * gal_conc);
					if (hash_to_float(cell_hash + 101u) > (p_disk * 0.95 + 0.05)) continue;
				} else if (pc.sky.star_placement_model == 2u) {
					float cl = surface_fbm(star_dir * 3.8, 3u, 0.65);
					float cl_p = pow(clamp((cl + 0.6) * 0.85, 0.0, 1.0), 3.0);
					if (hash_to_float(cell_hash + 102u) > cl_p) continue;
				} else if (pc.sky.star_placement_model == 3u) {
					float h_plane = dot(star_dir, plane_norm);
					bool is_disk = hash_to_float(cell_hash + 103u) > 0.30;
					if (is_disk) {
						float p_disk = exp(-abs(h_plane) * gal_conc);
						if (hash_to_float(cell_hash + 107u) > p_disk) continue;
					}
				} else if (pc.sky.star_placement_model == 4u) {
					float h_plane = dot(star_dir, plane_norm);
					float phi_plane = atan(star_dir.y, star_dir.x);
					float arm_val = sin(2.0 * phi_plane - 4.5 * log(max(abs(h_plane) + 0.2, 0.05)));
					float p_arm = clamp(exp(-abs(h_plane) * 3.0) * (0.15 + 0.85 * (arm_val * 0.5 + 0.5)), 0.02, 1.0);
					if (hash_to_float(cell_hash + 109u) > p_arm) continue;
				} else if (pc.sky.star_placement_model == 5u) {
					float ast_noise = sky_hash_noise_3d(ivec3(star_dir * 5.0));
					if (hash_to_float(cell_hash + 111u) > (abs(ast_noise) * 0.9 + 0.1)) continue;
				}

				if (pc.sky.dynamic_motion != 0u) {
					float drift_rate = SKY_F(pc.sky.motion_speed) * 0.012;
					float phase = hash_to_float(cell_hash + 47u) * TWO_PI_F;
					float d_angle = sin(SKY_F(pc.sky.time_seconds) * 0.18 + phase) * drift_rate;
					float cy = cos(d_angle);
					float sy = sin(d_angle);
					star_dir = vec3(star_dir.x * cy - star_dir.y * sy, star_dir.x * sy + star_dir.y * cy, star_dir.z);
				}

				float mu = dot(dir, star_dir);
				if (mu <= 0.994) continue;
				float theta_sq = 2.0 * max(0.0, 1.0 - mu);

				float radius = sample_distribution_gpu(pc.sky.star_size_distribution, SKY_F(pc.sky.star_size_min), SKY_F(pc.sky.star_size_max), SKY_F(pc.sky.star_size_param), cell_hash + 31u) * SKY_F(pc.sky.star_size_scale);
				float eff_sigma = sqrt(radius * radius * (pc.sky.star_profile_model == 4u ? 1.0 : 1.96) + pixel_footprint * pixel_footprint * 0.35);
				float eff_sigma_sq = eff_sigma * eff_sigma;

				float max_sup = eff_sigma * 6.0;
				if (pc.sky.star_profile_model == 5u) max_sup = max(max_sup, eff_sigma * SKY_F(pc.sky.star_spike_length));
				else if (pc.sky.star_profile_model == 7u) max_sup = max(max_sup, eff_sigma * SKY_F(pc.sky.star_bloom_radius));
				else if (pc.sky.star_profile_model == 3u) max_sup = max(max_sup, eff_sigma * 12.0);

				float max_sup_sq = max_sup * max_sup;
				if (theta_sq > max_sup_sq) continue;
				float window_u = clamp(theta_sq / max_sup_sq, 0.0, 1.0);
				float hermite = (1.0 - window_u) * (1.0 - window_u);

				float lum = sample_distribution_gpu(pc.sky.star_luminosity_distribution, 0.2, 25.0, SKY_F(pc.sky.star_luminosity_param), cell_hash + 53u) * SKY_F(pc.sky.star_brightness);
				float scint = SKY_F(pc.sky.star_scintillation);
				if (pc.sky.dynamic_motion != 0u && scint > 0.0) {
					float tw_phase = hash_to_float(cell_hash + 67u) * TWO_PI_F;
					lum *= (1.0 + scint * sin(SKY_F(pc.sky.time_seconds) * 3.8 + tw_phase));
				}

				vec3 u1 = (abs(star_dir.z) < 0.9) ? normalize(vec3(-star_dir.y, star_dir.x, 0.0)) : normalize(vec3(0.0, -star_dir.z, star_dir.y));
				vec3 u2 = cross(star_dir, u1);
				vec3 delta = dir - star_dir;
				float loc_x = dot(delta, u1);
				float loc_y = dot(delta, u2);

				float psf = evaluate_star_psf_gpu(theta_sq, eff_sigma, eff_sigma_sq, pixel_footprint, loc_x, loc_y, pc.sky.star_profile_model);
				float apparent_ratio = clamp((radius * radius) / max(eff_sigma_sq, 1e-10), 0.02, 4.0);
				float total_flux = lum * apparent_ratio * psf * hermite;

				float temp_norm = clamp(hash_to_float(cell_hash + 79u) + SKY_F(pc.sky.star_temperature_bias) * 0.4, 0.0, 1.0);
				vec3 tint = vec3(1.0);
				if (temp_norm < 0.2) tint = vec3(1.55, 0.65, 0.35);
				else if (temp_norm < 0.45) tint = vec3(1.35, 1.05, 0.70);
				else if (temp_norm < 0.70) tint = vec3(1.05, 1.05, 1.05);
				else if (temp_norm < 0.88) tint = vec3(0.80, 0.95, 1.35);
				else tint = vec3(0.65, 0.80, 1.60);
				tint = max(mix(vec3(1.0), tint, clamp(SKY_F(pc.sky.star_color_variation), 0.0, 3.0)), vec3(0.0));
				accum += tint * total_flux;
			}
		}
	}
	return accum;
}

vec3 sample_deep_field_galaxies_gpu(vec3 dir) {
	float gal_density = SKY_F(pc.sky.galaxy_density);
	if (pc.sky.galaxies_enabled == 0u || gal_density <= 0.0) return vec3(0.0);
	uint total_rings = uint(clamp(round(14.0 * sqrt(gal_density)), 4.0, 36.0));
	float z_clamped = clamp(dir.z, -1.0, 1.0);
	uint ring_center = clamp(uint((z_clamped + 1.0) * 0.5 * float(total_rings)), 0u, total_rings - 1u);
	float phi_dir = atan(dir.y, dir.x);
	if (phi_dir < 0.0) phi_dir += TWO_PI_F;
	uvec2 base_seed = uvec2(pc.sky.seed ^ 0xf3bcc908u, 0x6a09e667u);
	float presence_thresh = clamp(1.0 - gal_density * 0.25, 0.02, 0.99);

	vec3 accum = vec3(0.0);
	for (int dr = -1; dr <= 1; ++dr) {
		int r_cand = int(ring_center) + dr;
		if (r_cand < 0 || r_cand >= int(total_rings)) continue;
		uint r_idx = uint(r_cand);
		uint s_count = sky_sector_count_for_ring(r_idx, total_rings);
		uint s_center = clamp(uint(phi_dir / TWO_PI_F * float(s_count)), 0u, s_count - 1u);

		for (int ds = -1; ds <= 1; ++ds) {
			uint s_idx = uint(int(s_center) + int(s_count) + ds) % s_count;
			uvec2 cell_hash = sky_hash_coords(r_idx, s_idx, base_seed);
			if (sky_hash_to_unit(cell_hash) > presence_thresh) continue;

			float z_c = -1.0 + (2.0 * float(r_idx) + 1.0) / float(total_rings);
			float phi_c = TWO_PI_F * (float(s_idx) + 0.5) / float(s_count);
			float z_gal = clamp(z_c + (sky_hash_to_unit(sky_u64_add(cell_hash, 3u)) - 0.5) * (1.6 / float(total_rings)), -1.0, 1.0);
			float phi_gal = phi_c + (sky_hash_to_unit(sky_u64_add(cell_hash, 7u)) - 0.5) * (1.6 * TWO_PI_F / float(s_count));
			float r_xy = sqrt(max(1.0 - z_gal * z_gal, 0.0));
			vec3 gal_dir = vec3(r_xy * cos(phi_gal), r_xy * sin(phi_gal), z_gal);

			float mu = dot(dir, gal_dir);
			if (mu <= 0.9985) continue;
			float sep_sq = 2.0 * max(0.0, 1.0 - mu);

			float size_rad = sample_distribution_u64(pc.sky.galaxy_size_distribution, SKY_F(pc.sky.galaxy_size_min), SKY_F(pc.sky.galaxy_size_max), SKY_F(pc.sky.galaxy_size_param), sky_u64_add(cell_hash, 13u)) * SKY_F(pc.sky.galaxy_size_scale);
			float size_sq = size_rad * size_rad;
			if (sep_sq > 9.0 * size_sq) continue;

			vec3 t1 = (abs(gal_dir.z) < 0.9) ? normalize(vec3(-gal_dir.y, gal_dir.x, 0.0)) : normalize(vec3(0.0, -gal_dir.z, gal_dir.y));
			vec3 t2 = cross(gal_dir, t1);
			float pos_angle = sky_hash_to_unit(sky_u64_add(cell_hash, 17u)) * TWO_PI_F;
			vec3 u1 = t1 * cos(pos_angle) + t2 * sin(pos_angle);
			vec3 u2 = -t1 * sin(pos_angle) + t2 * cos(pos_angle);

			float inc_raw = sky_hash_to_unit(sky_u64_add(cell_hash, 23u));
			float cos_inc = clamp(1.0 - inc_raw * SKY_F(pc.sky.galaxy_inclination_variance), 0.12, 1.0);
			float sin_inc = sqrt(max(1.0 - cos_inc * cos_inc, 0.0));

			vec3 delta = dir - gal_dir;
			float x_obs = dot(delta, u1) / max(size_rad, 1e-6);
			float y_obs = dot(delta, u2) / max(size_rad, 1e-6);
			float x_disk = x_obs;
			float y_disk = y_obs / cos_inc;
			float r_disk = sqrt(x_disk * x_disk + y_disk * y_disk);
			float phi_disk = atan(y_disk, x_disk);

			uint morph = pc.sky.galaxy_morphology_model;
			if (morph == 0u) {
				float w1 = max(SKY_F(pc.sky.galaxy_weight_grand_design), 0.0);
				float w2 = max(SKY_F(pc.sky.galaxy_weight_flocculent), 0.0);
				float w3 = max(SKY_F(pc.sky.galaxy_weight_barred), 0.0);
				float w4 = max(SKY_F(pc.sky.galaxy_weight_elliptical), 0.0);
				float w5 = max(SKY_F(pc.sky.galaxy_weight_lenticular), 0.0);
				float w6 = max(SKY_F(pc.sky.galaxy_weight_ring), 0.0);
				float sum = w1 + w2 + w3 + w4 + w5 + w6;
				if (sum <= 1e-6) sum = 1.0;
				float pick = sky_hash_to_unit(sky_u64_add(cell_hash, 999u)) * sum;
				if (pick < w1) morph = 1u;
				else if (pick < w1 + w2) morph = 2u;
				else if (pick < w1 + w2 + w3) morph = 3u;
				else if (pick < w1 + w2 + w3 + w4) morph = 4u;
				else if (pick < w1 + w2 + w3 + w4 + w5) morph = 5u;
				else morph = 6u;
			}

			float core = 0.0;
			float disk = 0.0;
			vec3 tint_core = vec3(1.25, 1.05, 0.70);
			vec3 tint_disk = vec3(0.65, 0.85, 1.35);
			float pitch = SKY_F(pc.sky.galaxy_pitch_angle);
			float dust_op = SKY_F(pc.sky.galaxy_dust_lane_opacity);

			if (morph == 4u) {
				float si = SKY_F(pc.sky.galaxy_bulge_sersic_index);
				float sersic_b = 2.0 * si - 0.333333;
				core = exp(-clamp(sersic_b * pow(r_disk, 1.0 / si), 0.0, 30.0));
				tint_core = vec3(1.35, 1.00, 0.65);
			} else if (morph == 5u) {
				core = exp(-r_disk * 3.5);
				disk = exp(-r_disk * 1.8);
				float ring_dist = abs(r_disk - 0.65);
				disk *= (1.0 - (1.0 - exp(-ring_dist * ring_dist / 0.008)) * dust_op);
				tint_core = vec3(1.20, 1.05, 0.80);
				tint_disk = vec3(0.95, 0.95, 0.90);
			} else if (morph == 3u) {
				core = exp(-r_disk * r_disk * 6.0);
				float bar_len = 0.55 * clamp(SKY_F(pc.sky.galaxy_bar_strength), 0.1, 2.0);
				float bar_profile = exp(-(x_disk * x_disk) / (2.0 * bar_len * bar_len) - (y_disk * y_disk) / (2.0 * 0.15 * 0.15));
				float arms = 0.5 + 0.5 * cos(2.0 * (phi_disk - r_disk * 3.5 * pitch));
				disk = bar_profile * 0.7 + exp(-r_disk * 2.2) * arms * 0.5;
			} else if (morph == 2u) {
				core = exp(-r_disk * 4.0);
				float clump_n = surface_fbm(vec3(x_disk * 6.0, y_disk * 6.0, float(cell_hash.x & 0xFFu)), 3u, 0.6);
				float floc_arms = 0.5 + 0.5 * cos(6.0 * phi_disk - r_disk * 7.0 * pitch + clump_n * 2.5);
				disk = exp(-r_disk * 2.5) * floc_arms * (1.0 + SKY_F(pc.sky.galaxy_clumpiness) * clump_n);
			} else if (morph == 6u) {
				core = exp(-r_disk * r_disk * 8.0) * 1.2;
				float ring_diff = abs(r_disk - 0.70);
				disk = exp(-(ring_diff * ring_diff) / (2.0 * 0.12 * 0.12)) * 1.4;
				tint_disk = vec3(0.45, 0.80, 1.65);
			} else {
				core = exp(-r_disk * r_disk * 4.0);
				float arms = 0.5 + 0.5 * cos(SKY_F(pc.sky.galaxy_spiral_arms) * phi_disk - r_disk * 4.8 * pitch);
				disk = exp(-r_disk * 2.2) * arms;
			}

			if (morph != 4u && dust_op > 0.0) {
				float near_side = y_obs * sin_inc;
				if (near_side > 0.0) {
					float dust_lane = exp(-abs(near_side - 0.18) * 9.0) * dust_op;
					core *= (1.0 - dust_lane * 0.85);
					disk *= (1.0 - dust_lane * 0.65);
				}
			}

			float c_ratio = clamp(SKY_F(pc.sky.galaxy_core_ratio), 0.0, 1.0);
			float final_int = (core * c_ratio + disk * (1.0 - c_ratio)) * SKY_F(pc.sky.galaxy_brightness) * 1.6;
			float tint_mod = 0.8 + 0.4 * sky_hash_to_unit(sky_u64_add(cell_hash, 29u));
			accum += final_int * (c_ratio * tint_core + (1.0 - c_ratio) * tint_disk) * vec3(tint_mod, 1.0, 2.0 - tint_mod);
		}
	}
	return accum;
}

vec3 sample_dust_clouds_gpu(vec3 dir) {
	float dust_int = SKY_F(pc.sky.dust_intensity);
	if (pc.sky.dust_enabled == 0u || dust_int <= 0.0) return vec3(0.0);
	float eff_qual = max(SKY_F(pc.sky.quality_factor) * SKY_F(pc.sky.dust_quality_factor), 0.05);
	float scale = clamp(SKY_F(pc.sky.dust_scale), 0.2, 8.0);
	int octaves = clamp(int(float(pc.sky.dust_fractal_octaves) * eff_qual + 0.5), 1, 6);
	float seed_f = float(pc.sky.seed % 4096u) * 0.77;
	float d_val = surface_fbm(dir * scale + vec3(seed_f, -53.0, seed_f * 0.5), uint(octaves), 0.55);
	float threshold = clamp(1.0 - 0.2 * SKY_F(pc.sky.dust_density), 0.0, 0.95);
	if (d_val > threshold) {
		float normalized = (d_val - threshold) / (1.0 - threshold);
		float lum = pow(normalized, SKY_F(pc.sky.dust_contrast)) * dust_int * 0.35;
		return vec3(pc.sky.dust_tint[0], pc.sky.dust_tint[1], pc.sky.dust_tint[2]) * lum;
	}
	return vec3(0.0);
}

vec3 sample_star_clusters_gpu(vec3 dir, float fov_rad) {
	float cl_dens = SKY_F(pc.sky.cluster_density);
	if (pc.sky.clusters_enabled == 0u || cl_dens <= 0.0) return vec3(0.0);
	float eff_qual = max(SKY_F(pc.sky.quality_factor) * SKY_F(pc.sky.cluster_quality_factor), 0.05);
	float base_density = max(cl_dens, 0.01);
	uint total_rings = uint(clamp(round(10.0 * sqrt(base_density)), 3.0, 36.0));
	float z_clamped = clamp(dir.z, -1.0, 1.0);
	uint ring_center = clamp(uint((z_clamped + 1.0) * 0.5 * float(total_rings)), 0u, total_rings - 1u);
	float phi_dir = atan(dir.y, dir.x);
	if (phi_dir < 0.0) phi_dir += TWO_PI_F;
	uvec2 base_seed = uvec2(pc.sky.seed ^ 0x84caa73bu, 0xbb67ae85u);
	uvec2 member_seed = uvec2(pc.sky.seed ^ 0xfe94f82bu, 0x3c6ef372u);
	float presence_thresh = clamp(1.0 - base_density * 0.16, 0.01, 0.99);

	vec3 plane_norm = vec3(pc.sky.nebula_plane_normal[0], pc.sky.nebula_plane_normal[1], pc.sky.nebula_plane_normal[2]);
	float pn_len = length(plane_norm);
	plane_norm = (pn_len > 1e-6) ? (plane_norm / pn_len) : vec3(0.0, 0.4472136, 0.8944272);

	vec3 asym_dir = vec3(pc.sky.nebula_asymmetry_dir[0], pc.sky.nebula_asymmetry_dir[1], pc.sky.nebula_asymmetry_dir[2]);
	float an_len = length(asym_dir);
	asym_dir = (an_len > 1e-6) ? (asym_dir / an_len) : vec3(0.7071068, 0.0, 0.7071068);

	float pixel_footprint = fov_rad / 1080.0;
	vec3 core_tint = vec3(pc.sky.cluster_core_tint[0], pc.sky.cluster_core_tint[1], pc.sky.cluster_core_tint[2]);
	vec3 accum = vec3(0.0);

	for (int dr = -1; dr <= 1; ++dr) {
		int r_cand = int(ring_center) + dr;
		if (r_cand < 0 || r_cand >= int(total_rings)) continue;
		uint r_idx = uint(r_cand);
		uint s_count = sky_sector_count_for_ring(r_idx, total_rings);
		uint s_center = clamp(uint(phi_dir / TWO_PI_F * float(s_count)), 0u, s_count - 1u);

		for (int ds = -1; ds <= 1; ++ds) {
			uint s_idx = uint(int(s_center) + int(s_count) + ds) % s_count;
			uvec2 cell_hash = sky_hash_coords(r_idx, s_idx, base_seed);
			if (sky_hash_to_unit(cell_hash) > presence_thresh) continue;

			float z_c = -1.0 + (2.0 * float(r_idx) + 1.0) / float(total_rings);
			float phi_c = TWO_PI_F * (float(s_idx) + 0.5) / float(s_count);
			float z_cl = clamp(z_c + (sky_hash_to_unit(sky_u64_add(cell_hash, 5u)) - 0.5) * (1.6 / float(total_rings)), -1.0, 1.0);
			float phi_cl = phi_c + (sky_hash_to_unit(sky_u64_add(cell_hash, 9u)) - 0.5) * (1.6 * TWO_PI_F / float(s_count));
			float r_xy = sqrt(max(1.0 - z_cl * z_cl, 0.0));
			vec3 cl_center = vec3(r_xy * cos(phi_cl), r_xy * sin(phi_cl), z_cl);

			if (pc.sky.cluster_placement_model == 0u) {
				float hr = SKY_F(pc.sky.cluster_halo_radius);
				float prob_gc = 1.0 / (1.0 + (1.0 - dot(cl_center, asym_dir)) / max(hr * hr, 0.04));
				if (sky_hash_to_unit(sky_u64_add(cell_hash, 99u)) > prob_gc) continue;
			} else if (pc.sky.cluster_placement_model == 1u) {
				float h_cl = dot(cl_center, plane_norm);
				float sh_cl = SKY_F(pc.sky.cluster_plane_scale_height);
				if (sky_hash_to_unit(sky_u64_add(cell_hash, 99u)) > exp(-(h_cl * h_cl) / max(sh_cl * sh_cl, 0.005))) continue;
			}

			float mu = dot(dir, cl_center);
			if (mu <= 0.9985) continue;
			float sep_sq = 2.0 * max(0.0, 1.0 - mu);
			float cl_rad = sample_distribution_u64(pc.sky.cluster_size_distribution, SKY_F(pc.sky.cluster_size_min), SKY_F(pc.sky.cluster_size_max), 1.5, sky_u64_add(cell_hash, 17u)) * SKY_F(pc.sky.cluster_size_scale);
			float rad_sq = cl_rad * cl_rad;
			if (sep_sq > 9.0 * rad_sq) continue;

			float halo_int = SKY_F(pc.sky.cluster_halo_intensity);
			float spread_f = max(SKY_F(pc.sky.cluster_spread_factor), 0.1);
			if (halo_int > 0.0) {
				float plummer = 1.0 / pow(1.0 + sep_sq / max(rad_sq * 0.40 * spread_f, 1e-7), SKY_F(pc.sky.cluster_concentration));
				accum += core_tint * (plummer * SKY_F(pc.sky.cluster_brightness) * clamp(halo_int, 0.0, 2.0) * 0.75);
			}

			if (pc.sky.cluster_stars_enabled != 0u && pc.sky.cluster_member_count > 0u) {
				vec3 u1 = (abs(cl_center.z) < 0.9) ? normalize(vec3(-cl_center.y, cl_center.x, 0.0)) : normalize(vec3(0.0, -cl_center.z, cl_center.y));
				vec3 u2 = cross(cl_center, u1);
				uint members = clamp(uint(float(pc.sky.cluster_member_count) * eff_qual), 4u, 256u);
				float r_core = cl_rad * 0.50 * spread_f;
				uint prof_model = (pc.sky.cluster_inherit_star_profile != 0u) ? pc.sky.star_profile_model : pc.sky.cluster_star_profile_model;

				for (uint mi = 0u; mi < members; ++mi) {
					uvec2 m_hash = sky_hash_coords(r_idx * 1000u + s_idx, mi, member_seed);
					float u_rad = clamp(sky_hash_to_unit(m_hash), 0.001, 0.96);
					float r_m = r_core * sqrt(pow(u_rad, 0.666667) / max(1.0 - pow(u_rad, 0.666667), 1e-4));
					float phi_m = TWO_PI_F * sky_hash_to_unit(sky_u64_add(m_hash, 13u));
					float dx_m = r_m * cos(phi_m);
					float dy_m = r_m * sin(phi_m);
					vec3 m_dir = normalize(cl_center + u1 * dx_m + u2 * dy_m);
					float mu_m = dot(dir, m_dir);
					if (mu_m <= 0.9994) continue;
					float theta_sq_m = 2.0 * max(0.0, 1.0 - mu_m);
					float m_rad = max(SKY_F(pc.sky.cluster_member_size), 1e-6);
					float eff_sigma_m = sqrt(m_rad * m_rad + pixel_footprint * pixel_footprint * 0.25);
					float eff_sigma_sq_m = eff_sigma_m * eff_sigma_m;
					if (theta_sq_m > 16.0 * eff_sigma_sq_m) continue;
					float psf_m = evaluate_star_psf_gpu(theta_sq_m, eff_sigma_m, eff_sigma_sq_m, pixel_footprint, dx_m, dy_m, prof_model);
					float m_lum = (0.5 + 1.5 * sky_hash_to_unit(sky_u64_add(m_hash, 29u))) * SKY_F(pc.sky.cluster_member_brightness);
					float temp_m = clamp(sky_hash_to_unit(sky_u64_add(m_hash, 43u)) + SKY_F(pc.sky.star_temperature_bias) * 0.4, 0.0, 1.0);
					vec3 tint_m = vec3(1.0);
					if (temp_m < 0.20) tint_m = vec3(1.55, 0.65, 0.35);
					else if (temp_m < 0.45) tint_m = vec3(1.35, 1.05, 0.70);
					else if (temp_m < 0.70) tint_m = vec3(1.05, 1.05, 1.05);
					else if (temp_m < 0.88) tint_m = vec3(0.80, 0.95, 1.35);
					else tint_m = vec3(0.65, 0.80, 1.60);
					tint_m = mix(vec3(1.0), tint_m, SKY_F(pc.sky.star_color_variation));
					accum += core_tint * (m_lum * psf_m) * tint_m;
				}
			}
		}
	}
	return accum;
}

vec3 sample_volumetric_nebulae_gpu(vec3 dir, float zoom_factor) {
	float neb_int = SKY_F(pc.sky.nebula_intensity);
	if (pc.sky.nebula_enabled == 0u || neb_int <= 0.0) return vec3(0.0);
	vec3 plane_norm = vec3(pc.sky.nebula_plane_normal[0], pc.sky.nebula_plane_normal[1], pc.sky.nebula_plane_normal[2]);
	float pn_len = length(plane_norm);
	plane_norm = (pn_len > 1e-6) ? (plane_norm / pn_len) : vec3(0.0, 0.4472136, 0.8944272);

	float h = dot(dir, plane_norm);
	float thickness = max(SKY_F(pc.sky.nebula_plane_thickness), 0.02);
	float falloff_exp = clamp(SKY_F(pc.sky.nebula_plane_falloff), 1.0, 6.0);
	float disc_envelope = exp(-pow(abs(h) / thickness, falloff_exp));

	vec3 asym_dir = vec3(pc.sky.nebula_asymmetry_dir[0], pc.sky.nebula_asymmetry_dir[1], pc.sky.nebula_asymmetry_dir[2]);
	float an_len = length(asym_dir);
	asym_dir = (an_len > 1e-6) ? (asym_dir / an_len) : vec3(0.7071068, 0.0, 0.7071068);

	float cos_psi = dot(dir, asym_dir);
	float asymmetry = pow(clamp((1.0 + cos_psi) * 0.5, 0.0, 1.0), clamp(SKY_F(pc.sky.nebula_asymmetry) * 2.5 + 0.1, 0.1, 8.0));
	float core_glow = SKY_F(pc.sky.nebula_core_glow) * exp(-2.5 * max(0.0, 1.0 - cos_psi));

	float neb_qual = SKY_F(pc.sky.nebula_quality_factor);
	float eff_qual = max(SKY_F(pc.sky.quality_factor) * neb_qual, 0.05);
	int octaves = clamp(int(float(pc.sky.nebula_octaves) * sqrt(eff_qual)), 1, 8);
	if (pc.sky.adaptive_fov_quality != 0u && zoom_factor > 1.2) {
		octaves = min(8, octaves + int(floor(log2(zoom_factor))));
	}

	float freq = SKY_F(pc.sky.nebula_frequency);
	float rough = clamp(SKY_F(pc.sky.nebula_roughness), 0.1, 0.95);
	float seed_f = float(pc.sky.seed % 1024u) * 1.37;
	vec3 d = dir;

	float curl_s = SKY_F(pc.sky.nebula_curl_strength);
	if (curl_s > 0.01) {
		float cs = curl_s * 0.25;
		d += vec3(body_value_noise(vec3(d.yz * 2.0, seed_f)), body_value_noise(vec3(d.zx * 2.0, seed_f + 7.1)), body_value_noise(vec3(d.xy * 2.0, seed_f + 13.3))) * cs;
		d = normalize(d);
	}

	uint layers = clamp(uint(float(pc.sky.nebula_layer_count) * eff_qual + 0.4), 1u, 5u);
	vec3 total_emission = vec3(0.0);
	float sep = clamp(SKY_F(pc.sky.nebula_color_separation), 0.5, 3.0);
	float gas_contrast = clamp(SKY_F(pc.sky.nebula_gas_contrast), 0.5, 3.0);
	float ion_glow = clamp(SKY_F(pc.sky.nebula_ionization_glow), 0.0, 3.0);
	float l_spread = SKY_F(pc.sky.nebula_layer_spread);

	vec3 col1 = vec3(pc.sky.nebula_emission_color[0], pc.sky.nebula_emission_color[1], pc.sky.nebula_emission_color[2]);
	vec3 col2 = vec3(pc.sky.nebula_secondary_color[0], pc.sky.nebula_secondary_color[1], pc.sky.nebula_secondary_color[2]);
	vec3 col3 = vec3(pc.sky.nebula_tertiary_color[0], pc.sky.nebula_tertiary_color[1], pc.sky.nebula_tertiary_color[2]);

	for (uint l = 0u; l < layers; ++l) {
		float l_off = float(l) * 17.3 * l_spread;
		float l_scale = 1.0 + float(l) * 0.75 * l_spread;
		float n1 = surface_fbm(d * freq * l_scale + vec3(seed_f + l_off, -seed_f * 0.7, 13.5 + l_off), uint(octaves), rough);
		float e1 = pow(max(0.0, (n1 + 0.18) * 1.05), 1.8 * gas_contrast);
		float n2 = surface_fbm(d * freq * 1.85 * l_scale + vec3(-27.1 + l_off * sep, seed_f * 0.5, -11.2), uint(octaves), rough);
		float e2 = pow(max(0.0, (n2 + 0.12) * 1.10), 2.2 * gas_contrast) * ion_glow;
		float n3 = surface_fbm(d * freq * 2.7 * l_scale + vec3(43.0, l_off * sep * 1.3, -seed_f), uint(octaves), rough);
		float e3 = pow(max(0.0, (n3 + 0.05) * 0.95), 2.4 * gas_contrast);
		float weight = 1.0 / (1.0 + 0.45 * float(l));
		total_emission += (col1 * e1 + col2 * e2 * 0.35 + col3 * e3) * weight;
	}

	float n_dust = surface_fbm(d * freq * 2.6 + vec3(71.3, -39.4, seed_f), uint(octaves), 0.6);
	float tau = max(0.0, n_dust - 0.26) * SKY_F(pc.sky.nebula_absorption_density) * 2.6;
	float extinction = exp(-tau);
	float envelope = (disc_envelope * asymmetry + core_glow) * extinction * neb_int * neb_qual;
	return total_emission * envelope;
}

vec3 sample_quasars_gpu(vec3 dir) {
	float q_dens = SKY_F(pc.sky.quasar_density);
	if (pc.sky.quasar_enabled == 0u || q_dens <= 0.0) return vec3(0.0);
	float grid_res = clamp(6.0 * sqrt(clamp(q_dens, 0.01, 10.0)), 4.0, 36.0);
	vec3 p = dir * grid_res;
	ivec3 c = ivec3(floor(p));
	uint base_seed = pc.sky.seed ^ 0x9b05688cu;
	float presence_thresh = clamp(1.0 - q_dens * 0.06, 0.05, 0.99);
	float q_bright = SKY_F(pc.sky.quasar_brightness);
	float q_core = max(SKY_F(pc.sky.quasar_core_size), 0.0001);
	float q_jlen = max(SKY_F(pc.sky.quasar_jet_length), 0.005);
	float q_jint = SKY_F(pc.sky.quasar_jet_intensity);
	float open_rad = max(SKY_F(pc.sky.quasar_jet_opening_angle_deg), 1.0) * (PI_F / 180.0);
	float gamma = max(SKY_F(pc.sky.quasar_jet_lorentz_factor), 1.05);
	float beta = sqrt(1.0 - 1.0 / (gamma * gamma));

	vec3 accum = vec3(0.0);
	for (int dz = -1; dz <= 1; ++dz) {
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				ivec3 cell = c + ivec3(dx, dy, dz);
				uint cell_hash = uint(cell.x * 73856093 ^ cell.y * 19349663 ^ cell.z * 83492791) ^ base_seed;
				if (hash_to_float(cell_hash) <= presence_thresh) continue;
				vec3 offset = vec3(hash_to_float(cell_hash + 11u), hash_to_float(cell_hash + 23u), hash_to_float(cell_hash + 37u));
				vec3 q_dir = normalize(vec3(cell) + offset);
				float mu = dot(dir, q_dir);
				if (mu <= 0.985) continue;
				float sep_sq = 2.0 * max(0.0, 1.0 - mu);
				float j_theta = hash_to_float(cell_hash + 41u) * PI_F;
				float j_phi = hash_to_float(cell_hash + 47u) * TWO_PI_F;
				vec3 jet_axis = vec3(sin(j_theta) * cos(j_phi), sin(j_theta) * sin(j_phi), cos(j_theta));
				float cos_view = abs(dot(dir, jet_axis));
				float doppler = clamp(1.0 / (gamma * (1.0 - beta * cos_view)), 0.1, 10.0);
				float boost = doppler * doppler * doppler;
				float core_flux = exp(-sep_sq / (2.0 * q_core * q_core)) * q_bright * 1.5;
				float d_dot_jet = dot(dir - q_dir, jet_axis);
				float perp_sq = max(sep_sq - d_dot_jet * d_dot_jet, 0.0);
				float jet_w = q_core + abs(d_dot_jet) * tan(open_rad);
				float jet_prof = exp(-perp_sq / (2.0 * jet_w * jet_w)) * exp(-abs(d_dot_jet) / q_jlen);
				float knot = 0.8 + 0.2 * cos(abs(d_dot_jet) * 160.0);
				float jet_flux = jet_prof * knot * q_jint * q_bright * boost * 0.4;
				float max_supp = max(q_jlen * 2.0, q_core * 8.0);
				float window = clamp(1.0 - sep_sq / (max_supp * max_supp), 0.0, 1.0);
				float total = (core_flux + jet_flux) * window * window;
				accum += vec3(total * 0.90, total * 1.10, total * 1.60);
			}
		}
	}
	return accum;
}

vec3 sample_pulsars_gpu(vec3 dir) {
	float p_bright = SKY_F(pc.sky.pulsar_brightness);
	if (pc.sky.pulsar_enabled == 0u || p_bright <= 0.0) return vec3(0.0);
	float p_dens = SKY_F(pc.sky.pulsar_density);
	float grid_res = clamp(6.0 * sqrt(clamp(p_dens, 0.01, 10.0)), 4.0, 36.0);
	vec3 p = dir * grid_res;
	ivec3 c = ivec3(floor(p));
	uint base_seed = pc.sky.seed ^ 0x4f1bbcdu;
	float presence_thresh = clamp(1.0 - p_dens * 0.06, 0.05, 0.99);
	float tilt_rad = SKY_F(pc.sky.pulsar_magnetic_tilt_deg) * (PI_F / 180.0);
	float p_rate = SKY_F(pc.sky.pulsar_pulse_rate);
	float p_spread = SKY_F(pc.sky.pulsar_frequency_spread);
	float t_sec = SKY_F(pc.sky.time_seconds);
	float beam_rad = max(SKY_F(pc.sky.pulsar_beam_width_deg), 0.5) * (PI_F / 180.0);
	float pwn_scale = max(SKY_F(pc.sky.pulsar_wind_nebula_scale), 0.0005);
	float pwn_int = SKY_F(pc.sky.pulsar_wind_nebula_intensity);

	vec3 accum = vec3(0.0);
	for (int dz = -1; dz <= 1; ++dz) {
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				ivec3 cell = c + ivec3(dx, dy, dz);
				uint cell_hash = uint(cell.x * 73856093 ^ cell.y * 19349663 ^ cell.z * 83492791) ^ base_seed;
				if (hash_to_float(cell_hash) <= presence_thresh) continue;
				vec3 offset = vec3(hash_to_float(cell_hash + 11u), hash_to_float(cell_hash + 23u), hash_to_float(cell_hash + 37u));
				vec3 p_dir = normalize(vec3(cell) + offset);
				float mu = dot(dir, p_dir);
				if (mu <= 0.996) continue;
				float sep_sq = 2.0 * max(0.0, 1.0 - mu);
				float spin_t = hash_to_float(cell_hash + 49u) * PI_F;
				float spin_p = hash_to_float(cell_hash + 53u) * TWO_PI_F;
				vec3 spin_axis = vec3(sin(spin_t) * cos(spin_p), sin(spin_t) * sin(spin_p), cos(spin_t));
				float freq_jitter = exp((hash_to_float(cell_hash + 83u) - 0.5) * p_spread * 2.0);
				float sweep_phase = mod(t_sec * p_rate * freq_jitter + hash_to_float(cell_hash + 61u), 1.0) * TWO_PI_F;
				vec3 u1 = (abs(spin_axis.z) < 0.9) ? normalize(vec3(-spin_axis.y, spin_axis.x, 0.0)) : normalize(vec3(0.0, -spin_axis.z, spin_axis.y));
				vec3 u2 = cross(spin_axis, u1);
				vec3 beam_vec = cos(tilt_rad) * spin_axis + sin(tilt_rad) * (cos(sweep_phase) * u1 + sin(sweep_phase) * u2);
				float mu_beam = abs(dot(dir, beam_vec));
				float beam_duty = exp(-(2.0 * max(0.0, 1.0 - mu_beam)) / (2.0 * beam_rad * beam_rad));
				float core = exp(-sep_sq / (2.0 * 0.0004 * 0.0004)) * p_bright * 1.8;
				float d_dot_s = dot(dir - p_dir, spin_axis);
				float pwn_perp_sq = max(sep_sq - d_dot_s * d_dot_s, 0.0);
				float pwn_flux = exp(-pwn_perp_sq / (2.0 * pwn_scale * pwn_scale)) * exp(-abs(d_dot_s) / (pwn_scale * 0.4)) * pwn_int * p_bright * 0.5;
				float total = core * beam_duty + pwn_flux;
				accum += vec3(total * 0.70, total * 1.30, total * 1.15);
			}
		}
	}
	return accum;
}

vec3 sample_supernova_remnants_gpu(vec3 dir) {
	float s_bright = SKY_F(pc.sky.snr_brightness);
	if (pc.sky.snr_enabled == 0u || s_bright <= 0.0) return vec3(0.0);
	float s_dens = SKY_F(pc.sky.snr_density);
	float grid_res = clamp(6.0 * sqrt(clamp(s_dens, 0.01, 10.0)), 4.0, 36.0);
	vec3 p = dir * grid_res;
	ivec3 c = ivec3(floor(p));
	uint base_seed = pc.sky.seed ^ 0x7a31b9efu;
	float presence_thresh = clamp(1.0 - s_dens * 0.06, 0.05, 0.99);
	float s_morph = SKY_F(pc.sky.snr_morphology_variety);
	float s_size = SKY_F(pc.sky.snr_size);
	float s_age = SKY_F(pc.sky.snr_expansion_age);
	float s_fscale = SKY_F(pc.sky.snr_filament_scale);
	float s_asym = SKY_F(pc.sky.snr_asymmetry);
	float s_sthick = SKY_F(pc.sky.snr_shell_thickness);
	float s_iglow = SKY_F(pc.sky.snr_interior_glow);
	float c_var = clamp(SKY_F(pc.sky.snr_color_variation), 0.0, 2.0);

	vec3 accum = vec3(0.0);
	for (int dz = -1; dz <= 1; ++dz) {
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				ivec3 cell = c + ivec3(dx, dy, dz);
				uint cell_hash = uint(cell.x * 73856093 ^ cell.y * 19349663 ^ cell.z * 83492791) ^ base_seed;
				if (hash_to_float(cell_hash) <= presence_thresh) continue;
				vec3 offset = vec3(hash_to_float(cell_hash + 11u), hash_to_float(cell_hash + 23u), hash_to_float(cell_hash + 37u));
				vec3 snr_dir = normalize(vec3(cell) + offset);
				float mu = dot(dir, snr_dir);
				if (mu <= 0.992) continue;
				float sep_sq = 2.0 * max(0.0, 1.0 - mu);
				float morph_rnd = hash_to_float(cell_hash + 67u);
				vec3 elong_axis = normalize(vec3(hash_to_float(cell_hash + 71u) - 0.5, hash_to_float(cell_hash + 73u) - 0.5, hash_to_float(cell_hash + 79u) - 0.5));
				float elong_proj = dot(dir - snr_dir, elong_axis);
				float elong_scale = 1.0 + (morph_rnd - 0.5) * s_morph * 1.1;
				float base_rad = max(s_size * (0.8 + 0.4 * s_age) * elong_scale, 0.003);
				float dist = sqrt(max(sep_sq + elong_proj * elong_proj * (elong_scale * elong_scale - 1.0), 0.0));
				if (dist > base_rad * 2.2) continue;

				float turb = surface_fbm(dir * s_fscale * 30.0, 3u, 0.6);
				float pert_rad = base_rad * (1.0 + s_asym * 0.35 * turb);
				float shell_thick = max(s_sthick * base_rad, 0.0005);
				float diff = abs(dist - pert_rad);
				float shell_flux = exp(-(diff * diff) / (2.0 * shell_thick * shell_thick)) * s_bright * 1.5;
				float interior_boost = (morph_rnd > 0.5) ? 1.6 : 0.4;
				float interior_flux = (dist < pert_rad) ? (exp(-dist / pert_rad) * s_iglow * s_bright * interior_boost) : 0.0;
				float max_rad = base_rad * 1.6;
				float window = clamp(1.0 - sep_sq / (max_rad * max_rad), 0.0, 1.0);
				float hermite = window * window;

				float col_seed = hash_to_float(cell_hash + 83u);
				vec3 var_shell = (col_seed < 0.33) ? vec3(0.45, 1.45, 1.05) : ((col_seed < 0.66) ? vec3(1.65, 0.40, 0.55) : vec3(1.45, 1.15, 0.35));
				vec3 var_int = (col_seed < 0.33) ? vec3(0.25, 0.85, 1.45) : ((col_seed < 0.66) ? vec3(1.35, 0.70, 0.30) : vec3(0.95, 0.40, 1.35));
				vec3 shell_col = mix(vec3(pc.sky.snr_shell_color[0], pc.sky.snr_shell_color[1], pc.sky.snr_shell_color[2]), var_shell, 0.5 * c_var);
				vec3 int_col = mix(vec3(pc.sky.snr_interior_color[0], pc.sky.snr_interior_color[1], pc.sky.snr_interior_color[2]), var_int, 0.5 * c_var);
				accum += (shell_flux * shell_col + interior_flux * int_col) * hermite;
			}
		}
	}
	return accum;
}

vec4 sample_celestial_grid_gpu(vec3 dir, float fov_rad) {
	float g_op = SKY_F(pc.sky.grid_opacity);
	float gc_op = SKY_F(pc.sky.grid_cell_opacity);
	if (pc.sky.grid_enabled == 0u || (g_op <= 0.0 && gc_op <= 0.0)) return vec4(0.0);
	float d2r = PI_F / 180.0;
	float dec = asin(clamp(dir.z, -1.0, 1.0));
	float ra = atan(dir.y, dir.x);
	float spacing = max(SKY_F(pc.sky.grid_spacing_deg), 0.1) * d2r;
	float pixel_footprint = max(fov_rad / 1080.0, 1e-7);
	float cos_dec = max(cos(dec), 1e-4);

	vec3 accum_col = vec3(0.0);
	float accum_alpha = 0.0;

	if (pc.sky.grid_cell_fill_mode != 0u && gc_op > 0.0) {
		float dec_shifted = dec + PI_F * 0.5;
		float ra_shifted = (ra < 0.0) ? (ra + TWO_PI_F) : ra;
		int cell_dec = int(floor(dec_shifted / spacing));
		int cell_ra = int(floor(ra_shifted / spacing));
		int num_cols = clamp(int(pc.sky.grid_cell_color_count), 1, 16);
		int picked_index = 0;
		if (pc.sky.grid_cell_fill_mode == 1u) picked_index = ((cell_dec + cell_ra) % 2 + 2) % 2;
		else if (pc.sky.grid_cell_fill_mode == 2u) picked_index = ((cell_dec + 2 * cell_ra) % num_cols + num_cols) % num_cols;
		else if (pc.sky.grid_cell_fill_mode == 3u) picked_index = (((cell_ra % 2 + 2) % 2) + 2 * ((cell_dec % 2 + 2) % 2)) % num_cols;
		else if (pc.sky.grid_cell_fill_mode == 4u) {
			uint ch = uint((cell_dec + 10000) * 73856093 ^ (cell_ra + 10000) * 19349663) ^ (pc.sky.seed ^ 0x5a17u);
			picked_index = int(hash_to_float(ch) * float(num_cols)) % num_cols;
		}
		accum_col = pc.sky.grid_cell_colors[picked_index].rgb;
		accum_alpha = clamp(gc_op, 0.0, 1.0);
	}

	if (g_op <= 0.0) return vec4(accum_col, accum_alpha);

	float feather = max(pixel_footprint * 0.6, 1e-8);
	float hw_maj = max(SKY_F(pc.sky.grid_major_width), pixel_footprint) * 0.5;
	float hw_min = max(SKY_F(pc.sky.grid_minor_width), pixel_footprint * 0.7) * 0.5;
	float hw_eq = max(SKY_F(pc.sky.grid_equator_width), pixel_footprint) * 0.5;
	float hw_pol = max(SKY_F(pc.sky.grid_polar_width), pixel_footprint) * 0.5;
	float hw_mer = max(SKY_F(pc.sky.grid_meridian_width), pixel_footprint) * 0.5;
	float hw_tick = max(SKY_F(pc.sky.grid_tick_width), pixel_footprint) * 0.5;
	float pole_taper = clamp((spacing * cos_dec - hw_maj * 0.5) / max(hw_maj * 2.5, 1e-6), 0.0, 1.0);

	float dist_dec = abs(mod(dec + spacing * 0.5, spacing) - spacing * 0.5);
	float cov_maj_dec = 1.0 - clamp((dist_dec - (hw_maj - feather)) / (2.0 * feather), 0.0, 1.0);
	float dist_ra = abs(mod(ra + spacing * 0.5, spacing) - spacing * 0.5) * cos_dec;
	float cov_maj_ra = (1.0 - clamp((dist_ra - (hw_maj - feather)) / (2.0 * feather), 0.0, 1.0)) * pole_taper;
	float cov_major = max(cov_maj_dec, cov_maj_ra);

	float cov_sub = 0.0;
	if (pc.sky.grid_subdivisions > 0u) {
		float sub_spacing = spacing / float(pc.sky.grid_subdivisions + 1u);
		float dist_sdec = abs(mod(dec + sub_spacing * 0.5, sub_spacing) - sub_spacing * 0.5);
		float cov_sdec = 1.0 - clamp((dist_sdec - (hw_min - feather)) / (2.0 * feather), 0.0, 1.0);
		float dist_sra = abs(mod(ra + sub_spacing * 0.5, sub_spacing) - sub_spacing * 0.5) * cos_dec;
		float sub_taper = clamp((sub_spacing * cos_dec - hw_min * 0.5) / max(hw_min * 2.5, 1e-6), 0.0, 1.0);
		float cov_sra = (1.0 - clamp((dist_sra - (hw_min - feather)) / (2.0 * feather), 0.0, 1.0)) * sub_taper;
		cov_sub = max(cov_sdec, cov_sra) * 0.75;
	}

	float cov_eq = (pc.sky.grid_show_equator != 0u) ? (1.0 - clamp((abs(dec) - (hw_eq - feather)) / (2.0 * feather), 0.0, 1.0)) * clamp(SKY_F(pc.sky.grid_equator_opacity), 0.0, 1.0) : 0.0;
	float cov_pm = (pc.sky.grid_show_meridians != 0u) ? (1.0 - clamp((abs(mod(ra + PI_F * 0.5, PI_F) - PI_F * 0.5) * cos_dec - (hw_mer - feather)) / (2.0 * feather), 0.0, 1.0)) * pole_taper * clamp(SKY_F(pc.sky.grid_meridian_opacity), 0.0, 1.0) : 0.0;
	float cov_cap = (pc.sky.grid_show_polar_caps != 0u) ? (1.0 - clamp((abs(abs(dec) - (PI_F * 0.5 - spacing)) - (hw_pol - feather)) / (2.0 * feather), 0.0, 1.0)) * clamp(SKY_F(pc.sky.grid_polar_opacity), 0.0, 1.0) : 0.0;
	float cov_ticks = 0.0;
	if (pc.sky.grid_show_ticks != 0u) {
		float tick_spacing = max(SKY_F(pc.sky.grid_tick_interval_deg), 0.1) * d2r;
		float tick_extent = max(SKY_F(pc.sky.grid_tick_length), pixel_footprint * 2.0);
		if (abs(dec) < tick_extent) {
			float dist_tick_ra = abs(mod(ra + tick_spacing * 0.5, tick_spacing) - tick_spacing * 0.5) * cos_dec;
			cov_ticks = max(cov_ticks, (1.0 - clamp((dist_tick_ra - (hw_tick - feather)) / (2.0 * feather), 0.0, 1.0)) * (1.0 - clamp((abs(dec) - (tick_extent - feather)) / (2.0 * feather), 0.0, 1.0)));
		}
		float ra_half_pi_rem = abs(mod(ra + PI_F * 0.25, PI_F * 0.5) - PI_F * 0.25) * cos_dec;
		if (ra_half_pi_rem < tick_extent) {
			float dist_tick_dec = abs(mod(dec + tick_spacing * 0.5, tick_spacing) - tick_spacing * 0.5);
			cov_ticks = max(cov_ticks, (1.0 - clamp((dist_tick_dec - (hw_tick - feather)) / (2.0 * feather), 0.0, 1.0)) * (1.0 - clamp((ra_half_pi_rem - (tick_extent - feather)) / (2.0 * feather), 0.0, 1.0)) * pole_taper);
		}
	}

	float glow_radius = max(hw_maj * 6.0, pixel_footprint * 4.0);
	float glow = max(exp(-dist_dec * dist_dec / (2.0 * glow_radius * glow_radius)), exp(-dist_ra * dist_ra / (2.0 * glow_radius * glow_radius)) * pole_taper) * clamp(SKY_F(pc.sky.grid_glow), 0.0, 10.0);

	if (cov_sub > 0.0) { float a = clamp(cov_sub * g_op, 0.0, 1.0); accum_col = mix(accum_col, vec3(pc.sky.grid_minor_color[0], pc.sky.grid_minor_color[1], pc.sky.grid_minor_color[2]) * 0.85, a); accum_alpha += a * (1.0 - accum_alpha); }
	if (cov_major > 0.0) { float a = clamp(cov_major * g_op, 0.0, 1.0); accum_col = mix(accum_col, vec3(pc.sky.grid_major_color[0], pc.sky.grid_major_color[1], pc.sky.grid_major_color[2]) * (1.0 + glow), a); accum_alpha += a * (1.0 - accum_alpha); }
	if (cov_cap > 0.0) { float a = clamp(cov_cap * g_op, 0.0, 1.0); accum_col = mix(accum_col, vec3(pc.sky.grid_polar_color[0], pc.sky.grid_polar_color[1], pc.sky.grid_polar_color[2]) * 1.1, a); accum_alpha += a * (1.0 - accum_alpha); }
	if (cov_pm > 0.0) { float a = clamp(cov_pm * g_op, 0.0, 1.0); accum_col = mix(accum_col, vec3(pc.sky.grid_meridian_color[0], pc.sky.grid_meridian_color[1], pc.sky.grid_meridian_color[2]) * 1.15, a); accum_alpha += a * (1.0 - accum_alpha); }
	if (cov_eq > 0.0) { float a = clamp(cov_eq * g_op, 0.0, 1.0); accum_col = mix(accum_col, vec3(pc.sky.grid_equator_color[0], pc.sky.grid_equator_color[1], pc.sky.grid_equator_color[2]) * 1.2, a); accum_alpha += a * (1.0 - accum_alpha); }
	if (cov_ticks > 0.0) { float a = clamp(cov_ticks * g_op, 0.0, 1.0); accum_col = mix(accum_col, vec3(pc.sky.grid_tick_color[0], pc.sky.grid_tick_color[1], pc.sky.grid_tick_color[2]) * 1.3, a); accum_alpha += a * (1.0 - accum_alpha); }

	return vec4(accum_col, clamp(accum_alpha, 0.0, 1.0));
}

vec3 sample_panorama(vec3 dir, float fov_rad) {
	float len = length(dir);
	if (len < 1e-12) return vec3(0.0);
	float theta = acos(clamp(dir.z / len, -1.0, 1.0));
	float phi = (dot(dir.xy, dir.xy) > 1e-18) ? atan(dir.y, dir.x) : 0.0;
	float u = fract((phi + PI_F) * (1.0 / TWO_PI_F));
	float v = clamp(theta * (1.0 / PI_F), 0.0, 1.0);
	float texels_per_pixel = (fov_rad / max(float(pc.screen_height), 1.0)) * (float(max(pc.sky_panorama_height, 1u)) / PI_F);
	float lod = clamp(log2(max(texels_per_pixel, 1.0)), 0.0, 12.0);
	return textureLod(panorama_sampler, vec2(u, v), lod).rgb;
}

vec3 sky_rotate_vector(vec3 v, float yaw_deg, float pitch_deg, float roll_deg) {
	float d2r = PI_F / 180.0;
	float cy = cos(yaw_deg * d2r), sy = sin(yaw_deg * d2r);
	float cp = cos(pitch_deg * d2r), sp = sin(pitch_deg * d2r);
	float cr = cos(roll_deg * d2r), sr = sin(roll_deg * d2r);
	float x1 = v.x * cy - v.y * sy;
	float y1 = v.x * sy + v.y * cy;
	float x2 = x1 * cp + v.z * sp;
	float z2 = -x1 * sp + v.z * cp;
	return vec3(x2, y1 * cr - z2 * sr, y1 * sr + z2 * cr);
}

vec3 compute_sky_radiance_f(vec3 dir_in) {
	if (pc.sky.enabled == 0u) return vec3(0.0);
	float dir_len = length(dir_in);
	if (dir_len < 1e-12) return vec3(0.0);
	vec3 unit_dir = dir_in / dir_len;
	float yaw = SKY_F(pc.sky.orientation_yaw_deg);
	if (pc.sky.dynamic_rotation != 0u) {
		yaw = mod(yaw + SKY_F(pc.sky.rotation_rate_deg_s) * SKY_F(pc.sky.time_seconds), 360.0);
	}
	vec3 dir = sky_rotate_vector(unit_dir, yaw, SKY_F(pc.sky.orientation_pitch_deg), SKY_F(pc.sky.orientation_roll_deg));
	float hue_rad = SKY_F(pc.sky.hue_shift_deg) * (PI_F / 180.0);
	float sat = SKY_F(pc.sky.saturation);
	float master = max(SKY_F(pc.sky.master_intensity), 0.0);
	float fov_rad = SKY_F(pc.field_of_view_rad);
	vec3 bg = vec3(pc.sky.background_color[0], pc.sky.background_color[1], pc.sky.background_color[2]);

	vec3 result;
	if (pc.sky_background_source != 0u && pc.sky_panorama_width > 0u && pc.sky_panorama_height > 0u) {
		vec3 panorama_rgb = apply_hue_saturation(sample_panorama(dir, fov_rad), hue_rad, sat);
		result = max((panorama_rgb + bg) * master, vec3(0.0));
	} else if (pc.sky_cache_enabled != 0u && pc.sky.dynamic_motion == 0u && pc.sky_panorama_width > 0u && pc.sky_panorama_height > 0u) {
		vec3 cached_rgb = max(sample_panorama(dir, fov_rad) * master, vec3(0.0));
		result = apply_hue_saturation(cached_rgb, hue_rad, sat);
	} else {
		float fov_deg = fov_rad * (180.0 / PI_F);
		float zoom_factor = clamp(SKY_F(pc.sky.adaptive_fov_reference) / max(fov_deg, 0.05), 1.0, 128.0);
		vec3 accum = bg;
		accum += sample_volumetric_nebulae_gpu(dir, zoom_factor);
		accum += sample_dust_clouds_gpu(dir);
		accum += sample_deep_field_galaxies_gpu(dir);
		accum += sample_star_clusters_gpu(dir, fov_rad);
		if (pc.sky.quasar_enabled != 0u) accum += sample_quasars_gpu(dir);
		if (pc.sky.pulsar_enabled != 0u) accum += sample_pulsars_gpu(dir);
		if (pc.sky.snr_enabled != 0u) accum += sample_supernova_remnants_gpu(dir);
		accum += sample_procedural_stars_gpu(dir, fov_rad);
		accum = max(accum * master, vec3(0.0));
		result = apply_hue_saturation(accum, hue_rad, sat);
	}

	if (pc.sky.grid_enabled != 0u) {
		vec3 grid_dir = sky_rotate_vector(unit_dir, SKY_F(pc.sky.grid_orientation_yaw_deg), SKY_F(pc.sky.grid_orientation_pitch_deg), SKY_F(pc.sky.grid_orientation_roll_deg));
		vec4 grid_sample = sample_celestial_grid_gpu(grid_dir, fov_rad);
		if (grid_sample.a > 0.0) {
			result = mix(result, grid_sample.rgb, grid_sample.a);
		}
	}
	return result;
}

#ifdef RELATIVISTIC_NATIVE_FP64
vec3 compute_sky_radiance(dvec3 dir_d, double sky_rotation_rad) {
	return compute_sky_radiance_f(vec3(dir_d));
}
vec3 compute_sky_radiance(dvec3 dir_d) {
	return compute_sky_radiance_f(vec3(dir_d));
}
#elif defined(RELATIVISTIC_FP32)
vec3 compute_sky_radiance(vec3 dir, float sky_rotation_rad) {
	return compute_sky_radiance_f(dir);
}
vec3 compute_sky_radiance(vec3 dir) {
	return compute_sky_radiance_f(dir);
}
#else
vec3 compute_sky_radiance(ds_vec3 dir_ds, vec2 sky_rotation_rad) {
	return compute_sky_radiance_f(dsv3_to_vec3(dir_ds));
}
vec3 compute_sky_radiance(ds_vec3 dir_ds) {
	return compute_sky_radiance_f(dsv3_to_vec3(dir_ds));
}
#endif
