float complex_hash3(ivec3 p, uint seed) {
	uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u + uint(p.z) * 2147483647u + seed * 1274126177u;
	return hash_to_float(h);
}

float complex_noise3(vec3 p, uint seed) {
	ivec3 i0 = ivec3(floor(p));
	vec3 f = p - vec3(i0);
	vec3 u = f * f * (3.0 - 2.0 * f);
	float c000 = complex_hash3(i0 + ivec3(0, 0, 0), seed) * 2.0 - 1.0;
	float c100 = complex_hash3(i0 + ivec3(1, 0, 0), seed) * 2.0 - 1.0;
	float c010 = complex_hash3(i0 + ivec3(0, 1, 0), seed) * 2.0 - 1.0;
	float c110 = complex_hash3(i0 + ivec3(1, 1, 0), seed) * 2.0 - 1.0;
	float c001 = complex_hash3(i0 + ivec3(0, 0, 1), seed) * 2.0 - 1.0;
	float c101 = complex_hash3(i0 + ivec3(1, 0, 1), seed) * 2.0 - 1.0;
	float c011 = complex_hash3(i0 + ivec3(0, 1, 1), seed) * 2.0 - 1.0;
	float c111 = complex_hash3(i0 + ivec3(1, 1, 1), seed) * 2.0 - 1.0;
	return mix(mix(mix(c000, c100, u.x), mix(c010, c110, u.x), u.y), mix(mix(c001, c101, u.x), mix(c011, c111, u.x), u.y), u.z);
}

float complex_fbm(vec3 p, uint octaves, float roughness, uint seed) {
	float sum = complex_noise3(p, seed);
	float norm = 1.0;
	if (octaves > 1u) {
		float amp = roughness;
		sum += complex_noise3(p * 2.0, seed + 7919u) * amp;
		norm += amp;
		if (octaves > 2u) {
			amp *= roughness;
			sum += complex_noise3(p * 4.0, seed + 15838u) * amp;
			norm += amp;
		}
	}
	return sum / norm;
}

float complex_voronoi_f1(vec3 p, uint seed) {
	ivec3 ip = ivec3(floor(p - 0.5));
	float f1 = 1.0e9;
	for (int i = 0; i < 8; ++i) {
		ivec3 cell = ip + ivec3(i & 1, (i >> 1) & 1, (i >> 2) & 1);
		vec3 pt = vec3(cell) + vec3(complex_hash3(cell, seed), complex_hash3(cell, seed + 131u), complex_hash3(cell, seed + 263u));
		f1 = min(f1, length(pt - p));
	}
	return f1;
}

float complex_smin(float a, float b, float k) {
	float h = clamp(0.5 + 0.5 * (b - a) / max(k, 1e-4), 0.0, 1.0);
	return mix(b, a, h) - k * h * (1.0 - h);
}

