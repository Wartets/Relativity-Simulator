#include "relativistic/distributed/worker_window.hpp"
#include "relativistic/core/diagnostics/crash_reporter.hpp"
#include "relativistic/startup/machine_resource_coordinator.hpp"
#include "relativistic/startup/window_icon.hpp"
#include "relativistic/core/diagnostics/diagnostics_registry.hpp"
#include "relativistic/core/diagnostics/diagnostics_session.hpp"
#include "relativistic/core/engine_log.hpp"
#include "relativistic/distributed/cluster_config.hpp"
#include "relativistic/distributed/cluster_node.hpp"
#include "relativistic/distributed/network_utils.hpp"
#include "relativistic/ui/utils/panel_text_helpers.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <implot.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string_view>

namespace Relativistic::Distributed {

namespace {

[[nodiscard]] std::string encode_hex(const std::array<uint8_t, 32>& bytes) {
	static constexpr char digits[] = "0123456789abcdef";
	std::string out;
	out.reserve(64);
	for (const uint8_t b : bytes) {
		out.push_back(digits[b >> 4U]);
		out.push_back(digits[b & 0x0FU]);
	}
	return out;
}

[[nodiscard]] bool decode_hex(std::string_view text, std::array<uint8_t, 32>& out) noexcept {
	if (text.size() != 64U) {
		return false;
	}
	auto nibble = [](char c) noexcept -> int {
		if (c >= '0' && c <= '9') return c - '0';
		if (c >= 'a' && c <= 'f') return c - 'a' + 10;
		if (c >= 'A' && c <= 'F') return c - 'A' + 10;
		return -1;
	};
	std::array<uint8_t, 32> parsed{};
	for (size_t i = 0; i < 32U; ++i) {
		const int hi = nibble(text[2U * i]);
		const int lo = nibble(text[2U * i + 1U]);
		if (hi < 0 || lo < 0) {
			return false;
		}
		parsed[i] = static_cast<uint8_t>((hi << 4) | lo);
	}
	out = parsed;
	return true;
}

[[nodiscard]] std::string generate_random_hex_token() {
	std::random_device rd;
	static constexpr char digits[] = "0123456789abcdef";
	std::string out;
	out.reserve(64);
	for (size_t i = 0; i < 32U; ++i) {
		const auto v = static_cast<uint8_t>(rd() & 0xFFU);
		out.push_back(digits[v >> 4U]);
		out.push_back(digits[v & 0x0FU]);
	}
	return out;
}

bool edit_string(const char* label, std::string& value) {
	char buf[256];
	std::snprintf(buf, sizeof(buf), "%s", value.c_str());
	if (ImGui::InputText(label, buf, sizeof(buf))) {
		value = buf;
		return true;
	}
	return false;
}

[[nodiscard]] std::string format_bytes(uint64_t bytes) {
	char buf[64];
	if (bytes >= 1024ULL * 1024ULL * 1024ULL) {
		std::snprintf(buf, sizeof(buf), "%.2f GiB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
	} else if (bytes >= 1024ULL * 1024ULL) {
		std::snprintf(buf, sizeof(buf), "%.2f MiB", static_cast<double>(bytes) / (1024.0 * 1024.0));
	} else if (bytes >= 1024ULL) {
		std::snprintf(buf, sizeof(buf), "%.1f KiB", static_cast<double>(bytes) / 1024.0);
	} else {
		std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
	}
	return std::string(buf);
}

[[nodiscard]] std::string format_duration(uint64_t seconds) {
	const uint64_t hrs = seconds / 3600ULL;
	const uint64_t mins = (seconds % 3600ULL) / 60ULL;
	const uint64_t secs = seconds % 60ULL;
	char buf[48];
	std::snprintf(buf, sizeof(buf), "%02llu:%02llu:%02llu", static_cast<unsigned long long>(hrs), static_cast<unsigned long long>(mins), static_cast<unsigned long long>(secs));
	return std::string(buf);
}

}

WorkerWindow::WorkerWindow(const WorkerOptions& initial_options)
	: options_(initial_options) {
	load_persisted_worker_settings();
	if (options_.has_auth_token) {
		token_hex_ = encode_hex(options_.auth_token);
	}
	master_host_buf_ = options_.master_host;
	master_port_buf_ = static_cast<int>(options_.master_port);
	listen_port_buf_ = static_cast<int>(options_.listen_port);
	discovery_port_buf_ = static_cast<int>(options_.discovery_port);
	thread_count_buf_ = static_cast<int>(options_.thread_count);
	backend_index_ = static_cast<int>(options_.backend);
	vulkan_device_buf_ = options_.vulkan_device;
	weight_buf_ = static_cast<float>(options_.performance_weight);
	local_ips_ = enumerate_local_ipv4_addresses();
	last_sample_time_ = std::chrono::steady_clock::now();

	auto& cfg = tab_bar_.config();
	cfg.layout_mode = UI::MultiRowLayoutMode::FixedRows;
	cfg.fit_mode = UI::MultiRowLabelFitMode::SmartAdaptive;
	cfg.justify_rows = true;
	cfg.allow_reorder = false;

	tab_bar_.add_tab(0, 0, "Connection & Discovery", "Conn.", "Cluster mesh identity, authentication token, network endpoints, LAN discovery, and active master sessions.");
	tab_bar_.add_tab(0, 1, "Hardware & Compute", "Hardware", "Execution backend policy (GPU/CPU), Vulkan device selection, worker threads, and local ABI capabilities.");
	tab_bar_.add_tab(0, 2, "Performance & Transfers", "Perf & IO", "Real-time tile throughput, GPU/CPU workload balance, file/catalog transfers, and network bandwidth plots.");
	tab_bar_.add_tab(0, 3, "Diagnostics & Console", "Diag.", "Live session logs, crash & watchdog diagnostics, snapshot capture, and interactive worker command prompt.");
}

WorkerWindow::~WorkerWindow() {
	stop_worker();
}

void WorkerWindow::add_log(const std::string& entry) {
	std::lock_guard<std::mutex> lock(log_mutex_);
	if (logs_.size() >= 400U) {
		logs_.pop_front();
	}
	logs_.push_back(entry);
}

void WorkerWindow::sample_telemetry() {
	const auto now = std::chrono::steady_clock::now();
	const double dt = std::chrono::duration<double>(now - last_sample_time_).count();
	if (dt < 0.25) {
		return;
	}
	last_sample_time_ = now;
	if (service_ == nullptr || !service_->is_running()) {
		return;
	}

	const WorkerStatistics stats = service_->statistics();
	const uint64_t d_tiles = (stats.tiles_completed >= prev_tiles_completed_) ? (stats.tiles_completed - prev_tiles_completed_) : 0ULL;
	const uint64_t d_tx = (stats.bytes_sent >= prev_bytes_sent_) ? (stats.bytes_sent - prev_bytes_sent_) : 0ULL;
	const uint64_t d_rx = (stats.bytes_received >= prev_bytes_received_) ? (stats.bytes_received - prev_bytes_received_) : 0ULL;
	prev_tiles_completed_ = stats.tiles_completed;
	prev_bytes_sent_ = stats.bytes_sent;
	prev_bytes_received_ = stats.bytes_received;

	const float tps = static_cast<float>(static_cast<double>(d_tiles) / dt);
	const float mbps_tx = static_cast<float>((static_cast<double>(d_tx) * 8.0 / dt) / 1.0e6);
	const float mbps_rx = static_cast<float>((static_cast<double>(d_rx) * 8.0 / dt) / 1.0e6);
	const float tile_ms = static_cast<float>(stats.last_tile_execution_ms);

	if (history_count_ < kHistoryCapacity) {
		history_tiles_per_sec_[history_count_] = tps;
		history_mbps_tx_[history_count_] = mbps_tx;
		history_mbps_rx_[history_count_] = mbps_rx;
		history_tile_ms_[history_count_] = tile_ms;
		++history_count_;
	} else {
		for (size_t i = 1; i < kHistoryCapacity; ++i) {
			history_tiles_per_sec_[i - 1] = history_tiles_per_sec_[i];
			history_mbps_tx_[i - 1] = history_mbps_tx_[i];
			history_mbps_rx_[i - 1] = history_mbps_rx_[i];
			history_tile_ms_[i - 1] = history_tile_ms_[i];
		}
		history_tiles_per_sec_[kHistoryCapacity - 1] = tps;
		history_mbps_tx_[kHistoryCapacity - 1] = mbps_tx;
		history_mbps_rx_[kHistoryCapacity - 1] = mbps_rx;
		history_tile_ms_[kHistoryCapacity - 1] = tile_ms;
	}
}

void WorkerWindow::execute_console_command(const std::string& command, GLFWwindow* window) {
	std::istringstream iss(command);
	std::string verb;
	iss >> verb;
	std::transform(verb.begin(), verb.end(), verb.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	if (verb.empty()) {
		return;
	}
	Core::Diagnostics::record_command("worker-ui> " + command);

	if (verb == "help" || verb == "?") {
		command_output_ = "Commands: help, status, peers, connect <host> <port>, announce, start, stop, restart, snapshot, journal, clear, exit";
	} else if (verb == "start") {
		start_worker();
		command_output_ = last_error_.empty() ? "Worker start requested." : ("Start failed: " + last_error_);
	} else if (verb == "stop") {
		stop_worker();
		command_output_ = "Worker stopped.";
	} else if (verb == "restart") {
		start_worker();
		command_output_ = last_error_.empty() ? "Worker restarted." : ("Restart failed: " + last_error_);
	} else if (verb == "status") {
		if (service_ != nullptr && service_->is_running()) {
			const WorkerStatistics s = service_->statistics();
			command_output_ = "Running | Port: " + std::to_string(service_->bound_listen_port())
				+ " | Sessions: " + std::to_string(service_->active_session_count())
				+ " | Tiles: " + std::to_string(s.tiles_completed) + " (GPU: " + std::to_string(s.tiles_on_gpu) + ", CPU: " + std::to_string(s.tiles_on_cpu) + ")"
				+ " | TX: " + format_bytes(s.bytes_sent) + " | RX: " + format_bytes(s.bytes_received);
		} else {
			command_output_ = "Worker is stopped.";
		}
	} else if (verb == "peers" || verb == "masters") {
		if (service_ == nullptr || !service_->is_running()) {
			command_output_ = "Worker is not running.";
		} else {
			const auto masters = service_->discovered_masters();
			if (masters.empty()) {
				command_output_ = "No masters discovered on LAN.";
			} else {
				std::string list = "Discovered masters: ";
				for (size_t i = 0; i < masters.size(); ++i) {
					if (i > 0) list += "; ";
					list += masters[i].name + " (" + masters[i].address + ":" + std::to_string(masters[i].service_port) + ")";
				}
				command_output_ = list;
			}
		}
	} else if (verb == "connect") {
		std::string host;
		uint16_t port = kDefaultClusterPort;
		if (!(iss >> host)) {
			command_output_ = "Usage: connect <host> [port]";
		} else {
			int p = static_cast<int>(kDefaultClusterPort);
			if (iss >> p) {
				port = static_cast<uint16_t>(std::clamp(p, 1, 65535));
			}
			master_host_buf_ = host;
			master_port_buf_ = static_cast<int>(port);
			if (service_ != nullptr && service_->is_running()) {
				service_->connect_to_master(host, port);
				command_output_ = "Connecting to " + host + ":" + std::to_string(port);
			} else {
				command_output_ = "Master target set to " + host + ":" + std::to_string(port) + " (start worker to connect).";
			}
		}
	} else if (verb == "announce") {
		if (service_ != nullptr && service_->is_running()) {
			service_->trigger_discovery_announce();
			command_output_ = "Multicast/broadcast discovery beacon sent.";
		} else {
			command_output_ = "Worker is not running.";
		}
	} else if (verb == "snapshot") {
		last_snapshot_folder_ = Core::Diagnostics::CrashReporter::capture_snapshot("snapshot requested from worker UI");
		command_output_ = last_snapshot_folder_.empty() ? "Error: diagnostic snapshot could not be written." : ("Snapshot saved to: " + last_snapshot_folder_);
	} else if (verb == "journal") {
		command_output_ = "Warnings logged: " + std::to_string(Core::Diagnostics::g_registry.warning_counter.load(std::memory_order_relaxed))
			+ " | Errors logged: " + std::to_string(Core::Diagnostics::g_registry.error_counter.load(std::memory_order_relaxed));
	} else if (verb == "clear") {
		std::lock_guard<std::mutex> lock(log_mutex_);
		logs_.clear();
		command_output_ = "Activity log cleared.";
	} else if (verb == "exit" || verb == "quit") {
		glfwSetWindowShouldClose(window, GLFW_TRUE);
		command_output_ = "Exiting...";
	} else {
		command_output_ = "Unknown command '" + verb + "'. Type 'help' for available commands.";
	}
	add_log("> " + command);
	add_log(command_output_);
}

void WorkerWindow::load_persisted_worker_settings() {
	const std::filesystem::path cfg_path = std::filesystem::path("config") / "worker_node.cfg";
	std::ifstream in(cfg_path);
	if (!in.is_open()) {
		return;
	}
	std::string line;
	while (std::getline(in, line)) {
		const size_t eq = line.find('=');
		if (eq == std::string::npos) {
			continue;
		}
		const std::string key = line.substr(0, eq);
		const std::string val = line.substr(eq + 1U);
		if (key == "node_name" && options_.node_name.empty()) {
			options_.node_name = val;
		} else if (key == "cluster_name" && options_.cluster_name == "Relativistic_Alpha_Mesh" && !val.empty()) {
			options_.cluster_name = val;
		} else if (key == "master_host" && options_.master_host.empty()) {
			options_.master_host = val;
		} else if (key == "master_port" && options_.master_port == kDefaultClusterPort) {
			options_.master_port = static_cast<uint16_t>(std::clamp(std::strtol(val.c_str(), nullptr, 10), 1L, 65535L));
		} else if (key == "listen_port" && !options_.listen_port_explicit) {
			options_.listen_port = static_cast<uint16_t>(std::clamp(std::strtol(val.c_str(), nullptr, 10), 1024L, 65535L));
		} else if (key == "listen_enabled") {
			options_.listen_enabled = (val == "1" || val == "true");
		} else if (key == "discovery_enabled") {
			options_.discovery_enabled = (val == "1" || val == "true");
		} else if (key == "auto_connect_discovered") {
			options_.auto_connect_discovered = (val == "1" || val == "true");
		} else if (key == "backend") {
			options_.backend = static_cast<WorkerBackend>(std::clamp(std::strtol(val.c_str(), nullptr, 10), 0L, 2L));
		} else if (key == "threads" && options_.thread_count == 0U) {
			options_.thread_count = static_cast<size_t>(std::clamp(std::strtol(val.c_str(), nullptr, 10), 0L, 1024L));
		} else if (key == "vulkan_device" && options_.vulkan_device == -1) {
			options_.vulkan_device = static_cast<int>(std::clamp(std::strtol(val.c_str(), nullptr, 10), -1L, 63L));
		} else if (key == "auth_token" && !options_.has_auth_token && val.size() == 64U) {
			if (decode_hex(val, options_.auth_token)) {
				options_.has_auth_token = true;
			}
		} else if (key == "auto_start") {
			auto_start_ = (val == "1" || val == "true");
		}
	}
}

void WorkerWindow::save_persisted_worker_settings() const {
	std::error_code ec;
	const std::filesystem::path cfg_path = std::filesystem::path("config") / "worker_node.cfg";
	std::filesystem::create_directories(cfg_path.parent_path(), ec);
	std::ofstream out(cfg_path);
	if (!out.is_open()) {
		return;
	}
	out << "node_name=" << options_.node_name << "\n"
	    << "cluster_name=" << options_.cluster_name << "\n"
	    << "master_host=" << master_host_buf_ << "\n"
	    << "master_port=" << master_port_buf_ << "\n"
	    << "listen_port=" << listen_port_buf_ << "\n"
	    << "listen_enabled=" << (options_.listen_enabled ? 1 : 0) << "\n"
	    << "discovery_enabled=" << (options_.discovery_enabled ? 1 : 0) << "\n"
	    << "auto_connect_discovered=" << (options_.auto_connect_discovered ? 1 : 0) << "\n"
	    << "backend=" << backend_index_ << "\n"
	    << "threads=" << thread_count_buf_ << "\n"
	    << "vulkan_device=" << vulkan_device_buf_ << "\n"
	    << "auth_token=" << token_hex_ << "\n"
	    << "auto_start=" << (auto_start_ ? 1 : 0) << "\n";
}

void WorkerWindow::import_from_cluster_config() {
	ClusterConfiguration cfg{};
	const std::filesystem::path path = std::filesystem::path("config") / "distributed_cluster.cfg";
	if (!cfg.load_from_file(path.string())) {
		last_error_ = "Could not open " + path.string() + ". Make sure the main RelativisticEngine app has saved a cluster configuration, or paste the 64-character token manually.";
		add_log("[WARN] " + last_error_);
		return;
	}
	options_.cluster_name = cfg.cluster.cluster_name;
	options_.discovery_group = cfg.cluster.discovery_multicast_group;
	discovery_port_buf_ = static_cast<int>(cfg.cluster.discovery_multicast_port);
	master_port_buf_ = static_cast<int>(cfg.cluster.listen_port);
	options_.allow_unauthenticated_lan = cfg.security.allow_unauthenticated_lan;
	if (cfg.security.has_shared_token) {
		options_.auth_token = cfg.security.cluster_shared_token;
		options_.has_auth_token = true;
		token_hex_ = cfg.security.cluster_shared_token_hex;
	}
	last_error_.clear();
	status_message_ = "Imported mesh '" + options_.cluster_name + "' and token from " + path.string();
	add_log(status_message_);
}

bool WorkerWindow::apply_ui_to_options(std::string& error) {
	options_.master_host = master_host_buf_;
	options_.master_port = static_cast<uint16_t>(std::clamp(master_port_buf_, 1, 65535));
	options_.listen_port = static_cast<uint16_t>(std::clamp(listen_port_buf_, 1024, 65535));
	options_.discovery_port = static_cast<uint16_t>(std::clamp(discovery_port_buf_, 1024, 65535));
	options_.thread_count = static_cast<size_t>(std::clamp(thread_count_buf_, 0, 1024));
	options_.backend = static_cast<WorkerBackend>(std::clamp(backend_index_, 0, 2));
	options_.vulkan_device = std::clamp(vulkan_device_buf_, -1, 63);
	options_.performance_weight = std::max(0.0, static_cast<double>(weight_buf_));

	if (!token_hex_.empty()) {
		if (!decode_hex(token_hex_, options_.auth_token)) {
			error = "Cluster token must be exactly 64 hexadecimal characters.";
			return false;
		}
		options_.has_auth_token = true;
	} else {
		options_.auth_token.fill(0U);
		options_.has_auth_token = false;
		if (!options_.allow_unauthenticated_lan) {
			error = "No cluster token configured. Import from master config, paste the 64-hex token from the master, or enable Unauthenticated LAN.";
			return false;
		}
	}
	if (!options_.listen_enabled && !options_.has_master() && !options_.discovery_enabled) {
		error = "Enable inbound listening, multicast discovery, or specify a master host address.";
		return false;
	}
	return true;
}

void WorkerWindow::start_worker() {
	stop_worker();
	{
		std::lock_guard<std::mutex> lock(service_state_mutex_);
		last_error_.clear();
	}
	std::string validation_error;
	if (!apply_ui_to_options(validation_error)) {
		{
			std::lock_guard<std::mutex> lock(service_state_mutex_);
			last_error_ = validation_error;
		}
		add_log("[ERROR] Start failed: " + validation_error);
		return;
	}
	save_persisted_worker_settings();

	history_count_ = 0;
	prev_tiles_completed_ = 0;
	prev_bytes_sent_ = 0;
	prev_bytes_received_ = 0;
	last_sample_time_ = std::chrono::steady_clock::now();

	service_stop_flag_.store(false, std::memory_order_release);
	service_ready_.store(false, std::memory_order_release);
	service_starting_.store(true, std::memory_order_release);
	{
		std::lock_guard<std::mutex> lock(service_state_mutex_);
		status_message_ = "Initializing Vulkan GPU and network transport...";
	}

	auto instance = std::make_unique<ClusterWorkerService>(options_);
	instance->bind_stop_flag(&service_stop_flag_);
	service_ = std::move(instance);
	service_thread_ = std::jthread([this, srv = service_.get()](std::stop_token) {
		if (!srv->start()) {
			const std::string err = srv->last_error();
			{
				std::lock_guard<std::mutex> lock(service_state_mutex_);
				last_error_ = err;
				status_message_.clear();
			}
			add_log("[ERROR] Worker start failed: " + err);
			service_starting_.store(false, std::memory_order_release);
			return;
		}
		const uint16_t bound = srv->bound_listen_port();
		const std::string gpu_desc = srv->gpu_description();
		const std::string msg = "Worker operational (GPU: " + gpu_desc + (bound != 0U ? (", port " + std::to_string(bound)) : std::string(", outbound only")) + ")";
		{
			std::lock_guard<std::mutex> lock(service_state_mutex_);
			status_message_ = msg;
		}
		add_log(msg);
		service_ready_.store(true, std::memory_order_release);
		service_starting_.store(false, std::memory_order_release);
		srv->run();
	});
}

void WorkerWindow::stop_worker() {
	if (service_ != nullptr || service_thread_.joinable()) {
		const bool was_starting = service_starting_.load(std::memory_order_acquire);
		service_stop_flag_.store(true, std::memory_order_release);
		if (service_ != nullptr) {
			service_->request_stop();
		}
		if (service_thread_.joinable()) {
			if (was_starting) {
				for (int attempt = 0; attempt < 30 && service_starting_.load(std::memory_order_acquire); ++attempt) {
					std::this_thread::sleep_for(std::chrono::milliseconds(10));
				}
				if (service_starting_.load(std::memory_order_acquire)) {
					service_thread_.detach();
					static_cast<void>(service_.release());
					service_ready_.store(false, std::memory_order_release);
					service_starting_.store(false, std::memory_order_release);
					return;
				}
			}
			service_thread_.join();
		}
		service_.reset();
		service_ready_.store(false, std::memory_order_release);
		service_starting_.store(false, std::memory_order_release);
		{
			std::lock_guard<std::mutex> lock(service_state_mutex_);
			status_message_ = "Worker stopped.";
		}
		add_log("Worker stopped.");
	}
}

void WorkerWindow::render_connection_tab() {
	const bool starting = service_starting_.load(std::memory_order_acquire);
	const bool running = service_ready_.load(std::memory_order_acquire) && (service_ != nullptr && service_->is_running());

	ImGui::BeginDisabled(running || starting);
	UI::render_group_title("Cluster Identity & Mesh", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
	edit_string("Node Name", options_.node_name);
	UI::render_setting_tooltip("Human-readable worker name announced to the cluster master.");
	edit_string("Cluster Mesh Name", options_.cluster_name);
	UI::render_setting_tooltip("Logical cluster namespace. Must match the master's Cluster Mesh Name for automatic discovery.");

	UI::render_group_title("Authentication & Security", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
	edit_string("Cluster Token (64 Hex)", token_hex_);
	UI::render_setting_tooltip("256-bit pre-shared key (64 hex chars) used with X25519 + ChaCha20-Poly1305 AEAD. Copy this from the master's Cluster & Distribution panel.");

	if (token_hex_.empty() && !options_.allow_unauthenticated_lan) {
		std::error_code cfg_ec;
		if (std::filesystem::exists("config/distributed_cluster.cfg", cfg_ec)) {
			UI::render_caution_text("Master configuration detected on disk. Click 'Import From Master Config' below to load the token.");
		} else {
			UI::render_caution_text("No cluster token entered. Click 'Import From Master Config' on the same machine, or 'Paste Token' from the master.");
		}
	} else if (!token_hex_.empty() && token_hex_.size() != 64U) {
		ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "Token must be exactly 64 hex characters (%zu entered).", token_hex_.size());
	} else if (options_.allow_unauthenticated_lan && !token_hex_.empty()) {
		UI::render_caution_text("Unauthenticated LAN is enabled, but a token is also set; the master must use the exact same token (or clear the token on both sides).");
	}

	if (ImGui::Button("Import From Master Config", ImVec2(210.0f, 24.0f))) {
		import_from_cluster_config();
	}
	UI::render_setting_tooltip("Reads config/distributed_cluster.cfg to import the mesh name, discovery port, and shared token.");
	ImGui::SameLine();
	if (ImGui::Button("Paste Token", ImVec2(110.0f, 24.0f))) {
		if (const char* clip = ImGui::GetClipboardText()) {
			token_hex_ = clip;
		}
	}
	UI::render_setting_tooltip("Pastes a 64-character hex token from the system clipboard.");
	ImGui::SameLine();
	if (ImGui::Button("Generate Token", ImVec2(120.0f, 24.0f))) {
		token_hex_ = generate_random_hex_token();
	}
	UI::render_setting_tooltip("Generates a random 256-bit token (must also be copied to the master).");

	ImGui::Checkbox("Allow Unauthenticated LAN", &options_.allow_unauthenticated_lan);
	UI::render_setting_tooltip("Permits connecting on isolated laboratory networks without a shared token.");

	UI::render_group_title("Network Endpoints & LAN Discovery", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
	ImGui::Checkbox("Accept Inbound Connections From Master", &options_.listen_enabled);
	UI::render_setting_tooltip("Opens a UDP listen port so masters can initiate connections directly to this worker.");
	ImGui::BeginDisabled(!options_.listen_enabled);
	edit_string("Listen Interface", options_.listen_interface);
	UI::render_setting_tooltip("IPv4 address to bind (0.0.0.0 binds all local network adapters).");
	ImGui::InputInt("Listen Port", &listen_port_buf_);
	listen_port_buf_ = std::clamp(listen_port_buf_, 1024, 65535);
	UI::render_setting_tooltip("UDP port for incoming master connections (default 42426).");
	ImGui::EndDisabled();

	edit_string("Target Master Host (Optional)", master_host_buf_);
	UI::render_setting_tooltip("Optional explicit IP/hostname of the master node. Leave blank to discover masters automatically on the LAN.");
	ImGui::InputInt("Target Master Port", &master_port_buf_);
	master_port_buf_ = std::clamp(master_port_buf_, 1, 65535);
	UI::render_setting_tooltip("UDP port of the master node (default 42425).");

	ImGui::Checkbox("Enable Multicast + Broadcast LAN Discovery", &options_.discovery_enabled);
	UI::render_setting_tooltip("Announces this worker on all local IPv4 interfaces and listens for master beacons.");
	ImGui::BeginDisabled(!options_.discovery_enabled);
	edit_string("Discovery Multicast Group", options_.discovery_group);
	UI::render_setting_tooltip("Class D multicast group IP (default 239.255.77.88).");
	ImGui::InputInt("Discovery Port", &discovery_port_buf_);
	discovery_port_buf_ = std::clamp(discovery_port_buf_, 1024, 65535);
	UI::render_setting_tooltip("UDP port for LAN discovery beacons (default 42424).");
	ImGui::Checkbox("Auto-Connect To Compatible Discovered Masters", &options_.auto_connect_discovered);
	UI::render_setting_tooltip("Automatically connects to the first discovered master with a matching cluster name and ABI signature.");
	ImGui::EndDisabled();

	ImGui::Checkbox("Auto-Start Worker On Launch", &auto_start_);
	UI::render_setting_tooltip("Automatically starts the worker service whenever the application launches.");
	ImGui::EndDisabled();

	if (running) {
		UI::render_group_title("Active Master Sessions", ImVec4(0.5f, 0.9f, 0.6f, 1.0f));
		const auto sessions = service_->active_sessions_info();
		if (sessions.empty()) {
			UI::render_hint_text("No active master sessions yet. Waiting for inbound master connection or LAN discovery...");
		} else if (ImGui::BeginTable("##WorkerActiveSessions", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchProp)) {
			ImGui::TableSetupColumn("Peer ID");
			ImGui::TableSetupColumn("Remote Address");
			ImGui::TableSetupColumn("Direction");
			ImGui::TableSetupColumn("State");
			ImGui::TableSetupColumn("RTT");
			ImGui::TableSetupColumn("Loss %");
			ImGui::TableSetupColumn("In-Flight");
			ImGui::TableHeadersRow();
			for (const auto& s : sessions) {
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::Text("%u", s.peer_id);
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(s.address.empty() ? "-" : s.address.c_str());
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(s.initiated ? "Outbound" : "Inbound");
				ImGui::TableNextColumn();
				ImGui::TextColored(s.established ? ImVec4(0.25f, 0.90f, 0.40f, 1.0f) : ImVec4(1.0f, 0.65f, 0.2f, 1.0f), "%s", s.established ? "Authenticated" : "Handshaking");
				ImGui::TableNextColumn();
				ImGui::Text("%u ms", s.round_trip_ms);
				ImGui::TableNextColumn();
				ImGui::Text("%.1f%%", s.packet_loss_fraction * 100.0);
				ImGui::TableNextColumn();
				ImGui::Text("%u", s.in_flight);
			}
			ImGui::EndTable();
		}

		UI::render_group_title("Discovered Masters On LAN", ImVec4(0.5f, 0.9f, 0.6f, 1.0f));
		if (ImGui::SmallButton("Announce Now")) {
			service_->trigger_discovery_announce();
		}
		UI::render_setting_tooltip("Immediately broadcasts a discovery beacon across all local network interfaces.");
		const auto masters = service_->discovered_masters();
		const uint32_t local_abi = service_->abi_signature();
		const bool any_incompatible = std::any_of(masters.begin(), masters.end(), [local_abi](const DiscoveredPeer& p) {
			return p.abi_signature != local_abi;
		});
		if (any_incompatible) {
			ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.30f, 1.0f), "Incompatible master detected (ABI mismatch). Please update cluster_worker or RelativisticEngine to matching versions.");
		}
		if (masters.empty()) {
			UI::render_hint_text("No master beacons detected yet. Ensure the master has Cluster Enabled, matching Cluster Mesh Name, matching 64-char Cluster Token, and UDP ports allowed in the firewall.");
		} else if (ImGui::BeginTable("##WorkerDiscoveredMasters", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchProp)) {
			ImGui::TableSetupColumn("Name");
			ImGui::TableSetupColumn("Address");
			ImGui::TableSetupColumn("Port");
			ImGui::TableSetupColumn("Version / ABI");
			ImGui::TableSetupColumn("Action");
			ImGui::TableHeadersRow();
			for (const auto& peer : masters) {
				const bool abi_ok = (peer.abi_signature == local_abi);
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(peer.name.c_str());
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(peer.address.c_str());
				ImGui::TableNextColumn();
				ImGui::Text("%u", static_cast<unsigned>(peer.service_port));
				ImGui::TableNextColumn();
				if (abi_ok) {
					ImGui::TextColored(ImVec4(0.25f, 0.90f, 0.40f, 1.0f), "Compatible%s%s", peer.engine_version.empty() ? "" : " v", peer.engine_version.c_str());
				} else {
					ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.25f, 1.0f), "Update Required (%s%s0x%08X)", peer.engine_version.empty() ? "" : ("v" + peer.engine_version + " / ").c_str(), "", peer.abi_signature);
				}
				ImGui::TableNextColumn();
				ImGui::BeginDisabled(!abi_ok);
				const std::string btn = "Connect##" + std::to_string(peer.instance_identifier);
				if (ImGui::SmallButton(btn.c_str())) {
					if (service_->connect_to_master(peer.address, peer.service_port)) {
						add_log("Connecting to master " + peer.address + ":" + std::to_string(peer.service_port));
					}
				}
				ImGui::EndDisabled();
			}
			ImGui::EndTable();
		}
	}

