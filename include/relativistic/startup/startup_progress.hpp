#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <exception>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace Relativistic::Startup {

struct StartupRange {
	float begin{0.0f};
	float end{1.0f};

	[[nodiscard]] constexpr float at(float local_fraction) const noexcept {
		const float clamped = local_fraction < 0.0f ? 0.0f : (local_fraction > 1.0f ? 1.0f : local_fraction);
		return begin + (end - begin) * clamped;
	}
};

namespace StartupStage {

inline constexpr StartupRange Runtime{0.00f, 0.05f};
inline constexpr StartupRange Settings{0.05f, 0.12f};
inline constexpr StartupRange Simulation{0.12f, 0.22f};
inline constexpr StartupRange WindowSystem{0.22f, 0.28f};
inline constexpr StartupRange GraphicsContext{0.28f, 0.36f};
inline constexpr StartupRange RenderBackend{0.36f, 0.70f};
inline constexpr StartupRange Interface{0.70f, 0.84f};
inline constexpr StartupRange Content{0.84f, 0.96f};
inline constexpr StartupRange Finalize{0.96f, 1.00f};

}

enum class StartupPhase : uint32_t {
	Running = 0,
	Completed = 1,
	Failed = 2
};

enum class SubtaskStatus : uint32_t {
	Pending = 0,
	Active = 1,
	Completed = 2,
	Failed = 3
};

struct StartupSubtask {
	std::string id{};
	std::string title{};
	std::string detail{};
	float fraction{0.0f};
	uint32_t current_step{0};
	uint32_t total_steps{0};
	SubtaskStatus status{SubtaskStatus::Active};
};

struct StartupSnapshot {
	float fraction{0.0f};
	std::string stage{};
	std::string detail{};
	std::string error{};
	StartupPhase phase{StartupPhase::Running};
	bool cancel_requested{false};
	bool compiling_shaders{false};
	float compilation_fraction{0.0f};
	std::string compilation_stage{};
	double compilation_elapsed{0.0};
	std::vector<StartupSubtask> subtasks{};
};

class StartupCancelled final : public std::exception {
public:
	[[nodiscard]] const char* what() const noexcept override {
		return "Application startup was cancelled.";
	}
};

class StartupProgress {
private:
	mutable std::mutex mutex_{};
	std::function<void()> listener_{};
	std::function<void(const StartupSnapshot&)> observer_{};
	std::string stage_{};
	std::string detail_{};
	std::string error_{};
	float fraction_{0.0f};
	float creep_limit_{0.0f};
	StartupPhase phase_{StartupPhase::Running};
	std::atomic<bool> cancel_requested_{false};
	bool compiling_shaders_{false};
	float compilation_fraction_{0.0f};
	std::string compilation_stage_{};
	double compilation_elapsed_{0.0};
	std::vector<StartupSubtask> subtasks_{};

	[[nodiscard]] StartupSubtask& ensure_subtask(std::string_view id, std::string_view title) {
		for (auto& task : subtasks_) {
			if (task.id == id) {
				if (!title.empty()) {
					task.title.assign(title);
				}
				return task;
			}
		}
		StartupSubtask created;
		created.id.assign(id);
		created.title.assign(title.empty() ? id : title);
		subtasks_.push_back(std::move(created));
		return subtasks_.back();
	}

	[[nodiscard]] bool has_external_shader_subtasks() const noexcept {
		for (const auto& task : subtasks_) {
			if (task.id != "shader.spirv" && task.id != "shader.pipeline" && task.id != "shader.cache" && task.id != "shader.compilation") {
				return true;
			}
		}
		return false;
	}

	template <typename Mutator>
	void update(Mutator&& mutator) {
		std::function<void()> listener;
		std::function<void(const StartupSnapshot&)> observer;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			mutator();
			listener = listener_;
			observer = observer_;
		}
		if (listener) {
			listener();
		}
		if (observer) {
			try {
				observer(snapshot());
			} catch (...) {
			}
		}
	}

