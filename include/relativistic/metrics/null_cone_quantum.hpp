#pragma once

#include "relativistic/core/math/tensor.hpp"
#include "relativistic/metrics/spacetime_concept.hpp"
#include <cmath>
#include <numbers>
#include <algorithm>

namespace Relativistic::Metrics {

template <typename Scalar = double>
class NullConeQuantumMetric {
private:
	Scalar mass_;
	Scalar gamma0_;
	Scalar alpha_loop_;
	Scalar chi_anom_;
	Scalar l_planck_;
	Scalar c_;
	Scalar g_const_;
	Scalar hbar_;
	Scalar r_s_;
	Scalar r_0_;

public:
	explicit constexpr NullConeQuantumMetric(
		Scalar mass,
		Scalar gamma_0 = static_cast<Scalar>(1.0),
		Scalar alpha_loop = static_cast<Scalar>(1.0),
		Scalar chi_anom = static_cast<Scalar>(0.0),
		Scalar l_planck = static_cast<Scalar>(0.2),
		Scalar speed_of_light = static_cast<Scalar>(1.0),
		Scalar gravitational_constant = static_cast<Scalar>(1.0),
		Scalar hbar = static_cast<Scalar>(1.0)
	) noexcept
		: mass_(std::max(mass, static_cast<Scalar>(1.0e-9))),
		  gamma0_(std::max(gamma_0, static_cast<Scalar>(1.0e-6))),
		  alpha_loop_(std::max(alpha_loop, static_cast<Scalar>(0.0))),
		  chi_anom_(chi_anom),
		  l_planck_(std::max(l_planck, static_cast<Scalar>(1.0e-8))),
		  c_(speed_of_light),
		  g_const_(gravitational_constant),
		  hbar_(hbar),
		  r_s_(static_cast<Scalar>(2.0) * gravitational_constant * mass_ / (speed_of_light * speed_of_light)),
		  r_0_(std::sqrt(static_cast<Scalar>(2.0) * gamma0_) * l_planck_) {}

	[[nodiscard]] static constexpr bool has_analytic_christoffel() noexcept {
		return true;
	}

	[[nodiscard]] constexpr Scalar mass() const noexcept {
		return mass_;
	}

	[[nodiscard]] constexpr Scalar spin() const noexcept {
		return static_cast<Scalar>(0);
	}

	[[nodiscard]] constexpr Scalar gamma_0() const noexcept {
		return gamma0_;
	}

	[[nodiscard]] constexpr Scalar alpha_loop() const noexcept {
		return alpha_loop_;
	}

	[[nodiscard]] constexpr Scalar chi_anom() const noexcept {
		return chi_anom_;
	}

	[[nodiscard]] constexpr Scalar l_planck() const noexcept {
		return l_planck_;
	}

	[[nodiscard]] constexpr Scalar speed_of_light() const noexcept {
		return c_;
	}

	[[nodiscard]] constexpr Scalar gravitational_constant() const noexcept {
		return g_const_;
	}

	[[nodiscard]] constexpr Scalar hbar() const noexcept {
		return hbar_;
	}

	[[nodiscard]] constexpr Scalar schwarzschild_radius() const noexcept {
		return r_s_;
	}

	[[nodiscard]] constexpr Scalar core_radius() const noexcept {
		return r_0_;
	}

	[[nodiscard]] static constexpr bool is_cartesian() noexcept {
		return false;
	}

	[[nodiscard]] static constexpr bool is_spherical() noexcept {
		return true;
	}

	[[nodiscard]] constexpr Scalar coordinate_radius(const Core::FourVector<Scalar>& x) const noexcept {
		return x(1);
	}

	[[nodiscard]] bool has_horizon() const noexcept {
		const Scalar r0_3 = r_0_ * r_0_ * r_0_;
		const Scalar rs_3 = r_s_ * r_s_ * r_s_;
		return (static_cast<Scalar>(4.0) * rs_3) > (static_cast<Scalar>(27.0) * r0_3);
	}