	if (ImGui::CollapsingHeader("Setup Guide & Troubleshooting")) {
		UI::render_group_title("1. Same-Machine Setup", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
		UI::render_hint_text("- Launch RelativisticEngine, open Master Simulation Controls -> Cluster & Distribution, and click 'Enable & Start Master'.");
		UI::render_hint_text("- Click 'Import From Master Config' above to load the mesh name, discovery port, and 64-character token automatically, then click 'Start Worker'.");
		UI::render_hint_text("- CPU thread budgets are automatically shared with RelativisticEngine and HeadlessExporter when running on the same host.");

		UI::render_group_title("2. Multi-Machine LAN / WAN Setup", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
		UI::render_hint_text("- On the master machine, click 'Copy Token' (or 'Copy Worker CLI') in the Cluster & Distribution panel.");
		UI::render_hint_text("- Paste the 64-character token on each remote worker and ensure Cluster Mesh Name matches exactly.");
		UI::render_hint_text("- On WAN or routed subnets where multicast is blocked, enter the master's IP in 'Target Master Host' and choose LZ4 Block compression on the master.");

		UI::render_group_title("3. Firewall & Network Ports", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
		UI::render_hint_text("- UDP 42424: Multicast (239.255.77.88) & broadcast LAN discovery.");
		UI::render_hint_text("- UDP 42425: Master ENet control & tile transport.");
		UI::render_hint_text("- UDP 42426+: Worker inbound listen port.");

		UI::render_group_title("4. Common Issues & Diagnostics", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
		UI::render_hint_text("- Slow first startup: Cold Vulkan SPIR-V driver compilation for FP64/DS tile shaders can take 10-40s once per driver version; subsequent starts use the driver PSO cache. Switch Execution Backend to CPU Only for instant startup.");
		UI::render_hint_text("- Handshake timeout / Authentication failed: Verify the 64-hex token and Cluster Mesh Name match on both sides and UDP ports are open.");
		UI::render_hint_text("- ABI / Version mismatch: Both RelativisticEngine and ClusterWorker must be from the same build version.");
	}
}

void WorkerWindow::render_hardware_tab() {
	const bool starting = service_starting_.load(std::memory_order_acquire);
	const bool running = service_ready_.load(std::memory_order_acquire) && (service_ != nullptr && service_->is_running());

	UI::render_group_title("Compute Execution Policy", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
	ImGui::BeginDisabled(running || starting);
	static constexpr const char* backends[] = {"Auto (GPU + CPU Overflow)", "GPU Only (Vulkan Compute)", "CPU Only (SIMD Thread Pool)"};
	ImGui::Combo("Execution Backend", &backend_index_, backends, 3);
	UI::render_setting_tooltip("Auto prioritizes Vulkan GPU compute for supported metrics and falls back to the CPU SIMD thread pool.");
	ImGui::InputInt("Vulkan Device Index (-1 = Auto)", &vulkan_device_buf_);
	vulkan_device_buf_ = std::clamp(vulkan_device_buf_, -1, 63);
	UI::render_setting_tooltip("Physical GPU index for Vulkan compute offload (-1 selects the highest-scoring device automatically).");
	ImGui::InputInt("Worker Threads (0 = Auto)", &thread_count_buf_);
	thread_count_buf_ = std::clamp(thread_count_buf_, 0, 1024);
	UI::render_setting_tooltip("CPU worker threads for tile rendering and N-Body/Monte Carlo tasks (0 uses all logical processors).");
	ImGui::InputFloat("Static Weight Override (0 = Auto)", &weight_buf_, 0.1f, 1.0f, "%.2f");
	weight_buf_ = std::max(weight_buf_, 0.0f);
	UI::render_setting_tooltip("Overrides the advertised relative performance weight used by the master's load balancer (0 = auto-detect).");
	ImGui::EndDisabled();

	UI::render_group_title("Local Hardware & Engine Capabilities", ImVec4(0.5f, 0.9f, 0.6f, 1.0f));
	if (running) {
		ImGui::Text("Active GPU Device:      %s", service_->gpu_description().c_str());
		ImGui::Text("Vulkan Compute Ready:   %s", service_->gpu_available() ? "Yes" : "No (CPU SIMD fallback)");
		ImGui::Text("Active Worker Threads:  %zu", service_->thread_count());
		ImGui::Text("Performance Weight:     %.2f", service_->performance_weight());
		ImGui::Text("Engine ABI Signature:   0x%08X", service_->abi_signature());
	} else {
		ImGui::Text("Logical CPU Threads:    %u", std::thread::hardware_concurrency());
		ImGui::Text("Engine ABI Signature:   0x%08X", local_engine_abi_signature());
		UI::render_hint_text("Start the worker to probe the Vulkan compute device and active throughput weight.");
	}

	UI::render_group_title("Shared Machine Resource Coordination", ImVec4(0.5f, 0.9f, 0.6f, 1.0f));
	const auto machine = Startup::MachineResourceCoordinator::query_summary(
		Startup::MachineAppRole::ClusterWorker,
		static_cast<size_t>(std::max(0, thread_count_buf_))
	);
	ImGui::Text("Active Local Instances: RelativisticEngine=%u | ClusterWorker=%u | HeadlessExporter=%u",
		machine.engine_instances, machine.worker_instances, machine.headless_instances);
	ImGui::Text("Recommended Thread Budget: %u / %u logical cores (%s)",
		machine.recommended_threads, machine.total_logical_cores,
		machine.gpu_shared ? "shared host mode" : "dedicated host mode");

	ImGui::Separator();
	ImGui::Text("Local IPv4 Interfaces (%zu):", local_ips_.size());
	for (const std::string& ip : local_ips_) {
		ImGui::BulletText("%s", ip.c_str());
	}
}

void WorkerWindow::render_performance_tab() {
	const bool running = service_ready_.load(std::memory_order_acquire) && (service_ != nullptr && service_->is_running());
	if (!running) {
		UI::render_caution_text("Start the worker service to collect live compute performance and network transfer statistics.");
		return;
	}

	const WorkerStatistics stats = service_->statistics();
	const auto sessions = service_->active_sessions_info();

	UI::render_group_title("Compute & File Transfer Summary", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
	if (ImGui::BeginTable("##WorkerPerfGrid", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
		ImGui::TableNextRow();
		ImGui::TableNextColumn(); ImGui::Text("Uptime: %s", format_duration(stats.uptime_seconds).c_str());
		ImGui::TableNextColumn(); ImGui::Text("Sessions Accepted: %llu", static_cast<unsigned long long>(stats.sessions_accepted));
		ImGui::TableNextColumn(); ImGui::Text("Mean Tile Time: %.2f ms", stats.avg_tile_execution_ms);
		ImGui::TableNextColumn(); ImGui::Text("Last Tile Time: %.2f ms", stats.last_tile_execution_ms);

		ImGui::TableNextRow();
		ImGui::TableNextColumn(); ImGui::Text("Tiles Completed: %llu", static_cast<unsigned long long>(stats.tiles_completed));
		ImGui::TableNextColumn(); ImGui::Text("GPU Tiles: %llu", static_cast<unsigned long long>(stats.tiles_on_gpu));
		ImGui::TableNextColumn(); ImGui::Text("CPU Tiles: %llu", static_cast<unsigned long long>(stats.tiles_on_cpu));
		ImGui::TableNextColumn(); ImGui::Text("Cancelled / Expired: %llu / %llu", static_cast<unsigned long long>(stats.tiles_cancelled), static_cast<unsigned long long>(stats.tiles_expired));

		ImGui::TableNextRow();
		ImGui::TableNextColumn(); ImGui::Text("Body Catalogs RX: %llu", static_cast<unsigned long long>(stats.catalogs_received));
		ImGui::TableNextColumn(); ImGui::Text("N-Body Tasks: %llu", static_cast<unsigned long long>(stats.nbody_tasks_completed));
		ImGui::TableNextColumn(); ImGui::Text("Monte Carlo Tasks: %llu", static_cast<unsigned long long>(stats.montecarlo_tasks_completed));
		ImGui::TableNextColumn(); ImGui::Text("Rejected (Tiles/Pkts): %llu / %llu", static_cast<unsigned long long>(stats.tiles_rejected), static_cast<unsigned long long>(stats.packets_rejected));

		ImGui::TableNextRow();
		ImGui::TableNextColumn(); ImGui::Text("Total Bytes Sent: %s", format_bytes(stats.bytes_sent).c_str());
		ImGui::TableNextColumn(); ImGui::Text("Total Bytes Recv: %s", format_bytes(stats.bytes_received).c_str());
		ImGui::TableNextColumn(); ImGui::Text("Active Masters: %zu", sessions.size());
		ImGui::TableNextColumn(); ImGui::Text("Listen Port: %u", static_cast<unsigned>(service_->bound_listen_port()));
		ImGui::EndTable();
	}

	const float gpu_frac = (stats.tiles_completed > 0ULL) ? static_cast<float>(static_cast<double>(stats.tiles_on_gpu) / static_cast<double>(stats.tiles_completed)) : 0.0f;
	char bar_label[64];
	std::snprintf(bar_label, sizeof(bar_label), "GPU Compute Share: %.1f%%", static_cast<double>(gpu_frac) * 100.0);
	ImGui::ProgressBar(gpu_frac, ImVec2(-1.0f, 20.0f), bar_label);

	if (history_count_ > 1U) {
		UI::render_group_title("Real-Time Telemetry Plots", ImVec4(0.5f, 0.9f, 0.6f, 1.0f));
		const int count = static_cast<int>(history_count_);
		if (ImPlot::BeginPlot("Tile Throughput (tiles/s) & Execution Time (ms)", ImVec2(-1.0f, 165.0f))) {
			ImPlot::SetupAxes("Sample", "Value", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
			ImPlot::PlotLine("Tiles/s", history_tiles_per_sec_.data(), count);
			ImPlot::PlotLine("Tile ms", history_tile_ms_.data(), count);
			ImPlot::EndPlot();
		}
		if (ImPlot::BeginPlot("Network Transfer Bandwidth (Mbps)", ImVec2(-1.0f, 165.0f))) {
			ImPlot::SetupAxes("Sample", "Mbps", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
			ImPlot::PlotLine("TX Mbps", history_mbps_tx_.data(), count);
			ImPlot::PlotLine("RX Mbps", history_mbps_rx_.data(), count);
			ImPlot::EndPlot();
		}
	}
}

void WorkerWindow::render_diagnostics_tab(GLFWwindow* window) {
	UI::render_group_title("Crash Protection & Diagnostics Session", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
	const auto& paths = Core::Diagnostics::DiagnosticsSession::paths();
	ImGui::Text("Session ID:     %s", paths.session_id.empty() ? "N/A" : paths.session_id.c_str());
	ImGui::Text("Session Log:    %s", paths.session_log_file.empty() ? "N/A" : paths.session_log_file.generic_string().c_str());
	ImGui::Text("Warnings: %llu | Errors: %llu | Crash Reports: %u",
		static_cast<unsigned long long>(Core::Diagnostics::g_registry.warning_counter.load(std::memory_order_relaxed)),
		static_cast<unsigned long long>(Core::Diagnostics::g_registry.error_counter.load(std::memory_order_relaxed)),
		Core::Diagnostics::CrashReporter::reports_written());

	if (ImGui::Button("Capture Diagnostic Snapshot", ImVec2(215.0f, 26.0f))) {
		last_snapshot_folder_ = Core::Diagnostics::CrashReporter::capture_snapshot("manual snapshot from worker UI");
		if (!last_snapshot_folder_.empty()) {
			add_log("Diagnostic snapshot saved to: " + last_snapshot_folder_);
		}
	}
	UI::render_setting_tooltip("Captures call stacks, system metrics, environment variables, and recent logs to a timestamped crash/snapshot folder.");
	ImGui::SameLine();
	if (ImGui::Button("Copy Log Path", ImVec2(120.0f, 26.0f)) && !paths.session_log_file.empty()) {
		ImGui::SetClipboardText(paths.session_log_file.generic_string().c_str());
	}
	UI::render_setting_tooltip("Copies the active session log file path to the clipboard.");
	ImGui::SameLine();
	if (ImGui::Button("Clear View", ImVec2(100.0f, 26.0f))) {
		std::lock_guard<std::mutex> lock(log_mutex_);
		logs_.clear();
	}

	if (!last_snapshot_folder_.empty()) {
		ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.6f, 1.0f), "Last Snapshot: %s", last_snapshot_folder_.c_str());
	}

	UI::render_group_title("Interactive Worker Command Prompt", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
	char cmd_buf[256];
	std::snprintf(cmd_buf, sizeof(cmd_buf), "%s", command_input_.c_str());
	ImGui::SetNextItemWidth(-95.0f);
	const bool enter_pressed = ImGui::InputText("##WorkerCommandInput", cmd_buf, sizeof(cmd_buf), ImGuiInputTextFlags_EnterReturnsTrue);
	command_input_ = cmd_buf;
	ImGui::SameLine();
	if ((ImGui::Button("Execute", ImVec2(85.0f, 0.0f)) || enter_pressed) && !command_input_.empty()) {
		const std::string cmd = command_input_;
		command_input_.clear();
		execute_console_command(cmd, window);
	}
	if (!command_output_.empty()) {
		ImGui::TextWrapped("%s", command_output_.c_str());
	}

	UI::render_group_title("Activity & Diagnostic Log", ImVec4(0.4f, 0.85f, 1.0f, 1.0f));
	static constexpr const char* kFilters[] = {"All", "Warnings & Errors", "Errors Only"};
	ImGui::SetNextItemWidth(160.0f);
	ImGui::Combo("Severity Filter", &log_severity_filter_, kFilters, 3);
	if (ImGui::BeginChild("##WorkerLogRegion", ImVec2(0.0f, 180.0f), ImGuiChildFlags_Borders)) {
		std::lock_guard<std::mutex> lock(log_mutex_);
		for (const std::string& entry : logs_) {
			const bool is_error = entry.find("[ERROR]") != std::string::npos || entry.find("[FATAL]") != std::string::npos;
			const bool is_warn = entry.find("[WARN]") != std::string::npos;
			if (log_severity_filter_ == 1 && !is_error && !is_warn) continue;
			if (log_severity_filter_ == 2 && !is_error) continue;
			if (is_error) {
				ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.35f, 1.0f), "%s", entry.c_str());
			} else if (is_warn) {
				ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.3f, 1.0f), "%s", entry.c_str());
			} else {
				ImGui::TextUnformatted(entry.c_str());
			}
		}
	}
	ImGui::EndChild();
}

void WorkerWindow::render_contents(GLFWwindow* window) {
	sample_telemetry();

	const ImGuiViewport* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(vp->WorkPos, ImGuiCond_Always);
	ImGui::SetNextWindowSize(vp->WorkSize, ImGuiCond_Always);
	const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings;

	if (ImGui::Begin("Relativistic Engine - Cluster Worker", nullptr, flags)) {
		const bool starting = service_starting_.load(std::memory_order_acquire);
		const bool running = service_ready_.load(std::memory_order_acquire) && (service_ != nullptr && service_->is_running());
		const size_t sessions = running ? service_->active_session_count() : 0U;

		std::string err_copy;
		std::string status_copy;
		{
			std::lock_guard<std::mutex> lock(service_state_mutex_);
			err_copy = last_error_;
			status_copy = status_message_;
		}

		ImVec4 badge_col = ImVec4(0.55f, 0.55f, 0.55f, 1.0f);
		const char* badge = "STOPPED";
		if (starting) {
			badge_col = ImVec4(0.35f, 0.78f, 1.0f, 1.0f);
			badge = "INITIALIZING...";
		} else if (running && sessions > 0U) {
			badge_col = ImVec4(0.20f, 0.90f, 0.40f, 1.0f);
			badge = "CONNECTED & COMPUTING";
		} else if (running) {
			badge_col = ImVec4(0.95f, 0.78f, 0.20f, 1.0f);
			badge = "LISTENING / SEARCHING";
		} else if (!err_copy.empty()) {
			badge_col = ImVec4(0.95f, 0.30f, 0.25f, 1.0f);
			badge = "ERROR";
		}

		ImGui::TextColored(badge_col, "[%s]", badge);
		ImGui::SameLine();
		if (starting) {
			ImGui::TextUnformatted("Initializing Vulkan GPU compute and network transport...");
		} else if (running) {
			const uint16_t bound = service_->bound_listen_port();
			ImGui::Text("Port: %s | GPU: %s | Sessions: %zu", bound != 0U ? std::to_string(bound).c_str() : "Outbound", service_->gpu_description().c_str(), sessions);
		} else {
			ImGui::Text("Ready to join a Relativistic Engine cluster");
		}

		if (starting) {
			if (ImGui::Button("Cancel Startup", ImVec2(140.0f, 28.0f))) {
				stop_worker();
			}
			UI::render_setting_tooltip("Cancels worker initialization and returns to idle state.");
		} else if (!running) {
			if (ImGui::Button("Start Worker", ImVec2(140.0f, 28.0f))) {
				start_worker();
			}
			UI::render_setting_tooltip("Validates configuration, opens network transport, and starts listening for tasks.");
		} else {
			if (ImGui::Button("Stop Worker", ImVec2(140.0f, 28.0f))) {
				stop_worker();
			}
			UI::render_setting_tooltip("Gracefully cancels in-flight tasks and closes all master connections.");
			ImGui::SameLine();
			if (ImGui::Button("Restart Worker", ImVec2(140.0f, 28.0f))) {
				start_worker();
			}
			UI::render_setting_tooltip("Restarts the worker service with updated settings.");
		}
		ImGui::SameLine();
		if (ImGui::Button("Save Settings", ImVec2(120.0f, 28.0f))) {
			save_persisted_worker_settings();
			std::lock_guard<std::mutex> lock(service_state_mutex_);
			status_message_ = "Settings saved to config/worker_node.cfg";
		}
		UI::render_setting_tooltip("Persists worker settings to config/worker_node.cfg.");
		ImGui::SameLine();
		if (ImGui::Button("Exit", ImVec2(80.0f, 28.0f))) {
			glfwSetWindowShouldClose(window, GLFW_TRUE);
		}

		const std::string primary_ip = local_ips_.empty() ? std::string("127.0.0.1") : local_ips_.front();
		ImGui::TextDisabled("Local LAN IP: %s | Mesh: %s | Version: %.*s (ABI: 0x%08X)", primary_ip.c_str(), options_.cluster_name.c_str(), static_cast<int>(Startup::ApplicationInfo::kVersion.size()), Startup::ApplicationInfo::kVersion.data(), local_engine_abi_signature());

		if (running) {
			const std::string service_err = service_->last_error();
			if (!service_err.empty()) {
				err_copy = service_err;
				std::lock_guard<std::mutex> lock(service_state_mutex_);
				last_error_ = service_err;
			}
		}
		if (starting && service_ != nullptr) {
			const WorkerStartupProgress sp = service_->startup_progress();
			char prog_overlay[128];
			std::snprintf(prog_overlay, sizeof(prog_overlay), "%.0f%% - %s (%.1f s)",
				static_cast<double>(sp.fraction) * 100.0,
				sp.stage.empty() ? "Initializing" : sp.stage.c_str(),
				sp.elapsed_seconds);
			ImGui::ProgressBar(sp.fraction, ImVec2(-1.0f, 20.0f), prog_overlay);
			if (!sp.detail.empty()) {
				ImGui::TextDisabled("%s", sp.detail.c_str());
			}
		}

		if (!err_copy.empty()) {
			ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.25f, 1.0f), "Error: %s", err_copy.c_str());
		} else if (!status_copy.empty() && !starting) {
			ImGui::TextDisabled("%s", status_copy.c_str());
		}

		ImGui::Separator();
		tab_bar_.render(active_tab_);
		if (ImGui::BeginChild("##WorkerTabBody", ImVec2(0.0f, 0.0f), false)) {
			switch (active_tab_) {
				case 0: render_connection_tab(); break;
				case 1: render_hardware_tab(); break;
				case 2: render_performance_tab(); break;
				case 3: render_diagnostics_tab(window); break;
				default: break;
			}
		}
		ImGui::EndChild();
	}
	ImGui::End();
}

int WorkerWindow::run(const std::atomic<bool>* global_stop) {
	if (!glfwInit()) {
		return -1;
	}
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if defined(__APPLE__)
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

	GLFWwindow* window = glfwCreateWindow(920, 680, "Relativistic Engine - Cluster Worker", nullptr, nullptr);
	if (window == nullptr) {
		glfwTerminate();
		return -1;
	}
	Startup::apply_glfw_window_icon(window);
	glfwMakeContextCurrent(window);
	glfwSwapInterval(1);

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImPlot::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;
	ImGui::StyleColorsDark();
	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowRounding = 6.0f;
	style.ChildRounding = 4.0f;
	style.FrameRounding = 4.0f;
	style.PopupRounding = 4.0f;
	style.ScrollbarRounding = 4.0f;
	style.GrabRounding = 4.0f;
	style.TabRounding = 4.0f;
	style.Colors[ImGuiCol_WindowBg].w = 0.96f;

	ImGui_ImplGlfw_InitForOpenGL(window, true);
	ImGui_ImplOpenGL3_Init("#version 330");

	Core::Diagnostics::register_ui_thread();
	Core::Diagnostics::set_phase(Core::Diagnostics::AppPhase::Running);
	Core::Diagnostics::count_frame();

	if (auto_start_ || options_.has_auth_token || options_.allow_unauthenticated_lan) {
		if (options_.has_auth_token || options_.allow_unauthenticated_lan) {
			start_worker();
		}
	}

	while (!glfwWindowShouldClose(window)) {
		Core::Diagnostics::count_frame();
		Core::Diagnostics::set_activity("worker-ui: rendering frame");
		if (global_stop != nullptr && global_stop->load(std::memory_order_relaxed)) {
			glfwSetWindowShouldClose(window, GLFW_TRUE);
		}
		glfwPollEvents();

		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();

		render_contents(window);

		ImGui::Render();
		int display_w = 0;
		int display_h = 0;
		glfwGetFramebufferSize(window, &display_w, &display_h);
		glViewport(0, 0, display_w, display_h);
		glClearColor(0.04f, 0.04f, 0.06f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
		glfwSwapBuffers(window);
	}

	Core::Diagnostics::set_phase(Core::Diagnostics::AppPhase::ShuttingDown);
	stop_worker();
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImPlot::DestroyContext();
	ImGui::DestroyContext();
	glfwDestroyWindow(window);
	glfwTerminate();
	return 0;
}

}
