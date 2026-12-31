#include "relativistic/distributed/worker_service.hpp"
#include "relativistic/core/diagnostics/diagnostics_registry.hpp"
#include "relativistic/startup/application_info.hpp"
#include "relativistic/startup/machine_resource_coordinator.hpp"
#include "relativistic/core/engine_log.hpp"
#include "relativistic/core/pcg64.hpp"
#include "relativistic/core/thread_pool.hpp"
#include "relativistic/distributed/body_catalog.hpp"
#include "relativistic/distributed/cluster_node.hpp"
#include "relativistic/distributed/compression_codecs.hpp"
#include "relativistic/distributed/compute_kernels.hpp"
#include "relativistic/distributed/crypto_channel.hpp"
#include "relativistic/distributed/discovery_service.hpp"
#include "relativistic/distributed/network_transport.hpp"
#include "relativistic/distributed/packet_protocol.hpp"
#include "relativistic/distributed/session_protocol.hpp"
#include "relativistic/distributed/task_payloads.hpp"
#include "relativistic/distributed/tile_renderer.hpp"
#include "relativistic/render/bodies/body_render_guard.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace Relativistic::Distributed {

namespace {

constexpr size_t kMaximumQueuedTiles = 16384;
constexpr size_t kMaximumSessions = 32;
constexpr uint32_t kMaximumIntegrityFailures = 32;
constexpr uint32_t kPollSliceMs = 10;
constexpr size_t kMaximumEventBurst = 256;
constexpr auto kWaitingJobLifetime = std::chrono::milliseconds(500);

enum class SessionPhase : uint8_t {
	ServerAwaitAuthentication,
	ServerAwaitProof,
	ClientAwaitChallenge,
	ClientAwaitAcknowledgement,
	Established,
	Closing
};

using JobKey = std::tuple<uint32_t, uint32_t, uint32_t>;
using BodyListPtr = std::shared_ptr<const std::vector<Render::GpuBodyData>>;

struct PeerSession;

struct TileJob {
	std::shared_ptr<PeerSession> session{};
	RenderTileTaskPayload payload{};
	uint32_t frame_index{0};
	BodyListPtr bodies{};
	std::atomic<bool> cancel{false};
	std::atomic<bool> released{false};
};

struct WaitingJob {
	std::shared_ptr<TileJob> job{};
	ClusterTimePoint deadline{};
};

struct PeerSession {
	PeerSession(uint32_t id, bool initiator, SessionPhase initial, ClusterTimePoint now)
		: peer_id(id), initiated(initiator), phase(initial), created_at(now), last_heartbeat_sent(now) {}

	const uint32_t peer_id;
	const bool initiated;
	SessionPhase phase;
	CryptoKeyPair identity{};
	CryptoChannel channel{};
	uint32_t session_identifier{0};
	std::mutex send_mutex{};
	std::array<uint32_t, 2> transmit_sequence{};
	std::atomic<bool> open{true};
	std::atomic<bool> rekey_required{false};
	std::atomic<uint32_t> in_flight{0};
	bool capabilities_accepted{false};
	uint32_t clock_replies{0};
	uint32_t latest_frame{0};
	bool has_frame{false};
	uint32_t integrity_failures{0};
	ClusterTimePoint created_at;
	ClusterTimePoint established_at{};
	ClusterTimePoint last_heartbeat_sent;
	BodyCatalogStore catalogs{};
	NBodyStateStore nbody_states{};
	std::vector<WaitingJob> waiting{};
};

template <typename Value>
[[nodiscard]] std::span<const uint8_t> bytes_of(const Value& value) noexcept {
	return std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(&value), sizeof(Value));
}

[[nodiscard]] uint64_t entropy_seed() {
	std::random_device device;
	const uint64_t high = device();
	const uint64_t low = device();
	const auto ticks = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
	return (high << 32U) ^ low ^ (ticks * 0x9E3779B97F4A7C15ULL);
}

[[nodiscard]] uint32_t random_session_identifier() {
	const auto value = static_cast<uint32_t>(entropy_seed() >> 16U);
	return (value != 0U) ? value : 1U;
}

[[nodiscard]] std::string default_node_name() {
	for (const char* variable : {"HOSTNAME", "COMPUTERNAME"}) {
		const char* value = std::getenv(variable);
		if (value != nullptr && value[0] != '\0') {
			return value;
		}
	}
	return "cluster-worker";
}

[[nodiscard]] const char* describe_disconnect_reason(uint32_t code) noexcept {
	switch (static_cast<DisconnectReason>(code)) {
		case DisconnectReason::Requested: return "disconnect requested";
		case DisconnectReason::Shutdown: return "master shut down";
		case DisconnectReason::AuthenticationFailed: return "authentication failed (check that the 64-character cluster token matches the master)";
		case DisconnectReason::AbiMismatch: return "version/ABI mismatch with master (please update cluster_worker or RelativisticEngine)";
		case DisconnectReason::InvalidCapabilities: return "invalid hardware capabilities advertised";
		case DisconnectReason::InsufficientCapabilities: return "insufficient hardware capabilities for master requirements";
		case DisconnectReason::RoleMismatch: return "incompatible node role";
		case DisconnectReason::HandshakeTimeout: return "handshake timed out (check firewall or network connectivity)";
		case DisconnectReason::ProtocolViolation: return "protocol violation";
		case DisconnectReason::RekeyRequired: return "session rekey required";
		case DisconnectReason::SessionLimit: return "master session limit or duplicate connection";
	}
	return "unknown disconnect reason";
}

}

