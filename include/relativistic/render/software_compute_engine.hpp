#pragma once

#include "relativistic/core/math/geodesic_bundle.hpp"
#include "relativistic/core/schwarzschild_null_integrator.hpp"
#include "relativistic/core/thread_pool.hpp"
#include "relativistic/dark_matter/dark_matter_field.hpp"
#include "relativistic/observer/direction_projection.hpp"
#include "relativistic/observer/observer_aberration.hpp"
#include "relativistic/optics/carter_ray_classifier.hpp"
#include "relativistic/optics/textures/earth_texture_image.hpp"
#include "relativistic/render/accretion_disk/accretion_disk_model.hpp"
#include "relativistic/render/accretion_disk/hydro_disk_shading.hpp"
#include "relativistic/render/bodies/body_raytracer.hpp"
#include "relativistic/render/bodies/earth_texture_requirements.hpp"
#include "relativistic/render/color_tonemapping.hpp"
#include "relativistic/render/double_single.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/tracers/exact_geodesic_tracer.hpp"
#include "relativistic/render/tracers/multi_source_tracer.hpp"
#include "relativistic/render/tracers/raytrace_common.hpp"
#include "relativistic/render/tracers/spacetime_extended_tracer.hpp"
#include <vector>
#include <span>
#include <thread>
#include <atomic>
#include <cmath>
#include <numbers>
#include <algorithm>
#include <array>
#include <utility>
#include <chrono>

namespace Relativistic::Render {

class SoftwareComputeEngine {
public:
	struct RenderStageStats {
		std::atomic<int64_t> tile_prepass_skip_ns{0};
		std::atomic<int64_t> full_trace_ns{0};
		std::atomic<uint64_t> tile_prepass_skip_count{0};
		std::atomic<uint64_t> full_trace_tile_count{0};
		std::atomic<uint64_t> body_tile_count{0};
		std::atomic<uint64_t> total_tile_count{0};
	};

	struct TileRegion {
		uint32_t origin_x{0};
		uint32_t origin_y{0};
		uint32_t width{0};
		uint32_t height{0};
	};