	[[nodiscard]] Scalar outer_horizon_radius() const noexcept {
		const Scalar r0_3 = r_0_ * r_0_ * r_0_;
		const Scalar rs_3 = r_s_ * r_s_ * r_s_;
		const Scalar discriminant = r0_3 * (static_cast<Scalar>(4.0) * rs_3 - static_cast<Scalar>(27.0) * r0_3);
		if (discriminant <= static_cast<Scalar>(0.0)) {
			return static_cast<Scalar>(0.0);
		}
		const Scalar arg = std::clamp(static_cast<Scalar>(1.0) - (static_cast<Scalar>(27.0) * r0_3) / (static_cast<Scalar>(2.0) * rs_3), static_cast<Scalar>(-1.0), static_cast<Scalar>(1.0));
		const Scalar phi = std::acos(arg);
		return (r_s_ / static_cast<Scalar>(3.0)) * (static_cast<Scalar>(1.0) + static_cast<Scalar>(2.0) * std::cos(phi / static_cast<Scalar>(3.0)));
	}

	[[nodiscard]] Scalar inner_horizon_radius() const noexcept {
		const Scalar r0_3 = r_0_ * r_0_ * r_0_;
		const Scalar rs_3 = r_s_ * r_s_ * r_s_;
		const Scalar discriminant = r0_3 * (static_cast<Scalar>(4.0) * rs_3 - static_cast<Scalar>(27.0) * r0_3);
		if (discriminant <= static_cast<Scalar>(0.0)) {
			return static_cast<Scalar>(0.0);
		}
		const Scalar arg = std::clamp(static_cast<Scalar>(1.0) - (static_cast<Scalar>(27.0) * r0_3) / (static_cast<Scalar>(2.0) * rs_3), static_cast<Scalar>(-1.0), static_cast<Scalar>(1.0));
		const Scalar phi = std::acos(arg);
		return (r_s_ / static_cast<Scalar>(3.0)) * (static_cast<Scalar>(1.0) + static_cast<Scalar>(2.0) * std::cos((phi + static_cast<Scalar>(4.0) * std::numbers::pi_v<Scalar>) / static_cast<Scalar>(3.0)));
	}

	[[nodiscard]] Scalar central_effective_cosmological_constant() const noexcept {
		const Scalar r0_3 = r_0_ * r_0_ * r_0_;
		return (static_cast<Scalar>(2.0) * g_const_ * mass_) / ((c_ * c_) * std::max(r0_3, static_cast<Scalar>(1.0e-24)));
	}

	[[nodiscard]] Scalar central_kretschmann_limit() const noexcept {
		const Scalar lambda_eff = central_effective_cosmological_constant();
		return static_cast<Scalar>(24.0) * lambda_eff * lambda_eff;
	}

	[[nodiscard]] Scalar central_ricci_scalar_limit() const noexcept {
		return static_cast<Scalar>(12.0) * central_effective_cosmological_constant();
	}

	void evaluate_radial_potentials(Scalar r, Scalar& out_a, Scalar& out_b, Scalar& out_da, Scalar& out_db) const noexcept {
		const Scalar r_safe = std::max(r, static_cast<Scalar>(1.0e-12));
		const Scalar r2 = r_safe * r_safe;
		const Scalar r3 = r2 * r_safe;
		const Scalar r4 = r2 * r2;
		const Scalar r5 = r4 * r_safe;

		const Scalar r0_3 = r_0_ * r_0_ * r_0_;
		const Scalar r0_5 = r0_3 * (r_0_ * r_0_);
		const Scalar lp2 = l_planck_ * l_planck_;

		const Scalar denom0 = r3 + r0_3;
		const Scalar denom0_sq = denom0 * denom0;
		const Scalar f0 = static_cast<Scalar>(1.0) - (static_cast<Scalar>(2.0) * g_const_ * mass_ * r2) / ((c_ * c_) * denom0);
		const Scalar df0 = -(static_cast<Scalar>(2.0) * g_const_ * mass_ * r_safe * (static_cast<Scalar>(2.0) * r0_3 - r3)) / ((c_ * c_) * denom0_sq);

		const Scalar denom5 = r5 + r0_5;
		const Scalar denom5_sq = denom5 * denom5;
		const Scalar term_log = std::log(static_cast<Scalar>(1.0) + r2 / lp2);

		const Scalar c_loop = alpha_loop_ * lp2;
		const Scalar c_log = (static_cast<Scalar>(212.0) / (static_cast<Scalar>(45.0) * std::numbers::pi_v<Scalar>)) * ((g_const_ * mass_) / (c_ * c_)) * lp2;
		const Scalar c_anom = chi_anom_ * ((g_const_ * mass_) / (c_ * c_)) * lp2;

		const Scalar psi_a = -c_loop * (r3 / denom5) + c_log * (r2 * term_log / denom5);
		const Scalar psi_b = psi_a + c_anom * (r2 / denom5);

		const Scalar dpsi_a = -c_loop * (r2 * (static_cast<Scalar>(3.0) * r0_5 - static_cast<Scalar>(2.0) * r5) / denom5_sq)
			+ c_log * (r_safe / denom5) * ( ((static_cast<Scalar>(2.0) * r0_5 - static_cast<Scalar>(3.0) * r5) / denom5) * term_log + (static_cast<Scalar>(2.0) * r2 / (lp2 + r2)) );
		const Scalar dpsi_b = dpsi_a + c_anom * (r_safe * (static_cast<Scalar>(2.0) * r0_5 - static_cast<Scalar>(3.0) * r5) / denom5_sq);

		out_a = f0 * (static_cast<Scalar>(1.0) + psi_a);
		out_b = f0 * (static_cast<Scalar>(1.0) + psi_b);
		out_da = df0 * (static_cast<Scalar>(1.0) + psi_a) + f0 * dpsi_a;
		out_db = df0 * (static_cast<Scalar>(1.0) + psi_b) + f0 * dpsi_b;
	}

