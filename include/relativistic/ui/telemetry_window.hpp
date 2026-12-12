#pragma once

#include <imgui.h>
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/core/math/riemann.hpp"
#include "relativistic/metrics/kerr.hpp"
#include "relativistic/metrics/kerr_invariants.hpp"
#include "relativistic/metrics/bardeen_shadow.hpp"
#include "relativistic/ui/utils/tooltip_utils.hpp"
#include "relativistic/units/unit_system.hpp"
#include <cmath>
#include <numbers>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>

namespace Relativistic::UI {

class TelemetryWindow {
private:
	struct EvalRequest {
		double mass{1.0};
		double spin{0.0};
		double radius{10.0};
		double theta{1.5707963267948966};
		double phi{0.0};
		bool valid{false};
	};

	struct EvalSnapshot {
		double r_scalar{0.0};
		double k1{0.0};
		double lapse{1.0};
		double time_dilation{1.0};
		double zamo_omega{0.0};
		double orbital_period{0.0};
		double escape_velocity_c{0.0};
		double r_h{2.0};
		double r_isco{6.0};
		std::pair<double, double> photon_radii{3.0, 3.0};
		bool has_zamo{false};
		bool valid{false};
	};

	bool is_open_{true};
	double last_eval_time_{-1.0};
	double last_mass_{-1.0};
	double last_spin_{-1.0};
	double last_r_{-1.0};
	double last_theta_{-1.0};
	mutable std::mutex worker_mutex_{};
	std::condition_variable worker_cv_{};
	EvalRequest pending_request_{};
	EvalSnapshot snapshot_{};
	std::atomic<bool> worker_running_{true};
	std::jthread worker_thread_{};

	[[nodiscard]] static EvalSnapshot compute_snapshot(const EvalRequest& req) noexcept {
		EvalSnapshot out{};
		const double r_safe = std::max(req.radius, 2.05 * req.mass);
		Metrics::KerrMetric<double> metric(req.mass, req.spin, 1.0, 1.0);
		Core::FourVector<double> obs_pos(0.0, r_safe, req.theta, req.phi);

		const double r6 = std::pow(r_safe, 6.0);
		if (std::abs(req.spin) < 1e-12) {
			out.k1 = 48.0 * req.mass * req.mass / std::max(r6, 1e-12);
			out.r_scalar = 0.0;
		} else {
			auto R_tensor = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_riemann(metric, obs_pos);
			auto g = metric.metric_tensor(obs_pos);
			auto inv_g = metric.inverse_metric(obs_pos);
			auto ricci = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_ricci_tensor(R_tensor);
			out.r_scalar = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_ricci_scalar(ricci, inv_g);
			out.k1 = Core::RiemannComputer<Core::DerivativeOrder::FourthOrder, Metrics::KerrMetric<double>, double>::compute_kretschmann_invariant(R_tensor, g, inv_g);
		}

		const auto g = metric.metric_tensor(obs_pos);
		const double lapse_sq = -g(0, 0);
		out.lapse = std::sqrt(std::max(lapse_sq, 1e-30));
		out.time_dilation = 1.0 / std::max(out.lapse, 1e-12);
		out.has_zamo = std::abs(req.spin) > 1e-9;
		if (out.has_zamo) {
			out.zamo_omega = Metrics::compute_zamo_angular_velocity(metric, obs_pos);
		}
		const double keplerian_omega = std::sqrt(req.mass / std::pow(r_safe, 3.0));
		out.orbital_period = (keplerian_omega > 1e-12) ? (2.0 * std::numbers::pi_v<double> / keplerian_omega) : 0.0;
		out.escape_velocity_c = std::sqrt(std::min(2.0 * req.mass / r_safe, 1.0));
		out.r_h = metric.outer_horizon_radius();
		out.r_isco = kerr_isco_radius(req.mass, req.spin);
		out.photon_radii = Metrics::BardeenKerrShadow(req.mass, req.spin, req.theta).photon_orbit_radii();
		out.valid = true;
		return out;
	}

	void worker_loop(std::stop_token st) noexcept {
		while (!st.stop_requested() && worker_running_.load(std::memory_order_acquire)) {
			EvalRequest req{};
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
			}
			const EvalSnapshot next = compute_snapshot(req);
			{
				std::lock_guard<std::mutex> lock(worker_mutex_);
				snapshot_ = next;
			}
		}
	}

