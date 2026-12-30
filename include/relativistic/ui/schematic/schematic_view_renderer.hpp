#pragma once

#include "relativistic/capture/path_preview.hpp"
#include "relativistic/dynamics/pn/pn_body.hpp"
#include "relativistic/dynamics/pn/pn_integrator.hpp"
#include "relativistic/dynamics/pn/pn_nbody_system.hpp"
#include "relativistic/metrics/null_cone_quantum.hpp"
#include "relativistic/observer/camera_collision.hpp"
#include "relativistic/observer/camera_projections.hpp"
#include "relativistic/observer/direction_projection.hpp"
#include "relativistic/observer/surface_geometry.hpp"
#include "relativistic/optics/cie_observer.hpp"
#include "relativistic/optics/disk_thermal_profile.hpp"
#include "relativistic/orchestrator/simulation_orchestrator.hpp"
#include "relativistic/render/bodies/body_lighting.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/ui/schematic/schematic_view_config.hpp"
#include "relativistic/ui/schematic/spatial_reference/spatial_reference_renderer.hpp"
#include "relativistic/units/unit_system.hpp"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Relativistic::UI {

class SchematicViewRenderer {
private:
	using Vec3 = std::array<double, 3>;

	struct ProjectedPoint {
		bool visible{false};
		ImVec2 screen{0.0f, 0.0f};
		double raw_x{0.0};
		double raw_y{0.0};
		double forward_depth{0.0};
	};

	struct TrailSample {
		Vec3 position{};
		double timestamp{0.0};
	};

	struct CachedPrediction {
		uint64_t state_version{0};
		double logical_time{0.0};
		int segments{0};
		double duration{0.0};
		int substeps{0};
		bool use_nbody{true};
		double max_ecc{0.98};
		std::unordered_map<uint32_t, std::vector<Vec3>> trajectories{};
	};

	Vec3 tetrad_forward_{1.0, 0.0, 0.0};
	Vec3 tetrad_right_{0.0, 1.0, 0.0};
	Vec3 tetrad_up_{0.0, 0.0, 1.0};
	Vec3 camera_position_{0.0, 0.0, 0.0};
	double fov_rad_{1.0471975511965976};
	double aspect_{1.0};
	ImVec2 rect_min_{};
	ImVec2 rect_size_{};
	Observer::ProjectionMode projection_mode_{Observer::ProjectionMode::Pinhole};
	bool allsky_preserve_aspect_{false};
	double lensing_mass_{0.0};
	double primary_horizon_radius_{0.0};
	bool apply_lensing_{false};
	double last_trail_time_{-1.0};
	std::unordered_map<uint32_t, std::deque<TrailSample>> body_trails_{};
	CachedPrediction prediction_cache_{};
	Capture::PathPreview path_preview_{};
	std::function<void(ImDrawList*)> primary_source_painter_{};
	double primary_source_horizon_{0.0};

	[[nodiscard]] static int clamp8(double value) noexcept {
		return static_cast<int>(std::clamp(value, 0.0, 255.0));
	}

	[[nodiscard]] static double dot3(const Vec3& a, const Vec3& b) noexcept {
		return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
	}

	[[nodiscard]] static Vec3 cross3(const Vec3& a, const Vec3& b) noexcept {
		return {
			a[1] * b[2] - a[2] * b[1],
			a[2] * b[0] - a[0] * b[2],
			a[0] * b[1] - a[1] * b[0]
		};
	}

	[[nodiscard]] static double norm3(const Vec3& a) noexcept {
		return std::sqrt(dot3(a, a));
	}

	[[nodiscard]] static Vec3 normalize3(const Vec3& a, const Vec3& fallback = {0.0, 0.0, 1.0}) noexcept {
		const double len = norm3(a);
		if (len <= 1.0e-15) return fallback;
		return {a[0] / len, a[1] / len, a[2] / len};
	}

	static void build_orthonormal_basis(const Vec3& normal, Vec3& e1, Vec3& e2) noexcept {
		const Vec3 helper = (std::abs(normal[2]) < 0.9) ? Vec3{0.0, 0.0, 1.0} : Vec3{1.0, 0.0, 0.0};
		e1 = normalize3(cross3(normal, helper), {1.0, 0.0, 0.0});
		e2 = cross3(normal, e1);
	}

	[[nodiscard]] bool is_allsky_projection() const noexcept {
		return projection_mode_ == Observer::ProjectionMode::Equirectangular360
			|| projection_mode_ == Observer::ProjectionMode::HammerAitoff;
	}

	[[nodiscard]] bool projection_clips_front() const noexcept {
		return projection_mode_ == Observer::ProjectionMode::Pinhole
			|| projection_mode_ == Observer::ProjectionMode::AutoZoomAberration
			|| projection_mode_ == Observer::ProjectionMode::PaniniCylindrical
			|| projection_mode_ == Observer::ProjectionMode::FisheyeOrthographic;
	}

	[[nodiscard]] double allsky_horizontal_period() const noexcept {
		if (projection_mode_ == Observer::ProjectionMode::Equirectangular360 && allsky_preserve_aspect_ && aspect_ < 2.0) {
			return static_cast<double>(rect_size_.x) / std::max(aspect_ * 0.5, 1.0e-6);
		}
		return static_cast<double>(rect_size_.x);
	}

	[[nodiscard]] bool crosses_all_sky_seam(const ProjectedPoint& a, const ProjectedPoint& b) const noexcept {
		return is_allsky_projection() && std::abs(a.raw_x - b.raw_x) > 0.45 * allsky_horizontal_period();
	}

	[[nodiscard]] bool point_inside_viewport(const ImVec2& pt) const noexcept {
		return pt.x >= rect_min_.x && pt.x <= (rect_min_.x + rect_size_.x)
			&& pt.y >= rect_min_.y && pt.y <= (rect_min_.y + rect_size_.y);
	}

	[[nodiscard]] std::optional<std::pair<double, double>> direction_to_screen_uv(double fwd, double right, double up) const noexcept {
		return Observer::direction_to_screen_uv(projection_mode_, fwd, right, up, fov_rad_);
	}

	[[nodiscard]] ProjectedPoint project(const Vec3& world_pos) const noexcept {
		const double dx = world_pos[0] - camera_position_[0];
		const double dy = world_pos[1] - camera_position_[1];
		const double dz = world_pos[2] - camera_position_[2];

		double fwd = dx * tetrad_forward_[0] + dy * tetrad_forward_[1] + dz * tetrad_forward_[2];
		double right = dx * tetrad_right_[0] + dy * tetrad_right_[1] + dz * tetrad_right_[2];
		double up = dx * tetrad_up_[0] + dy * tetrad_up_[1] + dz * tetrad_up_[2];

		if (apply_lensing_ && lensing_mass_ > 0.0) {
			const double camera_r = norm3(camera_position_);
			const double ray_r = std::sqrt(dx * dx + dy * dy + dz * dz);
			if (camera_r > 1e-6 && ray_r > 1e-6) {
				const double lens_fwd = (-camera_position_[0] * tetrad_forward_[0] - camera_position_[1] * tetrad_forward_[1] - camera_position_[2] * tetrad_forward_[2]) / camera_r;
				const double lens_right = (-camera_position_[0] * tetrad_right_[0] - camera_position_[1] * tetrad_right_[1] - camera_position_[2] * tetrad_right_[2]) / camera_r;
				const double lens_up = (-camera_position_[0] * tetrad_up_[0] - camera_position_[1] * tetrad_up_[1] - camera_position_[2] * tetrad_up_[2]) / camera_r;
				const double ray_dot_lens = std::clamp((fwd * lens_fwd + right * lens_right + up * lens_up) / ray_r, -1.0, 1.0);
				const double impact = std::max(camera_r * std::sqrt(std::max(1.0 - ray_dot_lens * ray_dot_lens, 0.0)), 2.05 * lensing_mass_);
				const double deflection = std::clamp(4.0 * lensing_mass_ / impact, 0.0, 0.35);
				fwd += ray_r * deflection * lens_fwd;
				right += ray_r * deflection * lens_right;
				up += ray_r * deflection * lens_up;
			}
		}

		ProjectedPoint pt;
		pt.forward_depth = fwd;

		const auto uv = direction_to_screen_uv(fwd, right, up);
		if (!uv.has_value()) {
			return pt;
		}

		const bool is_allsky = is_allsky_projection();
		double u_screen = uv->first;
		double v_screen = uv->second;
		if (is_allsky) {
			if (allsky_preserve_aspect_) {
				if (aspect_ < 2.0) {
					u_screen /= std::max(aspect_ * 0.5, 1.0e-6);
				} else if (aspect_ > 2.0) {
					v_screen /= std::max(2.0 / aspect_, 1.0e-6);
				}
			}
		} else {
			u_screen /= std::max(aspect_, 1.0e-6);
		}

		if (!std::isfinite(u_screen) || !std::isfinite(v_screen)) {
			return pt;
		}

		constexpr double coordinate_limit = 1.0e6;
		const double rect_width = static_cast<double>(rect_size_.x);
		const double rect_height = static_cast<double>(rect_size_.y);

		double screen_x = (u_screen * 0.5 + 0.5) * rect_width;
		double screen_y = (0.5 - v_screen * 0.5) * rect_height;
		pt.raw_x = static_cast<double>(rect_min_.x) + screen_x;
		pt.raw_y = static_cast<double>(rect_min_.y) + screen_y;
		const double offset_x = screen_x - rect_width * 0.5;
		const double offset_y = screen_y - rect_height * 0.5;
		const double extent = std::max(std::abs(offset_x), std::abs(offset_y));
		if (extent > coordinate_limit) {
			const double shrink = coordinate_limit / extent;
			screen_x = rect_width * 0.5 + offset_x * shrink;
			screen_y = rect_height * 0.5 + offset_y * shrink;
		}

		pt.screen.x = rect_min_.x + static_cast<float>(screen_x);
		pt.screen.y = rect_min_.y + static_cast<float>(screen_y);
		pt.visible = true;
		return pt;
	}

	[[nodiscard]] bool is_occluded_by_sphere(const Vec3& target, const Vec3& sphere_center, double sphere_radius) const noexcept {
		const double dx = target[0] - camera_position_[0];
		const double dy = target[1] - camera_position_[1];
		const double dz = target[2] - camera_position_[2];
		const double ox = camera_position_[0] - sphere_center[0];
		const double oy = camera_position_[1] - sphere_center[1];
		const double oz = camera_position_[2] - sphere_center[2];
		const double a_coeff = dx * dx + dy * dy + dz * dz;
		if (a_coeff <= 1e-18) return false;
		const double b_coeff = 2.0 * (ox * dx + oy * dy + oz * dz);
		const double c_coeff = ox * ox + oy * oy + oz * oz - sphere_radius * sphere_radius;
		const double discriminant = b_coeff * b_coeff - 4.0 * a_coeff * c_coeff;
		if (discriminant < 0.0) return false;
		const double entry = (-b_coeff - std::sqrt(discriminant)) / (2.0 * a_coeff);
		return entry >= 0.0 && entry < 1.0;
	}

	static void fill_projected_polygon(ImDrawList* draw_list, const std::vector<ImVec2>& points, ImVec2 center, ImU32 color) {
		const size_t count = points.size();
		if (count < 3) return;
		for (size_t i = 0; i < count; ++i) {
			draw_list->AddTriangleFilled(center, points[i], points[(i + 1U) % count], color);
		}
	}

	[[nodiscard]] bool clip_segment_to_rect(const ProjectedPoint& from, const ProjectedPoint& to, ImVec2& out_from, ImVec2& out_to) const noexcept {
		constexpr double margin = 64.0;
		const double min_x = static_cast<double>(rect_min_.x) - margin;
		const double max_x = static_cast<double>(rect_min_.x + rect_size_.x) + margin;
		const double min_y = static_cast<double>(rect_min_.y) - margin;
		const double max_y = static_cast<double>(rect_min_.y + rect_size_.y) + margin;
		const double dx = to.raw_x - from.raw_x;
		const double dy = to.raw_y - from.raw_y;
		double t0 = 0.0;
		double t1 = 1.0;
		const auto clip_edge = [&t0, &t1](double p, double q) noexcept -> bool {
			if (std::abs(p) < 1.0e-12) return q >= 0.0;
			const double t = q / p;
			if (p < 0.0) {
				if (t > t1) return false;
				t0 = std::max(t0, t);
			} else {
				if (t < t0) return false;
				t1 = std::min(t1, t);
			}
			return true;
		};
		if (!clip_edge(-dx, from.raw_x - min_x) || !clip_edge(dx, max_x - from.raw_x)
			|| !clip_edge(-dy, from.raw_y - min_y) || !clip_edge(dy, max_y - from.raw_y)) {
			return false;
		}
		out_from = ImVec2(static_cast<float>(from.raw_x + t0 * dx), static_cast<float>(from.raw_y + t0 * dy));
		out_to = ImVec2(static_cast<float>(from.raw_x + t1 * dx), static_cast<float>(from.raw_y + t1 * dy));
		return true;
	}

	[[nodiscard]] double compute_true_apparent_screen_radius(const Vec3& world_center, double physical_radius) const noexcept {
		if (physical_radius <= 0.0) return 0.0;
		const Vec3 to_cam{camera_position_[0] - world_center[0], camera_position_[1] - world_center[1], camera_position_[2] - world_center[2]};
		const double d = norm3(to_cam);
		if (d <= physical_radius * 1.0001) {
			return static_cast<double>(std::max(rect_size_.x, rect_size_.y));
		}
		const auto center_proj = project(world_center);
		if (!center_proj.visible) return 0.0;
		const Vec3 normal{to_cam[0] / d, to_cam[1] / d, to_cam[2] / d};
		const double offset = physical_radius * physical_radius / d;
		const double sil_r = physical_radius * std::sqrt(std::max(1.0 - (physical_radius / d) * (physical_radius / d), 0.0));
		const Vec3 sil_center{world_center[0] + normal[0] * offset, world_center[1] + normal[1] * offset, world_center[2] + normal[2] * offset};
		Vec3 e1{}, e2{};
		build_orthonormal_basis(normal, e1, e2);
		const double period_x = allsky_horizontal_period();
		double max_r = 0.0;
		for (int i = 0; i < 4; ++i) {
			const double a = 0.5 * std::numbers::pi_v<double> * static_cast<double>(i);
			const Vec3 edge{
				sil_center[0] + (e1[0] * std::cos(a) + e2[0] * std::sin(a)) * sil_r,
				sil_center[1] + (e1[1] * std::cos(a) + e2[1] * std::sin(a)) * sil_r,
				sil_center[2] + (e1[2] * std::cos(a) + e2[2] * std::sin(a)) * sil_r
			};
			const auto ep = project(edge);
			if (ep.visible) {
				double dx = ep.raw_x - center_proj.raw_x;
				if (projection_mode_ == Observer::ProjectionMode::Equirectangular360 && period_x > 1.0) {
					if (dx > 0.5 * period_x) dx -= period_x;
					else if (dx < -0.5 * period_x) dx += period_x;
				} else if (is_allsky_projection() && std::abs(dx) > 0.45 * period_x) {
					continue;
				}
				const double dy = ep.raw_y - center_proj.raw_y;
				max_r = std::max(max_r, std::sqrt(dx * dx + dy * dy));
			}
		}
		return max_r;
	}

	[[nodiscard]] bool build_projected_spheroid_silhouette(
		const Vec3& world_center,
		const Vec3& semi_axes,
		const Vec3& polar_axis,
		double min_px,
		double max_px,
		double pixel_radius_override,
		std::vector<ImVec2>& out_points,
		ImVec2& out_center,
		float& out_mean_px_radius
	) const {
		out_points.clear();
		const auto center_proj = project(world_center);
		out_center = center_proj.visible
			? center_proj.screen
			: ImVec2(rect_min_.x + rect_size_.x * 0.5f, rect_min_.y + rect_size_.y * 0.5f);

		const double rx = std::max(semi_axes[0], 1.0e-9);
		const double ry = std::max(semi_axes[1], 1.0e-9);
		const double rz = std::max(semi_axes[2], 1.0e-9);
		const Vec3 to_cam{camera_position_[0] - world_center[0], camera_position_[1] - world_center[1], camera_position_[2] - world_center[2]};
		const Vec3 p_axis = normalize3(polar_axis, {0.0, 0.0, 1.0});
		Vec3 eq_u{}, eq_v{};
		build_orthonormal_basis(p_axis, eq_u, eq_v);

		const Vec3 cam_unit{
			dot3(to_cam, eq_u) / rx,
			dot3(to_cam, eq_v) / ry,
			dot3(to_cam, p_axis) / rz
		};
		const double d_unit = norm3(cam_unit);
		if (d_unit <= 1.0001) return false;

		const Vec3 unit_normal{cam_unit[0] / d_unit, cam_unit[1] / d_unit, cam_unit[2] / d_unit};
		Vec3 su{}, sv{};
		build_orthonormal_basis(unit_normal, su, sv);
		const double unit_offset = 1.0 / d_unit;
		const double unit_sil_r = std::sqrt(std::max(1.0 - unit_offset * unit_offset, 0.0));

		constexpr int kSegments = 72;
		out_points.reserve(kSegments + 8);
		const auto world_at_angle = [&](double angle) noexcept -> Vec3 {
			const double ca = std::cos(angle) * unit_sil_r;
			const double sa = std::sin(angle) * unit_sil_r;
			const double lu = (unit_normal[0] * unit_offset + su[0] * ca + sv[0] * sa) * rx;
			const double lv = (unit_normal[1] * unit_offset + su[1] * ca + sv[1] * sa) * ry;
			const double lw = (unit_normal[2] * unit_offset + su[2] * ca + sv[2] * sa) * rz;
			return {
				world_center[0] + eq_u[0] * lu + eq_v[0] * lv + p_axis[0] * lw,
				world_center[1] + eq_u[1] * lu + eq_v[1] * lv + p_axis[1] * lw,
				world_center[2] + eq_u[2] * lu + eq_v[2] * lv + p_axis[2] * lw
			};
		};
		const double period_x = allsky_horizontal_period();
		const auto unwrap_screen = [&](ImVec2 pt) noexcept -> ImVec2 {
			if (projection_mode_ == Observer::ProjectionMode::Equirectangular360 && period_x > 1.0 && center_proj.visible) {
				double px = static_cast<double>(pt.x);
				const double cx = static_cast<double>(out_center.x);
				while (px - cx > 0.5 * period_x) px -= period_x;
				while (px - cx < -0.5 * period_x) px += period_x;
				pt.x = static_cast<float>(px);
			}
			return pt;
		};
		double sum_r = 0.0;
		bool seam_crossed = false;
		double min_x = std::numeric_limits<double>::max();
		double max_x = std::numeric_limits<double>::lowest();
		double min_y = std::numeric_limits<double>::max();
		double max_y = std::numeric_limits<double>::lowest();
		for (int i = 0; i < kSegments; ++i) {
			Vec3 wa = world_at_angle(2.0 * std::numbers::pi_v<double> * static_cast<double>(i) / static_cast<double>(kSegments));
			Vec3 wb = world_at_angle(2.0 * std::numbers::pi_v<double> * static_cast<double>(i + 1) / static_cast<double>(kSegments));
			if (projection_clips_front() && !clip_segment_to_front(wa, wb)) {
				continue;
			}
			const auto pa = project(wa);
			const auto pb = project(wb);
			if (!pa.visible || !pb.visible) {
				continue;
			}
			if (projection_mode_ != Observer::ProjectionMode::Equirectangular360 && crosses_all_sky_seam(pa, pb)) {
				seam_crossed = true;
				break;
			}
			const ImVec2 sa = unwrap_screen(pa.screen);
			const ImVec2 sb = unwrap_screen(pb.screen);
			if (out_points.empty()) {
				out_points.push_back(sa);
				min_x = std::min(min_x, static_cast<double>(sa.x));
				max_x = std::max(max_x, static_cast<double>(sa.x));
				min_y = std::min(min_y, static_cast<double>(sa.y));
				max_y = std::max(max_y, static_cast<double>(sa.y));
			}
			out_points.push_back(sb);
			min_x = std::min(min_x, static_cast<double>(sb.x));
			max_x = std::max(max_x, static_cast<double>(sb.x));
			min_y = std::min(min_y, static_cast<double>(sb.y));
			max_y = std::max(max_y, static_cast<double>(sb.y));
		}
		if (seam_crossed || out_points.size() < 3) {
			out_points.clear();
			return false;
		}
		if (!center_proj.visible) {
			out_center = ImVec2(static_cast<float>(0.5 * (min_x + max_x)), static_cast<float>(0.5 * (min_y + max_y)));
		}
		for (const auto& pt : out_points) {
			const double dx = static_cast<double>(pt.x - out_center.x);
			const double dy = static_cast<double>(pt.y - out_center.y);
			sum_r += std::sqrt(dx * dx + dy * dy);
		}

		if (out_points.size() < 3) return false;
		const double raw_mean_r = std::max(sum_r / static_cast<double>(out_points.size()), 1.0e-6);
		const double effective_max_px = (pixel_radius_override >= 0.0) ? max_px : std::max(max_px, static_cast<double>(std::max(rect_size_.x, rect_size_.y)) * 1.5);
		const double target_r = (pixel_radius_override >= 0.0)
			? std::clamp(pixel_radius_override, min_px, max_px)
			: std::clamp(raw_mean_r, min_px, effective_max_px);
		const float scale = static_cast<float>(target_r / raw_mean_r);
		if (std::abs(scale - 1.0f) > 1.0e-3f) {
			for (auto& pt : out_points) {
				pt.x = out_center.x + (pt.x - out_center.x) * scale;
				pt.y = out_center.y + (pt.y - out_center.y) * scale;
			}
		}
		out_mean_px_radius = static_cast<float>(target_r);
		return true;
	}

	struct OccluderSphere {
		Vec3 center{0.0, 0.0, 0.0};
		double radius{0.0};
	};

	struct DepthDrawItem {
		enum class Kind : uint8_t { Line, Text };
		Kind kind{Kind::Line};
		double depth{0.0};
		ImVec2 p0{0.0f, 0.0f};
		ImVec2 p1{0.0f, 0.0f};
		ImU32 color{0};
		float thickness{1.0f};
		float scale{1.0f};
		bool background{false};
		float bg_opacity{0.0f};
		std::string text{};
	};

	mutable std::vector<OccluderSphere> active_occluders_{};
	mutable std::vector<DepthDrawItem> depth_queue_{};

	[[nodiscard]] bool segment_occluded_by_spheres(const Vec3& mid) const noexcept {
		for (const auto& s : active_occluders_) {
			if (s.radius > 0.0 && is_occluded_by_sphere(mid, s.center, s.radius)) {
				return true;
			}
		}
		return false;
	}

	void emit_segment_3d(const Vec3& a, const Vec3& b, ImU32 color, float thickness) const {
		Vec3 wa = a;
		Vec3 wb = b;
		if (projection_clips_front() && !clip_segment_to_front(wa, wb)) {
			return;
		}
		const Vec3 mid{0.5 * (wa[0] + wb[0]), 0.5 * (wa[1] + wb[1]), 0.5 * (wa[2] + wb[2])};
		if (segment_occluded_by_spheres(mid)) {
			return;
		}
		const auto pa = project(wa);
		const auto pb = project(wb);
		if (!pa.visible || !pb.visible || crosses_all_sky_seam(pa, pb)) {
			return;
		}
		ImVec2 ca, cb;
		if (!clip_segment_to_rect(pa, pb, ca, cb)) {
			return;
		}
		DepthDrawItem item;
		item.kind = DepthDrawItem::Kind::Line;
		item.depth = 0.5 * (pa.forward_depth + pb.forward_depth);
		item.p0 = ca;
		item.p1 = cb;
		item.color = color;
		item.thickness = thickness;
		depth_queue_.push_back(std::move(item));
	}

