#pragma once

#include "relativistic/distributed/cluster_config.hpp"
#include "relativistic/distributed/cluster_orchestrator.hpp"
#include "relativistic/distributed/cluster_telemetry.hpp"
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Relativistic::Distributed {

enum class ClusterServiceState : uint8_t {
	Stopped = 0,
	Starting = 1,
	Operational = 2,
	Stopping = 3,
	Failed = 4
};

struct ClusterStatus {
	bool configured{false};
	bool operational{false};
	ClusterServiceState service_state{ClusterServiceState::Stopped};
	std::string state_message{};
	std::string error{};
	std::vector<NodeSnapshot> nodes{};
	std::vector<DiscoveredPeer> discovered{};
	ClusterFrameTelemetry last_frame{};
	SchedulerStatistics scheduler{};
};

class ClusterMasterService {
public:
	using AttachHandler = std::function<void(ClusterOrchestrator&)>;
	using DetachHandler = std::function<void()>;
	using PingHandler = std::function<bool(uint32_t)>;

private:
	AttachHandler attach_{};
	DetachHandler detach_{};
	mutable std::mutex mutex_{};
	std::unique_ptr<ClusterOrchestrator> orchestrator_{};
	ClusterConfiguration configuration_{};
	std::string last_error_{};
	std::string state_message_{};
	std::atomic<ClusterServiceState> service_state_{ClusterServiceState::Stopped};
	std::jthread lifecycle_thread_{};

	void stop_unlocked() noexcept;
	void join_lifecycle_thread() noexcept;

public:
	ClusterMasterService(AttachHandler attach, DetachHandler detach);
	~ClusterMasterService();

	ClusterMasterService(const ClusterMasterService&) = delete;
	ClusterMasterService& operator=(const ClusterMasterService&) = delete;

	[[nodiscard]] static std::filesystem::path configuration_path();

	bool start() noexcept;
	void stop() noexcept;
	bool restart() noexcept;
	void start_async() noexcept;
	void stop_async() noexcept;
	void restart_async() noexcept;
	[[nodiscard]] ClusterServiceState service_state() const noexcept;
	bool ping_node(uint32_t node_id) noexcept;

	[[nodiscard]] bool is_operational() const noexcept;
	[[nodiscard]] std::string last_error() const;
	[[nodiscard]] ClusterConfiguration configuration() const;
	[[nodiscard]] ClusterStatus status() const;
};

}
