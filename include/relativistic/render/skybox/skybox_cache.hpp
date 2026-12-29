#pragma once

#include "relativistic/core/thread_pool.hpp"
#include "relativistic/render/skybox/skybox_renderer.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <cstring>
#include <memory>
#include <mutex>
#include <numbers>
#include <thread>
#include <vector>

namespace Relativistic::Render {

struct SkyBakeImage {
	uint32_t width{0};
	uint32_t height{0};
	uint32_t resolution_tier{1};
	ProceduralSkySettings normalized_settings{};
	std::vector<uint16_t> texels{};

	[[nodiscard]] bool is_valid() const noexcept {
		return width > 0U && height > 0U && texels.size() == static_cast<size_t>(width) * static_cast<size_t>(height) * 4U;
	}

	[[nodiscard]] static uint16_t float_to_half(float value) noexcept {
		if (!std::isfinite(value)) {
			return (value > 0.0f) ? 0x7BFFU : 0x0000U;
		}
		const float clamped = std::clamp(value, 0.0f, 65504.0f);
		uint32_t bits = 0;
		std::memcpy(&bits, &clamped, sizeof(bits));
		const uint32_t sign = (bits >> 16U) & 0x8000U;
		const int32_t exp = static_cast<int32_t>((bits >> 23U) & 0xFFU) - 127 + 15;
		const uint32_t mant = bits & 0x7FFFFFU;
		if (exp <= 0) {
			if (exp < -10) return static_cast<uint16_t>(sign);
			const uint32_t m = (mant | 0x800000U) >> static_cast<uint32_t>(1 - exp);
			return static_cast<uint16_t>(sign | ((m + 0x1000U) >> 13U));
		}
		if (exp >= 31) {
			return static_cast<uint16_t>(sign | 0x7BFFU);
		}
		return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exp) << 10U) | ((mant + 0x1000U) >> 13U));
	}

	[[nodiscard]] static float half_to_float(uint16_t h) noexcept {
		const uint32_t sign = (static_cast<uint32_t>(h) & 0x8000U) << 16U;
		const uint32_t exp = (static_cast<uint32_t>(h) >> 10U) & 0x1FU;
		const uint32_t mant = static_cast<uint32_t>(h) & 0x03FFU;
		uint32_t out = 0;
		if (exp == 0U) {
			if (mant == 0U) {
				out = sign;
			} else {
				uint32_t m = mant;
				uint32_t e = 127U - 14U;
				while ((m & 0x0400U) == 0U) {
					m <<= 1U;
					--e;
				}
				m &= 0x03FFU;
				out = sign | (e << 23U) | (m << 13U);
			}
		} else if (exp == 31U) {
			out = sign | 0x7F800000U | (mant << 13U);
		} else {
			out = sign | ((exp + (127U - 15U)) << 23U) | (mant << 13U);
		}
		float f = 0.0f;
		std::memcpy(&f, &out, sizeof(f));
		return f;
	}

	[[nodiscard]] std::array<float, 3> sample_direction(double dir_x, double dir_y, double dir_z) const noexcept {
		if (!is_valid()) {
			return {0.0f, 0.0f, 0.0f};
		}
		const double len_sq = dir_x * dir_x + dir_y * dir_y + dir_z * dir_z;
		if (len_sq < 1.0e-18) {
			return {0.0f, 0.0f, 0.0f};
		}
		const double inv_len = 1.0 / std::sqrt(len_sq);
		const double nz = std::clamp(dir_z * inv_len, -1.0, 1.0);
		const double theta = std::acos(nz);
		const double phi = std::atan2(dir_y * inv_len, dir_x * inv_len);
		const double u = (phi + std::numbers::pi_v<double>) * (1.0 / (2.0 * std::numbers::pi_v<double>));
		const double v = std::clamp(theta * (1.0 / std::numbers::pi_v<double>), 0.0, 1.0);

		const int32_t w = static_cast<int32_t>(width);
		const int32_t h = static_cast<int32_t>(height);
		const double fx = u * static_cast<double>(w) - 0.5;
		const double fy = std::clamp(v * static_cast<double>(h) - 0.5, 0.0, static_cast<double>(h - 1));
		const int32_t x0_raw = static_cast<int32_t>(std::floor(fx));
		const int32_t y0 = std::clamp(static_cast<int32_t>(std::floor(fy)), 0, h - 1);
		const int32_t y1 = std::min(y0 + 1, h - 1);
		const float tx = static_cast<float>(fx - std::floor(fx));
		const float ty = static_cast<float>(fy - static_cast<double>(y0));
		const int32_t x0 = ((x0_raw % w) + w) % w;
		const int32_t x1 = (x0 + 1) % w;

		const auto fetch = [&](int32_t px, int32_t py) noexcept -> std::array<float, 3> {
			const size_t base = (static_cast<size_t>(py) * static_cast<size_t>(w) + static_cast<size_t>(px)) * 4U;
			return {
				half_to_float(texels[base]),
				half_to_float(texels[base + 1U]),
				half_to_float(texels[base + 2U])
			};
		};

		const auto c00 = fetch(x0, y0);
		const auto c10 = fetch(x1, y0);
		const auto c01 = fetch(x0, y1);
		const auto c11 = fetch(x1, y1);

		const float wx0 = 1.0f - tx;
		const float wy0 = 1.0f - ty;
		return {
			(c00[0] * wx0 + c10[0] * tx) * wy0 + (c01[0] * wx0 + c11[0] * tx) * ty,
			(c00[1] * wx0 + c10[1] * tx) * wy0 + (c01[1] * wx0 + c11[1] * tx) * ty,
			(c00[2] * wx0 + c10[2] * tx) * wy0 + (c01[2] * wx0 + c11[2] * tx) * ty
		};
	}
};