float complex_eval_sdf(uint cs_idx, vec3 p) {
	float r = length(p);
	uint formula = complex_shapes[cs_idx].formula;
	float freq = complex_shapes[cs_idx].noise_frequency;
	float amp = complex_shapes[cs_idx].displacement_amplitude;
	uint oct = clamp(complex_shapes[cs_idx].noise_octaves, 1u, 3u);
	uint seed = complex_shapes[cs_idx].seed;
	float roughness = complex_shapes[cs_idx].roughness;
	float sec_param = complex_shapes[cs_idx].secondary_param;
	float tert_param = complex_shapes[cs_idx].tertiary_param;
	float sharpness = complex_shapes[cs_idx].sharpness;
	float crater_density = complex_shapes[cs_idx].crater_density;
	float crater_depth = complex_shapes[cs_idx].crater_depth;

	vec3 u = (r > 1e-5) ? (p / r) : vec3(0.0, 0.0, 1.0);
	vec3 fbm_pos = p * freq;
	uint fbm_seed = seed;
	bool need_fbm = (formula != 5u && formula != 6u && amp > 1e-5);
	vec3 vor_pos = u * freq;
	uint vor_seed = seed;
	bool need_vor = false;

	vec3 q_twist = p;
	if (formula == 0u) {
		fbm_pos = u * freq;
		vor_pos = u * freq * (1.2 + crater_density);
		vor_seed = seed + 97u;
		need_vor = (crater_depth > 1e-5);
	} else if (formula == 1u) {
		fbm_pos = u * freq * 1.7;
		fbm_seed = seed + 17u;
		vor_pos = u * freq * (1.0 + crater_density);
		need_vor = (crater_depth > 1e-5);
	} else if (formula == 4u) {
		if (r < 1e-5) return -1.0;
	} else if (formula == 5u) {
		if (r < 1e-5) return -1.0;
	} else if (formula == 6u) {
		need_vor = (amp > 1e-5);
	} else if (formula == 7u) {
		float twist = sec_param * p.z;
		float c = cos(twist);
		float sn = sin(twist);
		q_twist = vec3(c * p.x - sn * p.y, sn * p.x + c * p.y, p.z);
		fbm_pos = q_twist * freq;
	}

	float fbm_val = need_fbm ? complex_fbm(fbm_pos, oct, roughness, fbm_seed) : 0.0;
	float vf_val = need_vor ? complex_voronoi_f1(vor_pos, vor_seed) : 0.0;

	if (formula == 1u) {
		float bowl = clamp(1.0 - vf_val * 1.8, 0.0, 1.0);
		return r - (1.0 + amp * 0.35 * fbm_val - bowl * bowl * crater_depth);
	}
	if (formula == 2u) {
		float sep = clamp(sec_param, 0.1, 0.85);
		float d1 = length(p - vec3(sep, 0.0, 0.0)) - 0.65;
		float d2 = length(p + vec3(sep, 0.0, 0.0)) - (0.65 * clamp(tert_param, 0.35, 1.0));
		float base = complex_smin(d1, d2, clamp(0.15 * sharpness, 0.02, 0.5));
		return base - amp * 0.35 * fbm_val;
	}
	if (formula == 3u) {
		float minor_r = clamp(sec_param, 0.08, 0.48);
		float d_torus = length(vec2(length(p.xy) - 0.68, p.z)) - minor_r;
		return d_torus - amp * 0.25 * fbm_val;
	}
	if (formula == 4u) {
		float phi = atan(p.y, p.x);
		float theta = asin(clamp(p.z / r, -1.0, 1.0));
		float m_fold = max(sec_param * 4.0, 1.0);
		float n1 = max(sharpness, 0.3);
		float n2 = max(tert_param * 2.0, 0.2);
		float t1 = m_fold * phi * 0.25;
		float s1 = pow(abs(cos(t1)), n2) + pow(abs(sin(t1)), n2);
		float r1 = (s1 > 1e-6) ? pow(s1, -1.0 / n1) : 1.0;
		float t2 = m_fold * theta * 0.25;
		float s2 = pow(abs(cos(t2)), n2) + pow(abs(sin(t2)), n2);
		float r2 = (s2 > 1e-6) ? pow(s2, -1.0 / n1) : 1.0;
		return r - clamp(r1 * r2, 0.25, 1.5) * (1.0 + amp * 0.2 * fbm_val);
	}
	if (formula == 5u) {
		float y20 = 0.5 * (3.0 * u.z * u.z - 1.0);
		float y32 = u.z * (u.x * u.x - u.y * u.y);
		float uz2 = u.z * u.z;
		float y40 = 0.125 * (35.0 * uz2 * uz2 - 30.0 * uz2 + 3.0);
		return r - (1.0 + amp * (sec_param * y20 + tert_param * y32 + 0.3 * y40));
	}
	if (formula == 6u) {
		return r - max(1.0 - amp * pow(vf_val, max(sharpness, 0.5)), 0.35);
	}
	if (formula == 7u) {
		vec3 d = abs(q_twist) - vec3(0.55, 0.45, 0.85);
		float box_sdf = length(max(d, vec3(0.0))) + min(max(d.x, max(d.y, d.z)), 0.0);
		return box_sdf - amp * 0.15 * fbm_val;
	}
	float crater = pow(clamp(1.0 - vf_val * 1.9, 0.0, 1.0), 2.5) * crater_depth;
	return r - max(0.25, 1.0 + amp * fbm_val - crater);
}

