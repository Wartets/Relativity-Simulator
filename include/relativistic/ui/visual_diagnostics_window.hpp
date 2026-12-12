#pragma once

#include <imgui.h>
#include <implot.h>
#include "relativistic/core/math/riemann.hpp"
#include "relativistic/core/math/tensor_ops.hpp"
#include "relativistic/metrics/bardeen_shadow.hpp"
#include "relativistic/metrics/kerr.hpp"
#include "relativistic/metrics/null_cone_quantum.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include "relativistic/units/unit_system.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <numbers>
#include <algorithm>
#include <stop_token>
#include <string>
#include <thread>

namespace Relativistic::UI {

class VisualDiagnosticsWindow {
private:
	bool is_open_{true};
	Orchestrator::SimulationOrchestrator<1024>& orchestrator_;

	static constexpr size_t kProfileSamples = 48;

	struct DiagRequest {
		double mass{1.0};
		double spin{0.0};
		double radius{10.0};
		double theta{1.5707963267948966};
		double phi{0.0};
		double c_sim{1.0};
		double g_sim{1.0};
		double hbar_sim{1.0};
		double quantum_gamma0{1.0};
		double quantum_alpha_loop{1.0};
		double quantum_chi_anom{0.0};
		double quantum_l_planck{0.2};
		bool is_quantum{false};
		bool refresh_profile{true};
		bool valid{false};
	};

	struct DiagSnapshot {
		Core::MetricTensor<double> metric{};
		double kretschmann{0.0};
		double ricci_scalar{0.0};
		double metric_determinant{0.0};
		std::array<double, kProfileSamples> profile_radius{};
		std::array<double, kProfileSamples> profile_log_kretschmann{};
		std::array<double, kProfileSamples> profile_log_ricci{};
		bool valid{false};
	};

	double last_diag_eval_{-1.0};
	double last_mass_{-1.0};
	double last_spin_{-1.0};
	double last_r_{-1.0};
	double last_theta_{-1.0};
	double last_quantum_gamma0_{-1.0};
	double last_quantum_alpha_{-1.0};
	double last_quantum_chi_{-1.0};
	double last_quantum_lp_{-1.0};
	bool last_is_quantum_{false};

	Core::MetricTensor<double> cached_metric_{};
	double cached_kretschmann_{0.0};
	double cached_ricci_scalar_{0.0};
	double cached_metric_determinant_{0.0};
	std::array<double, kProfileSamples> profile_radius_{};
	std::array<double, kProfileSamples> profile_log_kretschmann_{};
	std::array<double, kProfileSamples> profile_log_ricci_{};
	bool profile_valid_{false};
	double profile_mass_{-1.0};
	double profile_spin_{-1.0};
	double profile_quantum_gamma0_{-1.0};
	double profile_quantum_alpha_{-1.0};
	double profile_quantum_chi_{-1.0};
	double profile_quantum_lp_{-1.0};
	bool profile_is_quantum_{false};

	mutable std::mutex worker_mutex_{};
	std::condition_variable worker_cv_{};
	DiagRequest pending_request_{};
	DiagSnapshot worker_snapshot_{};
	std::atomic<bool> worker_running_{true};
	std::jthread worker_thread_{};