public:
	void set_listener(std::function<void()> listener) {
		std::lock_guard<std::mutex> lock(mutex_);
		listener_ = std::move(listener);
	}

	void set_observer(std::function<void(const StartupSnapshot&)> observer) {
		std::lock_guard<std::mutex> lock(mutex_);
		observer_ = std::move(observer);
	}

	void report(StartupRange range, float local_fraction, std::string_view stage, std::string_view detail) {
		update([&]() {
			if (stage_ != stage) {
				std::erase_if(subtasks_, [](const StartupSubtask& task) {
					return task.status == SubtaskStatus::Completed;
				});
			}
			fraction_ = std::max(fraction_, range.at(local_fraction));
			creep_limit_ = range.end;
			stage_.assign(stage);
			detail_.assign(detail);
		});
	}

	void note(std::string_view detail) {
		update([&]() {
			const float remaining = std::max(creep_limit_ - fraction_, 0.0f);
			fraction_ += remaining * 0.16f;
			detail_.assign(detail);
		});
	}

	void begin_subtask(std::string_view id, std::string_view title, std::string_view detail = {}, uint32_t total_steps = 0) {
		update([&]() {
			StartupSubtask& task = ensure_subtask(id, title);
			task.status = SubtaskStatus::Active;
			task.fraction = 0.0f;
			task.current_step = 0;
			task.total_steps = total_steps;
			if (!detail.empty()) {
				task.detail.assign(detail);
			} else {
				task.detail.clear();
			}
		});
	}

	void update_subtask(std::string_view id, float fraction, std::string_view detail = {}, uint32_t current_step = 0, uint32_t total_steps = 0) {
		update([&]() {
			StartupSubtask& task = ensure_subtask(id, {});
			task.status = SubtaskStatus::Active;
			task.fraction = std::clamp(fraction, 0.0f, 1.0f);
			if (total_steps > 0) {
				task.total_steps = total_steps;
			}
			if (current_step > 0 || task.total_steps > 0) {
				task.current_step = (task.total_steps > 0) ? std::min(current_step, task.total_steps) : current_step;
			}
			if (!detail.empty()) {
				task.detail.assign(detail);
			}
		});
	}

	void complete_subtask(std::string_view id, std::string_view detail = {}) {
		update([&]() {
			StartupSubtask& task = ensure_subtask(id, {});
			task.status = SubtaskStatus::Completed;
			task.fraction = 1.0f;
			if (task.total_steps > 0) {
				task.current_step = task.total_steps;
			}
			if (!detail.empty()) {
				task.detail.assign(detail);
			}
		});
	}

	void fail_subtask(std::string_view id, std::string_view detail = {}) {
		update([&]() {
			StartupSubtask& task = ensure_subtask(id, {});
			task.status = SubtaskStatus::Failed;
			if (!detail.empty()) {
				task.detail.assign(detail);
			}
		});
	}

	void clear_subtasks() {
		update([&]() {
			subtasks_.clear();
		});
	}

	void complete() {
		update([&]() {
			fraction_ = 1.0f;
			creep_limit_ = 1.0f;
			phase_ = StartupPhase::Completed;
			stage_.assign("Ready");
			detail_.assign("All initialization tasks verified");
			compiling_shaders_ = false;
			compilation_fraction_ = 1.0f;
			for (auto& task : subtasks_) {
				if (task.status == SubtaskStatus::Active) {
					task.status = SubtaskStatus::Completed;
					task.fraction = 1.0f;
					if (task.total_steps > 0) {
						task.current_step = task.total_steps;
					}
				}
			}
		});
	}

	void fail(std::string_view message) {
		update([&]() {
			phase_ = StartupPhase::Failed;
			error_.assign(message);
			compiling_shaders_ = false;
			bool any_failed = false;
			for (const auto& task : subtasks_) {
				if (task.status == SubtaskStatus::Failed) {
					any_failed = true;
					break;
				}
			}
			if (!any_failed) {
				for (auto& task : subtasks_) {
					if (task.status == SubtaskStatus::Active) {
						task.status = SubtaskStatus::Failed;
						break;
					}
				}
			}
		});
	}

	void request_cancel() {
		cancel_requested_.store(true, std::memory_order_release);
		update([]() {});
	}

	[[nodiscard]] bool cancel_requested() const noexcept {
		return cancel_requested_.load(std::memory_order_acquire);
	}

	void throw_if_cancelled() const {
		if (cancel_requested()) {
			throw StartupCancelled{};
		}
	}

	void set_compilation_state(bool active, float fraction, std::string_view stage_text, double elapsed = 0.0) {
		update([&]() {
			compiling_shaders_ = active;
			compilation_fraction_ = std::clamp(fraction, 0.0f, 1.0f);
			compilation_stage_.assign(stage_text);
			compilation_elapsed_ = elapsed;
			const bool external_subtasks = has_external_shader_subtasks();
			if (active) {
				fraction_ = std::max(fraction_, StartupStage::RenderBackend.at(0.20f + 0.75f * compilation_fraction_));
				stage_.assign("Starting render backend");
				if (compilation_fraction_ < 0.15f) {
					detail_.assign("Inspecting embedded SPIR-V compute kernels and Float64 device support");
				} else if (compilation_fraction_ < 0.35f) {
					detail_.assign("Creating Vulkan shader modules and descriptor set layouts");
				} else if (compilation_fraction_ < 0.65f) {
					detail_.assign("Lowering SPIR-V kernels to GPU ISA and building compute pipelines");
				} else if (compilation_fraction_ < 0.88f) {
					detail_.assign("Specializing 16x16 workgroups, register layout, and push constants");
				} else {
					detail_.assign("Finalizing compute pipeline objects and synchronizing driver PSO cache");
				}

				if (!external_subtasks) {
					StartupSubtask& spirv_task = ensure_subtask("shader.spirv", "SPIR-V modules & descriptor layouts");
					spirv_task.total_steps = 3;
					if (compilation_fraction_ < 0.25f) {
						const float spirv_frac = std::clamp(compilation_fraction_ / 0.25f, 0.0f, 1.0f);
						spirv_task.status = SubtaskStatus::Active;
						spirv_task.fraction = spirv_frac;
						spirv_task.current_step = std::min<uint32_t>(3U, 1U + static_cast<uint32_t>(spirv_frac * 2.9f));
						spirv_task.detail.assign("Auditing Shader, Float64, and ScalarBlockLayout capabilities");
					} else {
						spirv_task.status = SubtaskStatus::Completed;
						spirv_task.fraction = 1.0f;
						spirv_task.current_step = 3;
						spirv_task.detail.assign("Compute shader modules and descriptor bindings verified");
					}

					StartupSubtask& pipeline_task = ensure_subtask("shader.pipeline", "Vulkan compute pipeline compiler");
					pipeline_task.status = SubtaskStatus::Active;
					pipeline_task.fraction = compilation_fraction_;
					pipeline_task.total_steps = 5;
					pipeline_task.current_step = std::min<uint32_t>(5U, 1U + static_cast<uint32_t>(compilation_fraction_ * 4.99f));
					if (!stage_text.empty()) {
						pipeline_task.detail.assign(stage_text);
					} else {
						pipeline_task.detail.assign("Compiling geodesic_tracer, cluster_tile_tracer, and nbody_accel pipelines");
					}

					StartupSubtask& cache_task = ensure_subtask("shader.cache", "Driver PSO cache & specialization");
					cache_task.total_steps = 3;
					if (compilation_fraction_ < 0.25f) {
						cache_task.status = SubtaskStatus::Active;
						cache_task.fraction = 0.0f;
						cache_task.current_step = 0;
						cache_task.detail.assign("Waiting for SPIR-V lowering and 16x16 workgroup folding");
					} else {
						const float cache_frac = std::clamp((compilation_fraction_ - 0.25f) / 0.75f, 0.0f, 1.0f);
						cache_task.status = SubtaskStatus::Active;
						cache_task.fraction = cache_frac;
						cache_task.current_step = std::min<uint32_t>(3U, 1U + static_cast<uint32_t>(cache_frac * 2.9f));
						cache_task.detail.assign((cache_frac < 0.6f) ? "Querying VkPipelineCache for matching compute PSO signatures" : "Serializing compiled GPU ISA entries to persistent pipeline cache");
					}
				}
			} else {
				for (auto& task : subtasks_) {
					if (task.status != SubtaskStatus::Active) {
						continue;
					}
					if (task.id == "shader.spirv") {
						task.status = SubtaskStatus::Completed;
						task.fraction = 1.0f;
						task.current_step = task.total_steps;
						task.detail.assign("Compute shader modules and descriptor bindings verified");
					} else if (task.id == "shader.pipeline" || task.id == "shader.compilation") {
						task.status = SubtaskStatus::Completed;
						task.fraction = 1.0f;
						if (task.total_steps > 0) {
							task.current_step = task.total_steps;
						}
						task.detail.assign(!stage_text.empty() ? stage_text : std::string_view("All compute pipelines compiled and ready"));
					} else if (task.id == "shader.cache") {
						task.status = SubtaskStatus::Completed;
						task.fraction = 1.0f;
						task.current_step = task.total_steps;
						task.detail.assign("Driver pipeline cache synchronized");
					}
				}
			}
		});
	}

	[[nodiscard]] StartupSnapshot snapshot() const {
		StartupSnapshot result;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			result.fraction = fraction_;
			result.stage = stage_;
			result.detail = detail_;
			result.error = error_;
			result.phase = phase_;
			result.compiling_shaders = compiling_shaders_;
			result.compilation_fraction = compilation_fraction_;
			result.compilation_stage = compilation_stage_;
			result.compilation_elapsed = compilation_elapsed_;
			result.subtasks = subtasks_;
		}
		result.cancel_requested = cancel_requested();
		return result;
	}
};

