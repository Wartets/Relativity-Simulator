#pragma once

#include "relativistic/distributed/worker_options.hpp"
#include "relativistic/distributed/worker_service.hpp"
#include "relativistic/ui/utils/multi_row_tab_bar.hpp"
#include <array>
#include <atomic>
#include <chrono>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct GLFWwindow;

namespace Relativistic::Distributed {

class WorkerWindow {
private:
	WorkerOptions options_;
	std::string token_hex_{};
	std::string master_host_buf_{};
	int master_port_buf_{kDefaultClusterPort};
	int listen_port_buf_{kDefaultWorkerPort};
	int discovery_port_buf_{kDefaultDiscoveryPort};
	int thread_count_buf_{0};
	int backend_index_{0};
	int vulkan_device_buf_{-1};
	float weight_buf_{0.0f};
	bool auto_start_{false};

	std::unique_ptr<ClusterWorkerService> service_{};
	std::jthread service_thread_{};
	std::atomic<bool> service_stop_flag_{false};
	std::atomic<bool> service_starting_{false};
	std::atomic<bool> service_ready_{false};
	std::mutex service_state_mutex_{};
	std::string status_message_{};
	std::string last_error_{};
	std::deque<std::string> logs_{};
	std::mutex log_mutex_{};
	std::vector<std::string> local_ips_{};
	UI::MultiRowTabBar tab_bar_{};
	int active_tab_{0};
	int log_severity_filter_{0};
	std::string command_input_{};
	std::string command_output_{};
	std::string last_snapshot_folder_{};

	static constexpr size_t kHistoryCapacity = 120;
	std::array<float, kHistoryCapacity> history_tiles_per_sec_{};
	std::array<float, kHistoryCapacity> history_mbps_tx_{};
	std::array<float, kHistoryCapacity> history_mbps_rx_{};
	std::array<float, kHistoryCapacity> history_tile_ms_{};
	size_t history_count_{0};
	uint64_t prev_tiles_completed_{0};
	uint64_t prev_bytes_sent_{0};
	uint64_t prev_bytes_received_{0};
	std::chrono::steady_clock::time_point last_sample_time_{};

	void add_log(const std::string& entry);
	void sample_telemetry();
	void execute_console_command(const std::string& command, GLFWwindow* window);
	void load_persisted_worker_settings();
	void save_persisted_worker_settings() const;
	void import_from_cluster_config();
	bool apply_ui_to_options(std::string& error);
	void start_worker();
	void stop_worker();
	void render_connection_tab();
	void render_hardware_tab();
	void render_performance_tab();
	void render_diagnostics_tab(GLFWwindow* window);
	void render_contents(GLFWwindow* window);

public:
	explicit WorkerWindow(const WorkerOptions& initial_options);
	~WorkerWindow();

	WorkerWindow(const WorkerWindow&) = delete;
	WorkerWindow& operator=(const WorkerWindow&) = delete;

	[[nodiscard]] int run(const std::atomic<bool>* global_stop = nullptr);
};

}