	static void compute_radial_profile(
		const DiagRequest& req,
		std::array<double, kProfileSamples>& out_radius,
		std::array<double, kProfileSamples>& out_log_kretschmann,
		std::array<double, kProfileSamples>& out_log_ricci
	) noexcept {
		if (req.is_quantum) {
			const Metrics::NullConeQuantumMetric<double> q_metric(
				req.mass,
				req.quantum_gamma0,
				req.quantum_alpha_loop,
				req.quantum_chi_anom,
				req.quantum_l_planck,
				req.c_sim,
				req.g_sim
			);
			const double r_min = 0.0;
			const double r_max = std::max(60.0 * req.mass, q_metric.core_radius() * 10.0);

			for (size_t i = 0; i < kProfileSamples; ++i) {
				const double t = static_cast<double>(i) / static_cast<double>(kProfileSamples - 1);
				const double r = r_min + t * (r_max - r_min);
				out_radius[i] = r;
				const double k_val = q_metric.kretschmann_invariant(r);
				const double r_val = q_metric.ricci_scalar(r);
				out_log_kretschmann[i] = std::log10(std::max(std::abs(k_val), 1e-30));
				out_log_ricci[i] = std::log10(std::max(std::abs(r_val), 1e-30));
			}
		} else {
			Metrics::KerrMetric<double> metric(req.mass, req.spin, 1.0, 1.0);
			const double r_h = metric.outer_horizon_radius();
			const double r_min = std::max(r_h * 1.05, req.mass * 0.05);
			const double r_max = std::max(r_min * 2.0, 60.0 * req.mass);
			const bool near_schwarzschild = std::abs(req.spin) < 1e-9 * std::max(req.mass, 1e-6);

			for (size_t i = 0; i < kProfileSamples; ++i) {
				const double t = static_cast<double>(i) / static_cast<double>(kProfileSamples - 1);
				const double r = r_min + t * (r_max - r_min);
				out_radius[i] = r;

				if (near_schwarzschild) {
					const double k1 = 48.0 * req.mass * req.mass / std::pow(r, 6.0);
					out_log_kretschmann[i] = std::log10(std::max(k1, 1e-30));
					out_log_ricci[i] = std::log10(1e-30);
				} else {
					Core::FourVector<double> pos(0.0, r, std::numbers::pi_v<double> * 0.5, 0.0);
					const auto R_tensor = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_riemann(metric, pos);
					const auto g = metric.metric_tensor(pos);
					const auto inv_g = metric.inverse_metric(pos);
					const auto ricci = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_ricci_tensor(R_tensor);
					const double r_scalar = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_ricci_scalar(ricci, inv_g);
					const double k1 = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_kretschmann_invariant(R_tensor, g, inv_g);
					out_log_kretschmann[i] = std::log10(std::max(std::abs(k1), 1e-30));
					out_log_ricci[i] = std::log10(std::max(std::abs(r_scalar), 1e-30));
				}
			}
		}
	}

	[[nodiscard]] static DiagSnapshot compute_diag_snapshot(const DiagRequest& req, const DiagSnapshot& prev) noexcept {
		DiagSnapshot out = prev;
		const double r_safe = std::max(req.radius, 2.05 * req.mass);
		Core::FourVector<double> pos(0.0, r_safe, req.theta, req.phi);

		if (req.is_quantum) {
			const Metrics::NullConeQuantumMetric<double> q_metric(
				req.mass,
				req.quantum_gamma0,
				req.quantum_alpha_loop,
				req.quantum_chi_anom,
				req.quantum_l_planck,
				req.c_sim,
				req.g_sim,
				req.hbar_sim
			);
			out.metric = q_metric.metric_tensor(pos);
			out.metric_determinant = Core::determinant_4x4(out.metric);
			out.kretschmann = q_metric.kretschmann_invariant(r_safe);
			out.ricci_scalar = q_metric.ricci_scalar(r_safe);
		} else {
			Metrics::KerrMetric<double> metric(req.mass, req.spin, 1.0, 1.0);
			out.metric = metric.metric_tensor(pos);
			out.metric_determinant = Core::determinant_4x4(out.metric);

			if (std::abs(req.spin) < 1e-12) {
				out.kretschmann = 48.0 * req.mass * req.mass / std::pow(r_safe, 6.0);
				out.ricci_scalar = 0.0;
			} else {
				const auto R_tensor = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_riemann(metric, pos);
				const auto inv_g = metric.inverse_metric(pos);
				const auto ricci = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_ricci_tensor(R_tensor);
				out.ricci_scalar = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_ricci_scalar(ricci, inv_g);
				out.kretschmann = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_kretschmann_invariant(R_tensor, out.metric, inv_g);
			}
		}

		if (req.refresh_profile || !out.valid) {
			compute_radial_profile(req, out.profile_radius, out.profile_log_kretschmann, out.profile_log_ricci);
		}
		out.valid = true;
		return out;
	}