namespace Detail {

[[nodiscard]] inline std::atomic<StartupProgress*>& active_progress_slot() noexcept {
	static std::atomic<StartupProgress*> slot{nullptr};
	return slot;
}

}

inline void set_active_progress(StartupProgress* progress) noexcept {
	Detail::active_progress_slot().store(progress, std::memory_order_release);
}

[[nodiscard]] inline StartupProgress* active_progress() noexcept {
	return Detail::active_progress_slot().load(std::memory_order_acquire);
}

inline void note(std::string_view detail) noexcept {
	StartupProgress* progress = active_progress();
	if (progress == nullptr) {
		return;
	}
	try {
		progress->note(detail);
	} catch (...) {
	}
}

inline void set_compilation_state(bool active, float fraction, std::string_view stage_text, double elapsed = 0.0) noexcept {
	StartupProgress* progress = active_progress();
	if (progress == nullptr) {
		return;
	}
	try {
		progress->set_compilation_state(active, fraction, stage_text, elapsed);
	} catch (...) {
	}
}

inline void begin_subtask(std::string_view id, std::string_view title, std::string_view detail = {}, uint32_t total_steps = 0) noexcept {
	StartupProgress* progress = active_progress();
	if (progress == nullptr) {
		return;
	}
	try {
		progress->begin_subtask(id, title, detail, total_steps);
	} catch (...) {
	}
}

inline void update_subtask(std::string_view id, float fraction, std::string_view detail = {}, uint32_t current_step = 0, uint32_t total_steps = 0) noexcept {
	StartupProgress* progress = active_progress();
	if (progress == nullptr) {
		return;
	}
	try {
		progress->update_subtask(id, fraction, detail, current_step, total_steps);
	} catch (...) {
	}
}

inline void complete_subtask(std::string_view id, std::string_view detail = {}) noexcept {
	StartupProgress* progress = active_progress();
	if (progress == nullptr) {
		return;
	}
	try {
		progress->complete_subtask(id, detail);
	} catch (...) {
	}
}

inline void fail_subtask(std::string_view id, std::string_view detail = {}) noexcept {
	StartupProgress* progress = active_progress();
	if (progress == nullptr) {
		return;
	}
	try {
		progress->fail_subtask(id, detail);
	} catch (...) {
	}
}

}
