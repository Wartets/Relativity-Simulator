#pragma once

#include <cstddef>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <type_traits>
#include <concepts>

namespace Relativistic::Render {

struct alignas(8) DoubleSingle {
	float hi{0.0f};
	float lo{0.0f};

	constexpr DoubleSingle() noexcept = default;

	constexpr DoubleSingle(float high, float low) noexcept : hi(high), lo(low) {}

	explicit constexpr DoubleSingle(float val) noexcept : hi(val), lo(0.0f) {}

	explicit constexpr DoubleSingle(double val) noexcept {
		hi = static_cast<float>(val);
		lo = static_cast<float>(val - static_cast<double>(hi));
	}

	[[nodiscard]] constexpr explicit operator double() const noexcept {
		return static_cast<double>(hi) + static_cast<double>(lo);
	}

	[[nodiscard]] constexpr explicit operator float() const noexcept {
		return hi;
	}

	[[nodiscard]] static constexpr DoubleSingle quick_two_sum(float a, float b) noexcept {
		const float s = a + b;
		const float e = b - (s - a);
		return DoubleSingle(s, e);
	}

	[[nodiscard]] static constexpr DoubleSingle two_sum(float a, float b) noexcept {
		const float s = a + b;
		const float v = s - a;
		const float e = (a - (s - v)) + (b - v);
		return DoubleSingle(s, e);
	}

	[[nodiscard]] static constexpr DoubleSingle two_diff(float a, float b) noexcept {
		const float s = a - b;
		const float v = s - a;
		const float e = (a - (s - v)) - (b + v);
		return DoubleSingle(s, e);
	}

	[[nodiscard]] static constexpr DoubleSingle two_prod(float a, float b) noexcept {
		const float p = a * b;
		if consteval {
			const float e = static_cast<float>(static_cast<double>(a) * static_cast<double>(b) - static_cast<double>(p));
			return DoubleSingle(p, e);
		} else {
			const float e = std::fma(a, b, -p);
			return DoubleSingle(p, e);
		}
	}

	[[nodiscard]] constexpr DoubleSingle operator+() const noexcept {
		return *this;
	}

	[[nodiscard]] constexpr DoubleSingle operator-() const noexcept {
		return DoubleSingle(-hi, -lo);
	}

	[[nodiscard]] constexpr DoubleSingle operator+(const DoubleSingle& rhs) const noexcept {
		const DoubleSingle st = two_sum(hi, rhs.hi);
		const DoubleSingle th = two_sum(lo, rhs.lo);
		const float c = st.lo + th.hi;
		const DoubleSingle v = two_sum(st.hi, c);
		const float w = v.lo + th.lo;
		return two_sum(v.hi, w);
	}

	[[nodiscard]] constexpr DoubleSingle operator-(const DoubleSingle& rhs) const noexcept {
		return *this + (-rhs);
	}

	[[nodiscard]] constexpr DoubleSingle operator*(const DoubleSingle& rhs) const noexcept {
		const DoubleSingle p = two_prod(hi, rhs.hi);
		float c = 0.0f;
		if consteval {
			c = static_cast<float>(static_cast<double>(hi) * static_cast<double>(rhs.lo) + (static_cast<double>(lo) * static_cast<double>(rhs.hi) + static_cast<double>(p.lo)));
		} else {
			c = std::fma(hi, rhs.lo, std::fma(lo, rhs.hi, p.lo));
		}
		return two_sum(p.hi, c);
	}

	[[nodiscard]] constexpr DoubleSingle operator/(const DoubleSingle& rhs) const noexcept {
		const float q1 = hi / rhs.hi;
		const DoubleSingle r = *this - rhs * DoubleSingle(q1);
		const float q2 = r.hi / rhs.hi;
		const DoubleSingle r2 = r - rhs * DoubleSingle(q2);
		const float q3 = r2.hi / rhs.hi;
		const DoubleSingle q_sum = quick_two_sum(q1, q2);
		return q_sum + DoubleSingle(q3);
	}

