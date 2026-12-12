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
			const bool double_single = (params.precision_mode == static_cast<uint32_t>(PrecisionMode::DoubleSingleEmulation));
			const bool fp32 = (params.precision_mode == static_cast<uint32_t>(PrecisionMode::NativeFloat32));
			const bool scalar_only = heavy
				|| has_spacetime_sources
				|| (params.render_flags & RenderFlags::BODIES_ONLY_MODE) != 0U
				|| (params.render_flags & RenderFlags::USE_SCALAR_PIPELINE) != 0U
				|| requires_exact_metric_path(params)
				|| (!double_single && Observer::has_observer_boost(params.observer_boost));

			BodyTileCullResult cull;
			bool body_tile = false;
			if (!scalar_only && !bodies.empty()) {
				cull = BodyRaytracer::compute_body_screen_tiles(params, bodies);
				body_tile = tile_slot < cull.tile_mask.size() && cull.tile_mask[tile_slot] != 0U;
			}

			if (double_single) {
				dispatch_scalar_impl<DoubleSingle>(scalar_window, strip_span, bodies, &inline_pool, cancel_flag, only_selected, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
			} else if (fp32) {
				if (scalar_only) {
					dispatch_scalar_impl<float>(scalar_window, strip_span, bodies, &inline_pool, cancel_flag, only_selected);
				} else if (body_tile) {
					dispatch_scalar_impl<float>(scalar_window, strip_span, bodies, &inline_pool, cancel_flag, only_selected, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
				} else {
					dispatch_fp32_simd(simd_window, strip_span, &inline_pool, cancel_flag, nullptr, all_but_selected);
				}
			} else if (scalar_only) {
				dispatch_scalar_impl<double>(scalar_window, strip_span, bodies, &inline_pool, cancel_flag, only_selected);
			} else if (body_tile) {
				dispatch_scalar_impl<double>(scalar_window, strip_span, bodies, &inline_pool, cancel_flag, only_selected, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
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

	template <typename Scalar>
	static void dispatch_scalar_impl(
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
		using std::sin;
		using std::cos;
		using std::sqrt;
		using std::abs;
		using std::isfinite;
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

		const Scalar zero_s = static_cast<Scalar>(0.0);
		const Scalar one_s = static_cast<Scalar>(1.0);
		const Scalar two_s = static_cast<Scalar>(2.0);
		const Scalar half_s = static_cast<Scalar>(0.5);
		const Scalar pi_s = static_cast<Scalar>(std::numbers::pi_v<double>);
		const Scalar m_s = static_cast<Scalar>(m);
		const Scalar a_spin_s = static_cast<Scalar>(a_spin);
		const Scalar charge_sq_s = static_cast<Scalar>(charge_sq);
		const Scalar rs_s = static_cast<Scalar>(rs);
		const Scalar rh_s = static_cast<Scalar>(rh);
		const Scalar escape_r_s = static_cast<Scalar>(params.escape_radius);
		const Scalar aspect_s = static_cast<Scalar>(aspect);
		const Scalar width_s = static_cast<Scalar>(static_cast<double>(width));
		const Scalar height_s = static_cast<Scalar>(static_cast<double>(height));

		const Scalar fwd_x = static_cast<Scalar>(params.tetrad_e1[1]), fwd_y = static_cast<Scalar>(params.tetrad_e1[2]), fwd_z = static_cast<Scalar>(params.tetrad_e1[3]);
		const Scalar rgt_x = static_cast<Scalar>(params.tetrad_e2[1]), rgt_y = static_cast<Scalar>(params.tetrad_e2[2]), rgt_z = static_cast<Scalar>(params.tetrad_e2[3]);
		const Scalar up_x  = static_cast<Scalar>(params.tetrad_e3[1]), up_y  = static_cast<Scalar>(params.tetrad_e3[2]), up_z  = static_cast<Scalar>(params.tetrad_e3[3]);

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const Scalar effective_space_skip_radius = static_cast<Scalar>(has_accretion_disk
			? std::max(params.space_skip_radius_scale * m, disk_outer * 1.05)
			: std::max(params.space_skip_radius_scale * m, rh * 2.0));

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
				const Scalar v_raw = one_s - ((static_cast<Scalar>(static_cast<double>(y)) + half_s) / height_s) * two_s;
				const Scalar v_norm = (preserve_allsky && aspect > 2.0) ? (v_raw * (two_s / aspect_s)) : v_raw;
				for (size_t x = x_start; x < x_end; ++x) {
					if ((params.render_flags & RenderFlags::CHECKERBOARD_2X) != 0U) {
						const size_t cb_phase = (params.render_flags & RenderFlags::CHECKERBOARD_PHASE) != 0U ? 1U : 0U;
						if (((x + y + cb_phase) & size_t{1}) != 0U) continue;
					}
					const size_t pixel_idx = (y - rows.first) * width + x;
					if (pixel_idx >= output_framebuffer.size()) continue;
					if (!body_tile_mask.empty()) {
						const size_t mask_tiles_x = (width + 31) / 32;
						if (body_tile_mask[(y / 32) * mask_tiles_x + (x / 32)] == 0U) continue;
					}
					const Scalar u_base = ((static_cast<Scalar>(static_cast<double>(x)) + half_s) / width_s) * two_s - one_s;
					const Scalar u_coord = is_allsky
						? ((preserve_allsky && aspect < 2.0) ? (u_base * aspect_s * half_s) : u_base)
						: (u_base * aspect_s);
					const auto n_local = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
						static_cast<Observer::ProjectionMode>(params.projection_mode),
						static_cast<double>(u_coord), static_cast<double>(v_norm), params.field_of_view_rad
					), params.observer_boost);

					const Scalar nl0 = static_cast<Scalar>(n_local[0]);
					const Scalar nl1 = static_cast<Scalar>(n_local[1]);
					const Scalar nl2 = static_cast<Scalar>(n_local[2]);
					const Scalar ray_dir_x = nl0 * fwd_x + nl2 * rgt_x + nl1 * up_x;
					const Scalar ray_dir_y = nl0 * fwd_y + nl2 * rgt_y + nl1 * up_y;
					const Scalar ray_dir_z = nl0 * fwd_z + nl2 * rgt_z + nl1 * up_z;

					if (params.metric_type >= 10U && params.metric_type <= 16U && params.metric_type != 11U && params.metric_type != 12U && (params.render_flags & RenderFlags::BODIES_ONLY_MODE) == 0U) {
						output_framebuffer[pixel_idx] = SpacetimeExtendedTracer::trace_spherical_spacetime_dispatch<Scalar>(
							params, {static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z)}, primary_disk, bodies
						);
						continue;
					}

					if (((params.metric_type >= 7U && params.metric_type <= 9U) || params.metric_type == 11U || params.metric_type == 12U) && (params.render_flags & RenderFlags::BODIES_ONLY_MODE) == 0U) {
						output_framebuffer[pixel_idx] = SpacetimeExtendedTracer::trace_extended_photon<Scalar>(params, {ray_dir_x, ray_dir_y, ray_dir_z}, bodies);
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

					const Scalar r_obs = std::max(static_cast<Scalar>(params.observer_position[1]), std::max(rh_s * static_cast<Scalar>(1.02), static_cast<Scalar>(1e-6)));
					const Scalar theta_obs = std::clamp(static_cast<Scalar>(params.observer_position[2]), static_cast<Scalar>(0.001), pi_s - static_cast<Scalar>(0.001));
					const Scalar phi_obs = static_cast<Scalar>(params.observer_position[3]);

					const Scalar sin_to = sin(theta_obs);
					const Scalar cos_to = cos(theta_obs);
					const Scalar sin_po = sin(phi_obs);
					const Scalar cos_po = cos(phi_obs);

					const Scalar er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
					const Scalar eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
					const Scalar eph_x = -sin_po, eph_y = cos_po, eph_z = zero_s;

					const Scalar n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
					const Scalar n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
					const Scalar n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

					if (use_exact_metric_path) {
						output_framebuffer[pixel_idx] = ExactGeodesicTracer::trace_exact_photon_dispatch<Scalar>(
							params.metric_type, m, a_spin, params.metric_charge,
							static_cast<double>(n_r), static_cast<double>(n_th), static_cast<double>(n_ph),
							static_cast<double>(r_obs), static_cast<double>(theta_obs), static_cast<double>(phi_obs),
							rs, params.escape_radius, effective_max_steps,
							has_accretion_disk, turbulence_aa_factor, primary_disk, params,
							bodies_need_curved_path ? bodies : std::span<const GpuBodyData>{}, body_candidates,
							&multi_source_data
						);
						continue;
					}

					if (is_flat && !dark_matter_present && subsidiary_sources.empty()) {
						const auto sky_rgb = RaytraceCommon::compute_sky_radiance(static_cast<double>(ray_dir_x), static_cast<double>(ray_dir_y), static_cast<double>(ray_dir_z), params);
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

					const Scalar factor_obs = std::max(one_s - rs_s / r_obs, static_cast<Scalar>(1e-6));
					const Scalar sqrt_factor_obs = sqrt(factor_obs);

					const Scalar p_r_init = -n_r;
					const Scalar p_theta_init = -n_th / (r_obs * sqrt_factor_obs);
					const Scalar p_phi_init = -n_ph / (r_obs * sin_to * sqrt_factor_obs);

					Scalar ray_r = r_obs;
					Scalar ray_theta = theta_obs;
					Scalar ray_phi = phi_obs;

					Scalar ray_pr = p_r_init;
					Scalar ray_ptheta = p_theta_init;
					Scalar ray_pphi = p_phi_init;

					const double E_cons = 1.0;
					const Scalar Lz_cons = p_phi_init * (r_obs * r_obs * sin_to * sin_to);

					const double r_obs_d = static_cast<double>(r_obs);
					const double sin_to_d = static_cast<double>(sin_to);
					const double cos_to_d = static_cast<double>(cos_to);
					const double lz_d = static_cast<double>(Lz_cons);
					const double pth_d = static_cast<double>(ray_ptheta);
					const double carter_eta_estimate = (r_obs_d * r_obs_d * pth_d) * (r_obs_d * r_obs_d * pth_d) + lz_d * lz_d * (cos_to_d * cos_to_d) / std::max(sin_to_d * sin_to_d, 1e-12);
					const auto carter_phase = Optics::CarterPhaseClassifier<double>::classify(m, 0.0, r_obs_d, rh, disk_outer, lz_d, carter_eta_estimate, ray_pr < zero_s);
					if (carter_phase.phase == Optics::GeodesicPhaseClass::CertainAbsorption) {
						output_framebuffer[pixel_idx] = GpuPixelOutput{
							.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 1.0f,
							.redshift = 0.0f, .affine_parameter = 0.0f,
							.status_flags = PixelFlags::HORIZON_ABSORBED, .iterations_used = 0
						};
						continue;
					}
					const bool force_ray_space_skip = (carter_phase.phase == Optics::GeodesicPhaseClass::CertainEscape) && !dark_matter_present;
					const Scalar effective_space_skip_radius_for_ray = force_ray_space_skip
						? std::min(effective_space_skip_radius, static_cast<Scalar>(carter_phase.outer_turning_point * 1.05))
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

						const Scalar delta_kerr = ray_r * ray_r - two_s * m_s * ray_r + a_spin_s * a_spin_s + charge_sq_s;
						if (has_event_horizon && (ray_r <= rh_s * static_cast<Scalar>(1.0001) || delta_kerr <= zero_s)) {
							status = PixelFlags::HORIZON_ABSORBED;
							throughput = 0.0;
							break;
						}

						if (ray_r >= escape_r_s) {
							status = PixelFlags::CELESTIAL_HIT;
							break;
						}

						if ((space_skip_enabled || force_ray_space_skip) && ray_r > effective_space_skip_radius_for_ray && subsidiary_sources.empty() && !dark_matter_present) {
							const auto skip_origin = RaytraceCommon::spherical_to_cartesian(static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi));
							if (RaytraceCommon::attempt_analytic_space_skip(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, effective_space_skip_radius_for_ray, escape_r_s, m_s)) {
								if (bodies_need_curved_path) {
									const auto skip_hit = BodyRaytracer::evaluate_3d_body_segment(skip_origin, RaytraceCommon::spherical_to_cartesian(static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi)), bodies, params, body_candidates);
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

						const double cur_r_d = static_cast<double>(ray_r);
						const double cur_th_d = static_cast<double>(ray_theta);
						const double cur_ph_d = static_cast<double>(ray_phi);
						const double r_scale = std::max(cur_r_d - rh, 0.02 * m);
						const double smooth_dt = params.step_size_factor * std::sqrt(cur_r_d * r_scale);
						const double far_field_factor = 1.0 + (params.far_field_step_scale - 1.0) * std::clamp((cur_r_d - 20.0 * rh) / std::max(80.0 * rh, 1e-9), 0.0, 1.0);
						double subsidiary_horizon_guard = 1.0;
						if (!subsidiary_sources.empty()) {
							const auto ray_cartesian_pos = RaytraceCommon::spherical_to_cartesian(cur_r_d, cur_th_d, cur_ph_d);
							double nearest_horizon_ratio = 1e30;
							for (const auto& subsidiary_source : subsidiary_sources) {
								nearest_horizon_ratio = std::min(nearest_horizon_ratio, subsidiary_source.horizon_ratio(ray_cartesian_pos));
							}
							subsidiary_horizon_guard = std::clamp(nearest_horizon_ratio / 8.0, 0.03, 1.0);
						}
						double dt_magnitude = std::clamp(smooth_dt * far_field_factor, params.min_step_size, params.max_step_size * params.far_field_step_scale) * subsidiary_horizon_guard;
						if (dark_matter_present) {
							dt_magnitude = std::min(dt_magnitude, DarkMatter::DarkMatterLensing::step_limit(params.dark_matter, RaytraceCommon::spherical_to_cartesian(cur_r_d, cur_th_d, cur_ph_d)));
						}
						const Scalar dt = static_cast<Scalar>(-dt_magnitude);

						const double prev_r = cur_r_d;
						const double prev_theta = cur_th_d;
						const double prev_phi = cur_ph_d;

						RaytraceCommon::step_schwarzschild_null_rk4<Scalar>(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, dt, rs_s);
						if (!isfinite(ray_r) || !isfinite(ray_theta) || !isfinite(ray_phi)) {
							status = PixelFlags::HORIZON_ABSORBED;
							throughput = 0.0;
							break;
						}

						if (dark_matter_present) {
							const auto dark_matter_from = RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi);
							RaytraceCommon::apply_dark_matter_spherical_kick<Scalar>(params, dark_matter_from, ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, dt);
							RaytraceCommon::accumulate_dark_matter_emission(params, dark_matter_from, RaytraceCommon::spherical_to_cartesian(static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi)), accumulated_r, accumulated_g, accumulated_b, throughput);
						}

						if (bodies_need_curved_path && !subsidiary_sources.empty()) {
							MultiSourceTracer::apply_subsidiary_deflection_step<Scalar>(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, dt, subsidiary_sources);
						}

						if (ray_theta < zero_s) {
							ray_theta = -ray_theta;
							ray_phi += pi_s;
							ray_ptheta = -ray_ptheta;
						} else if (ray_theta > pi_s) {
							ray_theta = two_s * pi_s - ray_theta;
							ray_phi += pi_s;
							ray_ptheta = -ray_ptheta;
						}

						const double next_r_d = static_cast<double>(ray_r);
						const double next_th_d = static_cast<double>(ray_theta);
						const double next_ph_d = static_cast<double>(ray_phi);
						const bool inside_body_shell = (next_r_d >= min_body_r && next_r_d <= max_body_r);
						if (bodies_need_curved_path && (inside_body_shell || !subsidiary_sources.empty())) {
							const double seg_x0 = prev_r * std::sin(prev_theta) * std::cos(prev_phi);
							const double seg_y0 = prev_r * std::sin(prev_theta) * std::sin(prev_phi);
							const double seg_z0 = prev_r * std::cos(prev_theta);
							const double seg_x1 = next_r_d * std::sin(next_th_d) * std::cos(next_ph_d);
							const double seg_y1 = next_r_d * std::sin(next_th_d) * std::sin(next_ph_d);
							const double seg_z1 = next_r_d * std::cos(next_th_d);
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
									const auto curr_v = RaytraceCommon::spherical_state_to_cartesian_velocity(next_r_d, next_th_d, next_ph_d, static_cast<double>(ray_pr), static_cast<double>(ray_ptheta), static_cast<double>(ray_pphi));
									const double v_speed = std::sqrt(curr_v[0] * curr_v[0] + curr_v[1] * curr_v[1] + curr_v[2] * curr_v[2]);
									if (v_speed > 1e-12) {
										const std::array<double, 3> bent_v{seg_hit.refracted_dir[0] * v_speed, seg_hit.refracted_dir[1] * v_speed, seg_hit.refracted_dir[2] * v_speed};
										double new_pr = 0.0, new_pth = 0.0, new_pph = 0.0;
										RaytraceCommon::cartesian_velocity_to_spherical_state(next_r_d, next_th_d, next_ph_d, bent_v, new_pr, new_pth, new_pph);
										ray_pr = static_cast<Scalar>(new_pr);
										ray_ptheta = static_cast<Scalar>(new_pth);
										ray_pphi = static_cast<Scalar>(new_pph);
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
								RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi), RaytraceCommon::spherical_to_cartesian(next_r_d, next_th_d, next_ph_d),
								lz_d / std::max(std::abs(E_cons), 1e-12),
								accumulated_r, accumulated_g, accumulated_b, throughput, redshift_rec, status
							);
						}
						RaytraceCommon::accumulate_jet_segment(params, RaytraceCommon::spherical_to_cartesian(prev_r, prev_theta, prev_phi), RaytraceCommon::spherical_to_cartesian(next_r_d, next_th_d, next_ph_d), accumulated_r, accumulated_g, accumulated_b, throughput, status);
						if (has_accretion_disk && !RaytraceCommon::uses_fishbone_moncrief_disk(params) && (prev_theta - mid_plane) * (next_th_d - mid_plane) <= 0.0) {
							const double d_th_span = std::abs(next_th_d - prev_theta);
							const double s_cross = (d_th_span > 1e-12) ? std::clamp(std::abs(prev_theta - mid_plane) / d_th_span, 0.0, 1.0) : 0.5;
							const double r_cross = prev_r + s_cross * (next_r_d - prev_r);
							const double phi_cross = prev_phi + s_cross * (next_ph_d - prev_phi);

							if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
								const double l_over_e = lz_d / std::max(std::abs(E_cons), 1e-12);
								RaytraceCommon::accumulate_thin_disk_crossing(
									params, primary_disk, m, 0.0, disk_inner, disk_outer,
									r_cross, phi_cross, l_over_e, turbulence_aa_factor,
									accumulated_r, accumulated_g, accumulated_b, throughput, redshift_rec, status
								);
							}
						}
					}

					if (has_event_horizon && (status & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && ray_r < static_cast<Scalar>(3.0) * rs_s) {
						throughput = 0.0;
					}

					if (status & PixelFlags::CELESTIAL_HIT || throughput > 0.01) {
						const auto exit_direction_s = RaytraceCommon::schwarzschild_travel_direction(ray_r, ray_theta, ray_phi, ray_pr, ray_ptheta, ray_pphi, rs_s);
						const std::array<double, 3> exit_direction{static_cast<double>(exit_direction_s[0]), static_cast<double>(exit_direction_s[1]), static_cast<double>(exit_direction_s[2])};
						bool exit_body_hit = false;
						std::array<double, 3> sky_exit_dir = exit_direction;
						if (bodies_need_curved_path) {
							const auto exit_origin = RaytraceCommon::spherical_to_cartesian(static_cast<double>(ray_r), static_cast<double>(ray_theta), static_cast<double>(ray_phi));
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

	template <typename Scalar>
	static void dispatch_simd_impl(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr,
		std::span<const uint8_t> skip_tile_mask = {}
	) noexcept {
		using Traits = Core::SimdBundleTraits<Scalar>;
		using Bundle = typename Traits::Bundle;
		constexpr size_t BundleWidth = Traits::Width;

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

		const Scalar zero_s = static_cast<Scalar>(0);
		const Scalar one_s = static_cast<Scalar>(1);
		const Scalar two_s = static_cast<Scalar>(2);
		const Scalar half_s = static_cast<Scalar>(0.5);
		const Scalar pi_s = std::numbers::pi_v<Scalar>;

		const uint32_t metric_id = params.metric_type;
		const bool is_wormhole = (metric_id == 8);
		const bool is_warp = (metric_id == 9);
		const bool is_sds_lambda = (metric_id == 6) && (std::abs(params.cosmological_lambda) > 1e-18);
		const bool is_flat = (metric_id == 0) || (!is_wormhole && !is_warp && !is_sds_lambda && metric_id != 7 && metric_id != 10 && metric_id != 11 && metric_id != 12 && params.metric_mass <= 0.0);
		const bool has_accretion_disk = !is_flat && (metric_id == 1 || metric_id == 2 || metric_id == 3 || metric_id == 4 || metric_id == 5);
		const bool has_event_horizon = (!is_wormhole && !is_warp && !is_flat);

		const Scalar m = is_flat ? zero_s : static_cast<Scalar>(std::max(params.metric_mass, 1e-4));
		const bool spin_metric = (metric_id == 2U || metric_id == 3U || metric_id == 5U);
		const bool charge_metric = (metric_id == 4U || metric_id == 5U);
		const Scalar a_spin = spin_metric ? static_cast<Scalar>(std::clamp(params.metric_spin, -0.999 * static_cast<double>(m), 0.999 * static_cast<double>(m))) : zero_s;
		const Scalar charge_s = charge_metric ? static_cast<Scalar>(params.metric_charge) : zero_s;
		const Scalar charge_sq = charge_s * charge_s;
		const Scalar rs = two_s * m;
		const Scalar rh = (std::abs(a_spin) > Traits::spin_epsilon || charge_sq > Traits::charge_epsilon * m * m)
			? (m + std::sqrt(std::max(m * m - a_spin * a_spin - charge_sq, zero_s)))
			: rs;
		const Scalar aspect = static_cast<Scalar>(width) / static_cast<Scalar>(height);

		const auto primary_disk = AccretionDiskModel::resolve_primary_profile(params);
		const Scalar isco = (std::abs(a_spin) > Traits::spin_epsilon)
			? static_cast<Scalar>(RaytraceCommon::kerr_isco_radius(static_cast<double>(m), static_cast<double>(a_spin)))
			: (static_cast<Scalar>(6) * m);
		const Scalar disk_inner = isco * static_cast<Scalar>(std::max(primary_disk.inner_radius_scale, 1.0f));
		const Scalar disk_outer = std::max(static_cast<Scalar>(primary_disk.outer_radius_mass_units) * m, disk_inner * static_cast<Scalar>(1.05));

		const Scalar fwd_x = static_cast<Scalar>(params.tetrad_e1[1]), fwd_y = static_cast<Scalar>(params.tetrad_e1[2]), fwd_z = static_cast<Scalar>(params.tetrad_e1[3]);
		const Scalar rgt_x = static_cast<Scalar>(params.tetrad_e2[1]), rgt_y = static_cast<Scalar>(params.tetrad_e2[2]), rgt_z = static_cast<Scalar>(params.tetrad_e2[3]);
		const Scalar up_x  = static_cast<Scalar>(params.tetrad_e3[1]), up_y  = static_cast<Scalar>(params.tetrad_e3[2]), up_z  = static_cast<Scalar>(params.tetrad_e3[3]);

		const bool space_skip_enabled = (params.render_flags & RenderFlags::SPACE_SKIP_ENABLED) != 0U;
		const Scalar effective_space_skip_radius = has_accretion_disk
			? std::max(static_cast<Scalar>(params.space_skip_radius_scale) * m, disk_outer * static_cast<Scalar>(1.05))
			: std::max(static_cast<Scalar>(params.space_skip_radius_scale) * m, rh * two_s);

		const bool lod_active_simd = (params.render_flags & RenderFlags::USE_LOD_SYSTEM) != 0U && params.lod_distance_threshold > 0.0;
		const double r_obs_pre = std::max(params.observer_position[1], std::max(static_cast<double>(rh) * 1.02, 1e-6));
		const uint32_t effective_max_steps_simd = (lod_active_simd && r_obs_pre > params.lod_distance_threshold)
			? std::min(params.max_integration_steps, params.lod_reduced_steps)
			: params.max_integration_steps;

		const Scalar r_obs = static_cast<Scalar>(r_obs_pre);
		const Scalar theta_obs = std::clamp(static_cast<Scalar>(params.observer_position[2]), static_cast<Scalar>(0.001), pi_s - static_cast<Scalar>(0.001));
		const Scalar phi_obs = static_cast<Scalar>(params.observer_position[3]);

		const double angular_pixel_size_simd = params.field_of_view_rad / std::max(static_cast<double>(width), 1.0);
		const double bh_angular_diameter_simd = (2.0 * static_cast<double>(rh)) / r_obs_pre;
		const double turbulence_aa_factor_simd = std::clamp(bh_angular_diameter_simd / std::max(angular_pixel_size_simd * 24.0, 1e-9), 0.0, 1.0);

		const Scalar sin_to = std::sin(theta_obs);
		const Scalar cos_to = std::cos(theta_obs);
		const Scalar sin_po = std::sin(phi_obs);
		const Scalar cos_po = std::cos(phi_obs);

		const Scalar er_x = sin_to * cos_po, er_y = sin_to * sin_po, er_z = cos_to;
		const Scalar eth_x = cos_to * cos_po, eth_y = cos_to * sin_po, eth_z = -sin_to;
		const Scalar eph_x = -sin_po, eph_y = cos_po, eph_z = zero_s;

		const Scalar factor_obs = std::max(one_s - rs / r_obs, Traits::obs_factor_epsilon);
		const Scalar sqrt_factor_obs = std::sqrt(factor_obs);

		const auto proj_mode = static_cast<Observer::ProjectionMode>(params.projection_mode);
		const double fov_rad = params.field_of_view_rad;

		auto render_simd_rect = [&](size_t x_start, size_t x_end, size_t y_start, size_t y_end) noexcept {
			for (size_t y = y_start; y < y_end; ++y) {
				if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
				if (params.interlace_mode != 0U && (y & size_t{1}) != static_cast<size_t>(params.interlace_phase & 1U)) continue;
				if (y < rows.first || y >= rows.last) continue;
				const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
				const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
				const Scalar v_raw = one_s - (static_cast<Scalar>(y) + half_s) / static_cast<Scalar>(height) * two_s;
				const Scalar v_norm = (preserve_allsky && aspect > two_s) ? (v_raw * (two_s / aspect)) : v_raw;

				const bool checkerboard_active = (params.render_flags & RenderFlags::CHECKERBOARD_2X) != 0U;
				const size_t cb_phase = (params.render_flags & RenderFlags::CHECKERBOARD_PHASE) != 0U ? 1U : 0U;

				for (size_t x = x_start; x < x_end; x += BundleWidth) {
					Bundle bundle;
					const size_t lanes = std::min(BundleWidth, x_end - x);

					if (is_flat) {
						for (size_t l = 0; l < lanes; ++l) {
							const size_t cur_x = x + l;
							if (checkerboard_active && (((cur_x + y + cb_phase) & size_t{1}) != 0U)) {
								continue;
							}
							const Scalar u_base = (static_cast<Scalar>(cur_x) + half_s) / static_cast<Scalar>(width) * two_s - one_s;
							const Scalar u_norm = is_allsky
								? ((preserve_allsky && aspect < two_s) ? (u_base * aspect * half_s) : u_base)
								: (u_base * aspect);

							const auto n_local = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
								proj_mode, static_cast<double>(u_norm), static_cast<double>(v_norm), fov_rad
							), params.observer_boost);

							const double ray_dir_x = n_local[0] * static_cast<double>(fwd_x) + n_local[2] * static_cast<double>(rgt_x) + n_local[1] * static_cast<double>(up_x);
							const double ray_dir_y = n_local[0] * static_cast<double>(fwd_y) + n_local[2] * static_cast<double>(rgt_y) + n_local[1] * static_cast<double>(up_y);
							const double ray_dir_z = n_local[0] * static_cast<double>(fwd_z) + n_local[2] * static_cast<double>(rgt_z) + n_local[1] * static_cast<double>(up_z);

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

					std::array<Scalar, BundleWidth> accum_r{};
					std::array<Scalar, BundleWidth> accum_g{};
					std::array<Scalar, BundleWidth> accum_b{};
					std::array<Scalar, BundleWidth> throughput{};
					std::array<Scalar, BundleWidth> redshift_rec{};
					throughput.fill(one_s);
					redshift_rec.fill(one_s);
					std::array<uint32_t, BundleWidth> status{};
					std::array<uint32_t, BundleWidth> iters{};
					std::array<bool, BundleWidth> lane_skip{};

					for (size_t l = 0; l < BundleWidth; ++l) {
						if (l < lanes) {
							const size_t cur_x = x + l;
							if (checkerboard_active && (((cur_x + y + cb_phase) & size_t{1}) != 0U)) {
								lane_skip[l] = true;
								bundle.x0[l] = zero_s;
								bundle.x1[l] = r_obs;
								bundle.x2[l] = theta_obs;
								bundle.x3[l] = phi_obs;
								bundle.p0[l] = one_s;
								bundle.p1[l] = zero_s;
								bundle.p2[l] = zero_s;
								bundle.p3[l] = zero_s;
								bundle.active_mask[l] = false;
								continue;
							}
							const Scalar u_base = (static_cast<Scalar>(cur_x) + half_s) / static_cast<Scalar>(width) * two_s - one_s;
							const Scalar u_norm = is_allsky
								? ((preserve_allsky && aspect < two_s) ? (u_base * aspect * half_s) : u_base)
								: (u_base * aspect);

							const auto n_local_d = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(
								proj_mode, static_cast<double>(u_norm), static_cast<double>(v_norm), fov_rad
							), params.observer_boost);
							const std::array<Scalar, 3> n_local{
								static_cast<Scalar>(n_local_d[0]),
								static_cast<Scalar>(n_local_d[1]),
								static_cast<Scalar>(n_local_d[2])
							};

							const Scalar ray_dir_x = n_local[0] * fwd_x + n_local[2] * rgt_x + n_local[1] * up_x;
							const Scalar ray_dir_y = n_local[0] * fwd_y + n_local[2] * rgt_y + n_local[1] * up_y;
							const Scalar ray_dir_z = n_local[0] * fwd_z + n_local[2] * rgt_z + n_local[1] * up_z;

							const Scalar n_r = ray_dir_x * er_x + ray_dir_y * er_y + ray_dir_z * er_z;
							const Scalar n_th = ray_dir_x * eth_x + ray_dir_y * eth_y + ray_dir_z * eth_z;
							const Scalar n_ph = ray_dir_x * eph_x + ray_dir_y * eph_y + ray_dir_z * eph_z;

							bundle.x0[l] = zero_s;
							bundle.x1[l] = r_obs;
							bundle.x2[l] = theta_obs;
							bundle.x3[l] = phi_obs;

							bundle.p0[l] = one_s / factor_obs;
							bundle.p1[l] = -n_r;
							bundle.p2[l] = -n_th / (r_obs * sqrt_factor_obs);
							bundle.p3[l] = -n_ph / (r_obs * sin_to * sqrt_factor_obs);

							const Scalar lane_lz = bundle.p3[l] * (r_obs * r_obs * sin_to * sin_to);
							const Scalar lane_eta = (r_obs * r_obs * bundle.p2[l]) * (r_obs * r_obs * bundle.p2[l]) + lane_lz * lane_lz * (cos_to * cos_to) / std::max(sin_to * sin_to, Traits::carter_sin2_epsilon);
							const auto lane_phase = Optics::CarterPhaseClassifier<Scalar>::classify(m, zero_s, r_obs, rh, disk_outer, lane_lz, lane_eta, bundle.p1[l] < zero_s);
							if (lane_phase.phase == Optics::GeodesicPhaseClass::CertainAbsorption) {
								status[l] = PixelFlags::HORIZON_ABSORBED;
								throughput[l] = zero_s;
								bundle.active_mask[l] = false;
							} else {
								bundle.active_mask[l] = true;
							}
						} else {
							bundle.x0[l] = zero_s;
							bundle.x1[l] = r_obs;
							bundle.x2[l] = theta_obs;
							bundle.x3[l] = phi_obs;
							bundle.p0[l] = one_s;
							bundle.p1[l] = zero_s;
							bundle.p2[l] = zero_s;
							bundle.p3[l] = zero_s;
							bundle.active_mask[l] = false;
						}
					}

					const uint32_t step_limit = effective_max_steps_simd;
					for (uint32_t step = 0; step < step_limit && bundle.active_mask.any(); ++step) {
						for (size_t l = 0; l < lanes; ++l) {
							if (bundle.active_mask[l]) {
								iters[l] = step + 1;
								const Scalar delta_k = bundle.x1[l] * bundle.x1[l] - two_s * m * bundle.x1[l] + a_spin * a_spin + charge_sq;
								if (has_event_horizon && (bundle.x1[l] <= rh * static_cast<Scalar>(1.0001) || delta_k <= zero_s)) {
									status[l] |= PixelFlags::HORIZON_ABSORBED;
									throughput[l] = zero_s;
									bundle.active_mask[l] = false;
								} else if (bundle.x1[l] >= static_cast<Scalar>(params.escape_radius)) {
									status[l] |= PixelFlags::CELESTIAL_HIT;
									bundle.active_mask[l] = false;
								}
							}
						}

						if (!bundle.active_mask.any()) break;

						if (space_skip_enabled) {
							for (size_t l = 0; l < lanes; ++l) {
								if (bundle.active_mask[l] && bundle.x1[l] > effective_space_skip_radius) {
									static_cast<void>(RaytraceCommon::attempt_analytic_space_skip(bundle.x1[l], bundle.x2[l], bundle.x3[l], bundle.p1[l], bundle.p2[l], bundle.p3[l], effective_space_skip_radius, static_cast<Scalar>(params.escape_radius), m));
								}
							}
						}

						for (size_t l = 0; l < BundleWidth; ++l) {
							if (bundle.active_mask[l]) {
								const Scalar r_scale = std::max(bundle.x1[l] - rh, static_cast<Scalar>(0.02) * m);
								const Scalar smooth_dt = static_cast<Scalar>(params.step_size_factor) * std::sqrt(bundle.x1[l] * r_scale);
								const Scalar far_field_factor = one_s + (static_cast<Scalar>(params.far_field_step_scale) - one_s) * std::clamp((bundle.x1[l] - static_cast<Scalar>(20) * rh) / std::max(static_cast<Scalar>(80) * rh, Traits::far_field_denom_epsilon), zero_s, one_s);
								bundle.step_size[l] = -std::clamp(smooth_dt * far_field_factor, static_cast<Scalar>(params.min_step_size), static_cast<Scalar>(params.max_step_size) * static_cast<Scalar>(params.far_field_step_scale));
							} else {
								bundle.step_size[l] = static_cast<Scalar>(-0.01);
							}
						}

						std::array<Scalar, BundleWidth> prev_r{};
						std::array<Scalar, BundleWidth> prev_th{};
						std::array<Scalar, BundleWidth> prev_phi{};
						for (size_t l = 0; l < BundleWidth; ++l) {
							prev_r[l] = bundle.x1[l];
							prev_th[l] = bundle.x2[l];
							prev_phi[l] = bundle.x3[l];
						}

						bundle.step_schwarzschild_null(m, static_cast<Scalar>(params.escape_radius), one_s, one_s);

						for (size_t l = 0; l < lanes; ++l) {
							if (bundle.horizon_mask[l]) {
								status[l] |= PixelFlags::HORIZON_ABSORBED;
								throughput[l] = zero_s;
							}
							if (bundle.celestial_mask[l]) {
								status[l] |= PixelFlags::CELESTIAL_HIT;
							}
						}

						const Scalar mid_plane = pi_s * half_s;
						for (size_t l = 0; l < lanes; ++l) {
							if (has_accretion_disk && throughput[l] > static_cast<Scalar>(0.01) && ((prev_th[l] - mid_plane) * (bundle.x2[l] - mid_plane) <= zero_s)) {
								const Scalar d_th_span = std::abs(bundle.x2[l] - prev_th[l]);
								const Scalar s_cross = (d_th_span > Traits::obs_factor_epsilon) ? std::clamp(std::abs(prev_th[l] - mid_plane) / d_th_span, zero_s, one_s) : half_s;
								const Scalar r_cross = prev_r[l] + s_cross * (bundle.x1[l] - prev_r[l]);
								const Scalar phi_cross = prev_phi[l] + s_cross * (bundle.x3[l] - prev_phi[l]);

								if (primary_disk.enabled > 0.5f && r_cross >= disk_inner && r_cross <= disk_outer) {
									status[l] |= PixelFlags::ACCRETION_DISK_HIT;

									const Scalar sin_cross = std::sin(bundle.x2[l]);
									const double l_over_e = static_cast<double>(bundle.p3[l] * (bundle.x1[l] * bundle.x1[l] * std::max(sin_cross * sin_cross, Traits::obs_factor_epsilon)));
									const double g_doppler = AccretionDiskModel::redshift_at(static_cast<double>(m), 0.0, static_cast<double>(r_cross), l_over_e);
									redshift_rec[l] = static_cast<Scalar>(g_doppler);

									const auto shaded = AccretionDiskModel::shade(primary_disk, DiskSurfacePoint{
										.mass = static_cast<double>(m), .spin = 0.0, .inner_radius = static_cast<double>(disk_inner), .outer_radius = static_cast<double>(disk_outer),
										.radius = static_cast<double>(r_cross), .azimuth = static_cast<double>(phi_cross), .redshift = g_doppler,
										.time = params.time, .detail_scale = turbulence_aa_factor_simd,
										.spectral_lut_enabled = (params.spectral_lut_enabled != 0U),
										.spectral_lut_size = params.spectral_lut_size
									});
									const auto& disk_rgb = shaded.radiance;
									const Scalar alpha_opacity = static_cast<Scalar>(shaded.opacity);

									accum_r[l] += throughput[l] * static_cast<Scalar>(disk_rgb[0]);
									accum_g[l] += throughput[l] * static_cast<Scalar>(disk_rgb[1]);
									accum_b[l] += throughput[l] * static_cast<Scalar>(disk_rgb[2]);
									throughput[l] *= (one_s - alpha_opacity);
								}
							}
						}
					}

					for (size_t l = 0; l < lanes; ++l) {
						if (lane_skip[l]) {
							continue;
						}
						if (has_event_horizon && (status[l] & (PixelFlags::HORIZON_ABSORBED | PixelFlags::CELESTIAL_HIT)) == 0U && bundle.x1[l] < static_cast<Scalar>(3) * rs) {
							throughput[l] = zero_s;
						}
						if ((status[l] & PixelFlags::CELESTIAL_HIT) != 0U || throughput[l] > static_cast<Scalar>(0.01)) {
							const auto exit_direction = RaytraceCommon::schwarzschild_travel_direction(bundle.x1[l], bundle.x2[l], bundle.x3[l], bundle.p1[l], bundle.p2[l], bundle.p3[l], rs);
							const auto sky_rgb = RaytraceCommon::compute_sky_radiance(static_cast<double>(exit_direction[0]), static_cast<double>(exit_direction[1]), static_cast<double>(exit_direction[2]), params);
							accum_r[l] += throughput[l] * static_cast<Scalar>(sky_rgb[0]);
							accum_g[l] += throughput[l] * static_cast<Scalar>(sky_rgb[1]);
							accum_b[l] += throughput[l] * static_cast<Scalar>(sky_rgb[2]);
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
								.redshift = static_cast<float>(redshift_rec[l]),
								.affine_parameter = static_cast<float>(iters[l]) * 0.05f,
								.status_flags = status[l],
								.iterations_used = iters[l]
							};
						}
					}
				}
			}
		};

		const bool adaptive_prepass_enabled = (params.render_flags & RenderFlags::ADAPTIVE_TILE_PREPASS) != 0U;
		const double aspect_d = static_cast<double>(aspect);
		const double rh_d = static_cast<double>(rh);
		const double m_d = static_cast<double>(m);
		const double fwd_xd = static_cast<double>(fwd_x), fwd_yd = static_cast<double>(fwd_y), fwd_zd = static_cast<double>(fwd_z);
		const double rgt_xd = static_cast<double>(rgt_x), rgt_yd = static_cast<double>(rgt_y), rgt_zd = static_cast<double>(rgt_z);
		const double up_xd = static_cast<double>(up_x), up_yd = static_cast<double>(up_y), up_zd = static_cast<double>(up_z);
		const double er_xd = static_cast<double>(er_x), er_yd = static_cast<double>(er_y), er_zd = static_cast<double>(er_z);
		const double eth_xd = static_cast<double>(eth_x), eth_yd = static_cast<double>(eth_y), eth_zd = static_cast<double>(eth_z);
		const double eph_xd = static_cast<double>(eph_x), eph_yd = static_cast<double>(eph_y), eph_zd = static_cast<double>(eph_z);
		const double sin_tod = static_cast<double>(sin_to), cos_tod = static_cast<double>(cos_to);
		const double sin_pod = static_cast<double>(sin_po), cos_pod = static_cast<double>(cos_po);

		auto compute_tile_ray_direction = [&](size_t px, size_t py) noexcept -> std::array<double, 3> {
			const bool is_allsky = (proj_mode == Observer::ProjectionMode::Equirectangular360 || proj_mode == Observer::ProjectionMode::HammerAitoff);
			const bool preserve_allsky = is_allsky && ((params.render_flags & RenderFlags::ALLSKY_PRESERVE_ASPECT) != 0U);
			const double v_raw = 1.0 - (static_cast<double>(py) + 0.5) / static_cast<double>(height) * 2.0;
			const double v_norm = (preserve_allsky && aspect_d > 2.0) ? (v_raw * (2.0 / aspect_d)) : v_raw;
			const double u_base = (static_cast<double>(px) + 0.5) / static_cast<double>(width) * 2.0 - 1.0;
			const double u_norm = is_allsky
				? ((preserve_allsky && aspect_d < 2.0) ? (u_base * aspect_d * 0.5) : u_base)
				: (u_base * aspect_d);
			const auto n_local = Observer::apply_observer_boost(Observer::CameraProjector<double>::compute_ray_direction(proj_mode, u_norm, v_norm, fov_rad), params.observer_boost);
			return {
				n_local[0] * fwd_xd + n_local[2] * rgt_xd + n_local[1] * up_xd,
				n_local[0] * fwd_yd + n_local[2] * rgt_yd + n_local[1] * up_yd,
				n_local[0] * fwd_zd + n_local[2] * rgt_zd + n_local[1] * up_zd
			};
		};

		auto tile_is_pure_far_field_sky = [&](size_t x0, size_t x1, size_t y0, size_t y1) noexcept -> bool {
			if (!adaptive_prepass_enabled || has_accretion_disk || r_obs_pre < 160.0 * rh_d) {
				return false;
			}
			const size_t mid_x = (x0 + x1) / 2;
			const size_t mid_y = (y0 + y1) / 2;
			const std::array<std::pair<size_t, size_t>, 5> sample_pts{{{x0, y0}, {x1 - 1, y0}, {x0, y1 - 1}, {x1 - 1, y1 - 1}, {mid_x, mid_y}}};
			for (const auto& pt : sample_pts) {
				const auto dir = compute_tile_ray_direction(pt.first, pt.second);
				const double radial_component = dir[0] * er_xd + dir[1] * er_yd + dir[2] * er_zd;
				const double lateral_a = dir[0] * eth_xd + dir[1] * eth_yd + dir[2] * eth_zd;
				const double lateral_b = dir[0] * eph_xd + dir[1] * eph_yd + dir[2] * eph_zd;
				const double impact_parameter = r_obs_pre * std::sqrt(std::max(lateral_a * lateral_a + lateral_b * lateral_b, 1e-30));
				if (radial_component > -0.05 || impact_parameter < 150.0 * rh_d) {
					return false;
				}
			}
			return true;
		};

		auto fill_tile_with_analytic_sky = [&](size_t x0, size_t x1, size_t y0, size_t y1) noexcept {
			const double obs_x = r_obs_pre * sin_tod * cos_pod;
			const double obs_y = r_obs_pre * sin_tod * sin_pod;
			const double obs_z = r_obs_pre * cos_tod;
			for (size_t y = y0; y < y1; ++y) {
				if (y < rows.first || y >= rows.last) continue;
				for (size_t x = x0; x < x1; ++x) {
					const size_t idx = (y - rows.first) * width + x;
					if (idx >= output_framebuffer.size()) continue;
					const auto dir = compute_tile_ray_direction(x, y);
					std::array<double, 3> deflected_dir = dir;
					if (m_d > 1e-6) {
						const double proj = obs_x * dir[0] + obs_y * dir[1] + obs_z * dir[2];
						const double bx = obs_x - proj * dir[0];
						const double by = obs_y - proj * dir[1];
						const double bz = obs_z - proj * dir[2];
						const double b_sq = bx * bx + by * by + bz * bz;
						if (b_sq > 1e-12) {
							const double b_len = std::sqrt(b_sq);
							const double alpha = (4.0 * m_d / b_len) * (1.0 + (15.0 * std::numbers::pi / 16.0) * (m_d / b_len));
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

	static void dispatch_fp64_simd(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr,
		std::span<const uint8_t> skip_tile_mask = {}
	) noexcept {
		dispatch_simd_impl<double>(params, output_framebuffer, pool, cancel_flag, stage_stats, skip_tile_mask);
	}

	static void dispatch_fp32_simd(
		const GpuCameraPushConstants& params,
		std::span<GpuPixelOutput> output_framebuffer,
		Core::ThreadPool* pool = nullptr,
		const std::atomic<bool>* cancel_flag = nullptr,
		RenderStageStats* stage_stats = nullptr,
		std::span<const uint8_t> skip_tile_mask = {}
	) noexcept {
		dispatch_simd_impl<float>(params, output_framebuffer, pool, cancel_flag, stage_stats, skip_tile_mask);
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
		Optics::EarthTextureLoader::instance().trim_when_idle(EarthTextureRequirements::gather(bodies).any());
		const bool requires_exact_kerr = requires_exact_metric_path(params);
		bool has_spacetime_sources = false;
		for (const auto& b : bodies) {
			if (b.preset_3d == 8U) {
				has_spacetime_sources = true;
				break;
			}
		}
		if (has_spacetime_sources || HydroDiskShader::requires_scalar_pipeline(params.hydro_disk) || params.jet.enabled > 0.5f || DarkMatter::DarkMatterLensing::is_active(params.dark_matter) || params.metric_type >= 7U || requires_exact_kerr || Observer::has_observer_boost(params.observer_boost) || (params.render_flags & RenderFlags::USE_SCALAR_PIPELINE)) {
			dispatch_scalar_impl<float>(params, output_framebuffer, bodies, pool, cancel_flag);
			return;
		}
		if (bodies.empty()) {
			dispatch_fp32_simd(params, output_framebuffer, pool, cancel_flag, stage_stats);
			return;
		}
		const auto cull = BodyRaytracer::compute_body_screen_tiles(params, bodies);
		if (stage_stats != nullptr) {
			stage_stats->body_tile_count.store(cull.marked_tile_count, std::memory_order_relaxed);
			stage_stats->total_tile_count.store(cull.total_tile_count, std::memory_order_relaxed);
		}
		if (cull.marked_tile_count == 0) {
			dispatch_fp32_simd(params, output_framebuffer, pool, cancel_flag, stage_stats);
			return;
		}
		dispatch_fp32_simd(params, output_framebuffer, pool, cancel_flag, stage_stats, cull.tile_mask);
		if (cancel_flag && cancel_flag->load(std::memory_order_relaxed)) return;
		dispatch_scalar_impl<float>(params, output_framebuffer, bodies, pool, cancel_flag, cull.tile_mask, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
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
		if (params.sky.enabled != 0U && params.sky_background_source == 0U && params.sky_cache_enabled != 0U && params.sky.dynamic_motion == 0U) {
			static_cast<void>(ProceduralSkyCache::instance().try_acquire(params.sky.to_settings(), params.sky_cache_resolution));
		}
		const bool requires_exact_kerr = requires_exact_metric_path(params);
		bool has_spacetime_sources = false;
		for (const auto& b : bodies) {
			if (b.preset_3d == 8U) {
				has_spacetime_sources = true;
				break;
			}
		}
		if (has_spacetime_sources || HydroDiskShader::requires_scalar_pipeline(params.hydro_disk) || params.jet.enabled > 0.5f || DarkMatter::DarkMatterLensing::is_active(params.dark_matter) || params.metric_type >= 7U) {
			dispatch_scalar_impl<double>(params, output_framebuffer, bodies, pool, cancel_flag);
			return;
		}
		if (requires_exact_kerr || Observer::has_observer_boost(params.observer_boost) || (params.render_flags & RenderFlags::USE_SCALAR_PIPELINE)) {
			dispatch_scalar_impl<double>(params, output_framebuffer, bodies, pool, cancel_flag);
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
		dispatch_scalar_impl<double>(params, output_framebuffer, bodies, pool, cancel_flag, cull.tile_mask, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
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
		if (params.sky.enabled != 0U && params.sky_background_source == 0U && params.sky_cache_enabled != 0U && params.sky.dynamic_motion == 0U) {
			static_cast<void>(ProceduralSkyCache::instance().try_acquire(params.sky.to_settings(), params.sky_cache_resolution));
		}
		if (bodies.empty()) {
			dispatch_scalar_impl<DoubleSingle>(params, output_framebuffer, bodies, pool, cancel_flag);
			return;
		}
		const auto cull = BodyRaytracer::compute_body_screen_tiles(params, bodies);
		if (stage_stats != nullptr) {
			stage_stats->body_tile_count.store(cull.marked_tile_count, std::memory_order_relaxed);
			stage_stats->total_tile_count.store(cull.total_tile_count, std::memory_order_relaxed);
		}
		dispatch_scalar_impl<DoubleSingle>(params, output_framebuffer, bodies, pool, cancel_flag, {}, cull.tile_offsets, cull.tile_counts, cull.candidate_pool);
	}
};

}
