#include "relativistic/distributed/cluster_master_service.hpp"
#include "relativistic/core/engine_log.hpp"
#include "relativistic/distributed/slurm_interface.hpp"
#include <cstdlib>
#include <random>

namespace Relativistic::Distributed {

namespace {

constexpr const char* kTokenEnvironmentVariable = "RELATIVISTIC_CLUSTER_TOKEN";

}

ClusterMasterService::ClusterMasterService(AttachHandler attach, DetachHandler detach)
	: attach_(std::move(attach)), detach_(std::move(detach)) {}

ClusterMasterService::~ClusterMasterService() {
	join_lifecycle_thread();
	stop();
}

std::filesystem::path ClusterMasterService::configuration_path() {
	return std::filesystem::path("config") / "distributed_cluster.cfg";
}

void ClusterMasterService::join_lifecycle_thread() noexcept {
	try {
		if (lifecycle_thread_.joinable()) {
			lifecycle_thread_.join();
		}
	} catch (...) {
	}
}

void ClusterMasterService::stop_unlocked() noexcept {
	if (orchestrator_ == nullptr) {
		return;
	}
	orchestrator_->shutdown();
	if (detach_) {
		detach_();
	}
	orchestrator_.reset();
}

void ClusterMasterService::stop() noexcept {
	join_lifecycle_thread();
	try {
		std::lock_guard<std::mutex> lock(mutex_);
		service_state_.store(ClusterServiceState::Stopping, std::memory_order_release);
		state_message_ = "Stopping cluster orchestrator and closing worker sessions...";
		stop_unlocked();
		state_message_.clear();
		service_state_.store(ClusterServiceState::Stopped, std::memory_order_release);
	} catch (...) {
		service_state_.store(ClusterServiceState::Stopped, std::memory_order_release);
	}
}

bool ClusterMasterService::restart() noexcept {
	stop();
	return start();
}

void ClusterMasterService::start_async() noexcept {
	join_lifecycle_thread();
	service_state_.store(ClusterServiceState::Starting, std::memory_order_release);
	{
		std::lock_guard<std::mutex> lock(mutex_);
		state_message_ = "Initializing cluster master subsystem...";
	}
	lifecycle_thread_ = std::jthread([this](std::stop_token) {
		std::lock_guard<std::mutex> lock(mutex_);
		state_message_ = "Stopping previous cluster session...";
		stop_unlocked();
		last_error_.clear();
		state_message_ = "Loading cluster configuration...";

		ClusterConfiguration loaded{};
		const std::filesystem::path path = configuration_path();
		std::error_code ec;
		if (std::filesystem::exists(path, ec)) {
			if (!loaded.load_from_file(path.string())) {
				last_error_ = "The cluster configuration '" + path.string() + "' could not be read";
				Core::log_warning(last_error_);
				state_message_.clear();
				service_state_.store(ClusterServiceState::Failed, std::memory_order_release);
				return;
			}
		} else {
			std::random_device device;
			static constexpr char digits[] = "0123456789abcdef";
			std::string token_hex;
			token_hex.reserve(64);
			for (size_t i = 0; i < 32; ++i) {
				const auto value = static_cast<uint8_t>(device() & 0xFFU);
				token_hex.push_back(digits[value >> 4U]);
				token_hex.push_back(digits[value & 0x0FU]);
			}
			static_cast<void>(loaded.apply_token_hex(token_hex));
			std::filesystem::create_directories(path.parent_path(), ec);
			static_cast<void>(loaded.save_to_file(path.string()));
		}
		if (!loaded.security.has_shared_token) {
			if (const char* token = std::getenv(kTokenEnvironmentVariable)) {
				static_cast<void>(loaded.apply_token_hex(token));
			}
		}
		if (SlurmInterface::is_running_under_slurm() && SlurmInterface::get_slurm_rank() == 0U && SlurmInterface::get_slurm_world_size() > 1U) {
			std::string slurm_error;
			if (!SlurmInterface::populate_master_configuration(loaded, slurm_error)) {
				Core::log_warning("The Slurm allocation could not be used for the cluster: " + slurm_error);
			}
		}
		if (loaded.cluster.node_role == ClusterNodeRole::Standalone || loaded.cluster.node_role == ClusterNodeRole::Worker) {
			loaded.cluster.node_role = ClusterNodeRole::Master;
		}
		configuration_ = loaded;
		if (!configuration_.cluster.enabled) {
			state_message_.clear();
			service_state_.store(ClusterServiceState::Stopped, std::memory_order_release);
			return;
		}

		state_message_ = "Opening network transport and LAN discovery...";
		auto orchestrator = std::make_unique<ClusterOrchestrator>(configuration_);
		if (!orchestrator->start()) {
			last_error_ = orchestrator->last_error();
			state_message_.clear();
			service_state_.store(ClusterServiceState::Failed, std::memory_order_release);
			return;
		}
		state_message_ = "Attaching render pipeline...";
		if (attach_) {
			attach_(*orchestrator);
		}
		orchestrator_ = std::move(orchestrator);
		state_message_.clear();
		service_state_.store(ClusterServiceState::Operational, std::memory_order_release);
	});
}

void ClusterMasterService::stop_async() noexcept {
	join_lifecycle_thread();
	service_state_.store(ClusterServiceState::Stopping, std::memory_order_release);
	{
		std::lock_guard<std::mutex> lock(mutex_);
		state_message_ = "Shutting down cluster master...";
	}
	lifecycle_thread_ = std::jthread([this](std::stop_token) {
		std::lock_guard<std::mutex> lock(mutex_);
		stop_unlocked();
		state_message_.clear();
		service_state_.store(ClusterServiceState::Stopped, std::memory_order_release);
	});
}

void ClusterMasterService::restart_async() noexcept {
	start_async();
}

ClusterServiceState ClusterMasterService::service_state() const noexcept {
	return service_state_.load(std::memory_order_acquire);
}

bool ClusterMasterService::start() noexcept {
	join_lifecycle_thread();
	try {
		std::lock_guard<std::mutex> lock(mutex_);
		service_state_.store(ClusterServiceState::Starting, std::memory_order_release);
		state_message_ = "Initializing cluster master subsystem...";
		stop_unlocked();
		last_error_.clear();

		ClusterConfiguration loaded{};
		const std::filesystem::path path = configuration_path();
		std::error_code ec;
		if (std::filesystem::exists(path, ec)) {
			if (!loaded.load_from_file(path.string())) {
				last_error_ = "The cluster configuration '" + path.string() + "' could not be read";
				Core::log_warning(last_error_);
				state_message_.clear();
				service_state_.store(ClusterServiceState::Failed, std::memory_order_release);
				return false;
			}
		} else {
			std::random_device device;
			static constexpr char digits[] = "0123456789abcdef";
			std::string token_hex;
			token_hex.reserve(64);
			for (size_t i = 0; i < 32; ++i) {
				const auto value = static_cast<uint8_t>(device() & 0xFFU);
				token_hex.push_back(digits[value >> 4U]);
				token_hex.push_back(digits[value & 0x0FU]);
			}
			static_cast<void>(loaded.apply_token_hex(token_hex));
			std::filesystem::create_directories(path.parent_path(), ec);
			static_cast<void>(loaded.save_to_file(path.string()));
		}
		if (!loaded.security.has_shared_token) {
			if (const char* token = std::getenv(kTokenEnvironmentVariable)) {
				static_cast<void>(loaded.apply_token_hex(token));
			}
		}
		if (SlurmInterface::is_running_under_slurm() && SlurmInterface::get_slurm_rank() == 0U && SlurmInterface::get_slurm_world_size() > 1U) {
			std::string slurm_error;
			if (!SlurmInterface::populate_master_configuration(loaded, slurm_error)) {
				Core::log_warning("The Slurm allocation could not be used for the cluster: " + slurm_error);
			}
		}
		if (loaded.cluster.node_role == ClusterNodeRole::Standalone || loaded.cluster.node_role == ClusterNodeRole::Worker) {
			loaded.cluster.node_role = ClusterNodeRole::Master;
		}
		configuration_ = loaded;
		if (!configuration_.cluster.enabled) {
			state_message_.clear();
			service_state_.store(ClusterServiceState::Stopped, std::memory_order_release);
			return true;
		}

		auto orchestrator = std::make_unique<ClusterOrchestrator>(configuration_);
		if (!orchestrator->start()) {
			last_error_ = orchestrator->last_error();
			state_message_.clear();
			service_state_.store(ClusterServiceState::Failed, std::memory_order_release);
			return false;
		}
		if (attach_) {
			attach_(*orchestrator);
		}
		orchestrator_ = std::move(orchestrator);
		state_message_.clear();
		service_state_.store(ClusterServiceState::Operational, std::memory_order_release);
		return true;
	} catch (const std::exception& ex) {
		last_error_ = ex.what();
		state_message_.clear();
		service_state_.store(ClusterServiceState::Failed, std::memory_order_release);
		return false;
	}
}

bool ClusterMasterService::is_operational() const noexcept {
	try {
		std::lock_guard<std::mutex> lock(mutex_);
		return orchestrator_ != nullptr && orchestrator_->is_cluster_operational();
	} catch (...) {
		return false;
	}
}

std::string ClusterMasterService::last_error() const {
	std::lock_guard<std::mutex> lock(mutex_);
	return last_error_;
}

ClusterConfiguration ClusterMasterService::configuration() const {
	std::lock_guard<std::mutex> lock(mutex_);
	return configuration_;
}

bool ClusterMasterService::ping_node(uint32_t node_id) noexcept {
	std::lock_guard<std::mutex> lock(mutex_);
	return (orchestrator_ != nullptr) ? orchestrator_->ping_node(node_id) : false;
}

ClusterStatus ClusterMasterService::status() const {
	const ClusterServiceState current_state = service_state_.load(std::memory_order_acquire);
	if (current_state == ClusterServiceState::Starting || current_state == ClusterServiceState::Stopping) {
		ClusterStatus result{};
		result.configured = true;
		result.service_state = current_state;
		result.state_message = (current_state == ClusterServiceState::Starting) ? "Starting cluster master..." : "Stopping cluster master...";
		return result;
	}
	std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
	if (!lock.owns_lock()) {
		ClusterStatus result{};
		result.configured = true;
		result.service_state = current_state;
		result.state_message = "Updating cluster state...";
		return result;
	}
	ClusterStatus result{};
	result.configured = configuration_.cluster.enabled;
	result.service_state = current_state;
	result.state_message = state_message_;
	result.error = last_error_;
	if (orchestrator_ != nullptr) {
		result.operational = orchestrator_->is_cluster_operational();
		result.nodes = orchestrator_->node_snapshots();
		result.discovered = orchestrator_->discovered_peers();
		result.last_frame = orchestrator_->last_frame_telemetry();
		result.scheduler = orchestrator_->scheduler().statistics();
	}
	return result;
}

}