class ProceduralSkyCache {
public:
	using ImageHandle = std::shared_ptr<const SkyBakeImage>;

	[[nodiscard]] static ProceduralSkyCache& instance() noexcept {
		static ProceduralSkyCache cache;
		return cache;
	}

	[[nodiscard]] static std::pair<uint32_t, uint32_t> dimensions_for_tier(uint32_t tier) noexcept {
		switch (tier) {
			case 0U: return {1024U, 512U};
			case 2U: return {4096U, 2048U};
			case 3U: return {8192U, 4096U};
			case 1U:
			default: return {2048U, 1024U};
		}
	}

	[[nodiscard]] static ProceduralSkySettings normalize_for_bake(ProceduralSkySettings s) noexcept {
		s.enabled = true;
		s.seed_locked = false;
		s.master_intensity = 1.0;
		s.hue_shift_deg = 0.0;
		s.saturation = 1.0;
		s.orientation_yaw_deg = 0.0;
		s.orientation_pitch_deg = 0.0;
		s.orientation_roll_deg = 0.0;
		s.dynamic_rotation = false;
		s.time_seconds = 0.0;
		s.grid_enabled = false;
		s.grid_cell_fill_mode = 0;
		s.grid_cell_color_count = 0;
		s.grid_opacity = 0.0;
		s.grid_line_width = 0.0;
		s.grid_spacing_deg = 30.0;
		s.grid_subdivisions = 0;
		s.grid_glow = 0.0;
		s.grid_tick_interval_deg = 5.0;
		s.grid_tick_length = 0.0;
		s.grid_tick_width = 0.0;
		s.grid_cell_opacity = 0.0;
		s.grid_equator_width = 0.0;
		s.grid_equator_opacity = 0.0;
		s.grid_polar_width = 0.0;
		s.grid_polar_opacity = 0.0;
		s.grid_meridian_width = 0.0;
		s.grid_meridian_opacity = 0.0;
		s.grid_major_width = 0.0;
		s.grid_minor_width = 0.0;
		s.grid_major_color = {};
		s.grid_minor_color = {};
		s.grid_equator_color = {};
		s.grid_polar_color = {};
		s.grid_meridian_color = {};
		s.grid_tick_color = {};
		s.grid_cell_colors = {};
		s.grid_show_polar_caps = false;
		s.grid_show_equator = false;
		s.grid_show_meridians = false;
		s.grid_show_ticks = false;
		s.grid_orientation_yaw_deg = 0.0;
		s.grid_orientation_pitch_deg = 0.0;
		s.grid_orientation_roll_deg = 0.0;
		return s;
	}