	void worker_loop(std::stop_token st) noexcept {
		while (!st.stop_requested() && worker_running_.load(std::memory_order_acquire)) {
			DiagRequest req{};
			DiagSnapshot prev{};
			{
				std::unique_lock<std::mutex> lock(worker_mutex_);
				worker_cv_.wait(lock, [&]() {
					return st.stop_requested() || !worker_running_.load(std::memory_order_acquire) || pending_request_.valid;
				});
				if (st.stop_requested() || !worker_running_.load(std::memory_order_acquire)) {
					break;
				}
				req = pending_request_;
				pending_request_.valid = false;
				prev = worker_snapshot_;
			}
			const DiagSnapshot next = compute_diag_snapshot(req, prev);
			{
				std::lock_guard<std::mutex> lock(worker_mutex_);
				worker_snapshot_ = next;
			}
		}
	}

public:
	explicit VisualDiagnosticsWindow(Orchestrator::SimulationOrchestrator<1024>& orchestrator)
		: orchestrator_(orchestrator) {
		worker_thread_ = std::jthread([this](std::stop_token st) {
			worker_loop(st);
		});
	}

	~VisualDiagnosticsWindow() noexcept {
		worker_running_.store(false, std::memory_order_release);
		worker_cv_.notify_all();
		worker_thread_.request_stop();
		if (worker_thread_.joinable()) {
			worker_thread_.join();
		}
	}

	VisualDiagnosticsWindow(const VisualDiagnosticsWindow&) = delete;
	VisualDiagnosticsWindow& operator=(const VisualDiagnosticsWindow&) = delete;

	[[nodiscard]] bool& open_state() noexcept {
		return is_open_;
	}

