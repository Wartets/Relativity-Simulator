#pragma once

#include "relativistic/dynamics/complex_body_geometry.hpp"
#include "relativistic/dynamics/complex_shape_modifiers.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace Relativistic::Dynamics {

class ComplexMeshBuilders {
private:
	[[nodiscard]] static float hash3(int32_t x, int32_t y, int32_t z, uint32_t seed) noexcept {
		uint32_t h = static_cast<uint32_t>(x) * 374761393U + static_cast<uint32_t>(y) * 668265263U + static_cast<uint32_t>(z) * 2147483647U + seed * 1274126177U;
		h ^= h >> 16;
		h *= 0x7feb352dU;
		h ^= h >> 15;
		h *= 0x846ca68bU;
		h ^= h >> 16;
		return static_cast<float>(h & 0x00FFFFFFU) * (1.0f / 16777216.0f) * 2.0f - 1.0f;
	}

	[[nodiscard]] static float noise3(float x, float y, float z, uint32_t seed) noexcept {
		const int32_t xi = static_cast<int32_t>(std::floor(x));
		const int32_t yi = static_cast<int32_t>(std::floor(y));
		const int32_t zi = static_cast<int32_t>(std::floor(z));
		const float fx = x - static_cast<float>(xi);
		const float fy = y - static_cast<float>(yi);
		const float fz = z - static_cast<float>(zi);
		const float u = fx * fx * (3.0f - 2.0f * fx);
		const float v = fy * fy * (3.0f - 2.0f * fy);
		const float w = fz * fz * (3.0f - 2.0f * fz);
		const float c000 = hash3(xi, yi, zi, seed);
		const float c100 = hash3(xi + 1, yi, zi, seed);
		const float c010 = hash3(xi, yi + 1, zi, seed);
		const float c110 = hash3(xi + 1, yi + 1, zi, seed);
		const float c001 = hash3(xi, yi, zi + 1, seed);
		const float c101 = hash3(xi + 1, yi, zi + 1, seed);
		const float c011 = hash3(xi, yi + 1, zi + 1, seed);
		const float c111 = hash3(xi + 1, yi + 1, zi + 1, seed);
		const float c00 = c000 + (c100 - c000) * u;
		const float c10 = c010 + (c110 - c010) * u;
		const float c01 = c001 + (c101 - c001) * u;
		const float c11 = c011 + (c111 - c011) * u;
		const float c0 = c00 + (c10 - c00) * v;
		const float c1 = c01 + (c11 - c01) * v;
		return c0 + (c1 - c0) * w;
	}