	void emit_text_3d(const Vec3& world, const ImVec2& offset_px, const std::string& label, ImU32 color, float scale = 1.0f, bool background = false, float bg_opacity = 0.0f) const {
		if (label.empty() || segment_occluded_by_spheres(world)) {
			return;
		}
		const auto p = project(world);
		if (!p.visible || !point_inside_viewport(p.screen)) {
			return;
		}
		DepthDrawItem item;
		item.kind = DepthDrawItem::Kind::Text;
		item.depth = p.forward_depth;
		item.p0 = ImVec2(p.screen.x + offset_px.x, p.screen.y + offset_px.y);
		item.color = color;
		item.scale = scale;
		item.background = background;
		item.bg_opacity = bg_opacity;
		item.text = label;
		depth_queue_.push_back(std::move(item));
	}

	void flush_depth_queue_until(ImDrawList* draw_list, size_t& cursor, double min_depth_inclusive) const {
		while (cursor < depth_queue_.size() && depth_queue_[cursor].depth >= min_depth_inclusive) {
			const auto& item = depth_queue_[cursor++];
			if (item.kind == DepthDrawItem::Kind::Line) {
				draw_list->AddLine(item.p0, item.p1, item.color, item.thickness);
			} else {
				const float font_size = ImGui::GetFontSize() * item.scale;
				const ImVec2 base = ImGui::CalcTextSize(item.text.c_str());
				const ImVec2 sz(base.x * item.scale, base.y * item.scale);
				const ImVec2 pos(item.p0.x, item.p0.y - sz.y * 0.5f);
				if (item.background) {
					draw_list->AddRectFilled(
						ImVec2(pos.x - 3.0f, pos.y - 1.0f),
						ImVec2(pos.x + sz.x + 3.0f, pos.y + sz.y + 1.0f),
						IM_COL32(8, 10, 18, clamp8(static_cast<double>(item.bg_opacity) * 255.0)),
						3.0f
					);
				}
				draw_list->AddText(nullptr, font_size, pos, item.color, item.text.c_str());
			}
		}
	}

	void draw_projected_sphere_wireframe(
		ImDrawList* draw_list,
		const Vec3& center,
		const Vec3& semi_axes,
		const Vec3& polar_axis,
		int lat_lines,
		int lon_lines,
		int segments,
		ImU32 major_color,
		ImU32 minor_color,
		float thickness
	) const {
		lat_lines = std::max(lat_lines, 1);
		lon_lines = std::max(lon_lines, 1);
		segments = std::max(segments, 8);

		const Vec3 p_axis = normalize3(polar_axis, {0.0, 0.0, 1.0});
		Vec3 eq_u{}, eq_v{};
		build_orthonormal_basis(p_axis, eq_u, eq_v);
		const double rx = semi_axes[0];
		const double ry = semi_axes[1];
		const double rz = semi_axes[2];

		static_cast<void>(draw_list);
		for (int lat = 1; lat < lat_lines; ++lat) {
			const double theta = std::numbers::pi_v<double> * static_cast<double>(lat) / static_cast<double>(lat_lines);
			const bool major = (lat == lat_lines / 2);
			const double sin_t = std::sin(theta);
			const double cos_t = std::cos(theta);
			Vec3 prev_p{};
			for (int i = 0; i <= segments; ++i) {
				const double phi = 2.0 * std::numbers::pi_v<double> * static_cast<double>(i) / static_cast<double>(segments);
				const double cu = rx * sin_t * std::cos(phi);
				const double cv = ry * sin_t * std::sin(phi);
				const double cw = rz * cos_t;
				const Vec3 p{
					center[0] + eq_u[0] * cu + eq_v[0] * cv + p_axis[0] * cw,
					center[1] + eq_u[1] * cu + eq_v[1] * cv + p_axis[1] * cw,
					center[2] + eq_u[2] * cu + eq_v[2] * cv + p_axis[2] * cw
				};
				if (i > 0) {
					emit_segment_3d(prev_p, p, major ? major_color : minor_color, major ? thickness * 1.4f : thickness);
				}
				prev_p = p;
			}
		}

		for (int lon = 0; lon < lon_lines; ++lon) {
			const double phi = 2.0 * std::numbers::pi_v<double> * static_cast<double>(lon) / static_cast<double>(lon_lines);
			const double cp = std::cos(phi);
			const double sp = std::sin(phi);
			Vec3 prev_p{};
			for (int i = 0; i <= segments; ++i) {
				const double theta = std::numbers::pi_v<double> * static_cast<double>(i) / static_cast<double>(segments);
				const double sin_t = std::sin(theta);
				const double cos_t = std::cos(theta);
				const double cu = rx * sin_t * cp;
				const double cv = ry * sin_t * sp;
				const double cw = rz * cos_t;
				const Vec3 p{
					center[0] + eq_u[0] * cu + eq_v[0] * cv + p_axis[0] * cw,
					center[1] + eq_u[1] * cu + eq_v[1] * cv + p_axis[1] * cw,
					center[2] + eq_u[2] * cu + eq_v[2] * cv + p_axis[2] * cw
				};
				if (i > 0) {
					emit_segment_3d(prev_p, p, minor_color, thickness);
				}
				prev_p = p;
			}
		}
	}

	void draw_polyline_3d(ImDrawList* draw_list, const std::vector<Vec3>& points, ImU32 color, float thickness, bool closed) const {
		static_cast<void>(draw_list);
		if (points.size() < 2) return;
		const bool curved = (projection_mode_ != Observer::ProjectionMode::Pinhole) || apply_lensing_;
		const int subdivisions = curved ? 10 : 1;
		const size_t seg_count = closed ? points.size() : (points.size() - 1U);
		for (size_t i = 0; i < seg_count; ++i) {
			Vec3 a = points[i];
			Vec3 b = points[(i + 1U) % points.size()];
			if (projection_clips_front() && !clip_segment_to_front(a, b)) {
				continue;
			}
			Vec3 prev_p = a;
			for (int s = 1; s <= subdivisions; ++s) {
				const double t = static_cast<double>(s) / static_cast<double>(subdivisions);
				const Vec3 p{a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
				emit_segment_3d(prev_p, p, color, thickness);
				prev_p = p;
			}
		}
	}

	void draw_orbit_ring(
		ImDrawList* draw_list,
		const Vec3& center,
		const Vec3& axis,
		double radius,
		ImU32 color,
		float thickness,
		double,
		bool front_half
	) const {
		static_cast<void>(draw_list);
		if (radius <= 0.0 || !front_half) return;
		const Vec3 unit_axis = normalize3(axis, {0.0, 0.0, 1.0});
		Vec3 u{}, v{};
		build_orthonormal_basis(unit_axis, u, v);
		constexpr int segments = 96;
		Vec3 prev_p{};
		for (int i = 0; i <= segments; ++i) {
			const double angle = 2.0 * std::numbers::pi_v<double> * static_cast<double>(i) / static_cast<double>(segments);
			const double c = std::cos(angle);
			const double s = std::sin(angle);
			const Vec3 point{
				center[0] + radius * (c * u[0] + s * v[0]),
				center[1] + radius * (c * u[1] + s * v[1]),
				center[2] + radius * (c * u[2] + s * v[2])
			};
			if (i > 0) {
				emit_segment_3d(prev_p, point, color, thickness);
			}
			prev_p = point;
		}
	}

	void draw_offscreen_indicator(
		ImDrawList* draw_list,
		const Vec3& world_position,
		const std::string& label,
		const OffscreenIndicatorConfig& style,
		const ProjectedPoint& proj,
		ImU32 color_override = 0,
		double size_override = -1.0
	) const {
		if (rect_size_.x <= 0.0f || rect_size_.y <= 0.0f || !style.enabled) return;

		const double dx = world_position[0] - camera_position_[0];
		const double dy = world_position[1] - camera_position_[1];
		const double dz = world_position[2] - camera_position_[2];
		const ImVec2 center(rect_min_.x + rect_size_.x * 0.5f, rect_min_.y + rect_size_.y * 0.5f);

		ImVec2 dir{};
		if (proj.visible && proj.forward_depth > 0.0) {
			const double sx = static_cast<double>(proj.screen.x - center.x);
			const double sy = static_cast<double>(proj.screen.y - center.y);
			const double slen = std::sqrt(sx * sx + sy * sy);
			if (slen > 1.0e-9) {
				dir = ImVec2(static_cast<float>(sx / slen), static_cast<float>(sy / slen));
			} else {
				dir = ImVec2(0.0f, -1.0f);
			}
		} else {
			const double cam_right = dx * tetrad_right_[0] + dy * tetrad_right_[1] + dz * tetrad_right_[2];
			const double cam_up = dx * tetrad_up_[0] + dy * tetrad_up_[1] + dz * tetrad_up_[2];
			const double bearing_length = std::sqrt(cam_right * cam_right + cam_up * cam_up);
			if (bearing_length > 1e-12) {
				dir.x = static_cast<float>(cam_right / bearing_length);
				dir.y = static_cast<float>(-cam_up / bearing_length);
			} else {
				dir = ImVec2(0.0f, -1.0f);
			}
		}

		const float margin = static_cast<float>(style.edge_margin_px);
		const float half_w = std::max(rect_size_.x * 0.5f - margin, 1.0f);
		const float half_h = std::max(rect_size_.y * 0.5f - margin, 1.0f);

		float scale_x = std::numeric_limits<float>::max();
		float scale_y = std::numeric_limits<float>::max();
		if (std::abs(dir.x) > 1e-6f) scale_x = half_w / std::abs(dir.x);
		if (std::abs(dir.y) > 1e-6f) scale_y = half_h / std::abs(dir.y);
		const float scale = std::min(scale_x, scale_y);
		if (!std::isfinite(scale)) return;

		const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
		const float arrow_size = static_cast<float>(size_override >= 0.0
			? size_override
			: (style.scale_with_distance
				? std::clamp(style.base_size_px * (60.0 / std::max(distance, 1.0)), style.min_size_px, style.max_size_px)
				: style.base_size_px));

		ImU32 indicator_color = (color_override != 0) ? color_override : ImGui::ColorConvertFloat4ToU32(ImVec4(style.fixed_color[0], style.fixed_color[1], style.fixed_color[2], style.fixed_color[3]));
		if (style.fade_with_distance) {
			const float fade = static_cast<float>(std::clamp(style.fade_reference_distance / std::max(distance, 1.0), 0.15, 1.0));
			const ImVec4 base = ImGui::ColorConvertU32ToFloat4(indicator_color);
			indicator_color = ImGui::ColorConvertFloat4ToU32(ImVec4(base.x, base.y, base.z, base.w * fade));
		}

		const ImVec2 edge_point(center.x + dir.x * scale, center.y + dir.y * scale);
		const ImVec2 perp{-dir.y, dir.x};

		switch (style.shape) {
			case OffscreenIndicatorShape::Diamond: {
				const ImVec2 top(edge_point.x + dir.x * arrow_size, edge_point.y + dir.y * arrow_size);
				const ImVec2 bottom(edge_point.x - dir.x * arrow_size, edge_point.y - dir.y * arrow_size);
				const ImVec2 left(edge_point.x + perp.x * arrow_size, edge_point.y + perp.y * arrow_size);
				const ImVec2 right(edge_point.x - perp.x * arrow_size, edge_point.y - perp.y * arrow_size);
				draw_list->AddQuadFilled(top, left, bottom, right, indicator_color);
				break;
			}
			case OffscreenIndicatorShape::Dot: {
				draw_list->AddCircleFilled(edge_point, arrow_size * 0.6f, indicator_color, 16);
				break;
			}
			case OffscreenIndicatorShape::Chevron: {
				const ImVec2 tip(edge_point.x + dir.x * arrow_size, edge_point.y + dir.y * arrow_size);
				const ImVec2 base_a(edge_point.x - dir.x * arrow_size * 0.2f + perp.x * arrow_size * 0.7f, edge_point.y - dir.y * arrow_size * 0.2f + perp.y * arrow_size * 0.7f);
				const ImVec2 base_b(edge_point.x - dir.x * arrow_size * 0.2f - perp.x * arrow_size * 0.7f, edge_point.y - dir.y * arrow_size * 0.2f - perp.y * arrow_size * 0.7f);
				draw_list->AddLine(base_a, tip, indicator_color, 2.5f);
				draw_list->AddLine(base_b, tip, indicator_color, 2.5f);
				break;
			}
			case OffscreenIndicatorShape::Triangle:
			default: {
				const ImVec2 tip(edge_point.x + dir.x * arrow_size, edge_point.y + dir.y * arrow_size);
				const ImVec2 base_a(edge_point.x - dir.x * arrow_size + perp.x * arrow_size * 0.6f, edge_point.y - dir.y * arrow_size + perp.y * arrow_size * 0.6f);
				const ImVec2 base_b(edge_point.x - dir.x * arrow_size - perp.x * arrow_size * 0.6f, edge_point.y - dir.y * arrow_size - perp.y * arrow_size * 0.6f);
				draw_list->AddTriangleFilled(tip, base_a, base_b, indicator_color);
				break;
			}
		}

		if (style.show_label) {
			std::string full_label = label;
			if (style.show_distance_in_label) {
				char dist_buf[32];
				std::snprintf(dist_buf, sizeof(dist_buf), " (%.3g)", distance);
				full_label += dist_buf;
			}
			const ImVec2 text_size = ImGui::CalcTextSize(full_label.c_str());
			const float text_x = std::clamp(edge_point.x - dir.x * 18.0f - text_size.x * 0.5f, rect_min_.x + 4.0f, rect_min_.x + rect_size_.x - text_size.x - 4.0f);
			const float text_y = std::clamp(edge_point.y - dir.y * 18.0f - text_size.y * 0.5f, rect_min_.y + 4.0f, rect_min_.y + rect_size_.y - text_size.y - 4.0f);
			draw_list->AddText(ImVec2(text_x, text_y), indicator_color, full_label.c_str());
		}
	}

	[[nodiscard]] static double body_scalar_value(const Dynamics::PostNewtonianBody& body, SchematicColorCodingMode mode) noexcept {
		switch (mode) {
			case SchematicColorCodingMode::ByMass:
				return body.mass;
			case SchematicColorCodingMode::BySpeed:
				return body.speed();
			case SchematicColorCodingMode::BySpinMagnitude:
				return body.spin_magnitude();
			case SchematicColorCodingMode::ByKineticEnergy:
				return body.kinetic_energy();
			case SchematicColorCodingMode::ByTemperature:
				return body.temperature;
			case SchematicColorCodingMode::ByChargeMagnitude:
				return std::abs(body.charge);
			case SchematicColorCodingMode::ByDensity: {
				const double volume = (4.0 / 3.0) * std::numbers::pi_v<double> * std::pow(std::max(body.radius, 1e-12), 3.0);
				return body.mass / volume;
			}
			case SchematicColorCodingMode::ByDistanceFromCenter:
				return norm3(body.position);
			case SchematicColorCodingMode::Uniform:
			default:
				return 0.0;
		}
	}

	[[nodiscard]] static double body_parameter_source_value(const Dynamics::PostNewtonianBody& body, SchematicSphereParameterSource source) noexcept {
		switch (source) {
			case SchematicSphereParameterSource::Speed:
				return body.speed();
			case SchematicSphereParameterSource::KineticEnergy:
				return body.kinetic_energy();
			case SchematicSphereParameterSource::SpinMagnitude:
				return body.spin_magnitude();
			case SchematicSphereParameterSource::PhysicalRadius:
				return body.radius;
			case SchematicSphereParameterSource::Mass:
			default:
				return body.mass;
		}
	}

	[[nodiscard]] static std::array<float, 3> blackbody_to_rgb(double temp_k) noexcept {
		struct Stop { double temp; std::array<float, 3> rgb; };
		static constexpr std::array<Stop, 8> table{{
			{ 800.0,   {1.00f, 0.22f, 0.00f} },
			{ 1500.0,  {1.00f, 0.45f, 0.10f} },
			{ 3000.0,  {1.00f, 0.70f, 0.40f} },
			{ 5778.0,  {1.00f, 0.97f, 0.90f} },
			{ 8000.0,  {0.85f, 0.90f, 1.00f} },
			{ 15000.0, {0.65f, 0.80f, 1.00f} },
			{ 30000.0, {0.40f, 0.60f, 1.00f} },
			{ 40000.0, {0.30f, 0.45f, 1.00f} }
		}};
		const double T = std::clamp(temp_k, 800.0, 40000.0);
		if (T <= table.front().temp) return table.front().rgb;
		if (T >= table.back().temp) return table.back().rgb;
		for (size_t i = 0; i < table.size() - 1; ++i) {
			if (T >= table[i].temp && T <= table[i + 1].temp) {
				const float frac = static_cast<float>((T - table[i].temp) / (table[i + 1].temp - table[i].temp));
				return {
					table[i].rgb[0] + frac * (table[i + 1].rgb[0] - table[i].rgb[0]),
					table[i].rgb[1] + frac * (table[i + 1].rgb[1] - table[i].rgb[1]),
					table[i].rgb[2] + frac * (table[i + 1].rgb[2] - table[i].rgb[2])
				};
			}
		}
		return table.back().rgb;
	}

	[[nodiscard]] static ImU32 compute_intelligent_color(const Dynamics::PostNewtonianBody& body) noexcept {
		const double temp = (body.temperature > 0.0) ? body.temperature : 5778.0;
		auto bb_rgb = blackbody_to_rgb(temp);
		std::array<float, 3> comp_shift{0.0f, 0.0f, 0.0f};
		float brightness_boost = 0.0f;
		const char comp_char = static_cast<char>(std::toupper(static_cast<unsigned char>(body.composition[0])));
		switch (comp_char) {
			case 'H': comp_shift = { -0.02f,  0.02f,  0.06f }; break;
			case 'C': comp_shift = {  0.12f, -0.05f, -0.05f }; break;
			case 'R': comp_shift = {  0.12f,  0.07f, -0.05f }; break;
			case 'M': comp_shift = {  0.00f,  0.00f,  0.00f }; brightness_boost = 0.12f; break;
			case 'G': comp_shift = {  0.08f,  0.05f, -0.02f }; break;
			case 'N': comp_shift = { -0.05f,  0.05f,  0.20f }; break;
			default: break;
		}
		const double charge_n = std::clamp(body.charge / 5.0, -1.0, 1.0);
		float charge_r = 0.0f, charge_g = 0.0f, charge_b = 0.0f;
		if (charge_n > 0.0) {
			charge_r = static_cast<float>(charge_n * 0.15);
			charge_g = static_cast<float>(charge_n * 0.10);
		} else if (charge_n < 0.0) {
			charge_r = static_cast<float>(-charge_n * 0.08);
			charge_b = static_cast<float>(-charge_n * 0.15);
		}
		const double spin_n = std::clamp(body.spin_magnitude() / std::max(body.mass, 1e-9), 0.0, 1.0);
		const float spin_blue_add = static_cast<float>(spin_n * 0.14);
		const double vol = (4.0 / 3.0) * std::numbers::pi_v<double> * std::pow(std::max(body.radius, 1e-6), 3.0);
		const double density = body.mass / std::max(vol, 1e-12);
		const double density_n = std::clamp(std::log10(density + 1.0) / 8.0, 0.0, 1.0);
		const float brightness_mult = static_cast<float>(0.65 + 0.35 * density_n) + brightness_boost;
		const double compactness = std::clamp(2.0 * body.mass / std::max(body.radius, 1e-6), 0.0, 0.95);
		const float redshift_r_add = static_cast<float>(compactness * 0.25);
		const float redshift_b_sub = static_cast<float>(compactness * 0.15);
		const float r = std::clamp((bb_rgb[0] + comp_shift[0] + charge_r + redshift_r_add) * brightness_mult, 0.0f, 1.0f);
		const float g = std::clamp((bb_rgb[1] + comp_shift[1] + charge_g) * brightness_mult, 0.0f, 1.0f);
		const float b = std::clamp((bb_rgb[2] + comp_shift[2] + charge_b + spin_blue_add - redshift_b_sub) * brightness_mult, 0.0f, 1.0f);
		return IM_COL32(clamp8(static_cast<double>(r) * 255.0), clamp8(static_cast<double>(g) * 255.0), clamp8(static_cast<double>(b) * 255.0), 255);
	}

	[[nodiscard]] static ImU32 compute_coded_color(SchematicColorCodingMode mode, double value, double min_v, double max_v, const std::array<float, 4>& fallback_color) noexcept {
		if (mode == SchematicColorCodingMode::Uniform || max_v <= min_v) {
			return ImGui::ColorConvertFloat4ToU32(ImVec4(fallback_color[0], fallback_color[1], fallback_color[2], fallback_color[3]));
		}
		const double t = std::clamp((value - min_v) / (max_v - min_v), 0.0, 1.0);
		const auto rgb = schematic_heatmap_gradient(t);
		return ImGui::ColorConvertFloat4ToU32(ImVec4(rgb[0], rgb[1], rgb[2], fallback_color[3]));
	}

	[[nodiscard]] static ImU32 thermal_disk_color(double kelvin, int alpha) noexcept {
		const double temperature = std::clamp(kelvin, 800.0, 60000.0);
		constexpr double second_radiation_constant = 0.0143877688;
		constexpr int samples = 24;
		Optics::ColorXYZ xyz{};
		for (int i = 0; i <= samples; ++i) {
			const double lambda_nm = 380.0 + static_cast<double>(i) * (400.0 / static_cast<double>(samples));
			const double lambda_m = lambda_nm * 1e-9;
			const double exponent = second_radiation_constant / (lambda_m * temperature);
			if (exponent > 700.0) continue;
			const double lambda_um = lambda_nm * 1e-3;
			const double radiance = 1.0 / (std::pow(lambda_um, 5.0) * std::expm1(exponent));
			const double weight = (i == 0 || i == samples) ? 0.5 : 1.0;
			xyz.x += weight * radiance * Optics::CIE1931Observer::x_bar(lambda_nm);
			xyz.y += weight * radiance * Optics::CIE1931Observer::y_bar(lambda_nm);
			xyz.z += weight * radiance * Optics::CIE1931Observer::z_bar(lambda_nm);
		}
		Optics::ColorRGB linear = Optics::CIE1931Observer::xyz_to_linear_srgb(xyz);
		const double peak = std::max({linear.r, linear.g, linear.b, 1e-30});
		linear = Optics::ColorRGB{linear.r / peak, linear.g / peak, linear.b / peak};
		const Optics::ColorRGB srgb = Optics::CIE1931Observer::linear_to_srgb(linear);
		const auto channel = [](double v) noexcept {
			return static_cast<int>(std::clamp(0.2 + 0.8 * v, 0.0, 1.0) * 255.0 + 0.5);
		};
		return IM_COL32(channel(srgb.r), channel(srgb.g), channel(srgb.b), alpha);
	}

	static void draw_scaled_polygon(
		ImDrawList* draw_list,
		const std::vector<ImVec2>& base_pts,
		ImVec2 center,
		float scale,
		ImVec2 offset,
		ImU32 fill_color,
		ImU32 stroke_color = 0,
		float stroke_thickness = 1.0f
	) {
		if (base_pts.size() < 3) return;
		std::vector<ImVec2> pts;
		pts.reserve(base_pts.size());
		for (const auto& p : base_pts) {
			pts.emplace_back(center.x + offset.x + (p.x - center.x) * scale, center.y + offset.y + (p.y - center.y) * scale);
		}
		if (fill_color != 0) {
			fill_projected_polygon(draw_list, pts, ImVec2(center.x + offset.x, center.y + offset.y), fill_color);
		}
		if (stroke_color != 0) {
			draw_list->AddPolyline(pts.data(), static_cast<int>(pts.size()), stroke_color, ImDrawFlags_Closed, stroke_thickness);
		}
	}

	void draw_body_halo(
		ImDrawList* draw_list,
		const std::vector<ImVec2>& silhouette,
		ImVec2 center,
		const std::array<float, 4>& halo_color,
		float halo_strength,
		float halo_radius_factor
	) const {
		if (halo_strength <= 0.0f || silhouette.size() < 3) return;
		constexpr int passes = 5;
		for (int i = passes; i >= 1; --i) {
			const float t = static_cast<float>(i) / static_cast<float>(passes);
			const float scale = 1.0f + (halo_radius_factor - 1.0f) * t;
			const float alpha = halo_color[3] * halo_strength * (1.0f - t * 0.85f) * 0.32f;
			const ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(halo_color[0], halo_color[1], halo_color[2], alpha));
			draw_scaled_polygon(draw_list, silhouette, center, scale, ImVec2(0.0f, 0.0f), col);
		}
	}

