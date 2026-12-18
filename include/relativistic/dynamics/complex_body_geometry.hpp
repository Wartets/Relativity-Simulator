#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <numbers>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Relativistic::Dynamics {

enum class ComplexShapeSourceType : uint32_t {
	ProceduralFormula = 0,
	TriangleMesh = 1
};

enum class ProceduralShapeFormula : uint32_t {
	AsteroidIrregular = 0,
	CrateredPlanetesimal = 1,
	ContactBinary = 2,
	ToroidalRing = 3,
	Supershape3D = 4,
	HarmonicPolyhedron = 5,
	CrystallineFacet = 6,
	TwistedMonolith = 7
};

enum class ComplexRenderMode : uint32_t {
	AutoLod = 0,
	ExactRayMarch = 1,
	FastProxy = 2,
	BoundingEllipsoid = 3
};

enum class ComplexNormalQuality : uint32_t {
	CentralDifferences6 = 0,
	Tetrahedral4 = 1,
	AnalyticEllipsoid = 2
};

inline constexpr std::array<const char*, 2> kComplexShapeSourceNames{
	"Procedural Formula (SDF)",
	"Triangle / Point Mesh"
};

inline constexpr std::array<const char*, 8> kProceduralShapeFormulaNames{
	"Irregular Asteroid (FBM + Craters)",
	"Cratered Planetesimal (Voronoi Basins)",
	"Contact Binary (Bilobate)",
	"Toroidal Ring",
	"Gielis 3D Supershape",
	"Spherical Harmonic Polyhedron",
	"Crystalline Faceted Shard",
	"Twisted Monolith"
};

inline constexpr std::array<const char*, 4> kComplexRenderModeNames{
	"Auto LOD (Adaptive Quality)",
	"Exact Ray-March / Full BVH",
	"Fast Proxy (Reduced Steps)",
	"Bounding Ellipsoid (Fastest)"
};

inline constexpr std::array<const char*, 3> kComplexNormalQualityNames{
	"6-Tap Central Differences / Exact Mesh",
	"4-Tap Tetrahedral Gradient",
	"Analytic Ellipsoid Normal"
};

struct ComplexMeshData {
	std::vector<std::array<float, 3>> vertices{};
	std::vector<std::array<uint32_t, 3>> indices{};

	[[nodiscard]] bool empty() const noexcept {
		return vertices.empty() || indices.empty();
	}

	[[nodiscard]] float compute_bounding_radius() const noexcept {
		float max_r2 = 0.0f;
		for (const auto& v : vertices) {
			const float r2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
			if (r2 > max_r2) max_r2 = r2;
		}
		return std::max(std::sqrt(max_r2), 0.1f);
	}

	void normalize_to_unit_sphere() noexcept {
		if (vertices.empty()) return;
		std::array<double, 3> center{0.0, 0.0, 0.0};
		for (const auto& v : vertices) {
			center[0] += static_cast<double>(v[0]);
			center[1] += static_cast<double>(v[1]);
			center[2] += static_cast<double>(v[2]);
		}
		const double inv_n = 1.0 / static_cast<double>(vertices.size());
		center[0] *= inv_n;
		center[1] *= inv_n;
		center[2] *= inv_n;

		double max_r2 = 0.0;
		for (auto& v : vertices) {
			v[0] -= static_cast<float>(center[0]);
			v[1] -= static_cast<float>(center[1]);
			v[2] -= static_cast<float>(center[2]);
			const double vx = static_cast<double>(v[0]);
			const double vy = static_cast<double>(v[1]);
			const double vz = static_cast<double>(v[2]);
			const double r2 = vx * vx + vy * vy + vz * vz;
			if (r2 > max_r2) max_r2 = r2;
		}
		const float inv_r = (max_r2 > 1e-12) ? static_cast<float>(1.0 / std::sqrt(max_r2)) : 1.0f;
		for (auto& v : vertices) {
			v[0] *= inv_r;
			v[1] *= inv_r;
			v[2] *= inv_r;
		}
	}