	void render() {
		if (!is_open_) return;

		ImGui::SetNextWindowPos(ImVec2(28.0f, 280.0f), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(420.0f, 460.0f), ImGuiCond_FirstUseEver);

		if (!ImGui::Begin("Curvature Diagnostics & Tensor Inspector", &is_open_)) {
			ImGui::End();
			return;
		}

		const auto& cam = orchestrator_.camera();
		const auto& params = orchestrator_.parameters();
		const double cur_time = ImGui::GetTime();

		const bool is_quantum = (orchestrator_.active_metric_name() == "NullConeQuantum" || orchestrator_.active_metric_name().find("Null-Cone") != std::string::npos || orchestrator_.active_metric_name().find("Quantum") != std::string::npos);
		const double r_safe = std::max(cam.radius, 2.05 * params.mass);
		Metrics::KerrMetric<double> metric(params.mass, params.spin, 1.0, 1.0);
		Metrics::NullConeQuantumMetric<double> q_metric(
			params.mass,
			params.quantum_gamma0,
			params.quantum_alpha_loop,
			params.quantum_chi_anom,
			params.quantum_l_planck,
			orchestrator_.constants_engine().sim_speed_of_light(),
			orchestrator_.constants_engine().sim_gravitational_constant(),
			orchestrator_.constants_engine().sim_reduced_planck()
		);
		Core::FourVector<double> pos(0.0, r_safe, cam.theta, cam.phi);

		const double min_interval = (params.diagnostics_update_rate_hz > 0.0) ? (1.0 / params.diagnostics_update_rate_hz) : 0.0;
		const bool quantum_params_changed = (params.quantum_gamma0 != last_quantum_gamma0_ || params.quantum_alpha_loop != last_quantum_alpha_ || params.quantum_chi_anom != last_quantum_chi_ || params.quantum_l_planck != last_quantum_lp_);
		const bool local_changed = (params.mass != last_mass_ || params.spin != last_spin_ || std::abs(cam.radius - last_r_) > 0.05 || std::abs(cam.theta - last_theta_) > 1e-4 || is_quantum != last_is_quantum_ || quantum_params_changed);
		const bool profile_quantum_changed = (params.quantum_gamma0 != profile_quantum_gamma0_ || params.quantum_alpha_loop != profile_quantum_alpha_ || params.quantum_chi_anom != profile_quantum_chi_ || params.quantum_l_planck != profile_quantum_lp_);
		const bool need_profile = !profile_valid_ || profile_mass_ != params.mass || profile_spin_ != params.spin || profile_is_quantum_ != is_quantum || profile_quantum_changed;
		const bool rate_elapsed = (last_diag_eval_ < 0.0) || ((cur_time - last_diag_eval_) >= min_interval);

		if ((last_diag_eval_ < 0.0) || need_profile || (local_changed && rate_elapsed) || (min_interval == 0.0)) {
			last_diag_eval_ = cur_time;
			last_mass_ = params.mass;
			last_spin_ = params.spin;
			last_r_ = cam.radius;
			last_theta_ = cam.theta;
			last_is_quantum_ = is_quantum;
			last_quantum_gamma0_ = params.quantum_gamma0;
			last_quantum_alpha_ = params.quantum_alpha_loop;
			last_quantum_chi_ = params.quantum_chi_anom;
			last_quantum_lp_ = params.quantum_l_planck;

			if (need_profile) {
				profile_valid_ = true;
				profile_mass_ = params.mass;
				profile_spin_ = params.spin;
				profile_is_quantum_ = is_quantum;
				profile_quantum_gamma0_ = params.quantum_gamma0;
				profile_quantum_alpha_ = params.quantum_alpha_loop;
				profile_quantum_chi_ = params.quantum_chi_anom;
				profile_quantum_lp_ = params.quantum_l_planck;
			}

			DiagRequest req{};
			req.mass = params.mass;
			req.spin = params.spin;
			req.radius = cam.radius;
			req.theta = cam.theta;
			req.phi = cam.phi;
			req.c_sim = orchestrator_.constants_engine().sim_speed_of_light();
			req.g_sim = orchestrator_.constants_engine().sim_gravitational_constant();
			req.hbar_sim = orchestrator_.constants_engine().sim_reduced_planck();
			req.quantum_gamma0 = params.quantum_gamma0;
			req.quantum_alpha_loop = params.quantum_alpha_loop;
			req.quantum_chi_anom = params.quantum_chi_anom;
			req.quantum_l_planck = params.quantum_l_planck;
			req.is_quantum = is_quantum;
			req.refresh_profile = need_profile;
			req.valid = true;

			if (params.async_ui_diagnostics) {
				{
					std::lock_guard<std::mutex> lock(worker_mutex_);
					pending_request_ = req;
				}
				worker_cv_.notify_one();
			} else {
				DiagSnapshot prev{};
				{
					std::lock_guard<std::mutex> lock(worker_mutex_);
					prev = worker_snapshot_;
				}
				const DiagSnapshot next = compute_diag_snapshot(req, prev);
				std::lock_guard<std::mutex> lock(worker_mutex_);
				worker_snapshot_ = next;
			}
		}

		DiagSnapshot snap_data{};
		{
			std::lock_guard<std::mutex> lock(worker_mutex_);
			snap_data = worker_snapshot_;
		}
		if (!snap_data.valid) {
			DiagRequest init_req{};
			init_req.mass = params.mass;
			init_req.spin = params.spin;
			init_req.radius = cam.radius;
			init_req.theta = cam.theta;
			init_req.phi = cam.phi;
			init_req.c_sim = orchestrator_.constants_engine().sim_speed_of_light();
			init_req.g_sim = orchestrator_.constants_engine().sim_gravitational_constant();
			init_req.hbar_sim = orchestrator_.constants_engine().sim_reduced_planck();
			init_req.quantum_gamma0 = params.quantum_gamma0;
			init_req.quantum_alpha_loop = params.quantum_alpha_loop;
			init_req.quantum_chi_anom = params.quantum_chi_anom;
			init_req.quantum_l_planck = params.quantum_l_planck;
			init_req.is_quantum = is_quantum;
			init_req.refresh_profile = true;
			init_req.valid = true;
			snap_data = compute_diag_snapshot(init_req, snap_data);
			std::lock_guard<std::mutex> lock(worker_mutex_);
			if (!worker_snapshot_.valid) {
				worker_snapshot_ = snap_data;
			} else {
				snap_data = worker_snapshot_;
			}
		}
		cached_metric_ = snap_data.metric;
		cached_metric_determinant_ = snap_data.metric_determinant;
		cached_kretschmann_ = snap_data.kretschmann;
		cached_ricci_scalar_ = snap_data.ricci_scalar;
		profile_radius_ = snap_data.profile_radius;
		profile_log_kretschmann_ = snap_data.profile_log_kretschmann;
		profile_log_ricci_ = snap_data.profile_log_ricci;

		const double r_plus = is_quantum ? q_metric.outer_horizon_radius() : metric.outer_horizon_radius();

		const auto& unit_prefs = orchestrator_.unit_preferences();
		const double length_scale_m = orchestrator_.constants_engine().length_scale();
		const std::string r_disp = Units::format_distance(cam.radius * length_scale_m, unit_prefs.distance);
		const std::string theta_disp = Units::format_angle(cam.theta, unit_prefs.angle);
		const std::string phi_disp = Units::format_angle(cam.phi, unit_prefs.angle);

		ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "Active Model: %s", orchestrator_.active_metric_name().c_str());
		ImGui::Text("Observer Position: r = %s, theta = %s, phi = %s", r_disp.c_str(), theta_disp.c_str(), phi_disp.c_str());
		render_setting_tooltip("Current camera position in geometrized Boyer-Lindquist-style coordinates, converted to physical user units. Curvature quantities below are evaluated at this point.");