	void draw_body_outline(
		ImDrawList* draw_list,
		const std::vector<ImVec2>& silhouette,
		ImVec2 center,
		float mean_px_r,
		const SchematicBodyOutlineStyle& outline
	) const {
		if (!outline.enabled || silhouette.size() < 3) return;
		if (outline.glow_enabled && outline.glow_radius > 0.0f && mean_px_r > 0.0f) {
			constexpr int glow_passes = 4;
			for (int i = glow_passes; i >= 1; --i) {
				const float t = static_cast<float>(i) / static_cast<float>(glow_passes);
				const float scale = 1.0f + (outline.glow_radius * t) / std::max(mean_px_r, 1.0f);
				const float alpha = outline.glow_color[3] * outline.glow_alpha * (1.0f - t * 0.7f) * 0.4f;
				const ImU32 glow_col = ImGui::ColorConvertFloat4ToU32(ImVec4(outline.glow_color[0], outline.glow_color[1], outline.glow_color[2], alpha));
				draw_scaled_polygon(draw_list, silhouette, center, scale, ImVec2(0.0f, 0.0f), 0, glow_col, outline.thickness + outline.glow_radius * t * 0.4f);
			}
		}
		const ImU32 outline_col = ImGui::ColorConvertFloat4ToU32(ImVec4(outline.color[0], outline.color[1], outline.color[2], outline.color[3]));
		draw_list->AddPolyline(silhouette.data(), static_cast<int>(silhouette.size()), outline_col, ImDrawFlags_Closed, outline.thickness);
	}

	void draw_shaded_polygon(
		ImDrawList* draw_list,
		const std::vector<ImVec2>& silhouette,
		ImVec2 center,
		float mean_px_r,
		ImU32 primary_color,
		const std::array<float, 4>& secondary_color,
		const SchematicBodyShadingConfig& shading
	) const {
		const ImVec4 base = ImGui::ColorConvertU32ToFloat4(primary_color);
		float sr = base.x * shading.ambient_strength;
		float sg = base.y * shading.ambient_strength;
		float sb = base.z * shading.ambient_strength;
		if (shading.use_secondary_color_as_shadow) {
			sr = 0.5f * (sr + secondary_color[0] * shading.ambient_strength);
			sg = 0.5f * (sg + secondary_color[1] * shading.ambient_strength);
			sb = 0.5f * (sb + secondary_color[2] * shading.ambient_strength);
		}
		const ImU32 shadow_col = ImGui::ColorConvertFloat4ToU32(ImVec4(sr, sg, sb, base.w));
		fill_projected_polygon(draw_list, silhouette, center, shadow_col);

		const Vec3 world_l = normalize3({
			static_cast<double>(shading.light_direction[0]),
			static_cast<double>(shading.light_direction[1]),
			static_cast<double>(shading.light_direction[2])
		}, {0.0, 0.0, 1.0});
		const double cam_lx = dot3(world_l, tetrad_right_);
		const double cam_ly = -dot3(world_l, tetrad_up_);
		const double cam_lz = dot3(world_l, tetrad_forward_);
		const float l2_len = static_cast<float>(std::sqrt(cam_lx * cam_lx + cam_ly * cam_ly));
		ImVec2 light_dir_2d{0.0f, 0.0f};
		if (l2_len > 1.0e-4f) {
			light_dir_2d.x = static_cast<float>(cam_lx) / l2_len;
			light_dir_2d.y = static_cast<float>(cam_ly) / l2_len;
		}
		const float softness = std::clamp(shading.shadow_terminator_softness, 0.0f, 1.0f);
		const float front_lit = static_cast<float>(std::clamp(0.5 - 0.5 * cam_lz + 0.25 * static_cast<double>(softness), 0.08, 1.0));
		const float shift = mean_px_r * 0.24f * (1.0f - 0.45f * static_cast<float>(std::abs(cam_lz)));

		const ImU32 diff_col = ImGui::ColorConvertFloat4ToU32(ImVec4(
			std::clamp(base.x * shading.diffuse_strength * front_lit, 0.0f, 1.0f),
			std::clamp(base.y * shading.diffuse_strength * front_lit, 0.0f, 1.0f),
			std::clamp(base.z * shading.diffuse_strength * front_lit, 0.0f, 1.0f),
			base.w
		));
		const float term_outer = std::clamp(0.80f + 0.14f * softness, 0.75f, 0.96f);
		const float term_inner = std::clamp(0.50f + 0.18f * softness, 0.45f, 0.78f);
		draw_scaled_polygon(draw_list, silhouette, center, term_outer, ImVec2(light_dir_2d.x * shift, light_dir_2d.y * shift), diff_col);
		draw_scaled_polygon(draw_list, silhouette, center, term_inner, ImVec2(light_dir_2d.x * shift * 1.35f, light_dir_2d.y * shift * 1.35f), primary_color);

		if (shading.specular_strength > 0.001f && cam_lz < 0.3) {
			const float spec_alpha = std::clamp(shading.specular_strength * front_lit, 0.0f, 1.0f) * base.w;
			const ImU32 spec_col = ImGui::ColorConvertFloat4ToU32(ImVec4(1.0f, 1.0f, 1.0f, spec_alpha));
			const float spec_scale = std::clamp(0.24f - shading.specular_shininess * 0.003f, 0.04f, 0.24f);
			draw_scaled_polygon(draw_list, silhouette, center, spec_scale, ImVec2(light_dir_2d.x * shift * 1.65f, light_dir_2d.y * shift * 1.65f), spec_col);
		}

		if (shading.limb_darkening_power > 0.01f) {
			const float limb_alpha = std::clamp(shading.limb_darkening_power * 0.65f, 0.0f, 0.95f);
			const ImU32 limb_col = IM_COL32(8, 10, 18, clamp8(255.0 * static_cast<double>(limb_alpha)));
			draw_list->AddPolyline(silhouette.data(), static_cast<int>(silhouette.size()), limb_col, ImDrawFlags_Closed, std::max(mean_px_r * 0.14f, 1.2f));
		}
	}

