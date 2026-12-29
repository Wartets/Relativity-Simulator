vec3 safe_inv_dir(vec3 d) {
	return vec3(
		(abs(d.x) > 1.0e-20) ? (1.0 / d.x) : ((d.x >= 0.0) ? 1.0e20 : -1.0e20),
		(abs(d.y) > 1.0e-20) ? (1.0 / d.y) : ((d.y >= 0.0) ? 1.0e20 : -1.0e20),
		(abs(d.z) > 1.0e-20) ? (1.0 / d.z) : ((d.z >= 0.0) ? 1.0e20 : -1.0e20)
	);
}

bool ray_aabb_hit(vec3 orig, vec3 inv_dir, float t_max, uint node_idx) {
	GpuBodyBvhNode n = bvh_nodes[node_idx];
	vec3 t0 = (vec3(n.min_x, n.min_y, n.min_z) - orig) * inv_dir;
	vec3 t1 = (vec3(n.max_x, n.max_y, n.max_z) - orig) * inv_dir;
	vec3 tmin = min(t0, t1);
	vec3 tmax = max(t0, t1);
	float t_enter = max(max(tmin.x, tmin.y), max(tmin.z, 0.0));
	float t_exit = min(min(tmax.x, tmax.y), min(tmax.z, t_max));
	return t_exit >= t_enter;
}

bool segment_outside_radial_shell(vec3 orig, vec3 dir, float max_dist) {
	if (max_dist >= 1.0e18 || pc.body_radial_max <= pc.body_radial_min) return false;
	float t_closest = clamp(-dot(orig, dir), 0.0, max_dist);
	float r_seg_min = length(orig + dir * t_closest);
	float r_seg_max = max(length(orig), length(orig + dir * max_dist));
	return (r_seg_max < pc.body_radial_min) || (r_seg_min > pc.body_radial_max);
}

#if defined(RELATIVISTIC_NATIVE_FP64) || defined(RELATIVISTIC_FP32)

rvec3 source_spin_axis(uint bi) {
	rvec3 axis = BODY_SPIN_AXIS_R(bi);
	real_t axis_length = length(axis);
	return (axis_length > 1e-12) ? (axis / axis_length) : rvec3(0.0, 0.0, 1.0);
}

void source_frame(rvec3 axis, out rvec3 frame_x, out rvec3 frame_y) {
	rvec3 helper = (abs(axis.z) < 0.9) ? rvec3(0.0, 0.0, 1.0) : rvec3(1.0, 0.0, 0.0);
	frame_x = normalize(cross(helper, axis));
	frame_y = cross(axis, frame_x);
}

bool segment_captured(rvec3 rel_start, rvec3 seg_vec, real_t radius) {
	real_t inverse_radius = 1.0 / max(radius, 1e-12);
	rvec3 s = rel_start * inverse_radius;
	rvec3 d = seg_vec * inverse_radius;
	real_t a_coeff = dot(d, d);
	if (a_coeff <= 1e-30) return false;
	real_t b_coeff = 2.0 * dot(s, d);
	real_t c_coeff = dot(s, s) - 1.0;
	if (c_coeff <= 0.0) return b_coeff < 0.0;
	real_t discriminant = b_coeff * b_coeff - 4.0 * a_coeff * c_coeff;
	if (discriminant < 0.0) return false;
	real_t t_entry = (-b_coeff - sqrt(discriminant)) / (2.0 * a_coeff);
	return t_entry >= 0.0 && t_entry <= 1.0;
}

bool intersect_subsidiary_sources(rvec3 seg_start, rvec3 seg_end, out vec3 out_color, out real_t out_opacity, out bool out_absorbed) {
	out_color = vec3(0.0);
	out_opacity = 0.0;
	out_absorbed = false;
	rvec3 seg_vec = seg_end - seg_start;
	real_t seg_len_sq = dot(seg_vec, seg_vec);
	if (seg_len_sq <= 1e-18) return false;

	bool any_hit = false;
	vec3 rim_total = vec3(0.0);
	for (uint bi = 0u; bi < pc.body_count; ++bi) {
		if (bodies[bi].preset_3d != 8u) continue;
		real_t m = max(BODY_REAL(bi, mass), 1e-9);
		real_t a_star = clamp(BODY_REAL(bi, spin_parameter), -0.9999, 0.9999);
		real_t a_spin = a_star * m;
		real_t rh = m + sqrt(max(m * m - a_spin * a_spin, 0.0));
		rvec3 bpos = BODY_POS_R(bi);

		real_t req = sqrt(rh * rh + a_spin * a_spin);
		rvec3 source_axis = source_spin_axis(bi);
		rvec3 source_fx;
		rvec3 source_fy;
		source_frame(source_axis, source_fx, source_fy);
		rvec3 o = seg_start - bpos;
		rvec3 lo = rvec3(dot(o, source_fx) / req, dot(o, source_fy) / req, dot(o, source_axis) / rh);
		rvec3 lv = rvec3(dot(seg_vec, source_fx) / req, dot(seg_vec, source_fy) / req, dot(seg_vec, source_axis) / rh);
		rvec3 lo_end = lo + lv;
		real_t q_a = dot(lv, lv);
		real_t q_b = 2.0 * dot(lo, lv);
		real_t q_c = dot(lo, lo) - 1.0;
		if (q_c <= 0.0 || dot(lo_end, lo_end) <= 1.0) {
			out_absorbed = true;
			return true;
		}
		real_t discr = q_b * q_b - 4.0 * q_a * q_c;
		if (q_a > 1e-30 && discr >= 0.0) {
			real_t sqrt_discr = sqrt(discr);
			real_t t1 = (-q_b - sqrt_discr) / (2.0 * q_a);
			real_t t2 = (-q_b + sqrt_discr) / (2.0 * q_a);
			if ((t1 >= 0.0 && t1 <= 1.0) || (t2 >= 0.0 && t2 <= 1.0)) {
				out_absorbed = true;
				return true;
			}
		}

		real_t rim_seg_len = sqrt(seg_len_sq);
		real_t rim_t = clamp(-dot(lo, lv) / max(q_a, 1e-30), 0.0, 1.0);
		real_t rim_d = length(lo + rim_t * lv);
		real_t rim_band = 0.12;
		if (rim_d > 1.0 && rim_d < 1.0 + rim_band) {
			real_t rim_ring = 1.0 - (rim_d - 1.0) / rim_band;
			real_t rim_i = rim_ring * rim_ring * min(rim_seg_len / (rim_band * req), 1.0) * 0.35;
			rim_total += vec3(1.0, 0.75, 0.45) * float(rim_i);
		}

		real_t prev_z_rel = lo.z * rh;
		real_t curr_z_rel = lo_end.z * rh;
		real_t z_span = curr_z_rel - prev_z_rel;
		if (prev_z_rel * curr_z_rel <= 0.0 && abs(z_span) > 1e-12) {
			real_t isco = disk_kerr_isco(m, a_spin);
			real_t disk_inner = isco * real_t(max(bodies[bi].disk.inner_radius_scale, 1.0));
			real_t disk_outer = max(real_t(bodies[bi].disk.outer_radius_mass_units) * m, disk_inner * 1.05);
			real_t s_cross = clamp(abs(prev_z_rel) / abs(z_span), 0.0, 1.0);
			rvec3 cross_pos = lo + s_cross * lv;
			real_t cross_x = cross_pos.x * req;
			real_t cross_y = cross_pos.y * req;
			real_t r_cross = sqrt(max(cross_x * cross_x + cross_y * cross_y - a_spin * a_spin, 0.0));
			if (bodies[bi].disk.enabled > 0.5 && r_cross >= disk_inner && r_cross <= disk_outer) {
				rvec3 segment_local = rvec3(lv.x * req, lv.y * req, lv.z * rh);
				real_t l_over_e = -(cross_x * segment_local.y - cross_y * segment_local.x) / max(length(segment_local), 1e-30);
				real_t g_doppler = disk_redshift(m, a_spin, r_cross, l_over_e);
				real_t azimuth = R_ATAN2(cross_y, cross_x) - R_ATAN2(a_spin, max(r_cross, real_t(1e-12)));
				vec3 shaded_rgb;
				real_t shaded_opacity;
				disk_shade(bodies[bi].disk, m, a_spin, disk_inner, disk_outer, r_cross, azimuth, g_doppler, PC_REAL(time), real_t(1.0), shaded_rgb, shaded_opacity);
				out_color = shaded_rgb;
				out_opacity = shaded_opacity;
				any_hit = true;
			}
		}
		real_t capture_radius = max(0.9 * m * (5.196152422706632 - 0.55 * a_star * a_star), req * 1.05);
		if (out_opacity <= 0.0 && segment_captured(o, seg_vec, capture_radius)) {
			out_absorbed = true;
			return true;
		}
	}
	if (rim_total.x + rim_total.y + rim_total.z > 0.0) {
		out_color += rim_total;
		any_hit = true;
	}
	return any_hit;
}

struct LightSample {
	rvec3 direction;
	real_t dist;
	float intensity;
	vec3 color;
	bool lit;
	bool at_origin;
	int source_index;
};

const float EMITTER_THRESHOLD = 1e-3;
const uint BEACON_BODY_ID_BASE = 0xFFFF0000u;

rvec3 body_center(uint bi) {
	return BODY_POS_R(bi);
}

void place_light(inout LightSample s, rvec3 position, rvec3 hit, bool at_origin) {
	rvec3 delta = position - hit;
	real_t d = length(delta);
	s.dist = d;
	s.direction = (d > 1e-9) ? (delta / d) : rvec3(0.0, 0.0, 1.0);
	s.at_origin = at_origin;
}

LightSample resolve_body_light(rvec3 hit, uint self_index) {
	LightSample s;
	s.direction = rvec3(0.0, 0.0, 1.0);
	s.dist = 1.0e30;
	s.intensity = pc.light_intensity;
	s.color = vec3(pc.light_color_r, pc.light_color_g, pc.light_color_b);
	s.lit = true;
	s.at_origin = false;
	s.source_index = -1;

	if (self_index < pc.body_count && bodies[self_index].body_id >= BEACON_BODY_ID_BASE) {
		s.lit = false;
		s.intensity = 1.0;
		s.color = vec3(1.0);
		return s;
	}

	uint mode = min(pc.light_source_mode, 6u);
	if (mode == 6u) {
		s.lit = false;
		return s;
	}

	if (mode == 1u) {
		rvec4 obs_p = PC_OBS_POS();
		place_light(s, spherical_to_cartesian(obs_p.y, obs_p.z, obs_p.w), hit, false);
	} else if (mode == 2u) {
		rvec3 d = rvec3(pc.light_direction_x, pc.light_direction_y, pc.light_direction_z);
		real_t dl = length(d);
		s.direction = (dl > 1e-9) ? (d / dl) : rvec3(0.0, 0.0, 1.0);
	} else if (mode == 3u) {
		place_light(s, rvec3(pc.light_position_x, pc.light_position_y, pc.light_position_z), hit, false);
	} else if (mode == 4u || mode == 5u) {
		int found = -1;
		real_t best = 1.0e30;
		for (uint bi = 0u; bi < pc.body_count; ++bi) {
			if (bi == self_index) continue;
			if (mode == 5u) {
				if (bodies[bi].body_id == pc.light_source_body_id) {
					found = int(bi);
					break;
				}
			} else if (bodies[bi].preset_3d != 8u && BODY_REAL(bi, emission_intensity) > real_t(EMITTER_THRESHOLD) && bodies[bi].emission_illuminates_others != 0u) {
				rvec3 delta = body_center(bi) - hit;
				real_t d2 = dot(delta, delta);
				if (d2 < best) {
					best = d2;
					found = int(bi);
				}
			}
		}
		if (found >= 0) {
			place_light(s, body_center(uint(found)), hit, false);
			s.source_index = found;
			s.color *= body_emission_color(uint(found));
		} else {
			place_light(s, rvec3(0.0), hit, true);
		}
	} else {
		place_light(s, rvec3(0.0), hit, true);
	}

	if (pc.light_attenuation_mode == 1u && s.dist < 5.0e29) {
		real_t ratio = real_t(pc.light_reference_distance) / max(s.dist, 1e-6);
		s.intensity = pc.light_intensity * float(min(ratio * ratio, 64.0));
	}
	return s;
}

bool light_is_occluded(rvec3 hit, LightSample s, uint self_index) {
	if (s.dist < 1e-6) return false;
	uint casters_tested = 0u;
	uint caster_limit = max(pc.body_shadow_caster_limit, 1u);
	real_t horizon_r = PC_REAL(horizon_radius);
	bool use_bvh = (pc.body_bvh_enabled != 0u) && (pc.body_bvh_node_count > 0u) && (pc.body_count >= pc.body_bvh_min_bodies);
	uint bvh_stack[32];
	int bvh_sp = 0;
	vec3 bvh_orig = vec3(hit);
	vec3 bvh_inv_dir = safe_inv_dir(vec3(s.direction));
	float bvh_tmax = float(s.dist);
	if (use_bvh && ray_aabb_hit(bvh_orig, bvh_inv_dir, bvh_tmax, 0u)) {
		bvh_stack[bvh_sp++] = 0u;
	}
	uint linear_bi = 0u;
	while ((use_bvh ? (bvh_sp > 0) : (linear_bi < pc.body_count)) && casters_tested < caster_limit) {
		uint bi;
		if (use_bvh) {
			uint node_idx = bvh_stack[--bvh_sp];
			GpuBodyBvhNode bnode = bvh_nodes[node_idx];
			if ((bnode.count_or_right & 0x80000000u) == 0u) {
				if (bvh_sp < 30) {
					if (ray_aabb_hit(bvh_orig, bvh_inv_dir, bvh_tmax, bnode.left_or_first)) {
						bvh_stack[bvh_sp++] = bnode.left_or_first;
					}
					if (ray_aabb_hit(bvh_orig, bvh_inv_dir, bvh_tmax, bnode.count_or_right)) {
						bvh_stack[bvh_sp++] = bnode.count_or_right;
					}
				}
				continue;
			}
			bi = bnode.left_or_first;
		} else {
			bi = linear_bi++;
		}
		if (bi == self_index || int(bi) == s.source_index || bodies[bi].body_id >= BEACON_BODY_ID_BASE) continue;
		++casters_tested;
		rvec3 to_body = body_center(bi) - hit;
		real_t proj = dot(to_body, s.direction);
		if (proj <= 1e-6 || proj >= s.dist) continue;
		rvec3 closest = s.direction * proj - to_body;
		real_t occluder_radius = max(BODY_REAL(bi, radius), 1e-6) * max(BODY_REAL(bi, oblateness_ratio), 1.0);
		if (dot(closest, closest) < occluder_radius * occluder_radius) return true;
	}
	if (!s.at_origin && horizon_r > 0.0) {
		real_t proj_h = dot(-hit, s.direction);
		if (proj_h > 1e-6 && proj_h < s.dist) {
			rvec3 closest_h = hit + s.direction * proj_h;
			if (dot(closest_h, closest_h) < horizon_r * horizon_r) return true;
		}
	}
	return false;
}

vec3 emitted_irradiance(rvec3 hit, rvec3 nrm, uint self_index, int excluded_index) {
	vec3 total = vec3(0.0);
	real_t reference = real_t(pc.body_emission_lighting_reference_distance);
	real_t gain = real_t(pc.body_emission_lighting_gain);
	uint sources_used = 0u;
	uint source_limit = max(pc.body_emission_source_limit, 1u);
	for (uint bi = 0u; bi < pc.body_count; ++bi) {
		if (sources_used >= source_limit) break;
		if (bi == self_index || int(bi) == excluded_index) continue;
		real_t emission = BODY_REAL(bi, emission_intensity);
		if (bodies[bi].preset_3d == 8u || emission <= real_t(EMITTER_THRESHOLD) || bodies[bi].emission_illuminates_others == 0u) continue;
		++sources_used;
		rvec3 delta = body_center(bi) - hit;
		real_t d = length(delta);
		if (d < 1e-9) continue;
		if (bodies[bi].emission_range > 0.0 && d >= real_t(bodies[bi].emission_range)) continue;
		real_t n_dot_l = dot(nrm, delta) / d;
		if (n_dot_l <= 0.0) continue;
		real_t effective_distance = max(d, max(BODY_REAL(bi, radius), 1e-6));
		real_t ratio = reference / effective_distance;
		real_t falloff_exp = clamp(real_t(bodies[bi].emission_falloff), 0.0, 6.0);
		real_t attenuation = min(R_POW(ratio, falloff_exp), 16.0);
		real_t range_fade = 1.0;
		if (bodies[bi].emission_range > 0.0) {
			real_t edge = real_t(bodies[bi].emission_range);
			real_t t = clamp((d - 0.75 * edge) / max(0.25 * edge, 1e-6), 0.0, 1.0);
			range_fade = 1.0 - t * t * (3.0 - 2.0 * t);
		}
		real_t weight = gain * emission * attenuation * range_fade * n_dot_l;
		total += float(weight) * body_emission_color(bi);
	}
	return total;
}