	[[nodiscard]] static float hash3(int32_t x, int32_t y, int32_t z, uint32_t seed) noexcept {
		uint32_t h = static_cast<uint32_t>(x) * 374761393U + static_cast<uint32_t>(y) * 668265263U + static_cast<uint32_t>(z) * 2147483647U + seed * 1274126177U;
		h ^= h >> 16;
		h *= 0x7feb352dU;
		h ^= h >> 15;
		h *= 0x846ca68bU;
		h ^= h >> 16;
		return static_cast<float>(h & 0x00FFFFFFU) * (1.0f / 16777216.0f) * 2.0f - 1.0f;
	}

	[[nodiscard]] static float value_noise(float x, float y, float z, uint32_t seed) noexcept {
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

	[[nodiscard]] static float fbm(float x, float y, float z, uint32_t octaves, uint32_t seed) noexcept {
		float sum = 0.0f;
		float amp = 1.0f;
		float freq = 1.0f;
		float norm = 0.0f;
		for (uint32_t i = 0; i < octaves; ++i) {
			sum += value_noise(x * freq, y * freq, z * freq, seed + i * 7919U) * amp;
			norm += amp;
			amp *= 0.5f;
			freq *= 2.0f;
		}
		return sum / std::max(norm, 1e-5f);
	}

	[[nodiscard]] static ComplexMeshData generate_uv_sphere(uint32_t lat_seg, uint32_t lon_seg) {
		ComplexMeshData mesh;
		const uint32_t n_lat = std::clamp(lat_seg, 6U, 128U);
		const uint32_t n_lon = std::clamp(lon_seg, 8U, 256U);
		mesh.vertices.reserve(static_cast<size_t>(n_lat + 1U) * (n_lon + 1U));
		for (uint32_t i = 0; i <= n_lat; ++i) {
			const float v = static_cast<float>(i) / static_cast<float>(n_lat);
			const float theta = v * std::numbers::pi_v<float>;
			const float sin_t = std::sin(theta);
			const float cos_t = std::cos(theta);
			for (uint32_t j = 0; j <= n_lon; ++j) {
				const float u = static_cast<float>(j) / static_cast<float>(n_lon);
				const float phi = u * 2.0f * std::numbers::pi_v<float>;
				mesh.vertices.push_back({sin_t * std::cos(phi), sin_t * std::sin(phi), cos_t});
			}
		}
		const uint32_t stride = n_lon + 1U;
		mesh.indices.reserve(static_cast<size_t>(n_lat) * n_lon * 2U);
		for (uint32_t i = 0; i < n_lat; ++i) {
			for (uint32_t j = 0; j < n_lon; ++j) {
				const uint32_t a = i * stride + j;
				const uint32_t b = a + stride;
				if (i > 0) {
					mesh.indices.push_back({a, b, a + 1U});
				}
				if (i + 1U < n_lat) {
					mesh.indices.push_back({a + 1U, b, b + 1U});
				}
			}
		}
		return mesh;
	}

	[[nodiscard]] static ComplexMeshData generate_irregular_asteroid(uint32_t resolution, uint32_t seed, float irregularity, float crater_depth) {
		ComplexMeshData mesh = generate_uv_sphere(resolution, resolution * 2U);
		for (auto& v : mesh.vertices) {
			const float n1 = fbm(v[0] * 2.2f, v[1] * 2.2f, v[2] * 2.2f, 4U, seed);
			const float n2 = std::abs(fbm(v[0] * 4.5f + 7.1f, v[1] * 4.5f - 3.3f, v[2] * 4.5f + 1.9f, 3U, seed + 131U));
			const float crater = std::pow(std::clamp(1.0f - n2 * 2.2f, 0.0f, 1.0f), 3.0f);
			const float r = std::max(0.25f, 1.0f + irregularity * n1 - crater_depth * crater);
			v[0] *= r;
			v[1] *= r * 0.85f;
			v[2] *= r * 0.72f;
		}
		return mesh;
	}

	[[nodiscard]] static ComplexMeshData generate_contact_binary(uint32_t resolution, float lobe_separation, float lobe_ratio) {
		ComplexMeshData mesh = generate_uv_sphere(resolution, resolution * 2U);
		const float sep = std::clamp(lobe_separation, 0.25f, 0.95f);
		const float r2 = std::clamp(lobe_ratio, 0.35f, 1.0f);
		for (auto& v : mesh.vertices) {
			const float d_len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
			const float ux = v[0] / std::max(d_len, 1e-6f);
			const float neck = 1.0f - 0.55f * std::exp(-ux * ux / std::max(0.08f, 0.2f * sep));
			const float asym = (ux < 0.0f) ? (1.0f - (1.0f - r2) * std::abs(ux)) : 1.0f;
			const float stretch = 1.0f + sep * 0.6f * (ux * ux);
			const float scale = neck * asym * stretch;
			v[0] *= scale;
			v[1] *= scale * 0.65f;
			v[2] *= scale * 0.62f;
		}
		mesh.normalize_to_unit_sphere();
		return mesh;
	}

	[[nodiscard]] static ComplexMeshData generate_superformula(uint32_t resolution, float m_fold, float n1, float n2, float n3) {
		ComplexMeshData mesh = generate_uv_sphere(resolution, resolution * 2U);
		const float safe_m = std::max(m_fold, 0.0f);
		const float safe_n1 = std::max(std::abs(n1), 0.1f);
		auto eval_r = [&](float angle) noexcept -> float {
			const float t = safe_m * angle * 0.25f;
			const float a = std::pow(std::abs(std::cos(t)), n2);
			const float b = std::pow(std::abs(std::sin(t)), n3);
			const float s = a + b;
			return (s > 1e-6f) ? std::pow(s, -1.0f / safe_n1) : 1.0f;
		};
		for (auto& v : mesh.vertices) {
			const float phi = std::atan2(v[1], v[0]);
			const float theta = std::asin(std::clamp(v[2], -1.0f, 1.0f));
			const float r1 = eval_r(phi);
			const float r2 = eval_r(theta);
			const float cos_t = std::cos(theta);
			const float sin_t = std::sin(theta);
			v[0] = r1 * std::cos(phi) * r2 * cos_t;
			v[1] = r1 * std::sin(phi) * r2 * cos_t;
			v[2] = r2 * sin_t;
		}
		mesh.normalize_to_unit_sphere();
		return mesh;
	}

	[[nodiscard]] static ComplexMeshData parse_obj(std::string_view text) {
		ComplexMeshData mesh;
		std::istringstream stream{std::string(text)};
		std::string line;
		while (std::getline(stream, line)) {
			if (line.size() < 3) continue;
			if (line[0] == 'v' && (line[1] == ' ' || line[1] == '\t')) {
				std::istringstream ls(line.substr(2));
				float x = 0.0f, y = 0.0f, z = 0.0f;
				if (ls >> x >> y >> z) {
					mesh.vertices.push_back({x, y, z});
				}
			} else if (line[0] == 'f' && (line[1] == ' ' || line[1] == '\t')) {
				std::istringstream ls(line.substr(2));
				std::vector<uint32_t> face_idx;
				std::string tok;
				while (ls >> tok) {
					const size_t slash = tok.find('/');
					const std::string idx_str = (slash == std::string::npos) ? tok : tok.substr(0, slash);
					if (!idx_str.empty()) {
						const long parsed = std::strtol(idx_str.c_str(), nullptr, 10);
						if (parsed > 0 && static_cast<size_t>(parsed - 1) < mesh.vertices.size()) {
							face_idx.push_back(static_cast<uint32_t>(parsed - 1));
						} else if (parsed < 0) {
							const long resolved = static_cast<long>(mesh.vertices.size()) + parsed;
							if (resolved >= 0 && static_cast<size_t>(resolved) < mesh.vertices.size()) {
								face_idx.push_back(static_cast<uint32_t>(resolved));
							}
						}
					}
				}
				for (size_t k = 1; k + 1 < face_idx.size(); ++k) {
					mesh.indices.push_back({face_idx[0], face_idx[k], face_idx[k + 1]});
				}
			}
		}
		if (!mesh.empty()) {
			mesh.normalize_to_unit_sphere();
		}
		return mesh;
	}

	[[nodiscard]] static ComplexMeshData parse_point_cloud_xyz(std::string_view text, uint32_t grid_resolution = 24U) {
		std::vector<std::array<float, 3>> points;
		std::istringstream stream{std::string(text)};
		std::string line;
		while (std::getline(stream, line)) {
			if (line.empty() || line[0] == '#') continue;
			std::istringstream ls(line);
			float x = 0.0f, y = 0.0f, z = 0.0f;
			if (ls >> x >> y >> z) {
				points.push_back({x, y, z});
			}
		}
		if (points.size() < 4) {
			return ComplexMeshData{};
		}
		std::array<double, 3> center{0.0, 0.0, 0.0};
		for (const auto& p : points) {
			center[0] += static_cast<double>(p[0]);
			center[1] += static_cast<double>(p[1]);
			center[2] += static_cast<double>(p[2]);
		}
		const double inv_n = 1.0 / static_cast<double>(points.size());
		center[0] *= inv_n;
		center[1] *= inv_n;
		center[2] *= inv_n;

		std::vector<std::array<float, 4>> dir_rad;
		dir_rad.reserve(points.size());
		float max_r = 1e-6f;
		for (const auto& p : points) {
			const float dx = p[0] - static_cast<float>(center[0]);
			const float dy = p[1] - static_cast<float>(center[1]);
			const float dz = p[2] - static_cast<float>(center[2]);
			const float r = std::sqrt(dx * dx + dy * dy + dz * dz);
			if (r > 1e-6f) {
				max_r = std::max(max_r, r);
				dir_rad.push_back({dx / r, dy / r, dz / r, r});
			}
		}
		if (dir_rad.empty()) {
			return ComplexMeshData{};
		}
		ComplexMeshData mesh = generate_uv_sphere(grid_resolution, grid_resolution * 2U);
		for (auto& v : mesh.vertices) {
			float weight_sum = 0.0f;
			float rad_sum = 0.0f;
			for (const auto& pr : dir_rad) {
				const float d = std::max(v[0] * pr[0] + v[1] * pr[1] + v[2] * pr[2], 0.0f);
				const float w = d * d * d * d * d * d * d * d;
				if (w > 1e-7f) {
					weight_sum += w;
					rad_sum += w * pr[3];
				}
			}
			const float r = (weight_sum > 1e-9f) ? (rad_sum / weight_sum) / max_r : 1.0f;
			v[0] *= r;
			v[1] *= r;
			v[2] *= r;
		}
		return mesh;
	}
};

struct ComplexBodyDefinition {
	bool enabled{false};
	ComplexShapeSourceType source_type{ComplexShapeSourceType::ProceduralFormula};
	ProceduralShapeFormula formula{ProceduralShapeFormula::AsteroidIrregular};
	ComplexRenderMode render_mode{ComplexRenderMode::AutoLod};
	ComplexNormalQuality normal_quality{ComplexNormalQuality::CentralDifferences6};
	std::array<float, 3> axis_scales{1.0f, 0.82f, 0.68f};
	float displacement_amplitude{0.28f};
	float noise_frequency{2.6f};
	uint32_t noise_octaves{4};
	float roughness{0.55f};
	float crater_density{0.45f};
	float crater_depth{0.18f};
	float sharpness{1.5f};
	float secondary_param{0.35f};
	float tertiary_param{0.50f};
	uint32_t seed{42};
	uint32_t max_raymarch_steps{48};
	float step_relaxation{0.75f};
	float hit_epsilon{0.002f};
	uint32_t lod_full_pixel_threshold{24};
	uint32_t lod_proxy_pixel_threshold{6};
	bool cast_complex_shadows{true};
	ComplexMeshData mesh{};