struct ClusterWorkerService::Impl {
	WorkerOptions options;
	std::string node_name{};
	uint64_t instance_identifier{0};
	ClusterTimePoint epoch{ClusterClock::now()};
	NetworkTransport transport{};
	DiscoveryService discovery{};
	std::unique_ptr<TileRenderer> renderer{};
	std::unique_ptr<Core::ThreadPool> pool{};
	NodeHardwareCapabilities hardware{};
	std::atomic<bool> stop{false};
	const std::atomic<bool>* external_stop{nullptr};
	std::string error{};
	mutable std::mutex error_mutex{};
	std::unordered_map<uint32_t, std::shared_ptr<PeerSession>> sessions{};
	uint32_t outbound_peer{kInvalidPeerId};
	ClusterTimePoint next_connect_attempt{};
	std::vector<uint8_t> plain_buffer{};
	std::mutex jobs_mutex{};
	std::map<JobKey, std::shared_ptr<TileJob>> jobs{};
	mutable std::mutex state_mutex{};
	std::map<uint64_t, DiscoveredPeer> discovered_masters_map{};
	std::string pending_master_host{};
	uint16_t pending_master_port{0};
	bool pending_master_connect{false};
	std::atomic<uint16_t> active_listen_port{0};
	std::atomic<size_t> active_sessions{0};
	std::atomic<bool> loop_running{false};
	std::atomic<uint64_t> sessions_accepted{0};
	std::atomic<uint64_t> tiles_received{0};
	std::atomic<uint64_t> tiles_completed{0};
	std::atomic<uint64_t> tiles_cancelled{0};
	std::atomic<uint64_t> tiles_rejected{0};
	std::atomic<uint64_t> tiles_expired{0};
	std::atomic<uint64_t> tiles_on_gpu{0};
	std::atomic<uint64_t> tiles_on_cpu{0};
	std::atomic<uint64_t> packets_rejected{0};
	std::atomic<uint64_t> catalogs_received{0};
	std::atomic<uint64_t> nbody_tasks_completed{0};
	std::atomic<uint64_t> montecarlo_tasks_completed{0};
	std::atomic<uint64_t> bytes_sent{0};
	std::atomic<uint64_t> bytes_received{0};
	std::atomic<uint64_t> total_tile_time_us{0};
	std::atomic<uint64_t> last_tile_time_us{0};
	size_t configured_threads{1};
	std::vector<WorkerSessionInfo> session_snapshots{};
	WorkerStartupProgress startup_progress_state{};
	mutable std::mutex startup_progress_mutex{};
	ClusterTimePoint startup_begin_time{ClusterClock::now()};
	bool started{false};

	explicit Impl(const WorkerOptions& configured) : options(configured) {}

	~Impl() {
		shutdown();
	}

	void set_error(const std::string& message) {
		std::lock_guard<std::mutex> lock(error_mutex);
		error = message;
	}

	[[nodiscard]] double seconds_since_epoch(ClusterTimePoint point) const noexcept {
		return seconds_between(epoch, point);
	}

	[[nodiscard]] bool stop_requested() const noexcept {
		return stop.load(std::memory_order_relaxed) || (external_stop != nullptr && external_stop->load(std::memory_order_relaxed));
	}

	void update_startup_progress(bool active, float fraction, std::string_view stage, std::string_view detail) {
		std::lock_guard<std::mutex> lock(startup_progress_mutex);
		startup_progress_state.active = active;
		startup_progress_state.fraction = std::clamp(fraction, 0.0f, 1.0f);
		startup_progress_state.elapsed_seconds = seconds_between(startup_begin_time, ClusterClock::now());
		startup_progress_state.stage = std::string(stage);
		startup_progress_state.detail = std::string(detail);
	}

	[[nodiscard]] bool initialize() {
		startup_begin_time = ClusterClock::now();
		update_startup_progress(true, 0.05f, "Checking machine resources", "Coordinating CPU/GPU budget with sibling instances...");
		node_name = options.node_name.empty() ? default_node_name() : options.node_name;
		instance_identifier = entropy_seed();

		const auto machine_summary = Startup::MachineResourceCoordinator::query_summary(
			Startup::MachineAppRole::ClusterWorker,
			options.thread_count
		);
		if (stop_requested()) {
			update_startup_progress(false, 0.0f, "Cancelled", "Initialization cancelled by user");
			return false;
		}

		TileRendererConfiguration tile_configuration{};
		tile_configuration.backend = options.backend;
		tile_configuration.vulkan_device = options.vulkan_device;
		tile_configuration.embedded_shader = options.embedded_tile_shader;
		renderer = std::make_unique<TileRenderer>(tile_configuration);
		const std::atomic<bool>* active_cancel = external_stop != nullptr ? external_stop : &stop;
		const bool gpu_init_ok = renderer->initialize(
			[this](float local_frac, std::string_view stage, std::string_view detail) {
				update_startup_progress(true, 0.10f + 0.65f * local_frac, stage, detail);
			},
			active_cancel
		);
		if (!gpu_init_ok || stop_requested()) {
			set_error("Initialization cancelled");
			update_startup_progress(false, 0.0f, "Cancelled", "Initialization cancelled by user");
			return false;
		}
		if (options.backend == WorkerBackend::Gpu && !renderer->gpu_available()) {
			Core::log_warning("The GPU backend was requested but no usable device exists; unsupported tiles fall back to the CPU.");
		}

		update_startup_progress(true, 0.80f, "Configuring compute pool", "Creating CPU SIMD thread pool...");
		hardware = detect_local_hardware_capabilities(renderer->gpu_info());
		if (options.performance_weight > 0.0) {
			hardware.relative_performance_weight = static_cast<float>(options.performance_weight);
		}

		const size_t threads = std::max<size_t>(1U, machine_summary.recommended_threads);
		configured_threads = threads;
		pool = std::make_unique<Core::ThreadPool>(threads);
		plain_buffer.assign(kMaximumTransportPacketBytes, 0U);
		update_startup_progress(true, 0.88f, "Opening network transport", "Binding UDP ENet sockets...");

		TransportConfiguration transport_configuration{};
		transport_configuration.maximum_peers = kMaximumSessions;
		uint16_t bound_port = options.listen_port;
		bool transport_opened = false;
		if (options.listen_enabled) {
			const uint16_t max_attempts = (!options.listen_port_explicit && !options.slurm_mode) ? 16U : 1U;
			for (uint16_t offset = 0; offset < max_attempts; ++offset) {
				if (static_cast<uint32_t>(options.listen_port) + offset > 65535U) {
					break;
				}
				const uint16_t candidate = static_cast<uint16_t>(options.listen_port + offset);
				if (transport.open(TransportEndpoint{options.listen_interface, candidate}, transport_configuration)) {
					bound_port = candidate;
					transport_opened = true;
					break;
				}
			}
		} else {
			transport_opened = transport.open(std::nullopt, transport_configuration);
		}
		if (!transport_opened) {
			set_error("The network transport could not be opened on port " + std::to_string(options.listen_port));
			return false;
		}
		active_listen_port.store(options.listen_enabled ? bound_port : 0U, std::memory_order_release);

		if (options.discovery_enabled) {
			DiscoveryConfiguration discovery_configuration{};
			discovery_configuration.multicast_group = options.discovery_group;
			discovery_configuration.port = options.discovery_port;
			discovery_configuration.interface_address = options.discovery_interface;
			discovery_configuration.role = ClusterNodeRole::Worker;
			discovery_configuration.service_port = options.listen_enabled ? bound_port : kDefaultWorkerPort;
			discovery_configuration.node_name = node_name;
			discovery_configuration.cluster_name = options.cluster_name;
			discovery_configuration.cluster_token = options.auth_token;
			discovery_configuration.abi_signature = hardware.engine_abi_signature;
			discovery_configuration.performance_weight = hardware.relative_performance_weight;
			discovery_configuration.engine_version = std::string(Startup::ApplicationInfo::kVersion);
			if (!discovery.start(discovery_configuration)) {
				Core::log_warning("Discovery announcements are disabled: " + discovery.last_error());
			}
		}

		update_startup_progress(false, 1.0f, "Operational", "Worker ready");
		next_connect_attempt = ClusterClock::now();
		started = true;
		Core::Diagnostics::set_environment("worker.node.name", node_name);
		Core::Diagnostics::set_environment("worker.cluster.name", options.cluster_name);
		Core::Diagnostics::set_environment("worker.threads", std::to_string(threads));
		Core::Diagnostics::set_environment("worker.gpu", renderer->gpu_description());
		Core::Diagnostics::set_environment("worker.listen.port", options.listen_enabled ? std::to_string(bound_port) : "disabled");
		Core::Diagnostics::record_milestone("cluster worker initialized on port " + std::to_string(bound_port));
		Core::log_info("Cluster worker '" + node_name + "' ready: " + std::to_string(threads) + " threads, GPU " + renderer->gpu_description() + ", weight " + std::to_string(static_cast<double>(hardware.relative_performance_weight)) + (options.listen_enabled ? ", listening on port " + std::to_string(bound_port) : std::string(", outbound only")));
		return true;
	}