	[[nodiscard]] ImageHandle try_acquire(const ProceduralSkySettings& sky, uint32_t resolution_tier) {
		const uint32_t clamped_tier = std::min(resolution_tier, 3U);
		const ProceduralSkySettings normalized = normalize_for_bake(sky);
		std::lock_guard<std::mutex> lock(mutex_);
		if (cached_image_ != nullptr && cached_image_->resolution_tier == clamped_tier && cached_image_->normalized_settings == normalized) {
			return cached_image_;
		}
		if (!baking_ || pending_tier_ != clamped_tier || !(pending_settings_ == normalized)) {
			pending_tier_ = clamped_tier;
			pending_settings_ = normalized;
			baking_ = true;
			request_generation_.fetch_add(1U, std::memory_order_release);
			cv_.notify_one();
		}
		return nullptr;
	}

	[[nodiscard]] ImageHandle current_if_matching(const ProceduralSkySettings& sky, uint32_t resolution_tier) noexcept {
		const uint32_t clamped_tier = std::min(resolution_tier, 3U);
		const uint64_t pub_gen = published_generation_.load(std::memory_order_acquire);
		struct LocalCache {
			uint64_t generation{0};
			uint32_t tier{0xFFFFFFFFU};
			ProceduralSkySettings normalized{};
			ImageHandle image{};
		};
		thread_local LocalCache local;
		const ProceduralSkySettings normalized = normalize_for_bake(sky);
		if (local.generation == pub_gen && pub_gen != 0ULL && local.image != nullptr && local.tier == clamped_tier && local.normalized == normalized) {
			return local.image;
		}
		std::lock_guard<std::mutex> lock(mutex_);
		if (cached_image_ != nullptr && cached_image_->resolution_tier == clamped_tier && cached_image_->normalized_settings == normalized) {
			local.generation = published_generation_.load(std::memory_order_acquire);
			local.tier = clamped_tier;
			local.normalized = normalized;
			local.image = cached_image_;
			return cached_image_;
		}
		return nullptr;
	}

	[[nodiscard]] ImageHandle await(const ProceduralSkySettings& sky, uint32_t resolution_tier, std::chrono::milliseconds timeout) {
		const auto deadline = std::chrono::steady_clock::now() + timeout;
		for (;;) {
			if (const auto img = try_acquire(sky, resolution_tier)) {
				return img;
			}
			std::unique_lock<std::mutex> lock(mutex_);
			if (std::chrono::steady_clock::now() >= deadline) {
				return nullptr;
			}
			done_cv_.wait_until(lock, deadline, [&]() {
				return !baking_ || (cached_image_ != nullptr && cached_image_->resolution_tier == std::min(resolution_tier, 3U) && cached_image_->normalized_settings == normalize_for_bake(sky));
			});
			if (cached_image_ != nullptr && cached_image_->resolution_tier == std::min(resolution_tier, 3U) && cached_image_->normalized_settings == normalize_for_bake(sky)) {
				return cached_image_;
			}
			if (std::chrono::steady_clock::now() >= deadline) {
				return nullptr;
			}
		}
	}