rvec4 body_orientation(uint bi) {
	rvec4 q = BODY_QUAT_R(bi);
	real_t length_squared = dot(q, q);
	return (length_squared > 1e-24) ? (q * inversesqrt(length_squared)) : rvec4(1.0, 0.0, 0.0, 0.0);
}

rvec3 quat_rotate(rvec4 q, rvec3 v) {
	rvec3 u = q.yzw;
	rvec3 t = 2.0 * cross(u, v);
	return v + q.x * t + cross(u, t);
}

rvec3 quat_rotate_inverse(rvec4 q, rvec3 v) {
	return quat_rotate(rvec4(q.x, -q.yzw), v);
}

real_t atmo_shell_fraction(uint bi) {
	return clamp(real_t(bodies[bi].atmosphere_scale_height) * 5.5, 0.03, 0.75);
}

vec3 evaluate_solar_atmosphere_transmittance(uint bi, rvec3 nrm_r, rvec3 light_dir_r, bool light_lit, bool shadowed) {
	if (!light_lit || shadowed || bodies[bi].atmosphere_detail_level == 0u || bodies[bi].atmosphere_mode == 2u || bodies[bi].atmosphere_mode == 5u) {
		return vec3(1.0);
	}
	vec3 nrm = vec3(nrm_r);
	vec3 light_dir = vec3(light_dir_r);
	float sh = clamp(bodies[bi].atmosphere_scale_height, 0.005, 0.8);
	float sqrt_sh = sqrt(sh);
	float col_factor = atmo_profile_column_factor_f(bodies[bi].atmosphere_profile_type, bodies[bi].atmosphere_adiabatic_index);
	float n0_minus_1 = bodies[bi].atmosphere_refractive_index_n0 * max(bodies[bi].atmosphere_surface_density, 0.0);
	float r_body = max(float(BODY_REAL(bi, radius)), 1.0e-6);
	float c_speed = float(PC_REAL(speed_of_light));
	float g_over_c2 = float(PC_REAL(gravitational_constant)) / max(c_speed * c_speed, 1.0e-12);
	float b_mass = float(BODY_REAL(bi, mass));
	float grav_gm = (b_mass > 0.0) ? (2.0 * b_mass * g_over_c2) : 0.0;
	float dip = (bodies[bi].atmosphere_detail_level >= 3u) ? (n0_minus_1 * sqrt(2.0 / sh) + grav_gm / r_body) : 0.0;
	float mu_sun = dot(nrm, light_dir) + dip;
	float sun_airmass = (mu_sun >= 0.0)
		? (1.0 / max(mu_sun + 0.12 * sqrt_sh, 0.04))
		: ((1.0 + 4.0 * abs(mu_sun)) / max(0.12 * sqrt_sh, 0.04));
	float density = bodies[bi].atmosphere_surface_density * max(float(PC_REAL(body_atmosphere_global_intensity)), 0.0) * (0.25 + 2.0 * float(BODY_REAL(bi, atmosphere_thickness))) * (0.5 + 3.5 * sh) * col_factor;
	vec3 beta_r = vec3(bodies[bi].atmosphere_rayleigh_r, bodies[bi].atmosphere_rayleigh_g, bodies[bi].atmosphere_rayleigh_b) * density;
	vec3 beta_abs = vec3(bodies[bi].atmosphere_absorption_r, bodies[bi].atmosphere_absorption_g, bodies[bi].atmosphere_absorption_b) * density;
	float beta_m = bodies[bi].atmosphere_mie_density * density;
	return exp(-(beta_r + vec3(beta_m) + beta_abs) * (sun_airmass * 0.16));
}

vec3 evaluate_atmosphere_surface(
	uint bi, rvec3 hit_pos, rvec3 ray_dir_r, rvec3 nrm_r,
	rvec3 light_dir_r, vec3 light_color, float light_intensity, bool light_lit, bool shadowed,
	real_t view_dot_n_r, vec3 surf_color
) {
	float atmo_thick = float(BODY_REAL(bi, atmosphere_thickness) * PC_REAL(body_atmosphere_global_intensity));
	vec3 acol = BODY_ATMO_COL_R(bi);
	float aa = BODY_ATMO_ALPHA_R(bi);
	float view_dot_n = float(view_dot_n_r);

	if (bodies[bi].atmosphere_detail_level == 0u) {
		float rim = pow(1.0 - view_dot_n, 3.0);
		return surf_color * (1.0 - rim * aa) + acol * rim * atmo_thick * 2.5;
	}

	vec3 ray_dir = vec3(ray_dir_r);
	vec3 nrm = vec3(nrm_r);
	vec3 light_dir = vec3(light_dir_r);
	bool is_corona = (bodies[bi].atmosphere_mode == 5u);
	float sh = clamp(bodies[bi].atmosphere_scale_height, 0.005, 0.8);
	float sqrt_sh = sqrt(sh);
	float col_factor = atmo_profile_column_factor_f(bodies[bi].atmosphere_profile_type, bodies[bi].atmosphere_adiabatic_index);
	float mu_sun = (light_lit && !is_corona) ? dot(nrm, light_dir) : 1.0;
	float cos_scatter = (light_lit && !is_corona) ? -dot(ray_dir, light_dir) : 0.0;
	float rayleigh_phase = 0.75 * (1.0 + cos_scatter * cos_scatter);
	float g = clamp(bodies[bi].atmosphere_mie_anisotropy, -0.95, 0.95);
	float g2 = g * g;
	float mie_denom = max(1.0 + g2 - 2.0 * g * cos_scatter, 1.0e-4);
	float mie_phase = (1.0 - g2) / (4.0 * PI_F * mie_denom * sqrt(mie_denom));

	float path_airmass = 1.0 / max(view_dot_n + 0.15 * sqrt_sh, 0.04);
	float sun_airmass = (mu_sun >= 0.0)
		? (1.0 / max(mu_sun + 0.12 * sqrt_sh, 0.04))
		: ((1.0 + 4.0 * abs(mu_sun)) / max(0.12 * sqrt_sh, 0.04));
	float density = bodies[bi].atmosphere_surface_density * max(float(PC_REAL(body_atmosphere_global_intensity)), 0.0) * (0.25 + 2.0 * float(BODY_REAL(bi, atmosphere_thickness))) * (0.5 + 3.5 * sh) * col_factor;

	vec3 beta_r = vec3(bodies[bi].atmosphere_rayleigh_r, bodies[bi].atmosphere_rayleigh_g, bodies[bi].atmosphere_rayleigh_b) * density;
	vec3 beta_abs = vec3(bodies[bi].atmosphere_absorption_r, bodies[bi].atmosphere_absorption_g, bodies[bi].atmosphere_absorption_b) * density;
	float beta_m = bodies[bi].atmosphere_mie_density * density;

	float twilight = (!light_lit || is_corona) ? 1.0 : (shadowed ? 0.0 : smoothstep(-0.22 - 0.35 * sh, 0.22, mu_sun));
	float multi_twilight = (!light_lit || is_corona) ? 1.0 : (shadowed ? 0.12 : smoothstep(-0.42 - 0.45 * sh, 0.30, mu_sun));
	bool level2 = (bodies[bi].atmosphere_detail_level >= 2u);
	float corona_gain = is_corona ? max(float(BODY_REAL(bi, emission_intensity)), 0.5) : 1.0;

	vec3 out_col = vec3(0.0);
	for (int c = 0; c < 3; ++c) {
		float ext_c = beta_r[c] + beta_m + beta_abs[c];
		float trans_view = exp(-ext_c * path_airmass * 0.18);
		float trans_sun = (light_lit && !is_corona) ? exp(-ext_c * sun_airmass * 0.16) : 1.0;
		float single_scat = (beta_r[c] * rayleigh_phase + beta_m * mie_phase) * path_airmass * 0.22 * trans_sun * twilight;
		float multi_scat = 0.0;
		if (level2) {
			float omega0 = (beta_r[c] + beta_m) / max(ext_c, 1.0e-5);
			multi_scat = (omega0 / max(1.0 - 0.5 * omega0, 0.2)) * (1.0 - trans_view) * (0.14 * multi_twilight + 0.03);
		}
		float l_col = (light_lit && !is_corona) ? (light_color[c] * light_intensity) : corona_gain;
		out_col[c] = surf_color[c] * trans_view + (single_scat + multi_scat) * l_col * (0.55 + 0.45 * acol[c]);
	}
	return out_col;
}

void evaluate_atmosphere_limb(
	uint bi, rvec3 rel_pos_r, rvec3 ray_dir_r,
	rvec3 light_dir_r, vec3 light_color, float light_intensity, bool light_lit,
	real_t r_norm_min_r, out vec3 out_scatter, out float out_trans_avg
) {
	out_scatter = vec3(0.0);
	out_trans_avg = 1.0;
	float density_base = bodies[bi].atmosphere_surface_density * max(float(PC_REAL(body_atmosphere_global_intensity)), 0.0) * (0.25 + 2.0 * float(BODY_REAL(bi, atmosphere_thickness)));
	if (density_base <= 1.0e-6) return;

	float sh = clamp(bodies[bi].atmosphere_scale_height, 0.005, 0.8);
	float alt_norm = max(float(r_norm_min_r) - 1.0, 0.0);
	float rho_limb;
	float unused_drho;
	atmo_density_and_deriv_f(alt_norm, bodies[bi].atmosphere_profile_type, sh, bodies[bi].atmosphere_adiabatic_index, rho_limb, unused_drho);
	if (rho_limb <= 1.0e-5) return;

	vec3 rel_pos = vec3(rel_pos_r);
	vec3 ray_dir = vec3(ray_dir_r);
	vec3 light_dir = vec3(light_dir_r);
	bool is_corona = (bodies[bi].atmosphere_mode == 5u);
	float col_factor = atmo_profile_column_factor_f(bodies[bi].atmosphere_profile_type, bodies[bi].atmosphere_adiabatic_index);
	float density = density_base * (0.5 + 3.5 * sh) * col_factor;
	float sqrt_sh = sqrt(sh);
	float chapman_limb = sqrt(TWO_PI_F / sh) * rho_limb * 0.22;
	vec3 r_hat = rel_pos / max(length(rel_pos), 1.0e-9);
	float mu_sun = (light_lit && !is_corona) ? dot(r_hat, light_dir) : 1.0;
	float cos_scatter = (light_lit && !is_corona) ? -dot(ray_dir, light_dir) : 0.0;
	float rayleigh_phase = 0.75 * (1.0 + cos_scatter * cos_scatter);
	float g = clamp(bodies[bi].atmosphere_mie_anisotropy, -0.95, 0.95);
	float g2 = g * g;
	float mie_denom = max(1.0 + g2 - 2.0 * g * cos_scatter, 1.0e-4);
	float mie_phase = (1.0 - g2) / (4.0 * PI_F * mie_denom * sqrt(mie_denom));
	float sun_airmass = (mu_sun >= 0.0)
		? (1.0 / max(mu_sun + 0.12 * sqrt_sh, 0.04))
		: ((1.0 + 4.0 * abs(mu_sun)) / max(0.12 * sqrt_sh, 0.04));
	float twilight = (!light_lit || is_corona) ? 1.0 : smoothstep(-0.25 - 0.35 * sh, 0.20, mu_sun);
	float multi_twilight = (!light_lit || is_corona) ? 1.0 : smoothstep(-0.45 - 0.45 * sh, 0.25, mu_sun);
	bool level2 = (bodies[bi].atmosphere_detail_level >= 2u);
	float corona_gain = is_corona ? max(float(BODY_REAL(bi, emission_intensity)), 0.5) : 1.0;

	vec3 beta_r = vec3(bodies[bi].atmosphere_rayleigh_r, bodies[bi].atmosphere_rayleigh_g, bodies[bi].atmosphere_rayleigh_b) * density;
	vec3 beta_abs = vec3(bodies[bi].atmosphere_absorption_r, bodies[bi].atmosphere_absorption_g, bodies[bi].atmosphere_absorption_b) * density;
	float beta_m = bodies[bi].atmosphere_mie_density * density;
	vec3 acol = BODY_ATMO_COL_R(bi);

	float trans_sum = 0.0;
	for (int c = 0; c < 3; ++c) {
		float ext_c = beta_r[c] + beta_m + beta_abs[c];
		float trans_limb = exp(-ext_c * chapman_limb * 0.22);
		float trans_sun = (light_lit && !is_corona) ? exp(-ext_c * sun_airmass * rho_limb * 0.16) : 1.0;
		float omega0 = (beta_r[c] + beta_m) / max(ext_c, 1.0e-5);
		float phase_mix = (beta_r[c] * rayleigh_phase + beta_m * mie_phase) / max(beta_r[c] + beta_m, 1.0e-5);
		float single_s = (1.0 - trans_limb) * omega0 * phase_mix * trans_sun * twilight * 0.65;
		float multi_s = level2 ? ((1.0 - trans_limb) * omega0 * 0.14 * multi_twilight) : 0.0;
		float l_col = (light_lit && !is_corona) ? (light_color[c] * light_intensity) : corona_gain;
		out_scatter[c] = (single_s + multi_s) * l_col * (0.55 + 0.45 * acol[c]);
		trans_sum += trans_limb;
	}
	out_trans_avg = trans_sum / 3.0;
}

