#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>
#include <utility>

namespace Relativistic::UI {

template <typename Query, typename Result>
class AsyncGeodesicProbe {
public:
	using Evaluator = std::function<Result(const Query&, const std::atomic<uint64_t>&, uint64_t)>;

private:
	struct PendingRequest {
		Query query{};
		Evaluator evaluator{};
		uint64_t generation{0};
		bool valid{false};
	};

	mutable std::mutex mutex_{};
	std::condition_variable cv_{};
	PendingRequest pending_{};
	std::optional<Result> latest_result_{};
	uint64_t latest_result_generation_{0};
	std::atomic<uint64_t> active_generation_{0};
	std::atomic<bool> running_{true};
	std::jthread worker_{};

	void worker_loop(std::stop_token st) noexcept {
		while (!st.stop_requested() && running_.load(std::memory_order_acquire)) {
			PendingRequest req{};
			{
				std::unique_lock<std::mutex> lock(mutex_);
				cv_.wait(lock, [&]() {
					return st.stop_requested() || !running_.load(std::memory_order_acquire) || pending_.valid;
				});
				if (st.stop_requested() || !running_.load(std::memory_order_acquire)) {
					break;
				}
				req = std::move(pending_);
				pending_.valid = false;
			}
			if (!req.evaluator) {
				continue;
			}
			try {
				Result res = req.evaluator(req.query, active_generation_, req.generation);
				if (active_generation_.load(std::memory_order_acquire) == req.generation) {
					std::lock_guard<std::mutex> lock(mutex_);
					latest_result_ = std::move(res);
					latest_result_generation_ = req.generation;
				}
			} catch (...) {
			}
		}
	}

public:
	AsyncGeodesicProbe() {
		worker_ = std::jthread([this](std::stop_token st) {
			worker_loop(st);
		});
	}

	~AsyncGeodesicProbe() noexcept {
		running_.store(false, std::memory_order_release);
		active_generation_.fetch_add(1U, std::memory_order_release);
		cv_.notify_all();
		worker_.request_stop();
		if (worker_.joinable()) {
			worker_.join();
		}
	}

	AsyncGeodesicProbe(const AsyncGeodesicProbe&) = delete;
	AsyncGeodesicProbe& operator=(const AsyncGeodesicProbe&) = delete;

	uint64_t submit(Query query, Evaluator evaluator) {
		const uint64_t gen = active_generation_.fetch_add(1U, std::memory_order_acq_rel) + 1U;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			pending_.query = std::move(query);
			pending_.evaluator = std::move(evaluator);
			pending_.generation = gen;
			pending_.valid = true;
		}
		cv_.notify_one();
		return gen;
	}

	Result evaluate_sync(const Query& query, const Evaluator& evaluator) {
		const uint64_t gen = active_generation_.fetch_add(1U, std::memory_order_acq_rel) + 1U;
		Result res = evaluator(query, active_generation_, gen);
		{
			std::lock_guard<std::mutex> lock(mutex_);
			pending_.valid = false;
			latest_result_ = res;
			latest_result_generation_ = gen;
		}
		return res;
	}

	[[nodiscard]] std::optional<Result> latest() const {
		std::lock_guard<std::mutex> lock(mutex_);
		return latest_result_;
	}

	[[nodiscard]] uint64_t latest_generation() const noexcept {
		std::lock_guard<std::mutex> lock(mutex_);
		return latest_result_generation_;
	}

	[[nodiscard]] bool is_stale(uint64_t generation) const noexcept {
		return active_generation_.load(std::memory_order_acquire) != generation;
	}
};

}