	[[nodiscard]] constexpr DoubleSingle operator+(float scalar) const noexcept {
		return *this + DoubleSingle(scalar);
	}

	[[nodiscard]] constexpr DoubleSingle operator-(float scalar) const noexcept {
		return *this - DoubleSingle(scalar);
	}

	[[nodiscard]] constexpr DoubleSingle operator*(float scalar) const noexcept {
		return *this * DoubleSingle(scalar);
	}

	[[nodiscard]] constexpr DoubleSingle operator/(float scalar) const noexcept {
		return *this / DoubleSingle(scalar);
	}

	constexpr DoubleSingle& operator+=(const DoubleSingle& rhs) noexcept {
		*this = *this + rhs;
		return *this;
	}

	constexpr DoubleSingle& operator-=(const DoubleSingle& rhs) noexcept {
		*this = *this - rhs;
		return *this;
	}

	constexpr DoubleSingle& operator*=(const DoubleSingle& rhs) noexcept {
		*this = *this * rhs;
		return *this;
	}

	constexpr DoubleSingle& operator/=(const DoubleSingle& rhs) noexcept {
		*this = *this / rhs;
		return *this;
	}

	[[nodiscard]] constexpr bool operator==(const DoubleSingle& rhs) const noexcept {
		return (hi == rhs.hi) && (lo == rhs.lo);
	}

	[[nodiscard]] constexpr bool operator!=(const DoubleSingle& rhs) const noexcept {
		return !(*this == rhs);
	}

	[[nodiscard]] constexpr bool operator<(const DoubleSingle& rhs) const noexcept {
		if (hi < rhs.hi) return true;
		if (hi > rhs.hi) return false;
		return lo < rhs.lo;
	}

	[[nodiscard]] constexpr bool operator<=(const DoubleSingle& rhs) const noexcept {
		return (*this < rhs) || (*this == rhs);
	}

	[[nodiscard]] constexpr bool operator>(const DoubleSingle& rhs) const noexcept {
		return !(*this <= rhs);
	}

