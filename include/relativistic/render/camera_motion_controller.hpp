#pragma once

#include "relativistic/render/gpu_types.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Relativistic::Render {

enum class CameraMotionPhase : uint8_t {
	Idle = 0,
	Moving = 1,
	Settling = 2,
	Recovering = 3
};

[[nodiscard]] constexpr const char* camera_motion_phase_name(CameraMotionPhase phase) noexcept {
	switch (phase) {
		case CameraMotionPhase::Idle: return "Idle";
		case CameraMotionPhase::Moving: return "Moving";
		case CameraMotionPhase::Settling: return "Settling";
		case CameraMotionPhase::Recovering: return "Recovering";
	}
	return "Idle";
}

struct CameraMotionConfig {
	uint32_t mode{1};
	double base_resolution_scale{1.0};
	uint32_t base_max_ray_steps{2048};
	double fixed_motion_scale{0.65};
	double target_fps{20.0};
	double min_relative_scale{0.25};
	double max_relative_scale{1.00};
	double stability_smoothing{0.88};
	double step_budget_scale{0.40};
	double settle_delay_ms{250.0};
	double recovery_rate{1.5};
	bool prefer_checkerboard{true};
	bool interlace_enabled{false};
	uint32_t base_reconstruction_mode{0};
	bool user_schematic_mode{false};
};

struct CameraMotionOutput {
	double effective_resolution_scale{1.0};
	double relative_resolution_scale{1.0};
	uint32_t effective_max_ray_steps{2048};
	double relative_step_scale{1.0};
	bool schematic_active{false};
	uint32_t effective_reconstruction_mode{0};
	CameraMotionPhase phase{CameraMotionPhase::Idle};
	double smoothed_frame_time_ms{50.0};
	double smoothed_fps{20.0};
};

class CameraMotionController {
private:
	double ema_frame_time_ms_{0.0};
	double settle_remaining_ms_{0.0};
	double relative_scale_{1.0};
	double target_rel_scale_{1.0};
	double relative_step_scale_{1.0};
	double target_step_scale_{1.0};
	bool engage_checkerboard_{false};
	bool has_frame_sample_{false};
	CameraMotionOutput last_output_{};

public:
	void reset() noexcept {
		ema_frame_time_ms_ = 0.0;
		settle_remaining_ms_ = 0.0;
		relative_scale_ = 1.0;
		target_rel_scale_ = 1.0;
		relative_step_scale_ = 1.0;
		target_step_scale_ = 1.0;
		engage_checkerboard_ = false;
		has_frame_sample_ = false;
		last_output_ = CameraMotionOutput{};
	}

	[[nodiscard]] const CameraMotionOutput& last_output() const noexcept {
		return last_output_;
	}