	[[nodiscard]] Scalar lapse_function(Scalar r) const noexcept {
		Scalar a, b, da, db;
		evaluate_radial_potentials(r, a, b, da, db);
		return a;
	}

	[[nodiscard]] Scalar radial_shift_function(Scalar r) const noexcept {
		Scalar a, b, da, db;
		evaluate_radial_potentials(r, a, b, da, db);
		return b;
	}

	[[nodiscard]] Scalar photon_sphere_radius() const noexcept {
		Scalar r = static_cast<Scalar>(1.5) * r_s_;
		for (int iter = 0; iter < 16; ++iter) {
			Scalar a, b, da, db;
			evaluate_radial_potentials(r, a, b, da, db);
			const Scalar g = r * da - static_cast<Scalar>(2.0) * a;
			const Scalar eps = std::max(r * static_cast<Scalar>(1.0e-5), static_cast<Scalar>(1.0e-7));
			Scalar a_p, b_p, da_p, db_p;
			evaluate_radial_potentials(r + eps, a_p, b_p, da_p, db_p);
			const Scalar g_p = (r + eps) * da_p - static_cast<Scalar>(2.0) * a_p;
			const Scalar dg = (g_p - g) / eps;
			if (std::abs(dg) < static_cast<Scalar>(1.0e-14)) break;
			const Scalar delta = g / dg;
			r -= delta;
			if (std::abs(delta) < static_cast<Scalar>(1.0e-12) * r) break;
		}
		return std::max(r, r_0_ * static_cast<Scalar>(1.01));
	}

	[[nodiscard]] Scalar critical_impact_parameter() const noexcept {
		const Scalar r_ph = photon_sphere_radius();
		const Scalar a = lapse_function(r_ph);
		return r_ph / std::sqrt(std::max(a, static_cast<Scalar>(1.0e-12)));
	}

	[[nodiscard]] Scalar isco_radius() const noexcept {
		Scalar r = static_cast<Scalar>(3.0) * r_s_;
		for (int iter = 0; iter < 20; ++iter) {
			Scalar a, b, da, db;
			evaluate_radial_potentials(r, a, b, da, db);
			const Scalar eps = std::max(r * static_cast<Scalar>(1.0e-5), static_cast<Scalar>(1.0e-7));
			Scalar a_p, b_p, da_p, db_p;
			evaluate_radial_potentials(r + eps, a_p, b_p, da_p, db_p);
			Scalar a_m, b_m, da_m, db_m;
			evaluate_radial_potentials(r - eps, a_m, b_m, da_m, db_m);
			const Scalar d2a = (da_p - da_m) / (static_cast<Scalar>(2.0) * eps);

			const Scalar g = r * d2a * a - static_cast<Scalar>(2.0) * r * da * da + static_cast<Scalar>(3.0) * da * a;
			const Scalar step_eps = eps * static_cast<Scalar>(0.5);
			Scalar a2, b2, da2, db2;
			evaluate_radial_potentials(r + step_eps, a2, b2, da2, db2);
			Scalar a2_p, b2_p, da2_p, db2_p;
			evaluate_radial_potentials(r + step_eps + eps, a2_p, b2_p, da2_p, db2_p);
			Scalar a2_m, b2_m, da2_m, db2_m;
			evaluate_radial_potentials(r + step_eps - eps, a2_m, b2_m, da2_m, db2_m);
			const Scalar d2a2 = (da2_p - da2_m) / (static_cast<Scalar>(2.0) * eps);
			const Scalar g2 = (r + step_eps) * d2a2 * a2 - static_cast<Scalar>(2.0) * (r + step_eps) * da2 * da2 + static_cast<Scalar>(3.0) * da2 * a2;
			const Scalar dg = (g2 - g) / step_eps;
			if (std::abs(dg) < static_cast<Scalar>(1.0e-14)) break;
			const Scalar delta = g / dg;
			r -= delta;
			if (std::abs(delta) < static_cast<Scalar>(1.0e-12) * r) break;
		}
		return std::max(r, std::max(outer_horizon_radius(), r_0_) * static_cast<Scalar>(1.02));
	}

