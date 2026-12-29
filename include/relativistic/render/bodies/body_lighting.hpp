#pragma once

#include "relativistic/render/gpu_types.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <unordered_map>

namespace Relativistic::Render {

enum class LightSourceMode : uint32_t {
	CentralSource = 0,
	CameraHeadlight = 1,
	FixedDirection = 2,
	FixedPoint = 3,
	NearestEmissiveBody = 4,
	SpecificBody = 5,
	Unlit = 6
};

enum class LightAttenuationMode : uint32_t {
	None = 0,
	InverseSquare = 1
};

enum class BodyLightingDetail : uint32_t {
	Minimal = 0,
	Reduced = 1,
	Full = 2
};

inline constexpr uint32_t kLightSourceModeCount = 7;
inline constexpr uint32_t kLightAttenuationModeCount = 2;
inline constexpr uint32_t kBodyLightingDetailCount = 3;

inline constexpr std::array<const char*, kBodyLightingDetailCount> kBodyLightingDetailNames{
	"Minimal (Diffuse And Ambient Only)",
	"Reduced (Capped Shadow Casters And Emission Sources)",
	"Full (Unrestricted Shadows, Specular And Emission)"
};

inline constexpr std::array<const char*, kLightSourceModeCount> kLightSourceModeNames{
	"Central Spacetime Source (Origin)",
	"Camera Headlight",
	"Fixed Direction (Distant Sun)",
	"Fixed Point In Space",
	"Nearest Emissive Body",
	"Specific Body",
	"Unlit (Uniform Full Brightness)"
};

inline constexpr std::array<const char*, kLightAttenuationModeCount> kLightAttenuationModeNames{
	"None (Constant Irradiance)",
	"Inverse Square Law"
};

struct LightSample {
	std::array<double, 3> direction{0.0, 0.0, 1.0};
	double distance{1.0e30};
	float intensity{1.0f};
	std::array<float, 3> color{1.0f, 1.0f, 1.0f};
	bool lit{true};
	bool at_origin{false};
	int source_body_index{-1};
};

class BodyLighting {
public:
	static constexpr double kEmitterThreshold = 1.0e-3;
	static constexpr double kMaxAttenuationGain = 64.0;
	static constexpr double kMaxEmitterGain = 16.0;
	static constexpr double kInfiniteDistance = 1.0e30;

	[[nodiscard]] static bool is_emitter(const GpuBodyData& body) noexcept {
		return body.preset_3d != 8U && body.emission_intensity > kEmitterThreshold && body.emission_illuminates_others != 0U;
	}

	[[nodiscard]] static std::array<float, 3> blackbody_rgb(double temperature_k) noexcept {
		const double t = std::clamp(temperature_k, 800.0, 40000.0) * 0.01;
		double r = 255.0;
		double g = 0.0;
		double b = 0.0;
		if (t <= 66.0) {
			r = 255.0;
			g = 99.4708025861 * std::log(std::max(t, 1.0)) - 161.1195681661;
			b = (t <= 19.0) ? 0.0 : (138.5177312231 * std::log(std::max(t - 10.0, 1.0)) - 305.0447927307);
		} else {
			r = 329.698727446 * std::pow(t - 60.0, -0.1332047592);
			g = 288.1221695283 * std::pow(t - 60.0, -0.0755148492);
			b = 255.0;
		}
		return {
			static_cast<float>(std::clamp(r / 255.0, 0.0, 1.0)),
			static_cast<float>(std::clamp(g / 255.0, 0.0, 1.0)),
			static_cast<float>(std::clamp(b / 255.0, 0.0, 1.0))
		};
	}

	[[nodiscard]] static std::array<float, 3> resolved_emission_color(const GpuBodyData& body) noexcept {
		if (body.emission_color_mode == 1U) {
			return {body.emission_color[0], body.emission_color[1], body.emission_color[2]};
		}
		if (body.emission_color_mode == 2U) {
			return blackbody_rgb(body.temperature);
		}
		return {
			static_cast<float>(body.color_primary[0]),
			static_cast<float>(body.color_primary[1]),
			static_cast<float>(body.color_primary[2])
		};
	}

