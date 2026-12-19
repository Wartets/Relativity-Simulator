uint hash_u32(uint x) {
	x ^= x >> 16;
	x *= 0x7feb352dU;
	x ^= x >> 15;
	x *= 0x846ca68bU;
	x ^= x >> 16;
	return x;
}

float hash_to_float(uint x) {
	return float(hash_u32(x) & 0x00FFFFFFU) * (1.0 / 16777216.0);
}

float body_hash3_f(ivec3 p) {
	uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u + uint(p.z) * 2147483647u;
	return hash_to_float(h) * 2.0 - 1.0;
}

float body_value_noise(vec3 p) {
	ivec3 i0 = ivec3(floor(p));
	vec3 f = p - vec3(i0);
	vec3 u = f * f * (3.0 - 2.0 * f);

	float c000 = body_hash3_f(i0 + ivec3(0, 0, 0));
	float c100 = body_hash3_f(i0 + ivec3(1, 0, 0));
	float c010 = body_hash3_f(i0 + ivec3(0, 1, 0));
	float c110 = body_hash3_f(i0 + ivec3(1, 1, 0));
	float c001 = body_hash3_f(i0 + ivec3(0, 0, 1));
	float c101 = body_hash3_f(i0 + ivec3(1, 0, 1));
	float c011 = body_hash3_f(i0 + ivec3(0, 1, 1));
	float c111 = body_hash3_f(i0 + ivec3(1, 1, 1));

	float c00 = mix(c000, c100, u.x);
	float c10 = mix(c010, c110, u.x);
	float c01 = mix(c001, c101, u.x);
	float c11 = mix(c011, c111, u.x);

	return mix(mix(c00, c10, u.y), mix(c01, c11, u.y), u.z);
}

float surface_fbm(vec3 p, uint octaves, float roughness) {
	float total = 0.0;
	float amplitude = 1.0;
	float frequency = 1.0;
	float max_val = 0.0;
	for (uint i = 0u; i < octaves; ++i) {
		total += body_value_noise(p * frequency) * amplitude;
		max_val += amplitude;
		amplitude *= roughness;
		frequency *= 2.0;
	}
	return total / max(max_val, 1e-5);
}

float disk_lattice_value(ivec3 p, uint seed) {
	uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u + uint(p.z) * 2147483647u + seed * 1274126177u;
	return float(hash_u32(h) & 0x00FFFFFFu) * (1.0 / 16777216.0) * 2.0 - 1.0;
}

float disk_value_noise(vec3 p, uint seed) {
	vec3 base = floor(p);
	ivec3 i0 = ivec3(base);
	vec3 f = p - base;
	vec3 u = f * f * (3.0 - 2.0 * f);

	float c000 = disk_lattice_value(i0, seed);
	float c100 = disk_lattice_value(i0 + ivec3(1, 0, 0), seed);
	float c010 = disk_lattice_value(i0 + ivec3(0, 1, 0), seed);
	float c110 = disk_lattice_value(i0 + ivec3(1, 1, 0), seed);
	float c001 = disk_lattice_value(i0 + ivec3(0, 0, 1), seed);
	float c101 = disk_lattice_value(i0 + ivec3(1, 0, 1), seed);
	float c011 = disk_lattice_value(i0 + ivec3(0, 1, 1), seed);
	float c111 = disk_lattice_value(i0 + ivec3(1, 1, 1), seed);

	float c00 = mix(c000, c100, u.x);
	float c10 = mix(c010, c110, u.x);
	float c01 = mix(c001, c101, u.x);
	float c11 = mix(c011, c111, u.x);
	return mix(mix(c00, c10, u.y), mix(c01, c11, u.y), u.z);
}

float disk_fractal_noise(vec3 p, int octaves, uint seed) {
	float total = 0.0;
	float amplitude = 1.0;
	float frequency = 1.0;
	float normalization = 0.0;
	for (int octave = 0; octave < octaves; ++octave) {
		total += disk_value_noise(p * frequency, seed + uint(octave) * 7919u) * amplitude;
		normalization += amplitude;
		amplitude *= 0.5;
		frequency *= 2.0;
	}
	return total / max(normalization, 1e-5);
}

float disk_smooth_unit(float x) {
	float t = clamp(x, 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t);
}

vec3 disk_grade_emission(DiskProfile disk, vec3 linear_color, float gain) {
	vec3 color = linear_color * gain;
	float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
	color = max(vec3(0.0), vec3(luma) + (color - vec3(luma)) * disk.color_saturation);
	color *= vec3(1.0) + (vec3(disk.tint_r, disk.tint_g, disk.tint_b) - vec3(1.0)) * disk.tint_strength;
	return color;
}

float surface_hash3(ivec3 p, uint seed) {
	uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u + uint(p.z) * 2147483647u + seed * 1274126177u;
	return hash_to_float(h);
}