	[[nodiscard]] Scalar kretschmann_invariant(Scalar r) const noexcept {
		if (r <= static_cast<Scalar>(1.0e-9)) {
			return central_kretschmann_limit();
		}
		Scalar a, b, da, db;
		evaluate_radial_potentials(r, a, b, da, db);
		const Scalar eps = std::max(r * static_cast<Scalar>(1.0e-5), static_cast<Scalar>(1.0e-7));
		Scalar a_p, b_p, da_p, db_p;
		evaluate_radial_potentials(r + eps, a_p, b_p, da_p, db_p);
		Scalar a_m, b_m, da_m, db_m;
		evaluate_radial_potentials(r - eps, a_m, b_m, da_m, db_m);
		const Scalar d2a = (da_p - da_m) / (static_cast<Scalar>(2.0) * eps);

		const Scalar safe_a = (std::abs(a) > static_cast<Scalar>(1.0e-12)) ? a : static_cast<Scalar>(1.0e-12);
		const Scalar safe_b = (std::abs(b) > static_cast<Scalar>(1.0e-12)) ? b : static_cast<Scalar>(1.0e-12);

		const Scalar t1 = -d2a / (static_cast<Scalar>(2.0) * safe_a) + (da * da) / (static_cast<Scalar>(4.0) * safe_a * safe_a) + (da * db) / (static_cast<Scalar>(4.0) * safe_a * safe_b);
		const Scalar t2 = (b * b * da * da) / (static_cast<Scalar>(2.0) * r * r * safe_a * safe_a);
		const Scalar t3 = (db * db) / (static_cast<Scalar>(2.0) * r * r);
		const Scalar t4 = (static_cast<Scalar>(4.0) * (static_cast<Scalar>(1.0) - b) * (static_cast<Scalar>(1.0) - b)) / (r * r * r * r);
		return static_cast<Scalar>(4.0) * t1 * t1 + static_cast<Scalar>(4.0) * t2 + static_cast<Scalar>(4.0) * t3 + t4;
	}

	[[nodiscard]] Scalar ricci_scalar(Scalar r) const noexcept {
		if (r <= static_cast<Scalar>(1.0e-9)) {
			return central_ricci_scalar_limit();
		}
		Scalar a, b, da, db;
		evaluate_radial_potentials(r, a, b, da, db);
		const Scalar eps = std::max(r * static_cast<Scalar>(1.0e-5), static_cast<Scalar>(1.0e-7));
		Scalar a_p, b_p, da_p, db_p;
		evaluate_radial_potentials(r + eps, a_p, b_p, da_p, db_p);
		Scalar a_m, b_m, da_m, db_m;
		evaluate_radial_potentials(r - eps, a_m, b_m, da_m, db_m);
		const Scalar d2a = (da_p - da_m) / (static_cast<Scalar>(2.0) * eps);

		const Scalar safe_a = (std::abs(a) > static_cast<Scalar>(1.0e-12)) ? a : static_cast<Scalar>(1.0e-12);
		const Scalar safe_b = (std::abs(b) > static_cast<Scalar>(1.0e-12)) ? b : static_cast<Scalar>(1.0e-12);

		const Scalar bracket = -d2a / safe_a + (da * da) / (static_cast<Scalar>(2.0) * safe_a * safe_a)
			+ (da * db) / (static_cast<Scalar>(2.0) * safe_a * safe_b)
			- (static_cast<Scalar>(2.0) * da) / (r * safe_a)
			- (static_cast<Scalar>(2.0) * db) / (r * safe_b);
		return b * bracket + (static_cast<Scalar>(2.0) * (static_cast<Scalar>(1.0) - b)) / (r * r);
	}