	[[nodiscard]] static double kerr_isco_radius(double m, double a_spin) noexcept {
		if (m <= 1e-12) return 0.0;
		const double a_star = std::clamp(a_spin / m, -0.9999999, 0.9999999);
		const double abs_a = std::abs(a_star);
		const double orbit_sign = (a_star >= 0.0) ? -1.0 : 1.0;
		const double cbrt_term = std::cbrt(std::max(1.0 - abs_a * abs_a, 0.0));
		const double z1 = 1.0 + cbrt_term * (std::cbrt(1.0 + abs_a) + std::cbrt(1.0 - abs_a));
		const double z2 = std::sqrt(3.0 * abs_a * abs_a + z1 * z1);
		const double r_isco_over_m = 3.0 + z2 + orbit_sign * std::sqrt(std::max((3.0 - z1) * (3.0 + z1 + 2.0 * z2), 0.0));
		return r_isco_over_m * m;
	}

public:
	TelemetryWindow() {
		worker_thread_ = std::jthread([this](std::stop_token st) {
			worker_loop(st);
		});
	}

	~TelemetryWindow() noexcept {
		worker_running_.store(false, std::memory_order_release);
		worker_cv_.notify_all();
		worker_thread_.request_stop();
		if (worker_thread_.joinable()) {
			worker_thread_.join();
		}
	}

	TelemetryWindow(const TelemetryWindow&) = delete;
	TelemetryWindow& operator=(const TelemetryWindow&) = delete;

	[[nodiscard]] bool& open_state() noexcept {
		return is_open_;
	}

	void render(const Orchestrator::SimulationOrchestrator<1024>& orchestrator) {
		if (!is_open_) return;

		ImGui::SetNextWindowPos(ImVec2(28.0f, 28.0f), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(420.0f, 440.0f), ImGuiCond_FirstUseEver);

		if (!ImGui::Begin("Telemetry & Invariants", &is_open_)) {
			ImGui::End();
			return;
		}

		{
			const auto& params = orchestrator.parameters();
			const auto& cam = orchestrator.camera();
			const double cur_time = ImGui::GetTime();
			const double min_interval = (params.diagnostics_update_rate_hz > 0.0) ? (1.0 / params.diagnostics_update_rate_hz) : 0.0;
			const bool changed = (params.mass != last_mass_) || (params.spin != last_spin_) || (std::abs(cam.radius - last_r_) > 0.05) || (std::abs(cam.theta - last_theta_) > 1e-4);
			const bool rate_elapsed = (last_eval_time_ < 0.0) || ((cur_time - last_eval_time_) >= min_interval);

			if ((last_eval_time_ < 0.0) || (changed && rate_elapsed) || (min_interval == 0.0)) {
				last_eval_time_ = cur_time;
				last_mass_ = params.mass;
				last_spin_ = params.spin;
				last_r_ = cam.radius;
				last_theta_ = cam.theta;

				const EvalRequest req{params.mass, params.spin, cam.radius, cam.theta, cam.phi, true};
				if (params.async_ui_diagnostics) {
					{
						std::lock_guard<std::mutex> lock(worker_mutex_);
						pending_request_ = req;
					}
					worker_cv_.notify_one();
				} else {
					const EvalSnapshot next = compute_snapshot(req);
					std::lock_guard<std::mutex> lock(worker_mutex_);
					snapshot_ = next;
				}
			}

			EvalSnapshot snap_data{};
			{
				std::lock_guard<std::mutex> lock(worker_mutex_);
				snap_data = snapshot_;
			}
			if (!snap_data.valid) {
				snap_data = compute_snapshot(EvalRequest{params.mass, params.spin, cam.radius, cam.theta, cam.phi, true});
				std::lock_guard<std::mutex> lock(worker_mutex_);
				if (!snapshot_.valid) {
					snapshot_ = snap_data;
				} else {
					snap_data = snapshot_;
				}
			}

			const auto& unit_prefs = orchestrator.unit_preferences();
			const double length_scale_m = orchestrator.constants_engine().length_scale();
			const std::string r_disp = Units::format_distance(cam.radius * length_scale_m, unit_prefs.distance);
			const std::string theta_disp = Units::format_angle(cam.theta, unit_prefs.angle);

			ImGui::Text("Observer Position: r = %s, theta = %s", r_disp.c_str(), theta_disp.c_str());
			ImGui::Separator();
			ImGui::Text("Ricci Scalar Curvature (R): %.6e", snap_data.r_scalar);
			ImGui::Text("Kretschmann Invariant (K1): %.6e", snap_data.k1);
			render_setting_tooltip("Coordinate-free curvature scalars at the observer's location. See the Curvature Diagnostics window for a fuller radial breakdown.");

			ImGui::Separator();
			ImGui::Text("Hamiltonian Constraint Residual: %.6e", std::abs(snap_data.r_scalar));
			render_setting_tooltip("Deviation from the vacuum condition R = 0, reported as a numerical sanity check on the current evaluation.");

			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.6f, 0.9f, 1.0f, 1.0f), "Observer Kinematics");