		ImGui::Separator();
		ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "Local Curvature Invariants");
		ImGui::Text("Kretschmann Invariant (K = R_abcd R^abcd): %.6e", cached_kretschmann_);
		render_setting_tooltip("Quadratic curvature scalar independent of coordinate choice. Diverges as r approaches 0, giving a coordinate-free measure of tidal stress at the observer's location.");
		ImGui::Text("Ricci Scalar Curvature (R): %.6e", cached_ricci_scalar_);
		render_setting_tooltip("Trace of the Ricci tensor. Vanishes identically in vacuum solutions such as Schwarzschild and Kerr; a nonzero value here reflects residual numerical error from the finite-difference Christoffel evaluation.");
		ImGui::Text("Metric Determinant (det g): %.6e", cached_metric_determinant_);
		render_setting_tooltip("Determinant of the local metric tensor. Its square root enters the invariant spacetime volume element used in conserved-flux integrals.");
		ImGui::Text("Hamiltonian Constraint Residual: %.6e", std::abs(cached_ricci_scalar_));
		render_setting_tooltip("Vacuum Einstein equations require R = 0 everywhere outside matter. This residual reports how far the numerical evaluation deviates from that constraint at the current step.");

		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.6f, 1.0f), "Horizon and Orbit Structure");

		if (is_quantum) {
			const double r0 = q_metric.core_radius();
			const bool has_horiz = q_metric.has_horizon();
			const double r_minus = q_metric.inner_horizon_radius();
			const double r_ph = q_metric.photon_sphere_radius();
			const double b_crit = q_metric.critical_impact_parameter();
			const double r_isco = q_metric.isco_radius();
			const double k_limit = q_metric.central_kretschmann_limit();

			const std::string r0_disp = Units::format_distance(r0 * length_scale_m, unit_prefs.distance);
			const std::string r_ph_disp = Units::format_distance(r_ph * length_scale_m, unit_prefs.distance);
			const std::string b_crit_disp = Units::format_distance(b_crit * length_scale_m, unit_prefs.distance);
			const std::string r_isco_disp = Units::format_distance(r_isco * length_scale_m, unit_prefs.distance);

			ImGui::Text("Regular Core Radius (r0): %s (%.4f M)", r0_disp.c_str(), r0 / params.mass);
			render_setting_tooltip("Minimum area radius r0 = sqrt(2*gamma_0)*ell_P resolving the central singularity into a de Sitter-like regular core.");

			if (has_horiz) {
				const std::string r_plus_disp = Units::format_distance(r_plus * length_scale_m, unit_prefs.distance);
				const std::string r_minus_disp = Units::format_distance(r_minus * length_scale_m, unit_prefs.distance);
				ImGui::Text("Quantum Trapping Horizon (rH+): %s (%.4f M)", r_plus_disp.c_str(), r_plus / params.mass);
				render_setting_tooltip("Outer apparent horizon radius shifted inwards by quantum null-cone backreaction.");
				ImGui::Text("Inner Cauchy Horizon (rH-): %s (%.4f M)", r_minus_disp.c_str(), r_minus / params.mass);
				render_setting_tooltip("Inner boundary of the trapped region preceding the de Sitter core.");
			} else {
				ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.5f, 1.0f), "Regime: Non-singular Horizonless Core (4 rs^3 <= 27 r0^3)");
			}

			ImGui::Text("Photon Sphere Radius (r_ph): %s (%.4f M)", r_ph_disp.c_str(), r_ph / params.mass);
			render_setting_tooltip("Quantum-corrected unstable circular null geodesic orbit.");
			ImGui::Text("Critical Shadow Radius (b_crit): %s (%.4f M)", b_crit_disp.c_str(), b_crit / params.mass);
			render_setting_tooltip("Asymptotic shadow boundary impact parameter governing the apparent dark disk size.");
			ImGui::Text("ISCO Radius: %s (%.4f M)", r_isco_disp.c_str(), r_isco / params.mass);
			render_setting_tooltip("Innermost stable circular orbit for equatorial timelike accretion flow.");
			ImGui::Text("Central Kretschmann Limit K(r->0): %.6e", k_limit);
			render_setting_tooltip("Strictly finite asymptotic quadratic curvature scalar at the spacetime origin.");
		} else {
			const double r_minus = metric.inner_horizon_radius();
			const double r_ergo = metric.outer_ergosphere_radius(cam.theta);
			const double a_star = (params.mass > 1e-12) ? (params.spin / params.mass) : 0.0;

			const std::string r_plus_disp = Units::format_distance(r_plus * length_scale_m, unit_prefs.distance);
			const std::string r_minus_disp = Units::format_distance(r_minus * length_scale_m, unit_prefs.distance);
			const std::string r_ergo_disp = Units::format_distance(r_ergo * length_scale_m, unit_prefs.distance);

			ImGui::Text("Outer Horizon Radius (r+): %s", r_plus_disp.c_str());
			render_setting_tooltip("Boyer-Lindquist radius of the event horizon. Nothing, including light, escapes from inside this surface.");
			ImGui::Text("Inner Horizon Radius (r-): %s", r_minus_disp.c_str());
			render_setting_tooltip("Cauchy horizon of the Kerr solution. Only relevant inside r+; classically unstable and not physically traversable in realistic collapse.");
			ImGui::Text("Outer Ergosphere Radius: %s", r_ergo_disp.c_str());
			render_setting_tooltip("Boundary of the ergoregion at the observer's polar angle. Inside it, no observer can remain static relative to infinity due to frame dragging, though escape is still possible.");
			ImGui::Text("Spin Parameter (a* = a/M): %.4f", a_star);
			if (metric.is_extremal()) {
				ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.2f, 1.0f), "Extremal Kerr (|a| = M)");
			} else if (metric.is_hyperextremal()) {
				ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Hyperextremal: naked singularity (|a| > M)");
			} else {
				ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.5f, 1.0f), "Subextremal black hole (|a| < M)");
			}
			render_setting_tooltip("Dimensionless spin. Physical black holes must satisfy |a*| <= 1; values above this bound describe a naked singularity with no horizon.");

			if (!metric.is_hyperextremal()) {
				const double horizon_area = 4.0 * std::numbers::pi_v<double> * (r_plus * r_plus + params.spin * params.spin);
				const double surface_gravity = (r_minus < r_plus) ? ((r_plus - r_minus) / (2.0 * (r_plus * r_plus + params.spin * params.spin))) : 0.0;
				const double hawking_temperature = surface_gravity / (2.0 * std::numbers::pi_v<double>);
				const double bekenstein_entropy = horizon_area / 4.0;
				const double omega_horizon = (r_plus * r_plus + params.spin * params.spin > 1e-12) ? (params.spin / (r_plus * r_plus + params.spin * params.spin)) : 0.0;
				const double irreducible_mass = std::sqrt(horizon_area / (16.0 * std::numbers::pi_v<double>));

				ImGui::Text("Horizon Area: %.4f M^2", horizon_area);
				render_setting_tooltip("Two-surface area of the outer horizon in geometrized units. By Hawking's area theorem, this cannot decrease classically.");
				ImGui::Text("Surface Gravity (kappa): %.6f 1/M", surface_gravity);
				render_setting_tooltip("Redshifted acceleration a static observer would need to hover just outside the horizon. Constant over the horizon by the zeroth law of black hole mechanics.");
				ImGui::Text("Hawking Temperature: %.6e 1/M", hawking_temperature);
				render_setting_tooltip("Semiclassical black hole temperature T_H = kappa / 2*pi in units where hbar = c = k_B = 1. Astrophysical black holes have temperatures far below the cosmic microwave background.");
				ImGui::Text("Bekenstein-Hawking Entropy: %.4f M^2", bekenstein_entropy);
				render_setting_tooltip("Horizon entropy S = A / 4 in Planck units. Encodes the holographic information content associated with the horizon area.");
				ImGui::Text("Horizon Angular Velocity (Omega_H): %.6f 1/M", omega_horizon);
				render_setting_tooltip("Angular velocity at which the horizon itself rotates. Frame dragging forces anything inside the ergosphere toward this rotation rate.");
				ImGui::Text("Irreducible Mass: %.4f M", irreducible_mass);
				render_setting_tooltip("Portion of the mass that cannot be extracted by any classical process, such as the Penrose process. Spin-down radiates energy down toward this floor.");
			}

			if (std::abs(a_star) < 0.999999) {
				const auto shadow_radii = Metrics::BardeenKerrShadow(params.mass, params.spin, cam.theta).photon_orbit_radii();
				ImGui::Text("Photon Orbit Radii: %.4f M to %.4f M", shadow_radii.first, shadow_radii.second);
				render_setting_tooltip("Radial range spanned by unstable circular photon orbits, from retrograde to prograde. Light launched tangentially near these radii can circle the black hole multiple times before escaping or falling in.");
			}
		}

		ImGui::Separator();
		ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.9f, 1.0f), "Simulation Clock");
		const auto snap = orchestrator_.scheduler().snapshot();
		ImGui::Text("Logical Time: %.4f s | Tick Rate: %.2f Hz", snap.logical_time, snap.tick_rate_hz);
		ImGui::Text("Integrator: %s", orchestrator_.active_integrator_name().c_str());

		ImGui::Separator();
		ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.3f, 1.0f), "Radial Curvature Profile (equatorial plane)");
		render_setting_tooltip("Curvature invariants sampled along the equatorial plane from just outside the horizon out to 60 M, independent of the current camera position. This curve reflects the mass and spin parameters, not simulation time, so it updates only when those parameters change.");

		if (ImPlot::BeginPlot("Curvature vs Radius", ImVec2(-1, 220))) {
			ImPlot::SetupAxes("Radius r (M)", "log10(Invariant)");
			ImPlot::PlotLine("log10(Kretschmann)", profile_radius_.data(), profile_log_kretschmann_.data(), static_cast<int>(kProfileSamples));
			if (std::abs(params.spin) >= 1e-12 || is_quantum) {
				ImPlot::PlotLine("log10(|Ricci|)", profile_radius_.data(), profile_log_ricci_.data(), static_cast<int>(kProfileSamples));
			}
			const double horizon_marker = (is_quantum && !q_metric.has_horizon()) ? q_metric.core_radius() : r_plus;
			if (horizon_marker > 0.0) {
				const double marker_x[2] = {horizon_marker, horizon_marker};
				const double marker_y[2] = {
					*std::min_element(profile_log_kretschmann_.begin(), profile_log_kretschmann_.end()),
					*std::max_element(profile_log_kretschmann_.begin(), profile_log_kretschmann_.end())
				};
				ImPlot::PlotLine((is_quantum && !q_metric.has_horizon()) ? "Core (r0)" : "Horizon", marker_x, marker_y, 2);
			}
			ImPlot::EndPlot();
		}

		ImGui::Spacing();
		ImGui::TextColored(ImVec4(0.2f, 0.8f, 1.0f, 1.0f), "Local Metric Tensor g_uv:");
		render_setting_tooltip("Covariant metric tensor components evaluated at the observer's current spacetime position, in Boyer-Lindquist-style coordinates (t, r, theta, phi).");
		if (ImGui::BeginTable("MetricTensorTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
			for (int row = 0; row < 4; ++row) {
				ImGui::TableNextRow();
				for (int col = 0; col < 4; ++col) {
					ImGui::TableSetColumnIndex(col);
					ImGui::Text("%.4f", cached_metric_(row, col));
				}
			}
			ImGui::EndTable();
		}

		ImGui::End();
	}
};

}