vec3 complex_sdf_normal(uint cs_idx, vec3 p, uint quality, float hit_eps, float d_hit) {
	if (quality == 2u) {
		return normalize(p);
	}
	float e = max(hit_eps * 1.5, 0.002);
	if (quality == 1u) {
		return normalize(vec3(
			complex_eval_sdf(cs_idx, p + vec3(e, 0.0, 0.0)) - d_hit,
			complex_eval_sdf(cs_idx, p + vec3(0.0, e, 0.0)) - d_hit,
			complex_eval_sdf(cs_idx, p + vec3(0.0, 0.0, e)) - d_hit
		));
	}
	vec3 k0 = vec3(1.0, -1.0, -1.0);
	vec3 k1 = vec3(-1.0, -1.0, 1.0);
	vec3 k2 = vec3(-1.0, 1.0, -1.0);
	vec3 k3 = vec3(1.0, 1.0, 1.0);
	return normalize(
		k0 * complex_eval_sdf(cs_idx, p + k0 * e) +
		k1 * complex_eval_sdf(cs_idx, p + k1 * e) +
		k2 * complex_eval_sdf(cs_idx, p + k2 * e) +
		k3 * complex_eval_sdf(cs_idx, p + k3 * e)
	);
}

bool mesh_aabb_hit(vec3 orig, vec3 inv_dir, float t_max, uint node_idx) {
	GpuBodyBvhNode n = mesh_bvh_nodes[node_idx];
	vec3 t0 = (vec3(n.min_x, n.min_y, n.min_z) - orig) * inv_dir;
	vec3 t1 = (vec3(n.max_x, n.max_y, n.max_z) - orig) * inv_dir;
	vec3 tmin = min(t0, t1);
	vec3 tmax = max(t0, t1);
	float t_enter = max(max(tmin.x, tmin.y), max(tmin.z, 0.0));
	float t_exit = min(min(tmax.x, tmax.y), min(tmax.z, t_max));
	return t_exit >= t_enter;
}

bool mesh_ray_triangle(vec3 orig, vec3 dir, GpuMeshTriangle tri, float t_max, out float out_t) {
	vec3 e1 = tri.v1.xyz - tri.v0.xyz;
	vec3 e2 = tri.v2.xyz - tri.v0.xyz;
	vec3 p = cross(dir, e2);
	float det = dot(e1, p);
	if (abs(det) < 1e-8) return false;
	float inv_det = 1.0 / det;
	vec3 tv = orig - tri.v0.xyz;
	float u = dot(tv, p) * inv_det;
	if (u < 0.0 || u > 1.0) return false;
	vec3 q = cross(tv, e1);
	float v = dot(dir, q) * inv_det;
	if (v < 0.0 || u + v > 1.0) return false;
	float t = dot(e2, q) * inv_det;
	if (t > 1e-5 && t < t_max) {
		out_t = t;
		return true;
	}
	return false;
}