	void shutdown() {
		if (!started && pool == nullptr) {
			return;
		}
		started = false;
		stop.store(true, std::memory_order_relaxed);
		discovery.stop();
		{
			std::lock_guard<std::mutex> lock(jobs_mutex);
			for (auto& entry : jobs) {
				entry.second->cancel.store(true, std::memory_order_relaxed);
			}
		}
		for (auto& [peer, session] : sessions) {
			session->open.store(false, std::memory_order_relaxed);
			transport.disconnect(peer, static_cast<uint32_t>(DisconnectReason::Shutdown), true);
		}
		transport.flush();
		if (pool != nullptr) {
			pool->shutdown();
			pool.reset();
		}
		transport.close();
		sessions.clear();
		jobs.clear();
		renderer.reset();
	}

	[[nodiscard]] bool send_plain(PeerSession& session, PacketType type, std::span<const uint8_t> payload) {
		const PacketEnvelope envelope = make_envelope(type, session.session_identifier, 0U, 0U, payload);
		return transport.send_gather(session.peer_id, TransportChannel::Control, bytes_of(envelope), payload);
	}

	[[nodiscard]] bool send_encrypted(PeerSession& session, PacketType type, uint64_t frame_index, std::span<const uint8_t> plaintext, TransportChannel channel) {
		if (!session.open.load(std::memory_order_acquire)) {
			return false;
		}
		const size_t ch = (channel == TransportChannel::Control) ? 0U : 1U;
		std::lock_guard<std::mutex> lock(session.send_mutex);
		if (session.transmit_sequence[ch] >= kSessionRekeyPacketLimit) {
			session.rekey_required.store(true, std::memory_order_release);
			return false;
		}
		thread_local std::vector<uint8_t> ciphertext;
		if (ciphertext.size() < plaintext.size()) {
			ciphertext.resize(plaintext.size());
		}
		PacketEnvelope envelope = make_envelope(type, session.session_identifier, session.transmit_sequence[ch], frame_index, plaintext);
		const std::span<uint8_t, 16> tag(envelope.authentication_tag);
		const std::span<uint8_t> cipher_view(ciphertext.data(), plaintext.size());
		if (!session.channel.encrypt_and_authenticate_packet(envelope.authenticated_header(), plaintext, cipher_view, tag, static_cast<uint8_t>(ch))) {
			return false;
		}
		++session.transmit_sequence[ch];
		const bool sent = transport.send_gather(session.peer_id, channel, bytes_of(envelope), std::span<const uint8_t>(ciphertext.data(), plaintext.size()));
		if (sent) {
			bytes_sent.fetch_add(sizeof(PacketEnvelope) + plaintext.size(), std::memory_order_relaxed);
		}
		return sent;
	}

	void close_session(PeerSession& session, DisconnectReason reason) {
		if (session.phase == SessionPhase::Closing) {
			return;
		}
		session.phase = SessionPhase::Closing;
		session.open.store(false, std::memory_order_release);
		cancel_jobs(session.peer_id, TaskCancelScope::UpToFrame, std::numeric_limits<uint32_t>::max(), 0U);
		release_waiting(session);
		transport.disconnect(session.peer_id, static_cast<uint32_t>(reason), true);
	}

	size_t cancel_jobs(uint32_t peer, TaskCancelScope scope, uint32_t frame, uint32_t tile) {
		JobKey first{peer, frame, tile};
		JobKey last{peer, frame, tile};
		if (scope == TaskCancelScope::WholeFrame) {
			first = JobKey{peer, frame, 0U};
			last = JobKey{peer, frame, std::numeric_limits<uint32_t>::max()};
		} else if (scope == TaskCancelScope::UpToFrame) {
			first = JobKey{peer, 0U, 0U};
			last = JobKey{peer, frame, std::numeric_limits<uint32_t>::max()};
		}
		size_t count = 0;
		std::lock_guard<std::mutex> lock(jobs_mutex);
		for (auto it = jobs.lower_bound(first); it != jobs.end() && it->first <= last; ++it) {
			it->second->cancel.store(true, std::memory_order_relaxed);
			++count;
		}
		return count;
	}

	void release_job(const std::shared_ptr<TileJob>& job) {
		if (job->released.exchange(true, std::memory_order_acq_rel)) {
			return;
		}
		{
			std::lock_guard<std::mutex> lock(jobs_mutex);
			jobs.erase(JobKey{job->session->peer_id, job->frame_index, job->payload.header.tile_index});
		}
		uint32_t current = job->session->in_flight.load(std::memory_order_relaxed);
		while (current > 0U && !job->session->in_flight.compare_exchange_weak(current, current - 1U, std::memory_order_relaxed)) {
		}
	}

	void release_waiting(PeerSession& session) {
		for (WaitingJob& waiting : session.waiting) {
			release_job(waiting.job);
		}
		session.waiting.clear();
	}

	void prune_cancelled_waiting(PeerSession& session) {
		auto it = std::remove_if(session.waiting.begin(), session.waiting.end(), [this](const WaitingJob& waiting) {
			if (!waiting.job->cancel.load(std::memory_order_relaxed)) {
				return false;
			}
			tiles_cancelled.fetch_add(1, std::memory_order_relaxed);
			release_job(waiting.job);
			return true;
		});
		session.waiting.erase(it, session.waiting.end());
	}