	[[nodiscard]] bool is_baking() const noexcept {
		std::lock_guard<std::mutex> lock(mutex_);
		return baking_;
	}

private:
	mutable std::mutex mutex_{};
	std::condition_variable cv_{};
	std::condition_variable done_cv_{};
	std::atomic<bool> running_{true};
	std::atomic<uint64_t> request_generation_{0};
	std::atomic<uint64_t> published_generation_{0};
	bool baking_{false};
	uint32_t pending_tier_{1};
	ProceduralSkySettings pending_settings_{};
	ImageHandle cached_image_{};
	std::jthread worker_thread_;

	ProceduralSkyCache() {
		worker_thread_ = std::jthread([this](std::stop_token st) {
			worker_loop(st);
		});
	}

	~ProceduralSkyCache() noexcept {
		{
			std::lock_guard<std::mutex> lock(mutex_);
			running_.store(false, std::memory_order_release);
			request_generation_.fetch_add(1U, std::memory_order_release);
		}
		worker_thread_.request_stop();
		cv_.notify_all();
		if (worker_thread_.joinable()) {
			worker_thread_.join();
		}
	}

	void worker_loop(std::stop_token st) noexcept {
		Core::Diagnostics::set_thread_name("sky-bake");
		for (;;) {
			uint32_t tier = 1U;
			ProceduralSkySettings settings{};
			uint64_t gen = 0ULL;
			{
				std::unique_lock<std::mutex> lock(mutex_);
				cv_.wait(lock, [&]() {
					return st.stop_requested() || !running_.load(std::memory_order_acquire) || baking_;
				});
				if (st.stop_requested() || !running_.load(std::memory_order_acquire)) {
					break;
				}
				tier = pending_tier_;
				settings = pending_settings_;
				gen = request_generation_.load(std::memory_order_acquire);
			}

			const auto [w, h] = dimensions_for_tier(tier);
			auto image = std::make_shared<SkyBakeImage>();
			image->width = w;
			image->height = h;
			image->resolution_tier = tier;
			image->normalized_settings = settings;
			image->texels.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4U);

			const double bake_fov_rad = (2.0 * std::numbers::pi_v<double> / static_cast<double>(w)) * 1080.0 * 0.75;
			std::atomic<bool> aborted{false};

			Core::global_render_thread_pool().parallel_for(static_cast<size_t>(h), [&](size_t y_start, size_t y_end) noexcept {
				for (size_t y = y_start; y < y_end; ++y) {
					if (aborted.load(std::memory_order_relaxed) || request_generation_.load(std::memory_order_relaxed) != gen || !running_.load(std::memory_order_relaxed)) {
						aborted.store(true, std::memory_order_relaxed);
						return;
					}
					const double v = (static_cast<double>(y) + 0.5) / static_cast<double>(h);
					const double theta = v * std::numbers::pi_v<double>;
					const double sin_t = std::sin(theta);
					const double cos_t = std::cos(theta);
					for (uint32_t x = 0; x < w; ++x) {
						const double u = (static_cast<double>(x) + 0.5) / static_cast<double>(w);
						const double phi = u * 2.0 * std::numbers::pi_v<double> - std::numbers::pi_v<double>;
						const double dx = sin_t * std::cos(phi);
						const double dy = sin_t * std::sin(phi);
						const double dz = cos_t;
						const auto rgb = SkyboxRenderer::sample_procedural_sky(dx, dy, dz, settings, bake_fov_rad);
						const size_t idx = (y * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4U;
						image->texels[idx] = SkyBakeImage::float_to_half(rgb[0]);
						image->texels[idx + 1U] = SkyBakeImage::float_to_half(rgb[1]);
						image->texels[idx + 2U] = SkyBakeImage::float_to_half(rgb[2]);
						image->texels[idx + 3U] = 0x3C00U;
					}
				}
			});

			{
				std::lock_guard<std::mutex> lock(mutex_);
				if (!aborted.load(std::memory_order_relaxed) && request_generation_.load(std::memory_order_acquire) == gen) {
					cached_image_ = std::move(image);
					published_generation_.fetch_add(1U, std::memory_order_release);
					baking_ = false;
					done_cv_.notify_all();
				}
			}
		}
	}
};

}