	static void append_uv_sphere_grid(
		ComplexMeshData& mesh,
		uint32_t rings,
		uint32_t sectors,
		const std::array<float, 3>& center,
		const std::array<float, 3>& radii,
		uint32_t seed,
		float noise_amp,
		float noise_freq
	) {
		const uint32_t base_v = static_cast<uint32_t>(mesh.vertices.size());
		constexpr float pi = std::numbers::pi_v<float>;
		for (uint32_t r = 0; r <= rings; ++r) {
			const float v = static_cast<float>(r) / static_cast<float>(rings);
			const float theta = v * pi;
			const float st = std::sin(theta);
			const float ct = std::cos(theta);
			for (uint32_t s = 0; s <= sectors; ++s) {
				const float u = static_cast<float>(s) / static_cast<float>(sectors);
				const float phi = u * 2.0f * pi;
				const float nx = st * std::cos(phi);
				const float ny = st * std::sin(phi);
				const float nz = ct;
				float disp = 1.0f;
				if (noise_amp > 0.0f) {
					disp += noise_amp * noise3(nx * noise_freq, ny * noise_freq, nz * noise_freq, seed);
				}
				mesh.vertices.push_back({
					center[0] + nx * radii[0] * disp,
					center[1] + ny * radii[1] * disp,
					center[2] + nz * radii[2] * disp
				});
			}
		}
		const uint32_t stride = sectors + 1U;
		for (uint32_t r = 0; r < rings; ++r) {
			for (uint32_t s = 0; s < sectors; ++s) {
				const uint32_t i0 = base_v + r * stride + s;
				const uint32_t i1 = i0 + 1U;
				const uint32_t i2 = i0 + stride;
				const uint32_t i3 = i2 + 1U;
				if (r != 0U) mesh.indices.push_back({i0, i2, i1});
				if (r + 1U != rings) mesh.indices.push_back({i1, i2, i3});
			}
		}
	}

public:
	[[nodiscard]] static ComplexMeshData generate_torus_knot(
		int p_turns,
		int q_turns,
		float major_r,
		float minor_r,
		uint32_t tubular_segments,
		uint32_t radial_segments
	) {
		ComplexMeshData mesh;
		const uint32_t seg_u = std::clamp(tubular_segments, 16U, 160U);
		const uint32_t seg_v = std::clamp(radial_segments, 6U, 32U);
		constexpr float two_pi = 2.0f * std::numbers::pi_v<float>;
		const float pf = static_cast<float>(p_turns);
		const float qf = static_cast<float>(q_turns);

		auto knot_pos = [&](float t) noexcept -> std::array<float, 3> {
			const float qt = qf * t;
			const float pt = pf * t;
			const float r = major_r + 0.35f * major_r * std::cos(qt);
			return {r * std::cos(pt), r * std::sin(pt), 0.35f * major_r * std::sin(qt)};
		};

		for (uint32_t i = 0; i <= seg_u; ++i) {
			const float t = (static_cast<float>(i) / static_cast<float>(seg_u)) * two_pi;
			const auto p = knot_pos(t);
			const auto p_next = knot_pos(t + 0.005f);
			std::array<float, 3> tang{p_next[0] - p[0], p_next[1] - p[1], p_next[2] - p[2]};
			const float tl = std::max(std::sqrt(tang[0] * tang[0] + tang[1] * tang[1] + tang[2] * tang[2]), 1e-6f);
			tang = {tang[0] / tl, tang[1] / tl, tang[2] / tl};
			const std::array<float, 3> up = (std::abs(tang[2]) < 0.9f) ? std::array<float, 3>{0.0f, 0.0f, 1.0f} : std::array<float, 3>{1.0f, 0.0f, 0.0f};
			std::array<float, 3> norm{
				tang[1] * up[2] - tang[2] * up[1],
				tang[2] * up[0] - tang[0] * up[2],
				tang[0] * up[1] - tang[1] * up[0]
			};
			const float nl = std::max(std::sqrt(norm[0] * norm[0] + norm[1] * norm[1] + norm[2] * norm[2]), 1e-6f);
			norm = {norm[0] / nl, norm[1] / nl, norm[2] / nl};
			const std::array<float, 3> binorm{
				tang[1] * norm[2] - tang[2] * norm[1],
				tang[2] * norm[0] - tang[0] * norm[2],
				tang[0] * norm[1] - tang[1] * norm[0]
			};
			for (uint32_t j = 0; j <= seg_v; ++j) {
				const float v = (static_cast<float>(j) / static_cast<float>(seg_v)) * two_pi;
				const float cv = std::cos(v) * minor_r;
				const float sv = std::sin(v) * minor_r;
				mesh.vertices.push_back({
					p[0] + norm[0] * cv + binorm[0] * sv,
					p[1] + norm[1] * cv + binorm[1] * sv,
					p[2] + norm[2] * cv + binorm[2] * sv
				});
			}
		}

		const uint32_t stride = seg_v + 1U;
		for (uint32_t i = 0; i < seg_u; ++i) {
			for (uint32_t j = 0; j < seg_v; ++j) {
				const uint32_t a = i * stride + j;
				const uint32_t b = a + stride;
				mesh.indices.push_back({a, b, a + 1U});
				mesh.indices.push_back({a + 1U, b, b + 1U});
			}
		}
		return mesh;
	}

	[[nodiscard]] static ComplexMeshData generate_crystalline_cluster(uint32_t crystal_count, uint32_t seed) {
		ComplexMeshData mesh;
		const uint32_t count = std::clamp(crystal_count, 3U, 24U);
		constexpr float two_pi = 2.0f * std::numbers::pi_v<float>;
		for (uint32_t c = 0; c < count; ++c) {
			const float rx = hash3(static_cast<int32_t>(c), 1, 0, seed);
			const float ry = hash3(static_cast<int32_t>(c), 2, 0, seed);
			const float rz = hash3(static_cast<int32_t>(c), 3, 0, seed);
			const float len_dir = std::max(std::sqrt(rx * rx + ry * ry + rz * rz), 1e-4f);
			const std::array<float, 3> axis{rx / len_dir, ry / len_dir, rz / len_dir};
			const std::array<float, 3> helper = (std::abs(axis[2]) < 0.9f) ? std::array<float, 3>{0.0f, 0.0f, 1.0f} : std::array<float, 3>{1.0f, 0.0f, 0.0f};
			std::array<float, 3> u{
				helper[1] * axis[2] - helper[2] * axis[1],
				helper[2] * axis[0] - helper[0] * axis[2],
				helper[0] * axis[1] - helper[1] * axis[0]
			};
			const float ul = std::max(std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]), 1e-4f);
			u = {u[0] / ul, u[1] / ul, u[2] / ul};
			const std::array<float, 3> v{
				axis[1] * u[2] - axis[2] * u[1],
				axis[2] * u[0] - axis[0] * u[2],
				axis[0] * u[1] - axis[1] * u[0]
			};