	void launch_job(const std::shared_ptr<TileJob>& job) {
		if (pool == nullptr) {
			release_job(job);
			return;
		}
		pool->enqueue([this, job]() {
			execute_job(job);
		});
	}

	void execute_job(const std::shared_ptr<TileJob>& job) {
		if (job->cancel.load(std::memory_order_relaxed) || !job->session->open.load(std::memory_order_acquire)) {
			tiles_cancelled.fetch_add(1, std::memory_order_relaxed);
			release_job(job);
			return;
		}

		thread_local std::array<Render::GpuPixelOutput, kTilePixelCapacity> pixels;
		thread_local std::vector<uint8_t> encoded;

		const std::span<const Render::GpuBodyData> bodies = (job->bodies != nullptr)
			? std::span<const Render::GpuBodyData>(*job->bodies)
			: std::span<const Render::GpuBodyData>{};
		const TileRenderOutcome outcome = renderer->render(job->payload, bodies, std::span<Render::GpuPixelOutput>(pixels), &job->cancel);
		
		if (outcome.cancelled) {
			tiles_cancelled.fetch_add(1, std::memory_order_relaxed);
			release_job(job);
			return;
		}
		if (!outcome.completed) {
			tiles_rejected.fetch_add(1, std::memory_order_relaxed);
			release_job(job);
			return;
		}

		const auto mode = static_cast<TileCompressionMode>(job->payload.header.compression_type);
		const size_t capacity = sizeof(RenderTileResultPayload) + TileCodec::max_compressed_size(mode, outcome.pixel_count);

		if (encoded.size() < capacity) {
			encoded.resize(capacity);
		}

		TileCodecScratch& scratch = TileCodec::thread_scratch();
		CompressionParameters comp_params{};
		comp_params.lz4_acceleration = 1;

		const EncodedTileResult encoded_result = encode_render_tile_result(
			job->frame_index,
			job->payload.header.tile_index,
			std::span<const Render::GpuPixelOutput>(pixels.data(), outcome.pixel_count),
			mode,
			outcome.execution_time_us,
			encoded,
			scratch,
			comp_params
		);

		if (encoded_result.status != CodecStatus::Ok) {
			tiles_rejected.fetch_add(1, std::memory_order_relaxed);
			release_job(job);
			return;
		}

		if (send_encrypted(*job->session, PacketType::TileResultData, job->frame_index, std::span<const uint8_t>(encoded.data(), encoded_result.bytes), TransportChannel::TileData)) {
			tiles_completed.fetch_add(1, std::memory_order_relaxed);
			total_tile_time_us.fetch_add(outcome.execution_time_us, std::memory_order_relaxed);
			last_tile_time_us.store(outcome.execution_time_us, std::memory_order_relaxed);
			if (outcome.used_gpu) {
				tiles_on_gpu.fetch_add(1, std::memory_order_relaxed);
			} else {
				tiles_on_cpu.fetch_add(1, std::memory_order_relaxed);
			}
		}
		release_job(job);
	}

	void on_peer_connected(uint32_t peer_id) {
		const bool is_outbound = (peer_id == outbound_peer);
		auto session = std::make_shared<PeerSession>(peer_id, is_outbound, is_outbound ? SessionPhase::ClientAwaitChallenge : SessionPhase::ServerAwaitAuthentication, ClusterClock::now());
		session->identity = CryptoChannel::generate_node_identity_keys();
		if (is_outbound) {
			outbound_peer = kInvalidPeerId;
		}
		sessions.emplace(peer_id, session);
	}

	void on_peer_disconnected(uint32_t peer_id) {
		auto it = sessions.find(peer_id);
		if (it != sessions.end()) {
			close_session(*it->second, DisconnectReason::Shutdown);
			sessions.erase(it);
		}
	}

	void execute_compute_task(const std::shared_ptr<PeerSession>& owner, PacketType type, const std::vector<uint8_t>& payload, const std::shared_ptr<const std::vector<NBodyBodyState>>& state) {
		if (!owner->open.load(std::memory_order_acquire)) {
			return;
		}
		std::vector<uint8_t> reply;
		uint32_t job_id = 0;
		if (type == PacketType::SimulationSubStepData) {
			if (payload.size() != sizeof(NBodyBlockTask) || state == nullptr) {
				return;
			}
			NBodyBlockTask task{};
			std::memcpy(&task, payload.data(), sizeof(task));
			const size_t body_total = state->size();
			if (task.total_bodies != body_total || task.row_count == 0U || task.row_count > kNBodyMaximumRowsPerUnit || task.first_row >= body_total || task.phase > kNBodyPhasePostNewtonian) {
				return;
			}
			const auto rows = static_cast<uint32_t>(std::min<size_t>(task.row_count, body_total - task.first_row));
			std::vector<NBodyRowResult> results(rows);
			bool evaluated = false;
			if (renderer != nullptr) {
				evaluated = renderer->evaluate_nbody_rows(*state, task.first_row, rows, task.phase, task.gravitational_constant, task.speed_of_light, results);
			}
			if (!evaluated) {
				evaluate_nbody_rows(*state, task.first_row, rows, task.phase, task.gravitational_constant, task.speed_of_light, results);
			}
			job_id = task.base.job_id;
			const ComputeMessageHeader header{static_cast<uint32_t>(ComputeMessageKind::BlockResult), job_id, task.base.unit_index, 0U};
			reply.resize(sizeof(header) + static_cast<size_t>(rows) * sizeof(NBodyRowResult));
			std::memcpy(reply.data(), &header, sizeof(header));
			std::memcpy(reply.data() + sizeof(header), results.data(), static_cast<size_t>(rows) * sizeof(NBodyRowResult));
		} else if (type == PacketType::MonteCarloBatchData) {
			if (payload.size() == sizeof(GeodesicEnsembleTask)) {
				GeodesicEnsembleTask task{};
				std::memcpy(&task, payload.data(), sizeof(task));
				if (!validate_ensemble_spec(task.spec) || task.sample_count == 0U || task.sample_count > kEnsembleMaximumSamplesPerUnit || task.first_sample + task.sample_count > task.spec.total_samples) {
					return;
				}
				const GeodesicEnsemblePartial partial = integrate_geodesic_ensemble(task.spec, task.first_sample, task.sample_count);
				job_id = task.base.job_id;
				const ComputeMessageHeader header{static_cast<uint32_t>(ComputeMessageKind::BlockResult), job_id, task.base.unit_index, 0U};
				reply.resize(sizeof(header) + sizeof(partial));
				std::memcpy(reply.data(), &header, sizeof(header));
				std::memcpy(reply.data() + sizeof(header), &partial, sizeof(partial));
			} else if (payload.size() == sizeof(StochasticQuadratureTask)) {
				StochasticQuadratureTask task{};
				std::memcpy(&task, payload.data(), sizeof(task));
				if (!validate_stochastic_spec(task.spec) || task.point_count == 0U) {
					return;
				}
				std::vector<StochasticQuadratureResult> results(task.point_count);
				evaluate_stochastic_quadrature_range(task.spec, task.first_point, task.point_count, results);
				job_id = task.base.job_id;
				const ComputeMessageHeader header{static_cast<uint32_t>(ComputeMessageKind::BlockResult), job_id, task.base.unit_index, 0U};
				const size_t byte_len = results.size() * sizeof(StochasticQuadratureResult);
				reply.resize(sizeof(header) + byte_len);
				std::memcpy(reply.data(), &header, sizeof(header));
				std::memcpy(reply.data() + sizeof(header), results.data(), byte_len);
			} else {
				return;
			}
		} else {
			return;
		}
		if (send_encrypted(*owner, type, job_id, reply, TransportChannel::Control)) {
			if (type == PacketType::SimulationSubStepData) {
				nbody_tasks_completed.fetch_add(1, std::memory_order_relaxed);
			} else if (type == PacketType::MonteCarloBatchData) {
				montecarlo_tasks_completed.fetch_add(1, std::memory_order_relaxed);
			}
		}
	}