	[[nodiscard]] static bool dispatch_tile(
		const GpuCameraPushConstants& params,
		const TileRegion& region,
		std::span<GpuPixelOutput> tile_output,
		std::span<const GpuBodyData> bodies,
		const std::atomic<bool>* cancel_flag = nullptr
	) noexcept {
		constexpr size_t TILE = 32;
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const size_t tile_pixels = static_cast<size_t>(region.width) * static_cast<size_t>(region.height);
		if (width == 0 || height == 0 || tile_pixels == 0 || tile_output.size() < tile_pixels) {
			return false;
		}
		if (region.width > TILE || region.height > TILE || (region.origin_x % TILE) != 0 || (region.origin_y % TILE) != 0) {
			return false;
		}
		if (static_cast<size_t>(region.origin_x) + region.width > width || static_cast<size_t>(region.origin_y) + region.height > height) {
			return false;
		}

		try {
			static thread_local std::vector<GpuPixelOutput> strip;
			static thread_local std::vector<uint8_t> selection;
			static thread_local std::vector<uint8_t> exclusion;
			static thread_local Core::ThreadPool inline_pool(1);

			const size_t strip_pixels = width * static_cast<size_t>(region.height);
			if (strip.size() < strip_pixels) {
				strip.resize(strip_pixels);
			}
			for (uint32_t row = 0; row < region.height; ++row) {
				std::fill_n(strip.begin() + static_cast<std::ptrdiff_t>(static_cast<size_t>(row) * width + region.origin_x), region.width, GpuPixelOutput{});
			}

			const size_t tiles_x = (width + TILE - 1) / TILE;
			const size_t tiles_y = (height + TILE - 1) / TILE;
			const size_t tile_total = tiles_x * tiles_y;
			const size_t tile_slot = (region.origin_y / TILE) * tiles_x + (region.origin_x / TILE);
			selection.assign(tile_total, 0U);
			selection[tile_slot] = 1U;
			exclusion.assign(tile_total, 1U);
			exclusion[tile_slot] = 0U;

			GpuCameraPushConstants window = params;
			window.dispatch_row_offset = region.origin_y;
			window.dispatch_row_count = region.height;
			window.interlace_mode = 0U;
			window.render_flags &= ~RenderFlags::USE_PER_FRAME_THREADS;
			GpuCameraPushConstants simd_window = window;
			simd_window.render_flags |= RenderFlags::USE_TILED_DISTRIBUTION;
			GpuCameraPushConstants scalar_window = window;
			scalar_window.render_flags |= RenderFlags::USE_TILED_DISTRIBUTION;

			const std::span<GpuPixelOutput> strip_span(strip.data(), strip_pixels);
			const std::span<const uint8_t> only_selected(selection);
			const std::span<const uint8_t> all_but_selected(exclusion);

			Optics::EarthTextureLoader::instance().trim_when_idle(EarthTextureRequirements::gather(bodies).any());

			const bool heavy = HydroDiskShader::requires_scalar_pipeline(params.hydro_disk)
				|| params.jet.enabled > 0.5f
				|| DarkMatter::DarkMatterLensing::is_active(params.dark_matter)
				|| params.metric_type >= 7U;
			bool has_spacetime_sources = false;
			for (const auto& b : bodies) {
				if (b.preset_3d == 8U) {
					has_spacetime_sources = true;
					break;
				}
			}
			const bool single_precision = (params.precision_mode == static_cast<uint32_t>(PrecisionMode::DoubleSingleEmulation));
			const bool scalar_only = heavy
				|| has_spacetime_sources
				|| (params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U
				|| (params.render_flags & RenderFlags::USE_SCALAR_PIPELINE) != 0U
				|| requires_exact_metric_path(params)
				|| (!single_precision && Observer::has_observer_boost(params.observer_boost));

			BodyTileCullResult cull;
			bool body_tile = false;
			if (!scalar_only && !bodies.empty()) {
				cull = BodyRaytracer::compute_body_screen_tiles(params, bodies);
				body_tile = tile_slot < cull.tile_mask.size() && cull.tile_mask[tile_slot] != 0U;
			}

			if (single_precision) {
				dispatch_ds_scalar(scalar_window, strip_span, bodies, &inline_pool, cancel_flag, only_selected, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
			} else if (scalar_only) {
				dispatch_fp64_scalar(scalar_window, strip_span, bodies, &inline_pool, cancel_flag, only_selected);
			} else if (body_tile) {
				dispatch_fp64_scalar(scalar_window, strip_span, bodies, &inline_pool, cancel_flag, only_selected, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
			} else {
				dispatch_fp64_simd(simd_window, strip_span, &inline_pool, cancel_flag, nullptr, all_but_selected);
			}

			if (cancel_flag != nullptr && cancel_flag->load(std::memory_order_relaxed)) {
				return false;
			}
			for (uint32_t row = 0; row < region.height; ++row) {
				const GpuPixelOutput* source = strip.data() + static_cast<size_t>(row) * width + region.origin_x;
				std::copy_n(source, region.width, tile_output.data() + static_cast<size_t>(row) * region.width);
			}
			return true;
		} catch (...) {
			return false;
		}
	}

	[[nodiscard]] static bool requires_exact_metric_path(const GpuCameraPushConstants& params) noexcept {
		return RaytraceCommon::requires_exact_metric_path(params);
	}

	static void dispatch_fp64_scalar(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies = {},
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		std::span<const uint8_t> body_tile_mask = {},
		std::span<const uint32_t> tile_offsets = {},
		std::span<const uint32_t> tile_counts = {},
		std::span<const uint32_t> candidate_pool = {}
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const RaytraceCommon::RowWindow rows = RaytraceCommon::resolve_row_window(params);
		const size_t total_pixels = width * rows.count;

		if (output_framebuffer.size() < total_pixels || width == 0 || height == 0) {
			return;
		}

		double min_body_r = 1e30;
		double max_body_r = -1e30;
		RaytraceCommon::compute_body_radial_bounds(bodies, true, min_body_r, max_body_r);

		const auto subsidiary_sources = MultiSourceTracer::collect_subsidiary_sources(bodies);
		const auto multi_source_data = MultiSourceTracer::build_multi_source_data(params, bodies);
		const bool dark_matter_present = DarkMatter::DarkMatterLensing::is_active(params.dark_matter);

		const uint32_t metric_id = params.metric_type;
		const bool is_wormhole = (metric_id == 8);
		const bool is_warp = (metric_id == 9);
		const bool is_sds_lambda = (metric_id == 6) && (std::abs(params.cosmological_lambda) > 1e-18);
		const bool is_flat = (metric_id == 0) || (!is_wormhole && !is_warp && !is_sds_lambda && metric_id != 7 && metric_id != 10 && metric_id != 11 && metric_id != 12 && params.metric_mass <= 0.0);
		const bool has_accretion_disk = !is_flat && (metric_id == 1 || metric_id == 2 || metric_id == 3 || metric_id == 4 || metric_id == 5);
		const bool has_event_horizon = (!is_wormhole && !is_warp && !is_flat);

		const double m = is_flat ? 0.0 : std::max(params.metric_mass, 1e-4);
		const bool spin_metric = (metric_id == 2U || metric_id == 3U || metric_id == 5U);
		const bool charge_metric = (metric_id == 4U || metric_id == 5U);
		const double a_spin = spin_metric ? std::clamp(params.metric_spin, -0.999 * m, 0.999 * m) : 0.0;
		const double charge_sq = charge_metric ? (params.metric_charge * params.metric_charge) : 0.0;
		const double rs = 2.0 * m;
		const double rh = (std::abs(a_spin) > 1e-12 || charge_sq > 1e-18 * m * m) ? (m + std::sqrt(std::max(m * m - a_spin * a_spin - charge_sq, 0.0))) : rs;
		const double aspect = static_cast<double>(width) / static_cast<double>(height);

		const auto primary_disk = AccretionDiskModel::resolve_primary_profile(params);
		const double isco = (std::abs(a_spin) > 1e-12) ? RaytraceCommon::kerr_isco_radius(m, a_spin) : (6.0 * m);
		const double disk_inner = isco * static_cast<double>(std::max(primary_disk.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(primary_disk.outer_radius_mass_units) * m, disk_inner * 1.05);

		const double fwd_x = params.tetrad_e1[1], fwd_y = params.tetrad_e1[2], fwd_z = params.tetrad_e1[3];
		const double rgt_x = params.tetrad_e2[1], rgt_y = params.tetrad_e2[2], rgt_z = params.tetrad_e2[3];
		const double up_x  = params.tetrad_e3[1], up_y  = params.tetrad_e3[2], up_z  = params.tetrad_e3[3];

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const double effective_space_skip_radius = has_accretion_disk
			? std::max(params.space_skip_radius_scale * m, disk_outer * 1.05)
			: std::max(params.space_skip_radius_scale * m, rh * 2.0);

		const bool use_exact_metric_path = requires_exact_metric_path(params) || !subsidiary_sources.empty();
		const bool lod_active = (params.render_flags & RenderFlags::USE_LOD_SYSTEM) != 0U && params.lod_distance_threshold > 0.0;
		const double r_obs_frame = std::max(params.observer_position[1], std::max(rh * 1.02, 1e-6));
		uint32_t effective_max_steps = (lod_active && r_obs_frame > params.lod_distance_threshold)
			? std::min(params.max_integration_steps, params.lod_reduced_steps)
			: params.max_integration_steps;
		if (use_exact_metric_path) {
			effective_max_steps = std::max(effective_max_steps / 2U, 256U);
		}
		if (!subsidiary_sources.empty()) {
			const uint32_t subsidiary_divisor = static_cast<uint32_t>(std::min<size_t>(subsidiary_sources.size() + 1, 8));
			effective_max_steps = std::max(effective_max_steps / subsidiary_divisor, 256U);
		}

		const double angular_pixel_size = params.field_of_view_rad / std::max(static_cast<double>(width), 1.0);
		const double bh_angular_diameter = (2.0 * rh) / r_obs_frame;
		const double turbulence_aa_factor = std::clamp(bh_angular_diameter / std::max(angular_pixel_size * 24.0, 1e-9), 0.0, 1.0);

		auto render_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (params.projection_mode == 3 || params.projection_mode == 7);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const double v_raw = 1.0 - (static_cast<double>(y) + 0.5) / static_cast<double>(height) * 2.0;
				const double v_norm = (preserve_allsky && aspect > 2.0) ? (v_raw * (2.0 / aspect)) : v_raw;
				for (size_t x = x_start; x < x_end; ++x) {
					const size_t pixel_idx = (y - rows.first) * width + x;
					if (pixel_idx >= output_framebuffer.size()) continue;
					if (!body_tile_mask.empty()) {
						const size_t mask_tiles_x = (width + 31) / 32;
						if (body_tile_mask[(y / 32) * mask_tiles_x + (x / 32)] == 0U) continue;
					}
					const double u_base = (static_cast<double>(x) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
					const double u_coord = is_allsky
						? ((preserve_allsky && aspect < 2.0) ? (u_base * aspect * 0.5) : u_base)
						: (u_base * aspect);
					const auto n_local = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
						static_cast<Observer::ProjectionMode>(params.projection_mode),
						u_coord, v_norm, params.field_of_view_rad
					), params.observer_boost);

					const double ray_dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
					const double ray_dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
					const double ray_dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;

					if (params.metric_type >= 10U && params.metric_type <= 16U && params.metric_type != 11U && params.metric_type != 12U && (params.render_flags & RenderFlags::BODIES_ONLY_MODE) == 0U) {
						output_framebuffer[pixel_idx] = SpacetimeExtendedTracer::trace_spherical_spacetime_dispatch(params, {ray_dir_x, ray_dir_y, ray_dir_z}, primary_disk, bodies);
						continue;
					}

					if (((params.metric_type >= 7U && params.metric_type <= 9U) || params.metric_type == 11U || params.metric_type == 12U) && (params.render_flags & RenderFlags::BODIES_ONLY_MODE) == 0U) {
						output_framebuffer[pixel_idx] = SpacetimeExtendedTracer::trace_extended_photon(params, {ray_dir_x, ray_dir_y, ray_dir_z}, bodies);
						continue;
					}

					const std::span<const uint32_t> body_candidates = RaytraceCommon::tile_body_candidates(width, x, y, tile_offsets, tile_counts, candidate_pool);

					const bool bodies_only_mode_active = (params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U;
					const bool bodies_need_curved_path = (has_event_horizon || !subsidiary_sources.empty() || dark_matter_present)
						&& !bodies_only_mode_active
						&& ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U)
						&& !bodies.empty();

					if (((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty() && !bodies_need_curved_path) {
						const std::array<double, 3> ray_orig{
							params.observer_position[1] * std::sin(params.observer_position[2]) * std::cos(params.observer_position[3]),
							params.observer_position[1] * std::sin(params.observer_position[2]) * std::sin(params.observer_position[3]),
							params.observer_position[1] * std::cos(params.observer_position[2])
						};
						const std::array<double, 3> ray_direction{static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z)};
						const auto body_hit = BodyRaytracer::evaluate_3d_bodies(ray_orig, ray_direction, bodies, params, body_candidates);
						if (body_hit.hit && (!has_event_horizon || !BodyRaytracer::ray_occluded_by_horizon(ray_orig, ray_direction, rh, body_hit.t_hit))) {
							output_framebuffer[pixel_idx] = body_hit.color;
							continue;
						}
						if (bodies_only_mode_active || (!has_event_horizon && subsidiary_sources.empty() && !dark_matter_present)) {
							const auto& sky_dir_ref = body_hit.dir_refracted ? body_hit.refracted_dir : ray_direction;
							const auto sky_rgb = RaytraceCommon::compute_sky_radiance(sky_dir_ref[0], sky_dir_ref[1], sky_dir_ref[2], params);
							const double r_l = static_cast<double>(body_hit.atmosphere_limb[0]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[0]);
							const double g_l = static_cast<double>(body_hit.atmosphere_limb[1]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[1]);
							const double b_l = static_cast<double>(body_hit.atmosphere_limb[2]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[2]);
							const auto mapped = ColorTonemapping::apply_tonemapping({r_l, g_l, b_l}, params.tonemapping_mode, params.camera_exposure);
							output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
							continue;
						}
					} else if (bodies_only_mode_active) {
						const auto sky_rgb = RaytraceCommon::compute_sky_radiance(static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z), params);
						const auto mapped = ColorTonemapping::apply_tonemapping({sky_rgb[0], sky_rgb[1], sky_rgb[2]}, params.tonemapping_mode, params.camera_exposure);
						output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
						continue;
					}

					const double r_obs = std::max(static_cast<double>(params.observer_position[1]), std::max(rh * 1.02, 1e-6));
					const double theta_obs = std::clamp(params.observer_position[2], 0.001, std::numbers::pi_v<double> - 0.001);
					const double phi_obs = params.observer_position[3];

					const double sin_to = std::sin(theta_obs);
					const double cos_to = std::cos(theta_obs);
					const double sin_po = std::sin(phi_obs);
					const double cos_po = std::cos(phi_obs);

					const double er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
					const double eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
					const double eph_x = -sin_po, eph_y = cos_po, eph_z = 0.0;

					const double n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
					const double n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
					const double n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

					if (use_exact_metric_path) {
						output_framebuffer[pixel_idx] = ExactGeodesicTracer::trace_exact_photon_dispatch(
							params.metric_type, m, a_spin, params.metric_charge,
							n_r, n_th, n_ph,
							r_obs, theta_obs, phi_obs,
							rs, params.escape_radius, effective_max_steps,
							has_accretion_disk, turbulence_aa_factor, primary_disk, params,
							bodies_need_curved_path ? bodies : std::span<const GpuBodyData>{}, body_candidates,
							&multi_source_data
						);
						continue;
					}

					if (is_flat && !dark_matter_present && subsidiary_sources.empty()) {
						const auto sky_rgb = RaytraceCommon::compute_sky_radiance(ray_dir_x, ray_dir_y, ray_dir_z, params);
						const auto mapped_srgb = ColorTonemapping::apply_tonemapping({sky_rgb[0], sky_rgb[1], sky_rgb[2]}, params.tonemapping_mode, params.camera_exposure);
						output_framebuffer[pixel_idx] = GpuPixelOutput{
							.r = mapped_srgb[0],
							.g = mapped_srgb[1],
							.b = mapped_srgb[2],
							.a = 1.0f,
							.redshift = 1.0f,
							.affine_parameter = 0.05f,
							.status_flags = PixelFlags::CELESTIAL_HIT,
							.iterations_used = 1
						};
						continue;
					}

					const double factor_obs = std::max(1.0 - rs / r_obs, 1e-6);
					const double sqrt_factor_obs = std::sqrt(factor_obs);

					const double p_r_init = -n_r;
					const double p_theta_init = -n_th / (r_obs * sqrt_factor_obs);
					const double p_phi_init = -n_ph / (r_obs * sin_to * sqrt_factor_obs);

					double ray_r = r_obs;
					double ray_theta = theta_obs;
					double ray_phi = phi_obs;

					double ray_pr = p_r_init;
					double ray_ptheta = p_theta_init;
					double ray_pphi = p_phi_init;

					const double E_cons = 1.0;
					const double Lz_cons = p_phi_init * (r_obs * r_obs * sin_to * sin_to);

					const double carter_eta_estimate = (r_obs * r_obs * ray_ptheta) * (r_obs * r_obs * ray_ptheta) + Lz_cons * Lz_cons * (cos_to * cos_to) / std::max(sin_to * sin_to, 1e-12);
					const auto carter_phase = Optics::CarterPhaseClassifier<double>::classify(m, 0.0, r_obs, rh, disk_outer, Lz_cons, carter_eta_estimate, ray_pr < 0.0);
					if (carter_phase.phase == Optics::GeodesicPhaseClass::CertainAbsorption) {
						output_framebuffer[pixel_idx] = GpuPixelOutput{
							.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 1.0f,
							.redshift = 0.0f, .affine_parameter = 0.0f,
							.status_flags = PixelFlags::HORIZON_ABSORBED, .iterations_used = 0
						};
						continue;
					}
					const bool force_ray_space_skip = (carter_phase.phase == Optics::GeodesicPhaseClass::CertainEscape) && !dark_matter_present;
					const double effective_space_skip_radius_for_ray = force_ray_space_skip
						? std::min(effective_space_skip_radius, carter_phase.outer_turning_point * 1.05)
						: effective_space_skip_radius;

					double accumulated_r = 0.0;
					double accumulated_g = 0.0;
					double accumulated_b = 0.0;
					double throughput = 1.0;
					double redshift_rec = 1.0;

					uint32_t status = 0;
					uint32_t iters = 0;

					for (uint32_t step = 0; step < effective_max_steps && throughput > 0.01; ++step) {
						iters = step + 1;

						const double delta_kerr = ray_r * ray_r - 2.0 * m * ray_r + a_spin * a_spin + charge_sq;
						if (has_event_horizon && (ray_r <= rh * 1.0001 || delta_kerr <= 0.0)) {
							status = PixelFlags::HORIZON_ABSORBED;
							throughput = 0.0;
							break;
						}

						if (ray_r >= params.escape_radius) {
							status = PixelFlags::CELESTIAL_HIT;
							break;
						}

						if ((space_skip_enabled || force_ray_space_skip) && ray_r > effective_space_skip_radius_for_ray && subsidiary_sources.empty() && !dark_matter_present) {
							const auto skip_origin = RaytraceCommon::spherical_to_cartesian(ray_r, ray_theta, ray_phi);
							if (RaytraceCommon::attempt_analytic_space_skip(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, effective_space_skip_radius_for_ray, params.escape_radius, m)) {
								if (bodies_need_curved_path) {
									const auto skip_hit = BodyRaytracer::evaluate_3d_body_segment(skip_origin, RaytraceCommon::spherical_to_cartesian(ray_r, ray_theta, ray_phi), bodies, params, body_candidates);
									if (skip_hit.hit) {
										accumulated_r += throughput * static_cast<double>(skip_hit.color.r);
										accumulated_g += throughput * static_cast<double>(skip_hit.color.g);
										accumulated_b += throughput * static_cast<double>(skip_hit.color.b);
										status |= PixelFlags::BODY_SURFACE_HIT;
										throughput = 0.0;
										break;
									}
								}
								continue;
							}
						}

						const double r_scale = std::max(ray_r - rh, 0.02 * m);
						const double smooth_dt = params.step_size_factor * std::sqrt(ray_r * r_scale);
						const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((ray_r - 20.0 * rh) / std::max(80.0 * rh, 1e-9), 0.0, 1.0);
						double subsidiary_horizon_guard = 1.0;
						if (!subsidiary_sources.empty()) {
							const auto ray_cartesian_pos = RaytraceCommon::spherical_to_cartesian(ray_r, ray_theta, ray_phi);
							double nearest_horizon_ratio = 1e30;
							for (const auto& subsidiary_source : subsidiary_sources) {
								nearest_horizon_ratio = std::min(nearest_horizon_ratio, subsidiary_source.horizon_ratio(ray_cartesian_pos));
							}
							subsidiary_horizon_guard = std::clamp(nearest_horizon_ratio / 8.0, 0.03, 1.0);
						}
						double dt_magnitude = std::clamp(smooth_dt * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale) * subsidiary_horizon_guard;
						if (dark_matter_present) {
							dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, RaytraceCommon::spherical_to_cartesian(ray_r, ray_theta, ray_phi)));
						}
						const double dt = -dt_magnitude;

						const double prev_r = ray_r;
						const double prev_theta = ray_theta;
						const double prev_phi = ray_phi;

						Core::SphericalNullState<double> photon_state{ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi};
						Core::step_schwarzschild_null_rk4<double>(photon_state, dt, rs);
						ray_r = photon_state.r;
						ray_theta = photon_state.theta;
						ray_phi = photon_state.phi;
						ray_pr = photon_state.dr;
						ray_ptheta = photon_state.dtheta;
						ray_pphi = photon_state.dphi;

						if (dark_matter_present) {
							const auto dark_matter_from = RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi);
							RaytraceCommon::apply_dark_matter_spherical_kick(params, dark_matter_from, ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, dt);
							RaytraceCommon::accumulate_dark_matter_emission(params, dark_matter_from, RaytraceCommon::spherical_to_cartesian(ray_r, ray_theta, ray_phi), accumulated_r, accumulated_g, accumulated_b, throughput);
						}

						if (bodies_need_curved_path && !subsidiary_sources.empty()) {
							MultiSourceTracer::apply_subsidiary_deflection_step(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, dt, subsidiary_sources);
						}

						if (ray_theta < 0.0) {
							ray_theta = -ray_theta;
							ray_phi += std::numbers::pi_v<double>;
							ray_ptheta = -ray_ptheta;
						} else if (ray_theta > std::numbers::pi_v<double>) {
							ray_theta = 2.0 * std::numbers::pi_v<double> - ray_theta;
							ray_phi += std::numbers::pi_v<double>;
							ray_ptheta = -ray_ptheta;
						}

						const bool inside_body_shell = (ray_r >= min_body_r && ray_r <= max_body_r);
						if (bodies_need_curved_path && (inside_body_shell || !subsidiary_sources.empty())) {
							const double seg_x0 = prev_r * std::sin(prev_theta) * std::cos(prev_phi);
							const double seg_y0 = prev_r * std::sin(prev_theta) * std::sin(prev_phi);
							const double seg_z0 = prev_r * std::cos(prev_theta);
							const double seg_x1 = ray_r * std::sin(ray_theta) * std::cos(ray_phi);
							const double seg_y1 = ray_r * std::sin(ray_theta) * std::sin(ray_phi);
							const double seg_z1 = ray_r * std::cos(ray_theta);
							const double seg_dx = seg_x1 - seg_x0;
							const double seg_dy = seg_y1 - seg_y0;
							const double seg_dz = seg_z1 - seg_z0;
							const double seg_len = std::sqrt(seg_dx * seg_dx + seg_dy * seg_dy + seg_dz * seg_dz);
							if (seg_len > 1e-12) {
								const auto subsidiary_hit = MultiSourceTracer::evaluate_subsidiary_spacetime_sources({seg_x0, seg_y0, seg_z0}, {seg_x1, seg_y1, seg_z1}, subsidiary_sources, params.time);
								if (subsidiary_hit.absorbed) {
									throughput = 0.0;
									status |= PixelFlags::HORIZON_ABSORBED;
									break;
								}
								accumulated_r += throughput * static_cast<double>(subsidiary_hit.rim_color[0]);
								accumulated_g += throughput * static_cast<double>(subsidiary_hit.rim_color[1]);
								accumulated_b += throughput * static_cast<double>(subsidiary_hit.rim_color[2]);
								if (subsidiary_hit.disk_hit) {
									accumulated_r += throughput * static_cast<double>(subsidiary_hit.color[0]);
									accumulated_g += throughput * static_cast<double>(subsidiary_hit.color[1]);
									accumulated_b += throughput * static_cast<double>(subsidiary_hit.color[2]);
									status |= PixelFlags::ACCRETION_DISK_HIT;
									throughput *= (1.0 - subsidiary_hit.opacity);
								}
								const std::array<double, 3> seg_orig{seg_x0, seg_y0, seg_z0};
								const std::array<double, 3> seg_dir{seg_dx / seg_len, seg_dy / seg_len, seg_dz / seg_len};
								const auto seg_hit = BodyRaytracer::evaluate_3d_bodies(seg_orig, seg_dir, bodies, params, body_candidates);
								if (seg_hit.atmosphere_limb[3] < 0.9999f) {
									accumulated_r += throughput * static_cast<double>(seg_hit.atmosphere_limb[0]);
									accumulated_g += throughput * static_cast<double>(seg_hit.atmosphere_limb[1]);
									accumulated_b += throughput * static_cast<double>(seg_hit.atmosphere_limb[2]);
									throughput *= static_cast<double>(seg_hit.atmosphere_limb[3]);
								}
								if (seg_hit.dir_refracted && (!seg_hit.hit || seg_hit.t_hit > seg_len + 1e-6)) {
									const auto curr_v = RaytraceCommon::spherical_state_to_cartesian_velocity(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi);
									const double v_speed = std::sqrt(curr_v[0] * curr_v[0] + curr_v[1] * curr_v[1] + curr_v[2] * curr_v[2]);
									if (v_speed > 1e-12) {
										const std::array<double, 3> bent_v{seg_hit.refracted_dir[0] * v_speed, seg_hit.refracted_dir[1] * v_speed, seg_hit.refracted_dir[2] * v_speed};
										RaytraceCommon::cartesian_velocity_to_spherical_state(ray_r, ray_theta, ray_phi, bent_v, ray_pr, ray_ptheta, ray_pphi);
									}
								}
								if (seg_hit.hit && seg_hit.t_hit <= seg_len + 1e-6) {
									accumulated_r += throughput * static_cast<double>(seg_hit.color.r);
									accumulated_g += throughput * static_cast<double>(seg_hit.color.g);
									accumulated_b += throughput * static_cast<double>(seg_hit.color.b);
									status |= PixelFlags::BODY_SURFACE_HIT;
									throughput = 0.0;
									break;
								}
							}
						}

						const double mid_plane = std::numbers::pi_v<double> * 0.5;
						if (has_accretion_disk && primary_disk.enabled > 0.5f && RaytraceCommon::uses_fishbone_moncrief_disk(params)) {
							RaytraceCommon::accumulate_fishbone_moncrief_segment(
								params, primary_disk, m, 0.0, disk_inner, disk_outer,
								RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi), RaytraceCommon::spherical_to_cartesian(ray_r, ray_theta, ray_phi),
								Lz_cons / std::max(std::abs(E_cons), 1e-12),
								accumulated_r, accumulated_g, accumulated_b, throughput, redshift_rec, status
							);
						}
						RaytraceCommon::accumulate_jet_segment(params, RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi), RaytraceCommon::spherical_to_cartesian(ray_r, ray_theta, ray_phi), accumulated_r, accumulated_g, accumulated_b, throughput, status);
						if (has_accretion_disk && !RaytraceCommon::uses_fishbone_moncrief_disk(params) && (prev_theta - mid_plane) * (ray_theta - mid_plane) <= 0.0) {
							const double d_th_span = std::abs(ray_theta - prev_theta);
							const double s_cross = (d_th_span > 1e-12) ? std::clamp(std::abs(prev_theta - mid_plane) / d_th_span, 0.0, 1.0) : 0.5;
							const double r_cross = prev_r + s_cross * (ray_r - prev_r);
							const double phi_cross = prev_phi + s_cross * (ray_phi - prev_phi);

							if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
								const double l_over_e = Lz_cons / std::max(std::abs(E_cons), 1e-12);
								RaytraceCommon::accumulate_thin_disk_crossing(
									params, primary_disk, m, 0.0, disk_inner, disk_outer,
									r_cross, phi_cross, l_over_e, turbulence_aa_factor,
									accumulated_r, accumulated_g, accumulated_b, throughput, redshift_rec, status
								);
							}
						}
					}