	[[nodiscard]] CameraMotionOutput update(
		const CameraMotionConfig& cfg,
		bool camera_moving_now,
		double last_frame_time_ms,
		double delta_seconds
	) noexcept {
		const double dt = std::clamp(std::isfinite(delta_seconds) ? delta_seconds : 0.05, 0.0, 0.25);
		const double base_scale = std::clamp(cfg.base_resolution_scale, 0.01, 2.0);
		const uint32_t base_steps = std::clamp(cfg.base_max_ray_steps, 16U, 65536U);
		const double smoothing = std::clamp(cfg.stability_smoothing, 0.0, 0.98);
		const double fallback_frame_ms = 1000.0 / std::clamp(cfg.target_fps, 15.0, 240.0);
		const double frame_ms = std::clamp((std::isfinite(last_frame_time_ms) && last_frame_time_ms > 0.0) ? last_frame_time_ms : fallback_frame_ms, 0.1, 2000.0);

		const double ema_alpha = 1.0 - std::pow(smoothing, std::max(dt * 60.0, 0.1));
		if (!has_frame_sample_) {
			ema_frame_time_ms_ = frame_ms;
			has_frame_sample_ = true;
		} else {
			ema_frame_time_ms_ += (frame_ms - ema_frame_time_ms_) * ema_alpha;
		}

		if (camera_moving_now) {
			settle_remaining_ms_ = std::clamp(cfg.settle_delay_ms, 0.0, 1000.0);
		} else if (settle_remaining_ms_ > 0.0) {
			settle_remaining_ms_ = std::max(0.0, settle_remaining_ms_ - dt * 1000.0);
		}
		const bool in_motion_window = camera_moving_now || (settle_remaining_ms_ > 0.0);

		CameraMotionPhase phase = CameraMotionPhase::Idle;
		if (camera_moving_now) {
			phase = CameraMotionPhase::Moving;
		} else if (settle_remaining_ms_ > 0.0) {
			phase = CameraMotionPhase::Settling;
		}

		bool schematic_active = cfg.user_schematic_mode;
		uint32_t reconstruction_mode = cfg.base_reconstruction_mode;

		switch (cfg.mode) {
			case 0U:
				relative_scale_ = 1.0;
				target_rel_scale_ = 1.0;
				relative_step_scale_ = 1.0;
				target_step_scale_ = 1.0;
				engage_checkerboard_ = false;
				break;

			case 1U:
				relative_scale_ = in_motion_window ? 0.65 : 1.0;
				target_rel_scale_ = relative_scale_;
				relative_step_scale_ = 1.0;
				target_step_scale_ = 1.0;
				engage_checkerboard_ = false;
				break;

			case 2U: {
				const double fixed_rel = std::clamp(cfg.fixed_motion_scale / base_scale, 0.05, 1.0);
				relative_scale_ = in_motion_window ? fixed_rel : 1.0;
				target_rel_scale_ = relative_scale_;
				relative_step_scale_ = 1.0;
				target_step_scale_ = 1.0;
				engage_checkerboard_ = false;
				break;
			}

			case 3U:
				relative_scale_ = 1.0;
				target_rel_scale_ = 1.0;
				relative_step_scale_ = 1.0;
				target_step_scale_ = 1.0;
				engage_checkerboard_ = false;
				schematic_active = cfg.user_schematic_mode || in_motion_window;
				break;

			case 4U:
			default: {
				const double min_s = std::clamp(cfg.min_relative_scale, 0.10, 1.0);
				const double max_s = std::clamp(cfg.max_relative_scale, min_s, 1.0);
				const double min_step_s = std::clamp(cfg.step_budget_scale, 0.20, 1.0);
				const double budget_ms = 1000.0 / std::clamp(cfg.target_fps, 15.0, 240.0);
				const double high_thresh = budget_ms * 1.06;
				const double low_thresh = budget_ms * 0.86;

				if (in_motion_window) {
					target_rel_scale_ = std::clamp(target_rel_scale_, min_s, max_s);
					target_step_scale_ = std::clamp(target_step_scale_, min_step_s, 1.0);

					if (ema_frame_time_ms_ > high_thresh) {
						if (cfg.prefer_checkerboard && !cfg.interlace_enabled && !engage_checkerboard_) {
							engage_checkerboard_ = true;
						} else {
							const double correction = std::clamp(std::sqrt(budget_ms / ema_frame_time_ms_), 0.70, 0.985);
							target_rel_scale_ = std::clamp(target_rel_scale_ * correction, min_s, max_s);
						}
						if (ema_frame_time_ms_ > budget_ms * 1.10) {
							target_step_scale_ = std::clamp(target_step_scale_ * 0.94, min_step_s, 1.0);
						}
					} else if (ema_frame_time_ms_ < low_thresh) {
						const double headroom = std::clamp(std::sqrt(budget_ms / std::max(ema_frame_time_ms_, 0.1)), 1.005, 1.04);
						target_rel_scale_ = std::clamp(target_rel_scale_ * headroom, min_s, max_s);
						target_step_scale_ = std::clamp(target_step_scale_ * 1.03, min_step_s, 1.0);
						if (engage_checkerboard_ && target_rel_scale_ >= max_s - 0.015 && ema_frame_time_ms_ < budget_ms * 0.62) {
							engage_checkerboard_ = false;
						}
					}

					const double motion_alpha = 1.0 - std::pow(smoothing, std::max(dt * 60.0, 0.1));
					relative_scale_ = std::clamp(relative_scale_ + (target_rel_scale_ - relative_scale_) * motion_alpha, min_s, 1.0);
					relative_step_scale_ = std::clamp(relative_step_scale_ + (target_step_scale_ - relative_step_scale_) * motion_alpha, min_step_s, 1.0);
					if (engage_checkerboard_ && cfg.prefer_checkerboard && !cfg.interlace_enabled && cfg.base_reconstruction_mode == 0U) {
						reconstruction_mode = 2U;
					}
				} else {
					engage_checkerboard_ = false;
					if (relative_scale_ < 0.995 || relative_step_scale_ < 0.995) {
						phase = CameraMotionPhase::Recovering;
						const double rec_alpha = std::clamp(dt * std::clamp(cfg.recovery_rate, 0.5, 10.0) * 2.0, 0.0, 1.0);
						relative_scale_ += (1.0 - relative_scale_) * rec_alpha;
						relative_step_scale_ += (1.0 - relative_step_scale_) * rec_alpha;
						if (relative_scale_ >= 0.995 && relative_step_scale_ >= 0.995) {
							relative_scale_ = 1.0;
							relative_step_scale_ = 1.0;
							phase = CameraMotionPhase::Idle;
						}
					} else {
						relative_scale_ = 1.0;
						relative_step_scale_ = 1.0;
					}
					target_rel_scale_ = std::clamp(relative_scale_, min_s, max_s);
					target_step_scale_ = std::clamp(relative_step_scale_, min_step_s, 1.0);
				}
				break;
			}
		}

		last_output_.effective_resolution_scale = std::clamp(base_scale * relative_scale_, 0.01, 2.0);
		last_output_.relative_resolution_scale = relative_scale_;
		last_output_.effective_max_ray_steps = std::max<uint32_t>(16U, static_cast<uint32_t>(std::llround(static_cast<double>(base_steps) * relative_step_scale_)));
		last_output_.relative_step_scale = relative_step_scale_;
		last_output_.schematic_active = schematic_active;
		last_output_.effective_reconstruction_mode = reconstruction_mode;
		last_output_.phase = phase;
		last_output_.smoothed_frame_time_ms = ema_frame_time_ms_;
		last_output_.smoothed_fps = (ema_frame_time_ms_ > 0.0) ? (1000.0 / ema_frame_time_ms_) : 0.0;
		return last_output_;
	}

	static void apply_to_push_constants(
		GpuCameraPushConstants& push,
		const CameraMotionOutput& motion,
		uint32_t base_width,
		uint32_t base_height
	) noexcept {
		if (base_width > 0U && base_height > 0U) {
			const uint32_t scaled_w = std::max<uint32_t>(16U, static_cast<uint32_t>(std::llround(static_cast<double>(base_width) * motion.relative_resolution_scale)));
			const uint32_t scaled_h = std::max<uint32_t>(16U, static_cast<uint32_t>(std::llround(static_cast<double>(base_height) * motion.relative_resolution_scale)));
			push.screen_width = scaled_w;
			push.screen_height = scaled_h;
		}
		push.max_integration_steps = std::clamp(motion.effective_max_ray_steps, 16U, 65536U);
		if (motion.effective_reconstruction_mode != 0U && push.interlace_mode == 0U) {
			push.render_flags |= RenderFlags::CHECKERBOARD_2X;
			if (motion.effective_reconstruction_mode == 2U) {
				push.render_flags |= RenderFlags::TEMPORAL_REPROJECTION;
			} else {
				push.render_flags &= ~RenderFlags::TEMPORAL_REPROJECTION;
			}
		}
	}
};

}