void march_curved_refractive_atmosphere(
	uint bi, rvec3 local_origin_r, rvec3 local_dir_r, rvec3 local_light_dir_r,
	vec3 light_color, float light_intensity, bool light_lit,
	real_t scale_a_r, real_t scale_b_r, real_t scale_c_r, real_t max_dist_r,
	out bool crossed_shell, out bool hit_surface, out real_t hit_t,
	out rvec3 surf_local_pos, out rvec3 surf_local_nrm, out rvec3 bent_local_dir,
	out vec3 out_scatter, out vec3 out_transmittance
) {
	crossed_shell = false;
	hit_surface = false;
	hit_t = 1.0e30;
	surf_local_pos = rvec3(0.0);
	surf_local_nrm = rvec3(0.0, 0.0, 1.0);
	bent_local_dir = local_dir_r;
	out_scatter = vec3(0.0);
	out_transmittance = vec3(1.0);

	vec3 local_origin = vec3(local_origin_r);
	vec3 local_dir = vec3(local_dir_r);
	vec3 local_light_dir = vec3(local_light_dir_r);
	float scale_a = float(scale_a_r);
	float scale_b = float(scale_b_r);
	float scale_c = float(scale_c_r);
	float max_dist = float(max_dist_r);

	float sh = clamp(bodies[bi].atmosphere_scale_height, 0.005, 0.8);
	float shell_f = atmo_shell_fraction_f(bi);
	float outer_scale = 1.0 + shell_f;
	float inv_oa2 = 1.0 / (scale_a * outer_scale * scale_a * outer_scale);
	float inv_ob2 = 1.0 / (scale_b * outer_scale * scale_b * outer_scale);
	float inv_oc2 = 1.0 / (scale_c * outer_scale * scale_c * outer_scale);

	float A = local_dir.x * local_dir.x * inv_oa2 + local_dir.y * local_dir.y * inv_ob2 + local_dir.z * local_dir.z * inv_oc2;
	float B = 2.0 * (local_origin.x * local_dir.x * inv_oa2 + local_origin.y * local_dir.y * inv_ob2 + local_origin.z * local_dir.z * inv_oc2);
	float C = local_origin.x * local_origin.x * inv_oa2 + local_origin.y * local_origin.y * inv_ob2 + local_origin.z * local_origin.z * inv_oc2 - 1.0;
	float discr = B * B - 4.0 * A * C;
	if (!(A > 1.0e-30) || !(discr >= 0.0)) return;

	float sqrt_d = sqrt(discr);
	float t_enter = max((-B - sqrt_d) / (2.0 * A), 0.0);
	float t_exit = min((-B + sqrt_d) / (2.0 * A), max_dist);
	if (t_exit <= t_enter + 1.0e-6) return;

	crossed_shell = true;
	float ds = (t_exit - t_enter) / 16.0;
	float inv_a2 = 1.0 / (scale_a * scale_a);
	float inv_b2 = 1.0 / (scale_b * scale_b);
	float inv_c2 = 1.0 / (scale_c * scale_c);
	float r_body = max(float(BODY_REAL(bi, radius)), 1.0e-6);
	float h_scale = sh * r_body;
	float sqrt_sh = sqrt(sh);

	bool is_corona = (bodies[bi].atmosphere_mode == 5u);
	float n0_minus_1 = bodies[bi].atmosphere_refractive_index_n0 * max(bodies[bi].atmosphere_surface_density, 0.0);
	float c_speed = float(PC_REAL(speed_of_light));
	float g_over_c2 = float(PC_REAL(gravitational_constant)) / max(c_speed * c_speed, 1.0e-12);
	float b_mass = float(BODY_REAL(bi, mass));
	float grav_gm = (b_mass > 0.0) ? (2.0 * b_mass * g_over_c2) : 0.0;
	float dip_base = n0_minus_1 * sqrt(2.0 / sh) + grav_gm / r_body;
	float col_factor = atmo_profile_column_factor_f(bodies[bi].atmosphere_profile_type, bodies[bi].atmosphere_adiabatic_index);
	vec3 disp_w = vec3(0.97, 1.00, 1.045);

	float density = bodies[bi].atmosphere_surface_density * max(float(PC_REAL(body_atmosphere_global_intensity)), 0.0) * (0.25 + 2.0 * float(BODY_REAL(bi, atmosphere_thickness))) * (0.5 + 3.5 * sh) * col_factor;
	vec3 beta_r = vec3(bodies[bi].atmosphere_rayleigh_r, bodies[bi].atmosphere_rayleigh_g, bodies[bi].atmosphere_rayleigh_b) * density;
	vec3 beta_abs = vec3(bodies[bi].atmosphere_absorption_r, bodies[bi].atmosphere_absorption_g, bodies[bi].atmosphere_absorption_b) * density;
	float beta_m = bodies[bi].atmosphere_mie_density * density;
	float g = clamp(bodies[bi].atmosphere_mie_anisotropy, -0.95, 0.95);
	float g2 = g * g;
	float corona_gain = is_corona ? max(float(BODY_REAL(bi, emission_intensity)), 0.5) : 1.0;
	vec3 acol = BODY_ATMO_COL_R(bi);

	vec3 p = local_origin + t_enter * local_dir;
	vec3 d = local_dir;
	vec3 trans = vec3(1.0);
	vec3 accum = vec3(0.0);
	float r_norm_curr = sqrt(p.x * p.x * inv_a2 + p.y * p.y * inv_b2 + p.z * p.z * inv_c2);
	float hit_t_f = 1.0e30;
	vec3 surf_pos_f = vec3(0.0);

	for (int s = 0; s < 16; ++s) {
		if (r_norm_curr <= 1.0 + 1.0e-6) {
			hit_surface = true;
			hit_t_f = t_enter + float(s) * ds;
			surf_pos_f = p;
			break;
		}
		if (s > 0 && r_norm_curr > outer_scale * 1.01) {
			break;
		}
		float r_curr = max(length(p), 1.0e-6);
		vec3 r_hat = p / r_curr;
		float rho_rel;
		float drho_dh;
		atmo_density_and_deriv_f(max(r_norm_curr - 1.0, 0.0), bodies[bi].atmosphere_profile_type, sh, bodies[bi].atmosphere_adiabatic_index, rho_rel, drho_dh);

		float n_val = 1.0 + n0_minus_1 * rho_rel;
		float dn_dr = n0_minus_1 * (drho_dh / r_body);
		float grav_bend = grav_gm / max(r_curr * r_curr, 1.0e-6);
		float bend_strength = (dn_dr / max(n_val, 1.0) - grav_bend) * ds;
		vec3 perp_r = r_hat - dot(r_hat, d) * d;
		d = normalize(d + bend_strength * perp_r);

		vec3 p_next = p + d * ds;
		float r_norm_next = sqrt(p_next.x * p_next.x * inv_a2 + p_next.y * p_next.y * inv_b2 + p_next.z * p_next.z * inv_c2);

		float step_frac = 1.0;
		bool hitting_now = false;
		if (r_norm_next <= 1.0) {
			step_frac = clamp((r_norm_curr - 1.0) / max(r_norm_curr - r_norm_next, 1.0e-6), 0.0, 1.0);
			hitting_now = true;
		}
		float ds_eff = ds * step_frac;

		if (rho_rel > 1.0e-6 && ds_eff > 1.0e-7 && (r_norm_curr - 1.0) <= shell_f * 1.02) {
			float cos_scatter = (light_lit && !is_corona) ? -dot(d, local_light_dir) : 0.0;
			float rayleigh_phase = 0.75 * (1.0 + cos_scatter * cos_scatter);
			float mie_denom = max(1.0 + g2 - 2.0 * g * cos_scatter, 1.0e-4);
			float mie_phase = (1.0 - g2) / (4.0 * PI_F * mie_denom * sqrt(mie_denom));
			float mu_local = (light_lit && !is_corona) ? dot(r_hat, local_light_dir) : 1.0;
			float ds_norm = (ds_eff / max(h_scale, 1.0e-6)) * rho_rel * 0.20;

			for (int c = 0; c < 3; ++c) {
				float mu_eff = mu_local + dip_base * disp_w[c] * rho_rel;
				float sun_path = (mu_eff >= 0.0)
					? (1.0 / max(mu_eff + 0.12 * sqrt_sh, 0.04))
					: ((1.0 + 3.5 * abs(mu_eff)) / max(0.12 * sqrt_sh, 0.04));
				float twilight = (!light_lit || is_corona) ? 1.0 : smoothstep(-0.28 - 0.35 * sh, 0.22, mu_eff);
				float ext_c = beta_r[c] + beta_m + beta_abs[c];
				float dtau = ext_c * ds_norm;
				float tau_sun = (light_lit && !is_corona) ? (ext_c * sun_path * rho_rel * 0.14) : 0.0;
				float in_s = (beta_r[c] * rayleigh_phase + beta_m * mie_phase) * ds_norm * exp(-tau_sun) * twilight;
				float l_col = (light_lit && !is_corona) ? (light_color[c] * light_intensity) : corona_gain;
				accum[c] += trans[c] * in_s * l_col * (0.5 + 0.5 * acol[c]);
				trans[c] *= exp(-dtau);
			}
		}

		if (hitting_now) {
			hit_surface = true;
			hit_t_f = t_enter + (float(s) + step_frac) * ds;
			surf_pos_f = p + d * ds_eff;
			break;
		}
		p = p_next;
		r_norm_curr = r_norm_next;
	}

	if (hit_surface) {
		hit_t = real_t(hit_t_f);
		surf_local_pos = rvec3(surf_pos_f);
		vec3 ln = vec3(surf_pos_f.x * inv_a2, surf_pos_f.y * inv_b2, surf_pos_f.z * inv_c2);
		float nl = length(ln);
		surf_local_nrm = (nl > 1.0e-12) ? rvec3(ln / nl) : rvec3(0.0, 0.0, 1.0);
	}
	bent_local_dir = rvec3(d);
	out_scatter = accum;
	out_transmittance = trans;
}

struct BodyHitGeom {
	bool hit;
	uint bi;
	real_t t;
	rvec3 ray_pos;
	rvec3 ray_dir;
	rvec3 nrm;
	rvec3 local_hit;
	rvec3 local_nrm;
	rvec4 body_q;
	real_t radius;
	real_t scale_a;
	real_t scale_b;
	real_t scale_c;
	real_t coverage;
	bool is_point_lod;
	bool is_simple_lod;
	bool march_handled_atmo;
	vec3 march_scatter;
	vec3 march_trans;
};

vec3 shade_body_hit(BodyHitGeom g) {
	uint bi = g.bi;
	uint lighting_detail = min(pc.body_lighting_detail, 2u);
	bool enable_atmo = (pc.render_flags & (1u << 15)) != 0u;
	rvec3 hit_pos = g.ray_pos + g.ray_dir * g.t;
	rvec3 nrm = g.nrm;
	vec3 surf = BODY_SURF_COL_R(bi);
	vec3 surface_emissive = vec3(0.0);
	float surface_city_speckle = 0.0;
	float surface_layer_cover = 0.0;
	real_t view_dot_n = max(0.0, dot(-g.ray_dir, nrm));
	LightSample body_light = resolve_body_light(hit_pos, bi);
	real_t raw_ndl = body_light.lit ? dot(nrm, body_light.direction) : 1.0;
	bool photo_surface = (bodies[bi].surface_texture_mode >= 13u) && (pc.body_render_low_power_mode == 0u);
	float terminator_softness = photo_surface ? max(pc.light_terminator_softness, float(bodies[bi].earth_terminator_softness)) : pc.light_terminator_softness;
	bool shadowed = false;
	if (!g.is_point_lod && lighting_detail != 0u && body_light.lit && raw_ndl > -real_t(terminator_softness) && (pc.render_flags & (1u << 16)) != 0u) {
		shadowed = light_is_occluded(hit_pos, body_light, bi);
	}
	real_t effective_sun_facing = shadowed ? -1.0 : raw_ndl;

	if (!g.is_simple_lod || photo_surface) {
		vec3 radial_pos = normalize(vec3(g.local_hit.x / g.scale_a, g.local_hit.y / g.scale_b, g.local_hit.z / g.scale_c));
		surf = shade_body_surface(bi, radial_pos, float(effective_sun_facing), float(view_dot_n), surface_emissive, surface_city_speckle, surface_layer_cover, float(g.coverage) * 6.28318531);
	}

	vec3 solar_atmo_trans = (!g.is_simple_lod && enable_atmo)
		? evaluate_solar_atmosphere_transmittance(bi, nrm, body_light.direction, body_light.lit, shadowed)
		: vec3(1.0);
	vec3 light_factor = vec3(1.0);
	vec3 specular_add = vec3(0.0);
	if (!g.is_point_lod) {
		float lit_amount = body_light.lit ? (shadowed ? 0.0 : wrapped_diffuse(float(raw_ndl), terminator_softness)) : 1.0;
		float ambient_level = body_light.lit ? pc.light_ambient : 0.0;
		light_factor = vec3(ambient_level) + body_light.color * solar_atmo_trans * (lit_amount * body_light.intensity);
		if (pc.body_emission_lighting_enabled != 0u && lighting_detail != 0u) {
			light_factor += emitted_irradiance(hit_pos, nrm, bi, body_light.source_index);
		}
		if (lighting_detail != 0u && body_light.lit && !shadowed && raw_ndl > 0.0) {
			rvec3 half_vec = body_light.direction - g.ray_dir;
			real_t half_len = length(half_vec);
			if (half_len > 1e-9) {
				real_t spec_dot = max(0.0, dot(nrm, half_vec / half_len));
				real_t rough = clamp(BODY_REAL(bi, specular_roughness), 0.0, 1.0);
				real_t shininess = 4.0 + (1.0 - rough) * 80.0;
				float spec = pow(float(spec_dot), float(shininess)) * float((1.0 - rough) * 0.6);
				specular_add = body_light.color * solar_atmo_trans * (spec * body_light.intensity * pc.light_specular_scale);
			}
		}
	}
	float self_glow = float(max(BODY_REAL(bi, emission_intensity), 0.0)) * max(bodies[bi].emission_self_glow, 0.0);
	light_factor += vec3(self_glow);
	surf = surf * light_factor + specular_add;
	if (!g.is_point_lod && bodies[bi].thermal_inertia > 0.0) {
		rvec3 ax = quat_rotate(g.body_q, source_spin_axis(bi));
		real_t ax_l = length(ax);
		ax = (ax_l > 1e-9) ? (ax / ax_l) : rvec3(0.0, 0.0, 1.0);
		float lag_f = bodies[bi].thermal_phase_lag_rad;
		real_t c_lag = real_t(cos(lag_f));
		real_t s_lag = real_t(sin(lag_f));
		rvec3 l_lag = body_light.direction * c_lag + cross(ax, body_light.direction) * s_lag + ax * dot(ax, body_light.direction) * (1.0 - c_lag);
		real_t thermal_ndl = body_light.lit ? dot(nrm, l_lag) : 1.0;
		float cond = clamp(bodies[bi].surface_conductivity, 0.0, 1.0);
		float ret = clamp(bodies[bi].night_heat_retention, 0.0, 1.0);
		float therm_wrap = float(clamp((thermal_ndl + 0.15 + 0.65 * real_t(cond)) / (1.15 + 0.65 * real_t(cond)), 0.0, 1.0));
		float residual_heat = (ret * 0.55 + (1.0 - ret * 0.55) * therm_wrap) * bodies[bi].thermal_inertia;
		real_t b_temp = BODY_REAL(bi, temperature);
		real_t eff_temp = b_temp * (0.65 + 0.75 * real_t(residual_heat)) + real_t(bodies[bi].tidal_heating_power) * 180.0;
		vec3 planck_col = body_blackbody_rgb(float(eff_temp));
		float hot_emit = clamp(float((eff_temp - 550.0) / 1400.0), 0.0, 3.0) * residual_heat;
		float warm_ir = residual_heat * float(clamp(b_temp / 1500.0, 0.02, 0.35)) * 0.32;
		surf += planck_col * hot_emit + vec3(1.10, 0.42, 0.12) * warm_ir;
	}
	if (!g.is_point_lod && bodies[bi].tidal_heating_power > 0.0) {
		float f_scale = clamp(bodies[bi].geothermal_fissure_scale, 0.5, 64.0);
		vec3 fp = vec3(g.local_nrm) * f_scale;
		float fn1 = abs(surface_fbm(fp, 3u, 0.55));
		float fn2 = abs(surface_fbm(fp * 1.9 + vec3(13.7, -7.1, 5.3), 2u, 0.5));
		float crack = pow(clamp(1.0 - min(fn1, fn2) * 2.8, 0.0, 1.0), 4.0);
		float hp = float(real_t(bodies[bi].tidal_heating_power) * (0.75 + 0.5 * real_t(clamp(bodies[bi].tidal_love_k2, 0.0, 1.5)) * max(1.0 - g.local_nrm.z * g.local_nrm.z, 0.0)));
		float fissure_emit = crack * hp * bodies[bi].geothermal_fissure_glow;
		float crustal_ir = hp * 0.14;
		surf += vec3(1.55, 0.62, 0.14) * fissure_emit + vec3(1.10, 0.28, 0.04) * crustal_ir;
	}
	if (!g.is_point_lod) {
		real_t night_gain = clamp(1.0 - max(0.0, effective_sun_facing) * 5.0, 0.0, 1.0) * real_t(1.0 - surface_layer_cover);
		float city_glow = float(night_gain * BODY_REAL(bi, night_side_light_intensity)) * surface_city_speckle;
		surf += vec3(1.1, 0.95, 0.6) * city_glow;
	}
	surf += surface_emissive * (photo_surface ? (1.0 + self_glow) : 1.0);

	if ((pc.render_flags & (1u << 13)) != 0u) {
		rvec3 vel = BODY_VEL_R(bi);
		real_t v_sq = dot(vel, vel);
		if (v_sq > 1e-12) {
			real_t beta = min(sqrt(v_sq), 0.9999);
			real_t beta_dot_n = dot(vel, g.ray_dir) / beta;
			real_t gamma = 1.0 / sqrt(1.0 - beta * beta);
			real_t doppler = 1.0 / (gamma * (1.0 - beta * beta_dot_n));
			float d_factor = float(clamp(doppler * doppler * doppler, 0.1, 10.0));
			surf *= d_factor;
		}
	}

	real_t b_mass_r = BODY_REAL(bi, mass);
	if ((pc.render_flags & (1u << 14)) != 0u && b_mass_r > 0.0) {
		real_t z_factor = sqrt(max(1.0 - 2.0 * b_mass_r / g.radius, 0.05));
		surf *= vec3(float(z_factor), float(z_factor * 0.9), float(z_factor * 0.7));
	}

	if (enable_atmo && !g.is_simple_lod && bodies[bi].atmosphere_mode != 2u) {
		if (g.march_handled_atmo) {
			surf = surf * g.march_trans + g.march_scatter;
		} else {
			surf = evaluate_atmosphere_surface(
				bi, hit_pos, g.ray_dir, nrm,
				body_light.direction, body_light.color, body_light.intensity, body_light.lit, shadowed,
				view_dot_n, surf
			);
		}
	}

	if (any(isnan(surf)) || any(isinf(surf))) surf = vec3(0.0);
	return clamp(surf, 0.0, 10.0);
}