					if (has_event_horizon && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && ray_r < 3.0 * rs) {
						throughput = 0.0;
					}

					if (status & PixelFlags::CELESTIAL_HIT || throughput > 0.01) {
						const auto exit_direction = RaytraceCommon::schwarzschild_travel_direction(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, rs);
						bool exit_body_hit = false;
						std::array<double, 3> sky_exit_dir = exit_direction;
						if (bodies_need_curved_path) {
							const auto exit_origin = RaytraceCommon::spherical_to_cartesian(ray_r, ray_theta, ray_phi);
							const auto exit_hit = BodyRaytracer::evaluate_3d_bodies(exit_origin, exit_direction, bodies, params, body_candidates);
							if (exit_hit.atmosphere_limb[3] < 0.9999f) {
								accumulated_r += throughput * static_cast<double>(exit_hit.atmosphere_limb[0]);
								accumulated_g += throughput * static_cast<double>(exit_hit.atmosphere_limb[1]);
								accumulated_b += throughput * static_cast<double>(exit_hit.atmosphere_limb[2]);
								throughput *= static_cast<double>(exit_hit.atmosphere_limb[3]);
							}
							if (exit_hit.dir_refracted) {
								sky_exit_dir = exit_hit.refracted_dir;
							}
							if (exit_hit.hit) {
								accumulated_r += throughput * static_cast<double>(exit_hit.color.r);
								accumulated_g += throughput * static_cast<double>(exit_hit.color.g);
								accumulated_b += throughput * static_cast<double>(exit_hit.color.b);
								status |= PixelFlags::BODY_SURFACE_HIT;
								exit_body_hit = true;
							}
						}
						const std::array<float, 3> sky_rgb = exit_body_hit
							? std::array<float, 3>{0.0f, 0.0f, 0.0f}
							: RaytraceCommon::compute_sky_radiance(sky_exit_dir[0], sky_exit_dir[1], sky_exit_dir[2], params);
						accumulated_r += throughput * static_cast<double>(sky_rgb[0]);
						accumulated_g += throughput * static_cast<double>(sky_rgb[1]);
						accumulated_b += throughput * static_cast<double>(sky_rgb[2]);
					}

					const auto mapped_srgb = ColorTonemapping::apply_tonemapping(
						{accumulated_r, accumulated_g, accumulated_b},
						params.tonemapping_mode,
						params.camera_exposure
					);