	[[nodiscard]] constexpr bool operator>=(const DoubleSingle& rhs) const noexcept {
		return !(*this < rhs);
	}
};

[[nodiscard]] inline constexpr DoubleSingle operator+(float lhs, const DoubleSingle& rhs) noexcept {
	return DoubleSingle(lhs) + rhs;
}

[[nodiscard]] inline constexpr DoubleSingle operator-(float lhs, const DoubleSingle& rhs) noexcept {
	return DoubleSingle(lhs) - rhs;
}

[[nodiscard]] inline constexpr DoubleSingle operator*(float lhs, const DoubleSingle& rhs) noexcept {
	return DoubleSingle(lhs) * rhs;
}

[[nodiscard]] inline constexpr DoubleSingle operator/(float lhs, const DoubleSingle& rhs) noexcept {
	return DoubleSingle(lhs) / rhs;
}

[[nodiscard]] inline constexpr DoubleSingle ds_abs(const DoubleSingle& val) noexcept {
	if (val.hi < 0.0f) {
		return -val;
	}
	if (val.hi == 0.0f && val.lo < 0.0f) {
		return -val;
	}
	return val;
}

[[nodiscard]] inline constexpr DoubleSingle ds_max(const DoubleSingle& a, const DoubleSingle& b) noexcept {
	return (a > b) ? a : b;
}

[[nodiscard]] inline constexpr DoubleSingle ds_min(const DoubleSingle& a, const DoubleSingle& b) noexcept {
	return (a < b) ? a : b;
}

inline constexpr DoubleSingle ds_zero(0.0f, 0.0f);
inline constexpr DoubleSingle ds_one(1.0f, 0.0f);
inline constexpr DoubleSingle ds_two(2.0f, 0.0f);
inline constexpr DoubleSingle ds_half(0.5f, 0.0f);
inline constexpr DoubleSingle ds_pi(3.1415927410125732f, -8.742277657347586e-8f);
inline constexpr DoubleSingle ds_half_pi(1.5707963705062866f, -4.371138828673793e-8f);
inline constexpr DoubleSingle ds_two_pi(6.2831854820251465f, -1.7484555314695172e-7f);
inline constexpr DoubleSingle ds_ln2(0.6931471824645996f, -1.904654299957768e-9f);

[[nodiscard]] inline constexpr DoubleSingle ds_div(const DoubleSingle& a, const DoubleSingle& b) noexcept {
	return a / b;
}

[[nodiscard]] inline constexpr DoubleSingle ds_clamp(const DoubleSingle& val, const DoubleSingle& min_val, const DoubleSingle& max_val) noexcept {
	return ds_min(ds_max(val, min_val), max_val);
}

[[nodiscard]] inline DoubleSingle ds_sqrt(const DoubleSingle& val) noexcept {
	if (val.hi <= 0.0f) {
		return DoubleSingle(0.0f, 0.0f);
	}
	const float s = std::sqrt(val.hi);
	const DoubleSingle s_ds(s);
	const DoubleSingle diff = val - s_ds * s_ds;
	const float diff_f = diff.hi / (2.0f * s);
	return DoubleSingle::quick_two_sum(s, diff_f);
}

inline void ds_sincos(const DoubleSingle& theta, DoubleSingle& out_sin, DoubleSingle& out_cos) noexcept {
	const float q1 = std::floor(theta.hi * 0.6366197723675814f + 0.5f);
	DoubleSingle r = theta - DoubleSingle(q1, 0.0f) * ds_half_pi;
	const float q2 = std::floor(r.hi * 0.6366197723675814f + 0.5f);
	r = r - DoubleSingle(q2, 0.0f) * ds_half_pi;
	const int quad = (static_cast<int>(q1) + static_cast<int>(q2)) & 3;
	const DoubleSingle r2 = r * r;

	DoubleSingle s = ds_one - r2 / DoubleSingle(156.0f, 0.0f);
	s = ds_one - (r2 / DoubleSingle(110.0f, 0.0f)) * s;
	s = ds_one - (r2 / DoubleSingle(72.0f, 0.0f)) * s;
	s = ds_one - (r2 / DoubleSingle(42.0f, 0.0f)) * s;
	s = ds_one - (r2 / DoubleSingle(20.0f, 0.0f)) * s;
	s = ds_one - (r2 / DoubleSingle(6.0f, 0.0f)) * s;
	s = r * s;

	DoubleSingle c = ds_one - r2 / DoubleSingle(182.0f, 0.0f);
	c = ds_one - (r2 / DoubleSingle(132.0f, 0.0f)) * c;
	c = ds_one - (r2 / DoubleSingle(90.0f, 0.0f)) * c;
	c = ds_one - (r2 / DoubleSingle(56.0f, 0.0f)) * c;
	c = ds_one - (r2 / DoubleSingle(30.0f, 0.0f)) * c;
	c = ds_one - (r2 / DoubleSingle(12.0f, 0.0f)) * c;
	c = ds_one - (r2 / ds_two) * c;

	if (quad == 0) {
		out_sin = s;
		out_cos = c;
	} else if (quad == 1) {
		out_sin = c;
		out_cos = -s;
	} else if (quad == 2) {
		out_sin = -s;
		out_cos = -c;
	} else {
		out_sin = -c;
		out_cos = s;
	}
}

[[nodiscard]] inline DoubleSingle ds_sin(const DoubleSingle& x) noexcept {
	DoubleSingle s, c;
	ds_sincos(x, s, c);
	return s;
}

[[nodiscard]] inline DoubleSingle ds_cos(const DoubleSingle& x) noexcept {
	DoubleSingle s, c;
	ds_sincos(x, s, c);
	return c;
}

[[nodiscard]] inline DoubleSingle ds_tan(const DoubleSingle& x) noexcept {
	DoubleSingle s, c;
	ds_sincos(x, s, c);
	const DoubleSingle safe_c = (std::abs(c.hi) > 1e-30f) ? c : DoubleSingle(c.hi >= 0.0f ? 1e-30f : -1e-30f, 0.0f);
	return s / safe_c;
}

[[nodiscard]] inline DoubleSingle ds_exp(const DoubleSingle& x) noexcept {
	if (x.hi < -87.5f) {
		return ds_zero;
	}
	if (x.hi > 88.0f) {
		return DoubleSingle(3.4e38f, 0.0f);
	}
	const float kf = std::floor(x.hi / 0.6931471805599453f + 0.5f);
	const DoubleSingle r = x - DoubleSingle(kf, 0.0f) * ds_ln2;
	DoubleSingle term = ds_one;
	DoubleSingle sum = ds_one;
	for (int n = 1; n <= 14; ++n) {
		term = (term * r) / DoubleSingle(static_cast<float>(n), 0.0f);
		sum += term;
	}
	const int ki = static_cast<int>(kf);
	return DoubleSingle(std::ldexp(sum.hi, ki), std::ldexp(sum.lo, ki));
}

[[nodiscard]] inline DoubleSingle ds_tanh(const DoubleSingle& x) noexcept {
	if (x.hi > 40.0f) {
		return ds_one;
	}
	if (x.hi < -40.0f) {
		return DoubleSingle(-1.0f, 0.0f);
	}
	if (std::abs(x.hi) < 0.02f) {
		const DoubleSingle x2 = x * x;
		const DoubleSingle c1 = ds_one / DoubleSingle(3.0f, 0.0f);
		const DoubleSingle c2 = ds_two / DoubleSingle(15.0f, 0.0f);
		const DoubleSingle c3 = DoubleSingle(17.0f, 0.0f) / DoubleSingle(315.0f, 0.0f);
		DoubleSingle poly = c2 - x2 * c3;
		poly = c1 - x2 * poly;
		poly = ds_one - x2 * poly;
		return x * poly;
	}
	const DoubleSingle e2 = ds_exp(ds_two * x);
	return ds_one - ds_two / (e2 + ds_one);
}

[[nodiscard]] inline DoubleSingle ds_log(const DoubleSingle& x) noexcept {
	if (x.hi <= 0.0f) {
		return DoubleSingle(-1.0e30f, 0.0f);
	}
	int e = 0;
	static_cast<void>(std::frexp(x.hi, &e));
	const DoubleSingle xn(std::ldexp(x.hi, -e), std::ldexp(x.lo, -e));
	DoubleSingle y(std::log(xn.hi), 0.0f);
	for (int i = 0; i < 2; ++i) {
		const DoubleSingle ev = ds_exp(y);
		y += (ds_two * (xn - ev)) / (xn + ev);
	}
	return y + DoubleSingle(static_cast<float>(e), 0.0f) * ds_ln2;
}

[[nodiscard]] inline DoubleSingle ds_pow(const DoubleSingle& base, const DoubleSingle& exponent) noexcept {
	return ds_exp(exponent * ds_log(ds_max(base, DoubleSingle(1e-30f, 0.0f))));
}

[[nodiscard]] inline DoubleSingle ds_cbrt(const DoubleSingle& x) noexcept {
	if (x.hi == 0.0f && x.lo == 0.0f) {
		return ds_zero;
	}
	const float sgn = (x.hi < 0.0f) ? -1.0f : 1.0f;
	const DoubleSingle ax = ds_abs(x);
	DoubleSingle y(sgn * std::pow(ax.hi, 1.0f / 3.0f), 0.0f);
	for (int i = 0; i < 2; ++i) {
		const DoubleSingle y2 = y * y;
		y -= (y2 * y - x) / (DoubleSingle(3.0f, 0.0f) * y2);
	}
	return y;
}

[[nodiscard]] inline DoubleSingle ds_atan2(const DoubleSingle& y, const DoubleSingle& x) noexcept {
	const DoubleSingle ay = ds_abs(y);
	const DoubleSingle ax = ds_abs(x);
	if (!(ax.hi + ay.hi >= 1e-30f)) {
		return ds_zero;
	}
	int ex = 0;
	int ey = 0;
	static_cast<void>(std::frexp(std::max(ax.hi, 1e-30f), &ex));
	static_cast<void>(std::frexp(std::max(ay.hi, 1e-30f), &ey));
	const int scale_exp = std::max(ex, ey);
	const DoubleSingle xs(std::ldexp(x.hi, -scale_exp), std::ldexp(x.lo, -scale_exp));
	const DoubleSingle ys(std::ldexp(y.hi, -scale_exp), std::ldexp(y.lo, -scale_exp));
	DoubleSingle angle(std::atan2(ys.hi, xs.hi), 0.0f);
	for (int i = 0; i < 2; ++i) {
		DoubleSingle s, c;
		ds_sincos(angle, s, c);
		const DoubleSingle res = xs * s - ys * c;
		const DoubleSingle slope = xs * c + ys * s;
		if (std::abs(slope.hi) > 1e-30f) {
			angle -= res / slope;
		}
	}
	return angle;
}

[[nodiscard]] inline DoubleSingle ds_acos(const DoubleSingle& x) noexcept {
	const DoubleSingle xc = ds_clamp(x, DoubleSingle(-1.0f, 0.0f), ds_one);
	return ds_atan2(ds_sqrt(ds_max(ds_one - xc * xc, ds_zero)), xc);
}

[[nodiscard]] inline DoubleSingle ds_asin(const DoubleSingle& x) noexcept {
	const DoubleSingle xc = ds_clamp(x, DoubleSingle(-1.0f, 0.0f), ds_one);
	return ds_atan2(xc, ds_sqrt(ds_max(ds_one - xc * xc, ds_zero)));
}

[[nodiscard]] inline constexpr DoubleSingle ds_floor(const DoubleSingle& val) noexcept {
	const float f_hi = std::floor(val.hi);
	if (f_hi == val.hi) {
		return DoubleSingle::two_sum(f_hi, std::floor(val.lo));
	}
	return DoubleSingle(f_hi, 0.0f);
}

[[nodiscard]] inline bool ds_isfinite(const DoubleSingle& val) noexcept {
	return std::isfinite(val.hi) && std::isfinite(val.lo);
}

[[nodiscard]] inline constexpr DoubleSingle abs(const DoubleSingle& val) noexcept { return ds_abs(val); }
[[nodiscard]] inline constexpr DoubleSingle max(const DoubleSingle& a, const DoubleSingle& b) noexcept { return ds_max(a, b); }
[[nodiscard]] inline constexpr DoubleSingle min(const DoubleSingle& a, const DoubleSingle& b) noexcept { return ds_min(a, b); }
[[nodiscard]] inline constexpr DoubleSingle clamp(const DoubleSingle& v, const DoubleSingle& lo, const DoubleSingle& hi) noexcept { return ds_clamp(v, lo, hi); }
[[nodiscard]] inline DoubleSingle sqrt(const DoubleSingle& val) noexcept { return ds_sqrt(val); }
[[nodiscard]] inline DoubleSingle sin(const DoubleSingle& x) noexcept { return ds_sin(x); }
[[nodiscard]] inline DoubleSingle cos(const DoubleSingle& x) noexcept { return ds_cos(x); }
[[nodiscard]] inline DoubleSingle atan2(const DoubleSingle& y, const DoubleSingle& x) noexcept { return ds_atan2(y, x); }
[[nodiscard]] inline DoubleSingle acos(const DoubleSingle& x) noexcept { return ds_acos(x); }
[[nodiscard]] inline DoubleSingle exp(const DoubleSingle& x) noexcept { return ds_exp(x); }
[[nodiscard]] inline DoubleSingle log(const DoubleSingle& x) noexcept { return ds_log(x); }
[[nodiscard]] inline DoubleSingle pow(const DoubleSingle& base, const DoubleSingle& exponent) noexcept { return ds_pow(base, exponent); }
[[nodiscard]] inline DoubleSingle cbrt(const DoubleSingle& x) noexcept { return ds_cbrt(x); }
[[nodiscard]] inline constexpr DoubleSingle floor(const DoubleSingle& val) noexcept { return ds_floor(val); }
[[nodiscard]] inline bool isfinite(const DoubleSingle& val) noexcept { return ds_isfinite(val); }

}