bool intersect_bodies_geom(rvec3 ray_pos, rvec3 ray_dir, real_t max_dist, out BodyHitGeom out_geom, out vec4 out_limb_rgba, inout rvec3 inout_ray_dir) {
	out_geom.hit = false;
	out_geom.bi = 0u;
	out_geom.t = max_dist;
	out_geom.ray_pos = ray_pos;
	out_geom.ray_dir = ray_dir;
	out_geom.nrm = rvec3(0.0, 0.0, 1.0);
	out_geom.local_hit = rvec3(0.0);
	out_geom.local_nrm = rvec3(0.0, 0.0, 1.0);
	out_geom.body_q = rvec4(1.0, 0.0, 0.0, 0.0);
	out_geom.radius = 1.0;
	out_geom.scale_a = 1.0;
	out_geom.scale_b = 1.0;
	out_geom.scale_c = 1.0;
	out_geom.coverage = 0.0;
	out_geom.is_point_lod = false;
	out_geom.is_simple_lod = false;
	out_geom.march_handled_atmo = false;
	out_geom.march_scatter = vec3(0.0);
	out_geom.march_trans = vec3(1.0);

	bool hit_any = false;
	real_t best_t = max_dist;
	out_limb_rgba = vec4(0.0, 0.0, 0.0, 1.0);
	bool enable_atmo = (pc.render_flags & (1u << 15)) != 0u;
	real_t global_atmo = PC_REAL(body_atmosphere_global_intensity);
	real_t fov_r = PC_REAL(field_of_view_rad);

	bool use_bvh = (pc.body_bvh_enabled != 0u) && (pc.body_bvh_node_count > 0u) && (pc.body_count >= pc.body_bvh_min_bodies);
	if (use_bvh && segment_outside_radial_shell(vec3(ray_pos), vec3(ray_dir), float(max_dist))) {
		return false;
	}
	uint bvh_stack[32];
	int bvh_sp = 0;
	vec3 bvh_orig = vec3(ray_pos);
	vec3 bvh_inv_dir = safe_inv_dir(vec3(ray_dir));
	if (use_bvh && ray_aabb_hit(bvh_orig, bvh_inv_dir, float(best_t) * 1.0001 + 1.0e-4, 0u)) {
		bvh_stack[bvh_sp++] = 0u;
	}
	uint linear_bi = 0u;
	while (use_bvh ? (bvh_sp > 0) : (linear_bi < pc.body_count)) {
		uint bi;
		if (use_bvh) {
			uint node_idx = bvh_stack[--bvh_sp];
			GpuBodyBvhNode bnode = bvh_nodes[node_idx];
			if ((bnode.count_or_right & 0x80000000u) == 0u) {
				float t_bound = float(best_t) * 1.0001 + 1.0e-4;
				if (bvh_sp < 30) {
					if (ray_aabb_hit(bvh_orig, bvh_inv_dir, t_bound, bnode.left_or_first)) {
						bvh_stack[bvh_sp++] = bnode.left_or_first;
					}
					if (ray_aabb_hit(bvh_orig, bvh_inv_dir, t_bound, bnode.count_or_right)) {
						bvh_stack[bvh_sp++] = bnode.count_or_right;
					}
				}
				continue;
			}
			bi = bnode.left_or_first;
		} else {
			bi = linear_bi++;
		}
		if (bodies[bi].preset_3d == 8u) continue;
		rvec3 bpos = BODY_POS_R(bi);
		real_t raw_rad = BODY_REAL(bi, radius);
		if (any(isnan(bpos)) || any(isinf(bpos)) || isnan(raw_rad) || isinf(raw_rad)) continue;
		real_t radius = clamp(raw_rad, 1e-6, 1.0e15);
		real_t oblateness = clamp(BODY_REAL(bi, oblateness_ratio), 0.1, 5.0);

		real_t scale_a = radius;
		real_t scale_b = radius;
		real_t scale_c = radius;
		uint geom = bodies[bi].geometry_model;
		if (geom == 0u) {
			scale_c = radius * oblateness;
		} else if (geom == 2u) {
			scale_c = radius / max(oblateness, 0.1);
		} else if (geom == 3u) {
			scale_b = radius * 0.85;
			scale_c = radius * oblateness;
		}

		#if ENABLE_COMPLEX_GEOMETRY
		uint cs_idx = bodies[bi].complex_shape_index;
		bool has_complex = ((SPEC_SPECIALIZED == 0u) || (SPEC_HAS_COMPLEX_BODIES != 0u)) && (cs_idx != 0xFFFFFFFFu) && (bodies[bi].complex_render_flags != 0u);
		real_t complex_mult = 1.0;
		if (has_complex) {
			GpuComplexShape cs_info = complex_shapes[cs_idx];
			complex_mult = real_t(max(cs_info.axis_scale_x, max(cs_info.axis_scale_y, cs_info.axis_scale_z)) * max(cs_info.bound_radius, 0.2));
		}
#else
		bool has_complex = false;
		real_t complex_mult = 1.0;
#endif
		real_t atmo_thick = BODY_REAL(bi, atmosphere_thickness);
		bool has_extended_atmo = enable_atmo && (bodies[bi].atmosphere_mode != 2u) && (bodies[bi].atmosphere_detail_level > 0u) && (atmo_thick > 0.0) && (global_atmo > 0.0);
		real_t atmo_outer_mult = has_extended_atmo ? (1.0 + atmo_shell_fraction(bi)) : 1.0;

		rvec3 o = ray_pos - bpos;
		real_t bound_radius = max(scale_a, max(scale_b, scale_c)) * complex_mult * atmo_outer_mult;
		real_t max_reach = bound_radius + best_t;
		real_t dist_sq = dot(o, o);
		if (best_t < 1.0e18 && dist_sq > max_reach * max_reach) continue;
		real_t bound_b = dot(o, ray_dir);
		real_t bound_disc = bound_b * bound_b - (dist_sq - bound_radius * bound_radius);
		if (bound_disc < 0.0) continue;
		real_t bound_root = sqrt(bound_disc);
		if (-bound_b + bound_root < 1e-5 || -bound_b - bound_root > best_t) continue;

		real_t inv_a2 = 1.0 / (scale_a * scale_a);
		real_t inv_b2 = 1.0 / (scale_b * scale_b);
		real_t inv_c2 = 1.0 / (scale_c * scale_c);

		rvec4 body_q = body_orientation(bi);
		rvec3 local_o = quat_rotate_inverse(body_q, o);
		rvec3 local_d = quat_rotate_inverse(body_q, ray_dir);

		#ifdef RELATIVISTIC_FP32
		vec3 inv_scales = vec3(1.0 / scale_a, 1.0 / scale_b, 1.0 / scale_c);
		vec3 o_norm = local_o * inv_scales;
		vec3 d_norm = local_d * inv_scales;
		float A = dot(d_norm, d_norm);
		float B = 2.0 * dot(o_norm, d_norm);
		float C = dot(o_norm, o_norm) - 1.0;
		float t_mid = (A > 1e-30) ? (-dot(o_norm, d_norm) / A) : 0.0;
		vec3 p_closest = o_norm + t_mid * d_norm;
		float discr = 4.0 * A * (1.0 - dot(p_closest, p_closest));
#else
		real_t A = local_d.x * local_d.x * inv_a2 + local_d.y * local_d.y * inv_b2 + local_d.z * local_d.z * inv_c2;
		real_t B = 2.0 * (local_o.x * local_d.x * inv_a2 + local_o.y * local_d.y * inv_b2 + local_o.z * local_o.z * inv_c2);
		real_t C = local_o.x * local_o.x * inv_a2 + local_o.y * local_o.y * inv_b2 + local_o.z * local_o.z * inv_c2 - 1.0;

		real_t discr = B * B - 4.0 * A * C;
#endif
		real_t t = -1.0;
		rvec3 local_hit = rvec3(0.0);
		rvec3 local_nrm = rvec3(0.0, 0.0, 1.0);
		bool march_handled_atmo = false;
		vec3 march_scatter = vec3(0.0);
		vec3 march_trans = vec3(1.0);

		if (has_extended_atmo && bodies[bi].atmosphere_detail_level == 3u && pc.body_render_low_power_mode == 0u) {
			LightSample light_pre = resolve_body_light(bpos, bi);
			rvec3 local_light = quat_rotate_inverse(body_q, light_pre.direction);
			bool m_crossed;
			bool m_hit;
			real_t m_t;
			rvec3 m_pos;
			rvec3 m_nrm;
			rvec3 m_dir;
			march_curved_refractive_atmosphere(
				bi, local_o, local_d, local_light,
				light_pre.color, light_pre.intensity, light_pre.lit,
				scale_a, scale_b, scale_c, best_t,
				m_crossed, m_hit, m_t, m_pos, m_nrm, m_dir, march_scatter, march_trans
			);
			if (m_crossed) {
				march_handled_atmo = true;
				inout_ray_dir = quat_rotate(body_q, m_dir);
				if (m_hit && m_t > 1e-9 && m_t < best_t) {
					t = m_t;
					local_hit = m_pos;
					local_nrm = m_nrm;
				} else {
					float trans_avg = (march_trans.x + march_trans.y + march_trans.z) / 3.0;
					out_limb_rgba.rgb += out_limb_rgba.a * march_scatter;
					out_limb_rgba.a *= trans_avg;
					continue;
				}
			}
		}

		#if ENABLE_COMPLEX_GEOMETRY
		if (has_complex && !march_handled_atmo) {
			real_t c_dist_cam = length(o);
			real_t c_ang_px = fov_r / max(real_t(pc.screen_width), 1.0);
			real_t c_app_rad = R_ASIN(clamp(bound_radius / max(c_dist_cam, 1e-9), 0.0, 1.0));
			float c_cov = float(c_app_rad / max(c_ang_px, 1e-12));
			float ct_hit;
			vec3 c_pos;
			vec3 c_nrm;
			if (!intersect_complex_body_f(cs_idx, vec3(local_o), vec3(local_d), float(scale_a), float(scale_b), float(scale_c), c_cov, float(best_t), ct_hit, c_pos, c_nrm)) {
				continue;
			}
			t = real_t(ct_hit);
			if (t <= 1e-9 || t >= best_t) continue;
			local_hit = rvec3(c_pos);
			local_nrm = rvec3(c_nrm);
		} else if (!march_handled_atmo) {
#else
		if (!march_handled_atmo) {
#endif
			if (A > 1e-30 && discr >= 0.0) {
				real_t sqrt_discr = sqrt(discr);
#ifdef RELATIVISTIC_FP32
				real_t q_root = (B < 0.0) ? (-0.5 * (B - sqrt_discr)) : (-0.5 * (B + sqrt_discr));
				real_t t1 = (abs(q_root) > 1e-30) ? (C / q_root) : ((-B - sqrt_discr) / (2.0 * A));
				real_t t2 = q_root / A;
				if (t1 > t2) {
					real_t t_swap = t1;
					t1 = t2;
					t2 = t_swap;
				}
#else
				real_t t1 = (-B - sqrt_discr) / (2.0 * A);
				real_t t2 = (-B + sqrt_discr) / (2.0 * A);
#endif
				if (t1 > 1e-9) t = t1;
				else if (t2 > 1e-9 && C < -1e-6) t = t2;
			}
			if (t <= 1e-9 || t >= best_t) {
				if (has_extended_atmo && A > 1e-30) {
					real_t t_closest = -B / (2.0 * A);
					if ((t_closest > 0.0 && t_closest <= max_dist) || (C < atmo_outer_mult * atmo_outer_mult - 1.0 && t_closest <= 0.0 && max_dist > 1.0e10)) {
						real_t t_eval = max(t_closest, 0.0);
						rvec3 p_cl = local_o + t_eval * local_d;
						real_t r_norm_min = sqrt(p_cl.x * p_cl.x * inv_a2 + p_cl.y * p_cl.y * inv_b2 + p_cl.z * p_cl.z * inv_c2);
						if (r_norm_min > 1.0 && r_norm_min < atmo_outer_mult) {
							rvec3 world_cl = quat_rotate(body_q, p_cl);
							LightSample light_limb = resolve_body_light(bpos + world_cl, bi);
							vec3 limb_scat;
							float limb_trans;
							evaluate_atmosphere_limb(
								bi, world_cl, ray_dir,
								light_limb.direction, light_limb.color, light_limb.intensity, light_limb.lit,
								r_norm_min, limb_scat, limb_trans
							);
							out_limb_rgba.rgb += out_limb_rgba.a * limb_scat;
							out_limb_rgba.a *= limb_trans;
						}
					}
				}
				continue;
			}
			local_hit = local_o + local_d * t;
			local_nrm = rvec3(local_hit.x * inv_a2, local_hit.y * inv_b2, local_hit.z * inv_c2);
			real_t n_len = length(local_nrm);
			if (n_len > 1e-12) local_nrm = local_nrm / n_len;
		}

		real_t dist_to_cam = length(o);
		real_t angular_pixel_size = fov_r / max(real_t(pc.screen_width), 1.0);
		real_t max_axis = max(scale_a, max(scale_b, scale_c));
		real_t apparent_radius = R_ASIN(clamp(max_axis / max(dist_to_cam, 1e-9), 0.0, 1.0));
		real_t coverage = clamp(apparent_radius / max(angular_pixel_size, 1e-12), 0.0, 1.0e7);

		best_t = t;
		out_geom.hit = true;
		out_geom.bi = bi;
		out_geom.t = t;
		out_geom.ray_pos = ray_pos;
		out_geom.ray_dir = ray_dir;
		out_geom.nrm = quat_rotate(body_q, local_nrm);
		out_geom.local_hit = local_hit;
		out_geom.local_nrm = local_nrm;
		out_geom.body_q = body_q;
		out_geom.radius = radius;
		out_geom.scale_a = scale_a;
		out_geom.scale_b = scale_b;
		out_geom.scale_c = scale_c;
		out_geom.coverage = coverage;
		out_geom.is_point_lod = (pc.body_render_low_power_mode == 0u) && (coverage < real_t(max(pc.body_render_point_pixel_threshold, 1u)));
		out_geom.is_simple_lod = (pc.body_render_low_power_mode != 0u) || out_geom.is_point_lod || (coverage < real_t(pc.body_render_lod_pixel_threshold));
		out_geom.march_handled_atmo = march_handled_atmo;
		out_geom.march_scatter = march_scatter;
		out_geom.march_trans = march_trans;
		hit_any = true;
	}

	return hit_any;
}

bool intersect_bodies_ext(rvec3 ray_pos, rvec3 ray_dir, real_t max_dist, out vec3 out_color, out uint out_status, out real_t out_hit_dist, out vec4 out_limb_rgba, inout rvec3 inout_ray_dir) {
	BodyHitGeom geom;
	bool hit_any = intersect_bodies_geom(ray_pos, ray_dir, max_dist, geom, out_limb_rgba, inout_ray_dir);
	out_color = hit_any ? shade_body_hit(geom) : vec3(0.0);
	out_status = hit_any ? 16u : 0u;
	out_hit_dist = geom.t;
	return hit_any;
}

bool intersect_bodies(rvec3 ray_pos, rvec3 ray_dir, real_t max_dist, out vec3 out_color, out uint out_status, out real_t out_hit_dist) {
	vec4 unused_limb;
	rvec3 unused_dir = ray_dir;
	return intersect_bodies_ext(ray_pos, ray_dir, max_dist, out_color, out_status, out_hit_dist, unused_limb, unused_dir);
}

rvec3 rotate_between_unit_dirs(rvec3 v, rvec3 from_dir, rvec3 to_dir) {
	rvec3 axis = cross(from_dir, to_dir);
	real_t s2 = dot(axis, axis);
	if (s2 <= real_t(R_DIR_BENT_EPS)) return v;
	real_t c = clamp(dot(from_dir, to_dir), real_t(-1.0), real_t(1.0));
	real_t s = sqrt(s2);
	rvec3 u = axis / s;
	return v * c + cross(u, v) * s + u * (dot(u, v) * (1.0 - c));
}

#else

ds_vec3 body_center_ds(uint bi) {
	return dsv3(ds_from_u64(bodies[bi].position_xy.xy), ds_from_u64(bodies[bi].position_xy.zw), ds_from_u64(bodies[bi].position_zw.xy));
}

ds_vec3 source_spin_axis_ds(uint bi) {
	ds_vec3 axis = dsv3(ds_from_u64(bodies[bi].spin_axis_x), ds_from_u64(bodies[bi].spin_axis_y), ds_from_u64(bodies[bi].spin_axis_z));
	vec2 l = dsv3_len(axis);
	return (l.x > 1e-12) ? dsv3_scale(axis, ds_div(DS_ONE, l)) : dsv3(DS_ZERO, DS_ZERO, DS_ONE);
}

void source_frame_ds(ds_vec3 axis, out ds_vec3 frame_x, out ds_vec3 frame_y) {
	ds_vec3 helper = (abs(axis.z.x) < 0.9) ? dsv3(DS_ZERO, DS_ZERO, DS_ONE) : dsv3(DS_ONE, DS_ZERO, DS_ZERO);
	frame_x = dsv3_norm(dsv3_cross(helper, axis));
	frame_y = dsv3_cross(axis, frame_x);
}

bool segment_captured_ds(ds_vec3 rel_start, ds_vec3 seg_vec, float radius) {
	float inv_r = 1.0 / max(radius, 1e-12);
	vec3 s = dsv3_to_vec3(rel_start) * inv_r;
	vec3 d = dsv3_to_vec3(seg_vec) * inv_r;
	float a_c = dot(d, d);
	if (a_c <= 1e-30) return false;
	float b_c = 2.0 * dot(s, d);
	float c_c = dot(s, s) - 1.0;
	if (c_c <= 0.0) return b_c < 0.0;
	float discr = b_c * b_c - 4.0 * a_c * c_c;
	if (discr < 0.0) return false;
	float t_entry = (-b_c - sqrt(discr)) / (2.0 * a_c);
	return t_entry >= 0.0 && t_entry <= 1.0;
}

bool intersect_subsidiary_sources_ds(ds_vec3 seg_start, ds_vec3 seg_end, out vec3 out_color, out float out_opacity, out bool out_absorbed) {
	out_color = vec3(0.0);
	out_opacity = 0.0;
	out_absorbed = false;
	ds_vec3 seg_vec = dsv3_sub(seg_end, seg_start);
	float seg_len_sq = dot(dsv3_to_vec3(seg_vec), dsv3_to_vec3(seg_vec));
	if (seg_len_sq <= 1e-18) return false;

	bool any_hit = false;
	vec3 rim_total = vec3(0.0);
	float time_f = f64(pc.time);
	for (uint bi = 0u; bi < pc.body_count; ++bi) {
		if (bodies[bi].preset_3d != 8u) continue;
		float m = max(f64(bodies[bi].mass), 1e-9);
		float a_star = clamp(f64(bodies[bi].spin_parameter), -0.9999, 0.9999);
		float a_spin = a_star * m;
		float rh = m + sqrt(max(m * m - a_spin * a_spin, 0.0));
		ds_vec3 bpos = body_center_ds(bi);
		float req = sqrt(rh * rh + a_spin * a_spin);
		ds_vec3 s_axis = source_spin_axis_ds(bi);
		ds_vec3 s_fx;
		ds_vec3 s_fy;
		source_frame_ds(s_axis, s_fx, s_fy);
		ds_vec3 o = dsv3_sub(seg_start, bpos);
		vec3 lo = vec3(dsv3_dot(o, s_fx).x / req, dsv3_dot(o, s_fy).x / req, dsv3_dot(o, s_axis).x / rh);
		vec3 lv = vec3(dsv3_dot(seg_vec, s_fx).x / req, dsv3_dot(seg_vec, s_fy).x / req, dsv3_dot(seg_vec, s_axis).x / rh);
		vec3 lo_end = lo + lv;
		float q_a = dot(lv, lv), q_b = 2.0 * dot(lo, lv), q_c = dot(lo, lo) - 1.0;
		if (q_c <= 0.0 || dot(lo_end, lo_end) <= 1.0) { out_absorbed = true; return true; }
		float discr = q_b * q_b - 4.0 * q_a * q_c;
		if (q_a > 1e-30 && discr >= 0.0) {
			float sd = sqrt(discr);
			float t1 = (-q_b - sd) / (2.0 * q_a), t2 = (-q_b + sd) / (2.0 * q_a);
			if ((t1 >= 0.0 && t1 <= 1.0) || (t2 >= 0.0 && t2 <= 1.0)) { out_absorbed = true; return true; }
		}
		float rim_t = clamp(-dot(lo, lv) / max(q_a, 1e-30), 0.0, 1.0);
		float rim_d = length(lo + rim_t * lv);
		if (rim_d > 1.0 && rim_d < 1.12) {
			float ring = 1.0 - (rim_d - 1.0) / 0.12;
			rim_total += vec3(1.0, 0.75, 0.45) * (ring * ring * min(sqrt(seg_len_sq) / (0.12 * req), 1.0) * 0.35);
		}
		float prev_z = lo.z * rh, curr_z = lo_end.z * rh, z_span = curr_z - prev_z;
		if (prev_z * curr_z <= 0.0 && abs(z_span) > 1e-12) {
			float isco = disk_kerr_isco_f(m, a_spin);
			float disk_inner = isco * max(bodies[bi].disk.inner_radius_scale, 1.0);
			float disk_outer = max(bodies[bi].disk.outer_radius_mass_units * m, disk_inner * 1.05);
			float s_cross = clamp(abs(prev_z) / abs(z_span), 0.0, 1.0);
			vec3 cross_pos = lo + s_cross * lv;
			float cross_x = cross_pos.x * req, cross_y = cross_pos.y * req;
			float r_cross = sqrt(max(cross_x * cross_x + cross_y * cross_y - a_spin * a_spin, 0.0));
			if (bodies[bi].disk.enabled > 0.5 && r_cross >= disk_inner && r_cross <= disk_outer) {
				vec3 seg_local = vec3(lv.x * req, lv.y * req, lv.z * rh);
				float l_over_e = -(cross_x * seg_local.y - cross_y * seg_local.x) / max(length(seg_local), 1e-30);
				float g_dop = disk_redshift_ds(ds_from_f(m), ds_from_f(a_spin), ds_from_f(r_cross), ds_from_f(l_over_e));
				float azimuth = ds_atan2(ds_from_f(cross_y), ds_from_f(cross_x)).x - ds_atan2(ds_from_f(a_spin), ds_from_f(max(r_cross, 1e-12))).x;
				vec3 shaded_rgb;
				float shaded_op;
				disk_shade(bodies[bi].disk, m, a_spin, disk_inner, disk_outer, r_cross, azimuth, g_dop, time_f, 1.0, shaded_rgb, shaded_op);
				out_color = shaded_rgb;
				out_opacity = shaded_op;
				any_hit = true;
			}
		}
		float cap_r = max(0.9 * m * (5.19615242 - 0.55 * a_star * a_star), req * 1.05);
		if (out_opacity <= 0.0 && segment_captured_ds(o, seg_vec, cap_r)) { out_absorbed = true; return true; }
	}
	if (rim_total.x + rim_total.y + rim_total.z > 0.0) { out_color += rim_total; any_hit = true; }
	return any_hit;
}

bool intersect_subsidiary_sources(vec3 seg_start, vec3 seg_end, out vec3 out_color, out float out_opacity, out bool out_absorbed) {
	return intersect_subsidiary_sources_ds(dsv3_from_vec3(seg_start), dsv3_from_vec3(seg_end), out_color, out_opacity, out_absorbed);
}

struct LightSample {
	vec3 direction;
	float dist;
	float intensity;
	vec3 color;
	bool lit;
	bool at_origin;
	int source_index;
};

const float EMITTER_THRESHOLD = 1e-3;
const uint BEACON_BODY_ID_BASE = 0xFFFF0000u;

void place_light(inout LightSample s, ds_vec3 position_ds, ds_vec3 hit_ds, bool at_origin) {
	vec3 delta = dsv3_to_vec3(dsv3_sub(position_ds, hit_ds));
	float d = length(delta);
	s.dist = d;
	s.direction = (d > 1e-9) ? (delta / d) : vec3(0.0, 0.0, 1.0);
	s.at_origin = at_origin;
}

LightSample resolve_body_light(ds_vec3 hit_ds, uint self_index) {
	LightSample s;
	s.direction = vec3(0.0, 0.0, 1.0);
	s.dist = 1e30;
	s.intensity = pc.light_intensity;
	s.color = vec3(pc.light_color_r, pc.light_color_g, pc.light_color_b);
	s.lit = true;
	s.at_origin = false;
	s.source_index = -1;

	if (self_index < pc.body_count && bodies[self_index].body_id >= BEACON_BODY_ID_BASE) {
		s.lit = false; s.intensity = 1.0; s.color = vec3(1.0);
		return s;
	}
	uint mode = min(pc.light_source_mode, 6u);
	if (mode == 6u) { s.lit = false; return s; }

	if (mode == 1u) {
		place_light(s, spherical_to_cartesian_ds(ds_from_u64(pc.observer_position_xy.zw), ds_from_u64(pc.observer_position_zw.xy), ds_from_u64(pc.observer_position_zw.zw)), hit_ds, false);
	} else if (mode == 2u) {
		vec3 d = vec3(pc.light_direction_x, pc.light_direction_y, pc.light_direction_z);
		float dl = length(d);
		s.direction = (dl > 1e-9) ? (d / dl) : vec3(0.0, 0.0, 1.0);
	} else if (mode == 3u) {
		place_light(s, dsv3_from_vec3(vec3(pc.light_position_x, pc.light_position_y, pc.light_position_z)), hit_ds, false);
	} else if (mode == 4u || mode == 5u) {
		int found = -1;
		float best = 1e30;
		for (uint bi = 0u; bi < pc.body_count; ++bi) {
			if (bi == self_index) continue;
			if (mode == 5u) {
				if (bodies[bi].body_id == pc.light_source_body_id) { found = int(bi); break; }
			} else if (bodies[bi].preset_3d != 8u && f64(bodies[bi].emission_intensity) > EMITTER_THRESHOLD && bodies[bi].emission_illuminates_others != 0u) {
				vec3 delta = dsv3_to_vec3(dsv3_sub(body_center_ds(bi), hit_ds));
				float d2 = dot(delta, delta);
				if (d2 < best) { best = d2; found = int(bi); }
			}
		}
		if (found >= 0) {
			place_light(s, body_center_ds(uint(found)), hit_ds, false);
			s.source_index = found;
			s.color *= body_emission_color(uint(found));
		} else {
			place_light(s, dsv3_zero(), hit_ds, true);
		}
	} else {
		place_light(s, dsv3_zero(), hit_ds, true);
	}
	if (pc.light_attenuation_mode == 1u && s.dist < 5e29) {
		float ratio = pc.light_reference_distance / max(s.dist, 1e-6);
		s.intensity = pc.light_intensity * min(ratio * ratio, 64.0);
	}
	return s;
}

bool light_is_occluded(ds_vec3 hit_ds, LightSample s, uint self_index) {
	if (s.dist < 1e-6) return false;
	uint casters_tested = 0u, caster_limit = max(pc.body_shadow_caster_limit, 1u);
	float horizon_r = f64(pc.horizon_radius);
	bool use_bvh = (pc.body_bvh_enabled != 0u) && (pc.body_bvh_node_count > 0u) && (pc.body_count >= pc.body_bvh_min_bodies);
	uint bvh_stack[32];
	int bvh_sp = 0;
	vec3 bvh_orig = dsv3_to_vec3(hit_ds);
	vec3 bvh_inv_dir = safe_inv_dir(s.direction);
	if (use_bvh && ray_aabb_hit(bvh_orig, bvh_inv_dir, s.dist, 0u)) {
		bvh_stack[bvh_sp++] = 0u;
	}
	uint linear_bi = 0u;
	while ((use_bvh ? (bvh_sp > 0) : (linear_bi < pc.body_count)) && casters_tested < caster_limit) {
		uint bi;
		if (use_bvh) {
			uint node_idx = bvh_stack[--bvh_sp];
			GpuBodyBvhNode bnode = bvh_nodes[node_idx];
			if ((bnode.count_or_right & 0x80000000u) == 0u) {
				if (bvh_sp < 30) {
					if (ray_aabb_hit(bvh_orig, bvh_inv_dir, s.dist, bnode.left_or_first)) {
						bvh_stack[bvh_sp++] = bnode.left_or_first;
					}
					if (ray_aabb_hit(bvh_orig, bvh_inv_dir, s.dist, bnode.count_or_right)) {
						bvh_stack[bvh_sp++] = bnode.count_or_right;
					}
				}
				continue;
			}
			bi = bnode.left_or_first;
		} else {
			bi = linear_bi++;
		}
		if (bi == self_index || int(bi) == s.source_index || bodies[bi].body_id >= BEACON_BODY_ID_BASE) continue;
		++casters_tested;
		vec3 to_body = dsv3_to_vec3(dsv3_sub(body_center_ds(bi), hit_ds));
		float proj = dot(to_body, s.direction);
		if (proj <= 1e-6 || proj >= s.dist) continue;
		vec3 closest = s.direction * proj - to_body;
		float occ_r = max(f64(bodies[bi].radius), 1e-6) * max(f64(bodies[bi].oblateness_ratio), 1.0);
		if (dot(closest, closest) < occ_r * occ_r) return true;
	}
	if (!s.at_origin && horizon_r > 0.0) {
		vec3 to_origin = dsv3_to_vec3(dsv3_neg(hit_ds));
		float proj_h = dot(to_origin, s.direction);
		if (proj_h > 1e-6 && proj_h < s.dist) {
			vec3 closest_h = s.direction * proj_h - to_origin;
			if (dot(closest_h, closest_h) < horizon_r * horizon_r) return true;
		}
	}
	return false;
}

vec3 emitted_irradiance(ds_vec3 hit_ds, vec3 nrm, uint self_index, int excluded_index) {
	vec3 total = vec3(0.0);
	float reference = pc.body_emission_lighting_reference_distance;
	float gain = pc.body_emission_lighting_gain;
	uint sources_used = 0u, source_limit = max(pc.body_emission_source_limit, 1u);
	for (uint bi = 0u; bi < pc.body_count; ++bi) {
		if (sources_used >= source_limit) break;
		if (bi == self_index || int(bi) == excluded_index) continue;
		float emission = f64(bodies[bi].emission_intensity);
		if (bodies[bi].preset_3d == 8u || emission <= EMITTER_THRESHOLD || bodies[bi].emission_illuminates_others == 0u) continue;
		++sources_used;
		vec3 delta = dsv3_to_vec3(dsv3_sub(body_center_ds(bi), hit_ds));
		float d = length(delta);
		if (d < 1e-9 || (bodies[bi].emission_range > 0.0 && d >= bodies[bi].emission_range)) continue;
		float n_dot_l = dot(nrm, delta) / d;
		if (n_dot_l <= 0.0) continue;
		float ratio = reference / max(d, max(f64(bodies[bi].radius), 1e-6));
		float attenuation = min(pow(ratio, clamp(bodies[bi].emission_falloff, 0.0, 6.0)), 16.0);
		float range_fade = 1.0;
		if (bodies[bi].emission_range > 0.0) {
			float t = clamp((d - 0.75 * bodies[bi].emission_range) / max(0.25 * bodies[bi].emission_range, 1e-6), 0.0, 1.0);
			range_fade = 1.0 - t * t * (3.0 - 2.0 * t);
		}
		total += (gain * emission * attenuation * range_fade * n_dot_l) * body_emission_color(bi);
	}
	return total;
}

ds_vec4 body_orientation_ds(uint bi) {
	ds_vec4 q = dsv4(ds_from_u64(bodies[bi].orientation_w), ds_from_u64(bodies[bi].orientation_x), ds_from_u64(bodies[bi].orientation_y), ds_from_u64(bodies[bi].orientation_z));
	vec2 l2 = ds_add(ds_add(ds_mul(q.x, q.x), ds_mul(q.y, q.y)), ds_add(ds_mul(q.z, q.z), ds_mul(q.w, q.w)));
	if (l2.x > 1e-24) {
		return dsv4_scale(q, ds_div(DS_ONE, ds_sqrt(l2)));
	}
	return dsv4(DS_ONE, DS_ZERO, DS_ZERO, DS_ZERO);
}

ds_vec3 quat_rotate_ds(ds_vec4 q, ds_vec3 v) {
	ds_vec3 u = dsv3(q.y, q.z, q.w);
	ds_vec3 t = dsv3_scale(dsv3_cross(u, v), DS_TWO);
	return dsv3_add(v, dsv3_add(dsv3_scale(t, q.x), dsv3_cross(u, t)));
}

ds_vec3 quat_rotate_inverse_ds(ds_vec4 q, ds_vec3 v) {
	return quat_rotate_ds(dsv4(q.x, ds_neg(q.y), ds_neg(q.z), ds_neg(q.w)), v);
}

vec3 evaluate_solar_atmosphere_transmittance(uint bi, vec3 nrm, vec3 light_dir, bool light_lit, bool shadowed) {
	if (!light_lit || shadowed || bodies[bi].atmosphere_detail_level == 0u || bodies[bi].atmosphere_mode == 2u || bodies[bi].atmosphere_mode == 5u) return vec3(1.0);
	float sh = clamp(bodies[bi].atmosphere_scale_height, 0.005, 0.8), sqrt_sh = sqrt(sh);
	float col_factor = atmo_profile_column_factor_f(bodies[bi].atmosphere_profile_type, bodies[bi].atmosphere_adiabatic_index);
	float n0m1 = bodies[bi].atmosphere_refractive_index_n0 * max(bodies[bi].atmosphere_surface_density, 0.0);
	float r_body = max(f64(bodies[bi].radius), 1e-6);
	float c_f = f64(pc.speed_of_light);
	float g_over_c2 = f64(pc.gravitational_constant) / max(c_f * c_f, 1e-12);
	float b_mass = f64(bodies[bi].mass);
	float dip = (bodies[bi].atmosphere_detail_level >= 3u) ? (n0m1 * sqrt(2.0 / sh) + (b_mass > 0.0 ? 2.0 * b_mass * g_over_c2 : 0.0) / r_body) : 0.0;
	float mu_sun = dot(nrm, light_dir) + dip;
	float sun_airmass = (mu_sun >= 0.0) ? (1.0 / max(mu_sun + 0.12 * sqrt_sh, 0.04)) : ((1.0 + 4.0 * abs(mu_sun)) / max(0.12 * sqrt_sh, 0.04));
	float density = bodies[bi].atmosphere_surface_density * max(f64(pc.body_atmosphere_global_intensity), 0.0) * (0.25 + 2.0 * f64(bodies[bi].atmosphere_thickness)) * (0.5 + 3.5 * sh) * col_factor;
	vec3 beta_r = vec3(bodies[bi].atmosphere_rayleigh_r, bodies[bi].atmosphere_rayleigh_g, bodies[bi].atmosphere_rayleigh_b) * density;
	vec3 beta_abs = vec3(bodies[bi].atmosphere_absorption_r, bodies[bi].atmosphere_absorption_g, bodies[bi].atmosphere_absorption_b) * density;
	return exp(-(beta_r + vec3(bodies[bi].atmosphere_mie_density * density) + beta_abs) * (sun_airmass * 0.16));
}

vec3 evaluate_atmosphere_surface(uint bi, vec3 ray_dir, vec3 nrm, vec3 light_dir, vec3 light_color, float light_intensity, bool light_lit, bool shadowed, float view_dot_n, vec3 surf_color) {
	float global_atmo = max(f64(pc.body_atmosphere_global_intensity), 0.0);
	float atmo_thick = f64(bodies[bi].atmosphere_thickness) * global_atmo;
	vec3 acol = vec3(f64(bodies[bi].atmosphere_color_xy.xy), f64(bodies[bi].atmosphere_color_xy.zw), f64(bodies[bi].atmosphere_color_zw.xy));
	float aa = f64(bodies[bi].atmosphere_color_zw.zw);
	if (bodies[bi].atmosphere_detail_level == 0u) {
		float rim = pow(1.0 - view_dot_n, 3.0);
		return surf_color * (1.0 - rim * aa) + acol * rim * atmo_thick * 2.5;
	}
	bool is_corona = (bodies[bi].atmosphere_mode == 5u);
	float sh = clamp(bodies[bi].atmosphere_scale_height, 0.005, 0.8), sqrt_sh = sqrt(sh);
	float col_factor = atmo_profile_column_factor_f(bodies[bi].atmosphere_profile_type, bodies[bi].atmosphere_adiabatic_index);
	float mu_sun = (light_lit && !is_corona) ? dot(nrm, light_dir) : 1.0;
	float cos_sc = (light_lit && !is_corona) ? -dot(ray_dir, light_dir) : 0.0;
	float r_ph = 0.75 * (1.0 + cos_sc * cos_sc);
	float g = clamp(bodies[bi].atmosphere_mie_anisotropy, -0.95, 0.95), g2 = g * g;
	float m_den = max(1.0 + g2 - 2.0 * g * cos_sc, 1e-4);
	float m_ph = (1.0 - g2) / (4.0 * PI_F * m_den * sqrt(m_den));
	float path_am = 1.0 / max(view_dot_n + 0.15 * sqrt_sh, 0.04);
	float sun_am = (mu_sun >= 0.0) ? (1.0 / max(mu_sun + 0.12 * sqrt_sh, 0.04)) : ((1.0 + 4.0 * abs(mu_sun)) / max(0.12 * sqrt_sh, 0.04));
	float density = bodies[bi].atmosphere_surface_density * global_atmo * (0.25 + 2.0 * f64(bodies[bi].atmosphere_thickness)) * (0.5 + 3.5 * sh) * col_factor;
	vec3 beta_r = vec3(bodies[bi].atmosphere_rayleigh_r, bodies[bi].atmosphere_rayleigh_g, bodies[bi].atmosphere_rayleigh_b) * density;
	vec3 beta_abs = vec3(bodies[bi].atmosphere_absorption_r, bodies[bi].atmosphere_absorption_g, bodies[bi].atmosphere_absorption_b) * density;
	float beta_m = bodies[bi].atmosphere_mie_density * density;
	float twilight = (!light_lit || is_corona) ? 1.0 : (shadowed ? 0.0 : smoothstep(-0.22 - 0.35 * sh, 0.22, mu_sun));
	float multi_twilight = (!light_lit || is_corona) ? 1.0 : (shadowed ? 0.12 : smoothstep(-0.42 - 0.45 * sh, 0.30, mu_sun));
	bool level2 = (bodies[bi].atmosphere_detail_level >= 2u);
	float corona_gain = is_corona ? max(f64(bodies[bi].emission_intensity), 0.5) : 1.0;

	vec3 out_col = vec3(0.0);
	for (int c = 0; c < 3; ++c) {
		float ext_c = beta_r[c] + beta_m + beta_abs[c];
		float trans_view = exp(-ext_c * path_am * 0.18);
		float trans_sun = (light_lit && !is_corona) ? exp(-ext_c * sun_am * 0.16) : 1.0;
		float single_scat = (beta_r[c] * r_ph + beta_m * m_ph) * path_am * 0.22 * trans_sun * twilight;
		float multi_scat = 0.0;
		if (level2) {
			float omega0 = (beta_r[c] + beta_m) / max(ext_c, 1e-5);
			multi_scat = (omega0 / max(1.0 - 0.5 * omega0, 0.2)) * (1.0 - trans_view) * (0.14 * multi_twilight + 0.03);
		}
		float l_col = (light_lit && !is_corona) ? (light_color[c] * light_intensity) : corona_gain;
		out_col[c] = surf_color[c] * trans_view + (single_scat + multi_scat) * l_col * (0.55 + 0.45 * acol[c]);
	}
	return out_col;
}

void evaluate_atmosphere_limb(uint bi, vec3 rel_pos, vec3 ray_dir, vec3 light_dir, vec3 light_color, float light_intensity, bool light_lit, float r_norm_min, out vec3 out_scatter, out float out_trans_avg) {
	out_scatter = vec3(0.0);
	out_trans_avg = 1.0;
	float density_base = bodies[bi].atmosphere_surface_density * max(f64(pc.body_atmosphere_global_intensity), 0.0) * (0.25 + 2.0 * f64(bodies[bi].atmosphere_thickness));
	if (density_base <= 1e-6) return;
	float sh = clamp(bodies[bi].atmosphere_scale_height, 0.005, 0.8);
	float rho_limb, unused_dr;
	atmo_density_and_deriv_f(max(r_norm_min - 1.0, 0.0), bodies[bi].atmosphere_profile_type, sh, bodies[bi].atmosphere_adiabatic_index, rho_limb, unused_dr);
	if (rho_limb <= 1e-5) return;
	bool is_corona = (bodies[bi].atmosphere_mode == 5u);
	float density = density_base * (0.5 + 3.5 * sh) * atmo_profile_column_factor_f(bodies[bi].atmosphere_profile_type, bodies[bi].atmosphere_adiabatic_index);
	float sqrt_sh = sqrt(sh), chapman_limb = sqrt(TWO_PI_F / sh) * rho_limb * 0.22;
	vec3 r_hat = rel_pos / max(length(rel_pos), 1e-9);
	float mu_sun = (light_lit && !is_corona) ? dot(r_hat, light_dir) : 1.0;
	float cos_sc = (light_lit && !is_corona) ? -dot(ray_dir, light_dir) : 0.0;
	float r_ph = 0.75 * (1.0 + cos_sc * cos_sc);
	float g = clamp(bodies[bi].atmosphere_mie_anisotropy, -0.95, 0.95), g2 = g * g;
	float m_den = max(1.0 + g2 - 2.0 * g * cos_sc, 1e-4);
	float m_ph = (1.0 - g2) / (4.0 * PI_F * m_den * sqrt(m_den));
	float sun_am = (mu_sun >= 0.0) ? (1.0 / max(mu_sun + 0.12 * sqrt_sh, 0.04)) : ((1.0 + 4.0 * abs(mu_sun)) / max(0.12 * sqrt_sh, 0.04));
	float twilight = (!light_lit || is_corona) ? 1.0 : smoothstep(-0.25 - 0.35 * sh, 0.20, mu_sun);
	float multi_twilight = (!light_lit || is_corona) ? 1.0 : smoothstep(-0.45 - 0.45 * sh, 0.25, mu_sun);
	bool level2 = (bodies[bi].atmosphere_detail_level >= 2u);
	float corona_gain = is_corona ? max(f64(bodies[bi].emission_intensity), 0.5) : 1.0;
	vec3 beta_r = vec3(bodies[bi].atmosphere_rayleigh_r, bodies[bi].atmosphere_rayleigh_g, bodies[bi].atmosphere_rayleigh_b) * density;
	vec3 beta_abs = vec3(bodies[bi].atmosphere_absorption_r, bodies[bi].atmosphere_absorption_g, bodies[bi].atmosphere_absorption_b) * density;
	float beta_m = bodies[bi].atmosphere_mie_density * density;
	vec3 acol = vec3(f64(bodies[bi].atmosphere_color_xy.xy), f64(bodies[bi].atmosphere_color_xy.zw), f64(bodies[bi].atmosphere_color_zw.xy));

	float trans_sum = 0.0;
	for (int c = 0; c < 3; ++c) {
		float ext_c = beta_r[c] + beta_m + beta_abs[c];
		float trans_limb = exp(-ext_c * chapman_limb * 0.22);
		float trans_sun = (light_lit && !is_corona) ? exp(-ext_c * sun_am * rho_limb * 0.16) : 1.0;
		float omega0 = (beta_r[c] + beta_m) / max(ext_c, 1e-5);
		float phase_mix = (beta_r[c] * r_ph + beta_m * m_ph) / max(beta_r[c] + beta_m, 1e-5);
		float single_s = (1.0 - trans_limb) * omega0 * phase_mix * trans_sun * twilight * 0.65;
		float multi_s = level2 ? ((1.0 - trans_limb) * omega0 * 0.14 * multi_twilight) : 0.0;
		float l_col = (light_lit && !is_corona) ? (light_color[c] * light_intensity) : corona_gain;
		out_scatter[c] = (single_s + multi_s) * l_col * (0.55 + 0.45 * acol[c]);
		trans_sum += trans_limb;
	}
	out_trans_avg = trans_sum / 3.0;
}

void march_curved_refractive_atmosphere(
	uint bi, vec3 local_origin, vec3 local_dir, vec3 local_light_dir,
	vec3 light_color, float light_intensity, bool light_lit,
	float scale_a, float scale_b, float scale_c, float max_dist,
	out bool crossed_shell, out bool hit_surface, out float hit_t,
	out vec3 surf_local_pos, out vec3 surf_local_nrm, out vec3 bent_local_dir,
	out vec3 out_scatter, out vec3 out_transmittance
) {
	crossed_shell = false; hit_surface = false; hit_t = 1e30;
	surf_local_pos = vec3(0.0); surf_local_nrm = vec3(0.0, 0.0, 1.0); bent_local_dir = local_dir;
	out_scatter = vec3(0.0); out_transmittance = vec3(1.0);

	float sh = clamp(bodies[bi].atmosphere_scale_height, 0.005, 0.8);
	float outer_scale = 1.0 + atmo_shell_fraction_f(bi);
	float inv_oa2 = 1.0 / (scale_a * outer_scale * scale_a * outer_scale);
	float inv_ob2 = 1.0 / (scale_b * outer_scale * scale_b * outer_scale);
	float inv_oc2 = 1.0 / (scale_c * outer_scale * scale_c * outer_scale);
	float A = local_dir.x * local_dir.x * inv_oa2 + local_dir.y * local_dir.y * inv_ob2 + local_dir.z * local_dir.z * inv_oc2;
	float B = 2.0 * (local_origin.x * local_dir.x * inv_oa2 + local_origin.y * local_dir.y * inv_ob2 + local_origin.z * local_dir.z * inv_oc2);
	float C = local_origin.x * local_origin.x * inv_oa2 + local_origin.y * local_origin.y * inv_ob2 + local_origin.z * local_origin.z * inv_oc2 - 1.0;
	float discr = B * B - 4.0 * A * C;
	if (!(A > 1e-30) || !(discr >= 0.0)) return;

	float sqrt_d = sqrt(discr);
	float t_enter = max((-B - sqrt_d) / (2.0 * A), 0.0), t_exit = min((-B + sqrt_d) / (2.0 * A), max_dist);
	if (t_exit <= t_enter + 1e-6) return;

	crossed_shell = true;
	float ds = (t_exit - t_enter) / 16.0;
	float inv_a2 = 1.0 / (scale_a * scale_a), inv_b2 = 1.0 / (scale_b * scale_b), inv_c2 = 1.0 / (scale_c * scale_c);
	float r_body = max(f64(bodies[bi].radius), 1e-6), h_scale = sh * r_body, sqrt_sh = sqrt(sh);
	bool is_corona = (bodies[bi].atmosphere_mode == 5u);
	float shell_f = atmo_shell_fraction_f(bi);
	float n0m1 = bodies[bi].atmosphere_refractive_index_n0 * max(bodies[bi].atmosphere_surface_density, 0.0);
	float c_f = f64(pc.speed_of_light), g_over_c2 = f64(pc.gravitational_constant) / max(c_f * c_f, 1e-12);
	float b_mass = f64(bodies[bi].mass), grav_gm = (b_mass > 0.0) ? (2.0 * b_mass * g_over_c2) : 0.0;
	float dip_base = n0m1 * sqrt(2.0 / sh) + grav_gm / r_body;
	float col_factor = atmo_profile_column_factor_f(bodies[bi].atmosphere_profile_type, bodies[bi].atmosphere_adiabatic_index);
	vec3 disp_w = vec3(0.97, 1.00, 1.045);

	float density = bodies[bi].atmosphere_surface_density * max(f64(pc.body_atmosphere_global_intensity), 0.0) * (0.25 + 2.0 * f64(bodies[bi].atmosphere_thickness)) * (0.5 + 3.5 * sh) * col_factor;
	vec3 beta_r = vec3(bodies[bi].atmosphere_rayleigh_r, bodies[bi].atmosphere_rayleigh_g, bodies[bi].atmosphere_rayleigh_b) * density;
	vec3 beta_abs = vec3(bodies[bi].atmosphere_absorption_r, bodies[bi].atmosphere_absorption_g, bodies[bi].atmosphere_absorption_b) * density;
	float beta_m = bodies[bi].atmosphere_mie_density * density;
	float g = clamp(bodies[bi].atmosphere_mie_anisotropy, -0.95, 0.95), g2 = g * g;
	float corona_gain = is_corona ? max(f64(bodies[bi].emission_intensity), 0.5) : 1.0;
	vec3 acol = vec3(f64(bodies[bi].atmosphere_color_xy.xy), f64(bodies[bi].atmosphere_color_xy.zw), f64(bodies[bi].atmosphere_color_zw.xy));

	vec3 p = local_origin + t_enter * local_dir, d = local_dir;
	vec3 trans = vec3(1.0), accum = vec3(0.0);
	float r_norm_curr = sqrt(p.x * p.x * inv_a2 + p.y * p.y * inv_b2 + p.z * p.z * inv_c2);

	for (int s = 0; s < 16; ++s) {
		if (r_norm_curr <= 1.0 + 1e-6) { hit_surface = true; hit_t = t_enter + float(s) * ds; surf_local_pos = p; break; }
		if (s > 0 && r_norm_curr > outer_scale * 1.01) break;
		float r_curr = max(length(p), 1e-6);
		vec3 r_hat = p / r_curr;
		float rho_rel, drho_dh;
		atmo_density_and_deriv_f(max(r_norm_curr - 1.0, 0.0), bodies[bi].atmosphere_profile_type, sh, bodies[bi].atmosphere_adiabatic_index, rho_rel, drho_dh);
		float n_val = 1.0 + n0m1 * rho_rel, dn_dr = n0m1 * (drho_dh / r_body);
		float bend_strength = (dn_dr / max(n_val, 1.0) - grav_gm / max(r_curr * r_curr, 1e-6)) * ds;
		d = normalize(d + bend_strength * (r_hat - dot(r_hat, d) * d));
		vec3 p_next = p + d * ds;
		float r_norm_next = sqrt(p_next.x * p_next.x * inv_a2 + p_next.y * p_next.y * inv_b2 + p_next.z * p_next.z * inv_c2);
		float step_frac = (r_norm_next <= 1.0) ? clamp((r_norm_curr - 1.0) / max(r_norm_curr - r_norm_next, 1e-6), 0.0, 1.0) : 1.0;
		float ds_eff = ds * step_frac;

		if (rho_rel > 1e-6 && ds_eff > 1e-7 && (r_norm_curr - 1.0) <= shell_f * 1.02) {
			float cos_sc = (light_lit && !is_corona) ? -dot(d, local_light_dir) : 0.0;
			float r_ph = 0.75 * (1.0 + cos_sc * cos_sc);
			float m_den = max(1.0 + g2 - 2.0 * g * cos_sc, 1e-4);
			float m_ph = (1.0 - g2) / (4.0 * PI_F * m_den * sqrt(m_den));
			float mu_local = (light_lit && !is_corona) ? dot(r_hat, local_light_dir) : 1.0;
			float ds_norm = (ds_eff / max(h_scale, 1e-6)) * rho_rel * 0.20;
			for (int c = 0; c < 3; ++c) {
				float mu_eff = mu_local + dip_base * disp_w[c] * rho_rel;
				float sun_path = (mu_eff >= 0.0) ? (1.0 / max(mu_eff + 0.12 * sqrt_sh, 0.04)) : ((1.0 + 3.5 * abs(mu_eff)) / max(0.12 * sqrt_sh, 0.04));
				float twilight = (!light_lit || is_corona) ? 1.0 : smoothstep(-0.28 - 0.35 * sh, 0.22, mu_eff);
				float ext_c = beta_r[c] + beta_m + beta_abs[c];
				float dtau = ext_c * ds_norm;
				float tau_sun = (light_lit && !is_corona) ? (ext_c * sun_path * rho_rel * 0.14) : 0.0;
				float in_s = (beta_r[c] * r_ph + beta_m * m_ph) * ds_norm * exp(-tau_sun) * twilight;
				float l_col = (light_lit && !is_corona) ? (light_color[c] * light_intensity) : corona_gain;
				accum[c] += trans[c] * in_s * l_col * (0.5 + 0.5 * acol[c]);
				trans[c] *= exp(-dtau);
			}
		}
		if (r_norm_next <= 1.0) { hit_surface = true; hit_t = t_enter + (float(s) + step_frac) * ds; surf_local_pos = p + d * ds_eff; break; }
		p = p_next;
		r_norm_curr = r_norm_next;
	}
	if (hit_surface) {
		vec3 ln = vec3(surf_local_pos.x * inv_a2, surf_local_pos.y * inv_b2, surf_local_pos.z * inv_c2);
		float nl = length(ln);
		surf_local_nrm = (nl > 1e-12) ? (ln / nl) : vec3(0.0, 0.0, 1.0);
	}
	bent_local_dir = d;
	out_scatter = accum;
	out_transmittance = trans;
}

struct BodyHitGeom {
	bool hit;
	uint bi;
	vec2 t_ds;
	ds_vec3 ray_pos_ds;
	ds_vec3 ray_dir_unit_ds;
	vec3 ray_dir;
	vec3 nrm;
	ds_vec3 local_hit_ds;
	vec3 local_nrm;
	ds_vec4 body_q;
	vec2 radius_ds;
	vec2 scale_a_ds;
	vec2 scale_b_ds;
	vec2 scale_c_ds;
	float coverage;
	bool is_point_lod;
	bool is_simple_lod;
	bool march_handled_atmo;
	vec3 march_scatter;
	vec3 march_trans;
};

bool intersect_bodies_geom(ds_vec3 ray_pos_ds, ds_vec3 ray_dir_ds, float max_dist, out BodyHitGeom out_geom, out vec4 out_limb_rgba, inout ds_vec3 inout_ray_dir) {
	out_geom.hit = false;
	out_geom.bi = 0u;
	out_geom.t_ds = ds_from_f(max_dist);
	out_geom.ray_pos_ds = ray_pos_ds;
	out_geom.ray_dir_unit_ds = dsv3_norm(ray_dir_ds);
	out_geom.ray_dir = dsv3_to_vec3(out_geom.ray_dir_unit_ds);
	out_geom.nrm = vec3(0.0, 0.0, 1.0);
	out_geom.local_hit_ds = dsv3_zero();
	out_geom.local_nrm = vec3(0.0, 0.0, 1.0);
	out_geom.body_q = dsv4(DS_ONE, DS_ZERO, DS_ZERO, DS_ZERO);
	out_geom.radius_ds = DS_ONE;
	out_geom.scale_a_ds = DS_ONE;
	out_geom.scale_b_ds = DS_ONE;
	out_geom.scale_c_ds = DS_ONE;
	out_geom.coverage = 0.0;
	out_geom.is_point_lod = false;
	out_geom.is_simple_lod = false;
	out_geom.march_handled_atmo = false;
	out_geom.march_scatter = vec3(0.0);
	out_geom.march_trans = vec3(1.0);

	bool hit_any = false;
	vec2 best_t_ds = ds_from_f(max_dist);
	out_limb_rgba = vec4(0.0, 0.0, 0.0, 1.0);
	bool enable_atmo = (pc.render_flags & (1u << 15)) != 0u;
	ds_vec3 ray_dir_unit_ds = out_geom.ray_dir_unit_ds;
	vec3 ray_dir = out_geom.ray_dir;
	float global_atmo = f64(pc.body_atmosphere_global_intensity);
	float fov_f = f64(pc.field_of_view_rad);

	bool use_bvh = (pc.body_bvh_enabled != 0u) && (pc.body_bvh_node_count > 0u) && (pc.body_count >= pc.body_bvh_min_bodies);
	vec3 bvh_orig = dsv3_to_vec3(ray_pos_ds);
	if (use_bvh && segment_outside_radial_shell(bvh_orig, ray_dir, max_dist)) {
		return false;
	}
	uint bvh_stack[32];
	int bvh_sp = 0;
	vec3 bvh_inv_dir = safe_inv_dir(ray_dir);
	if (use_bvh && ray_aabb_hit(bvh_orig, bvh_inv_dir, best_t_ds.x * 1.0001 + 1.0e-4, 0u)) {
		bvh_stack[bvh_sp++] = 0u;
	}
	uint linear_bi = 0u;
	while (use_bvh ? (bvh_sp > 0) : (linear_bi < pc.body_count)) {
		uint bi;
		if (use_bvh) {
			uint node_idx = bvh_stack[--bvh_sp];
			GpuBodyBvhNode bnode = bvh_nodes[node_idx];
			if ((bnode.count_or_right & 0x80000000u) == 0u) {
				float t_bound = best_t_ds.x * 1.0001 + 1.0e-4;
				if (bvh_sp < 30) {
					if (ray_aabb_hit(bvh_orig, bvh_inv_dir, t_bound, bnode.left_or_first)) {
						bvh_stack[bvh_sp++] = bnode.left_or_first;
					}
					if (ray_aabb_hit(bvh_orig, bvh_inv_dir, t_bound, bnode.count_or_right)) {
						bvh_stack[bvh_sp++] = bnode.count_or_right;
					}
				}
				continue;
			}
			bi = bnode.left_or_first;
		} else {
			bi = linear_bi++;
		}
		if (bodies[bi].preset_3d == 8u) continue;
		ds_vec3 bpos_ds = body_center_ds(bi);
		vec2 b_rad_raw_ds = ds_from_u64(bodies[bi].radius);
		if (dsv3_bad(bpos_ds) || ds_bad(b_rad_raw_ds)) continue;
		vec2 radius_ds = ds_clamp(b_rad_raw_ds, vec2(1.0e-6, 0.0), vec2(1.0e15, 0.0));
		vec2 oblateness_ds = ds_clamp(ds_from_u64(bodies[bi].oblateness_ratio), vec2(0.1, 0.0), vec2(5.0, 0.0));

		vec2 scale_a_ds = radius_ds, scale_b_ds = radius_ds, scale_c_ds = radius_ds;
		uint geom = bodies[bi].geometry_model;
		if (geom == 0u) scale_c_ds = ds_mul(radius_ds, oblateness_ds);
		else if (geom == 2u) scale_c_ds = ds_div(radius_ds, ds_max(oblateness_ds, vec2(0.1, 0.0)));
		else if (geom == 3u) { scale_b_ds = ds_mul(radius_ds, vec2(0.85, 0.0)); scale_c_ds = ds_mul(radius_ds, oblateness_ds); }

		#if ENABLE_COMPLEX_GEOMETRY
		uint cs_idx = bodies[bi].complex_shape_index;
		bool has_complex = ((SPEC_SPECIALIZED == 0u) || (SPEC_HAS_COMPLEX_BODIES != 0u)) && (cs_idx != 0xFFFFFFFFu) && (bodies[bi].complex_render_flags != 0u);
		float complex_mult = 1.0;
		if (has_complex) {
			GpuComplexShape cs_info = complex_shapes[cs_idx];
			complex_mult = max(cs_info.axis_scale_x, max(cs_info.axis_scale_y, cs_info.axis_scale_z)) * max(cs_info.bound_radius, 0.2);
		}
#else
		bool has_complex = false;
		float complex_mult = 1.0;
#endif
		float atmo_thick = f64(bodies[bi].atmosphere_thickness);
		bool has_extended_atmo = enable_atmo && (bodies[bi].atmosphere_mode != 2u) && (bodies[bi].atmosphere_detail_level > 0u) && (atmo_thick > 0.0) && (global_atmo > 0.0);
		float atmo_outer_mult = has_extended_atmo ? (1.0 + atmo_shell_fraction_f(bi)) : 1.0;

		ds_vec3 o_ds = dsv3_sub(ray_pos_ds, bpos_ds);
		vec2 bound_radius_ds = ds_mul(ds_max(scale_a_ds, ds_max(scale_b_ds, scale_c_ds)), ds_from_f(complex_mult * atmo_outer_mult));
		vec2 max_reach_ds = ds_add(bound_radius_ds, best_t_ds);
		vec2 dist_sq_ds = dsv3_len2(o_ds);
		if (best_t_ds.x < 1.0e18 && ds_gt(dist_sq_ds, ds_mul(max_reach_ds, max_reach_ds))) continue;
		vec2 bound_b_ds = dsv3_dot(o_ds, ray_dir_unit_ds);
		vec2 bound_disc_ds = ds_sub(ds_mul(bound_b_ds, bound_b_ds), ds_sub(dist_sq_ds, ds_mul(bound_radius_ds, bound_radius_ds)));
		if (bound_disc_ds.x < 0.0) continue;
		vec2 bound_root_ds = ds_sqrt(bound_disc_ds);
		if (ds_add(ds_neg(bound_b_ds), bound_root_ds).x < 1.0e-5 || ds_gt(ds_sub(ds_neg(bound_b_ds), bound_root_ds), best_t_ds)) continue;

		ds_vec4 body_q = body_orientation_ds(bi);
		ds_vec3 local_o_ds = quat_rotate_inverse_ds(body_q, o_ds);
		ds_vec3 local_d_ds = quat_rotate_inverse_ds(body_q, ray_dir_unit_ds);

		ds_vec3 o_norm_ds = dsv3(ds_div(local_o_ds.x, scale_a_ds), ds_div(local_o_ds.y, scale_b_ds), ds_div(local_o_ds.z, scale_c_ds));
		ds_vec3 d_norm_ds = dsv3(ds_div(local_d_ds.x, scale_a_ds), ds_div(local_d_ds.y, scale_b_ds), ds_div(local_d_ds.z, scale_c_ds));
		vec2 A_ds = dsv3_len2(d_norm_ds);
		vec2 o_dot_d_ds = dsv3_dot(o_norm_ds, d_norm_ds);
		vec2 B_ds = ds_mul(DS_TWO, o_dot_d_ds);
		vec2 C_ds = ds_sub(dsv3_len2(o_norm_ds), DS_ONE);
		vec2 t_mid_ds = (A_ds.x > 1.0e-30) ? ds_neg(ds_div(o_dot_d_ds, A_ds)) : DS_ZERO;
		ds_vec3 p_closest_ds = dsv3_add(o_norm_ds, dsv3_scale(d_norm_ds, t_mid_ds));
		vec2 discr_ds = ds_mul(vec2(4.0, 0.0), ds_mul(A_ds, ds_sub(DS_ONE, dsv3_len2(p_closest_ds))));
		vec2 t_ds = vec2(-1.0, 0.0);
		ds_vec3 local_hit_ds = dsv3_zero();
		ds_vec3 local_nrm_ds = dsv3(DS_ZERO, DS_ZERO, DS_ONE);
		bool march_handled_atmo = false;
		vec3 march_scatter = vec3(0.0), march_trans = vec3(1.0);

		if (has_extended_atmo && bodies[bi].atmosphere_detail_level == 3u && pc.body_render_low_power_mode == 0u) {
			LightSample light_pre = resolve_body_light(bpos_ds, bi);
			vec3 local_light = dsv3_to_vec3(quat_rotate_inverse_ds(body_q, dsv3_from_vec3(light_pre.direction)));
			bool m_crossed, m_hit;
			float m_t;
			vec3 m_pos, m_nrm, m_dir;
			march_curved_refractive_atmosphere(bi, dsv3_to_vec3(local_o_ds), dsv3_to_vec3(local_d_ds), local_light, light_pre.color, light_pre.intensity, light_pre.lit, scale_a_ds.x, scale_b_ds.x, scale_c_ds.x, best_t_ds.x, m_crossed, m_hit, m_t, m_pos, m_nrm, m_dir, march_scatter, march_trans);
			if (m_crossed) {
				march_handled_atmo = true;
				inout_ray_dir = quat_rotate_ds(body_q, dsv3_from_vec3(m_dir));
				if (m_hit && m_t > 1e-6 && m_t < best_t_ds.x) {
					t_ds = ds_from_f(m_t); local_hit_ds = dsv3_from_vec3(m_pos); local_nrm_ds = dsv3_from_vec3(m_nrm);
				} else {
					float trans_avg = (march_trans.x + march_trans.y + march_trans.z) / 3.0;
					out_limb_rgba.rgb += out_limb_rgba.a * march_scatter;
					out_limb_rgba.a *= trans_avg;
					continue;
				}
			}
		}

		#if ENABLE_COMPLEX_GEOMETRY
		if (has_complex && !march_handled_atmo) {
			float c_dist_cam = dsv3_len(o_ds).x;
			float c_ang_px = fov_f / max(float(pc.screen_width), 1.0);
			float c_app_rad = asin(clamp(bound_radius_ds.x / max(c_dist_cam, 1e-9), 0.0, 1.0));
			float c_cov = c_app_rad / max(c_ang_px, 1e-12);
			float ct_hit;
			vec3 c_pos;
			vec3 c_nrm;
			if (!intersect_complex_body_f(cs_idx, dsv3_to_vec3(local_o_ds), dsv3_to_vec3(local_d_ds), scale_a_ds.x, scale_b_ds.x, scale_c_ds.x, c_cov, best_t_ds.x, ct_hit, c_pos, c_nrm)) {
				continue;
			}
			t_ds = ds_from_f(ct_hit);
			if (t_ds.x <= 1.0e-6 || ds_ge(t_ds, best_t_ds)) continue;
			local_hit_ds = dsv3_from_vec3(c_pos);
			local_nrm_ds = dsv3_from_vec3(c_nrm);
		} else if (!march_handled_atmo) {
#else
		if (!march_handled_atmo) {
#endif
			if (A_ds.x > 1.0e-30 && discr_ds.x >= 0.0) {
				vec2 sd_ds = ds_sqrt(discr_ds);
				vec2 q_ds = (B_ds.x < 0.0)
					? ds_mul(DS_HALF, ds_add(ds_neg(B_ds), sd_ds))
					: ds_mul(vec2(-0.5, 0.0), ds_add(B_ds, sd_ds));
				vec2 t1_ds = (abs(q_ds.x) > 1.0e-30) ? ds_div(C_ds, q_ds) : ds_div(ds_sub(ds_neg(B_ds), sd_ds), ds_mul(DS_TWO, A_ds));
				vec2 t2_ds = ds_div(q_ds, A_ds);
				if (B_ds.x >= 0.0) {
					vec2 tmp_t = t1_ds;
					t1_ds = t2_ds;
					t2_ds = tmp_t;
				}
				if (t1_ds.x > 1.0e-6) t_ds = t1_ds;
				else if (t2_ds.x > 1.0e-6 && C_ds.x < -1.0e-5) t_ds = t2_ds;
			}
			if (t_ds.x <= 1.0e-6 || ds_ge(t_ds, best_t_ds)) {
				if (has_extended_atmo && A_ds.x > 1.0e-30) {
					vec2 t_closest_ds = ds_div(ds_neg(B_ds), ds_mul(DS_TWO, A_ds));
					if ((t_closest_ds.x > 0.0 && t_closest_ds.x <= max_dist) || (C_ds.x < atmo_outer_mult * atmo_outer_mult - 1.0 && t_closest_ds.x <= 0.0 && max_dist > 1.0e10)) {
						ds_vec3 p_cl_ds = dsv3_add(local_o_ds, dsv3_scale(local_d_ds, ds_max(t_closest_ds, DS_ZERO)));
						ds_vec3 p_cl_norm_ds = dsv3(ds_div(p_cl_ds.x, scale_a_ds), ds_div(p_cl_ds.y, scale_b_ds), ds_div(p_cl_ds.z, scale_c_ds));
						vec2 r_norm_min_ds = dsv3_len(p_cl_norm_ds);
						if (r_norm_min_ds.x > 1.0 && r_norm_min_ds.x < atmo_outer_mult) {
							ds_vec3 world_cl_ds = quat_rotate_ds(body_q, p_cl_ds);
							LightSample light_limb = resolve_body_light(dsv3_add(bpos_ds, world_cl_ds), bi);
							vec3 limb_scat;
							float limb_trans;
							evaluate_atmosphere_limb(bi, dsv3_to_vec3(world_cl_ds), ray_dir, light_limb.direction, light_limb.color, light_limb.intensity, light_limb.lit, r_norm_min_ds.x, limb_scat, limb_trans);
							out_limb_rgba.rgb += out_limb_rgba.a * limb_scat;
							out_limb_rgba.a *= limb_trans;
						}
					}
				}
				continue;
			}
			local_hit_ds = dsv3_add(local_o_ds, dsv3_scale(local_d_ds, t_ds));
			local_nrm_ds = dsv3_norm(dsv3(
				ds_div(ds_div(local_hit_ds.x, scale_a_ds), scale_a_ds),
				ds_div(ds_div(local_hit_ds.y, scale_b_ds), scale_b_ds),
				ds_div(ds_div(local_hit_ds.z, scale_c_ds), scale_c_ds)
			));
		}

		vec3 local_nrm = dsv3_to_vec3(local_nrm_ds);
		vec3 nrm = normalize(dsv3_to_vec3(quat_rotate_ds(body_q, local_nrm_ds)));
		float dist_to_cam = dsv3_len(o_ds).x;
		float angular_pixel_size = fov_f / max(float(pc.screen_width), 1.0);
		float max_axis = max(scale_a_ds.x, max(scale_b_ds.x, scale_c_ds.x));
		float apparent_radius = asin(clamp(max_axis / max(dist_to_cam, 1e-9), 0.0, 1.0));
		float coverage = clamp(apparent_radius / max(angular_pixel_size, 1e-12), 0.0, 1e7);

		best_t_ds = t_ds;
		out_geom.hit = true;
		out_geom.bi = bi;
		out_geom.t_ds = t_ds;
		out_geom.ray_pos_ds = ray_pos_ds;
		out_geom.ray_dir_unit_ds = ray_dir_unit_ds;
		out_geom.ray_dir = ray_dir;
		out_geom.nrm = nrm;
		out_geom.local_hit_ds = local_hit_ds;
		out_geom.local_nrm = local_nrm;
		out_geom.body_q = body_q;
		out_geom.radius_ds = radius_ds;
		out_geom.scale_a_ds = scale_a_ds;
		out_geom.scale_b_ds = scale_b_ds;
		out_geom.scale_c_ds = scale_c_ds;
		out_geom.coverage = coverage;
		out_geom.is_point_lod = (pc.body_render_low_power_mode == 0u) && (coverage < float(max(pc.body_render_point_pixel_threshold, 1u)));
		out_geom.is_simple_lod = (pc.body_render_low_power_mode != 0u) || out_geom.is_point_lod || (coverage < float(pc.body_render_lod_pixel_threshold));
		out_geom.march_handled_atmo = march_handled_atmo;
		out_geom.march_scatter = march_scatter;
		out_geom.march_trans = march_trans;
		hit_any = true;
	}
	return hit_any;
}

vec3 shade_body_hit(BodyHitGeom g) {
	uint bi = g.bi;
	uint lighting_detail = min(pc.body_lighting_detail, 2u);
	bool enable_atmo = (pc.render_flags & (1u << 15)) != 0u;
	ds_vec3 hit_pos_ds = dsv3_add(g.ray_pos_ds, dsv3_scale(g.ray_dir_unit_ds, g.t_ds));
	vec3 nrm = g.nrm;
	vec3 surf = body_primary_color(bi);
	vec3 surface_emissive = vec3(0.0);
	float surface_city_speckle = 0.0, surface_layer_cover = 0.0;
	float view_dot_n = max(0.0, dot(-g.ray_dir, nrm));
	LightSample body_light = resolve_body_light(hit_pos_ds, bi);
	float raw_ndl = body_light.lit ? dot(nrm, body_light.direction) : 1.0;
	bool photo_surface = (bodies[bi].surface_texture_mode >= 13u) && (pc.body_render_low_power_mode == 0u);
	float terminator_softness = photo_surface ? max(pc.light_terminator_softness, bodies[bi].earth_terminator_softness) : pc.light_terminator_softness;
	bool shadowed = false;
	if (!g.is_point_lod && lighting_detail != 0u && body_light.lit && raw_ndl > -terminator_softness && (pc.render_flags & (1u << 16)) != 0u) {
		shadowed = light_is_occluded(hit_pos_ds, body_light, bi);
	}
	float effective_sun_facing = shadowed ? -1.0 : raw_ndl;

	if (!g.is_simple_lod || photo_surface) {
		vec3 radial_pos = normalize(dsv3_to_vec3(dsv3(ds_div(g.local_hit_ds.x, g.scale_a_ds), ds_div(g.local_hit_ds.y, g.scale_b_ds), ds_div(g.local_hit_ds.z, g.scale_c_ds))));
		surf = shade_body_surface(bi, radial_pos, float(effective_sun_facing), view_dot_n, surface_emissive, surface_city_speckle, surface_layer_cover, g.coverage * TWO_PI_F);
	}

	vec3 solar_trans = (!g.is_simple_lod && enable_atmo) ? evaluate_solar_atmosphere_transmittance(bi, nrm, body_light.direction, body_light.lit, shadowed) : vec3(1.0);
	vec3 light_factor = vec3(1.0);
	vec3 specular_add = vec3(0.0);
	if (!g.is_point_lod) {
		float lit_amount = body_light.lit ? (shadowed ? 0.0 : wrapped_diffuse(raw_ndl, terminator_softness)) : 1.0;
		light_factor = vec3(body_light.lit ? pc.light_ambient : 0.0) + body_light.color * solar_trans * (lit_amount * body_light.intensity);
		if (pc.body_emission_lighting_enabled != 0u && lighting_detail != 0u) {
			light_factor += emitted_irradiance(hit_pos_ds, nrm, bi, body_light.source_index);
		}
		if (lighting_detail != 0u && body_light.lit && !shadowed && raw_ndl > 0.0) {
			vec3 half_vec = body_light.direction - g.ray_dir;
			float half_len = length(half_vec);
			if (half_len > 1e-9) {
				float spec_dot = max(0.0, dot(nrm, half_vec / half_len));
				float rough = clamp(f64(bodies[bi].specular_roughness), 0.0, 1.0);
				float spec = pow(spec_dot, 4.0 + (1.0 - rough) * 80.0) * ((1.0 - rough) * 0.6);
				specular_add = body_light.color * solar_trans * (spec * body_light.intensity * pc.light_specular_scale);
			}
		}
	}
	float self_glow = max(f64(bodies[bi].emission_intensity), 0.0) * max(bodies[bi].emission_self_glow, 0.0);
	light_factor += vec3(self_glow);
	surf = surf * light_factor + specular_add;

	if (!g.is_point_lod && bodies[bi].thermal_inertia > 0.0) {
		vec3 ax = normalize(dsv3_to_vec3(quat_rotate_ds(g.body_q, source_spin_axis_ds(bi))));
		float c_lag = cos(bodies[bi].thermal_phase_lag_rad), s_lag = sin(bodies[bi].thermal_phase_lag_rad);
		vec3 l_lag = body_light.direction * c_lag + cross(ax, body_light.direction) * s_lag + ax * dot(ax, body_light.direction) * (1.0 - c_lag);
		float thermal_ndl = body_light.lit ? dot(nrm, l_lag) : 1.0;
		float cond = clamp(bodies[bi].surface_conductivity, 0.0, 1.0), ret = clamp(bodies[bi].night_heat_retention, 0.0, 1.0);
		float therm_wrap = clamp((thermal_ndl + 0.15 + 0.65 * cond) / (1.15 + 0.65 * cond), 0.0, 1.0);
		float residual_heat = (ret * 0.55 + (1.0 - ret * 0.55) * therm_wrap) * bodies[bi].thermal_inertia;
		float b_temp = f64(bodies[bi].temperature);
		float eff_temp = b_temp * (0.65 + 0.75 * residual_heat) + bodies[bi].tidal_heating_power * 180.0;
		vec3 planck_col = body_blackbody_rgb(eff_temp);
		float hot_emit = clamp((eff_temp - 550.0) / 1400.0, 0.0, 3.0) * residual_heat;
		float warm_ir = residual_heat * clamp(b_temp / 1500.0, 0.02, 0.35) * 0.32;
		surf += planck_col * hot_emit + vec3(1.10, 0.42, 0.12) * warm_ir;
	}
	if (!g.is_point_lod && bodies[bi].tidal_heating_power > 0.0) {
		float f_scale = clamp(bodies[bi].geothermal_fissure_scale, 0.5, 64.0);
		vec3 fp = g.local_nrm * f_scale;
		float fn1 = abs(surface_fbm(fp, 3u, 0.55)), fn2 = abs(surface_fbm(fp * 1.9 + vec3(13.7, -7.1, 5.3), 2u, 0.5));
		float crack = pow(clamp(1.0 - min(fn1, fn2) * 2.8, 0.0, 1.0), 4.0);
		float heat_p = bodies[bi].tidal_heating_power * (0.75 + 0.5 * clamp(bodies[bi].tidal_love_k2, 0.0, 1.5) * max(1.0 - g.local_nrm.z * g.local_nrm.z, 0.0));
		surf += vec3(1.55, 0.62, 0.14) * (crack * heat_p * bodies[bi].geothermal_fissure_glow) + vec3(1.10, 0.28, 0.04) * (heat_p * 0.14);
	}
	if (!g.is_point_lod) {
		float night_gain = clamp(1.0 - max(0.0, effective_sun_facing) * 5.0, 0.0, 1.0) * (1.0 - surface_layer_cover);
		surf += vec3(1.1, 0.95, 0.6) * (night_gain * f64(bodies[bi].night_side_light_intensity) * surface_city_speckle);
	}
	surf += surface_emissive * (photo_surface ? (1.0 + self_glow) : 1.0);

	if ((pc.render_flags & (1u << 13)) != 0u) {
		vec3 vel = vec3(f64(bodies[bi].velocity_xy.xy), f64(bodies[bi].velocity_xy.zw), f64(bodies[bi].velocity_zw.xy));
		float v_sq = dot(vel, vel);
		if (v_sq > 1e-12) {
			float beta = min(sqrt(v_sq), 0.9999);
			float beta_dot_n = dot(vel, g.ray_dir) / beta;
			float gamma = 1.0 / sqrt(1.0 - beta * beta);
			float doppler = 1.0 / (gamma * (1.0 - beta * beta_dot_n));
			surf *= clamp(doppler * doppler * doppler, 0.1, 10.0);
		}
	}
	float b_mass = f64(bodies[bi].mass);
	if ((pc.render_flags & (1u << 14)) != 0u && b_mass > 0.0) {
		float z_factor = sqrt(max(1.0 - 2.0 * b_mass / g.radius_ds.x, 0.05));
		surf *= vec3(z_factor, z_factor * 0.9, z_factor * 0.7);
	}
	if (enable_atmo && !g.is_simple_lod && bodies[bi].atmosphere_mode != 2u) {
		if (g.march_handled_atmo) surf = surf * g.march_trans + g.march_scatter;
		else surf = evaluate_atmosphere_surface(bi, g.ray_dir, nrm, body_light.direction, body_light.color, body_light.intensity, body_light.lit, shadowed, view_dot_n, surf);
	}

	if (any(isnan(surf)) || any(isinf(surf))) surf = vec3(0.0);
	return clamp(surf, 0.0, 10.0);
}

bool intersect_bodies_ext(ds_vec3 ray_pos_ds, ds_vec3 ray_dir_ds, float max_dist, out vec3 out_color, out uint out_status, out float out_hit_dist, out vec4 out_limb_rgba, inout ds_vec3 inout_ray_dir) {
	BodyHitGeom geom;
	bool hit_any = intersect_bodies_geom(ray_pos_ds, ray_dir_ds, max_dist, geom, out_limb_rgba, inout_ray_dir);
	out_color = hit_any ? shade_body_hit(geom) : vec3(0.0);
	out_status = hit_any ? 16u : 0u;
	out_hit_dist = ds_to_f(geom.t_ds);
	return hit_any;
}

bool intersect_bodies(ds_vec3 ray_pos_ds, ds_vec3 ray_dir_ds, float max_dist, out vec3 out_color, out uint out_status, out float out_hit_dist) {
	vec4 unused_limb;
	ds_vec3 unused_dir = ray_dir_ds;
	return intersect_bodies_ext(ray_pos_ds, ray_dir_ds, max_dist, out_color, out_status, out_hit_dist, unused_limb, unused_dir);
}

bool intersect_bodies_ext(vec3 ray_pos, vec3 ray_dir, float max_dist, out vec3 out_color, out uint out_status, out float out_hit_dist, out vec4 out_limb_rgba, inout vec3 inout_ray_dir) {
	ds_vec3 bent_ds = dsv3_from_vec3(inout_ray_dir);
	bool hit = intersect_bodies_ext(dsv3_from_vec3(ray_pos), dsv3_from_vec3(ray_dir), max_dist, out_color, out_status, out_hit_dist, out_limb_rgba, bent_ds);
	inout_ray_dir = dsv3_to_vec3(bent_ds);
	return hit;
}

bool intersect_bodies(vec3 ray_pos, vec3 ray_dir, float max_dist, out vec3 out_color, out uint out_status, out float out_hit_dist) {
	vec4 unused_limb;
	vec3 unused_dir = ray_dir;
	return intersect_bodies_ext(ray_pos, ray_dir, max_dist, out_color, out_status, out_hit_dist, unused_limb, unused_dir);
}

ds_vec3 rotate_between_unit_dirs_ds(ds_vec3 v, ds_vec3 from_dir, ds_vec3 to_dir) {
	ds_vec3 axis = dsv3_cross(from_dir, to_dir);
	vec2 s2 = dsv3_len2(axis);
	if (s2.x <= float(R_DIR_BENT_EPS)) return v;
	vec2 c = ds_clamp(dsv3_dot(from_dir, to_dir), vec2(-1.0, 0.0), DS_ONE);
	vec2 s = ds_sqrt(s2);
	ds_vec3 u = dsv3_scale(axis, ds_div(DS_ONE, s));
	vec2 uv = dsv3_dot(u, v);
	return dsv3_add(dsv3_add(dsv3_scale(v, c), dsv3_scale(dsv3_cross(u, v), s)), dsv3_scale(u, ds_mul(uv, ds_sub(DS_ONE, c))));
}

#endif