	void handle_compute_packet(PeerSession& session, PacketType type, std::span<const uint8_t> payload) {
		if (payload.size() < sizeof(ComputeMessageHeader)) {
			return;
		}
		ComputeMessageHeader header{};
		std::memcpy(&header, payload.data(), sizeof(header));
		if (header.kind == static_cast<uint32_t>(ComputeMessageKind::StateChunk) && type == PacketType::SimulationSubStepData) {
			uint32_t completed = 0;
			if (session.nbody_states.ingest(payload, completed) == NBodyStateStore::IngestResult::Invalid) {
				close_session(session, DisconnectReason::ProtocolViolation);
			}
			return;
		}
		if (header.kind != static_cast<uint32_t>(ComputeMessageKind::BlockTask) || pool == nullptr) {
			return;
		}
		const auto it = sessions.find(session.peer_id);
		if (it == sessions.end()) {
			return;
		}
		std::shared_ptr<PeerSession> owner = it->second;
		std::shared_ptr<const std::vector<NBodyBodyState>> state;
		if (type == PacketType::SimulationSubStepData) {
			state = session.nbody_states.find(header.job_id);
			if (state == nullptr) {
				return;
			}
		}
		std::vector<uint8_t> copy(payload.begin(), payload.end());
		pool->enqueue([this, owner, type, state, copy]() {
			execute_compute_task(owner, type, copy, state);
		});
	}

	void handle_control_packet(PeerSession& session, PacketType type, uint64_t frame_index, std::span<const uint8_t> payload, ClusterTimePoint now) {
		switch (type) {
			case PacketType::HeartbeatPing: {
				static_cast<void>(send_encrypted(session, PacketType::HeartbeatPong, frame_index, payload, TransportChannel::Control));
				break;
			}
			case PacketType::HeartbeatPong: {
				break;
			}
			case PacketType::SynchronizeClock: {
				if (payload.size() >= sizeof(double)) {
					double request_time = 0.0;
					std::memcpy(&request_time, payload.data(), sizeof(double));
					double times[2] = {request_time, seconds_since_epoch(now)};
					static_cast<void>(send_encrypted(session, PacketType::SynchronizeClock, frame_index, bytes_of(times), TransportChannel::Control));
				}
				break;
			}
			case PacketType::CapabilitiesAdvertisement: {
				if (payload.size() >= sizeof(NodeHardwareCapabilities)) {
					NodeHardwareCapabilities master_caps{};
					std::memcpy(&master_caps, payload.data(), sizeof(NodeHardwareCapabilities));
					if (master_caps.engine_abi_signature != hardware.engine_abi_signature) {
						char msg[256];
						std::snprintf(msg, sizeof(msg), "Master version/ABI mismatch (master=0x%08X, worker=0x%08X). Please update cluster_worker or RelativisticEngine.", master_caps.engine_abi_signature, hardware.engine_abi_signature);
						set_error(msg);
						Core::log_warning(std::string("[Worker] ") + msg);
						close_session(session, DisconnectReason::AbiMismatch);
					} else if (!session.capabilities_accepted) {
						session.capabilities_accepted = true;
						std::array<uint8_t, sizeof(CapabilitiesAdvertisementWire)> wire_buf{};
						NodeAdvertisement ad{};
						ad.hardware = hardware;
						ad.role = ClusterNodeRole::Worker;
						ad.listen_port = active_listen_port.load(std::memory_order_acquire);
						ad.name = node_name;
						const size_t ad_bytes = encode_capabilities_advertisement(ad, wire_buf);
						if (ad_bytes > 0U) {
							static_cast<void>(send_encrypted(session, PacketType::CapabilitiesAdvertisement, 0U, std::span<const uint8_t>(wire_buf.data(), ad_bytes), TransportChannel::Control));
						} else {
							static_cast<void>(send_encrypted(session, PacketType::CapabilitiesAdvertisement, 0U, bytes_of(hardware), TransportChannel::Control));
						}
					}
				}
				break;
			}
			case PacketType::SimulationSubStepData:
			case PacketType::MonteCarloBatchData:
				handle_compute_packet(session, type, payload);
				break;
			case PacketType::TaskCancel: {
				if (payload.size() == sizeof(TaskCancelPayload)) {
					TaskCancelPayload cancel{};
					std::memcpy(&cancel, payload.data(), sizeof(TaskCancelPayload));
					cancel_jobs(session.peer_id, static_cast<TaskCancelScope>(cancel.scope), cancel.frame_index, cancel.tile_index);
				}
				break;
			}
			case PacketType::BodyCatalogChunk: {
				uint32_t completed_frame = 0;
				std::vector<Render::GpuBodyData> completed_bodies;
				const auto result = session.catalogs.ingest(payload, completed_frame, completed_bodies);
				if (result == BodyCatalogStore::IngestResult::Invalid) {
					close_session(session, DisconnectReason::ProtocolViolation);
				} else if (result == BodyCatalogStore::IngestResult::Completed) {
					auto ptr = std::make_shared<const std::vector<Render::GpuBodyData>>(std::move(completed_bodies));
					session.catalogs.publish(completed_frame, std::move(ptr));
					catalogs_received.fetch_add(1, std::memory_order_relaxed);
					
					prune_cancelled_waiting(session);
					auto& waiting = session.waiting;
					for (auto it = waiting.begin(); it != waiting.end();) {
						if (it->job->frame_index <= completed_frame || (it->job->payload.header.flags & kTileTaskFlagReuseLatestBodies) != 0U) {
							it->job->bodies = session.catalogs.find(it->job->frame_index);
							if (it->job->bodies == nullptr) {
								it->job->bodies = session.catalogs.latest();
							}
							launch_job(it->job);
							it = waiting.erase(it);
						} else {
							++it;
						}
					}
				}
				break;
			}
			default:
				break;
		}
	}