void surface_voronoi_3d(vec3 p, uint seed, out float out_f1, out float out_f2) {
	ivec3 ip = ivec3(floor(p));
	float f1 = 1.0e9;
	float f2 = 1.0e9;
	for (int dz = -1; dz <= 1; ++dz) {
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				ivec3 cell = ip + ivec3(dx, dy, dz);
				vec3 pt = vec3(cell) + vec3(surface_hash3(cell, seed), surface_hash3(cell, seed + 131u), surface_hash3(cell, seed + 263u));
				float d = length(pt - p);
				if (d < f1) {
					f2 = f1;
					f1 = d;
				} else if (d < f2) {
					f2 = d;
				}
			}
		}
	}
	out_f1 = f1;
	out_f2 = f2;
}

float surface_pattern_value(uint pattern, vec3 p, float theta, float phi, float scale, uint octaves, uint raw_seed) {
	bool packed = ((raw_seed & 0xF0000000u) == 0xA0000000u) || ((raw_seed & 0xF0000000u) == 0xB0000000u);
	uint seed = packed ? (raw_seed & 0xFFFu) : raw_seed;
	float warp_amount = packed ? (float((raw_seed >> 12u) & 0xFu) * 0.2) : 0.0;
	uint aniso_bits = packed ? ((raw_seed >> 20u) & 0xFu) : 4u;
	float aniso = pow(2.0, (float(aniso_bits) - 4.0) * 0.25);

	vec3 wp = vec3(p.x * aniso, p.y * aniso, p.z / max(aniso, 0.1));
	vec3 q = wp * scale + vec3(float(seed % 977u) * 0.731, -float(seed % 613u) * 0.417, float(seed % 389u) * 0.293);

	if (warp_amount > 0.0) {
		uint wo = min(octaves, 4u);
		vec3 dw = vec3(
			surface_fbm(q * 0.7 + vec3(3.1, -1.7, 5.3), wo, 0.55),
			surface_fbm(q * 0.7 + vec3(-4.3, 2.9, -2.1), wo, 0.55),
			surface_fbm(q * 0.7 + vec3(1.9, 6.1, -3.7), wo, 0.55)
		);
		q += dw * warp_amount;
	}

	if (pattern == 1u) {
		float r = 1.0 - abs(surface_fbm(q, octaves, 0.5));
		return r * r;
	}
	if (pattern == 2u) return abs(surface_fbm(q, octaves, 0.5));
	if (pattern == 3u) return 0.5 + 0.5 * sin(theta * scale * 2.0 + surface_fbm(q, octaves, 0.5) * 2.0);
	if (pattern == 4u) return 0.5 + 0.5 * sin(phi * scale + surface_fbm(q, octaves, 0.5) * 2.0);
	if (pattern == 5u) {
		float n = 0.5 + 0.5 * surface_fbm(q * 4.0, 2u, 0.5);
		return smoothstep(0.55, 1.0, n);
	}
	if (pattern == 6u) {
		float c = 0.5 + 0.5 * surface_fbm(q, octaves, 0.5);
		return clamp(smoothstep(0.55, 0.62, c) - 0.6 * smoothstep(0.62, 0.85, c), 0.0, 1.0);
	}
	if (pattern == 7u) {
		float n = surface_fbm(q, octaves, 0.5);
		return pow(clamp(1.0 - abs(n) * 2.2, 0.0, 1.0), 6.0);
	}
	if (pattern == 8u) return 0.5 + 0.5 * sin((phi + theta) * scale * 0.5 + surface_fbm(q, octaves, 0.5) * 6.0);
	if (pattern == 9u) {
		float warp = surface_fbm(q * 0.5, 2u, 0.5);
		return 0.5 + 0.5 * surface_fbm(q + vec3(warp * 1.5), octaves, 0.55);
	}
	if (pattern == 10u) {
		float f1, f2;
		surface_voronoi_3d(q * 0.6, seed, f1, f2);
		return clamp(1.0 - f1 * 1.25, 0.0, 1.0);
	}
	if (pattern == 11u) {
		float f1, f2;
		surface_voronoi_3d(q * 0.6, seed, f1, f2);
		return clamp(1.0 - smoothstep(0.02, 0.22, f2 - f1), 0.0, 1.0);
	}
	if (pattern == 12u) {
		float w1 = surface_fbm(q * 0.65, min(octaves, 4u), 0.55);
		float w2 = surface_fbm(q * 1.2 + vec3(w1 * 2.4, -w1 * 2.4, w1 * 1.8), octaves, 0.58);
		return clamp(0.5 + 0.5 * w2, 0.0, 1.0);
	}
	if (pattern == 13u) {
		float f1, f2;
		surface_voronoi_3d(q * 0.35, seed + 71u, f1, f2);
		float swirl = exp(-f1 * 3.5);
		float angle = phi * 3.0 + f1 * 14.0 + surface_fbm(q * 1.2, 3u, 0.5) * 3.0;
		return clamp(swirl * (0.6 + 0.4 * sin(angle)), 0.0, 1.0);
	}
	if (pattern == 14u) {
		float u = phi * scale * 0.45;
		float v = (theta - 1.5707963) * scale * 0.45;
		float hx = abs(sin(u));
		float hy = abs(sin(0.5 * u + 0.8660254 * v));
		float hz = abs(sin(-0.5 * u + 0.8660254 * v));
		return 1.0 - smoothstep(0.05, 0.14, min(hx, min(hy, hz)));
	}
	if (pattern == 15u) {
		vec3 g = abs(q - round(q));
		float grid = min(g.x, min(g.y, g.z));
		float mask_n = 0.5 + 0.5 * surface_fbm(q * 0.35 + vec3(11.0), 2u, 0.5);
		return (1.0 - smoothstep(0.03, 0.09, grid)) * smoothstep(0.35, 0.65, mask_n);
	}
	if (pattern == 16u) {
		float elev = 0.5 + 0.5 * surface_fbm(q * 0.8, octaves, 0.52);
		return smoothstep(0.46, 0.52, elev) * 0.5 + smoothstep(0.55, 0.85, elev) * 0.5;
	}
	if (pattern == 17u) {
		float a = abs(surface_fbm(q, octaves, 0.55));
		float b = abs(surface_fbm(q * 1.8 + vec3(17.3), max(octaves - 1u, 1u), 0.5));
		return pow(clamp(1.0 - min(a, b) * 3.0, 0.0, 1.0), 4.0);
	}
	if (pattern == 18u) {
		float curtain = sin(phi * scale * 0.8 + surface_fbm(q * 0.6, 3u, 0.5) * 5.0);
		float ripple = 0.5 + 0.5 * sin(theta * scale * 2.5 + surface_fbm(q * 1.5 + vec3(7.0), 2u, 0.5) * 3.0);
		return clamp(pow(abs(curtain), 2.0) * ripple, 0.0, 1.0);
	}
	if (pattern == 19u) {
		float n1 = abs(surface_fbm(q * 1.1, octaves, 0.52));
		float n2 = abs(surface_fbm(q * 1.3 + vec3(23.7), octaves, 0.52));
		return clamp((exp(-6.0 * n1) + exp(-6.0 * n2)) * 0.6, 0.0, 1.0);
	}
	return 0.5 + 0.5 * surface_fbm(q, octaves, 0.5);
}