					output_framebuffer[pixel_idx] = GpuPixelOutput{
						.r = mapped_srgb[0],
						.g = mapped_srgb[1],
						.b = mapped_srgb[2],
						.a = 1.0f,
						.redshift = static_cast<float>(redshift_rec),
						.affine_parameter = static_cast<float>(iters * 0.05),
						.status_flags = status,
						.iterations_used = iters
					};
				}
			}
		};

		const bool use_tiling = (params.render_flags & RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
		const bool use_per_frame = (params.render_flags & RenderFlags::USE_PER_FRAME_THREADS) != 0U;
		RaytraceCommon::parallel_dispatch_rect(width, height, use_tiling, pool, use_per_frame, cancel_flag, render_rect);
	}

	static void dispatch_fp64_simd(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr,
		std::span<const uint8_t> skip_tile_mask = {}
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const RaytraceCommon::RowWindow rows = RaytraceCommon::resolve_row_window(params);
		const size_t total_pixels = width * rows.count;

		if (output_framebuffer.size() < total_pixels || width == 0 || height == 0) {
			return;
		}

		if ((params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U) {
			RaytraceCommon::fill_bodies_only_sky(params, output_framebuffer, pool, cancel_flag);
			return;
		}

		const uint32_t metric_id = params.metric_type;
		const bool is_wormhole = (metric_id == 8);
		const bool is_warp = (metric_id == 9);
		const bool is_sds_lambda = (metric_id == 6) && (std::abs(params.cosmological_lambda) > 1e-18);
		const bool is_flat = (metric_id == 0) || (!is_wormhole && !is_warp && !is_sds_lambda && metric_id != 7 && metric_id != 10 && metric_id != 11 && metric_id != 12 && params.metric_mass <= 0.0);
		const bool has_accretion_disk = !is_flat && (metric_id == 1 || metric_id == 2 || metric_id == 3 || metric_id == 4 || metric_id == 5);
		const bool has_event_horizon = (!is_wormhole && !is_warp && !is_flat);

		const double m = is_flat ? 0.0 : std::max(params.metric_mass, 1e-4);
		const bool spin_metric = (metric_id == 2U || metric_id == 3U || metric_id == 5U);
		const bool charge_metric = (metric_id == 4U || metric_id == 5U);
		const double a_spin = spin_metric ? std::clamp(params.metric_spin, -0.999 * m, 0.999 * m) : 0.0;
		const double charge_sq = charge_metric ? (params.metric_charge * params.metric_charge) : 0.0;
		const double rs = 2.0 * m;
		const double rh = (std::abs(a_spin) > 1e-12 || charge_sq > 1e-18 * m * m) ? (m + std::sqrt(std::max(m * m - a_spin * a_spin - charge_sq, 0.0))) : rs;
		const double aspect = static_cast<double>(width) / static_cast<double>(height);

		const auto primary_disk = AccretionDiskModel::resolve_primary_profile(params);
		const double isco = (std::abs(a_spin) > 1e-12) ? RaytraceCommon::kerr_isco_radius(m, a_spin) : (6.0 * m);
		const double disk_inner = isco * static_cast<double>(std::max(primary_disk.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(primary_disk.outer_radius_mass_units) * m, disk_inner * 1.05);

		const double fwd_x = params.tetrad_e1[1], fwd_y = params.tetrad_e1[2], fwd_z = params.tetrad_e1[3];
		const double rgt_x = params.tetrad_e2[1], rgt_y = params.tetrad_e2[2], rgt_z = params.tetrad_e2[3];
		const double up_x  = params.tetrad_e3[1], up_y  = params.tetrad_e3[2], up_z  = params.tetrad_e3[3];

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const double effective_space_skip_radius = has_accretion_disk
			? std::max(params.space_skip_radius_scale * m, disk_outer * 1.05)
			: std::max(params.space_skip_radius_scale * m, rh * 2.0);

		const bool lod_active_simd = (params.render_flags & RenderFlags::USE_LOD_SYSTEM) != 0U && params.lod_distance_threshold > 0.0;
		const double r_obs_pre = std::max(params.observer_position[1], std::max(rh * 1.02, 1e-6));
		const uint32_t effective_max_steps_simd = (lod_active_simd && r_obs_pre > params.lod_distance_threshold)
			? std::min(params.max_integration_steps, params.lod_reduced_steps)
			: params.max_integration_steps;

		const double r_obs = r_obs_pre;
		const double theta_obs = std::clamp(params.observer_position[2], 0.001, std::numbers::pi_v<double> - 0.001);
		const double phi_obs = params.observer_position[3];

		const double angular_pixel_size_simd = params.field_of_view_rad / std::max(static_cast<double>(width), 1.0);
		const double bh_angular_diameter_simd = (2.0 * rh) / r_obs;
		const double turbulence_aa_factor_simd = std::clamp(bh_angular_diameter_simd / std::max(angular_pixel_size_simd * 24.0, 1e-9), 0.0, 1.0);

		const double sin_to = std::sin(theta_obs);
		const double cos_to = std::cos(theta_obs);
		const double sin_po = std::sin(phi_obs);
		const double cos_po = std::cos(phi_obs);

		const double er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
		const double eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
		const double eph_x = -sin_po, eph_y = cos_po, eph_z = 0.0;

		const double factor_obs = std::max(1.0 - rs / r_obs, 1e-6);
		const double sqrt_factor_obs = std::sqrt(factor_obs);

		const auto proj_mode = static_cast<Observer::ProjectionMode>(params.projection_mode);
		const double fov_rad = params.field_of_view_rad;

		auto render_simd_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const double v_raw = 1.0 - (static_cast<double>(y) + 0.5) / static_cast<double>(height) * 2.0;
				const double v_norm = (preserve_allsky && aspect > 2.0) ? (v_raw * (2.0 / aspect)) : v_raw;

				for (size_t x = x_start; x < x_end; x += 4) {
					Core::GeodesicBundle4d bundle;
					const size_t lanes = std::min(size_t{4}, x_end - x);

					if (is_flat) {
						for (size_t l = 0; l < lanes; ++l) {
							const size_t cur_x = x + l;
							const double u_base = (static_cast<double>(cur_x) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
							const double u_norm = is_allsky
								? ((preserve_allsky && aspect < 2.0) ? (u_base * aspect * 0.5) : u_base)
								: (u_base * aspect);

							const auto n_local = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
								proj_mode, u_norm, v_norm, fov_rad
							), params.observer_boost);

							const double ray_dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
							const double ray_dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
							const double ray_dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;

							const auto sky_rgb = RaytraceCommon::compute_sky_radiance(ray_dir_x, ray_dir_y, ray_dir_z, params);
							const auto mapped_srgb = ColorTonemapping::apply_tonemapping(
								{static_cast<double>(sky_rgb[0]), static_cast<double>(sky_rgb[1]), static_cast<double>(sky_rgb[2])},
								params.tonemapping_mode,
								params.camera_exposure
							);

							const size_t out_idx = (y - rows.first) * width + cur_x;
							if (out_idx < output_framebuffer.size()) {
								output_framebuffer[out_idx] = GpuPixelOutput{
									.r = mapped_srgb[0],
									.g = mapped_srgb[1],
									.b = mapped_srgb[2],
									.a = 1.0f,
									.redshift = 1.0f,
									.affine_parameter = 0.05f,
									.status_flags = PixelFlags::CELESTIAL_HIT,
									.iterations_used = 1
								};
							}
						}
						continue;
					}

					std::array<double, 4> accum_r{0.0, 0.0, 0.0, 0.0};
					std::array<double, 4> accum_g{0.0, 0.0, 0.0, 0.0};
					std::array<double, 4> accum_b{0.0, 0.0, 0.0, 0.0};
					std::array<double, 4> throughput{1.0, 1.0, 1.0, 1.0};
					std::array<double, 4> redshift_rec{1.0, 1.0, 1.0, 1.0};
					std::array<uint32_t, 4> status{0, 0, 0, 0};
					std::array<uint32_t, 4> iters{0, 0, 0, 0};

					for (size_t l = 0; l < 4; ++l) {
						if (l < lanes) {
							const size_t cur_x = x + l;
							const double u_base = (static_cast<double>(cur_x) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
							const double u_norm = is_allsky
								? ((preserve_allsky && aspect < 2.0) ? (u_base * aspect * 0.5) : u_base)
								: (u_base * aspect);

							const auto n_local = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
								proj_mode, u_norm, v_norm, fov_rad
							), params.observer_boost);

							const double ray_dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
							const double ray_dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
							const double ray_dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;

							const double n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
							const double n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
							const double n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

							bundle.x0[l] = 0.0;
							bundle.x1[l] = r_obs;
							bundle.x2[l] = theta_obs;
							bundle.x3[l] = phi_obs;

							bundle.p0[l] = 1.0 / factor_obs;
							bundle.p1[l] = -n_r;
							bundle.p2[l] = -n_th / (r_obs * sqrt_factor_obs);
							bundle.p3[l] = -n_ph / (r_obs * sin_to * sqrt_factor_obs);

							const double lane_lz = bundle.p3[l] * (r_obs * r_obs * sin_to * sin_to);
							const double lane_eta = (r_obs * r_obs * bundle.p2[l]) * (r_obs * r_obs * bundle.p2[l]) + lane_lz * lane_lz * (cos_to * cos_to) / std::max(sin_to * sin_to, 1e-12);
							const auto lane_phase = Optics::CarterPhaseClassifier<double>::classify(m, 0.0, r_obs, rh, disk_outer, lane_lz, lane_eta, bundle.p1[l] < 0.0);
							if (lane_phase.phase == Optics::GeodesicPhaseClass::CertainAbsorption) {
								status[l] = PixelFlags::HORIZON_ABSORBED;
								throughput[l] = 0.0;
								bundle.active_mask[l] = false;
							} else {
								bundle.active_mask[l] = true;
							}
						} else {
							bundle.x0[l] = 0.0;
							bundle.x1[l] = r_obs;
							bundle.x2[l] = theta_obs;
							bundle.x3[l] = phi_obs;
							bundle.p0[l] = 1.0;
							bundle.p1[l] = 0.0;
							bundle.p2[l] = 0.0;
							bundle.p3[l] = 0.0;
							bundle.active_mask[l] = false;
						}
					}

					const uint32_t step_limit = effective_max_steps_simd;
					for (uint32_t step = 0; step < step_limit && bundle.active_mask.any(); ++step) {
						for (size_t l = 0; l < lanes; ++l) {
							if (bundle.active_mask[l]) {
								iters[l] = step + 1;
								const double delta_k = bundle.x1[l] * bundle.x1[l] - 2.0 * m * bundle.x1[l] + a_spin * a_spin + charge_sq;
								if (has_event_horizon && (bundle.x1[l] <= rh * 1.0001 || delta_k <= 0.0)) {
									status[l] |= PixelFlags::HORIZON_ABSORBED;
									throughput[l] = 0.0;
									bundle.active_mask[l] = false;
								} else if (bundle.x1[l] >= params.escape_radius) {
									status[l] |= PixelFlags::CELESTIAL_HIT;
									bundle.active_mask[l] = false;
								}
							}
						}

						if (!bundle.active_mask.any()) break;

						if (space_skip_enabled) {
							for (size_t l = 0; l < lanes; ++l) {
								if (bundle.active_mask[l] && bundle.x1[l] > effective_space_skip_radius) {
									static_cast<void>(RaytraceCommon::attempt_analytic_space_skip(bundle.x1[l], bundle.x2[l], bundle.x3[l], bundle.p1[l], bundle.p2[l], bundle.p3[l], effective_space_skip_radius, params.escape_radius, m));
								}
							}
						}

						for (size_t l = 0; l < 4; ++l) {
							if (bundle.active_mask[l]) {
								const double r_scale = std::max(bundle.x1[l] - rh, 0.02 * m);
								const double smooth_dt = params.step_size_factor * std::sqrt(bundle.x1[l] * r_scale);
								const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((bundle.x1[l] - 20.0 * rh) / std::max(80.0 * rh, 1e-9), 0.0, 1.0);
								bundle.step_size[l] = -std::clamp(smooth_dt * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale);
							} else {
								bundle.step_size[l] = -0.01;
							}
						}

						std::array<double, 4> prev_r{bundle.x1[0], bundle.x1[1], bundle.x1[2], bundle.x1[3]};
						std::array<double, 4> prev_th{bundle.x2[0], bundle.x2[1], bundle.x2[2], bundle.x2[3]};
						std::array<double, 4> prev_phi{bundle.x3[0], bundle.x3[1], bundle.x3[2], bundle.x3[3]};

						bundle.step_schwarzschild_null(m, params.escape_radius, 1.0, 1.0);

						for (size_t l = 0; l < lanes; ++l) {
							if (bundle.horizon_mask[l]) {
								status[l] |= PixelFlags::HORIZON_ABSORBED;
								throughput[l] = 0.0;
							}
							if (bundle.celestial_mask[l]) {
								status[l] |= PixelFlags::CELESTIAL_HIT;
							}
						}

						const double mid_plane = std::numbers::pi_v<double> * 0.5;
						for (size_t l = 0; l < lanes; ++l) {
							if (has_accretion_disk && throughput[l] > 0.01 && ((prev_th[l] - mid_plane) * (bundle.x2[l] - mid_plane) <= 0.0)) {
								const double d_th_span = std::abs(bundle.x2[l] - prev_th[l]);
								const double s_cross = (d_th_span > 1e-12) ? std::clamp(std::abs(prev_th[l] - mid_plane) / d_th_span, 0.0, 1.0) : 0.5;
								const double r_cross = prev_r[l] + s_cross * (bundle.x1[l] - prev_r[l]);
								const double phi_cross = prev_phi[l] + s_cross * (bundle.x3[l] - prev_phi[l]);

								if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
									status[l] |= PixelFlags::ACCRETION_DISK_HIT;

									const double sin_cross = std::sin(bundle.x2[l]);
									const double l_over_e = bundle.p3[l] * (bundle.x1[l] * bundle.x1[l] * std::max(sin_cross * sin_cross, 1e-6));
									const double g_doppler = AccretionDiskModel::redshift_at(m, 0.0, r_cross, l_over_e);
									redshift_rec[l] = g_doppler;

									const auto shaded = AccretionDiskModel::shade(primary_disk, DiskSurfacePoint{
										.mass = m, .spin = 0.0, .inner_radius = disk_inner, .outer_radius = disk_outer,
										.radius = r_cross, .azimuth = phi_cross, .redshift = g_doppler,
										.time = params.time, .detail_scale = turbulence_aa_factor_simd
									});
									const auto& disk_rgb = shaded.radiance;
									const double alpha_opacity = shaded.opacity;

									accum_r[l] += throughput[l] * static_cast<double>(disk_rgb[0]);
									accum_g[l] += throughput[l] * static_cast<double>(disk_rgb[1]);
									accum_b[l] += throughput[l] * static_cast<double>(disk_rgb[2]);
									throughput[l] *= (1.0 - alpha_opacity);
								}
							}
						}
					}

					for (size_t l = 0; l < lanes; ++l) {
						if (has_event_horizon && (status[l] & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && bundle.x1[l] < 3.0 * rs) {
							throughput[l] = 0.0;
						}
						if (status[l] & PixelFlags::CELESTIAL_HIT || throughput[l] > 0.01) {
							const auto exit_direction = RaytraceCommon::schwarzschild_travel_direction(bundle.x1[l], bundle.x2[l], bundle.x3[l], bundle.p1[l], bundle.p2[l], bundle.p3[l], rs);
							const double dir_x = exit_direction[0];
							const double dir_y = exit_direction[1];
							const double dir_z = exit_direction[2];

							const auto sky_rgb = RaytraceCommon::compute_sky_radiance(dir_x, dir_y, dir_z, params);
							accum_r[l] += throughput[l] * static_cast<double>(sky_rgb[0]);
							accum_g[l] += throughput[l] * static_cast<double>(sky_rgb[1]);
							accum_b[l] += throughput[l] * static_cast<double>(sky_rgb[2]);
						}

						const auto mapped_srgb = ColorTonemapping::apply_tonemapping(
							{accum_r[l], accum_g[l], accum_b[l]},
							params.tonemapping_mode,
							params.camera_exposure
						);

						const size_t out_idx = (y - rows.first) * width + (x + l);
						if (out_idx < output_framebuffer.size()) {
							output_framebuffer[out_idx] = GpuPixelOutput{
								.r = mapped_srgb[0],
								.g = mapped_srgb[1],
								.b = mapped_srgb[2],
								.a = 1.0f,
								.redshift = static_cast<float>(redshift_rec[l]),
								.affine_parameter = static_cast<float>(iters[l] * 0.05),
								.status_flags = status[l],
								.iterations_used = iters[l]
							};
						}
					}
				}
			}
		};

		const bool adaptive_prepass_enabled = (params.render_flags & RenderFlags::ADAPTIVE_TILE_PREPASS) != 0U;

		auto compute_tile_ray_direction = [&](size_t px, size_t py) noexcept -> std::array<double, 3> {
			const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
			const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
			const double v_raw = 1.0 - (static_cast<double>(py) + 0.5) / static_cast<double>(height) * 2.0;
			const double v_norm = (preserve_allsky && aspect > 2.0) ? (v_raw * (2.0 / aspect)) : v_raw;
			const double u_base = (static_cast<double>(px) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
			const double u_norm = is_allsky
				? ((preserve_allsky && aspect < 2.0) ? (u_base * aspect * 0.5) : u_base)
				: (u_base * aspect);
			const auto n_local = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(proj_mode, u_norm, v_norm, fov_rad), params.observer_boost);
			return {
				n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x,
				n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y,
				n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z
			};
		};

		auto tile_is_pure_far_field_sky = [&](size_t x0, size_t x1, size_t y0, size_t y1) noexcept -> bool {
			if (!adaptive_prepass_enabled || has_accretion_disk || r_obs < 160.0 * rh) {
				return false;
			}
			const size_t mid_x = (x0 + x1) / 2;
			const size_t mid_y = (y0 + y1) / 2;
			const std::array<std::pair<size_t, size_t>, 5> sample_pts{{{x0, y0}, {x1 - 1, y0}, {x0, y1 - 1}, {x1 - 1, y1 - 1}, {mid_x, mid_y}}};
			for (const auto& pt : sample_pts) {
				const auto dir = compute_tile_ray_direction(pt.first, pt.second);
				const double radial_component = dir[0] * er_x + dir[1] * er_y + dir[2] * er_z;
				const double lateral_a = dir[0] * eth_x + dir[1] * eth_y + dir[2] * eth_z;
				const double lateral_b = dir[0] * eph_x + dir[1] * eph_y + dir[2] * eph_z;
				const double impact_parameter = r_obs * std::sqrt(std::max(lateral_a * lateral_a + lateral_b * lateral_b, 1e-30));
				if (radial_component > -0.05 || impact_parameter < 150.0 * rh) {
					return false;
				}
			}
			return true;
		};

		auto fill_tile_with_analytic_sky = [&](size_t x0, size_t x1, size_t y0, size_t y1) noexcept {
			const double obs_x = r_obs * sin_to * cos_po;
			const double obs_y = r_obs * sin_to * sin_po;
			const double obs_z = r_obs * cos_to;
			for (size_t y = y0; y < y1; ++y) {
				if (y < rows.first || y >= rows.last) continue;
				for (size_t x = x0; x < x1; ++x) {
					const size_t idx = (y - rows.first) * width + x;
					if (idx >= output_framebuffer.size()) continue;
					const auto dir = compute_tile_ray_direction(x, y);
					std::array<double, 3> deflected_dir = dir;
					if (m > 1e-6) {
						const double proj = obs_x * dir[0] + obs_y * dir[1] + obs_z * dir[2];
						const double bx = obs_x - proj * dir[0];
						const double by = obs_y - proj * dir[1];
						const double bz = obs_z - proj * dir[2];
						const double b_sq = bx * bx + by * by + bz * bz;
						if (b_sq > 1e-12) {
							const double b_len = std::sqrt(b_sq);
							const double alpha = (4.0 * m / b_len) * (1.0 + (15.0 * std::numbers::pi / 16.0) * (m / b_len));
							const double cos_a = std::cos(alpha);
							const double sin_a = std::sin(alpha);
							const double inv_b = 1.0 / b_len;
							const double b_hat_x = bx * inv_b;
							const double b_hat_y = by * inv_b;
							const double b_hat_z = bz * inv_b;
							deflected_dir[0] = dir[0] * cos_a - b_hat_x * sin_a;
							deflected_dir[1] = dir[1] * cos_a - b_hat_y * sin_a;
							deflected_dir[2] = dir[2] * cos_a - b_hat_z * sin_a;
							const double norm = std::sqrt(deflected_dir[0] * deflected_dir[0] + deflected_dir[1] * deflected_dir[1] + deflected_dir[2] * deflected_dir[2]);
							if (norm > 1e-12) {
								deflected_dir[0] /= norm;
								deflected_dir[1] /= norm;
								deflected_dir[2] /= norm;
							}
						}
					}
					const auto sky_rgb = RaytraceCommon::compute_sky_radiance(deflected_dir[0], deflected_dir[1], deflected_dir[2], params);
					const auto mapped_srgb = ColorTonemapping::apply_tonemapping({sky_rgb[0], sky_rgb[1], sky_rgb[2]}, params.tonemapping_mode, params.camera_exposure);
					output_framebuffer[idx] = GpuPixelOutput{
						.r = mapped_srgb[0],
						.g = mapped_srgb[1],
						.b = mapped_srgb[2],
						.a = 1.0f,
						.redshift = 1.0f,
						.affine_parameter = 0.0f,
						.status_flags = PixelFlags::CELESTIAL_HIT,
						.iterations_used = 1
					};
				}
			}
		};

		const bool use_tiling = (params.render_flags & RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
		const bool use_per_frame = (params.render_flags & RenderFlags::USE_PER_FRAME_THREADS) != 0U;
		RaytraceCommon::parallel_dispatch_work(
			width, height, use_tiling, pool, use_per_frame, cancel_flag,
			render_simd_rect,
			[&](size_t t, size_t tx, size_t tile_x_end, size_t ty, size_t tile_y_end) noexcept {
				if (!skip_tile_mask.empty() && t < skip_tile_mask.size() && skip_tile_mask[t] != 0U) {
					return;
				}
				if (tile_is_pure_far_field_sky(tx, tile_x_end, ty, tile_y_end)) {
					const auto skip_t0 = std::chrono::steady_clock::now();
					fill_tile_with_analytic_sky(tx, tile_x_end, ty, tile_y_end);
					if (stage_stats != nullptr) {
						const auto skip_t1 = std::chrono::steady_clock::now();
						stage_stats->tile_prepass_skip_ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(skip_t1 - skip_t0).count(), std::memory_order_relaxed);
						stage_stats->tile_prepass_skip_count.fetch_add(1, std::memory_order_relaxed);
					}
					return;
				}
				const auto trace_t0 = std::chrono::steady_clock::now();
				render_simd_rect(tx, tile_x_end, ty, tile_y_end);
				if (stage_stats != nullptr) {
					const auto trace_t1 = std::chrono::steady_clock::now();
					stage_stats->full_trace_ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(trace_t1 - trace_t0).count(), std::memory_order_relaxed);
					stage_stats->full_trace_tile_count.fetch_add(1, std::memory_order_relaxed);
				}
			}
		);
	}

	static void dispatch_fp32_scalar(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies = {},
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		std::span<const uint8_t> body_tile_mask = {},
		std::span<const uint32_t> tile_offsets = {},
		std::span<const uint32_t> tile_counts = {},
		std::span<const uint32_t> candidate_pool = {}
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const RaytraceCommon::RowWindow rows = RaytraceCommon::resolve_row_window(params);
		const size_t total_pixels = width * rows.count;

		if (output_framebuffer.size() < total_pixels || width == 0 || height == 0) {
			return;
		}

		double min_body_r_d = 1e30;
		double max_body_r_d = -1e30;
		RaytraceCommon::compute_body_radial_bounds(bodies, false, min_body_r_d, max_body_r_d);
		const float min_body_r = static_cast<float>(min_body_r_d);
		const float max_body_r = static_cast<float>(max_body_r_d);

		const uint32_t metric_id = params.metric_type;
		const bool is_wormhole = (metric_id == 8);
		const bool is_warp = (metric_id == 9);
		const bool is_sds_lambda = (metric_id == 6) && (std::abs(params.cosmological_lambda) > 1e-18);
		const bool is_flat = (metric_id == 0) || (!is_wormhole && !is_warp && !is_sds_lambda && metric_id != 7 && metric_id != 10 && metric_id != 11 && metric_id != 12 && params.metric_mass <= 0.0);
		const bool has_accretion_disk = !is_flat && (metric_id == 1 || metric_id == 2 || metric_id == 3 || metric_id == 4 || metric_id == 5);
		const bool has_event_horizon = (!is_wormhole && !is_warp && !is_flat);

		const float m = is_flat ? 0.0f : static_cast<float>(std::max(params.metric_mass, 1e-4));
		const bool spin_metric = (metric_id == 2U || metric_id == 3U || metric_id == 5U);
		const bool charge_metric = (metric_id == 4U || metric_id == 5U);
		const float a_spin = spin_metric ? static_cast<float>(std::clamp(params.metric_spin, -0.999 * static_cast<double>(m), 0.999 * static_cast<double>(m))) : 0.0f;
		const float charge_f = charge_metric ? static_cast<float>(params.metric_charge) : 0.0f;
		const float charge_sq = charge_f * charge_f;
		const float rs = 2.0f * m;
		const float rh = (std::abs(a_spin) > 1e-6f || charge_sq > 1e-12f * m * m) ? (m + std::sqrt(std::max(m * m - a_spin * a_spin - charge_sq, 0.0f))) : rs;
		const float aspect = static_cast<float>(width) / static_cast<float>(height);

		const float isco = (std::abs(a_spin) > 1e-6f) ? static_cast<float>(RaytraceCommon::kerr_isco_radius(static_cast<double>(m), static_cast<double>(a_spin))) : (6.0f * m);
		const auto primary_disk = AccretionDiskModel::resolve_primary_profile(params);
		const float disk_inner = isco * std::max(primary_disk.inner_radius_scale, 1.0f);
		const float disk_outer = std::max(primary_disk.outer_radius_mass_units * m, disk_inner * 1.05f);

		const float fwd_x = static_cast<float>(params.tetrad_e1[1]), fwd_y = static_cast<float>(params.tetrad_e1[2]), fwd_z = static_cast<float>(params.tetrad_e1[3]);
		const float rgt_x = static_cast<float>(params.tetrad_e2[1]), rgt_y = static_cast<float>(params.tetrad_e2[2]), rgt_z = static_cast<float>(params.tetrad_e2[3]);
		const float up_x  = static_cast<float>(params.tetrad_e3[1]), up_y  = static_cast<float>(params.tetrad_e3[2]), up_z  = static_cast<float>(params.tetrad_e3[3]);

		const float pi_f = std::numbers::pi_v<float>;

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const float effective_space_skip_radius = has_accretion_disk
			? std::max(static_cast<float>(params.space_skip_radius_scale) * m, disk_outer * 1.05f)
			: std::max(static_cast<float>(params.space_skip_radius_scale) * m, rh * 2.0f);

		const bool use_exact_metric_path = requires_exact_metric_path(params);
		const bool lod_active = (params.render_flags & RenderFlags::USE_LOD_SYSTEM) != 0U && params.lod_distance_threshold > 0.0;
		const double r_obs_frame = std::max(params.observer_position[1], std::max(static_cast<double>(rh) * 1.02, 1e-6));
		const uint32_t effective_max_steps = (lod_active && r_obs_frame > params.lod_distance_threshold)
			? std::min(params.max_integration_steps, params.lod_reduced_steps)
			: params.max_integration_steps;

		const double angular_pixel_size_d = params.field_of_view_rad / std::max(static_cast<double>(width), 1.0);
		const double bh_angular_diameter_d = (2.0 * static_cast<double>(rh)) / r_obs_frame;
		const float turbulence_aa_factor = static_cast<float>(std::clamp(bh_angular_diameter_d / std::max(angular_pixel_size_d * 24.0, 1e-9), 0.0, 1.0));

		auto render_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (params.projection_mode == 3 || params.projection_mode == 7);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const float v_raw = 1.0f - (static_cast<float>(y) + 0.5f) / static_cast<float>(height) * 2.0f;
				const float v_norm = (preserve_allsky && aspect > 2.0f) ? (v_raw * (2.0f / aspect)) : v_raw;
				for (size_t x = x_start; x < x_end; ++x) {
					const size_t pixel_idx = (y - rows.first) * width + x;
					if (pixel_idx >= output_framebuffer.size()) continue;
					if (!body_tile_mask.empty()) {
						const size_t mask_tiles_x = (width + 31) / 32;
						if (body_tile_mask[(y / 32) * mask_tiles_x + (x / 32)] == 0U) continue;
					}
					const float u_base = (static_cast<float>(x) + 0.5f) / static_cast<float>(width) * 2.0f - 1.0f;
					const float u_coord = is_allsky
						? ((preserve_allsky && aspect < 2.0f) ? (u_base * aspect * 0.5f) : u_base)
						: (u_base * aspect);
					const auto n_local_d = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
						static_cast<Observer::ProjectionMode>(params.projection_mode),
						static_cast<double>(u_coord), static_cast<double>(v_norm), params.field_of_view_rad
					), params.observer_boost);
					const std::array<float, 3> n_local{
						static_cast<float>(n_local_d[0]),
						static_cast<float>(n_local_d[1]),
						static_cast<float>(n_local_d[2])
					};

					const float ray_dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
					const float ray_dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
					const float ray_dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;

					const std::span<const uint32_t> body_candidates_f32 = RaytraceCommon::tile_body_candidates(width, x, y, tile_offsets, tile_counts, candidate_pool);

					const bool bodies_only_mode_active_f32 = (params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U;
					const bool bodies_need_curved_path_f32 = has_event_horizon
						&& !bodies_only_mode_active_f32
						&& ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U)
						&& !bodies.empty();

					if (((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && !bodies.empty() && !bodies_need_curved_path_f32) {
						const std::array<double, 3> ray_orig{
							params.observer_position[1] * std::sin(params.observer_position[2]) * std::cos(params.observer_position[3]),
							params.observer_position[1] * std::sin(params.observer_position[2]) * std::sin(params.observer_position[3]),
							params.observer_position[1] * std::cos(params.observer_position[2])
						};
						const std::array<double, 3> ray_direction{static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z)};
						const auto body_hit = BodyRaytracer::evaluate_3d_bodies(ray_orig, ray_direction, bodies, params, body_candidates_f32);
						if (body_hit.hit && (!has_event_horizon || !BodyRaytracer::ray_occluded_by_horizon(ray_orig, ray_direction, static_cast<double>(rh), body_hit.t_hit))) {
							output_framebuffer[pixel_idx] = body_hit.color;
							continue;
						}
						if (bodies_only_mode_active_f32 || !has_event_horizon) {
							const auto& sky_dir_ref = body_hit.dir_refracted ? body_hit.refracted_dir : ray_direction;
							const auto sky_rgb = RaytraceCommon::compute_sky_radiance(sky_dir_ref[0], sky_dir_ref[1], sky_dir_ref[2], params);
							const double r_l = static_cast<double>(body_hit.atmosphere_limb[0]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[0]);
							const double g_l = static_cast<double>(body_hit.atmosphere_limb[1]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[1]);
							const double b_l = static_cast<double>(body_hit.atmosphere_limb[2]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[2]);
							const auto mapped = ColorTonemapping::apply_tonemapping({r_l, g_l, b_l}, params.tonemapping_mode, params.camera_exposure);
							output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
							continue;
						}
					} else if (bodies_only_mode_active_f32) {
						const auto sky_rgb = RaytraceCommon::compute_sky_radiance(static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z), params);
						const auto mapped = ColorTonemapping::apply_tonemapping({sky_rgb[0], sky_rgb[1], sky_rgb[2]}, params.tonemapping_mode, params.camera_exposure);
						output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
						continue;
					}

					const float r_obs = std::max(static_cast<float>(params.observer_position[1]), std::max(rh * 1.02f, 1e-6f));
					const float theta_obs = std::clamp(static_cast<float>(params.observer_position[2]), 0.001f, pi_f - 0.001f);
					const float phi_obs = static_cast<float>(params.observer_position[3]);

					const float sin_to = std::sin(theta_obs);
					const float cos_to = std::cos(theta_obs);
					const float sin_po = std::sin(phi_obs);
					const float cos_po = std::cos(phi_obs);

					const float er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
					const float eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
					const float eph_x = -sin_po, eph_y = cos_po, eph_z = 0.0f;

					const float n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
					const float n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
					const float n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

					if (use_exact_metric_path) {
						output_framebuffer[pixel_idx] = ExactGeodesicTracer::trace_exact_photon_dispatch(
							params.metric_type, static_cast<double>(m), static_cast<double>(a_spin), params.metric_charge,
							static_cast<double>(n_r), static_cast<double>(n_th), static_cast<double>(n_ph),
							static_cast<double>(r_obs), static_cast<double>(theta_obs), static_cast<double>(phi_obs),
							static_cast<double>(rs), params.escape_radius, effective_max_steps,
							has_accretion_disk, static_cast<double>(turbulence_aa_factor), primary_disk, params,
							bodies_need_curved_path_f32 ? bodies : std::span<const GpuBodyData>{}, body_candidates_f32
						);
						continue;
					}

					const float factor_obs = std::max(1.0f - rs / r_obs, 1e-4f);
					const float sqrt_factor_obs = std::sqrt(factor_obs);

					const float p_r_init = -n_r;
					const float p_theta_init = -n_th / (r_obs * sqrt_factor_obs);
					const float p_phi_init = -n_ph / (r_obs * sin_to * sqrt_factor_obs);

					float ray_r = r_obs;
					float ray_theta = theta_obs;
					float ray_phi = phi_obs;

					float ray_pr = p_r_init;
					float ray_ptheta = p_theta_init;
					float ray_pphi = p_phi_init;

					const float E_cons = 1.0f;
					const float Lz_cons = p_phi_init * (r_obs * r_obs * sin_to * sin_to);

					float accumulated_r = 0.0f;
					float accumulated_g = 0.0f;
					float accumulated_b = 0.0f;
					float throughput = 1.0f;
					float redshift_rec = 1.0f;

					uint32_t status = 0;
					uint32_t iters = 0;

					for (uint32_t step = 0; step < effective_max_steps && throughput > 0.01f; ++step) {
						iters = step + 1;

						const float delta_kerr_f = ray_r * ray_r - 2.0f * m * ray_r + a_spin * a_spin + charge_sq;
						if (has_event_horizon && (ray_r <= rh * 1.0001f || delta_kerr_f <= 0.0f)) {
							status = PixelFlags::HORIZON_ABSORBED;
							throughput = 0.0f;
							break;
						}

						if (ray_r >= static_cast<float>(params.escape_radius)) {
							status = PixelFlags::CELESTIAL_HIT;
							break;
						}

						if (space_skip_enabled && ray_r > effective_space_skip_radius) {
							const std::array<double, 3> skip_origin_f32{
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::cos(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::sin(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::cos(static_cast<double>(ray_theta))
							};
							if (RaytraceCommon::attempt_analytic_space_skip(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, effective_space_skip_radius, static_cast<float>(params.escape_radius), m)) {
								if (bodies_need_curved_path_f32) {
									const std::array<double, 3> skip_end_f32{
										static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::cos(static_cast<double>(ray_phi)),
										static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::sin(static_cast<double>(ray_phi)),
										static_cast<double>(ray_r) * std::cos(static_cast<double>(ray_theta))
									};
									const auto skip_hit_f32 = BodyRaytracer::evaluate_3d_body_segment(skip_origin_f32, skip_end_f32, bodies, params, body_candidates_f32);
									if (skip_hit_f32.hit) {
										accumulated_r += throughput * skip_hit_f32.color.r;
										accumulated_g += throughput * skip_hit_f32.color.g;
										accumulated_b += throughput * skip_hit_f32.color.b;
										status |= PixelFlags::BODY_SURFACE_HIT;
										throughput = 0.0f;
										break;
									}
								}
								continue;
							}
						}

						const float r_scale = std::max(ray_r - rh, 0.02f * m);
						const float smooth_dt = static_cast<float>(params.step_size_factor) * std::sqrt(ray_r * r_scale);
						const float far_field_factor = 1.0f + (static_cast<float>(params.far_field_step_scale) - 1.0f) * std::clamp((ray_r - 20.0f * rh) / std::max(80.0f * rh, 1e-6f), 0.0f, 1.0f);
						const float dt = -std::clamp(smooth_dt * far_field_factor, static_cast<float>(params.min_step_size), static_cast<float>(params.max_step_size) * static_cast<float>(params.far_field_step_scale));

						const float prev_r = ray_r;
						const float prev_theta = ray_theta;
						const float prev_phi = ray_phi;
						const std::array<double, 3> segment_from_f32{
							static_cast<double>(prev_r) * std::sin(static_cast<double>(prev_theta)) * std::cos(static_cast<double>(prev_phi)),
							static_cast<double>(prev_r) * std::sin(static_cast<double>(prev_theta)) * std::sin(static_cast<double>(prev_phi)),
							static_cast<double>(prev_r) * std::cos(static_cast<double>(prev_theta))
						};

						Core::SphericalNullState<float> photon_state{ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi};
						Core::step_schwarzschild_null_rk4<float>(photon_state, dt, rs);
						ray_r = photon_state.r;
						ray_theta = photon_state.theta;
						ray_phi = photon_state.phi;
						ray_pr = photon_state.dr;
						ray_ptheta = photon_state.dtheta;
						ray_pphi = photon_state.dphi;

						bool body_segment_hit_f32 = false;
						Render::GpuPixelOutput body_segment_color_f32{};
						const bool inside_body_shell_f32 = (ray_r >= min_body_r && ray_r <= max_body_r);
						if (bodies_need_curved_path_f32 && inside_body_shell_f32) {
							const std::array<double, 3> segment_to_f32{
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::cos(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::sin(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::cos(static_cast<double>(ray_theta))
							};
							const auto seg_hit_f32 = BodyRaytracer::evaluate_3d_body_segment(segment_from_f32, segment_to_f32, bodies, params, body_candidates_f32);
							if (seg_hit_f32.atmosphere_limb[3] < 0.9999f) {
								accumulated_r += throughput * seg_hit_f32.atmosphere_limb[0];
								accumulated_g += throughput * seg_hit_f32.atmosphere_limb[1];
								accumulated_b += throughput * seg_hit_f32.atmosphere_limb[2];
								throughput *= seg_hit_f32.atmosphere_limb[3];
							}
							if (seg_hit_f32.dir_refracted && !seg_hit_f32.hit) {
								const auto curr_v = RaytraceCommon::spherical_state_to_cartesian_velocity(
									static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi),
									static_cast<double>(ray_pr), static_cast<double>(ray_ptheta), static_cast<double>(ray_pphi)
								);
								const double v_speed = std::sqrt(curr_v[0] * curr_v[0] + curr_v[1] * curr_v[1] + curr_v[2] * curr_v[2]);
								if (v_speed > 1e-12) {
									const std::array<double, 3> bent_v{seg_hit_f32.refracted_dir[0] * v_speed, seg_hit_f32.refracted_dir[1] * v_speed, seg_hit_f32.refracted_dir[2] * v_speed};
									double new_pr = 0.0, new_pth = 0.0, new_pph = 0.0;
									RaytraceCommon::cartesian_velocity_to_spherical_state(static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi), bent_v, new_pr, new_pth, new_pph);
									ray_pr = static_cast<float>(new_pr);
									ray_ptheta = static_cast<float>(new_pth);
									ray_pphi = static_cast<float>(new_pph);
								}
							}
							if (seg_hit_f32.hit) {
								body_segment_hit_f32 = true;
								body_segment_color_f32 = seg_hit_f32.color;
							}
						}

						const float mid_plane = pi_f * 0.5f;
						if (has_accretion_disk && (prev_theta - mid_plane) * (ray_theta - mid_plane) <= 0.0f) {
							const float d_th_span = std::abs(ray_theta - prev_theta);
							const float s_cross = (d_th_span > 1e-6f) ? std::clamp(std::abs(prev_theta - mid_plane) / d_th_span, 0.0f, 1.0f) : 0.5f;
							const float r_cross = prev_r + s_cross * (ray_r - prev_r);
							const float phi_cross = prev_phi + s_cross * (ray_phi - prev_phi);

							if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
								status |= PixelFlags::ACCRETION_DISK_HIT;

								const double l_over_e = static_cast<double>(Lz_cons) / std::max(std::abs(static_cast<double>(E_cons)), 1e-12);
								const double g_doppler = AccretionDiskModel::redshift_at(static_cast<double>(m), 0.0, static_cast<double>(r_cross), l_over_e);
								redshift_rec = static_cast<float>(g_doppler);

								const auto shaded = AccretionDiskModel::shade(primary_disk, DiskSurfacePoint{
									.mass = static_cast<double>(m), .spin = 0.0, .inner_radius = static_cast<double>(disk_inner), .outer_radius = static_cast<double>(disk_outer),
									.radius = static_cast<double>(r_cross), .azimuth = static_cast<double>(phi_cross), .redshift = g_doppler,
									.time = params.time, .detail_scale = static_cast<double>(turbulence_aa_factor)
								});
								const auto& disk_rgb = shaded.radiance;
								const float alpha_opacity = static_cast<float>(shaded.opacity);

								accumulated_r += throughput * disk_rgb[0];
								accumulated_g += throughput * disk_rgb[1];
								accumulated_b += throughput * disk_rgb[2];
								throughput *= (1.0f - alpha_opacity);
							}
						}

						if (body_segment_hit_f32 && throughput > 0.01f) {
							accumulated_r += throughput * body_segment_color_f32.r;
							accumulated_g += throughput * body_segment_color_f32.g;
							accumulated_b += throughput * body_segment_color_f32.b;
							status |= PixelFlags::BODY_SURFACE_HIT;
							throughput = 0.0f;
							break;
						}
					}

					if (has_event_horizon && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && ray_r < 3.0f * rs) {
						throughput = 0.0f;
					}

					if (status & PixelFlags::CELESTIAL_HIT || throughput > 0.01f) {
						const auto exit_direction_f32 = RaytraceCommon::schwarzschild_travel_direction(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, rs);

						bool exit_body_hit_f32 = false;
						std::array<double, 3> sky_exit_dir_f32{
							static_cast<double>(exit_direction_f32[0]), static_cast<double>(exit_direction_f32[1]), static_cast<double>(exit_direction_f32[2])
						};
						if (bodies_need_curved_path_f32) {
							const std::array<double, 3> exit_origin_f32{
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::cos(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::sin(static_cast<double>(ray_theta)) * std::sin(static_cast<double>(ray_phi)),
								static_cast<double>(ray_r) * std::cos(static_cast<double>(ray_theta))
							};
							const auto exit_hit_f32 = BodyRaytracer::evaluate_3d_bodies(exit_origin_f32, sky_exit_dir_f32, bodies, params, body_candidates_f32);
							if (exit_hit_f32.atmosphere_limb[3] < 0.9999f) {
								accumulated_r += throughput * exit_hit_f32.atmosphere_limb[0];
								accumulated_g += throughput * exit_hit_f32.atmosphere_limb[1];
								accumulated_b += throughput * exit_hit_f32.atmosphere_limb[2];
								throughput *= exit_hit_f32.atmosphere_limb[3];
							}
							if (exit_hit_f32.dir_refracted) {
								sky_exit_dir_f32 = exit_hit_f32.refracted_dir;
							}
							if (exit_hit_f32.hit) {
								accumulated_r += throughput * exit_hit_f32.color.r;
								accumulated_g += throughput * exit_hit_f32.color.g;
								accumulated_b += throughput * exit_hit_f32.color.b;
								status |= PixelFlags::BODY_SURFACE_HIT;
								exit_body_hit_f32 = true;
							}
						}

						if (!exit_body_hit_f32) {
							const auto sky_rgb = RaytraceCommon::compute_sky_radiance(sky_exit_dir_f32[0], sky_exit_dir_f32[1], sky_exit_dir_f32[2], params);
							accumulated_r += throughput * sky_rgb[0];
							accumulated_g += throughput * sky_rgb[1];
							accumulated_b += throughput * sky_rgb[2];
						}
					}

					const auto mapped_srgb = ColorTonemapping::apply_tonemapping(
						{static_cast<double>(accumulated_r), static_cast<double>(accumulated_g), static_cast<double>(accumulated_b)},
						params.tonemapping_mode,
						params.camera_exposure
					);

					output_framebuffer[pixel_idx] = GpuPixelOutput{
						.r = mapped_srgb[0],
						.g = mapped_srgb[1],
						.b = mapped_srgb[2],
						.a = 1.0f,
						.redshift = redshift_rec,
						.affine_parameter = static_cast<float>(iters) * 0.05f,
						.status_flags = status,
						.iterations_used = iters
					};
				}
			}
		};

		const bool use_tiling = (params.render_flags & RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
		const bool use_per_frame = (params.render_flags & RenderFlags::USE_PER_FRAME_THREADS) != 0U;
		RaytraceCommon::parallel_dispatch_rect(width, height, use_tiling, pool, use_per_frame, cancel_flag, render_rect);
	}

	static void dispatch_fp32_simd(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		std::span<const uint8_t> skip_tile_mask = {}
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const RaytraceCommon::RowWindow rows = RaytraceCommon::resolve_row_window(params);
		const size_t total_pixels = width * rows.count;

		if (output_framebuffer.size() < total_pixels || width == 0 || height == 0) {
			return;
		}

		if ((params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U) {
			RaytraceCommon::fill_bodies_only_sky(params, output_framebuffer, pool, cancel_flag);
			return;
		}

		const uint32_t metric_id = params.metric_type;
		const bool is_wormhole = (metric_id == 8);
		const bool is_warp = (metric_id == 9);
		const bool is_sds_lambda = (metric_id == 6) && (std::abs(params.cosmological_lambda) > 1e-18);
		const bool is_flat = (metric_id == 0) || (!is_wormhole && !is_warp && !is_sds_lambda && metric_id != 7 && metric_id != 10 && metric_id != 11 && metric_id != 12 && params.metric_mass <= 0.0);
		const bool has_accretion_disk = !is_flat && (metric_id == 1 || metric_id == 2 || metric_id == 3 || metric_id == 4 || metric_id == 5);
		const bool has_event_horizon = (!is_wormhole && !is_warp && !is_flat);

		const float m = is_flat ? 0.0f : static_cast<float>(std::max(params.metric_mass, 1e-4));
		const bool spin_metric = (metric_id == 2U || metric_id == 3U || metric_id == 5U);
		const bool charge_metric = (metric_id == 4U || metric_id == 5U);
		const float a_spin = spin_metric ? static_cast<float>(std::clamp(params.metric_spin, -0.999 * static_cast<double>(m), 0.999 * static_cast<double>(m))) : 0.0f;
		const float charge_f = charge_metric ? static_cast<float>(params.metric_charge) : 0.0f;
		const float charge_sq = charge_f * charge_f;
		const float rs = 2.0f * m;
		const float rh = (std::abs(a_spin) > 1e-6f || charge_sq > 1e-12f * m * m) ? (m + std::sqrt(std::max(m * m - a_spin * a_spin - charge_sq, 0.0f))) : rs;
		const float aspect = static_cast<float>(width) / static_cast<float>(height);

		const float isco = (std::abs(a_spin) > 1e-6f) ? static_cast<float>(RaytraceCommon::kerr_isco_radius(static_cast<double>(m), static_cast<double>(a_spin))) : (6.0f * m);
		const auto primary_disk = AccretionDiskModel::resolve_primary_profile(params);
		const float disk_inner = isco * std::max(primary_disk.inner_radius_scale, 1.0f);
		const float disk_outer = std::max(primary_disk.outer_radius_mass_units * m, disk_inner * 1.05f);

		const float fwd_x = static_cast<float>(params.tetrad_e1[1]), fwd_y = static_cast<float>(params.tetrad_e1[2]), fwd_z = static_cast<float>(params.tetrad_e1[3]);
		const float rgt_x = static_cast<float>(params.tetrad_e2[1]), rgt_y = static_cast<float>(params.tetrad_e2[2]), rgt_z = static_cast<float>(params.tetrad_e2[3]);
		const float up_x  = static_cast<float>(params.tetrad_e3[1]), up_y  = static_cast<float>(params.tetrad_e3[2]), up_z  = static_cast<float>(params.tetrad_e3[3]);

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const float effective_space_skip_radius = has_accretion_disk
			? std::max(static_cast<float>(params.space_skip_radius_scale) * m, disk_outer * 1.05f)
			: std::max(static_cast<float>(params.space_skip_radius_scale) * m, rh * 2.0f);

		const bool lod_active_simd = (params.render_flags & RenderFlags::USE_LOD_SYSTEM) != 0U && params.lod_distance_threshold > 0.0;
		const double r_obs_pre_f = std::max(params.observer_position[1], static_cast<double>(rh) * 1.02);
		const uint32_t effective_max_steps_simd = (lod_active_simd && r_obs_pre_f > params.lod_distance_threshold)
			? std::min(params.max_integration_steps, params.lod_reduced_steps)
			: params.max_integration_steps;

		const float r_obs = std::max(static_cast<float>(params.observer_position[1]), std::max(rh * 1.02f, 1e-6f));
		const float theta_obs = std::clamp(static_cast<float>(params.observer_position[2]), 0.001f, std::numbers::pi_v<float> - 0.001f);
		const float phi_obs = static_cast<float>(params.observer_position[3]);

		const double angular_pixel_size_simd_f = params.field_of_view_rad / std::max(static_cast<double>(width), 1.0);
		const double bh_angular_diameter_simd_f = (2.0 * static_cast<double>(rh)) / static_cast<double>(r_obs);
		const float turbulence_aa_factor_simd_f = static_cast<float>(std::clamp(bh_angular_diameter_simd_f / std::max(angular_pixel_size_simd_f * 24.0, 1e-9), 0.0, 1.0));

		const float sin_to = std::sin(theta_obs);
		const float cos_to = std::cos(theta_obs);
		const float sin_po = std::sin(phi_obs);
		const float cos_po = std::cos(phi_obs);

		const float er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
		const float eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
		const float eph_x = -sin_po, eph_y = cos_po, eph_z = 0.0f;

		const float factor_obs = std::max(1.0f - rs / r_obs, 1e-4f);
		const float sqrt_factor_obs = std::sqrt(factor_obs);

		const auto proj_mode = static_cast<Observer::ProjectionMode>(params.projection_mode);

		auto render_simd_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const float v_raw = 1.0f - (static_cast<float>(y) + 0.5f) / static_cast<float>(height) * 2.0f;
				const float v_norm = (preserve_allsky && aspect > 2.0f) ? (v_raw * (2.0f / aspect)) : v_raw;

				for (size_t x = x_start; x < x_end; x += 8) {
					Core::GeodesicBundle8f bundle;
					const size_t lanes = std::min(size_t{8}, x_end - x);

					std::array<float, 8> accum_r{};
					std::array<float, 8> accum_g{};
					std::array<float, 8> accum_b{};
					std::array<float, 8> throughput{};
					std::array<float, 8> redshift_rec{};
					throughput.fill(1.0f);
					redshift_rec.fill(1.0f);
					std::array<uint32_t, 8> status{};
					std::array<uint32_t, 8> iters{};

					for (size_t l = 0; l < 8; ++l) {
						if (l < lanes) {
							const size_t cur_x = x + l;
							const float u_base = (static_cast<float>(cur_x) + 0.5f) / static_cast<float>(width) * 2.0f - 1.0f;
							const float u_norm = is_allsky
								? ((preserve_allsky && aspect < 2.0f) ? (u_base * aspect * 0.5f) : u_base)
								: (u_base * aspect);

							const auto n_local_d = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
								proj_mode, static_cast<double>(u_norm), static_cast<double>(v_norm), params.field_of_view_rad
							), params.observer_boost);
							const std::array<float, 3> n_local{
								static_cast<float>(n_local_d[0]),
								static_cast<float>(n_local_d[1]),
								static_cast<float>(n_local_d[2])
							};

							const float ray_dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
							const float ray_dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
							const float ray_dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;

							const float n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
							const float n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
							const float n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

							bundle.x0[l] = 0.0f;
							bundle.x1[l] = r_obs;
							bundle.x2[l] = theta_obs;
							bundle.x3[l] = phi_obs;

							bundle.p0[l] = 1.0f / factor_obs;
							bundle.p1[l] = -n_r;
							bundle.p2[l] = -n_th / (r_obs * sqrt_factor_obs);
							bundle.p3[l] = -n_ph / (r_obs * sin_to * sqrt_factor_obs);
							bundle.active_mask[l] = true;
						} else {
							bundle.x0[l] = 0.0f;
							bundle.x1[l] = r_obs;
							bundle.x2[l] = theta_obs;
							bundle.x3[l] = phi_obs;
							bundle.p0[l] = 1.0f;
							bundle.p1[l] = 0.0f;
							bundle.p2[l] = 0.0f;
							bundle.p3[l] = 0.0f;
							bundle.active_mask[l] = false;
						}
					}

					const uint32_t step_limit = effective_max_steps_simd;
					for (uint32_t step = 0; step < step_limit && bundle.active_mask.any(); ++step) {
						for (size_t l = 0; l < lanes; ++l) {
							if (bundle.active_mask[l]) {
								iters[l] = step + 1;
								const float delta_k = bundle.x1[l] * bundle.x1[l] - 2.0f * m * bundle.x1[l] + a_spin * a_spin + charge_sq;
								if (has_event_horizon && (bundle.x1[l] <= rh * 1.0001f || delta_k <= 0.0f)) {
									status[l] |= PixelFlags::HORIZON_ABSORBED;
									throughput[l] = 0.0f;
									bundle.active_mask[l] = false;
								} else if (bundle.x1[l] >= static_cast<float>(params.escape_radius)) {
									status[l] |= PixelFlags::CELESTIAL_HIT;
									bundle.active_mask[l] = false;
								}
							}
						}

						if (!bundle.active_mask.any()) break;

						if (space_skip_enabled) {
							for (size_t l = 0; l < lanes; ++l) {
								if (bundle.active_mask[l] && bundle.x1[l] > effective_space_skip_radius) {
									static_cast<void>(RaytraceCommon::attempt_analytic_space_skip(bundle.x1[l], bundle.x2[l], bundle.x3[l], bundle.p1[l], bundle.p2[l], bundle.p3[l], effective_space_skip_radius, static_cast<float>(params.escape_radius), m));
								}
							}
						}

						for (size_t l = 0; l < 8; ++l) {
							if (bundle.active_mask[l]) {
								const float r_scale = std::max(bundle.x1[l] - rh, 0.02f * m);
								const float smooth_dt = static_cast<float>(params.step_size_factor) * std::sqrt(bundle.x1[l] * r_scale);
								const float far_field_factor = 1.0f + (static_cast<float>(params.far_field_step_scale) - 1.0f) * std::clamp((bundle.x1[l] - 20.0f * rh) / std::max(80.0f * rh, 1e-6f), 0.0f, 1.0f);
								bundle.step_size[l] = -std::clamp(smooth_dt * far_field_factor, static_cast<float>(params.min_step_size), static_cast<float>(params.max_step_size) * static_cast<float>(params.far_field_step_scale));
							} else {
								bundle.step_size[l] = -0.01f;
							}
						}

						std::array<float, 8> prev_r{bundle.x1[0], bundle.x1[1], bundle.x1[2], bundle.x1[3], bundle.x1[4], bundle.x1[5], bundle.x1[6], bundle.x1[7]};
						std::array<float, 8> prev_th{bundle.x2[0], bundle.x2[1], bundle.x2[2], bundle.x2[3], bundle.x2[4], bundle.x2[5], bundle.x2[6], bundle.x2[7]};
						std::array<float, 8> prev_phi{bundle.x3[0], bundle.x3[1], bundle.x3[2], bundle.x3[3], bundle.x3[4], bundle.x3[5], bundle.x3[6], bundle.x3[7]};

						bundle.step_schwarzschild_null(m, static_cast<float>(params.escape_radius), 1.0f, 1.0f);

						for (size_t l = 0; l < lanes; ++l) {
							if (bundle.horizon_mask[l]) {
								status[l] |= PixelFlags::HORIZON_ABSORBED;
								throughput[l] = 0.0f;
							}
							if (bundle.celestial_mask[l]) {
								status[l] |= PixelFlags::CELESTIAL_HIT;
							}
						}

						const float mid_plane = std::numbers::pi_v<float> * 0.5f;
						for (size_t l = 0; l < lanes; ++l) {
							if (has_accretion_disk && throughput[l] > 0.01f && ((prev_th[l] - mid_plane) * (bundle.x2[l] - mid_plane) <= 0.0f)) {
								const float d_th_span = std::abs(bundle.x2[l] - prev_th[l]);
								const float s_cross = (d_th_span > 1e-6f) ? std::clamp(std::abs(prev_th[l] - mid_plane) / d_th_span, 0.0f, 1.0f) : 0.5f;
								const float r_cross = prev_r[l] + s_cross * (bundle.x1[l] - prev_r[l]);
								const float phi_cross = prev_phi[l] + s_cross * (bundle.x3[l] - prev_phi[l]);

								if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
									status[l] |= PixelFlags::ACCRETION_DISK_HIT;

									const float sin_x_l = std::sin(bundle.x2[l]);
									const double l_over_e = static_cast<double>(bundle.p3[l] * (bundle.x1[l] * bundle.x1[l] * std::max(sin_x_l * sin_x_l, 1e-6f)));
									const double g_doppler = AccretionDiskModel::redshift_at(static_cast<double>(m), 0.0, static_cast<double>(r_cross), l_over_e);
									redshift_rec[l] = static_cast<float>(g_doppler);

									const auto shaded = AccretionDiskModel::shade(primary_disk, DiskSurfacePoint{
										.mass = static_cast<double>(m), .spin = 0.0, .inner_radius = static_cast<double>(disk_inner), .outer_radius = static_cast<double>(disk_outer),
										.radius = static_cast<double>(r_cross), .azimuth = static_cast<double>(phi_cross), .redshift = g_doppler,
										.time = params.time, .detail_scale = static_cast<double>(turbulence_aa_factor_simd_f)
									});
									const auto& disk_rgb = shaded.radiance;
									const float alpha_opacity = static_cast<float>(shaded.opacity);

									accum_r[l] += throughput[l] * disk_rgb[0];
									accum_g[l] += throughput[l] * disk_rgb[1];
									accum_b[l] += throughput[l] * disk_rgb[2];
									throughput[l] *= (1.0f - alpha_opacity);
								}
							}
						}
					}

					for (size_t l = 0; l < lanes; ++l) {
						if (has_event_horizon && (status[l] & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && bundle.x1[l] < 3.0f * rs) {
							throughput[l] = 0.0f;
						}
						if (status[l] & PixelFlags::CELESTIAL_HIT || throughput[l] > 0.01f) {
							const auto exit_direction = RaytraceCommon::schwarzschild_travel_direction(bundle.x1[l], bundle.x2[l], bundle.x3[l], bundle.p1[l], bundle.p2[l], bundle.p3[l], rs);
							const float dir_x = exit_direction[0];
							const float dir_y = exit_direction[1];
							const float dir_z = exit_direction[2];

							const auto sky_rgb = RaytraceCommon::compute_sky_radiance(static_cast<double>(dir_x), static_cast<double>(dir_y), static_cast<double>(dir_z), params);
							accum_r[l] += throughput[l] * sky_rgb[0];
							accum_g[l] += throughput[l] * sky_rgb[1];
							accum_b[l] += throughput[l] * sky_rgb[2];
						}

						const auto mapped_srgb = ColorTonemapping::apply_tonemapping(
							{static_cast<double>(accum_r[l]), static_cast<double>(accum_g[l]), static_cast<double>(accum_b[l])},
							params.tonemapping_mode,
							params.camera_exposure
						);

						const size_t out_idx = (y - rows.first) * width + (x + l);
						if (out_idx < output_framebuffer.size()) {
							output_framebuffer[out_idx] = GpuPixelOutput{
								.r = mapped_srgb[0],
								.g = mapped_srgb[1],
								.b = mapped_srgb[2],
								.a = 1.0f,
								.redshift = redshift_rec[l],
								.affine_parameter = static_cast<float>(iters[l]) * 0.05f,
								.status_flags = status[l],
								.iterations_used = iters[l]
							};
						}
					}
				}
			}
		};

		const bool use_tiling = (params.render_flags & RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
		const bool use_per_frame = (params.render_flags & RenderFlags::USE_PER_FRAME_THREADS) != 0U;
		RaytraceCommon::parallel_dispatch_work(
			width, height, use_tiling, pool, use_per_frame, cancel_flag,
			render_simd_rect,
			[&](size_t t, size_t tx, size_t tx_end, size_t ty, size_t ty_end) noexcept {
				if (!skip_tile_mask.empty() && t < skip_tile_mask.size() && skip_tile_mask[t] != 0U) {
					return;
				}
				render_simd_rect(tx, tx_end, ty, ty_end);
			}
		);
	}

	static void dispatch_fp32(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		dispatch_fp32(params, output_framebuffer, std::span<const GpuBodyData>{}, pool, cancel_flag, stage_stats);
	}

	static void dispatch_fp32(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		static_cast<void>(stage_stats);
		Optics::EarthTextureLoader::instance().trim_when_idle(EarthTextureRequirements::gather(bodies).any());
		const bool requires_exact_kerr = requires_exact_metric_path(params);
		bool has_spacetime_sources = false;
		for (const auto& b : bodies) {
			if (b.preset_3d == 8U) {
				has_spacetime_sources = true;
				break;
			}
		}
		if (has_spacetime_sources || HydroDiskShader::requires_scalar_pipeline(params.hydro_disk) || params.jet.enabled > 0.5f || DarkMatter::DarkMatterLensing::is_active(params.dark_matter) || params.metric_type >= 7U) {
			dispatch_fp64(params, output_framebuffer, bodies, pool, cancel_flag, stage_stats);
			return;
		}
		if (requires_exact_kerr || Observer::has_observer_boost(params.observer_boost) || (params.render_flags & RenderFlags::USE_SCALAR_PIPELINE)) {
			dispatch_fp32_scalar(params, output_framebuffer, bodies, pool, cancel_flag);
			return;
		}
		if (bodies.empty()) {
			dispatch_fp32_simd(params, output_framebuffer, pool, cancel_flag);
			return;
		}
		const auto cull = BodyRaytracer::compute_body_screen_tiles(params, bodies);
		if (cull.marked_tile_count == 0) {
			dispatch_fp32_simd(params, output_framebuffer, pool, cancel_flag);
			return;
		}
		dispatch_fp32_simd(params, output_framebuffer, pool, cancel_flag, cull.tile_mask);
		if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
		dispatch_fp32_scalar(params, output_framebuffer, bodies, pool, cancel_flag, cull.tile_mask, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
	}

	static void dispatch_fp64(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		dispatch_fp64(params, output_framebuffer, std::span<const GpuBodyData>{}, pool, cancel_flag, stage_stats);
	}

	static void dispatch_fp64(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		Optics::EarthTextureLoader::instance().trim_when_idle(EarthTextureRequirements::gather(bodies).any());
		const bool requires_exact_kerr = requires_exact_metric_path(params);
		bool has_spacetime_sources = false;
		for (const auto& b : bodies) {
			if (b.preset_3d == 8U) {
				has_spacetime_sources = true;
				break;
			}
		}
		if (has_spacetime_sources || HydroDiskShader::requires_scalar_pipeline(params.hydro_disk) || params.jet.enabled > 0.5f || DarkMatter::DarkMatterLensing::is_active(params.dark_matter) || params.metric_type >= 7U) {
			dispatch_fp64_scalar(params, output_framebuffer, bodies, pool, cancel_flag);
			return;
		}
		if (requires_exact_kerr || Observer::has_observer_boost(params.observer_boost) || (params.render_flags & RenderFlags::USE_SCALAR_PIPELINE)) {
			dispatch_fp64_scalar(params, output_framebuffer, bodies, pool, cancel_flag);
			return;
		}
		if (bodies.empty()) {
			dispatch_fp64_simd(params, output_framebuffer, pool, cancel_flag, stage_stats);
			return;
		}
		const auto cull = BodyRaytracer::compute_body_screen_tiles(params, bodies);
		if (stage_stats != nullptr) {
			stage_stats->body_tile_count.store(cull.marked_tile_count, std::memory_order_relaxed);
			stage_stats->total_tile_count.store(cull.total_tile_count, std::memory_order_relaxed);
		}
		if (cull.marked_tile_count == 0) {
			dispatch_fp64_simd(params, output_framebuffer, pool, cancel_flag, stage_stats);
			return;
		}
		dispatch_fp64_simd(params, output_framebuffer, pool, cancel_flag, stage_stats, cull.tile_mask);
		if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
		dispatch_fp64_scalar(params, output_framebuffer, bodies, pool, cancel_flag, cull.tile_mask, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
	}

	static void dispatch_ds_scalar(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies = {},
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		std::span<const uint8_t> body_tile_mask = {},
		std::span<const uint32_t> tile_offsets = {},
		std::span<const uint32_t> tile_counts = {},
		std::span<const uint32_t> candidate_pool = {}
	) noexcept {
		const size_t width = params.screen_width;
		const size_t height = params.screen_height;
		const RaytraceCommon::RowWindow rows = RaytraceCommon::resolve_row_window(params);
		const size_t total_pixels = width * rows.count;
		if (output_framebuffer.size() < total_pixels || width == 0 || height == 0) {
			return;
		}

		const auto subsidiary_sources = MultiSourceTracer::collect_subsidiary_sources(bodies);
		const bool dark_matter_present = DarkMatter::DarkMatterLensing::is_active(params.dark_matter);
		const bool heavy = HydroDiskShader::requires_scalar_pipeline(params.hydro_disk)
			|| params.jet.enabled > 0.5f
			|| dark_matter_present
			|| !subsidiary_sources.empty()
			|| params.metric_type >= 7U
			|| requires_exact_metric_path(params);
		if (heavy) {
			dispatch_fp64_scalar(params, output_framebuffer, bodies, pool, cancel_flag, body_tile_mask, tile_offsets, tile_counts, candidate_pool);
			return;
		}

		double min_body_r = 1e30;
		double max_body_r = -1e30;
		RaytraceCommon::compute_body_radial_bounds(bodies, false, min_body_r, max_body_r);

		const uint32_t metric_id = params.metric_type;
		const bool is_flat = (metric_id == 0) || (params.metric_mass <= 0.0);
		const bool has_accretion_disk = !is_flat && (metric_id == 1 || metric_id == 2 || metric_id == 3 || metric_id == 4 || metric_id == 5);
		const bool has_event_horizon = !is_flat;

		const DoubleSingle m = is_flat ? DoubleSingle(0.0f) : DoubleSingle(std::max(params.metric_mass, 1e-4));
		const DoubleSingle rs = m * 2.0f;
		const DoubleSingle rh = rs;
		const DoubleSingle aspect(static_cast<double>(width) / static_cast<double>(height));

		const auto primary_disk = AccretionDiskModel::resolve_primary_profile(params);
		const double isco = 6.0 * static_cast<double>(m);
		const double disk_inner = isco * static_cast<double>(std::max(primary_disk.inner_radius_scale, 1.0f));
		const double disk_outer = std::max(static_cast<double>(primary_disk.outer_radius_mass_units) * static_cast<double>(m), disk_inner * 1.05);

		const DoubleSingle fwd_x(params.tetrad_e1[1]), fwd_y(params.tetrad_e1[2]), fwd_z(params.tetrad_e1[3]);
		const DoubleSingle rgt_x(params.tetrad_e2[1]), rgt_y(params.tetrad_e2[2]), rgt_z(params.tetrad_e2[3]);
		const DoubleSingle up_x(params.tetrad_e3[1]),  up_y(params.tetrad_e3[2]),  up_z(params.tetrad_e3[3]);

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const DoubleSingle effective_skip_radius(has_accretion_disk
			? std::max(params.space_skip_radius_scale * static_cast<double>(m), disk_outer * 1.05)
			: std::max(params.space_skip_radius_scale * static_cast<double>(m), static_cast<double>(rh) * 2.0));
		const DoubleSingle escape_r_ds(params.escape_radius);

		const bool lod_active = (params.render_flags & RenderFlags::USE_LOD_SYSTEM) != 0U && params.lod_distance_threshold > 0.0;
		const DoubleSingle r_obs_ds = ds_max(DoubleSingle(params.observer_position[1]), ds_max(rh * 1.02f, DoubleSingle(1e-6f)));
		const uint32_t effective_max_steps = (lod_active && static_cast<double>(r_obs_ds) > params.lod_distance_threshold)
			? std::min(params.max_integration_steps, params.lod_reduced_steps)
			: params.max_integration_steps;

		const double angular_pixel_size = params.field_of_view_rad / std::max(static_cast<double>(width), 1.0);
		const double bh_angular_diameter = (2.0 * static_cast<double>(rh)) / static_cast<double>(r_obs_ds);
		const double turbulence_aa_factor = std::clamp(bh_angular_diameter / std::max(angular_pixel_size * 24.0, 1e-9), 0.0, 1.0);

		const DoubleSingle pi_ds(std::numbers::pi_v<double>);
		const DoubleSingle half_pi_ds(std::numbers::pi_v<double> * 0.5);
		const DoubleSingle theta_obs_ds = ds_clamp(DoubleSingle(params.observer_position[2]), DoubleSingle(0.001f), pi_ds - DoubleSingle(0.001f));
		const DoubleSingle phi_obs_ds(params.observer_position[3]);
		const DoubleSingle sin_to = ds_sin(theta_obs_ds);
		const DoubleSingle cos_to = ds_cos(theta_obs_ds);
		const DoubleSingle sin_po = ds_sin(phi_obs_ds);
		const DoubleSingle cos_po = ds_cos(phi_obs_ds);
		const DoubleSingle er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
		const DoubleSingle eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
		const DoubleSingle eph_x = -sin_po, eph_y = cos_po, eph_z(0.0f);
		const DoubleSingle factor_obs = ds_max(DoubleSingle(1.0f) - rs / r_obs_ds, DoubleSingle(1e-6f));
		const DoubleSingle sqrt_factor_obs = ds_sqrt(factor_obs);

		const auto proj_mode = static_cast<Observer::ProjectionMode>(params.projection_mode);
		const DoubleSingle w_ds(static_cast<double>(width)), h_ds(static_cast<double>(height));

		auto render_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (params.projection_mode == 3 || params.projection_mode == 7);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const DoubleSingle v_raw = DoubleSingle(1.0f) - ((DoubleSingle(static_cast<double>(y)) + 0.5f) / h_ds) * 2.0f;
				const DoubleSingle v_norm = (preserve_allsky && static_cast<double>(aspect) > 2.0) ? (v_raw * (DoubleSingle(2.0f) / aspect)) : v_raw;

				for (size_t x = x_start; x < x_end; ++x) {
					const size_t pixel_idx = (y - rows.first) * width + x;
					if (pixel_idx >= output_framebuffer.size()) continue;
					if (!body_tile_mask.empty()) {
						const size_t mask_tiles_x = (width + 31) / 32;
						if (body_tile_mask[(y / 32) * mask_tiles_x + (x / 32)] == 0U) continue;
					}
					const DoubleSingle u_base = ((DoubleSingle(static_cast<double>(x)) + 0.5f) / w_ds) * 2.0f - 1.0f;
					const DoubleSingle u_coord = is_allsky
						? ((preserve_allsky && static_cast<double>(aspect) < 2.0) ? (u_base * aspect * 0.5f) : u_base)
						: (u_base * aspect);
					const auto n_local_d = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
						proj_mode, static_cast<double>(u_coord), static_cast<double>(v_norm), params.field_of_view_rad
					), params.observer_boost);
					const DoubleSingle nl0(n_local_d[0]), nl1(n_local_d[1]), nl2(n_local_d[2]);
					const DoubleSingle ray_dir_x = nl0 * fwd_x + nl2 * rgt_x + nl1 * up_x;
					const DoubleSingle ray_dir_y = nl0 * fwd_y + nl2 * rgt_y + nl1 * up_y;
					const DoubleSingle ray_dir_z = nl0 * fwd_z + nl2 * rgt_z + nl1 * up_z;

					const std::span<const uint32_t> body_candidates = RaytraceCommon::tile_body_candidates(width, x, y, tile_offsets, tile_counts, candidate_pool);

					const bool bodies_only_active = (params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U;
					const bool tile_has_bodies = !bodies.empty() && (tile_counts.empty() || !body_candidates.empty());
					const bool bodies_curved = has_event_horizon && !bodies_only_active && ((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && tile_has_bodies;

					if (((params.render_flags & RenderFlags::ENABLE_3D_BODY_RAYTRACING) != 0U) && tile_has_bodies && !bodies_curved) {
						const std::array<double, 3> ray_orig{
							static_cast<double>(r_obs_ds * er_x),
							static_cast<double>(r_obs_ds * er_y),
							static_cast<double>(r_obs_ds * er_z)
						};
						const std::array<double, 3> ray_direction{static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z)};
						const auto body_hit = BodyRaytracer::evaluate_3d_bodies(ray_orig, ray_direction, bodies, params, body_candidates);
						if (body_hit.hit && (!has_event_horizon || !BodyRaytracer::ray_occluded_by_horizon(ray_orig, ray_direction, static_cast<double>(rh), body_hit.t_hit))) {
							output_framebuffer[pixel_idx] = body_hit.color;
							continue;
						}
						if (bodies_only_active || !has_event_horizon) {
							const auto& sky_ref = body_hit.dir_refracted ? body_hit.refracted_dir : ray_direction;
							const auto sky_rgb = RaytraceCommon::compute_sky_radiance(sky_ref[0], sky_ref[1], sky_ref[2], params);
							const double r_l = static_cast<double>(body_hit.atmosphere_limb[0]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[0]);
							const double g_l = static_cast<double>(body_hit.atmosphere_limb[1]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[1]);
							const double b_l = static_cast<double>(body_hit.atmosphere_limb[2]) + static_cast<double>(body_hit.atmosphere_limb[3]) * static_cast<double>(sky_rgb[2]);
							const auto mapped = ColorTonemapping::apply_tonemapping({r_l, g_l, b_l}, params.tonemapping_mode, params.camera_exposure);
							output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
							continue;
						}
					} else if (bodies_only_active || !has_event_horizon) {
						const auto sky_rgb = RaytraceCommon::compute_sky_radiance(static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z), params);
						const auto mapped = ColorTonemapping::apply_tonemapping({sky_rgb[0], sky_rgb[1], sky_rgb[2]}, params.tonemapping_mode, params.camera_exposure);
						output_framebuffer[pixel_idx] = GpuPixelOutput{.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f, .redshift = 1.0f, .affine_parameter = 0.0f, .status_flags = PixelFlags::CELESTIAL_HIT, .iterations_used = 0};
						continue;
					}

					const DoubleSingle n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
					const DoubleSingle n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
					const DoubleSingle n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

					DoubleSingle ray_r = r_obs_ds;
					DoubleSingle ray_theta = theta_obs_ds;
					DoubleSingle ray_phi = phi_obs_ds;
					DoubleSingle ray_pr = -n_r;
					DoubleSingle ray_ptheta = -n_th / (r_obs_ds * sqrt_factor_obs);
					DoubleSingle ray_pphi = -n_ph / (r_obs_ds * sin_to * sqrt_factor_obs);
					const DoubleSingle Lz_cons = ray_pphi * (r_obs_ds * r_obs_ds * sin_to * sin_to);

					double accum_r = 0.0, accum_g = 0.0, accum_b = 0.0;
					double throughput = 1.0, redshift_rec = 1.0;
					uint32_t status = 0, iters = 0;

					for (uint32_t step = 0; step < effective_max_steps && throughput > 0.01; ++step) {
						iters = step + 1;
						if (has_event_horizon && ray_r <= rh * 1.0001f) {
							status = PixelFlags::HORIZON_ABSORBED;
							throughput = 0.0;
							break;
						}
						if (ray_r >= escape_r_ds) {
							status = PixelFlags::CELESTIAL_HIT;
							break;
						}
						if (space_skip_enabled && ray_r > effective_skip_radius) {
							const auto skip_origin = RaytraceCommon::spherical_to_cartesian(static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi));
							if (RaytraceCommon::attempt_analytic_space_skip(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, effective_skip_radius, escape_r_ds, m)) {
								if (bodies_curved) {
									const auto skip_hit = BodyRaytracer::evaluate_3d_body_segment(skip_origin, RaytraceCommon::spherical_to_cartesian(static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi)), bodies, params, body_candidates);
									if (skip_hit.hit) {
										accum_r += throughput * static_cast<double>(skip_hit.color.r);
										accum_g += throughput * static_cast<double>(skip_hit.color.g);
										accum_b += throughput * static_cast<double>(skip_hit.color.b);
										status |= PixelFlags::BODY_SURFACE_HIT;
										throughput = 0.0;
										break;
									}
								}
								continue;
							}
						}

						const double r_d = static_cast<double>(ray_r);
						const double rh_d = static_cast<double>(rh);
						const double m_d = static_cast<double>(m);
						const double r_scale = std::max(r_d - rh_d, 0.02 * m_d);
						const double far_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((r_d - 20.0 * rh_d) / std::max(80.0 * rh_d, 1e-9), 0.0, 1.0);
						const DoubleSingle dt(-std::clamp(params.step_size_factor * std::sqrt(r_d * r_scale) * far_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale));

						const DoubleSingle prev_r = ray_r, prev_theta = ray_theta, prev_phi = ray_phi;
						RaytraceCommon::step_schwarzschild_null_rk4_ds(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, dt, rs);

						if (!ds_isfinite(ray_r) || !ds_isfinite(ray_theta) || !ds_isfinite(ray_phi)) {
							status = PixelFlags::HORIZON_ABSORBED;
							throughput = 0.0;
							break;
						}
						if (ray_theta.hi < 0.0f) {
							ray_theta = -ray_theta;
							ray_phi += pi_ds;
							ray_ptheta = -ray_ptheta;
						} else if (ray_theta > pi_ds) {
							ray_theta = DoubleSingle(2.0f) * pi_ds - ray_theta;
							ray_phi += pi_ds;
							ray_ptheta = -ray_ptheta;
						}

						const double cr_d = static_cast<double>(ray_r);
						if (bodies_curved && cr_d >= min_body_r && cr_d <= max_body_r) {
							const auto seg_from = RaytraceCommon::spherical_to_cartesian(static_cast<double>(prev_r), static_cast<double>(prev_theta), static_cast<double>(prev_phi));
							const auto seg_to = RaytraceCommon::spherical_to_cartesian(cr_d, static_cast<double>(ray_theta), static_cast<double>(ray_phi));
							const double dx = seg_to[0] - seg_from[0], dy = seg_to[1] - seg_from[1], dz = seg_to[2] - seg_from[2];
							const double seg_len = std::sqrt(dx * dx + dy * dy + dz * dz);
							if (seg_len > 1e-12) {
								const auto seg_hit = BodyRaytracer::evaluate_3d_bodies(seg_from, {dx / seg_len, dy / seg_len, dz / seg_len}, bodies, params, body_candidates);
								if (seg_hit.atmosphere_limb[3] < 0.9999f) {
									accum_r += throughput * static_cast<double>(seg_hit.atmosphere_limb[0]);
									accum_g += throughput * static_cast<double>(seg_hit.atmosphere_limb[1]);
									accum_b += throughput * static_cast<double>(seg_hit.atmosphere_limb[2]);
									throughput *= static_cast<double>(seg_hit.atmosphere_limb[3]);
								}
								if (seg_hit.dir_refracted && (!seg_hit.hit || seg_hit.t_hit > seg_len + 1e-6)) {
									const auto curr_v = RaytraceCommon::spherical_state_to_cartesian_velocity(
										static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi),
										static_cast<double>(ray_pr), static_cast<double>(ray_ptheta), static_cast<double>(ray_pphi)
									);
									const double v_speed = std::sqrt(curr_v[0] * curr_v[0] + curr_v[1] * curr_v[1] + curr_v[2] * curr_v[2]);
									if (v_speed > 1e-12) {
										const std::array<double, 3> bent_v{seg_hit.refracted_dir[0] * v_speed, seg_hit.refracted_dir[1] * v_speed, seg_hit.refracted_dir[2] * v_speed};
										double new_pr = 0.0, new_pth = 0.0, new_pph = 0.0;
										RaytraceCommon::cartesian_velocity_to_spherical_state(
											static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi),
											bent_v, new_pr, new_pth, new_pph
										);
										ray_pr = DoubleSingle(new_pr);
										ray_ptheta = DoubleSingle(new_pth);
										ray_pphi = DoubleSingle(new_pph);
									}
								}
								if (seg_hit.hit && seg_hit.t_hit <= seg_len + 1e-6) {
									accum_r += throughput * static_cast<double>(seg_hit.color.r);
									accum_g += throughput * static_cast<double>(seg_hit.color.g);
									accum_b += throughput * static_cast<double>(seg_hit.color.b);
									status |= PixelFlags::BODY_SURFACE_HIT;
									throughput = 0.0;
									break;
								}
							}
						}

						if (has_accretion_disk && ((prev_theta - half_pi_ds) * (ray_theta - half_pi_ds)).hi <= 0.0f) {
							const DoubleSingle d_th_span = ds_abs(ray_theta - prev_theta);
							const DoubleSingle s_cross = (d_th_span.hi > 1e-12f) ? ds_clamp(ds_abs(prev_theta - half_pi_ds) / d_th_span, DoubleSingle(0.0f), DoubleSingle(1.0f)) : DoubleSingle(0.5f);
							const double r_cross = static_cast<double>(prev_r + s_cross * (ray_r - prev_r));
							const double phi_cross = static_cast<double>(prev_phi + s_cross * (ray_phi - prev_phi));
							if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
								RaytraceCommon::accumulate_thin_disk_crossing(
									params, primary_disk, static_cast<double>(m), 0.0, disk_inner, disk_outer,
									r_cross, phi_cross, static_cast<double>(Lz_cons), turbulence_aa_factor,
									accum_r, accum_g, accum_b, throughput, redshift_rec, status
								);
							}
						}
					}

					if (has_event_horizon && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && ray_r < rs * 3.0f) {
						throughput = 0.0;
					}
					if ((status & PixelFlags::CELESTIAL_HIT) != 0U || throughput > 0.01) {
						const auto exit_dir_ds = RaytraceCommon::schwarzschild_travel_direction(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, rs);
						std::array<double, 3> exit_dir{static_cast<double>(exit_dir_ds[0]), static_cast<double>(exit_dir_ds[1]), static_cast<double>(exit_dir_ds[2])};
						bool exit_hit = false;
						if (bodies_curved) {
							const auto exit_origin = RaytraceCommon::spherical_to_cartesian(static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi));
							const auto body_exit = BodyRaytracer::evaluate_3d_bodies(exit_origin, exit_dir, bodies, params, body_candidates);
							if (body_exit.atmosphere_limb[3] < 0.9999f) {
								accum_r += throughput * static_cast<double>(body_exit.atmosphere_limb[0]);
								accum_g += throughput * static_cast<double>(body_exit.atmosphere_limb[1]);
								accum_b += throughput * static_cast<double>(body_exit.atmosphere_limb[2]);
								throughput *= static_cast<double>(body_exit.atmosphere_limb[3]);
							}
							if (body_exit.dir_refracted) exit_dir = body_exit.refracted_dir;
							if (body_exit.hit) {
								accum_r += throughput * static_cast<double>(body_exit.color.r);
								accum_g += throughput * static_cast<double>(body_exit.color.g);
								accum_b += throughput * static_cast<double>(body_exit.color.b);
								status |= PixelFlags::BODY_SURFACE_HIT;
								exit_hit = true;
							}
						}
						if (!exit_hit) {
							const auto sky_rgb = RaytraceCommon::compute_sky_radiance(exit_dir[0], exit_dir[1], exit_dir[2], params);
							accum_r += throughput * static_cast<double>(sky_rgb[0]);
							accum_g += throughput * static_cast<double>(sky_rgb[1]);
							accum_b += throughput * static_cast<double>(sky_rgb[2]);
						}
					}

					const auto mapped = ColorTonemapping::apply_tonemapping({accum_r, accum_g, accum_b}, params.tonemapping_mode, params.camera_exposure);
					output_framebuffer[pixel_idx] = GpuPixelOutput{
						.r = mapped[0], .g = mapped[1], .b = mapped[2], .a = 1.0f,
						.redshift = static_cast<float>(redshift_rec),
						.affine_parameter = static_cast<float>(iters) * 0.05f,
						.status_flags = status,
						.iterations_used = iters
					};
				}
			}
		};

		const bool use_tiling = (params.render_flags & RenderFlags::USE_TILED_DISTRIBUTION) != 0U;
		const bool use_per_frame = (params.render_flags & RenderFlags::USE_PER_FRAME_THREADS) != 0U;
		RaytraceCommon::parallel_dispatch_rect(width, height, use_tiling, pool, use_per_frame, cancel_flag, render_rect);
	}

	static void dispatch_double_single(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		dispatch_double_single(params, output_framebuffer, std::span<const GpuBodyData>{}, pool, cancel_flag, stage_stats);
	}

	static void dispatch_double_single(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		std::span<const GpuBodyData> bodies,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr
	) noexcept {
		Optics::EarthTextureLoader::instance().trim_when_idle(EarthTextureRequirements::gather(bodies).any());
		if (bodies.empty()) {
			dispatch_ds_scalar(params, output_framebuffer, bodies, pool, cancel_flag);
			return;
		}
		const auto cull = BodyRaytracer::compute_body_screen_tiles(params, bodies);
		if (stage_stats != nullptr) {
			stage_stats->body_tile_count.store(cull.marked_tile_count, std::memory_order_relaxed);
			stage_stats->total_tile_count.store(cull.total_tile_count, std::memory_order_relaxed);
		}
		dispatch_ds_scalar(params, output_framebuffer, bodies, pool, cancel_flag, {}, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
	}
};

}