	void handle_data_packet(PeerSession& session, PacketType type, uint64_t frame_index, std::span<const uint8_t> payload, ClusterTimePoint now) {
		if (type == PacketType::TaskAssignment) {
			auto job = std::make_shared<TileJob>();
			job->session = sessions[session.peer_id];
			job->frame_index = static_cast<uint32_t>(frame_index);
			if (!deserialize_render_tile_task(payload, job->payload)) {
				tiles_rejected.fetch_add(1, std::memory_order_relaxed);
				return;
			}
			if (session.latest_frame < frame_index || !session.has_frame) {
				session.latest_frame = static_cast<uint32_t>(frame_index);
				session.has_frame = true;
				cancel_jobs(session.peer_id, TaskCancelScope::UpToFrame, session.latest_frame - 1U, 0U);
				prune_cancelled_waiting(session);
			}

			{
				std::lock_guard<std::mutex> lock(jobs_mutex);
				if (jobs.size() >= kMaximumQueuedTiles) {
					tiles_rejected.fetch_add(1, std::memory_order_relaxed);
					return;
				}
				jobs.emplace(JobKey{session.peer_id, job->frame_index, job->payload.header.tile_index}, job);
			}

			tiles_received.fetch_add(1, std::memory_order_relaxed);
			session.in_flight.fetch_add(1, std::memory_order_relaxed);

			const bool needs_bodies = (job->payload.header.flags & kTileTaskFlagNoBodies) == 0U;
			if (needs_bodies) {
				job->bodies = session.catalogs.find(job->frame_index);
				if (job->bodies == nullptr && (job->payload.header.flags & kTileTaskFlagReuseLatestBodies) != 0U) {
					job->bodies = session.catalogs.latest();
				}
				if (job->bodies == nullptr) {
					WaitingJob waiting{};
					waiting.job = job;
					waiting.deadline = now + kWaitingJobLifetime;
					session.waiting.push_back(std::move(waiting));
					return;
				}
			}
			launch_job(job);
		}
	}

	void handle_unauthenticated_packet(PeerSession& session, PacketType type, std::span<const uint8_t> payload, ClusterTimePoint now) {
		static_cast<void>(now);
		if (type == PacketType::NodeAuthentication && session.phase == SessionPhase::ServerAwaitAuthentication) {
			if (payload.size() != 32U) {
				close_session(session, DisconnectReason::AuthenticationFailed);
				return;
			}
			std::span<const uint8_t, 32> client_pub(payload.data(), 32);
			session.session_identifier = random_session_identifier();
			if (!session.channel.perform_handshake_server(client_pub, session.identity.private_key, options.auth_token)) {
				close_session(session, DisconnectReason::AuthenticationFailed);
				return;
			}
			session.phase = SessionPhase::ServerAwaitProof;
			static_cast<void>(send_plain(session, PacketType::NodeAuthChallenge, bytes_of(session.identity.public_key)));

		} else if (type == PacketType::NodeAuthChallenge && session.phase == SessionPhase::ClientAwaitChallenge) {
			if (payload.size() != 32U) {
				close_session(session, DisconnectReason::ProtocolViolation);
				return;
			}
			std::span<const uint8_t, 32> server_pub(payload.data(), 32);
			if (!session.channel.perform_handshake_client(server_pub, session.identity.private_key, options.auth_token)) {
				close_session(session, DisconnectReason::AuthenticationFailed);
				return;
			}
			AuthenticationProofPayload proof{};
			proof.role = static_cast<uint32_t>(ClusterNodeRole::Worker);
			proof.instance_identifier = instance_identifier;
			session.phase = SessionPhase::ClientAwaitAcknowledgement;
			static_cast<void>(send_encrypted(session, PacketType::NodeAuthResponse, 0U, bytes_of(proof), TransportChannel::Control));

		} else {
			close_session(session, DisconnectReason::ProtocolViolation);
		}
	}