float surface_mask_value(uint mask, float cos_t, float sun, float vdn, float width) {
	if (mask == 1u) return smoothstep(1.0 - width, 1.0, abs(cos_t));
	if (mask == 2u) return 1.0 - smoothstep(0.0, width, abs(cos_t));
	if (mask == 3u) return smoothstep(-0.5 * width, 0.5 * width, cos_t);
	if (mask == 4u) return 1.0 - smoothstep(-0.5 * width, 0.5 * width, cos_t);
	if (mask == 5u) return smoothstep(-0.5 * width, 0.5 * width, sun);
	if (mask == 6u) return 1.0 - smoothstep(-0.5 * width, 0.5 * width, sun);
	if (mask == 7u) {
		float lat = abs(cos_t);
		return smoothstep(0.2, 0.4, lat) * (1.0 - smoothstep(0.75 - width * 0.3, 0.9, lat));
	}
	if (mask == 8u) return 1.0 - smoothstep(0.0, max(width, 0.05), abs(sun));
	if (mask == 9u) {
		float polar_dist = 1.0 - abs(cos_t);
		return exp(-pow((polar_dist - 0.14) / max(width * 0.25, 0.02), 2.0));
	}
	if (mask == 10u) return pow(1.0 - clamp(vdn, 0.0, 1.0), max(1.0 / max(width, 0.1), 0.5));
	return 1.0;
}

vec3 surface_apply_blend(uint blend, vec3 base, vec3 layer_color, float a) {
	if (blend == 1u) return base + layer_color * a;
	if (blend == 2u) return mix(base, base * layer_color, a);
	if (blend == 3u) return mix(base, vec3(1.0) - (vec3(1.0) - base) * (vec3(1.0) - layer_color), a);
	if (blend == 4u) {
		vec3 lo = 2.0 * base * layer_color;
		vec3 hi = vec3(1.0) - 2.0 * (vec3(1.0) - base) * (vec3(1.0) - layer_color);
		return mix(base, mix(hi, lo, lessThan(base, vec3(0.5))), a);
	}
	if (blend == 5u) return max(base - layer_color * a, vec3(0.0));
	if (blend == 6u) return mix(base, min(base, layer_color), a);
	if (blend == 7u) return mix(base, max(base, layer_color), a);
	if (blend == 8u) {
		vec3 dodged = min(vec3(1.0), base / max(vec3(1.0) - layer_color, vec3(1e-4)));
		return mix(base, dodged, a);
	}
	if (blend == 9u) return mix(base, abs(base - layer_color), a);
	return mix(base, layer_color, a);
}
