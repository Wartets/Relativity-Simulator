#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

namespace Relativistic::Startup {

struct StartupRange {
	float begin{0.0f};
	float end{1.0f};
	std::string_view title{};

	[[nodiscard]] constexpr float at(float local_fraction) const noexcept {
		const float clamped = local_fraction < 0.0f ? 0.0f : (local_fraction > 1.0f ? 1.0f : local_fraction);
		return begin + (end - begin) * clamped;
	}
};

namespace StartupStage {

inline constexpr StartupRange Runtime{0.00f, 0.05f, "Preparing runtime"};
inline constexpr StartupRange Settings{0.05f, 0.12f, "Loading configuration"};
inline constexpr StartupRange Simulation{0.12f, 0.22f, "Starting simulation core"};
inline constexpr StartupRange WindowSystem{0.22f, 0.28f, "Creating window system"};
inline constexpr StartupRange GraphicsContext{0.28f, 0.36f, "Initializing graphics"};
inline constexpr StartupRange RenderBackend{0.36f, 0.70f, "Starting render backend"};
inline constexpr StartupRange Interface{0.70f, 0.84f, "Building interface"};
inline constexpr StartupRange Content{0.84f, 0.96f, "Loading content"};
inline constexpr StartupRange Finalize{0.96f, 1.00f, "Finalizing"};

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
	bool indeterminate{false};
};

enum class StartupDecisionState : uint32_t {
	NotStarted = 0,
	WaitingForShaderSelection = 1,
	SelectionConfirmed = 2,
	Compiling = 3,
	BypassedToCpu = 4
};

struct StartupPrecisionSummary {
	bool supported{false};
	bool warm_cache_ready{false};
	bool binary_available{false};
	double estimated_cold_seconds{0.0};
	double estimated_cold_uncertainty{0.0};
	uint32_t cold_sample_count{0};
	double estimated_warm_seconds{0.0};
	double estimated_warm_uncertainty{0.0};
	uint32_t warm_sample_count{0};
	std::string reason{};
};

struct StartupArchiveItem {
	std::string entry_id{};
	std::string label{};
	uint32_t precision{0};
	uint32_t opt_level{2};
	bool compatible{true};
	bool warm_cache_ready{false};
	double estimated_seconds{0.0};
	double estimated_uncertainty{0.0};
	uint32_t sample_count{0};
	std::string status_text{};
	std::string reason{};
};

struct StartupCatalogSummary {
	bool vulkan_available{false};
	std::string device_name{};
	std::string probe_details{};
	bool supports_fp64{false};
	bool has_archives{false};
	StartupPrecisionSummary fp64[3]{};
	StartupPrecisionSummary ds[3]{};
	StartupPrecisionSummary fp32[3]{};
	std::vector<StartupArchiveItem> archives{};
};

struct StartupShaderSelection {
	bool use_cpu_only{false};
	bool compile_all_precisions{false};
	uint32_t precision_mode{0};
	uint32_t opt_level{2};
	std::string archived_entry_id{};
};

struct StartupSnapshot {
	float fraction{0.0f};
	std::string stage{};
	std::string detail{};
	std::string error{};
	std::string selection_error{};
	StartupPhase phase{StartupPhase::Running};
	bool cancel_requested{false};
	bool compiling_shaders{false};
	bool compilation_indeterminate{false};
	float compilation_fraction{0.0f};
	std::string compilation_stage{};
	double compilation_elapsed{0.0};
	double compilation_cpu_seconds{0.0};
	StartupDecisionState decision_state{StartupDecisionState::NotStarted};
	StartupCatalogSummary catalog_summary{};
	StartupShaderSelection selected_shader{};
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
	std::function<void()> pump_callback_{};
	std::function<void(const StartupSnapshot&)> observer_{};
	std::string stage_{};
	std::string detail_{};
	std::string error_{};
	std::string selection_error_{};
	float fraction_{0.0f};
	float creep_limit_{0.0f};
	StartupPhase phase_{StartupPhase::Running};
	std::atomic<bool> cancel_requested_{false};
	std::atomic<bool> interactive_window_open_{false};
	std::atomic<bool> auto_start_if_warm_{false};
	std::condition_variable decision_cv_{};
	StartupDecisionState decision_state_{StartupDecisionState::NotStarted};
	StartupCatalogSummary catalog_summary_{};
	StartupShaderSelection selected_shader_{};
	bool has_persisted_selection_{false};
	bool compiling_shaders_{false};
	bool compilation_indeterminate_{false};
	float compilation_fraction_{0.0f};
	std::string compilation_stage_{};
	double compilation_elapsed_{0.0};
	double compilation_cpu_seconds_{0.0};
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