	void draw_gradient_polygon(
		ImDrawList* draw_list,
		const std::vector<ImVec2>& silhouette,
		ImVec2 center,
		float mean_px_r,
		const std::vector<SchematicGradientStop>& stops,
		bool radial,
		float angle_deg
	) const {
		if (stops.empty() || silhouette.size() < 3) return;
		if (radial) {
			for (int i = static_cast<int>(stops.size()) - 1; i >= 0; --i) {
				const auto& stop = stops[static_cast<size_t>(i)];
				const float scale = std::clamp(1.0f - stop.position * 0.85f, 0.05f, 1.0f);
				const ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(stop.color[0], stop.color[1], stop.color[2], stop.color[3]));
				draw_scaled_polygon(draw_list, silhouette, center, scale, ImVec2(0.0f, 0.0f), col);
			}
		} else {
			const float rad = angle_deg * (std::numbers::pi_v<float> / 180.0f);
			const ImVec2 dir{std::cos(rad), std::sin(rad)};
			const size_t stop_count = stops.size();
			for (size_t i = 0; i < stop_count; ++i) {
				const auto& stop = stops[i];
				const float pos_offset = (stop.position - 0.5f) * mean_px_r * 0.7f;
				const float scale = 1.0f - static_cast<float>(i) * (0.6f / static_cast<float>(std::max<size_t>(stop_count, 1)));
				const ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(stop.color[0], stop.color[1], stop.color[2], stop.color[3]));
				draw_scaled_polygon(draw_list, silhouette, center, scale, ImVec2(dir.x * pos_offset, dir.y * pos_offset), col);
			}
		}
	}

	void draw_object_shape(
		ImDrawList* draw_list,
		const Vec3& center_world,
		const Vec3& semi_axes,
		const Vec3& polar_axis,
		const SchematicObjectDisplayConfig& style,
		ImU32 color,
		double pixel_radius_override,
		const std::array<float, 4>& secondary_color = {0.18f, 0.30f, 0.75f, 1.0f},
		float atmosphere_thickness = 0.0f,
		const std::array<float, 4>& atmosphere_color = {0.3f, 0.6f, 1.0f, 0.4f},
		bool has_rings = false
	) const {
		const auto center_proj = project(center_world);
		const double cam_dist = norm3({camera_position_[0] - center_world[0], camera_position_[1] - center_world[1], camera_position_[2] - center_world[2]});
		const double max_axis = std::max({semi_axes[0], semi_axes[1], semi_axes[2]});

		if (style.shape == SchematicObjectShape::Point) {
			if (center_proj.visible) {
				draw_list->AddCircleFilled(center_proj.screen, static_cast<float>(style.point_pixel_radius), color, 20);
			}
			return;
		}

		if (cam_dist <= max_axis * 1.001) {
			if (style.sphere_style == SchematicSphereStyle::Wireframe) {
				draw_projected_sphere_wireframe(draw_list, center_world, semi_axes, polar_axis, style.wireframe_rings, style.wireframe_segments, style.wireframe_segments, color, color, 1.1f);
			}
			return;
		}

		std::vector<ImVec2> silhouette;
		ImVec2 sil_center = center_proj.visible ? center_proj.screen : ImVec2(rect_min_.x + rect_size_.x * 0.5f, rect_min_.y + rect_size_.y * 0.5f);
		float mean_px_r = static_cast<float>(style.sphere_min_pixel_radius);
		if (!build_projected_spheroid_silhouette(center_world, semi_axes, polar_axis, style.sphere_min_pixel_radius, style.sphere_max_pixel_radius, pixel_radius_override, silhouette, sil_center, mean_px_r)) {
			if (style.sphere_style == SchematicSphereStyle::Wireframe) {
				draw_projected_sphere_wireframe(draw_list, center_world, semi_axes, polar_axis, style.wireframe_rings, style.wireframe_segments, style.wireframe_segments, color, color, 1.1f);
			} else if (center_proj.visible && point_inside_viewport(center_proj.screen)) {
				const float fallback_r = static_cast<float>(std::clamp(pixel_radius_override >= 0.0 ? pixel_radius_override : compute_true_apparent_screen_radius(center_world, max_axis), style.sphere_min_pixel_radius, style.sphere_max_pixel_radius));
				draw_list->AddCircleFilled(center_proj.screen, fallback_r, color, 24);
			}
			return;
		}

		const double eq_radius = std::max(semi_axes[0], semi_axes[1]);
		if (has_rings && style.show_rings) {
			const ImU32 ring_col = ImGui::ColorConvertFloat4ToU32(ImVec4(style.ring_color[0], style.ring_color[1], style.ring_color[2], style.ring_color[3]));
			draw_orbit_ring(draw_list, center_world, polar_axis, eq_radius * 1.45, ring_col, 1.3f, center_proj.forward_depth, false);
			draw_orbit_ring(draw_list, center_world, polar_axis, eq_radius * 2.10, ring_col, 1.6f, center_proj.forward_depth, false);
		}

		draw_body_halo(draw_list, silhouette, sil_center, style.halo_color, style.halo_strength, style.halo_radius_factor);

		if (style.show_atmosphere && atmosphere_thickness > 1.0e-4f) {
			const float atmo_scale = 1.0f + std::clamp(atmosphere_thickness, 0.02f, 0.45f);
			const ImU32 atmo_col = ImGui::ColorConvertFloat4ToU32(ImVec4(atmosphere_color[0], atmosphere_color[1], atmosphere_color[2], std::clamp(atmosphere_color[3] * style.atmosphere_opacity, 0.0f, 0.85f)));
			draw_scaled_polygon(draw_list, silhouette, sil_center, atmo_scale, ImVec2(0.0f, 0.0f), atmo_col);
		}

		switch (style.sphere_style) {
			case SchematicSphereStyle::RealisticShaded:
				draw_shaded_polygon(draw_list, silhouette, sil_center, mean_px_r, color, secondary_color, style.shading);
				break;
			case SchematicSphereStyle::GradientFill:
				draw_gradient_polygon(draw_list, silhouette, sil_center, mean_px_r, style.gradient_stops, style.gradient_radial, style.gradient_angle_deg);
				break;
			case SchematicSphereStyle::Opaque: {
				fill_projected_polygon(draw_list, silhouette, sil_center, color);
				draw_list->AddPolyline(silhouette.data(), static_cast<int>(silhouette.size()), IM_COL32(12, 16, 26, 210), ImDrawFlags_Closed, 1.2f);
				break;
			}
			case SchematicSphereStyle::Translucent: {
				const ImVec4 col4 = ImGui::ColorConvertU32ToFloat4(color);
				const ImU32 faded = ImGui::ColorConvertFloat4ToU32(ImVec4(col4.x, col4.y, col4.z, static_cast<float>(style.translucency_alpha)));
				fill_projected_polygon(draw_list, silhouette, sil_center, faded);
				draw_list->AddPolyline(silhouette.data(), static_cast<int>(silhouette.size()), color, ImDrawFlags_Closed, 1.3f);
				break;
			}
			case SchematicSphereStyle::Wireframe:
			default: {
				Vec3 wire_axes = semi_axes;
				if (pixel_radius_override >= 0.0) {
					const double true_px = compute_true_apparent_screen_radius(center_world, std::max(semi_axes[0], 1.0e-6));
					const double factor = (true_px > 1.0e-3) ? (static_cast<double>(mean_px_r) / true_px) : 1.0;
					wire_axes = {semi_axes[0] * factor, semi_axes[1] * factor, semi_axes[2] * factor};
				}
				draw_projected_sphere_wireframe(draw_list, center_world, wire_axes, polar_axis, style.wireframe_rings, style.wireframe_segments, style.wireframe_segments, color, color, 1.1f);
				break;
			}
		}

		draw_body_outline(draw_list, silhouette, sil_center, mean_px_r, style.outline);

		if (has_rings && style.show_rings) {
			const ImU32 ring_col = ImGui::ColorConvertFloat4ToU32(ImVec4(style.ring_color[0], style.ring_color[1], style.ring_color[2], style.ring_color[3]));
			draw_orbit_ring(draw_list, center_world, polar_axis, eq_radius * 1.45, ring_col, 1.3f, center_proj.forward_depth, true);
			draw_orbit_ring(draw_list, center_world, polar_axis, eq_radius * 2.10, ring_col, 1.6f, center_proj.forward_depth, true);
		}
	}

	void draw_vector_segment_styled(
		ImDrawList* draw_list,
		const ImVec2& start,
		const ImVec2& end,
		SchematicVectorLineStyle line_style,
		ImU32 color,
		float thickness,
		bool show_outline,
		ImU32 outline_color
	) const {
		if (line_style == SchematicVectorLineStyle::Solid) {
			if (show_outline) {
				draw_list->AddLine(start, end, outline_color, thickness + 2.0f);
			}
			draw_list->AddLine(start, end, color, thickness);
			return;
		}
		const float dx = end.x - start.x;
		const float dy = end.y - start.y;
		const float total_len = std::sqrt(dx * dx + dy * dy);
		if (total_len < 1.0e-3f) return;
		const float ux = dx / total_len;
		const float uy = dy / total_len;
		const float dash_len = (line_style == SchematicVectorLineStyle::Dashed) ? 7.0f : 2.5f;
		const float gap_len = (line_style == SchematicVectorLineStyle::Dashed) ? 4.5f : 4.0f;
		float pos = 0.0f;
		while (pos < total_len) {
			const float seg_end = std::min(pos + dash_len, total_len);
			const ImVec2 p0(start.x + ux * pos, start.y + uy * pos);
			const ImVec2 p1(start.x + ux * seg_end, start.y + uy * seg_end);
			if (line_style == SchematicVectorLineStyle::Dotted) {
				if (show_outline) draw_list->AddCircleFilled(p0, thickness * 0.65f + 1.0f, outline_color, 8);
				draw_list->AddCircleFilled(p0, thickness * 0.65f, color, 8);
			} else {
				if (show_outline) draw_list->AddLine(p0, p1, outline_color, thickness + 2.0f);
				draw_list->AddLine(p0, p1, color, thickness);
			}
			pos += dash_len + gap_len;
		}
	}

	void draw_vector_head_styled(
		ImDrawList* draw_list,
		const ImVec2& end_point,
		const ImVec2& screen_dir,
		SchematicVectorHeadStyle head_style,
		float head,
		ImU32 color,
		float thickness
	) const {
		if (head_style == SchematicVectorHeadStyle::None) return;
		const ImVec2 perp{-screen_dir.y, screen_dir.x};
		const ImVec2 base{end_point.x - screen_dir.x * head, end_point.y - screen_dir.y * head};
		switch (head_style) {
			case SchematicVectorHeadStyle::OpenChevron:
				draw_list->AddLine(ImVec2(base.x + perp.x * head * 0.55f, base.y + perp.y * head * 0.55f), end_point, color, std::max(thickness, 1.5f));
				draw_list->AddLine(ImVec2(base.x - perp.x * head * 0.55f, base.y - perp.y * head * 0.55f), end_point, color, std::max(thickness, 1.5f));
				break;
			case SchematicVectorHeadStyle::Diamond: {
				const ImVec2 tip(end_point.x + screen_dir.x * head * 0.45f, end_point.y + screen_dir.y * head * 0.45f);
				const ImVec2 tail(end_point.x - screen_dir.x * head * 0.65f, end_point.y - screen_dir.y * head * 0.65f);
				const ImVec2 mid(end_point.x - screen_dir.x * head * 0.10f, end_point.y - screen_dir.y * head * 0.10f);
				draw_list->AddQuadFilled(
					tip,
					ImVec2(mid.x + perp.x * head * 0.45f, mid.y + perp.y * head * 0.45f),
					tail,
					ImVec2(mid.x - perp.x * head * 0.45f, mid.y - perp.y * head * 0.45f),
					color
				);
				break;
			}
			case SchematicVectorHeadStyle::FilledTriangle:
			default:
				draw_list->AddTriangleFilled(
					end_point,
					ImVec2(base.x + perp.x * head * 0.5f, base.y + perp.y * head * 0.5f),
					ImVec2(base.x - perp.x * head * 0.5f, base.y - perp.y * head * 0.5f),
					color
				);
				break;
		}
	}

	void draw_body_vector(
		ImDrawList* draw_list,
		const Vec3& origin_world,
		const Vec3& unit_direction_world,
		double magnitude,
		const SchematicVectorStyle& style,
		ImU32 color,
		const char* value_label = nullptr
	) const {
		if (!style.fixed_screen_length && magnitude <= 1e-15) return;

		const auto origin_proj = project(origin_world);
		if (!origin_proj.visible) return;

		const ImVec4 c4 = ImGui::ColorConvertU32ToFloat4(color);
		const float opacity = std::clamp(style.opacity, 0.0f, 1.0f);
		const ImU32 final_col = ImGui::ColorConvertFloat4ToU32(ImVec4(c4.x, c4.y, c4.z, c4.w * opacity));
		const ImU32 outline_col = ImGui::ColorConvertFloat4ToU32(ImVec4(style.outline_color[0], style.outline_color[1], style.outline_color[2], style.outline_color[3] * opacity));
		const float thickness = static_cast<float>(style.line_thickness_px);
		const float head = static_cast<float>(style.head_size_px);

		if (style.length_mode == SchematicVectorLengthMode::WorldUnits && !style.fixed_screen_length) {
			const double world_len = style.use_log_scaling
				? (std::log10(1.0 + magnitude * std::max(style.length_scale, 1.0e-9)) * std::max(style.world_length_scale, 1.0e-6))
				: (magnitude * std::max(style.world_length_scale, 1.0e-9));
			const Vec3 end_world{
				origin_world[0] + unit_direction_world[0] * world_len,
				origin_world[1] + unit_direction_world[1] * world_len,
				origin_world[2] + unit_direction_world[2] * world_len
			};
			const Vec3 start_world = style.bidirectional
				? Vec3{
					origin_world[0] - unit_direction_world[0] * world_len,
					origin_world[1] - unit_direction_world[1] * world_len,
					origin_world[2] - unit_direction_world[2] * world_len
				}
				: origin_world;
			const auto start_proj = project(start_world);
			const auto end_proj = project(end_world);
			if (!start_proj.visible || !end_proj.visible || crosses_all_sky_seam(start_proj, end_proj)) return;
			draw_vector_segment_styled(draw_list, start_proj.screen, end_proj.screen, style.line_style, final_col, thickness, style.show_outline, outline_col);
			ImVec2 sdir{end_proj.screen.x - start_proj.screen.x, end_proj.screen.y - start_proj.screen.y};
			const float slen = std::sqrt(sdir.x * sdir.x + sdir.y * sdir.y);
			if (slen > 1.0e-4f) {
				sdir.x /= slen;
				sdir.y /= slen;
				draw_vector_head_styled(draw_list, end_proj.screen, sdir, style.head_style, head, final_col, thickness);
				if (style.bidirectional) {
					draw_vector_head_styled(draw_list, start_proj.screen, ImVec2(-sdir.x, -sdir.y), style.head_style, head, final_col, thickness);
				}
			}
			if (style.show_value_label && value_label != nullptr && value_label[0] != '\0') {
				const ImVec2 sz = ImGui::CalcTextSize(value_label);
				const ImVec2 tpos(end_proj.screen.x + 5.0f, end_proj.screen.y - 7.0f);
				draw_list->AddRectFilled(ImVec2(tpos.x - 2.0f, tpos.y - 1.0f), ImVec2(tpos.x + sz.x + 2.0f, tpos.y + sz.y + 1.0f), IM_COL32(8, 10, 16, 175), 3.0f);
				draw_list->AddText(tpos, final_col, value_label);
			}
			return;
		}

		const double distance_to_camera = std::max(norm3({
			origin_world[0] - camera_position_[0],
			origin_world[1] - camera_position_[1],
			origin_world[2] - camera_position_[2]
		}), 1e-6);
		const double probe_distance = distance_to_camera * 0.02;

		const Vec3 probe_world{
			origin_world[0] + unit_direction_world[0] * probe_distance,
			origin_world[1] + unit_direction_world[1] * probe_distance,
			origin_world[2] + unit_direction_world[2] * probe_distance
		};
		const auto probe_proj = project(probe_world);
		if (!probe_proj.visible) return;

		ImVec2 screen_dir{probe_proj.screen.x - origin_proj.screen.x, probe_proj.screen.y - origin_proj.screen.y};
		const float dir_len = std::sqrt(screen_dir.x * screen_dir.x + screen_dir.y * screen_dir.y);
		if (dir_len < 1e-5f) return;
		screen_dir.x /= dir_len;
		screen_dir.y /= dir_len;

		double pixel_length = style.min_pixel_length;
		if (style.fixed_screen_length) {
			pixel_length = std::clamp(style.max_pixel_length, 4.0, 400.0);
		} else if (style.use_log_scaling) {
			const double scaled = std::log10(1.0 + magnitude * std::max(style.length_scale, 1.0e-9)) * 28.0;
			pixel_length = std::clamp(scaled, style.min_pixel_length, style.max_pixel_length);
		} else {
			pixel_length = std::clamp(magnitude * style.length_scale, style.min_pixel_length, style.max_pixel_length);
		}

		const ImVec2 end_point{
			origin_proj.screen.x + screen_dir.x * static_cast<float>(pixel_length),
			origin_proj.screen.y + screen_dir.y * static_cast<float>(pixel_length)
		};
		const ImVec2 start_point = style.bidirectional
			? ImVec2(origin_proj.screen.x - screen_dir.x * static_cast<float>(pixel_length), origin_proj.screen.y - screen_dir.y * static_cast<float>(pixel_length))
			: origin_proj.screen;

		draw_vector_segment_styled(draw_list, start_point, end_point, style.line_style, final_col, thickness, style.show_outline, outline_col);
		draw_vector_head_styled(draw_list, end_point, screen_dir, style.head_style, head, final_col, thickness);
		if (style.bidirectional) {
			draw_vector_head_styled(draw_list, start_point, ImVec2(-screen_dir.x, -screen_dir.y), style.head_style, head, final_col, thickness);
		}

		if (style.show_value_label && value_label != nullptr && value_label[0] != '\0') {
			const ImVec2 sz = ImGui::CalcTextSize(value_label);
			const ImVec2 tpos(end_point.x + 5.0f, end_point.y - 7.0f);
			draw_list->AddRectFilled(ImVec2(tpos.x - 2.0f, tpos.y - 1.0f), ImVec2(tpos.x + sz.x + 2.0f, tpos.y + sz.y + 1.0f), IM_COL32(8, 10, 16, 175), 3.0f);
			draw_list->AddText(tpos, final_col, value_label);
		}
	}

	void draw_all_body_vectors(ImDrawList* draw_list, const Dynamics::PostNewtonianBody& body, const SchematicViewConfig& cfg, ImU32 body_color, const Units::UnitDisplayPreferences* unit_prefs = nullptr) const {
		const double effective_radius = std::max(body.effective_radius(), 1e-4);

		const auto emit = [&](SchematicVectorKind kind, const Vec3& raw_vec, double magnitude, const std::string& label_text) {
			const auto& style = cfg.vector_style(kind);
			if (!style.enabled) return;

			Vec3 direction = (style.orientation_mode == SchematicVectorOrientationMode::FixedWorldAxis) ? style.fixed_direction : raw_vec;
			const double dir_len = norm3(direction);
			if (dir_len < 1e-12) return;
			direction = {direction[0] / dir_len, direction[1] / dir_len, direction[2] / dir_len};

			Vec3 origin = body.position;
			const double radial_offset = (style.placement == SchematicVectorPlacement::AtSurface ? 1.0 : 0.0) + style.tail_offset_radii;
			if (std::abs(radial_offset) > 1.0e-6) {
				origin = {
					body.position[0] + direction[0] * effective_radius * radial_offset,
					body.position[1] + direction[1] * effective_radius * radial_offset,
					body.position[2] + direction[2] * effective_radius * radial_offset
				};
			}

			const ImU32 color = style.use_automatic_color
				? body_color
				: ImGui::ColorConvertFloat4ToU32(ImVec4(style.manual_color[0], style.manual_color[1], style.manual_color[2], style.manual_color[3]));

			draw_body_vector(draw_list, origin, direction, magnitude, style, color, style.show_value_label ? label_text.c_str() : nullptr);
		};

		const double force_magnitude = body.mass * norm3(body.acceleration);
		const Vec3 orbital_l = cross3(body.position, {body.mass * body.velocity[0], body.mass * body.velocity[1], body.mass * body.velocity[2]});
		const Vec3 rot_axis{static_cast<double>(body.rotation_axis_3d[0]), static_cast<double>(body.rotation_axis_3d[1]), static_cast<double>(body.rotation_axis_3d[2])};
		const double rot_mag = (std::abs(body.rotation_speed_3d) > 1.0e-9f) ? static_cast<double>(std::abs(body.rotation_speed_3d)) : std::abs(body.rotation_speed);

		const std::string v_lbl = unit_prefs ? ("v=" + Units::format_velocity(body.speed(), unit_prefs->velocity, 2)) : ("v=" + std::to_string(body.speed()).substr(0, 6));
		const std::string f_lbl = unit_prefs ? ("F=" + Units::format_force(force_magnitude, unit_prefs->force, 2)) : ("F=" + std::to_string(force_magnitude).substr(0, 6));
		char s_buf[48], w_buf[48], l_buf[48];
		std::snprintf(s_buf, sizeof(s_buf), "S=%.3g", body.spin_magnitude());
		std::snprintf(w_buf, sizeof(w_buf), "w=%.3g", std::max(rot_mag, 1.0e-6));
		std::snprintf(l_buf, sizeof(l_buf), "L=%.3g", norm3(orbital_l));
		emit(SchematicVectorKind::Velocity, body.velocity, body.speed(), v_lbl);
		emit(SchematicVectorKind::TotalForce, body.acceleration, force_magnitude, f_lbl);
		emit(SchematicVectorKind::Spin, body.spin, body.spin_magnitude(), std::string(s_buf));
		emit(SchematicVectorKind::RotationAxis, rot_axis, std::max(rot_mag, 1.0e-6), std::string(w_buf));
		emit(SchematicVectorKind::AngularMomentum, orbital_l, norm3(orbital_l), std::string(l_buf));
	}

	[[nodiscard]] static std::string build_object_tag(const Dynamics::PostNewtonianBody& body, const SchematicObjectDisplayConfig& style, const Units::UnitDisplayPreferences* unit_prefs = nullptr) {
		std::string tag;
		if (style.show_name_in_tag && body.has_name()) {
			tag += std::string(body.name_view());
		}
		if (style.show_id_in_tag) {
			if (!tag.empty()) tag += " ";
			tag += "#" + std::to_string(body.id);
		}
		if (style.show_mass_in_tag) {
			if (!tag.empty()) tag += " ";
			if (unit_prefs) {
				tag += "M=" + Units::format_mass(body.mass, unit_prefs->mass);
			} else {
				tag += "M=" + std::to_string(body.mass).substr(0, 6);
			}
		}
		if (style.show_speed_in_tag) {
			if (!tag.empty()) tag += " ";
			if (unit_prefs) {
				tag += "v=" + Units::format_velocity(body.speed(), unit_prefs->velocity);
			} else {
				tag += "v=" + std::to_string(body.speed()).substr(0, 6);
			}
		}
		return tag;
	}

	void draw_black_hole_instance(
		ImDrawList* draw_list,
		const Vec3& center_world,
		double mass,
		double spin_parameter,
		double charge,
		const Vec3& spin_axis,
		bool disk_enabled,
		const Render::GpuDiskProfile& disk_profile,
		bool jet_enabled,
		const Render::JetSettings* jet_settings,
		const SchematicJetStyle* jet_style,
		const SchematicBlackHoleStyle& bh_style,
		const std::string& name_prefix,
		const Units::UnitDisplayPreferences* unit_prefs,
		double length_scale,
		bool overlay_pass,
		double horizon_override = -1.0
	) const {
		const auto center_proj = project(center_world);
		const double safe_mass = std::max(mass, 1.0e-6);
		const double clamped_a = std::clamp(spin_parameter, -0.999 * safe_mass, 0.999 * safe_mass);
		const double disc = std::sqrt(std::max(safe_mass * safe_mass - clamped_a * clamped_a - charge * charge, 0.0));
		const double r_plus = (horizon_override > 0.0) ? horizon_override : (safe_mass + disc);
		const double r_minus = std::max(safe_mass - disc, 0.0);
		if (r_plus <= 0.0) return;

		const double cam_dist = norm3({camera_position_[0] - center_world[0], camera_position_[1] - center_world[1], camera_position_[2] - center_world[2]});
		const Vec3 axis = normalize3(spin_axis, {0.0, 0.0, 1.0});
		const double a_norm = std::clamp(std::abs(clamped_a) / safe_mass, 0.0, 0.999);
		const double r_ph = 2.0 * safe_mass * (1.0 + std::cos((2.0 / 3.0) * std::acos(-a_norm)));
		const double b_crit = 3.0 * std::sqrt(3.0) * safe_mass * (1.0 - 0.16 * a_norm * a_norm);
		const double isco = Optics::DiskThermalProfile::kerr_isco_radius(safe_mass, clamped_a);
		const double disk_inner = isco * static_cast<double>(std::max(disk_profile.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(disk_profile.outer_radius_mass_units) * safe_mass, disk_inner * 1.05);

		const auto draw_disk_ring_set = [&](bool front_half) {
			if (!disk_enabled || !bh_style.show_accretion_disk) return;
			const int count = std::clamp(bh_style.disk_ring_count, 2, 48);
			const double ratio = disk_outer / std::max(disk_inner, 1.0e-6);
			const int alpha_base = clamp8(255.0 * static_cast<double>(bh_style.disk_opacity));
			for (int k = 0; k < count; ++k) {
				const double t = static_cast<double>(k) / static_cast<double>(count - 1);
				const double r_ring = disk_inner * std::pow(ratio, t);
				const bool boundary = (k == 0 || k == count - 1);
				ImU32 ring_col = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.disk_manual_color[0], bh_style.disk_manual_color[1], bh_style.disk_manual_color[2], bh_style.disk_opacity * (boundary ? 1.0f : 0.65f)));
				if (bh_style.disk_use_thermal_colors) {
					const double u = std::clamp(disk_inner / std::max(r_ring, 1.0e-9), 1.0e-4, 1.0);
					const double bound = std::max(1.0 - static_cast<double>(disk_profile.zero_torque_strength) * std::sqrt(u), 0.0);
					const double base_t = std::pow(u, static_cast<double>(disk_profile.temperature_exponent)) * std::pow(bound, 0.25) * static_cast<double>(disk_profile.temperature_normalization);
					const double temp_k = static_cast<double>(disk_profile.floor_temperature_k) + std::max(static_cast<double>(disk_profile.peak_temperature_k) - static_cast<double>(disk_profile.floor_temperature_k), 0.0) * base_t;
					ring_col = thermal_disk_color(temp_k, boundary ? alpha_base : (alpha_base * 2 / 3));
				}
				draw_orbit_ring(draw_list, center_world, axis, r_ring, ring_col, boundary ? (bh_style.disk_thickness + 0.8f) : bh_style.disk_thickness, center_proj.forward_depth, front_half);
			}
		};

		{
			draw_disk_ring_set(false);
			if (bh_style.show_isco_ring && isco > 0.0) {
				const ImU32 isco_col = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.isco_color[0], bh_style.isco_color[1], bh_style.isco_color[2], bh_style.isco_color[3]));
				draw_orbit_ring(draw_list, center_world, axis, isco, isco_col, bh_style.isco_thickness, center_proj.forward_depth, false);
			}

			if (bh_style.show_ergosphere && std::abs(clamped_a) > 1.0e-6 && cam_dist > 2.0 * safe_mass) {
				const double r_ergo_eq = 2.0 * safe_mass;
				std::vector<ImVec2> ergo_sil;
				ImVec2 ergo_c{};
				float ergo_px = 0.0f;
				if (build_projected_spheroid_silhouette(center_world, {r_ergo_eq, r_ergo_eq, r_plus}, axis, bh_style.min_pixel_radius, bh_style.max_pixel_radius, -1.0, ergo_sil, ergo_c, ergo_px)) {
					const ImU32 ergo_fill = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.ergosphere_color[0], bh_style.ergosphere_color[1], bh_style.ergosphere_color[2], bh_style.ergosphere_fill_alpha));
					const ImU32 ergo_line = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.ergosphere_color[0], bh_style.ergosphere_color[1], bh_style.ergosphere_color[2], bh_style.ergosphere_color[3]));
					if (!overlay_pass) {
						fill_projected_polygon(draw_list, ergo_sil, ergo_c, ergo_fill);
					}
					draw_list->AddPolyline(ergo_sil.data(), static_cast<int>(ergo_sil.size()), ergo_line, ImDrawFlags_Closed, 1.1f);
				}
			}

			if (bh_style.show_shadow && b_crit > r_plus && cam_dist > b_crit * 1.01) {
				std::vector<ImVec2> sh_sil;
				ImVec2 sh_c{};
				float sh_px = 0.0f;
				if (build_projected_spheroid_silhouette(center_world, {b_crit, b_crit, b_crit}, axis, bh_style.min_pixel_radius, bh_style.max_pixel_radius * 2.0, -1.0, sh_sil, sh_c, sh_px)) {
					const ImU32 sh_fill = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.shadow_color[0], bh_style.shadow_color[1], bh_style.shadow_color[2], bh_style.shadow_color[3] * 0.45f));
					const ImU32 sh_line = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.shadow_color[0] + 0.35f, bh_style.shadow_color[1] + 0.35f, bh_style.shadow_color[2] + 0.45f, bh_style.shadow_color[3]));
					if (!overlay_pass) {
						fill_projected_polygon(draw_list, sh_sil, sh_c, sh_fill);
					}
					draw_list->AddPolyline(sh_sil.data(), static_cast<int>(sh_sil.size()), sh_line, ImDrawFlags_Closed, bh_style.shadow_thickness);
				}
			}

			if (bh_style.show_photon_sphere && r_ph > r_plus && cam_dist > r_ph * 1.01) {
				std::vector<ImVec2> ph_sil;
				ImVec2 ph_c{};
				float ph_px = 0.0f;
				if (build_projected_spheroid_silhouette(center_world, {r_ph, r_ph, r_ph}, axis, bh_style.min_pixel_radius, bh_style.max_pixel_radius, -1.0, ph_sil, ph_c, ph_px)) {
					const ImU32 ph_col = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.photon_sphere_color[0], bh_style.photon_sphere_color[1], bh_style.photon_sphere_color[2], bh_style.photon_sphere_color[3]));
					draw_list->AddPolyline(ph_sil.data(), static_cast<int>(ph_sil.size()), ph_col, ImDrawFlags_Closed, bh_style.photon_sphere_thickness);
				}
			}

			const ImU32 fill_col = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.fill_color[0], bh_style.fill_color[1], bh_style.fill_color[2], bh_style.fill_color[3]));
			const ImU32 out_col = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.outline_color[0], bh_style.outline_color[1], bh_style.outline_color[2], bh_style.outline_color[3]));
			if (cam_dist <= r_plus * 1.001) {
				if (!overlay_pass) {
					draw_list->AddRectFilled(rect_min_, ImVec2(rect_min_.x + rect_size_.x, rect_min_.y + rect_size_.y), IM_COL32(0, 0, 0, 140));
				}
			} else {
				std::vector<ImVec2> hor_sil;
				ImVec2 hor_c = center_proj.screen;
				float hor_px = static_cast<float>(bh_style.min_pixel_radius);
				const bool has_sil = build_projected_spheroid_silhouette(center_world, {r_plus, r_plus, r_plus}, axis, bh_style.min_pixel_radius, bh_style.max_pixel_radius, -1.0, hor_sil, hor_c, hor_px);
				if (has_sil) {
					if (bh_style.horizon_style == SchematicBlackHoleHorizonStyle::Wireframe) {
						draw_projected_sphere_wireframe(draw_list, center_world, {r_plus, r_plus, r_plus}, axis, 6, 12, 32, out_col, out_col, bh_style.outline_thickness);
					} else if (bh_style.horizon_style == SchematicBlackHoleHorizonStyle::Translucent) {
						if (!overlay_pass) {
							const ImU32 trans_fill = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.fill_color[0], bh_style.fill_color[1], bh_style.fill_color[2], bh_style.fill_color[3] * 0.45f));
							fill_projected_polygon(draw_list, hor_sil, hor_c, trans_fill);
						}
						draw_list->AddPolyline(hor_sil.data(), static_cast<int>(hor_sil.size()), out_col, ImDrawFlags_Closed, bh_style.outline_thickness);
					} else if (bh_style.horizon_style == SchematicBlackHoleHorizonStyle::Concentric) {
						if (!overlay_pass) {
							fill_projected_polygon(draw_list, hor_sil, hor_c, fill_col);
						}
						draw_list->AddPolyline(hor_sil.data(), static_cast<int>(hor_sil.size()), out_col, ImDrawFlags_Closed, bh_style.outline_thickness);
						for (double shell_mult : {1.15, 1.32}) {
							std::vector<ImVec2> shell_sil;
							ImVec2 shell_c{};
							float shell_px = 0.0f;
							const double sr = r_plus * shell_mult;
							if (build_projected_spheroid_silhouette(center_world, {sr, sr, sr}, axis, bh_style.min_pixel_radius, bh_style.max_pixel_radius, -1.0, shell_sil, shell_c, shell_px)) {
								const ImU32 shell_col = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.outline_color[0], bh_style.outline_color[1], bh_style.outline_color[2], bh_style.outline_color[3] * static_cast<float>(1.65 - shell_mult)));
								draw_list->AddPolyline(shell_sil.data(), static_cast<int>(shell_sil.size()), shell_col, ImDrawFlags_Closed, 1.0f);
							}
						}
					} else {
						if (!overlay_pass) {
							fill_projected_polygon(draw_list, hor_sil, hor_c, fill_col);
						}
						draw_list->AddPolyline(hor_sil.data(), static_cast<int>(hor_sil.size()), out_col, ImDrawFlags_Closed, bh_style.outline_thickness);
					}
				} else if (center_proj.visible && point_inside_viewport(center_proj.screen)) {
					const float fallback_r = static_cast<float>(std::clamp(compute_true_apparent_screen_radius(center_world, r_plus), bh_style.min_pixel_radius, bh_style.max_pixel_radius));
					if (!overlay_pass) {
						draw_list->AddCircleFilled(center_proj.screen, fallback_r, fill_col, 24);
					}
					draw_list->AddCircle(center_proj.screen, fallback_r, out_col, 24, bh_style.outline_thickness);
				}
			}

			if (bh_style.show_inner_horizon && r_minus > 1.0e-5) {
				std::vector<ImVec2> inner_sil;
				ImVec2 inner_c{};
				float inner_px = 0.0f;
				if (build_projected_spheroid_silhouette(center_world, {r_minus, r_minus, r_minus}, axis, 1.5, bh_style.max_pixel_radius, -1.0, inner_sil, inner_c, inner_px)) {
					const ImU32 inner_col = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.inner_horizon_color[0], bh_style.inner_horizon_color[1], bh_style.inner_horizon_color[2], bh_style.inner_horizon_color[3]));
					draw_list->AddPolyline(inner_sil.data(), static_cast<int>(inner_sil.size()), inner_col, ImDrawFlags_Closed, 1.1f);
				}
			}

			if (bh_style.show_isco_ring && isco > 0.0) {
				const ImU32 isco_col = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.isco_color[0], bh_style.isco_color[1], bh_style.isco_color[2], bh_style.isco_color[3]));
				draw_orbit_ring(draw_list, center_world, axis, isco, isco_col, bh_style.isco_thickness, center_proj.forward_depth, true);
			}
			draw_disk_ring_set(true);

			const bool draw_jet = jet_enabled && bh_style.show_jet_cones && (jet_style == nullptr || jet_style->enabled);
			if (draw_jet) {
				const SchematicJetStyle default_js{};
				const SchematicJetStyle& js = (jet_style != nullptr) ? *jet_style : default_js;
				const double base_outer = (jet_settings != nullptr) ? static_cast<double>(jet_settings->outer_radius_mass_units) : (28.0 * static_cast<double>(js.length_scale));
				const double cone_len = std::max(base_outer * safe_mass * static_cast<double>(std::max(js.length_scale, 0.1f)), r_plus * 4.0);
				const double base_acc = (jet_settings != nullptr) ? static_cast<double>(jet_settings->acceleration_radius_mass_units) : (8.0 * static_cast<double>(js.length_scale));
				const double acc_len = std::clamp(base_acc * safe_mass, r_plus * 1.5, cone_len);
				const double half_angle_deg = (jet_settings != nullptr) ? static_cast<double>(jet_settings->footpoint_edge_deg) : static_cast<double>(js.opening_angle_deg);
				const double half_angle = std::clamp(half_angle_deg * (std::numbers::pi_v<double> / 180.0), 0.05, 1.15);
				const double base_r = r_plus * std::sin(half_angle);
				const auto& tint = (js.use_jet_tint && jet_settings != nullptr)
					? std::array<float, 4>{jet_settings->tint[0], jet_settings->tint[1], jet_settings->tint[2], js.opacity}
					: js.manual_color;
				const ImU32 jet_col = ImGui::ColorConvertFloat4ToU32(ImVec4(tint[0], tint[1], tint[2], js.opacity));
				const ImU32 field_col = ImGui::ColorConvertFloat4ToU32(ImVec4(tint[0], tint[1], tint[2], js.opacity * 0.7f));
				Vec3 u{}, v{};
				build_orthonormal_basis(axis, u, v);
				const auto geom_mode = (jet_settings != nullptr) ? jet_settings->geometry : Render::JetFieldGeometry::Paraboloidal;
				const auto radius_at = [&](double z) noexcept -> double {
					const double t = std::max(z / std::max(r_plus, 1.0e-6), 1.0);
					switch (geom_mode) {
						case Render::JetFieldGeometry::Paraboloidal:
							return base_r * std::sqrt(t);
						case Render::JetFieldGeometry::Vertical:
							return base_r + 0.15 * (z - r_plus);
						case Render::JetFieldGeometry::Monopole:
						case Render::JetFieldGeometry::SplitMonopole:
						default:
							return z * std::tan(half_angle);
					}
				};
				const int ridge_count = std::clamp(js.cone_segments / 4, 4, 12);
				const double toroidal_scale = (jet_settings != nullptr) ? static_cast<double>(jet_settings->toroidal_field_scale) : 1.0;
				for (double sign : {-1.0, 1.0}) {
					if (js.show_cones) {
						const int steps_z = 8;
						for (int k = 0; k < ridge_count; ++k) {
							const double a = 2.0 * std::numbers::pi_v<double> * static_cast<double>(k) / static_cast<double>(ridge_count);
							const double ca = std::cos(a);
							const double sa = std::sin(a);
							std::vector<Vec3> ridge;
							ridge.reserve(static_cast<size_t>(steps_z) + 1);
							for (int s = 0; s <= steps_z; ++s) {
								const double z = r_plus + (cone_len - r_plus) * (static_cast<double>(s) / static_cast<double>(steps_z));
								const double rz = radius_at(z);
								ridge.push_back({
									center_world[0] + axis[0] * sign * z + (u[0] * ca + v[0] * sa) * rz,
									center_world[1] + axis[1] * sign * z + (u[1] * ca + v[1] * sa) * rz,
									center_world[2] + axis[2] * sign * z + (u[2] * ca + v[2] * sa) * rz
								});
							}
							draw_polyline_3d(draw_list, ridge, jet_col, js.line_thickness, false);
						}
						emit_segment_3d(
							{center_world[0] + axis[0] * sign * r_plus, center_world[1] + axis[1] * sign * r_plus, center_world[2] + axis[2] * sign * r_plus},
							{center_world[0] + axis[0] * sign * cone_len, center_world[1] + axis[1] * sign * cone_len, center_world[2] + axis[2] * sign * cone_len},
							field_col,
							js.line_thickness * 0.7f
						);
					}
					if (js.show_shock_rings) {
						const int ring_n = std::clamp(js.shock_ring_count, 1, 12);
						for (int r_idx = 1; r_idx <= ring_n; ++r_idx) {
							const double frac = static_cast<double>(r_idx) / static_cast<double>(ring_n);
							const double z = r_plus + (cone_len - r_plus) * frac;
							const Vec3 c_ring{center_world[0] + axis[0] * sign * z, center_world[1] + axis[1] * sign * z, center_world[2] + axis[2] * sign * z};
							draw_orbit_ring(draw_list, c_ring, axis, radius_at(z), jet_col, js.line_thickness * 0.85f, center_proj.forward_depth, true);
						}
					}
					if (js.show_acceleration_zone) {
						const Vec3 acc_c{center_world[0] + axis[0] * sign * acc_len, center_world[1] + axis[1] * sign * acc_len, center_world[2] + axis[2] * sign * acc_len};
						const ImU32 acc_col = IM_COL32(255, 210, 90, clamp8(255.0 * static_cast<double>(js.opacity)));
						draw_orbit_ring(draw_list, acc_c, axis, radius_at(acc_len), acc_col, js.line_thickness * 1.15f, center_proj.forward_depth, true);
					}
					if (js.show_field_lines) {
						const int fl_count = std::clamp(js.field_line_count, 1, 12);
						const double twist = toroidal_scale * 2.4;
						for (int k = 0; k < fl_count; ++k) {
							const double phi0 = 2.0 * std::numbers::pi_v<double> * static_cast<double>(k) / static_cast<double>(fl_count);
							std::vector<Vec3> helix;
							helix.reserve(25);
							for (int s = 0; s <= 24; ++s) {
								const double t = static_cast<double>(s) / 24.0;
								const double z = r_plus + (cone_len - r_plus) * t;
								const double rz = radius_at(z) * 0.72;
								const double phi = phi0 + sign * twist * t;
								helix.push_back({
									center_world[0] + axis[0] * sign * z + (u[0] * std::cos(phi) + v[0] * std::sin(phi)) * rz,
									center_world[1] + axis[1] * sign * z + (u[1] * std::cos(phi) + v[1] * std::sin(phi)) * rz,
									center_world[2] + axis[2] * sign * z + (u[2] * std::cos(phi) + v[2] * std::sin(phi)) * rz
								});
							}
							draw_polyline_3d(draw_list, helix, field_col, 1.0f, false);
						}
					}
				}
				if (js.show_labels) {
					const Vec3 lbl_w{center_world[0] + axis[0] * cone_len, center_world[1] + axis[1] * cone_len, center_world[2] + axis[2] * cone_len};
					char jbuf[64];
					if (jet_settings != nullptr) {
						std::snprintf(jbuf, sizeof(jbuf), "Jet (Gamma_max=%.1f)", static_cast<double>(jet_settings->lorentz_factor_max));
					} else {
						std::snprintf(jbuf, sizeof(jbuf), "Jet");
					}
					emit_text_3d(lbl_w, ImVec2(6.0f, 0.0f), jbuf, jet_col, bh_style.label_scale);
				}
			}
		}

		if (bh_style.show_spin_axis && std::abs(clamped_a) > 1.0e-6) {
			SchematicVectorStyle axis_style{};
			axis_style.enabled = true;
			axis_style.fixed_screen_length = true;
			axis_style.max_pixel_length = std::clamp(22.0 * static_cast<double>(bh_style.spin_axis_length_scale), 16.0, 180.0);
			axis_style.head_size_px = 7.5;
			axis_style.line_thickness_px = 1.8;
			const Vec3 axis_origin{
				center_world[0] + axis[0] * r_plus,
				center_world[1] + axis[1] * r_plus,
				center_world[2] + axis[2] * r_plus
			};
			const ImU32 axis_col = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.spin_axis_color[0], bh_style.spin_axis_color[1], bh_style.spin_axis_color[2], bh_style.spin_axis_color[3]));
			draw_body_vector(draw_list, axis_origin, axis, 1.0, axis_style, axis_col);
		}

		if (bh_style.show_labels) {
			std::string label = name_prefix;
			if (bh_style.show_horizon_label) {
				char buf[96];
				if (unit_prefs != nullptr) {
					std::snprintf(buf, sizeof(buf), " r+=%s", Units::format_distance(r_plus * length_scale, unit_prefs->distance).c_str());
				} else {
					std::snprintf(buf, sizeof(buf), " r+=%.3f", r_plus);
				}
				label += buf;
			}
			if (bh_style.show_mass_in_label) {
				char buf[64];
				if (unit_prefs != nullptr) {
					std::snprintf(buf, sizeof(buf), " M=%s", Units::format_mass(safe_mass, unit_prefs->mass).c_str());
				} else {
					std::snprintf(buf, sizeof(buf), " M=%.3g", safe_mass);
				}
				label += buf;
			}
			if (bh_style.show_spin_in_label) {
				char buf[48];
				std::snprintf(buf, sizeof(buf), " a/M=%.3f", clamped_a / safe_mass);
				label += buf;
			}
			if (bh_style.show_shadow_label && b_crit > 0.0) {
				char buf[48];
				std::snprintf(buf, sizeof(buf), " b_crit=%.2fM", b_crit / safe_mass);
				label += buf;
			}
			if (bh_style.show_isco_label && isco > 0.0) {
				char buf[48];
				std::snprintf(buf, sizeof(buf), " ISCO=%.2fM", isco / safe_mass);
				label += buf;
			}
			const ImU32 bh_lbl_col = ImGui::ColorConvertFloat4ToU32(ImVec4(bh_style.label_color[0], bh_style.label_color[1], bh_style.label_color[2], bh_style.label_color[3]));
			if (!label.empty()) {
				const float px_r = static_cast<float>(std::clamp(compute_true_apparent_screen_radius(center_world, r_plus), bh_style.min_pixel_radius, bh_style.max_pixel_radius));
				emit_text_3d(center_world, ImVec2(px_r + 6.0f, 0.0f), label, bh_lbl_col, bh_style.label_scale, true, 0.72f);
			}
			if (disk_enabled && bh_style.show_accretion_disk && bh_style.show_disk_labels) {
				Vec3 u{}, v{};
				build_orthonormal_basis(axis, u, v);
				char dbuf[64];
				std::snprintf(dbuf, sizeof(dbuf), "Disk Inner (%.2fM)", disk_inner / safe_mass);
				emit_text_3d({center_world[0] + u[0] * disk_inner, center_world[1] + u[1] * disk_inner, center_world[2] + u[2] * disk_inner}, ImVec2(6.0f, 0.0f), dbuf, bh_lbl_col, bh_style.label_scale, true, 0.65f);
				std::snprintf(dbuf, sizeof(dbuf), "Disk Outer (%.2fM)", disk_outer / safe_mass);
				emit_text_3d({center_world[0] + u[0] * disk_outer, center_world[1] + u[1] * disk_outer, center_world[2] + u[2] * disk_outer}, ImVec2(6.0f, 0.0f), dbuf, bh_lbl_col, bh_style.label_scale, true, 0.65f);
			}
		}
	}

	void draw_body(ImDrawList* draw_list, const Dynamics::PostNewtonianBody& body, const SchematicViewConfig& cfg, double min_val, double max_val, const Units::UnitDisplayPreferences* unit_prefs = nullptr, double length_scale = 1.0, bool overlay_pass = false) const {
		if (!body.enabled) return;
		const auto proj = project(body.position);
		const bool on_screen = proj.visible && point_inside_viewport(proj.screen);

		if (body.is_spacetime_source) {
			const auto& bh_style = cfg.effective_black_hole_style(body.id);
			if (!on_screen) {
				if (cfg.show_tags) {
					const std::string label = body.has_name() ? std::string(body.name_view()) : ("BH #" + std::to_string(body.id));
					draw_offscreen_indicator(draw_list, body.position, label, cfg.offscreen_indicator, proj);
				}
				return;
			}
			const auto disk_prof = body.accretion_disk.to_gpu_profile();
			const std::string label = body.has_name() ? std::string(body.name_view()) : ("BH #" + std::to_string(body.id));
			const auto& sub_jet_style = cfg.effective_jet_style(body.id);
			const bool sub_jet_enabled = cfg.show_jets && sub_jet_style.enabled;
			draw_black_hole_instance(
				draw_list, body.position, body.mass, body.kerr_spin_parameter() * body.mass, body.charge,
				body.spin_axis_unit(), body.accretion_disk.enabled, disk_prof,
				sub_jet_enabled, nullptr, &sub_jet_style, bh_style, label, unit_prefs, length_scale, overlay_pass
			);
			if (cfg.show_vectors) {
				draw_all_body_vectors(draw_list, body, cfg, IM_COL32(120, 200, 255, 255), unit_prefs);
			}
			return;
		}

		const auto& style = cfg.effective_body_style(body.id);
		const double cam_dist = norm3({camera_position_[0] - body.position[0], camera_position_[1] - body.position[1], camera_position_[2] - body.position[2]});
		const double approx_screen_r = compute_true_apparent_screen_radius(body.position, std::max(body.radius, 1.0e-4) * style.radius_scale);
		const bool close_partial = !on_screen && (cam_dist <= std::max(body.radius, 1.0e-4) * style.radius_scale * 2.5 || approx_screen_r > 24.0);
		if (!on_screen && !close_partial) {
			if (cfg.show_tags) {
				const auto& indicator_style = cfg.offscreen_indicator;
				ImU32 mapped_color = 0;
				switch (indicator_style.color_source) {
					case OffscreenIndicatorColorSource::ByMass:
						mapped_color = compute_coded_color(SchematicColorCodingMode::ByMass, body.mass, 0.0, std::max(body.mass * 4.0, 1.0), style.uniform_color);
						break;
					case OffscreenIndicatorColorSource::ByDistance:
						mapped_color = compute_coded_color(SchematicColorCodingMode::ByDistanceFromCenter, body_scalar_value(body, SchematicColorCodingMode::ByDistanceFromCenter), 0.0, 500.0, style.uniform_color);
						break;
					case OffscreenIndicatorColorSource::BySpeed:
						mapped_color = compute_coded_color(SchematicColorCodingMode::BySpeed, body.speed(), 0.0, std::max(body.speed() * 2.0, 0.01), style.uniform_color);
						break;
					case OffscreenIndicatorColorSource::ByTemperature:
						mapped_color = compute_coded_color(SchematicColorCodingMode::ByTemperature, body.temperature, 0.0, 20000.0, style.uniform_color);
						break;
					case OffscreenIndicatorColorSource::Fixed:
					default:
						break;
				}
				const std::string label = body.has_name() ? std::string(body.name_view()) : ("#" + std::to_string(body.id));
				draw_offscreen_indicator(draw_list, body.position, label, indicator_style, proj, mapped_color);
			}
			return;
		}

		const double color_value = body_scalar_value(body, style.color_mode);
		const auto fallback_color = (style.color_mode == SchematicColorCodingMode::Uniform) ? body.color : style.uniform_color;
		const ImU32 color = (style.color_mode == SchematicColorCodingMode::ByPhysicalIntelligent)
			? compute_intelligent_color(body)
			: compute_coded_color(style.color_mode, color_value, min_val, max_val, fallback_color);

		double pixel_radius_override = -1.0;
		if (style.shape == SchematicObjectShape::SphereByParameter) {
			const double param_value = body_parameter_source_value(body, style.parameter_source);
			pixel_radius_override = std::clamp(param_value * style.parameter_pixel_scale, style.sphere_min_pixel_radius, style.sphere_max_pixel_radius);
		}

		Vec3 semi_axes = Observer::SurfaceGeometry::body_semi_axes(body);
		if (!style.respect_oblateness) {
			const double r = std::max(body.radius, 1e-4);
			semi_axes = {r, r, r};
		}
		for (double& ax : semi_axes) ax = std::max(ax, 1e-4) * style.radius_scale;
		const Vec3 polar_axis = style.respect_orientation
			? Vec3{static_cast<double>(body.rotation_axis_3d[0]), static_cast<double>(body.rotation_axis_3d[1]), static_cast<double>(body.rotation_axis_3d[2])}
			: Vec3{0.0, 0.0, 1.0};

		draw_object_shape(
			draw_list, body.position, semi_axes, polar_axis, style, color, pixel_radius_override,
			body.color_secondary,
			(body.atmosphere_mode != Dynamics::Body3DAtmosphereMode::None) ? static_cast<float>(body.atmosphere_thickness) : 0.0f,
			body.atmosphere_color,
			body.ring_system_enabled
		);

		if (cfg.show_vectors) {
			draw_all_body_vectors(draw_list, body, cfg, color, unit_prefs);
		}

		if (cfg.show_tags && style.show_tag) {
			const std::string tag = build_object_tag(body, style, unit_prefs);
			if (!tag.empty()) {
				double px_radius_for_tag = style.point_pixel_radius;
				if (style.shape != SchematicObjectShape::Point) {
					px_radius_for_tag = (pixel_radius_override >= 0.0)
						? pixel_radius_override
						: std::clamp(compute_true_apparent_screen_radius(body.position, semi_axes[0]), style.sphere_min_pixel_radius, style.sphere_max_pixel_radius);
				}
				const ImU32 tag_col = ImGui::ColorConvertFloat4ToU32(ImVec4(style.tag_color[0], style.tag_color[1], style.tag_color[2], style.tag_color[3]));
				emit_text_3d(body.position, ImVec2(static_cast<float>(std::max(px_radius_for_tag, style.point_pixel_radius)) + 5.0f, 0.0f), tag, tag_col, style.tag_scale, true, 0.65f);
			}
		}
	}

	void draw_central_object(ImDrawList* draw_list, const Orchestrator::SimulationOrchestrator<1024>& orchestrator, const SchematicViewConfig& cfg, bool overlay_pass = false) const {
		const Vec3 center{0.0, 0.0, 0.0};
		const auto proj = project(center);
		const auto& params = orchestrator.parameters();
		const auto& bh_style = cfg.central_black_hole_style;
		const std::string& metric_name = orchestrator.active_metric_name();

		const double cam_dist = norm3(camera_position_);
		const double central_ref_r = std::max(params.mass * 6.0, 2.0);
		if ((!proj.visible || !point_inside_viewport(proj.screen)) && cam_dist > central_ref_r * 3.0) {
			if (cfg.show_tags) {
				draw_offscreen_indicator(draw_list, center, "Central Object", cfg.offscreen_indicator, proj);
			}
			return;
		}

		if (orchestrator.has_primary_black_hole()) {
			Render::GpuCameraPushConstants tmp_push{};
			tmp_push.metric_type = Orchestrator::SimulationOrchestrator<1024>::metric_name_to_id(metric_name);
			orchestrator.apply_primary_disk_constants(tmp_push);
			const auto& unit_prefs = orchestrator.unit_preferences();
			const double len_scale = orchestrator.constants_engine().length_scale();
			const bool spin_metric = metric_name.find("Kerr") != std::string::npos;
			const bool charge_metric = metric_name.find("Reissner") != std::string::npos || metric_name.find("Newman") != std::string::npos;
			double exact_horizon = Observer::CameraCollisionField::primary_horizon_radius(params, metric_name);
			if (tmp_push.metric_type == static_cast<uint32_t>(Render::MetricId::NullConeQuantum)) {
				const Metrics::NullConeQuantumMetric<double> qm(
					params.mass, params.quantum_gamma0, params.quantum_alpha_loop,
					params.quantum_chi_anom, params.quantum_l_planck,
					orchestrator.constants_engine().sim_speed_of_light(),
					orchestrator.constants_engine().sim_gravitational_constant()
				);
				exact_horizon = qm.has_horizon() ? qm.outer_horizon_radius() : qm.core_radius();
			}
			draw_black_hole_instance(
				draw_list, center, params.mass, spin_metric ? params.spin : 0.0, charge_metric ? params.charge : 0.0,
				{0.0, 0.0, params.spin < 0.0 ? -1.0 : 1.0},
				tmp_push.primary_disk.enabled > 0.5f, tmp_push.primary_disk,
				cfg.show_jets && params.jet.enabled, &params.jet, &cfg.jet_style,
				bh_style, metric_name, &unit_prefs, len_scale, overlay_pass, exact_horizon
			);
			return;
		}

		if (metric_name.find("Morris") != std::string::npos || metric_name.find("Wormhole") != std::string::npos) {
			const double b0 = std::max(params.wormhole_throat, 1.0e-2);
			draw_projected_sphere_wireframe(draw_list, center, {b0, b0, b0}, {0.0, 0.0, 1.0}, 6, 12, 32, IM_COL32(120, 210, 255, 220), IM_COL32(70, 150, 220, 140), 1.4f);
			draw_orbit_ring(draw_list, center, {0.0, 0.0, 1.0}, b0 * 1.4, IM_COL32(150, 230, 255, 190), 1.6f, proj.forward_depth, false);
			draw_orbit_ring(draw_list, center, {0.0, 0.0, 1.0}, b0 * 1.4, IM_COL32(150, 230, 255, 190), 1.6f, proj.forward_depth, true);
			if (cfg.show_tags) {
				char buf[64];
				std::snprintf(buf, sizeof(buf), "Wormhole Throat b0=%.3g", b0);
				draw_list->AddText(ImVec2(proj.screen.x + 8.0f, proj.screen.y - 8.0f), IM_COL32(180, 235, 255, 240), buf);
			}
			return;
		}

		if (metric_name.find("Alcubierre") != std::string::npos || metric_name.find("Warp") != std::string::npos) {
			const double r_b = std::max(params.warp_bubble_radius, 0.5);
			const double wall = 1.0 / std::max(params.warp_wall_sharpness, 0.05);
			draw_projected_sphere_wireframe(draw_list, center, {r_b, r_b, r_b}, {0.0, 0.0, 1.0}, 6, 12, 32, IM_COL32(110, 235, 190, 210), IM_COL32(60, 180, 150, 130), 1.4f);
			draw_projected_sphere_wireframe(draw_list, center, {r_b + wall, r_b + wall, r_b + wall}, {0.0, 0.0, 1.0}, 4, 8, 24, IM_COL32(110, 235, 190, 100), IM_COL32(60, 180, 150, 70), 1.0f);
			if (cfg.show_tags) {
				char buf[64];
				std::snprintf(buf, sizeof(buf), "Warp Bubble R=%.3g (v=%.2fc)", r_b, params.warp_velocity);
				draw_list->AddText(ImVec2(proj.screen.x + 8.0f, proj.screen.y - 8.0f), IM_COL32(150, 245, 210, 240), buf);
			}
			return;
		}

		const double central_radius = std::max(params.wormhole_throat, 1.0e-2);
		const auto& style = cfg.central_object_style;
		const ImU32 color = ImGui::ColorConvertFloat4ToU32(ImVec4(style.uniform_color[0], style.uniform_color[1], style.uniform_color[2], style.uniform_color[3]));
		const double r = central_radius * style.radius_scale;
		draw_object_shape(draw_list, center, {r, r, r}, {0.0, 0.0, 1.0}, style, color, -1.0);
	}

	void draw_dark_matter_halos(ImDrawList* draw_list, const Orchestrator::SimulationOrchestrator<1024>& orchestrator, const SchematicViewConfig& cfg, double sim_time) const {
		const auto& dm_cfg = orchestrator.parameters().dark_matter;
		const auto& ds = cfg.dark_matter_style;
		if (!cfg.show_dark_matter || !ds.enabled || !dm_cfg.enabled || dm_cfg.count == 0U) return;

		const auto resolved = orchestrator.resolve_dark_matter_field(sim_time);
		for (uint32_t i = 0; i < dm_cfg.count && i < resolved.gpu.halo_count; ++i) {
			const auto& src = dm_cfg.halos[i];
			if (!src.enabled) continue;
			const auto& gpu = resolved.gpu.halos[i];
			const Vec3 pos{static_cast<double>(gpu.position_x), static_cast<double>(gpu.position_y), static_cast<double>(gpu.position_z)};
			const Vec3 p_axis{static_cast<double>(gpu.basis[6]), static_cast<double>(gpu.basis[7]), static_cast<double>(gpu.basis[8])};
			const double rs = std::max(static_cast<double>(gpu.scale_radius), 0.1);
			const double ay = std::max(static_cast<double>(gpu.axis_ratio_y), 0.1);
			const double az = std::max(static_cast<double>(gpu.axis_ratio_z), 0.1);
			const float base_r = ds.use_halo_tint ? gpu.tint_r : ds.manual_color[0];
			const float base_g = ds.use_halo_tint ? gpu.tint_g : ds.manual_color[1];
			const float base_b = ds.use_halo_tint ? gpu.tint_b : ds.manual_color[2];
			const ImU32 major_col = ImGui::ColorConvertFloat4ToU32(ImVec4(base_r, base_g, base_b, ds.opacity));
			const ImU32 minor_col = ImGui::ColorConvertFloat4ToU32(ImVec4(base_r, base_g, base_b, ds.opacity * 0.55f));
			const ImU32 fill_col = ImGui::ColorConvertFloat4ToU32(ImVec4(base_r, base_g, base_b, ds.fill_opacity));

			if (ds.show_scale_radius) {
				const Vec3 scale_axes{rs, rs * ay, rs * az};
				if (ds.shell_style == SchematicDarkMatterShellStyle::Translucent) {
					std::vector<ImVec2> sil;
					ImVec2 sc{};
					float spx = 0.0f;
					if (build_projected_spheroid_silhouette(pos, scale_axes, p_axis, 4.0, 600.0, -1.0, sil, sc, spx)) {
						fill_projected_polygon(draw_list, sil, sc, fill_col);
						draw_list->AddPolyline(sil.data(), static_cast<int>(sil.size()), major_col, ImDrawFlags_Closed, ds.line_thickness);
					}
				} else {
					draw_projected_sphere_wireframe(draw_list, pos, scale_axes, p_axis, ds.wireframe_rings, ds.wireframe_segments, ds.wireframe_segments, major_col, minor_col, ds.line_thickness);
				}
			}

			if (ds.show_truncation_radius && static_cast<double>(gpu.truncation_radius) > rs * 1.05) {
				const double rt = static_cast<double>(gpu.truncation_radius);
				const Vec3 trunc_axes{rt, rt * ay, rt * az};
				draw_projected_sphere_wireframe(draw_list, pos, trunc_axes, p_axis, std::max(ds.wireframe_rings / 2, 2), std::max(ds.wireframe_segments / 2, 8), ds.wireframe_segments, minor_col, minor_col, ds.line_thickness * 0.8f);
			}

			if (ds.show_density_contours || ds.shell_style == SchematicDarkMatterShellStyle::Concentric) {
				const int cnt = std::clamp(ds.contour_count, 1, 8);
				for (int k = 1; k <= cnt; ++k) {
					const double cr = rs * (0.35 * static_cast<double>(k));
					const float shell_fade = std::clamp(1.1f - 0.12f * static_cast<float>(k), 0.25f, 1.0f);
					const ImU32 c_col = ImGui::ColorConvertFloat4ToU32(ImVec4(base_r, base_g, base_b, ds.opacity * 0.65f * shell_fade));
					draw_orbit_ring(draw_list, pos, p_axis, cr, c_col, ds.line_thickness * 0.8f, 0.0, true);
					if (ds.shell_style == SchematicDarkMatterShellStyle::Concentric) {
						Vec3 perp_axis{};
						Vec3 dummy{};
						build_orthonormal_basis(p_axis, perp_axis, dummy);
						draw_orbit_ring(draw_list, pos, perp_axis, cr, c_col, ds.line_thickness * 0.65f, 0.0, true);
					}
				}
			}

			if (ds.show_core_marker) {
				const double cr_core = std::max(rs * 0.06, 0.15);
				emit_segment_3d({pos[0] - cr_core, pos[1], pos[2]}, {pos[0] + cr_core, pos[1], pos[2]}, major_col, 1.6f);
				emit_segment_3d({pos[0], pos[1] - cr_core, pos[2]}, {pos[0], pos[1] + cr_core, pos[2]}, major_col, 1.6f);
				emit_segment_3d({pos[0], pos[1], pos[2] - cr_core}, {pos[0], pos[1], pos[2] + cr_core}, major_col, 1.6f);
			}

			if (ds.show_labels) {
				std::string lbl(src.name.data());
				if (lbl.empty()) lbl = "DM Halo #" + std::to_string(i + 1U);
				if (ds.show_profile_in_label) {
					lbl += " [" + std::string(DarkMatter::kDarkMatterProfileNames[static_cast<size_t>(src.profile) % DarkMatter::kDarkMatterProfileCount]) + "]";
				}
				if (ds.show_mass_in_label) {
					char mbuf[48];
					std::snprintf(mbuf, sizeof(mbuf), " M=%.3g", src.mass);
					lbl += mbuf;
				}
				emit_text_3d(pos, ImVec2(8.0f, 0.0f), lbl, major_col, 1.0f, true, 0.6f);
			}
		}
	}

	void draw_light_sources(
		ImDrawList* draw_list,
		const Orchestrator::SimulationOrchestrator<1024>& orchestrator,
		const SchematicViewConfig& cfg,
		std::span<const Dynamics::PostNewtonianBody> bodies
	) const {
		const auto& ls = cfg.light_source_style;
		if (!cfg.show_light_sources || !ls.enabled) return;

		const auto& params = orchestrator.parameters();
		const auto mode = static_cast<Render::LightSourceMode>(std::min<uint32_t>(params.light_source_mode, Render::kLightSourceModeCount - 1U));
		const ImU32 marker_col = ls.use_light_color
			? ImGui::ColorConvertFloat4ToU32(ImVec4(std::clamp(static_cast<float>(params.light_color_r), 0.1f, 1.0f), std::clamp(static_cast<float>(params.light_color_g), 0.1f, 1.0f), std::clamp(static_cast<float>(params.light_color_b), 0.1f, 1.0f), ls.manual_color[3]))
			: ImGui::ColorConvertFloat4ToU32(ImVec4(ls.manual_color[0], ls.manual_color[1], ls.manual_color[2], ls.manual_color[3]));
		const ImVec4 mc4 = ImGui::ColorConvertU32ToFloat4(marker_col);
		const ImU32 ray_col = ImGui::ColorConvertFloat4ToU32(ImVec4(mc4.x, mc4.y, mc4.z, ls.ray_opacity));

		const auto draw_radiant_marker = [&](const Vec3& pos, const std::string& label, double ref_radius) {
			const auto p = project(pos);
			const bool at_origin = norm3(pos) <= 1.0e-6;
			if (p.visible && point_inside_viewport(p.screen) && (at_origin || !segment_occluded_by_spheres(pos))) {
				const float r = ls.marker_size_px;
				draw_list->AddCircleFilled(p.screen, r * 0.35f, marker_col, 16);
				draw_list->AddCircle(p.screen, r * 0.65f, marker_col, 20, 1.4f);
				const int spikes = std::clamp(ls.ray_count, 2, 24);
				for (int s = 0; s < spikes; ++s) {
					const double a = 2.0 * std::numbers::pi_v<double> * static_cast<double>(s) / static_cast<double>(spikes);
					const float ca = static_cast<float>(std::cos(a));
					const float sa = static_cast<float>(std::sin(a));
					draw_list->AddLine(
						ImVec2(p.screen.x + ca * r * 0.75f, p.screen.y + sa * r * 0.75f),
						ImVec2(p.screen.x + ca * r * 1.25f, p.screen.y + sa * r * 1.25f),
						marker_col, 1.4f
					);
				}
			}
			if (ls.show_reference_sphere && ref_radius > 0.0) {
				draw_projected_sphere_wireframe(draw_list, pos, {ref_radius, ref_radius, ref_radius}, {0.0, 0.0, 1.0}, 3, 6, 24, ray_col, ray_col, 1.0f);
			}
			if (ls.show_light_rays) {
				for (const auto& b : bodies) {
					if (!b.enabled) continue;
					emit_segment_3d(pos, b.position, ray_col, 1.0f);
				}
			}
			if (ls.show_labels) {
				emit_text_3d(pos, ImVec2(ls.marker_size_px * 1.4f, 0.0f), label, marker_col, 1.0f, true, 0.68f);
			}
		};

		if (ls.show_primary_light && mode != Render::LightSourceMode::Unlit && mode != Render::LightSourceMode::CameraHeadlight) {
			if (mode == Render::LightSourceMode::FixedPoint) {
				const Vec3 lp{params.light_position_x, params.light_position_y, params.light_position_z};
				const double ref_r = (params.light_attenuation_mode == static_cast<uint32_t>(Render::LightAttenuationMode::InverseSquare))
					? params.light_reference_distance
					: 0.0;
				draw_radiant_marker(lp, "Point Light", ref_r);
			} else if (mode == Render::LightSourceMode::FixedDirection) {
				const double deg_to_rad = std::numbers::pi_v<double> / 180.0;
				const double az = params.light_direction_azimuth_deg * deg_to_rad;
				const double el = params.light_direction_elevation_deg * deg_to_rad;
				const Vec3 dir{std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el)};
				const double sky_d = std::max(norm3(camera_position_) * 2.5, 150.0);
				const Vec3 sky_pos{camera_position_[0] + dir[0] * sky_d, camera_position_[1] + dir[1] * sky_d, camera_position_[2] + dir[2] * sky_d};
				const auto sp = project(sky_pos);
				if (sp.visible && point_inside_viewport(sp.screen)) {
					const float r = ls.marker_size_px * 1.1f;
					draw_list->AddCircleFilled(sp.screen, r * 0.4f, marker_col, 16);
					draw_list->AddCircle(sp.screen, r * 0.85f, marker_col, 24, 1.5f);
					if (ls.show_light_rays) {
						Vec3 u{}, v{};
						build_orthonormal_basis(dir, u, v);
						const double ray_len = sky_d * 0.18;
						const double ring_r = sky_d * 0.03;
						const int rcnt = std::clamp(ls.ray_count, 2, 16);
						for (int k = 0; k < rcnt; ++k) {
							const double a = 2.0 * std::numbers::pi_v<double> * static_cast<double>(k) / static_cast<double>(rcnt);
							const Vec3 p0{
								sky_pos[0] + (u[0] * std::cos(a) + v[0] * std::sin(a)) * ring_r,
								sky_pos[1] + (u[1] * std::cos(a) + v[1] * std::sin(a)) * ring_r,
								sky_pos[2] + (u[2] * std::cos(a) + v[2] * std::sin(a)) * ring_r
							};
							const Vec3 p1{p0[0] - dir[0] * ray_len, p0[1] - dir[1] * ray_len, p0[2] - dir[2] * ray_len};
							emit_segment_3d(p0, p1, ray_col, 1.1f);
						}
					}
					if (ls.show_labels) {
						char dbuf[64];
						std::snprintf(dbuf, sizeof(dbuf), "Directional Light (%.0f, %.0f)", params.light_direction_azimuth_deg, params.light_direction_elevation_deg);
						draw_list->AddText(ImVec2(sp.screen.x + r + 5.0f, sp.screen.y - 7.0f), marker_col, dbuf);
					}
				} else if (cfg.show_tags) {
					draw_offscreen_indicator(draw_list, sky_pos, "Directional Light", cfg.offscreen_indicator, sp, marker_col);
				}
			} else if (mode == Render::LightSourceMode::CentralSource) {
				draw_radiant_marker({0.0, 0.0, 0.0}, "Central Light", 0.0);
			} else if (mode == Render::LightSourceMode::SpecificBody) {
				for (const auto& b : bodies) {
					if (b.enabled && b.id == params.light_source_body_id) {
						draw_radiant_marker(b.position, "Body Light Source", 0.0);
						break;
					}
				}
			}
		}

		if (ls.show_emissive_body_lights && (params.body_emission_lighting_enabled || mode == Render::LightSourceMode::NearestEmissiveBody)) {
			for (const auto& b : bodies) {
				if (!b.enabled || b.is_spacetime_source || b.emission_intensity <= 1.0e-3f) continue;
				const ImU32 em_col = ImGui::ColorConvertFloat4ToU32(ImVec4(b.color[0], b.color[1], b.color[2], ls.ray_opacity));
				const double halo_r = std::max(b.effective_radius() * 1.45, 0.2);
				draw_orbit_ring(draw_list, b.position, {0.0, 0.0, 1.0}, halo_r, em_col, 1.2f, 0.0, true);
			}
		}
	}

	void draw_field_lines(ImDrawList* draw_list, const Orchestrator::SimulationOrchestrator<1024>& orchestrator, const SchematicViewConfig& cfg, std::span<const Dynamics::PostNewtonianBody> bodies) const {
		const auto& fl = cfg.field_lines;
		const auto& params = orchestrator.parameters();
		const double g_sim = orchestrator.constants_engine().sim_gravitational_constant();
		const double k_e = orchestrator.constants_engine().sim_coulomb_constant();
		const bool has_primary = orchestrator.has_primary_black_hole();
		const double primary_r_h = Observer::CameraCollisionField::primary_horizon_radius(params, orchestrator.active_metric_name());
		const bool use_dm = (fl.force_filter == SchematicFieldLineForceFilter::GravityAndDarkMatter || fl.force_filter == SchematicFieldLineForceFilter::TotalForce)
			&& params.dark_matter.enabled;
		const bool use_gravity = fl.force_filter != SchematicFieldLineForceFilter::ElectricField;
		const bool use_electric = (fl.force_filter == SchematicFieldLineForceFilter::ElectricField || fl.force_filter == SchematicFieldLineForceFilter::TotalForce)
			&& orchestrator.interaction_config().electromagnetic.electricity_enabled;
		const DarkMatter::ResolvedDarkMatterField dm_field = use_dm ? orchestrator.resolve_dark_matter_field(orchestrator.scheduler().snapshot().logical_time) : DarkMatter::ResolvedDarkMatterField{};

		auto evaluate_field = [&](const Vec3& p) noexcept -> Vec3 {
			Vec3 total{0.0, 0.0, 0.0};
			if (use_gravity) {
				if (has_primary && params.mass > 0.0) {
					const double r2 = std::max(dot3(p, p), 1.0e-6);
					const double inv_r3 = 1.0 / (r2 * std::sqrt(r2));
					const double factor = -g_sim * params.mass * inv_r3;
					total[0] += p[0] * factor;
					total[1] += p[1] * factor;
					total[2] += p[2] * factor;
				}
				for (const auto& b : bodies) {
					if (!b.enabled || b.mass <= 0.0) continue;
					const Vec3 d{p[0] - b.position[0], p[1] - b.position[1], p[2] - b.position[2]};
					const double soft = std::max(b.effective_radius() * 0.5, 1.0e-3);
					const double r2 = dot3(d, d) + soft * soft;
					const double factor = -g_sim * b.mass / (r2 * std::sqrt(r2));
					total[0] += d[0] * factor;
					total[1] += d[1] * factor;
					total[2] += d[2] * factor;
				}
				if (use_dm) {
					const auto dm_acc = dm_field.body_acceleration(p, 0xFFFFFFFFU, g_sim);
					total[0] += dm_acc[0];
					total[1] += dm_acc[1];
					total[2] += dm_acc[2];
				}
			}
			if (use_electric) {
				for (const auto& b : bodies) {
					if (!b.enabled || std::abs(b.charge) <= 1.0e-12) continue;
					const Vec3 d{p[0] - b.position[0], p[1] - b.position[1], p[2] - b.position[2]};
					const double soft = std::max(b.effective_radius() * 0.5, 1.0e-3);
					const double r2 = dot3(d, d) + soft * soft;
					const double factor = k_e * b.charge / (r2 * std::sqrt(r2));
					total[0] += d[0] * factor;
					total[1] += d[1] * factor;
					total[2] += d[2] * factor;
				}
			}
			return total;
		};

		auto inside_any_sink = [&](const Vec3& p) noexcept -> bool {
			if (has_primary && primary_r_h > 0.0 && norm3(p) <= primary_r_h * 1.02) return true;
			for (const auto& b : bodies) {
				if (!b.enabled) continue;
				const double r_sink = b.is_spacetime_source ? b.kerr_outer_horizon_radius() : b.effective_radius();
				const Vec3 d{p[0] - b.position[0], p[1] - b.position[1], p[2] - b.position[2]};
				if (norm3(d) <= r_sink * 1.02) return true;
			}
			return false;
		};

		const int line_count = std::clamp(fl.line_count, 4, 256);
		const int steps = std::clamp(fl.steps_per_line, 4, 200);
		const double central_ref = std::max(has_primary ? std::max(primary_r_h, 2.0 * params.mass) : 2.0, 1.0);
		const double max_extent = central_ref * std::max(fl.extent_scale, 2.0);
		const double base_step = std::max(fl.step_size, 0.05) * central_ref * 0.5;
		const double golden_angle = std::numbers::pi_v<double> * (3.0 - std::sqrt(5.0));

		std::vector<Vec3> seeds;
		if (fl.seed_mode == SchematicFieldLineSeedMode::EquatorialPlane) {
			const int ring_seeds = std::max(line_count, 4);
			for (int i = 0; i < ring_seeds; ++i) {
				const double angle = 2.0 * std::numbers::pi_v<double> * static_cast<double>(i) / static_cast<double>(ring_seeds);
				const double r_seed = max_extent * 0.85;
				seeds.push_back({r_seed * std::cos(angle), r_seed * std::sin(angle), 0.0});
			}
		} else {
			auto add_sphere_seeds = [&](const Vec3& center, double radius, int count) {
				for (int i = 0; i < count; ++i) {
					const double t = (static_cast<double>(i) + 0.5) / static_cast<double>(count);
					const double theta = std::acos(1.0 - 2.0 * t);
					const double phi = golden_angle * static_cast<double>(i);
					seeds.push_back({
						center[0] + radius * std::sin(theta) * std::cos(phi),
						center[1] + radius * std::sin(theta) * std::sin(phi),
						center[2] + radius * std::cos(theta)
					});
				}
			};
			if (has_primary) {
				add_sphere_seeds({0.0, 0.0, 0.0}, std::max(primary_r_h * 1.15, central_ref * 1.15), line_count);
			}
			if (fl.seed_mode == SchematicFieldLineSeedMode::AroundAllSources) {
				const int per_body = std::max(4, line_count / 3);
				for (const auto& b : bodies) {
					if (!b.enabled) continue;
					if (b.is_spacetime_source || b.mass > 0.05 * std::max(params.mass, 1.0)) {
						const double r_seed = std::max(b.is_spacetime_source ? b.kerr_outer_horizon_radius() : b.effective_radius(), 0.5) * 1.2;
						add_sphere_seeds(b.position, r_seed, per_body);
					}
				}
			}
			if (seeds.empty()) {
				add_sphere_seeds({0.0, 0.0, 0.0}, central_ref * 2.0, line_count);
			}
		}

		const double trace_sign = (fl.seed_mode == SchematicFieldLineSeedMode::EquatorialPlane) ? 1.0 : -1.0;
		const float alpha = static_cast<float>(std::clamp(fl.opacity, 0.02, 1.0));
		const ImU32 uniform_col = ImGui::ColorConvertFloat4ToU32(ImVec4(fl.uniform_color[0], fl.uniform_color[1], fl.uniform_color[2], alpha));
		const double ref_field_mag = std::max(g_sim * std::max(params.mass, 1.0) / std::max(central_ref * central_ref, 1.0e-4), 1.0e-9);

		for (const auto& seed : seeds) {
			Vec3 pos = seed;
			for (int s = 0; s < steps; ++s) {
				const Vec3 f0 = evaluate_field(pos);
				const double m0 = norm3(f0);
				if (m0 <= 1.0e-15) break;
				const Vec3 dir0{trace_sign * f0[0] / m0, trace_sign * f0[1] / m0, trace_sign * f0[2] / m0};
				const double h = base_step * std::clamp(norm3(pos) / std::max(central_ref * 3.0, 1.0), 0.35, 3.0);
				const Vec3 mid{pos[0] + 0.5 * h * dir0[0], pos[1] + 0.5 * h * dir0[1], pos[2] + 0.5 * h * dir0[2]};
				const Vec3 f1 = evaluate_field(mid);
				const double m1 = norm3(f1);
				if (m1 <= 1.0e-15) break;
				const Vec3 dir1{trace_sign * f1[0] / m1, trace_sign * f1[1] / m1, trace_sign * f1[2] / m1};
				const Vec3 next{pos[0] + h * dir1[0], pos[1] + h * dir1[1], pos[2] + h * dir1[2]};

				ImU32 seg_col = uniform_col;
				if (fl.color_mode == SchematicFieldLineColorMode::ByFieldStrength) {
					const double t = std::clamp(std::log10(1.0 + m1 / (ref_field_mag * 0.01)) / 3.0, 0.0, 1.0);
					const auto rgb = schematic_heatmap_gradient(t);
					seg_col = ImGui::ColorConvertFloat4ToU32(ImVec4(rgb[0], rgb[1], rgb[2], alpha));
				}
				emit_segment_3d(pos, next, seg_col, fl.thickness);

				if (fl.inward_arrows && fl.arrow_interval > 0 && (s % fl.arrow_interval) == (fl.arrow_interval / 2)) {
					const ProjectedPoint prev_proj = project(pos);
					const ProjectedPoint next_proj = project(next);
					if (prev_proj.visible && next_proj.visible && !crosses_all_sky_seam(prev_proj, next_proj)) {
						ImVec2 d2d = (trace_sign < 0.0)
							? ImVec2(prev_proj.screen.x - next_proj.screen.x, prev_proj.screen.y - next_proj.screen.y)
							: ImVec2(next_proj.screen.x - prev_proj.screen.x, next_proj.screen.y - prev_proj.screen.y);
						const float len2d = std::sqrt(d2d.x * d2d.x + d2d.y * d2d.y);
						if (len2d > 1.0e-3f) {
							const ImVec2 n{d2d.x / len2d, d2d.y / len2d};
							const ImVec2 perp{-n.y, n.x};
							const float head = fl.arrow_size_px;
							const ImVec2 mid_pt{0.5f * (prev_proj.screen.x + next_proj.screen.x), 0.5f * (prev_proj.screen.y + next_proj.screen.y)};
							draw_list->AddTriangleFilled(
								ImVec2(mid_pt.x + n.x * head, mid_pt.y + n.y * head),
								ImVec2(mid_pt.x - n.x * head + perp.x * head * 0.6f, mid_pt.y - n.y * head + perp.y * head * 0.6f),
								ImVec2(mid_pt.x - n.x * head - perp.x * head * 0.6f, mid_pt.y - n.y * head - perp.y * head * 0.6f),
								seg_col
							);
						}
					}
				}
				pos = next;
				if (norm3(pos) > max_extent) break;
				if (fl.seed_mode == SchematicFieldLineSeedMode::EquatorialPlane && inside_any_sink(pos)) break;
			}
		}
	}

	void update_trails(std::span<const Dynamics::PostNewtonianBody> bodies, double sim_time, const SchematicViewConfig& cfg) {
		if (last_trail_time_ >= 0.0 && sim_time < last_trail_time_ - 1.0e-9) {
			body_trails_.clear();
		}
		last_trail_time_ = sim_time;
		for (const auto& body : bodies) {
			if (!body.enabled) continue;
			auto& trail = body_trails_[body.id];
			if (trail.empty() || (sim_time - trail.back().timestamp) >= cfg.trail_sample_interval_seconds) {
				trail.push_back(TrailSample{body.position, sim_time});
			}
			while (!trail.empty() && (sim_time - trail.front().timestamp) > cfg.trail_duration_seconds) {
				trail.pop_front();
			}
			while (static_cast<int>(trail.size()) > cfg.trail_max_points) {
				trail.pop_front();
			}
		}

		std::erase_if(body_trails_, [&](const auto& entry) {
			return std::none_of(bodies.begin(), bodies.end(), [&](const auto& b) { return b.id == entry.first; });
		});
	}

	void draw_trails(ImDrawList* draw_list, double sim_time, const SchematicViewConfig& cfg, std::span<const Dynamics::PostNewtonianBody> bodies) const {
		static_cast<void>(draw_list);
		for (const auto& [id, trail] : body_trails_) {
			if (trail.size() < 2) continue;
			std::array<float, 4> base_color = cfg.trail_uniform_color;
			if (cfg.trail_use_body_color) {
				for (const auto& b : bodies) {
					if (b.id == id) {
						base_color = b.color;
						break;
					}
				}
			}
			for (size_t i = 1; i < trail.size(); ++i) {
				const auto& a = trail[i - 1];
				const auto& b = trail[i];
				const double age = std::max(sim_time - b.timestamp, 0.0);
				const double t = std::clamp(1.0 - age / std::max(cfg.trail_duration_seconds, 1e-6), 0.0, 1.0);
				const float alpha = static_cast<float>(std::pow(t, cfg.trail_fade_power)) * base_color[3];
				const ImU32 color = ImGui::ColorConvertFloat4ToU32(ImVec4(base_color[0], base_color[1], base_color[2], alpha));
				emit_segment_3d(a.position, b.position, color, static_cast<float>(cfg.trail_line_thickness));
			}
		}
	}

	void ensure_orbit_predictions(const Orchestrator::SimulationOrchestrator<1024>& orchestrator, const SchematicViewConfig& cfg, std::span<const Dynamics::PostNewtonianBody> bodies) {
		const uint64_t ver = orchestrator.state_version();
		const double sim_time = orchestrator.scheduler().snapshot().logical_time;
		if (prediction_cache_.state_version == ver
			&& prediction_cache_.logical_time == sim_time
			&& prediction_cache_.segments == cfg.orbit_prediction_segments
			&& prediction_cache_.duration == cfg.orbit_prediction_duration
			&& prediction_cache_.substeps == cfg.orbit_prediction_substeps
			&& prediction_cache_.use_nbody == cfg.orbit_prediction_use_nbody
			&& prediction_cache_.max_ecc == cfg.orbit_prediction_max_eccentricity
			&& !prediction_cache_.trajectories.empty()) {
			return;
		}
		prediction_cache_.state_version = ver;
		prediction_cache_.logical_time = sim_time;
		prediction_cache_.segments = cfg.orbit_prediction_segments;
		prediction_cache_.duration = cfg.orbit_prediction_duration;
		prediction_cache_.substeps = cfg.orbit_prediction_substeps;
		prediction_cache_.use_nbody = cfg.orbit_prediction_use_nbody;
		prediction_cache_.max_ecc = cfg.orbit_prediction_max_eccentricity;
		prediction_cache_.trajectories.clear();

		const int count = std::clamp(cfg.orbit_prediction_segments, 4, 2000);
		const int substeps = std::clamp(cfg.orbit_prediction_substeps, 1, 32);
		const double dt = std::max(cfg.orbit_prediction_duration, 1.0e-6) / static_cast<double>(count * substeps);
		const auto& params = orchestrator.parameters();
		const double g_sim = orchestrator.constants_engine().sim_gravitational_constant();

		if (cfg.orbit_prediction_use_nbody && !bodies.empty()) {
			Dynamics::PostNewtonianSystem sim(orchestrator.nbody_system().config());
			sim.set_interaction_config(orchestrator.interaction_config());
			sim.set_external_field(orchestrator.resolve_dark_matter_field(sim_time));
			if (orchestrator.has_primary_black_hole()) {
				Dynamics::PostNewtonianBody cb(0, params.mass, 2.0 * params.mass, {0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {0.0, 0.0, params.spin * params.mass});
				sim.set_central_body(cb, true);
			}
			std::vector<uint32_t> active_ids;
			for (const auto& b : bodies) {
				if (!b.enabled) continue;
				sim.add_body(b);
				active_ids.push_back(b.id);
				prediction_cache_.trajectories[b.id].reserve(static_cast<size_t>(count) + 1);
				prediction_cache_.trajectories[b.id].push_back(b.position);
			}
			const bool use_symplectic = orchestrator.active_integrator_name().find("Symplectic") != std::string::npos
				|| orchestrator.active_integrator_name().find("Gauss") != std::string::npos;
			for (int s = 0; s < count; ++s) {
				for (int k = 0; k < substeps; ++k) {
					if (use_symplectic) {
						Dynamics::SymplecticForestRuthPNIntegrator::step(sim, dt);
					} else {
						Dynamics::RungeKutta4PNIntegrator::step(sim, dt);
					}
				}
				const auto& sim_bodies = sim.bodies();
				for (size_t idx = 0; idx < sim_bodies.size() && idx < active_ids.size(); ++idx) {
					const auto& p = sim_bodies[idx].position;
					if (std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2])) {
						prediction_cache_.trajectories[active_ids[idx]].push_back(p);
					}
				}
			}
			return;
		}

		const double mu = g_sim * std::max(params.mass, 1.0e-6);
		for (const auto& body : bodies) {
			if (!body.enabled) continue;
			std::vector<Vec3> pts;
			pts.reserve(static_cast<size_t>(count) + 1);
			Vec3 pos = body.position;
			Vec3 vel = body.velocity;
			pts.push_back(pos);
			auto accel = [mu](const Vec3& p) noexcept -> Vec3 {
				const double r2 = std::max(dot3(p, p), 1.0e-12);
				const double inv_r3 = 1.0 / (r2 * std::sqrt(r2));
				return {-mu * p[0] * inv_r3, -mu * p[1] * inv_r3, -mu * p[2] * inv_r3};
			};
			for (int s = 0; s < count; ++s) {
				for (int k = 0; k < substeps; ++k) {
					const auto a0 = accel(pos);
					for (size_t c = 0; c < 3; ++c) pos[c] += vel[c] * dt + 0.5 * a0[c] * dt * dt;
					const auto a1 = accel(pos);
					for (size_t c = 0; c < 3; ++c) vel[c] += 0.5 * (a0[c] + a1[c]) * dt;
				}
				if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) break;
				pts.push_back(pos);
			}
			prediction_cache_.trajectories[body.id] = std::move(pts);
		}
	}

	[[nodiscard]] static std::vector<Vec3> apply_uncertainty_offset(const std::vector<Vec3>& base_points, double growth_rate, double sign) {
		std::vector<Vec3> result;
		result.reserve(base_points.size());
		for (size_t i = 0; i < base_points.size(); ++i) {
			const auto& p = base_points[i];
			const double r = norm3(p);
			const double offset = sign * growth_rate * static_cast<double>(i);
			if (r > 1e-9) {
				const double s = 1.0 + offset / r;
				result.push_back({p[0] * s, p[1] * s, p[2] * s});
			} else {
				result.push_back(p);
			}
		}
		return result;
	}

	struct DepthSphere {
		Vec3 center{0.0, 0.0, 0.0};
		double radius{0.0};
		bool covering{false};
		ImVec2 screen_center{0.0f, 0.0f};
		float screen_rx{0.0f};
		float screen_ry{0.0f};
		double front_depth{0.0};

		[[nodiscard]] bool covers(const ProjectedPoint& point) const noexcept {
			if (!covering || screen_rx <= 0.0f || screen_ry <= 0.0f || point.forward_depth <= front_depth) {
				return false;
			}
			const float nx = (point.screen.x - screen_center.x) / screen_rx;
			const float ny = (point.screen.y - screen_center.y) / screen_ry;
			return nx * nx + ny * ny <= 1.0f;
		}
	};

	enum class PathCommandKind : uint8_t { Segment, Marker, FrustumEdge, FrustumApex };

	static constexpr size_t kHiddenSlot = std::numeric_limits<size_t>::max();

	struct PathCommand {
		PathCommandKind kind{PathCommandKind::Segment};
		size_t index{0};
		size_t slot{0};
		double depth{0.0};
		float depth_factor{0.0f};
		bool arrow{false};
		uint32_t segment{0};
		ImVec2 from{0.0f, 0.0f};
		ImVec2 to{0.0f, 0.0f};
	};

	struct PathScene {
		std::vector<PathCommand> commands{};
		std::vector<ProjectedPoint> vertices{};
		std::vector<ProjectedPoint> markers{};
		std::array<ProjectedPoint, 5> frustum{};
		size_t cursor{0};
	};

	[[nodiscard]] DepthSphere make_depth_sphere(
		const Vec3& center,
		double physical_radius,
		double minimum_pixel_radius,
		double maximum_pixel_radius,
		double pixel_radius_override
	) const noexcept {
		DepthSphere sphere{center, physical_radius};
		if (physical_radius <= 0.0) return sphere;
		const auto projected = project(center);
		if (!projected.visible) return sphere;
		const double app_r = compute_true_apparent_screen_radius(center, physical_radius);
		const double px_r = std::clamp(pixel_radius_override >= 0.0 ? pixel_radius_override : app_r, minimum_pixel_radius, maximum_pixel_radius);
		sphere.covering = true;
		sphere.screen_center = projected.screen;
		sphere.screen_rx = static_cast<float>(px_r);
		sphere.screen_ry = static_cast<float>(px_r);
		sphere.front_depth = projected.forward_depth - physical_radius;
		return sphere;
	}

	[[nodiscard]] bool clip_segment_to_front(Vec3& a, Vec3& b) const noexcept {
		constexpr double near_depth = 1.0e-2;
		const auto depth_of = [this](const Vec3& p) noexcept {
			return (p[0] - camera_position_[0]) * tetrad_forward_[0] + (p[1] - camera_position_[1]) * tetrad_forward_[1] + (p[2] - camera_position_[2]) * tetrad_forward_[2];
		};
		const auto interpolate = [](const Vec3& from, const Vec3& to, double t) noexcept {
			return Vec3{from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t, from[2] + (to[2] - from[2]) * t};
		};
		const double depth_a = depth_of(a);
		const double depth_b = depth_of(b);
		if (depth_a <= near_depth && depth_b <= near_depth) return false;
		if (depth_a < near_depth) a = interpolate(a, b, (near_depth - depth_a) / (depth_b - depth_a));
		else if (depth_b < near_depth) b = interpolate(b, a, (near_depth - depth_b) / (depth_a - depth_b));
		return true;
	}

	[[nodiscard]] bool segment_outside_view(const ImVec2& a, const ImVec2& b) const noexcept {
		constexpr float margin = 48.0f;
		const float left = rect_min_.x - margin;
		const float right = rect_min_.x + rect_size_.x + margin;
		const float top = rect_min_.y - margin;
		const float bottom = rect_min_.y + rect_size_.y + margin;
		return (a.x < left && b.x < left) || (a.x > right && b.x > right) || (a.y < top && b.y < top) || (a.y > bottom && b.y > bottom);
	}

	[[nodiscard]] DepthSphere make_central_sphere(double central_radius, const SchematicViewConfig& cfg) const noexcept {
		if (primary_source_painter_) {
			return make_depth_sphere({0.0, 0.0, 0.0}, primary_source_horizon_, 0.0, 1.0e6, -1.0);
		}
		const auto& bh = cfg.central_black_hole_style;
		return make_depth_sphere({0.0, 0.0, 0.0}, central_radius, bh.min_pixel_radius, bh.max_pixel_radius, -1.0);
	}

	[[nodiscard]] DepthSphere make_body_sphere(const Dynamics::PostNewtonianBody& body, const SchematicViewConfig& cfg) const noexcept {
		if (body.is_spacetime_source) {
			const auto& bh = cfg.effective_black_hole_style(body.id);
			return make_depth_sphere(body.position, body.kerr_outer_horizon_radius(), bh.min_pixel_radius, bh.max_pixel_radius, -1.0);
		}
		const auto& style = cfg.effective_body_style(body.id);
		if (style.shape == SchematicObjectShape::Point) {
			return DepthSphere{body.position, 0.0};
		}
		double pixel_radius_override = -1.0;
		if (style.shape == SchematicObjectShape::SphereByParameter) {
			pixel_radius_override = std::clamp(body_parameter_source_value(body, style.parameter_source) * style.parameter_pixel_scale, style.sphere_min_pixel_radius, style.sphere_max_pixel_radius);
		}
		return make_depth_sphere(body.position, std::max(body.radius, 1e-4) * style.radius_scale, style.sphere_min_pixel_radius, style.sphere_max_pixel_radius, pixel_radius_override);
	}

	void draw_path_reference(ImDrawList* draw_list) const {
		const auto& preview = path_preview_;
		if (!preview.show_reference || preview.reference_vertices.size() < 2) return;
		std::vector<ImVec2> run;
		uint32_t current = preview.reference_vertices.front().segment;
		ProjectedPoint prev{};
		const auto flush = [&]() {
			if (run.size() >= 2) {
				const auto& rgb = Capture::kPathPreviewPalette[current % Capture::kPathPreviewPalette.size()];
				draw_list->AddPolyline(run.data(), static_cast<int>(run.size()), IM_COL32(rgb[0], rgb[1], rgb[2], 90), ImDrawFlags_None, 1.0f);
			}
			run.clear();
		};
		for (const auto& vertex : preview.reference_vertices) {
			if (vertex.segment != current) {
				flush();
				current = vertex.segment;
			}
			const ProjectedPoint projected = project(vertex.position);
			if (projected.visible) {
				if (prev.visible && crosses_all_sky_seam(prev, projected)) flush();
				run.push_back(projected.screen);
			} else {
				flush();
			}
			prev = projected;
		}
		flush();
	}

	[[nodiscard]] PathScene build_path_scene(std::span<const DepthSphere> spheres, double hidden_radius) const {
		PathScene scene;
		const auto& preview = path_preview_;
		if (preview.empty()) return scene;

		const Vec3 origin{0.0, 0.0, 0.0};
		const auto slot_for = [&](const Vec3& world, const ProjectedPoint& projected) -> size_t {
			if (hidden_radius > 0.0 && is_occluded_by_sphere(world, origin, hidden_radius)) return kHiddenSlot;
			for (size_t i = 0; i < spheres.size(); ++i) {
				if (spheres[i].covers(projected)) return i;
			}
			return spheres.size();
		};

		scene.vertices.reserve(preview.vertices.size());
		double depth_min = std::numeric_limits<double>::max();
		double depth_max = std::numeric_limits<double>::lowest();
		for (const auto& vertex : preview.vertices) {
			const auto projected = project(vertex.position);
			scene.vertices.push_back(projected);
			if (projected.visible) {
				depth_min = std::min(depth_min, projected.forward_depth);
				depth_max = std::max(depth_max, projected.forward_depth);
			}
		}
		const double depth_span = std::max(depth_max - depth_min, 1e-9);

		constexpr double arrow_spacing = 110.0;
		constexpr int max_split_depth = 14;
		constexpr float min_split_pixels = 0.6f;
		double arrow_distance = 0.0;

		struct PathPiece {
			double t0;
			double t1;
			size_t slot;
			ProjectedPoint from;
			ProjectedPoint to;
		};
		struct PendingSpan {
			double t0;
			double t1;
			size_t slot0;
			size_t slot1;
			ProjectedPoint from;
			ProjectedPoint to;
			int level;
		};
		std::vector<PathPiece> pieces;
		std::vector<PendingSpan> pending;

		for (size_t i = 1; i < scene.vertices.size(); ++i) {
			if (preview.vertices[i].segment != preview.vertices[i - 1].segment) {
				arrow_distance = 0.0;
				continue;
			}
			Vec3 wa = preview.vertices[i - 1].position;
			Vec3 wb = preview.vertices[i].position;
			if (projection_clips_front() && !clip_segment_to_front(wa, wb)) continue;
			const ProjectedPoint start = project(wa);
			const ProjectedPoint end = project(wb);
			if (!start.visible || !end.visible || crosses_all_sky_seam(start, end)) continue;
			if (segment_outside_view(start.screen, end.screen)) continue;
			const auto world_at = [&](double t) noexcept -> Vec3 {
				return {wa[0] + (wb[0] - wa[0]) * t, wa[1] + (wb[1] - wa[1]) * t, wa[2] + (wb[2] - wa[2]) * t};
			};

			const bool curved_proj = (projection_mode_ != Observer::ProjectionMode::Pinhole) || apply_lensing_;
			pieces.clear();
			pending.clear();
			pending.push_back(PendingSpan{0.0, 1.0, slot_for(wa, start), slot_for(wb, end), start, end, 0});
			while (!pending.empty()) {
				const PendingSpan span = pending.back();
				pending.pop_back();
				const double tm = 0.5 * (span.t0 + span.t1);
				const auto wm = world_at(tm);
				const ProjectedPoint pm = project(wm);
				const size_t sm = pm.visible ? slot_for(wm, pm) : span.slot0;
				const float dx = span.to.screen.x - span.from.screen.x;
				const float dy = span.to.screen.y - span.from.screen.y;
				const bool uniform = (span.slot0 == span.slot1) && (sm == span.slot0);
				const bool tiny = (dx * dx + dy * dy) <= min_split_pixels * min_split_pixels;
				const bool need_curve_split = curved_proj && span.level < 3 && !tiny;
				if ((uniform && !need_curve_split) || tiny || span.level >= max_split_depth || !pm.visible) {
					pieces.push_back(PathPiece{span.t0, span.t1, uniform ? span.slot0 : sm, span.from, span.to});
					continue;
				}
				pending.push_back(PendingSpan{tm, span.t1, sm, span.slot1, pm, span.to, span.level + 1});
				pending.push_back(PendingSpan{span.t0, tm, span.slot0, sm, span.from, pm, span.level + 1});
			}

			std::sort(pieces.begin(), pieces.end(), [](const PathPiece& lhs, const PathPiece& rhs) noexcept { return lhs.t0 < rhs.t0; });
			size_t merged = 0;
			for (size_t k = 0; k < pieces.size(); ++k) {
				if (merged > 0 && pieces[merged - 1].slot == pieces[k].slot) {
					pieces[merged - 1].to = pieces[k].to;
					pieces[merged - 1].t1 = pieces[k].t1;
				} else {
					pieces[merged++] = pieces[k];
				}
			}
			pieces.erase(pieces.begin() + static_cast<ptrdiff_t>(merged), pieces.end());

			for (const PathPiece& piece : pieces) {
				if (piece.slot == kHiddenSlot) continue;
				const double dx = static_cast<double>(piece.to.screen.x - piece.from.screen.x);
				const double dy = static_cast<double>(piece.to.screen.y - piece.from.screen.y);
				arrow_distance += std::sqrt(dx * dx + dy * dy);

				PathCommand command;
				command.kind = PathCommandKind::Segment;
				command.index = i;
				command.segment = preview.vertices[i].segment;
				command.slot = piece.slot;
				command.from = piece.from.screen;
				command.to = piece.to.screen;
				command.depth = 0.5 * (piece.from.forward_depth + piece.to.forward_depth);
				command.depth_factor = static_cast<float>(std::clamp((command.depth - depth_min) / depth_span, 0.0, 1.0));
				if (arrow_distance >= arrow_spacing) {
					command.arrow = preview.show_direction;
					arrow_distance = 0.0;
				}
				scene.commands.push_back(command);
			}
		}

		if (preview.show_markers) {
			scene.markers.reserve(preview.markers.size());
			for (size_t i = 0; i < preview.markers.size(); ++i) {
				const auto projected = project(preview.markers[i].position);
				scene.markers.push_back(projected);
				if (!projected.visible) continue;
				const size_t slot = slot_for(preview.markers[i].position, projected);
				if (slot == kHiddenSlot) continue;
				PathCommand command;
				command.kind = PathCommandKind::Marker;
				command.index = i;
				command.slot = slot;
				command.depth = projected.forward_depth;
				scene.commands.push_back(command);
			}
		}

		if (preview.show_frustum && preview.cursor.valid) {
			const auto& cursor = preview.cursor;
			const double length = preview.frustum_length;
			const double half_width = std::tan(std::clamp(cursor.fov_rad, 0.02, 3.0) * 0.5) * length;
			const double half_height = half_width / std::max(cursor.aspect_ratio, 0.05);
			const auto corner = [&](double sx, double sy) noexcept {
				return Vec3{
					cursor.position[0] + cursor.forward[0] * length + cursor.right[0] * sx * half_width + cursor.up[0] * sy * half_height,
					cursor.position[1] + cursor.forward[1] * length + cursor.right[1] * sx * half_width + cursor.up[1] * sy * half_height,
					cursor.position[2] + cursor.forward[2] * length + cursor.right[2] * sx * half_width + cursor.up[2] * sy * half_height
				};
			};
			const std::array<Vec3, 5> world{cursor.position, corner(-1.0, 1.0), corner(1.0, 1.0), corner(1.0, -1.0), corner(-1.0, -1.0)};
			for (size_t k = 0; k < world.size(); ++k) {
				scene.frustum[k] = project(world[k]);
			}

			static constexpr std::array<std::pair<size_t, size_t>, 8> edges{{{0, 1}, {0, 2}, {0, 3}, {0, 4}, {1, 2}, {2, 3}, {3, 4}, {4, 1}}};
			const int frustum_sub = ((projection_mode_ != Observer::ProjectionMode::Pinhole) || apply_lensing_) ? 8 : 1;
			for (size_t e = 0; e < edges.size(); ++e) {
				Vec3 wa = world[edges[e].first];
				Vec3 wb = world[edges[e].second];
				if (projection_clips_front() && !clip_segment_to_front(wa, wb)) continue;
				for (int s = 0; s < frustum_sub; ++s) {
					const double t0 = static_cast<double>(s) / static_cast<double>(frustum_sub);
					const double t1 = static_cast<double>(s + 1) / static_cast<double>(frustum_sub);
					const Vec3 sa{wa[0] + (wb[0] - wa[0]) * t0, wa[1] + (wb[1] - wa[1]) * t0, wa[2] + (wb[2] - wa[2]) * t0};
					const Vec3 sb{wa[0] + (wb[0] - wa[0]) * t1, wa[1] + (wb[1] - wa[1]) * t1, wa[2] + (wb[2] - wa[2]) * t1};
					const auto pa = project(sa);
					const auto pb = project(sb);
					if (!pa.visible || !pb.visible || crosses_all_sky_seam(pa, pb)) continue;
					const Vec3 mid{(sa[0] + sb[0]) * 0.5, (sa[1] + sb[1]) * 0.5, (sa[2] + sb[2]) * 0.5};
					const size_t slot = slot_for(mid, project(mid));
					if (slot == kHiddenSlot) continue;
					PathCommand command;
					command.kind = PathCommandKind::FrustumEdge;
					command.index = e;
					command.slot = slot;
					command.from = pa.screen;
					command.to = pb.screen;
					command.depth = 0.5 * (pa.forward_depth + pb.forward_depth);
					scene.commands.push_back(command);
				}
			}
			const size_t apex_slot = scene.frustum[0].visible ? slot_for(world[0], scene.frustum[0]) : kHiddenSlot;
			if (apex_slot != kHiddenSlot) {
				PathCommand command;
				command.kind = PathCommandKind::FrustumApex;
				command.slot = apex_slot;
				command.depth = scene.frustum[0].forward_depth;
				scene.commands.push_back(command);
			}
		}

		std::stable_sort(scene.commands.begin(), scene.commands.end(), [](const PathCommand& a, const PathCommand& b) noexcept {
			if (a.slot != b.slot) return a.slot < b.slot;
			return a.depth > b.depth;
		});
		return scene;
	}

	void draw_path_command(ImDrawList* draw_list, const PathScene& scene, const PathCommand& command) const {
		const auto& preview = path_preview_;
		const float near_factor = 1.0f - command.depth_factor;
		const ImU32 frustum_color = IM_COL32(255, 245, 140, 240);
		switch (command.kind) {
			case PathCommandKind::Segment: {
				const ProjectedPoint from{true, command.from, 0.0, 0.0, 0.0};
				const ProjectedPoint to{true, command.to, 0.0, 0.0, 0.0};
				const uint32_t segment = command.segment;
				const auto& rgb = Capture::kPathPreviewPalette[segment % Capture::kPathPreviewPalette.size()];
				const bool highlighted = preview.highlighted_segment >= 0 && static_cast<uint32_t>(preview.highlighted_segment) == segment;
				const float thickness = (highlighted ? 3.6f : 2.0f) * (0.7f + 0.3f * near_factor);
				const int alpha = static_cast<int>(150.0f + 95.0f * near_factor);
				const ImU32 color = IM_COL32(rgb[0], rgb[1], rgb[2], alpha);
				draw_list->AddLine(from.screen, to.screen, IM_COL32(6, 8, 14, alpha * 3 / 5), thickness + 2.0f);
				draw_list->AddLine(from.screen, to.screen, color, thickness);
				if (preview.show_samples) {
					draw_list->AddCircleFilled(to.screen, 1.8f, IM_COL32(255, 255, 255, 170), 8);
				}
				if (command.arrow) {
					const float dx = to.screen.x - from.screen.x;
					const float dy = to.screen.y - from.screen.y;
					const float length = std::sqrt(dx * dx + dy * dy);
					if (length > 1e-3f) {
						const ImVec2 n{dx / length, dy / length};
						const ImVec2 perp{-n.y, n.x};
						const float size = 5.0f + 2.5f * near_factor;
						const ImVec2 tip{to.screen.x + n.x * size, to.screen.y + n.y * size};
						const ImVec2 base{to.screen.x - n.x * size, to.screen.y - n.y * size};
						draw_list->AddTriangleFilled(tip, ImVec2(base.x + perp.x * size * 0.8f, base.y + perp.y * size * 0.8f), ImVec2(base.x - perp.x * size * 0.8f, base.y - perp.y * size * 0.8f), color);
					}
				}
				break;
			}
			case PathCommandKind::Marker: {
				const auto& marker = preview.markers[command.index];
				const ImVec2 c = scene.markers[command.index].screen;
				switch (marker.kind) {
					case Capture::PathPreviewMarkerKind::Start:
						draw_list->AddCircleFilled(c, 6.0f, IM_COL32(90, 235, 120, 245), 16);
						draw_list->AddCircle(c, 6.0f, IM_COL32(6, 8, 14, 220), 16, 1.4f);
						break;
					case Capture::PathPreviewMarkerKind::End:
						draw_list->AddCircleFilled(c, 6.0f, IM_COL32(245, 90, 90, 245), 16);
						draw_list->AddCircle(c, 6.0f, IM_COL32(6, 8, 14, 220), 16, 1.4f);
						break;
					case Capture::PathPreviewMarkerKind::Event:
						draw_list->AddQuadFilled(ImVec2(c.x, c.y - 7.0f), ImVec2(c.x + 7.0f, c.y), ImVec2(c.x, c.y + 7.0f), ImVec2(c.x - 7.0f, c.y), IM_COL32(255, 220, 70, 245));
						break;
					case Capture::PathPreviewMarkerKind::Transition:
						draw_list->AddRect(ImVec2(c.x - 5.0f, c.y - 5.0f), ImVec2(c.x + 5.0f, c.y + 5.0f), IM_COL32(110, 230, 255, 240), 0.0f, 0, 1.8f);
						break;
					case Capture::PathPreviewMarkerKind::SegmentBoundary:
					default:
						draw_list->AddCircle(c, 5.0f, IM_COL32(240, 245, 255, 235), 16, 1.6f);
						break;
				}
				if (preview.show_labels && !marker.label.empty()) {
					const ImVec2 text_position(c.x + 9.0f, c.y - 7.0f);
					const ImVec2 text_size = ImGui::CalcTextSize(marker.label.c_str());
					draw_list->AddRectFilled(ImVec2(text_position.x - 2.0f, text_position.y - 1.0f), ImVec2(text_position.x + text_size.x + 2.0f, text_position.y + text_size.y + 1.0f), IM_COL32(8, 10, 18, 150), 3.0f);
					draw_list->AddText(text_position, IM_COL32(230, 236, 250, 235), marker.label.c_str());
				}
				break;
			}
			case PathCommandKind::FrustumEdge: {
				draw_list->AddLine(command.from, command.to, frustum_color, command.index < 4 ? 1.3f : 1.6f);
				break;
			}
			case PathCommandKind::FrustumApex:
				draw_list->AddCircleFilled(scene.frustum[0].screen, 4.0f, frustum_color, 12);
				break;
		}
	}

	void flush_path_scene(ImDrawList* draw_list, PathScene& scene, size_t slot_limit) const {
		while (scene.cursor < scene.commands.size() && scene.commands[scene.cursor].slot < slot_limit) {
			draw_path_command(draw_list, scene, scene.commands[scene.cursor]);
			++scene.cursor;
		}
	}