	void sanitize() noexcept {
		for (float& s : axis_scales) {
			s = std::clamp(s, 0.1f, 5.0f);
		}
		displacement_amplitude = std::clamp(displacement_amplitude, 0.0f, 0.85f);
		noise_frequency = std::clamp(noise_frequency, 0.25f, 32.0f);
		noise_octaves = std::clamp<uint32_t>(noise_octaves, 1U, 6U);
		roughness = std::clamp(roughness, 0.1f, 0.95f);
		crater_density = std::clamp(crater_density, 0.0f, 2.0f);
		crater_depth = std::clamp(crater_depth, 0.0f, 0.65f);
		sharpness = std::clamp(sharpness, 0.1f, 8.0f);
		secondary_param = std::clamp(secondary_param, 0.05f, 12.0f);
		tertiary_param = std::clamp(tertiary_param, 0.05f, 12.0f);
		max_raymarch_steps = std::clamp<uint32_t>(max_raymarch_steps, 8U, 128U);
		step_relaxation = std::clamp(step_relaxation, 0.2f, 1.0f);
		hit_epsilon = std::clamp(hit_epsilon, 0.0001f, 0.05f);
		lod_proxy_pixel_threshold = std::clamp<uint32_t>(lod_proxy_pixel_threshold, 1U, 64U);
		lod_full_pixel_threshold = std::clamp<uint32_t>(lod_full_pixel_threshold, lod_proxy_pixel_threshold, 256U);
	}