	void run_event_loop() {
		Core::Diagnostics::set_thread_name("worker-net");
		loop_running.store(true, std::memory_order_release);
		while (!stop_requested()) {
			const ClusterTimePoint now = ClusterClock::now();

			{
				std::vector<DiscoveryEvent> disc_events;
				discovery.drain_events(disc_events);
				if (!disc_events.empty()) {
					std::lock_guard<std::mutex> lock(state_mutex);
					for (const auto& de : disc_events) {
						if (de.type == DiscoveryEventType::PeerLost) {
							discovered_masters_map.erase(de.peer.instance_identifier);
						} else if (de.peer.role == ClusterNodeRole::Master || de.peer.role == ClusterNodeRole::Hybrid) {
							discovered_masters_map[de.peer.instance_identifier] = de.peer;
						}
					}
				}
			}

			{
				std::lock_guard<std::mutex> lock(state_mutex);
				if (pending_master_connect) {
					pending_master_connect = false;
					options.master_host = pending_master_host;
					options.master_port = pending_master_port;
					outbound_peer = kInvalidPeerId;
					next_connect_attempt = now;
				} else if (options.auto_connect_discovered && !options.has_master() && sessions.empty() && outbound_peer == kInvalidPeerId && now >= next_connect_attempt) {
					for (const auto& [id, peer] : discovered_masters_map) {
						if (peer.abi_signature == hardware.engine_abi_signature && !peer.address.empty() && peer.service_port != 0U) {
							options.master_host = peer.address;
							options.master_port = peer.service_port;
							Core::log_info("[Worker] Auto-connecting to discovered master '" + peer.name + "' at " + peer.address + ":" + std::to_string(peer.service_port));
							break;
						}
					}
				}
			}

			if (options.has_master() && sessions.empty() && outbound_peer == kInvalidPeerId && now >= next_connect_attempt) {
				const auto maybe_peer = transport.connect(TransportEndpoint{options.master_host, options.master_port});
				if (maybe_peer.has_value()) {
					outbound_peer = *maybe_peer;
				}
				next_connect_attempt = now + std::chrono::milliseconds(options.reconnect_interval_ms);
			}

			size_t events_handled = 0;
			TransportEvent event{};
			thread_local std::vector<uint8_t> wire_receive_buffer(kMaximumTransportPacketBytes, 0U);
			const std::span<uint8_t> wire_span(wire_receive_buffer);

			while (events_handled < kMaximumEventBurst && transport.poll(event, wire_span, 0U)) {
				++events_handled;
				if (event.type == TransportEventType::Connected) {
					on_peer_connected(event.peer_id);
					if (auto it = sessions.find(event.peer_id); it != sessions.end() && it->second->initiated) {
						static_cast<void>(send_plain(*it->second, PacketType::NodeAuthentication, bytes_of(it->second->identity.public_key)));
					}
				} else if (event.type == TransportEventType::Disconnected) {
					if (event.disconnect_reason != 0U) {
						const char* reason_text = describe_disconnect_reason(event.disconnect_reason);
						if (event.disconnect_reason != static_cast<uint32_t>(DisconnectReason::Shutdown)
							&& event.disconnect_reason != static_cast<uint32_t>(DisconnectReason::Requested)
							&& event.disconnect_reason != static_cast<uint32_t>(DisconnectReason::RekeyRequired)) {
							set_error(std::string("Disconnected by master: ") + reason_text);
						}
						if (event.disconnect_reason == static_cast<uint32_t>(DisconnectReason::RekeyRequired)) {
							next_connect_attempt = now;
						}
						Core::log_warning("[Worker] Disconnected from peer " + std::to_string(event.peer_id) + ": " + reason_text + ".");
					}
					if (event.peer_id == outbound_peer) {
						outbound_peer = kInvalidPeerId;
					}
					on_peer_disconnected(event.peer_id);
				} else if (event.type == TransportEventType::Received) {
					bytes_received.fetch_add(event.payload_bytes, std::memory_order_relaxed);
					auto it = sessions.find(event.peer_id);
					if (it == sessions.end() || event.truncated || event.payload_bytes < sizeof(PacketEnvelope)) {
						continue;
					}
					PeerSession& session = *it->second;
					PacketEnvelope envelope{};
					std::memcpy(&envelope, wire_receive_buffer.data(), sizeof(PacketEnvelope));
					if (!envelope.is_valid_magic()) {
						continue;
					}

					const size_t payload_size = event.payload_bytes - sizeof(PacketEnvelope);
					if (payload_size != envelope.payload_bytes || plain_buffer.size() < payload_size) {
						continue;
					}
					const std::span<const uint8_t> ciphertext(wire_receive_buffer.data() + sizeof(PacketEnvelope), payload_size);
					const std::span<uint8_t> plaintext(plain_buffer.data(), payload_size);
					const std::span<const uint8_t, 16> tag(envelope.authentication_tag);

					if (session.phase == SessionPhase::ServerAwaitAuthentication || session.phase == SessionPhase::ClientAwaitChallenge) {
						handle_unauthenticated_packet(session, envelope.type, ciphertext, now);
					} else {
						const auto ch = static_cast<uint8_t>(event.channel);
						if (!session.channel.verify_and_decrypt_packet(envelope.authenticated_header(), envelope.packet_sequence, ciphertext, tag, plaintext, ch)) {
							++session.integrity_failures;
							packets_rejected.fetch_add(1, std::memory_order_relaxed);
							if (session.integrity_failures > kMaximumIntegrityFailures) {
								close_session(session, DisconnectReason::AuthenticationFailed);
							}
							continue;
						}
						session.integrity_failures = 0;

						if (session.phase == SessionPhase::ServerAwaitProof && envelope.type == PacketType::NodeAuthResponse) {
							session.phase = SessionPhase::Established;
							session.established_at = now;
							sessions_accepted.fetch_add(1, std::memory_order_relaxed);
							Core::log_info("[Worker] Master authenticated on inbound peer " + std::to_string(session.peer_id) + ".");
						} else if (session.phase == SessionPhase::ClientAwaitAcknowledgement && (envelope.type == PacketType::NodeAuthResponse || envelope.type == PacketType::CapabilitiesAdvertisement)) {
							session.phase = SessionPhase::Established;
							session.established_at = now;
							sessions_accepted.fetch_add(1, std::memory_order_relaxed);
							Core::log_info("[Worker] Successfully connected and authenticated with master (peer " + std::to_string(session.peer_id) + "). Ready for compute tasks.");
							if (envelope.type != PacketType::CapabilitiesAdvertisement) {
								std::array<uint8_t, sizeof(CapabilitiesAdvertisementWire)> wire_buf{};
								NodeAdvertisement ad{};
								ad.hardware = hardware;
								ad.role = ClusterNodeRole::Worker;
								ad.listen_port = active_listen_port.load(std::memory_order_acquire);
								ad.name = node_name;
								const size_t ad_bytes = encode_capabilities_advertisement(ad, wire_buf);
								if (ad_bytes > 0U) {
									static_cast<void>(send_encrypted(session, PacketType::CapabilitiesAdvertisement, 0U, std::span<const uint8_t>(wire_buf.data(), ad_bytes), TransportChannel::Control));
								} else {
									static_cast<void>(send_encrypted(session, PacketType::CapabilitiesAdvertisement, 0U, bytes_of(hardware), TransportChannel::Control));
								}
								session.capabilities_accepted = true;
							}
						}
						if (session.phase == SessionPhase::Established) {
							if (event.channel == TransportChannel::TileData) {
								handle_data_packet(session, envelope.type, envelope.frame_index, plaintext, now);
							} else {
								handle_control_packet(session, envelope.type, envelope.frame_index, plaintext, now);
							}
						}
					}
				}
			}

			if (events_handled == 0) {
				std::this_thread::sleep_for(std::chrono::milliseconds(kPollSliceMs));
			}

			for (auto& [peer, session] : sessions) {
				if (session->phase != SessionPhase::Established) {
					if (seconds_since_epoch(now) - seconds_since_epoch(session->created_at) > kHandshakeTimeoutMs / 1000.0) {
						close_session(*session, DisconnectReason::HandshakeTimeout);
					}
					continue;
				}
				if (session->rekey_required.load(std::memory_order_acquire)) {
					close_session(*session, DisconnectReason::RekeyRequired);
					continue;
				}
				
				if (!session->waiting.empty()) {
					prune_cancelled_waiting(*session);
					auto& waiting = session->waiting;
					for (auto it = waiting.begin(); it != waiting.end();) {
						if (now >= it->deadline) {
							tiles_expired.fetch_add(1, std::memory_order_relaxed);
							release_job(it->job);
							it = waiting.erase(it);
						} else {
							++it;
						}
					}
				}
			}
			{
				std::vector<WorkerSessionInfo> snap;
				snap.reserve(sessions.size());
				for (const auto& [peer, session] : sessions) {
					WorkerSessionInfo info{};
					info.peer_id = peer;
					info.address = transport.peer_address(peer);
					info.initiated = session->initiated;
					info.established = (session->phase == SessionPhase::Established);
					info.in_flight = session->in_flight.load(std::memory_order_relaxed);
					const PeerStatistics ps = transport.peer_statistics(peer);
					if (ps.valid) {
						info.round_trip_ms = ps.round_trip_time_ms;
						info.packet_loss_fraction = ps.packet_loss_fraction;
						info.packets_sent = ps.packets_sent;
						info.packets_lost = ps.packets_lost;
					}
					snap.push_back(std::move(info));
				}
				std::lock_guard<std::mutex> lock(state_mutex);
				session_snapshots = std::move(snap);
			}
			active_sessions.store(sessions.size(), std::memory_order_relaxed);
		}
		{
			std::lock_guard<std::mutex> lock(state_mutex);
			session_snapshots.clear();
		}
		active_sessions.store(0, std::memory_order_relaxed);
		loop_running.store(false, std::memory_order_release);
	}
};

