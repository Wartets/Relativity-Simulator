#pragma once

#include "relativistic/distributed/discovery_service.hpp"
#include "relativistic/distributed/worker_options.hpp"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Relativistic::Distributed {

struct WorkerStatistics {
	uint64_t sessions_accepted{0};
	uint64_t tiles_received{0};
	uint64_t tiles_completed{0};
	uint64_t tiles_cancelled{0};
	uint64_t tiles_rejected{0};
	uint64_t tiles_expired{0};
	uint64_t tiles_on_gpu{0};
	uint64_t tiles_on_cpu{0};
	uint64_t packets_rejected{0};
	uint64_t catalogs_received{0};
	uint64_t nbody_tasks_completed{0};
	uint64_t montecarlo_tasks_completed{0};
	uint64_t bytes_sent{0};
	uint64_t bytes_received{0};
	uint64_t uptime_seconds{0};
	double avg_tile_execution_ms{0.0};
	double last_tile_execution_ms{0.0};
};

struct WorkerStartupProgress {
	bool active{false};
	float fraction{0.0f};
	double elapsed_seconds{0.0};
	std::string stage{};
	std::string detail{};
};

struct WorkerSessionInfo {
	uint32_t peer_id{kInvalidPeerId};
	std::string address{};
	bool initiated{false};
	bool established{false};
	uint32_t in_flight{0};
	uint32_t round_trip_ms{0};
	double packet_loss_fraction{0.0};
	uint32_t packets_sent{0};
	uint32_t packets_lost{0};
};

class ClusterWorkerService {
private:
	struct Impl;
	std::unique_ptr<Impl> impl_;

public:
	explicit ClusterWorkerService(const WorkerOptions& options);
	~ClusterWorkerService();

	ClusterWorkerService(const ClusterWorkerService&) = delete;
	ClusterWorkerService& operator=(const ClusterWorkerService&) = delete;
	ClusterWorkerService(ClusterWorkerService&&) = delete;
	ClusterWorkerService& operator=(ClusterWorkerService&&) = delete;

	void bind_stop_flag(const std::atomic<bool>* flag) noexcept;

	[[nodiscard]] bool start();

	void run();

	void request_stop() noexcept;

	[[nodiscard]] bool is_running() const noexcept;

	[[nodiscard]] uint16_t bound_listen_port() const noexcept;

	[[nodiscard]] bool gpu_available() const noexcept;

	[[nodiscard]] std::string gpu_description() const;

	[[nodiscard]] size_t active_session_count() const noexcept;

	[[nodiscard]] std::vector<DiscoveredPeer> discovered_masters() const;

	[[nodiscard]] std::vector<WorkerSessionInfo> active_sessions_info() const;

	[[nodiscard]] uint32_t abi_signature() const noexcept;

	[[nodiscard]] double performance_weight() const noexcept;

	[[nodiscard]] size_t thread_count() const noexcept;

	void trigger_discovery_announce() noexcept;

	bool connect_to_master(const std::string& host, uint16_t port);

	[[nodiscard]] WorkerStatistics statistics() const noexcept;

	[[nodiscard]] std::string last_error() const;

	[[nodiscard]] WorkerStartupProgress startup_progress() const;
};

}