	[[nodiscard]] static std::array<double, 3> observer_position(const GpuCameraPushConstants& params) noexcept {
		const double r = params.observer_position[1];
		const double sin_theta = std::sin(params.observer_position[2]);
		return {
			r * sin_theta * std::cos(params.observer_position[3]),
			r * sin_theta * std::sin(params.observer_position[3]),
			r * std::cos(params.observer_position[2])
		};
	}

	[[nodiscard]] static double wrapped_diffuse(double n_dot_l, float softness) noexcept {
		const double wrap = std::clamp(static_cast<double>(softness), 0.0, 1.0);
		return std::clamp((n_dot_l + wrap) / (1.0 + wrap), 0.0, 1.0);
	}

	[[nodiscard]] static LightSample resolve(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& hit,
		std::span<const GpuBodyData> bodies,
		size_t self_index
	) noexcept {
		LightSample sample;
		sample.intensity = params.light_intensity;
		sample.color = {params.light_color_r, params.light_color_g, params.light_color_b};

		if (self_index < bodies.size() && bodies[self_index].body_id >= kBeaconBodyIdBase) {
			sample.lit = false;
			sample.intensity = 1.0f;
			sample.color = {1.0f, 1.0f, 1.0f};
			return sample;
		}

		const auto mode = static_cast<LightSourceMode>(std::min(params.light_source_mode, kLightSourceModeCount - 1U));
		if (mode == LightSourceMode::Unlit) {
			sample.lit = false;
			return sample;
		}

		const auto place = [&](const std::array<double, 3>& position, bool at_origin) noexcept {
			const double dx = position[0] - hit[0];
			const double dy = position[1] - hit[1];
			const double dz = position[2] - hit[2];
			const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
			sample.distance = d;
			sample.direction = (d > 1e-9) ? std::array<double, 3>{dx / d, dy / d, dz / d} : std::array<double, 3>{0.0, 0.0, 1.0};
			sample.at_origin = at_origin;
		};

		switch (mode) {
			case LightSourceMode::CameraHeadlight:
				place(observer_position(params), false);
				break;
			case LightSourceMode::FixedDirection: {
				const double dx = static_cast<double>(params.light_direction_x);
				const double dy = static_cast<double>(params.light_direction_y);
				const double dz = static_cast<double>(params.light_direction_z);
				const double length = std::sqrt(dx * dx + dy * dy + dz * dz);
				sample.direction = (length > 1e-9) ? std::array<double, 3>{dx / length, dy / length, dz / length} : std::array<double, 3>{0.0, 0.0, 1.0};
				sample.distance = kInfiniteDistance;
				break;
			}
			case LightSourceMode::FixedPoint:
				place({static_cast<double>(params.light_position_x), static_cast<double>(params.light_position_y), static_cast<double>(params.light_position_z)}, false);
				break;
			case LightSourceMode::NearestEmissiveBody:
			case LightSourceMode::SpecificBody: {
				int found = -1;
				double best = kInfiniteDistance;
				for (size_t i = 0; i < bodies.size(); ++i) {
					if (i == self_index) continue;
					if (mode == LightSourceMode::SpecificBody) {
						if (bodies[i].body_id == params.light_source_body_id) {
							found = static_cast<int>(i);
							break;
						}
					} else if (is_emitter(bodies[i])) {
						const double dx = bodies[i].position[0] - hit[0];
						const double dy = bodies[i].position[1] - hit[1];
						const double dz = bodies[i].position[2] - hit[2];
						const double d2 = dx * dx + dy * dy + dz * dz;
						if (d2 < best) {
							best = d2;
							found = static_cast<int>(i);
						}
					}
				}
				if (found >= 0) {
					const auto& source = bodies[static_cast<size_t>(found)];
					place({source.position[0], source.position[1], source.position[2]}, false);
					sample.source_body_index = found;
					const auto source_color = resolved_emission_color(source);
					for (size_t c = 0; c < 3; ++c) {
						sample.color[c] *= source_color[c];
					}
				} else {
					place({0.0, 0.0, 0.0}, true);
				}
				break;
			}
			case LightSourceMode::CentralSource:
			default:
				place({0.0, 0.0, 0.0}, true);
				break;
		}

		if (params.light_attenuation_mode == static_cast<uint32_t>(LightAttenuationMode::InverseSquare) && sample.distance < 0.5 * kInfiniteDistance) {
			const double ratio = static_cast<double>(params.light_reference_distance) / std::max(sample.distance, 1e-6);
			sample.intensity = static_cast<float>(static_cast<double>(params.light_intensity) * std::min(ratio * ratio, kMaxAttenuationGain));
		}
		return sample;
	}