	[[nodiscard]] static std::filesystem::path shader_selection_config_path() {
		return std::filesystem::path("config") / "preferences" / "startup_shader.cfg";
	}

	[[nodiscard]] static std::string_view trim_ascii(std::string_view text) noexcept {
		while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r' || text.front() == '\n')) {
			text.remove_prefix(1);
		}
		while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' || text.back() == '\n')) {
			text.remove_suffix(1);
		}
		return text;
	}

	void load_persisted_shader_selection() noexcept {
		try {
			std::error_code ec;
			const std::filesystem::path path = shader_selection_config_path();
			if (!std::filesystem::is_regular_file(path, ec)) {
				return;
			}
			std::ifstream in(path);
			if (!in.is_open()) {
				return;
			}
			StartupShaderSelection loaded{};
			bool any_key = false;
			std::string line;
			while (std::getline(in, line)) {
				const std::string_view trimmed = trim_ascii(line);
				if (trimmed.empty() || trimmed.front() == '#') {
					continue;
				}
				const size_t eq = trimmed.find('=');
				if (eq == std::string_view::npos) {
					continue;
				}
				const std::string_view key = trim_ascii(trimmed.substr(0, eq));
				const std::string_view val = trim_ascii(trimmed.substr(eq + 1));
				if (key == "use_cpu_only") {
					loaded.use_cpu_only = (val == "1" || val == "true" || val == "yes");
					any_key = true;
				} else if (key == "precision_mode") {
					try {
						const unsigned long parsed = std::stoul(std::string(val));
						loaded.precision_mode = static_cast<uint32_t>(std::min<unsigned long>(parsed, 2UL));
						any_key = true;
					} catch (...) {
					}
				} else if (key == "opt_level") {
					try {
						const unsigned long parsed = std::stoul(std::string(val));
						loaded.opt_level = static_cast<uint32_t>(std::min<unsigned long>(parsed, 2UL));
						any_key = true;
					} catch (...) {
					}
				} else if (key == "archived_entry_id") {
					loaded.archived_entry_id.assign(val);
					any_key = true;
				}
			}
			if (any_key) {
				selected_shader_ = std::move(loaded);
				has_persisted_selection_ = true;
			}
		} catch (...) {
		}
	}

	static void save_persisted_shader_selection(const StartupShaderSelection& selection) noexcept {
		try {
			std::error_code ec;
			const std::filesystem::path path = shader_selection_config_path();
			std::filesystem::create_directories(path.parent_path(), ec);
			std::ofstream out(path, std::ios::trunc);
			if (!out.is_open()) {
				return;
			}
			out << "use_cpu_only=" << (selection.use_cpu_only ? 1 : 0) << "\n"
			    << "precision_mode=" << std::min<uint32_t>(selection.precision_mode, 2U) << "\n"
			    << "opt_level=" << std::min<uint32_t>(selection.opt_level, 2U) << "\n"
			    << "archived_entry_id=" << selection.archived_entry_id << "\n";
		} catch (...) {
		}
	}

	void normalize_selection_for_catalog() noexcept {
		selected_shader_.precision_mode = std::min<uint32_t>(selected_shader_.precision_mode, 2U);
		selected_shader_.opt_level = std::min<uint32_t>(selected_shader_.opt_level, 2U);
		if (!selected_shader_.archived_entry_id.empty()) {
			bool matched = false;
			for (const auto& item : catalog_summary_.archives) {
				if (item.entry_id == selected_shader_.archived_entry_id && item.compatible) {
					selected_shader_.precision_mode = std::min<uint32_t>(item.precision, 2U);
					selected_shader_.opt_level = std::min<uint32_t>(item.opt_level, 2U);
					selected_shader_.use_cpu_only = false;
					matched = true;
					break;
				}
			}
			if (!matched) {
				selected_shader_.archived_entry_id.clear();
			}
		}
		if (!catalog_summary_.vulkan_available) {
			selected_shader_.use_cpu_only = true;
			return;
		}
		if (selected_shader_.use_cpu_only) {
			return;
		}
		const uint32_t opt = selected_shader_.opt_level;
		const bool fp64_ok = catalog_summary_.fp64[opt].supported && catalog_summary_.fp64[opt].binary_available;
		const bool ds_ok = catalog_summary_.ds[opt].supported && catalog_summary_.ds[opt].binary_available;
		const bool fp32_ok = catalog_summary_.fp32[opt].supported && catalog_summary_.fp32[opt].binary_available;
		const bool current_ok = (selected_shader_.precision_mode == 0U && fp64_ok)
			|| (selected_shader_.precision_mode == 1U && ds_ok)
			|| (selected_shader_.precision_mode == 2U && fp32_ok);
		if (!current_ok) {
			if (fp64_ok) selected_shader_.precision_mode = 0U;
			else if (ds_ok) selected_shader_.precision_mode = 1U;
			else if (fp32_ok) selected_shader_.precision_mode = 2U;
			else selected_shader_.use_cpu_only = true;
		}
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
	StartupProgress() noexcept {
		load_persisted_shader_selection();
	}

	void set_listener(std::function<void()> listener) {
		std::lock_guard<std::mutex> lock(mutex_);
		listener_ = std::move(listener);
	}

	void set_pump_callback(std::function<void()> pump_callback) {
		std::lock_guard<std::mutex> lock(mutex_);
		pump_callback_ = std::move(pump_callback);
	}

	void pump() noexcept {
		std::function<void()> callback;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			callback = pump_callback_;
		}
		if (callback) {
			try {
				callback();
			} catch (...) {
			}
		}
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

	void report(StartupRange range, float local_fraction, std::string_view detail) {
		report(range, local_fraction, range.title, detail);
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
			compilation_indeterminate_ = false;
			compilation_fraction_ = 1.0f;
			for (auto& task : subtasks_) {
				if (task.status == SubtaskStatus::Active) {
					task.status = SubtaskStatus::Completed;
					task.indeterminate = false;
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
			compilation_indeterminate_ = false;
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
		decision_cv_.notify_all();
		update([]() {});
	}

	[[nodiscard]] bool cancel_requested() const noexcept {
		return cancel_requested_.load(std::memory_order_acquire);
	}

	void set_interactive_window_open(bool open) noexcept {
		interactive_window_open_.store(open, std::memory_order_release);
		if (!open) {
			decision_cv_.notify_all();
		}
	}

	[[nodiscard]] bool is_interactive_window_open() const noexcept {
		return interactive_window_open_.load(std::memory_order_acquire);
	}

	void set_auto_start_if_warm(bool enabled) noexcept {
		auto_start_if_warm_.store(enabled, std::memory_order_release);
	}

	[[nodiscard]] bool auto_start_if_warm() const noexcept {
		return auto_start_if_warm_.load(std::memory_order_acquire);
	}

	void set_default_shader_selection(const StartupShaderSelection& selection) {
		std::lock_guard<std::mutex> lock(mutex_);
		if (!has_persisted_selection_) {
			selected_shader_ = selection;
		}
	}

	[[nodiscard]] StartupShaderSelection default_shader_selection() const {
		std::lock_guard<std::mutex> lock(mutex_);
		return selected_shader_;
	}

	void set_catalog_summary(const StartupCatalogSummary& summary) {
		update([&]() {
			catalog_summary_ = summary;
			normalize_selection_for_catalog();
			decision_state_ = StartupDecisionState::WaitingForShaderSelection;
		});
	}

	void submit_startup_shader_selection(const StartupShaderSelection& selection) {
		{
			std::lock_guard<std::mutex> lock(mutex_);
			selected_shader_ = selection;
			has_persisted_selection_ = true;
			selection_error_.clear();
			decision_state_ = selection.use_cpu_only ? StartupDecisionState::BypassedToCpu : StartupDecisionState::SelectionConfirmed;
		}
		save_persisted_shader_selection(selection);
		decision_cv_.notify_all();
		update([]() {});
	}

	void report_startup_shader_failure(const StartupCatalogSummary& summary, std::string_view error_message) {
		update([&]() {
			catalog_summary_ = summary;
			selection_error_.assign(error_message);
			compiling_shaders_ = false;
			compilation_indeterminate_ = false;
			compilation_fraction_ = 0.0f;
			compilation_stage_.clear();
			subtasks_.clear();
			decision_state_ = StartupDecisionState::WaitingForShaderSelection;
			stage_.assign(StartupStage::RenderBackend.title);
			detail_.assign("Shader compilation failed; select another pipeline or CPU mode");
		});
		decision_cv_.notify_all();
	}

	[[nodiscard]] StartupShaderSelection await_startup_shader_selection(bool interactive_window_open) {
		if (!interactive_window_open || !interactive_window_open_.load(std::memory_order_acquire)) {
			std::lock_guard<std::mutex> lock(mutex_);
			if (decision_state_ == StartupDecisionState::NotStarted || decision_state_ == StartupDecisionState::WaitingForShaderSelection) {
				decision_state_ = selected_shader_.use_cpu_only ? StartupDecisionState::BypassedToCpu : StartupDecisionState::SelectionConfirmed;
			}
			return selected_shader_;
		}
		std::unique_lock<std::mutex> lock(mutex_);
		if (decision_state_ == StartupDecisionState::NotStarted) {
			decision_state_ = StartupDecisionState::WaitingForShaderSelection;
		}
		const auto is_done = [&]() noexcept {
			return cancel_requested_.load(std::memory_order_acquire)
				|| decision_state_ == StartupDecisionState::SelectionConfirmed
				|| decision_state_ == StartupDecisionState::BypassedToCpu;
		};
		if (pump_callback_) {
			while (!is_done()) {
				std::function<void()> callback = pump_callback_;
				lock.unlock();
				try {
					if (callback) {
						callback();
					}
				} catch (...) {
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(16));
				lock.lock();
			}
		} else {
			decision_cv_.wait(lock, is_done);
		}
		if (cancel_requested_.load(std::memory_order_acquire)) {
			throw StartupCancelled{};
		}
		return selected_shader_;
	}

	void throw_if_cancelled() const {
		if (cancel_requested()) {
			throw StartupCancelled{};
		}
	}

	void set_compilation_state(bool active, float fraction, std::string_view stage_text, double elapsed = 0.0, bool indeterminate = false, double cpu_seconds = 0.0) {
		update([&]() {
			compiling_shaders_ = active;
			compilation_indeterminate_ = active && indeterminate;
			compilation_fraction_ = std::clamp(fraction, 0.0f, 1.0f);
			compilation_stage_.assign(stage_text);
			compilation_elapsed_ = elapsed;
			compilation_cpu_seconds_ = cpu_seconds;
			const bool external_subtasks = has_external_shader_subtasks();
			if (active) {
				const float stage_progress = indeterminate ? 0.25f : (0.25f + 0.65f * compilation_fraction_);
				fraction_ = std::max(fraction_, StartupStage::RenderBackend.at(stage_progress));
				stage_.assign(StartupStage::RenderBackend.title);
				if (external_subtasks) {
					detail_.assign("Preparing shader compute pipelines");
				} else {
					detail_.assign(indeterminate ? "Compiling GPU compute pipeline from SPIR-V" : "Building Vulkan compute pipeline");
				}

				if (!external_subtasks) {
					StartupSubtask& pipeline_task = ensure_subtask("shader.pipeline", "Vulkan compute pipeline compiler");
					pipeline_task.status = SubtaskStatus::Active;
					pipeline_task.indeterminate = indeterminate;
					pipeline_task.fraction = indeterminate ? 0.0f : compilation_fraction_;
					if (indeterminate) {
						pipeline_task.total_steps = 0;
						pipeline_task.current_step = 0;
					} else {
						pipeline_task.total_steps = 4;
						pipeline_task.current_step = std::min<uint32_t>(4U, 1U + static_cast<uint32_t>(compilation_fraction_ * 3.99f));
					}
					if (!stage_text.empty()) {
						pipeline_task.detail.assign(stage_text);
					} else {
						pipeline_task.detail.assign("Compiling compute shader pipeline");
					}
				}
			} else {
				for (auto& task : subtasks_) {
					if (task.status != SubtaskStatus::Active) {
						continue;
					}
					if (task.id == "shader.pipeline" || task.id == "shader.compilation") {
						task.status = SubtaskStatus::Completed;
						task.indeterminate = false;
						task.fraction = 1.0f;
						if (task.total_steps > 0) {
							task.current_step = task.total_steps;
						}
						task.detail.assign(!stage_text.empty() ? stage_text : std::string_view("Compute pipeline ready"));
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
			result.selection_error = selection_error_;
			result.phase = phase_;
			result.compiling_shaders = compiling_shaders_;
			result.compilation_indeterminate = compilation_indeterminate_;
			result.compilation_fraction = compilation_fraction_;
			result.compilation_stage = compilation_stage_;
			result.compilation_elapsed = compilation_elapsed_;
			result.compilation_cpu_seconds = compilation_cpu_seconds_;
			result.decision_state = decision_state_;
			result.catalog_summary = catalog_summary_;
			result.selected_shader = selected_shader_;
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

inline void set_compilation_state(bool active, float fraction, std::string_view stage_text, double elapsed = 0.0, bool indeterminate = false, double cpu_seconds = 0.0) noexcept {
	StartupProgress* progress = active_progress();
	if (progress == nullptr) {
		return;
	}
	try {
		progress->set_compilation_state(active, fraction, stage_text, elapsed, indeterminate, cpu_seconds);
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