	[[nodiscard]] float bounding_radius() const noexcept {
		if (source_type == ComplexShapeSourceType::TriangleMesh && !mesh.empty()) {
			return std::max(mesh.compute_bounding_radius(), 0.2f) * 1.02f;
		}
		if (formula == ProceduralShapeFormula::ContactBinary) {
			return 1.0f + std::clamp(secondary_param, 0.1f, 1.0f) * 0.5f + displacement_amplitude;
		}
		if (formula == ProceduralShapeFormula::ToroidalRing) {
			return 1.0f + std::clamp(secondary_param, 0.05f, 0.6f) + displacement_amplitude;
		}
		return 1.0f + displacement_amplitude + 0.05f;
	}
};

class ComplexBodyRegistry {
private:
	mutable std::mutex mutex_{};
	std::unordered_map<uint32_t, ComplexBodyDefinition> entries_{};
	std::atomic<uint64_t> version_{1};

public:
	[[nodiscard]] ComplexBodyDefinition get(uint32_t body_id) const {
		std::lock_guard<std::mutex> lock(mutex_);
		const auto it = entries_.find(body_id);
		return (it != entries_.end()) ? it->second : ComplexBodyDefinition{};
	}

	[[nodiscard]] bool has(uint32_t body_id) const {
		std::lock_guard<std::mutex> lock(mutex_);
		const auto it = entries_.find(body_id);
		return (it != entries_.end()) && it->second.enabled;
	}

	void set(uint32_t body_id, ComplexBodyDefinition def) {
		def.sanitize();
		std::lock_guard<std::mutex> lock(mutex_);
		if (!def.enabled) {
			entries_.erase(body_id);
		} else {
			entries_[body_id] = std::move(def);
		}
		version_.fetch_add(1, std::memory_order_release);
	}

	void erase(uint32_t body_id) {
		std::lock_guard<std::mutex> lock(mutex_);
		if (entries_.erase(body_id) > 0) {
			version_.fetch_add(1, std::memory_order_release);
		}
	}

	void clear() {
		std::lock_guard<std::mutex> lock(mutex_);
		if (!entries_.empty()) {
			entries_.clear();
			version_.fetch_add(1, std::memory_order_release);
		}
	}

	[[nodiscard]] uint64_t version() const noexcept {
		return version_.load(std::memory_order_acquire);
	}

	[[nodiscard]] bool empty() const noexcept {
		std::lock_guard<std::mutex> lock(mutex_);
		return entries_.empty();
	}
};

}