			const float h_len = 0.65f + 0.45f * std::abs(hash3(static_cast<int32_t>(c), 4, 0, seed));
			const float rad = 0.16f + 0.12f * std::abs(hash3(static_cast<int32_t>(c), 5, 0, seed));
			const uint32_t sides = 6U;
			const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());

			mesh.vertices.push_back({axis[0] * 0.1f, axis[1] * 0.1f, axis[2] * 0.1f});
			for (uint32_t s = 0; s < sides; ++s) {
				const float ang = (static_cast<float>(s) / static_cast<float>(sides)) * two_pi;
				const float ca = std::cos(ang) * rad;
				const float sa = std::sin(ang) * rad;
				mesh.vertices.push_back({
					axis[0] * 0.2f + u[0] * ca + v[0] * sa,
					axis[1] * 0.2f + u[1] * ca + v[1] * sa,
					axis[2] * 0.2f + u[2] * ca + v[2] * sa
				});
			}
			for (uint32_t s = 0; s < sides; ++s) {
				const float ang = (static_cast<float>(s) / static_cast<float>(sides)) * two_pi;
				const float ca = std::cos(ang) * rad * 0.85f;
				const float sa = std::sin(ang) * rad * 0.85f;
				mesh.vertices.push_back({
					axis[0] * h_len + u[0] * ca + v[0] * sa,
					axis[1] * h_len + u[1] * ca + v[1] * sa,
					axis[2] * h_len + u[2] * ca + v[2] * sa
				});
			}
			mesh.vertices.push_back({axis[0] * (h_len + rad * 1.4f), axis[1] * (h_len + rad * 1.4f), axis[2] * (h_len + rad * 1.4f)});

			const uint32_t tip = base + 1U + 2U * sides;
			for (uint32_t s = 0; s < sides; ++s) {
				const uint32_t next_s = (s + 1U) % sides;
				const uint32_t b0 = base + 1U + s;
				const uint32_t b1 = base + 1U + next_s;
				const uint32_t t0 = base + 1U + sides + s;
				const uint32_t t1 = base + 1U + sides + next_s;
				mesh.indices.push_back({base, b1, b0});
				mesh.indices.push_back({b0, b1, t0});
				mesh.indices.push_back({b1, t1, t0});
				mesh.indices.push_back({t0, t1, tip});
			}
		}
		return mesh;
	}

	[[nodiscard]] static ComplexMeshData generate_spiky_starburst(uint32_t resolution, uint32_t spike_freq, float spike_amp, uint32_t seed) {
		ComplexMeshData mesh;
		const uint32_t rings = std::clamp(resolution, 8U, 48U);
		const uint32_t sectors = rings * 2U;
		constexpr float pi = std::numbers::pi_v<float>;
		const float freq = static_cast<float>(std::clamp(spike_freq, 2U, 16U));
		const float amp = std::clamp(spike_amp, 0.05f, 0.6f);

		for (uint32_t r = 0; r <= rings; ++r) {
			const float theta = (static_cast<float>(r) / static_cast<float>(rings)) * pi;
			const float st = std::sin(theta);
			const float ct = std::cos(theta);
			for (uint32_t s = 0; s <= sectors; ++s) {
				const float phi = (static_cast<float>(s) / static_cast<float>(sectors)) * 2.0f * pi;
				const float nx = st * std::cos(phi);
				const float ny = st * std::sin(phi);
				const float nz = ct;
				const float wave = std::abs(std::sin(theta * freq) * std::cos(phi * freq));
				const float n = noise3(nx * 2.0f, ny * 2.0f, nz * 2.0f, seed) * 0.1f;
				const float rad = std::max(0.35f, 0.85f + amp * std::pow(wave, 2.0f) + n);
				mesh.vertices.push_back({nx * rad, ny * rad, nz * rad});
			}
		}
		const uint32_t stride = sectors + 1U;
		for (uint32_t r = 0; r < rings; ++r) {
			for (uint32_t s = 0; s < sectors; ++s) {
				const uint32_t i0 = r * stride + s;
				const uint32_t i1 = i0 + 1U;
				const uint32_t i2 = i0 + stride;
				const uint32_t i3 = i2 + 1U;
				if (r != 0U) mesh.indices.push_back({i0, i2, i1});
				if (r + 1U != rings) mesh.indices.push_back({i1, i2, i3});
			}
		}
		return mesh;
	}

	[[nodiscard]] static ComplexMeshData generate_tri_lobe_asteroid(uint32_t resolution, uint32_t seed) {
		ComplexMeshData mesh;
		const uint32_t rings = std::clamp(resolution / 2U, 6U, 24U);
		const uint32_t sectors = rings * 2U;
		append_uv_sphere_grid(mesh, rings, sectors, {0.48f, 0.0f, 0.0f}, {0.52f, 0.45f, 0.45f}, seed, 0.15f, 2.5f);
		append_uv_sphere_grid(mesh, rings, sectors, {-0.38f, 0.35f, 0.12f}, {0.44f, 0.42f, 0.38f}, seed + 31U, 0.18f, 3.0f);
		append_uv_sphere_grid(mesh, rings, sectors, {-0.32f, -0.38f, -0.10f}, {0.40f, 0.38f, 0.35f}, seed + 73U, 0.16f, 2.8f);
		return mesh;
	}

	[[nodiscard]] static ComplexMeshData generate_stepped_monolith(uint32_t tiers, float twist_rad) {
		ComplexMeshData mesh;
		const uint32_t t_count = std::clamp(tiers, 2U, 12U);
		for (uint32_t t = 0; t < t_count; ++t) {
			const float f0 = static_cast<float>(t) / static_cast<float>(t_count);
			const float f1 = static_cast<float>(t + 1U) / static_cast<float>(t_count);
			const float z0 = -0.85f + 1.7f * f0;
			const float z1 = -0.85f + 1.7f * f1;
			const float s = 0.72f * (1.0f - 0.55f * f0);
			const float ang = twist_rad * f0;
			const float ca = std::cos(ang);
			const float sa = std::sin(ang);
			const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
			const std::array<std::array<float, 2>, 4> corners{{{s, s}, {-s, s}, {-s, -s}, {s, -s}}};
			for (int k = 0; k < 2; ++k) {
				const float z = (k == 0) ? z0 : z1;
				for (const auto& c : corners) {
					mesh.vertices.push_back({c[0] * ca - c[1] * sa, c[0] * sa + c[1] * ca, z});
				}
			}
			for (uint32_t q = 0; q < 4U; ++q) {
				const uint32_t nq = (q + 1U) % 4U;
				mesh.indices.push_back({base + q, base + nq, base + 4U + q});
				mesh.indices.push_back({base + nq, base + 4U + nq, base + 4U + q});
			}
			mesh.indices.push_back({base + 0U, base + 2U, base + 1U});
			mesh.indices.push_back({base + 0U, base + 3U, base + 2U});
			mesh.indices.push_back({base + 4U, base + 5U, base + 6U});
			mesh.indices.push_back({base + 4U, base + 6U, base + 7U});
		}
		return mesh;
	}

	static void apply_mesh_deformations(ComplexMeshData& mesh, const ComplexShapeModifiers& mods) noexcept {
		if (mesh.vertices.empty()) return;
		for (auto& v : mesh.vertices) {
			float x = v[0];
			float y = v[1];
			float z = v[2];
			if ((mods.deform_flags & ComplexDeformFlags::ASYMMETRY) != 0U) {
				x *= (1.0f + mods.asym_x * (x >= 0.0f ? 1.0f : -0.5f));
				y *= (1.0f + mods.asym_y * (y >= 0.0f ? 1.0f : -0.5f));
				z *= (1.0f + mods.asym_z * (z >= 0.0f ? 1.0f : -0.5f));
			}
			if ((mods.deform_flags & ComplexDeformFlags::TAPER) != 0U) {
				const float k = std::max(0.15f, 1.0f + mods.taper * z);
				x *= k;
				y *= k;
			}
			if ((mods.deform_flags & ComplexDeformFlags::SHEAR) != 0U) {
				x += mods.shear_xy * y + mods.shear_xz * z;
			}
			if ((mods.deform_flags & ComplexDeformFlags::TWIST) != 0U) {
				const float ang = mods.twist * z;
				const float c = std::cos(ang);
				const float s = std::sin(ang);
				const float nx = c * x - s * y;
				const float ny = s * x + c * y;
				x = nx;
				y = ny;
			}
			if ((mods.deform_flags & ComplexDeformFlags::BEND) != 0U && std::abs(mods.bend) > 1e-4f) {
				const float ang = mods.bend * z;
				const float c = std::cos(ang);
				const float s = std::sin(ang);
				const float nx = c * x - s * z;
				const float nz = s * x + c * z;
				x = nx;
				z = nz;
			}
			if ((mods.deform_flags & ComplexDeformFlags::RIPPLE) != 0U) {
				const float r = std::max(std::sqrt(x * x + y * y + z * z), 1e-5f);
				const float wave = 1.0f + mods.ripple_amp * std::sin(z * mods.ripple_freq);
				x *= wave;
				y *= wave;
				z += mods.ripple_amp * 0.25f * std::cos(r * mods.ripple_freq);
			}
			v = {x, y, z};
		}
	}
};

}