	[[nodiscard]] static std::array<float, 3> emitted_irradiance(
		const GpuCameraPushConstants& params,
		const std::array<double, 3>& hit,
		const std::array<double, 3>& normal,
		std::span<const GpuBodyData> bodies,
		size_t self_index,
		int excluded_index
	) noexcept {
		std::array<float, 3> total{0.0f, 0.0f, 0.0f};
		const double reference = static_cast<double>(params.body_emission_lighting_reference_distance);
		const double gain = static_cast<double>(params.body_emission_lighting_gain);
		const uint32_t source_limit = std::max(params.body_emission_source_limit, 1U);
		uint32_t sources_used = 0;
		for (size_t i = 0; i < bodies.size(); ++i) {
			if (sources_used >= source_limit) break;
			if (i == self_index || static_cast<int>(i) == excluded_index) continue;
			const auto& emitter = bodies[i];
			if (!is_emitter(emitter)) continue;
			++sources_used;
			const double dx = emitter.position[0] - hit[0];
			const double dy = emitter.position[1] - hit[1];
			const double dz = emitter.position[2] - hit[2];
			const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
			if (d < 1e-9) continue;
			const double n_dot_l = (normal[0] * dx + normal[1] * dy + normal[2] * dz) / d;
			if (n_dot_l <= 0.0) continue;
			if (emitter.emission_range > 0.0f && d >= static_cast<double>(emitter.emission_range)) continue;
			const double effective_distance = std::max(d, std::max(emitter.radius, 1e-6));
			const double ratio = reference / effective_distance;
			const double falloff_exp = std::clamp(static_cast<double>(emitter.emission_falloff), 0.0, 6.0);
			const double attenuation = std::min(std::pow(ratio, falloff_exp), kMaxEmitterGain);
			double range_fade = 1.0;
			if (emitter.emission_range > 0.0f) {
				const double edge = static_cast<double>(emitter.emission_range);
				const double t = std::clamp((d - 0.75 * edge) / std::max(0.25 * edge, 1e-6), 0.0, 1.0);
				range_fade = 1.0 - t * t * (3.0 - 2.0 * t);
			}
			const double weight = gain * emitter.emission_intensity * attenuation * range_fade * n_dot_l;
			const auto emit_color = resolved_emission_color(emitter);
			for (size_t c = 0; c < 3; ++c) {
				total[c] += static_cast<float>(weight * static_cast<double>(emit_color[c]));
			}
		}
		return total;
	}
};

struct BodyEmissionConfig {
	uint32_t color_mode{0};
	std::array<float, 3> color{1.0f, 1.0f, 1.0f};
	float self_glow_multiplier{1.0f};
	float falloff_exponent{2.0f};
	float max_range{0.0f};
	bool illuminates_others{true};
};

class BodyEmissionRegistry {
private:
	mutable std::mutex mutex_{};
	std::unordered_map<uint32_t, BodyEmissionConfig> entries_{};

public:
	[[nodiscard]] BodyEmissionConfig get(uint32_t body_id) const {
		std::lock_guard<std::mutex> lock(mutex_);
		const auto it = entries_.find(body_id);
		return (it != entries_.end()) ? it->second : BodyEmissionConfig{};
	}

	void set(uint32_t body_id, const BodyEmissionConfig& config) {
		std::lock_guard<std::mutex> lock(mutex_);
		entries_[body_id] = config;
	}

	void erase(uint32_t body_id) {
		std::lock_guard<std::mutex> lock(mutex_);
		entries_.erase(body_id);
	}

	void clear() {
		std::lock_guard<std::mutex> lock(mutex_);
		entries_.clear();
	}

	void apply_to(uint32_t body_id, GpuBodyData& data) const {
		const BodyEmissionConfig cfg = get(body_id);
		data.emission_color = {cfg.color[0], cfg.color[1], cfg.color[2], cfg.self_glow_multiplier};
		data.emission_falloff = cfg.falloff_exponent;
		data.emission_range = cfg.max_range;
		data.emission_color_mode = cfg.color_mode;
		data.emission_illuminates_others = cfg.illuminates_others ? 1U : 0U;
	}
};

}