bool intersect_complex_body_f(
	uint cs_idx,
	vec3 local_origin,
	vec3 local_dir,
	float scale_a,
	float scale_b,
	float scale_c,
	float coverage,
	float max_dist,
	out float out_t,
	out vec3 out_local_pos,
	out vec3 out_local_nrm
) {
	out_t = max_dist;
	out_local_pos = vec3(0.0);
	out_local_nrm = vec3(0.0, 0.0, 1.0);
	GpuComplexShape s = complex_shapes[cs_idx];
	float sa = scale_a * s.axis_scale_x;
	float sb = scale_b * s.axis_scale_y;
	float sc = scale_c * s.axis_scale_z;
	float br = max(s.bound_radius, 0.2);
	vec3 bound_axes = vec3(sa * br, sb * br, sc * br);
	vec3 inv_b2 = 1.0 / (bound_axes * bound_axes);

	float A = dot(local_dir * local_dir, inv_b2);
	float B = 2.0 * dot(local_origin * local_dir, inv_b2);
	float C = dot(local_origin * local_origin, inv_b2) - 1.0;
	float discr = B * B - 4.0 * A * C;
	if (!(A > 1e-30) || !(discr >= 0.0)) return false;

	float sqrt_d = sqrt(discr);
	float t_enter = max((-B - sqrt_d) / (2.0 * A), 1e-6);
	float t_exit = min((-B + sqrt_d) / (2.0 * A), max_dist);
	if (t_exit <= t_enter) return false;

	uint eff_mode = s.render_mode;
	if (pc.body_render_low_power_mode != 0u) {
		eff_mode = 3u;
	} else if (eff_mode == 0u) {
		if (coverage < float(s.lod_proxy_pixel_threshold)) eff_mode = 3u;
		else if (coverage < float(s.lod_full_pixel_threshold)) eff_mode = 2u;
		else eff_mode = 1u;
	}

	if (eff_mode == 3u) {
		out_t = t_enter;
		out_local_pos = local_origin + t_enter * local_dir;
		out_local_nrm = normalize(out_local_pos * inv_b2);
		return true;
	}

	vec3 inv_scales = vec3(1.0 / sa, 1.0 / sb, 1.0 / sc);
	vec3 norm_o = local_origin * inv_scales;
	vec3 scaled_d = local_dir * inv_scales;
	float d_scale = length(scaled_d);
	if (d_scale <= 1e-12) return false;
	vec3 norm_d = scaled_d / d_scale;
	float tn_enter = t_enter * d_scale;
	float tn_exit = t_exit * d_scale;

	if (s.source_type == 1u && s.mesh_triangle_count > 0u) {
		vec3 inv_nd = vec3(
			(abs(norm_d.x) > 1e-12) ? (1.0 / norm_d.x) : ((norm_d.x >= 0.0) ? 1e12 : -1e12),
			(abs(norm_d.y) > 1e-12) ? (1.0 / norm_d.y) : ((norm_d.y >= 0.0) ? 1e12 : -1e12),
			(abs(norm_d.z) > 1e-12) ? (1.0 / norm_d.z) : ((norm_d.z >= 0.0) ? 1e12 : -1e12)
		);
		float best_tn = tn_exit;
		vec3 best_n = vec3(0.0, 0.0, 1.0);
		bool tri_hit = false;
		uint stack[16];
		int sp = 0;
		if (mesh_aabb_hit(norm_o, inv_nd, best_tn, s.mesh_bvh_root)) {
			stack[sp++] = s.mesh_bvh_root;
		}
		while (sp > 0) {
			GpuBodyBvhNode node = mesh_bvh_nodes[stack[--sp]];
			if ((node.count_or_right & 0x80000000u) != 0u) {
				float th;
				GpuMeshTriangle tri = mesh_triangles[node.left_or_first];
				if (mesh_ray_triangle(norm_o, norm_d, tri, best_tn, th)) {
					best_tn = th;
					best_n = tri.normal.xyz;
					tri_hit = true;
				}
			} else if (sp < 14) {
				if (mesh_aabb_hit(norm_o, inv_nd, best_tn, node.left_or_first)) {
					stack[sp++] = node.left_or_first;
				}
				if (mesh_aabb_hit(norm_o, inv_nd, best_tn, node.count_or_right)) {
					stack[sp++] = node.count_or_right;
				}
			}
		}
		if (!tri_hit) return false;
		out_t = best_tn / d_scale;
		out_local_pos = local_origin + out_t * local_dir;
		out_local_nrm = normalize(best_n * inv_scales);
		return true;
	}

	uint steps = (eff_mode == 2u) ? 10u : clamp(s.max_raymarch_steps, 8u, 28u);
	uint n_qual = (eff_mode == 2u) ? max(s.normal_quality, 1u) : s.normal_quality;
	float relax = clamp(s.step_relaxation, 0.25, 1.0);
	float eps = clamp(s.hit_epsilon, 0.0005, 0.05);

	float t_curr = tn_enter;
	float d_prev = complex_eval_sdf(cs_idx, norm_o + t_curr * norm_d);
	float t_prev = t_curr;
	float d_hit = d_prev;
	bool found = (d_prev <= eps);

	if (!found) {
		for (uint i = 0u; i < steps; ++i) {
			float step_len = max(d_prev * relax, eps * 2.0);
			t_prev = t_curr;
			t_curr += step_len;
			if (t_curr > tn_exit) break;
			float d_curr = complex_eval_sdf(cs_idx, norm_o + t_curr * norm_d);
			if (d_curr <= eps) {
				t_curr = mix(t_prev, t_curr, clamp(d_prev / max(d_prev - d_curr, 1e-6), 0.0, 1.0));
				d_hit = 0.0;
				found = true;
				break;
			}
			d_prev = d_curr;
		}
	}
	if (!found) return false;
	out_t = t_curr / d_scale;
	out_local_pos = local_origin + out_t * local_dir;
	out_local_nrm = normalize(complex_sdf_normal(cs_idx, norm_o + t_curr * norm_d, n_qual, eps, d_hit) * inv_scales);
	return true;
}