	[[nodiscard]] Core::MetricTensor<Scalar> metric_tensor(const Core::FourVector<Scalar>& x) const noexcept {
		const Scalar r = std::max(x(1), static_cast<Scalar>(1.0e-12));
		const Scalar theta = x(2);
		const Scalar sin_t = std::sin(theta);

		Scalar a, b, da, db;
		evaluate_radial_potentials(r, a, b, da, db);

		const Scalar safe_b = (std::abs(b) > static_cast<Scalar>(1.0e-12)) ? b : static_cast<Scalar>(1.0e-12);

		Core::MetricTensor<Scalar> g;
		g.zero();
		g(0, 0) = -a * (c_ * c_);
		g(1, 1) = static_cast<Scalar>(1.0) / safe_b;
		g(2, 2) = r * r;
		g(3, 3) = r * r * sin_t * sin_t;
		return g;
	}

	[[nodiscard]] Core::MetricTensor<Scalar> compute_metric(const Core::FourVector<Scalar>& x) const noexcept {
		return metric_tensor(x);
	}

	[[nodiscard]] Core::MetricTensor<Scalar> inverse_metric(const Core::FourVector<Scalar>& x) const noexcept {
		const Scalar r = std::max(x(1), static_cast<Scalar>(1.0e-12));
		const Scalar theta = x(2);
		const Scalar sin_t = std::sin(theta);
		const Scalar safe_sin2 = std::max(sin_t * sin_t, static_cast<Scalar>(1.0e-30));

		Scalar a, b, da, db;
		evaluate_radial_potentials(r, a, b, da, db);

		const Scalar safe_a = (std::abs(a) > static_cast<Scalar>(1.0e-12)) ? a : static_cast<Scalar>(1.0e-12);

		Core::MetricTensor<Scalar> inv_g;
		inv_g.zero();
		inv_g(0, 0) = -static_cast<Scalar>(1.0) / (safe_a * c_ * c_);
		inv_g(1, 1) = b;
		inv_g(2, 2) = static_cast<Scalar>(1.0) / (r * r);
		inv_g(3, 3) = static_cast<Scalar>(1.0) / (r * r * safe_sin2);
		return inv_g;
	}

	[[nodiscard]] Core::ChristoffelSymbols<Scalar> christoffel_symbols(const Core::FourVector<Scalar>& x) const noexcept {
		const Scalar r = std::max(x(1), static_cast<Scalar>(1.0e-12));
		const Scalar theta = x(2);
		const Scalar sin_t = std::sin(theta);
		const Scalar cos_t = std::cos(theta);

		Scalar a, b, da, db;
		evaluate_radial_potentials(r, a, b, da, db);

		const Scalar safe_a = (std::abs(a) > static_cast<Scalar>(1.0e-12)) ? a : static_cast<Scalar>(1.0e-12);
		const Scalar safe_b = (std::abs(b) > static_cast<Scalar>(1.0e-12)) ? b : static_cast<Scalar>(1.0e-12);

		Core::ChristoffelSymbols<Scalar> gamma;
		gamma.zero();

		const Scalar g001 = da / (static_cast<Scalar>(2.0) * safe_a);
		gamma(0, 0, 1) = g001;
		gamma(0, 1, 0) = g001;

		gamma(1, 0, 0) = (c_ * c_ * b * da) / static_cast<Scalar>(2.0);
		gamma(1, 1, 1) = -db / (static_cast<Scalar>(2.0) * safe_b);
		gamma(1, 2, 2) = -r * b;
		gamma(1, 3, 3) = -r * b * sin_t * sin_t;

		const Scalar g212 = static_cast<Scalar>(1.0) / r;
		gamma(2, 1, 2) = g212;
		gamma(2, 2, 1) = g212;
		gamma(2, 3, 3) = -sin_t * cos_t;

		const Scalar g313 = static_cast<Scalar>(1.0) / r;
		gamma(3, 1, 3) = g313;
		gamma(3, 3, 1) = g313;

		const Scalar safe_sin_t = (std::abs(sin_t) > static_cast<Scalar>(1.0e-15)) ? sin_t : (sin_t >= static_cast<Scalar>(0.0) ? static_cast<Scalar>(1.0e-15) : static_cast<Scalar>(-1.0e-15));
		const Scalar g323 = cos_t / safe_sin_t;
		gamma(3, 2, 3) = g323;
		gamma(3, 3, 2) = g323;

		return gamma;
	}

	[[nodiscard]] Core::ChristoffelSymbols<Scalar> compute_christoffel(const Core::FourVector<Scalar>& x) const noexcept {
		return christoffel_symbols(x);
	}
};

}