public:
	void set_path_preview(const Capture::PathPreview& preview) {
		path_preview_ = preview;
	}

	void clear_path_preview() noexcept {
		path_preview_ = Capture::PathPreview{};
	}

	[[nodiscard]] bool has_path_preview() const noexcept {
		return !path_preview_.empty();
	}

	void set_primary_source_painter(double horizon_radius, std::function<void(ImDrawList*)> painter) {
		primary_source_horizon_ = std::max(horizon_radius, 0.0);
		primary_source_painter_ = std::move(painter);
	}

	void clear_primary_source_painter() noexcept {
		primary_source_painter_ = nullptr;
		primary_source_horizon_ = 0.0;
	}

	void render_path_preview_only(ImDrawList* draw_list) const {
		draw_path_reference(draw_list);
		const double hide_r = (primary_horizon_radius_ > 0.0) ? primary_horizon_radius_ : (2.0 * lensing_mass_);
		PathScene scene = build_path_scene(std::span<const DepthSphere>{}, hide_r);
		flush_path_scene(draw_list, scene, std::numeric_limits<size_t>::max());
	}

	void configure_from_basis(
		const Vec3& position,
		const Vec3& forward,
		const Vec3& right,
		const Vec3& up,
		Observer::ProjectionMode projection_mode,
		double fov_rad,
		bool allsky_preserve_aspect,
		const ImVec2& rect_min,
		const ImVec2& rect_size,
		double lensing_mass = 0.0,
		bool apply_lensing = false,
		double primary_horizon = 0.0
	) noexcept {
		camera_position_ = position;
		tetrad_forward_ = forward;
		tetrad_right_ = right;
		tetrad_up_ = up;
		projection_mode_ = projection_mode;
		allsky_preserve_aspect_ = allsky_preserve_aspect;
		lensing_mass_ = std::max(lensing_mass, 0.0);
		primary_horizon_radius_ = std::max(primary_horizon, 0.0);
		apply_lensing_ = apply_lensing;
		rect_min_ = rect_min;
		rect_size_ = ImVec2(std::max(rect_size.x, 0.0f), std::max(rect_size.y, 0.0f));
		aspect_ = (rect_size_.y > 0.0f) ? static_cast<double>(rect_size_.x) / static_cast<double>(rect_size_.y) : 1.0;

		constexpr double min_fov = 1e-6;
		constexpr double max_fov = std::numbers::pi_v<double> - 1e-6;
		fov_rad_ = std::clamp(fov_rad, min_fov, max_fov);
	}

	void configure(
		const Orchestrator::CameraState& cam,
		Observer::ProjectionMode projection_mode,
		double fov_rad,
		const ImVec2& rect_min,
		const ImVec2& rect_size,
		double lensing_mass = 0.0,
		bool apply_lensing = false,
		double primary_horizon = 0.0,
		bool allsky_preserve_aspect = false
	) noexcept {
		const auto orientation = cam.orientation_basis();
		configure_from_basis(
			cam.position, orientation.forward, orientation.right, orientation.up,
			projection_mode, fov_rad, allsky_preserve_aspect,
			rect_min, rect_size, lensing_mass, apply_lensing, primary_horizon
		);
	}

	void emit_spatial_reference_into_queue(
		ImDrawList* draw_list,
		const Orchestrator::SimulationOrchestrator<1024>& orchestrator,
		const SpatialReferenceConfig* spatial_cfg,
		bool is_schematic_view,
		std::span<const Dynamics::PostNewtonianBody> bodies
	) const {
		if (spatial_cfg == nullptr || !spatial_cfg->enabled) return;
		if (is_schematic_view ? !spatial_cfg->show_in_schematic_view : !spatial_cfg->show_in_raytraced_view) return;

		SpatialReferenceView view;
		view.camera_position = camera_position_;
		view.forward = tetrad_forward_;
		view.right = tetrad_right_;
		view.up = tetrad_up_;
		view.projection_mode = projection_mode_;
		view.allsky_preserve_aspect = allsky_preserve_aspect_;
		view.fov_rad = fov_rad_;
		view.rect_min = rect_min_;
		view.rect_size = rect_size_;
		view.horizon_radius = primary_horizon_radius_;
		view.lensing_mass = (primary_horizon_radius_ > 0.0) ? lensing_mass_ : 0.0;
		view.length_scale_meters = orchestrator.constants_engine().length_scale();
		view.distance_unit = orchestrator.unit_preferences().distance;
		if (spatial_cfg->center_mode == SpatialCenterMode::Body) {
			for (const auto& body : bodies) {
				if (body.enabled && body.id == spatial_cfg->center_body_id) {
					view.body_center = body.position;
					break;
				}
			}
		}

		SpatialReferenceSink sink;
		sink.emit_line = [this](const Vec3& a, const Vec3& b, ImU32 color, float thickness) {
			emit_segment_3d(a, b, color, thickness);
		};
		sink.emit_text = [this](const Vec3& world, const ImVec2& offset_px, const std::string& text, ImU32 color, float scale, bool background, float bg_opacity) {
			emit_text_3d(world, offset_px, text, color, scale, background, bg_opacity);
		};
		SpatialReferenceRenderer renderer;
		renderer.render(draw_list, *spatial_cfg, view, &sink);
	}

	void render_overlay(
		ImDrawList* draw_list,
		Orchestrator::SimulationOrchestrator<1024>& orchestrator,
		const SchematicViewConfig& cfg,
		const SpatialReferenceConfig* spatial_cfg = nullptr
	) {
		depth_queue_.clear();
		active_occluders_.clear();

		const auto& sys = orchestrator.nbody_system();
		const auto bodies = sys.bodies();
		const double hide_r = (primary_horizon_radius_ > 0.0) ? primary_horizon_radius_ : (2.0 * lensing_mass_);
		if (hide_r > 0.0) {
			active_occluders_.push_back(OccluderSphere{{0.0, 0.0, 0.0}, hide_r});
		}
		for (const auto& b : bodies) {
			if (!b.enabled) continue;
			const double r_occ = b.is_spacetime_source ? b.kerr_outer_horizon_radius() : b.radius;
			if (r_occ > 0.0) {
				active_occluders_.push_back(OccluderSphere{b.position, r_occ});
			}
		}

		draw_path_reference(draw_list);
		const auto& params = orchestrator.parameters();
		const double central_radius = std::max(hide_r, 1e-3);
		if (cfg.show_background_grid) {
			const double grid_r = std::max(central_radius * cfg.grid_radius_scale, 1.0);
			const ImU32 maj_col = ImGui::ColorConvertFloat4ToU32(ImVec4(cfg.grid_major_color[0], cfg.grid_major_color[1], cfg.grid_major_color[2], static_cast<float>(cfg.grid_opacity) * cfg.grid_major_color[3]));
			const ImU32 min_col = ImGui::ColorConvertFloat4ToU32(ImVec4(cfg.grid_minor_color[0], cfg.grid_minor_color[1], cfg.grid_minor_color[2], static_cast<float>(cfg.grid_opacity) * 0.78f * cfg.grid_minor_color[3]));
			draw_projected_sphere_wireframe(
				draw_list, camera_position_, {grid_r, grid_r, grid_r}, {0.0, 0.0, 1.0},
				cfg.grid_latitude_lines, cfg.grid_longitude_lines, cfg.grid_segments,
				maj_col, min_col, cfg.grid_thickness
			);
		}
		const double sim_time = orchestrator.scheduler().snapshot().logical_time;
		draw_dark_matter_halos(draw_list, orchestrator, cfg, sim_time);
		draw_light_sources(draw_list, orchestrator, cfg, bodies);
		emit_spatial_reference_into_queue(draw_list, orchestrator, spatial_cfg, false, bodies);
		if (cfg.show_field_lines) {
			draw_field_lines(draw_list, orchestrator, cfg, bodies);
		}
		update_trails(bodies, sim_time, cfg);
		if (cfg.show_trails) {
			draw_trails(draw_list, sim_time, cfg, bodies);
		}

		if (cfg.show_orbit_predictions) {
			ensure_orbit_predictions(orchestrator, cfg, bodies);
			for (const auto& body : bodies) {
				if (!body.enabled) continue;
				const auto it = prediction_cache_.trajectories.find(body.id);
				if (it == prediction_cache_.trajectories.end()) continue;
				const auto& pts = it->second;
				const auto& pred_col = cfg.orbit_prediction_use_body_color ? body.color : cfg.orbit_prediction_color;
				const ImU32 line_col = ImGui::ColorConvertFloat4ToU32(ImVec4(pred_col[0], pred_col[1], pred_col[2], static_cast<float>(cfg.orbit_prediction_opacity)));
				if (cfg.show_orbit_prediction_uncertainty) {
					const auto upper_pts = apply_uncertainty_offset(pts, cfg.orbit_prediction_uncertainty_growth, 1.0);
					const auto lower_pts = apply_uncertainty_offset(pts, cfg.orbit_prediction_uncertainty_growth, -1.0);
					const ImU32 uncertainty_color = ImGui::ColorConvertFloat4ToU32(ImVec4(pred_col[0], pred_col[1], pred_col[2], static_cast<float>(cfg.orbit_prediction_uncertainty_opacity)));
					draw_polyline_3d(draw_list, upper_pts, uncertainty_color, 1.0f, false);
					draw_polyline_3d(draw_list, lower_pts, uncertainty_color, 1.0f, false);
				}
				draw_polyline_3d(draw_list, pts, line_col, static_cast<float>(cfg.orbit_prediction_thickness), false);
			}
		}

		double min_val = std::numeric_limits<double>::max();
		double max_val = std::numeric_limits<double>::lowest();
		for (const auto& body : bodies) {
			if (!body.enabled || body.is_spacetime_source) continue;
			const auto& bstyle = cfg.effective_body_style(body.id);
			if (bstyle.color_mode != SchematicColorCodingMode::Uniform && bstyle.color_mode != SchematicColorCodingMode::ByPhysicalIntelligent) {
				const double v = body_scalar_value(body, bstyle.color_mode);
				min_val = std::min(min_val, v);
				max_val = std::max(max_val, v);
			}
		}

		const double primary_horizon = Observer::CameraCollisionField::primary_horizon_radius(params, orchestrator.active_metric_name());
		struct OverlayEntry {
			double depth;
			const Dynamics::PostNewtonianBody* body;
		};
		std::vector<OverlayEntry> overlay_entries;
		if (cfg.show_central_object && (orchestrator.has_primary_black_hole() || params.wormhole_throat > 0.0)) {
			overlay_entries.push_back(OverlayEntry{project(Vec3{0.0, 0.0, 0.0}).forward_depth, nullptr});
		}
		if (cfg.show_bodies) {
			overlay_entries.reserve(bodies.size() + 1);
			for (const auto& body : bodies) {
				if (!body.enabled) continue;
				if (primary_horizon > 0.0 && is_occluded_by_sphere(body.position, Vec3{0.0, 0.0, 0.0}, primary_horizon)) continue;
				overlay_entries.push_back(OverlayEntry{project(body.position).forward_depth, &body});
			}
		}
		std::stable_sort(overlay_entries.begin(), overlay_entries.end(), [](const OverlayEntry& a, const OverlayEntry& b) noexcept {
			return a.depth > b.depth;
		});

		std::stable_sort(depth_queue_.begin(), depth_queue_.end(), [](const DepthDrawItem& a, const DepthDrawItem& b) noexcept {
			return a.depth > b.depth;
		});
		size_t depth_cursor = 0;

		std::vector<DepthSphere> overlay_spheres;
		overlay_spheres.reserve(overlay_entries.size());
		for (const auto& entry : overlay_entries) {
			overlay_spheres.push_back(entry.body == nullptr ? make_central_sphere(std::max(hide_r, 1e-3), cfg) : make_body_sphere(*entry.body, cfg));
		}
		PathScene overlay_scene = build_path_scene(overlay_spheres, hide_r);
		const auto& unit_prefs = orchestrator.unit_preferences();
		const double len_scale = orchestrator.constants_engine().length_scale();
		for (size_t i = 0; i < overlay_entries.size(); ++i) {
			flush_depth_queue_until(draw_list, depth_cursor, overlay_entries[i].depth);
			flush_path_scene(draw_list, overlay_scene, i + 1);
			if (overlay_entries[i].body == nullptr) {
				draw_central_object(draw_list, orchestrator, cfg, true);
			} else {
				draw_body(draw_list, *overlay_entries[i].body, cfg, min_val, max_val, &unit_prefs, len_scale, true);
			}
		}
		flush_depth_queue_until(draw_list, depth_cursor, std::numeric_limits<double>::lowest());
		flush_path_scene(draw_list, overlay_scene, std::numeric_limits<size_t>::max());
	}

	void render(
		ImDrawList* draw_list,
		Orchestrator::SimulationOrchestrator<1024>& orchestrator,
		const SchematicViewConfig& cfg,
		const SpatialReferenceConfig* spatial_cfg = nullptr
	) {
		if (orchestrator.is_motion_schematic_active()) {
			projection_mode_ = static_cast<Observer::ProjectionMode>(orchestrator.parameters().projection_mode);
		}
		draw_list->AddRectFilled(rect_min_, ImVec2(rect_min_.x + rect_size_.x, rect_min_.y + rect_size_.y), IM_COL32(5, 6, 10, 255));
		depth_queue_.clear();
		active_occluders_.clear();
		draw_path_reference(draw_list);

		const auto& params = orchestrator.parameters();
		const auto& sys = orchestrator.nbody_system();
		const auto bodies = sys.bodies();
		const double central_horizon = Observer::CameraCollisionField::primary_horizon_radius(params, orchestrator.active_metric_name());
		const double central_radius = std::max(central_horizon, 1e-3);

		if (cfg.show_central_object && central_horizon > 0.0) {
			active_occluders_.push_back(OccluderSphere{{0.0, 0.0, 0.0}, central_horizon});
		}
		if (cfg.show_bodies) {
			for (const auto& b : bodies) {
				if (!b.enabled) continue;
				const double r_occ = b.is_spacetime_source ? b.kerr_outer_horizon_radius() : b.radius;
				if (r_occ > 0.0) {
					active_occluders_.push_back(OccluderSphere{b.position, r_occ});
				}
			}
		}

		if (cfg.show_background_grid) {
			const double grid_r = std::max(central_radius * cfg.grid_radius_scale, 1.0);
			const ImU32 maj_col = ImGui::ColorConvertFloat4ToU32(ImVec4(cfg.grid_major_color[0], cfg.grid_major_color[1], cfg.grid_major_color[2], static_cast<float>(cfg.grid_opacity) * cfg.grid_major_color[3]));
			const ImU32 min_col = ImGui::ColorConvertFloat4ToU32(ImVec4(cfg.grid_minor_color[0], cfg.grid_minor_color[1], cfg.grid_minor_color[2], static_cast<float>(cfg.grid_opacity) * 0.78f * cfg.grid_minor_color[3]));
			draw_projected_sphere_wireframe(
				draw_list, camera_position_, {grid_r, grid_r, grid_r}, {0.0, 0.0, 1.0},
				cfg.grid_latitude_lines, cfg.grid_longitude_lines, cfg.grid_segments,
				maj_col, min_col, cfg.grid_thickness
			);
		}

		const double sim_time = orchestrator.scheduler().snapshot().logical_time;
		draw_dark_matter_halos(draw_list, orchestrator, cfg, sim_time);
		draw_light_sources(draw_list, orchestrator, cfg, bodies);
		emit_spatial_reference_into_queue(draw_list, orchestrator, spatial_cfg, true, bodies);

		if (cfg.show_field_lines) {
			draw_field_lines(draw_list, orchestrator, cfg, bodies);
		}
		update_trails(bodies, sim_time, cfg);
		if (cfg.show_trails) {
			draw_trails(draw_list, sim_time, cfg, bodies);
		}

		if (cfg.show_orbit_predictions) {
			ensure_orbit_predictions(orchestrator, cfg, bodies);
			for (const auto& body : bodies) {
				if (!body.enabled) continue;
				const auto it = prediction_cache_.trajectories.find(body.id);
				if (it == prediction_cache_.trajectories.end()) continue;
				const auto& pts = it->second;
				const auto& pred_col = cfg.orbit_prediction_use_body_color ? body.color : cfg.orbit_prediction_color;
				const ImU32 line_col = ImGui::ColorConvertFloat4ToU32(ImVec4(pred_col[0], pred_col[1], pred_col[2], static_cast<float>(cfg.orbit_prediction_opacity)));
				if (cfg.show_orbit_prediction_uncertainty) {
					const auto upper_pts = apply_uncertainty_offset(pts, cfg.orbit_prediction_uncertainty_growth, 1.0);
					const auto lower_pts = apply_uncertainty_offset(pts, cfg.orbit_prediction_uncertainty_growth, -1.0);
					const ImU32 uncertainty_color = ImGui::ColorConvertFloat4ToU32(ImVec4(pred_col[0], pred_col[1], pred_col[2], static_cast<float>(cfg.orbit_prediction_uncertainty_opacity)));
					draw_polyline_3d(draw_list, upper_pts, uncertainty_color, 1.0f, false);
					draw_polyline_3d(draw_list, lower_pts, uncertainty_color, 1.0f, false);
				}
				draw_polyline_3d(draw_list, pts, line_col, static_cast<float>(cfg.orbit_prediction_thickness), false);
			}
		}

		double min_val = std::numeric_limits<double>::max();
		double max_val = std::numeric_limits<double>::lowest();
		for (const auto& body : bodies) {
			if (!body.enabled || body.is_spacetime_source) continue;
			const auto& bstyle = cfg.effective_body_style(body.id);
			if (bstyle.color_mode != SchematicColorCodingMode::Uniform && bstyle.color_mode != SchematicColorCodingMode::ByPhysicalIntelligent) {
				const double v = body_scalar_value(body, bstyle.color_mode);
				min_val = std::min(min_val, v);
				max_val = std::max(max_val, v);
			}
		}

		struct SceneDrawEntry {
			double depth;
			const Dynamics::PostNewtonianBody* body;
		};
		std::vector<SceneDrawEntry> scene_entries;
		scene_entries.reserve(bodies.size() + 1);
		if (cfg.show_central_object && (orchestrator.has_primary_black_hole() || params.wormhole_throat > 0.0)) {
			scene_entries.push_back(SceneDrawEntry{project(Vec3{0.0, 0.0, 0.0}).forward_depth, nullptr});
		}
		if (cfg.show_bodies) {
			for (const auto& body : bodies) {
				if (!body.enabled) continue;
				scene_entries.push_back(SceneDrawEntry{project(body.position).forward_depth, &body});
			}
		}
		std::stable_sort(scene_entries.begin(), scene_entries.end(), [](const SceneDrawEntry& a, const SceneDrawEntry& b) noexcept {
			return a.depth > b.depth;
		});

		std::stable_sort(depth_queue_.begin(), depth_queue_.end(), [](const DepthDrawItem& a, const DepthDrawItem& b) noexcept {
			return a.depth > b.depth;
		});
		size_t depth_cursor = 0;

		std::vector<DepthSphere> depth_spheres;
		depth_spheres.reserve(scene_entries.size());
		for (const auto& entry : scene_entries) {
			depth_spheres.push_back(entry.body == nullptr ? make_central_sphere(central_radius, cfg) : make_body_sphere(*entry.body, cfg));
		}
		PathScene path_scene = build_path_scene(depth_spheres, 0.0);

		const auto& unit_prefs = orchestrator.unit_preferences();
		const double len_scale = orchestrator.constants_engine().length_scale();
		for (size_t i = 0; i < scene_entries.size(); ++i) {
			flush_depth_queue_until(draw_list, depth_cursor, scene_entries[i].depth);
			flush_path_scene(draw_list, path_scene, i + 1);
			const auto& entry = scene_entries[i];
			if (entry.body == nullptr) {
				if (primary_source_painter_) {
					primary_source_painter_(draw_list);
				} else {
					draw_central_object(draw_list, orchestrator, cfg);
				}
			} else {
				draw_body(draw_list, *entry.body, cfg, min_val, max_val, &unit_prefs, len_scale, false);
			}
		}
		flush_depth_queue_until(draw_list, depth_cursor, std::numeric_limits<double>::lowest());
		flush_path_scene(draw_list, path_scene, std::numeric_limits<size_t>::max());
	}
};

}