ClusterWorkerService::ClusterWorkerService(const WorkerOptions& options)
	: impl_(std::make_unique<Impl>(options)) {}

ClusterWorkerService::~ClusterWorkerService() = default;

void ClusterWorkerService::bind_stop_flag(const std::atomic<bool>* flag) noexcept {
	impl_->external_stop = flag;
}

bool ClusterWorkerService::start() {
	return impl_->initialize();
}

void ClusterWorkerService::run() {
	if (impl_->started) {
		impl_->run_event_loop();
	}
}

void ClusterWorkerService::request_stop() noexcept {
	impl_->stop.store(true, std::memory_order_relaxed);
}

bool ClusterWorkerService::is_running() const noexcept {
	return impl_->started && impl_->loop_running.load(std::memory_order_acquire);
}

uint16_t ClusterWorkerService::bound_listen_port() const noexcept {
	return impl_->active_listen_port.load(std::memory_order_acquire);
}

bool ClusterWorkerService::gpu_available() const noexcept {
	return impl_->renderer != nullptr && impl_->renderer->gpu_available();
}

std::string ClusterWorkerService::gpu_description() const {
	return (impl_->renderer != nullptr) ? impl_->renderer->gpu_description() : std::string("none");
}

size_t ClusterWorkerService::active_session_count() const noexcept {
	return impl_->active_sessions.load(std::memory_order_relaxed);
}

std::vector<DiscoveredPeer> ClusterWorkerService::discovered_masters() const {
	std::lock_guard<std::mutex> lock(impl_->state_mutex);
	std::vector<DiscoveredPeer> result;
	result.reserve(impl_->discovered_masters_map.size());
	for (const auto& [id, peer] : impl_->discovered_masters_map) {
		result.push_back(peer);
	}
	return result;
}

std::vector<WorkerSessionInfo> ClusterWorkerService::active_sessions_info() const {
	std::lock_guard<std::mutex> lock(impl_->state_mutex);
	return impl_->session_snapshots;
}

uint32_t ClusterWorkerService::abi_signature() const noexcept {
	return impl_->hardware.engine_abi_signature;
}

double ClusterWorkerService::performance_weight() const noexcept {
	return static_cast<double>(impl_->hardware.relative_performance_weight);
}

size_t ClusterWorkerService::thread_count() const noexcept {
	return impl_->configured_threads;
}

void ClusterWorkerService::trigger_discovery_announce() noexcept {
	impl_->discovery.announce_now();
}

bool ClusterWorkerService::connect_to_master(const std::string& host, uint16_t port) {
	if (host.empty() || port == 0U) {
		return false;
	}
	std::lock_guard<std::mutex> lock(impl_->state_mutex);
	impl_->pending_master_host = host;
	impl_->pending_master_port = port;
	impl_->pending_master_connect = true;
	return true;
}

WorkerStatistics ClusterWorkerService::statistics() const noexcept {
	WorkerStatistics stats{};
	stats.sessions_accepted = impl_->sessions_accepted.load(std::memory_order_relaxed);
	stats.tiles_received = impl_->tiles_received.load(std::memory_order_relaxed);
	stats.tiles_completed = impl_->tiles_completed.load(std::memory_order_relaxed);
	stats.tiles_cancelled = impl_->tiles_cancelled.load(std::memory_order_relaxed);
	stats.tiles_rejected = impl_->tiles_rejected.load(std::memory_order_relaxed);
	stats.tiles_expired = impl_->tiles_expired.load(std::memory_order_relaxed);
	stats.tiles_on_gpu = impl_->tiles_on_gpu.load(std::memory_order_relaxed);
	stats.tiles_on_cpu = impl_->tiles_on_cpu.load(std::memory_order_relaxed);
	stats.packets_rejected = impl_->packets_rejected.load(std::memory_order_relaxed);
	stats.catalogs_received = impl_->catalogs_received.load(std::memory_order_relaxed);
	stats.nbody_tasks_completed = impl_->nbody_tasks_completed.load(std::memory_order_relaxed);
	stats.montecarlo_tasks_completed = impl_->montecarlo_tasks_completed.load(std::memory_order_relaxed);
	stats.bytes_sent = impl_->bytes_sent.load(std::memory_order_relaxed);
	stats.bytes_received = impl_->bytes_received.load(std::memory_order_relaxed);
	const auto elapsed_sec = std::chrono::duration_cast<std::chrono::seconds>(ClusterClock::now() - impl_->epoch).count();
	stats.uptime_seconds = static_cast<uint64_t>(std::max<long long>(elapsed_sec, 0LL));
	const uint64_t total_us = impl_->total_tile_time_us.load(std::memory_order_relaxed);
	stats.avg_tile_execution_ms = (stats.tiles_completed > 0ULL) ? (static_cast<double>(total_us) / static_cast<double>(stats.tiles_completed)) * 1.0e-3 : 0.0;
	stats.last_tile_execution_ms = static_cast<double>(impl_->last_tile_time_us.load(std::memory_order_relaxed)) * 1.0e-3;
	return stats;
}

std::string ClusterWorkerService::last_error() const {
	std::lock_guard<std::mutex> lock(impl_->error_mutex);
	return impl_->error;
}

WorkerStartupProgress ClusterWorkerService::startup_progress() const {
	std::lock_guard<std::mutex> lock(impl_->startup_progress_mutex);
	WorkerStartupProgress snapshot = impl_->startup_progress_state;
	if (snapshot.active) {
		snapshot.elapsed_seconds = seconds_between(impl_->startup_begin_time, ClusterClock::now());
	}
	return snapshot;
}

}