			ImGui::Text("Lapse Function (alpha): %.6f", snap_data.lapse);
			render_setting_tooltip("Ratio between proper time of a locally static observer and coordinate time. Approaches zero at the horizon.");
			ImGui::Text("Time Dilation vs Infinity: %.4fx", snap_data.time_dilation);
			render_setting_tooltip("How much slower a clock at this radius ticks compared to a distant observer at rest, for a static observer at this location.");

			if (snap_data.has_zamo) {
				const std::string zamo_disp = Units::format_angular_velocity(snap_data.zamo_omega, unit_prefs.angular_velocity);
				ImGui::Text("ZAMO Frame-Dragging Rate: %s", zamo_disp.c_str());
				render_setting_tooltip("Angular velocity a zero-angular-momentum observer is forced to co-rotate at due to Lense-Thirring frame dragging at this radius and latitude.");
			}

			ImGui::Text("Local Circular Orbital Period: %.4f M", snap_data.orbital_period);
			render_setting_tooltip("Coordinate-time period of a Keplerian circular orbit at the current radius, using the weak-field approximation Omega = sqrt(M / r^3).");
			ImGui::Text("Newtonian Escape Velocity: %.4f c", snap_data.escape_velocity_c);
			render_setting_tooltip("Escape speed estimate sqrt(2M / r) in units of the speed of light. Reaches c exactly at the Schwarzschild radius.");

			ImGui::Separator();
			ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.4f, 1.0f), "Proximity to Critical Radii");

			auto proximity_row = [&](const char* label, double observer_radius, double reference, ImVec4 warn_color) {
				const bool inside = observer_radius <= reference;
				const std::string ref_dist = Units::format_distance(reference * length_scale_m, unit_prefs.distance);
				ImGui::TextColored(inside ? warn_color : ImVec4(0.5f, 0.9f, 0.55f, 1.0f), "%s: %s (observer %s)", label, ref_dist.c_str(), inside ? "inside" : "outside");
			};

			proximity_row("Event Horizon", cam.radius, snap_data.r_h, ImVec4(1.0f, 0.25f, 0.25f, 1.0f));
			proximity_row("ISCO", cam.radius, snap_data.r_isco, ImVec4(1.0f, 0.65f, 0.2f, 1.0f));
			proximity_row("Photon Orbit Band (outer)", cam.radius, snap_data.photon_radii.second, ImVec4(1.0f, 0.85f, 0.3f, 1.0f));
			render_setting_tooltip("Marks whether the observer currently sits inside the horizon, the innermost stable circular orbit, or the unstable photon orbit band. Stable free-fall orbits require the observer to remain outside the ISCO.");

			ImGui::Separator();
			ImGui::TextColored(ImVec4(0.7f, 0.9f, 0.5f, 1.0f), "Simulation State");
			const auto snap = orchestrator.scheduler().snapshot();
			const std::string time_disp = Units::format_time(snap.logical_time, unit_prefs.time);
			ImGui::Text("Logical Time: %s", time_disp.c_str());
			ImGui::Text("Tick Rate: %.2f Hz", snap.tick_rate_hz);
			ImGui::Text("Warp Factor: %.2fx", snap.warp_factor);
			ImGui::Text("Active Metric: %s", orchestrator.active_metric_name().c_str());
			ImGui::Text("Active Integrator: %s", orchestrator.active_integrator_name().c_str());
		}
		ImGui::End();
	}
};

}
