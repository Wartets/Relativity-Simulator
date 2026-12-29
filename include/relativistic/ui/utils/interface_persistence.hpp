#pragma once

#include "relativistic/observer/camera_projections.hpp"
#include "relativistic/ui/hud/hud_layout_config.hpp"
#include "relativistic/ui/input/input_actions.hpp"
#include "relativistic/ui/schematic/schematic_view_config.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>

namespace Relativistic::UI {

class InterfacePersistence {
public:
	using Entries = std::unordered_map<std::string, std::string>;

	static void write(std::ostream& out, const HudLayoutConfig& hud, const SchematicViewConfig& schematic) {
		emit(out, "hud_layout.toolbar_padding_scale", hud.toolbar_padding_scale);
		emit(out, "hud_layout.auto_arrange", hud.auto_arrange_enabled);
		emit(out, "hud_layout.auto_arrange_spacing", hud.auto_arrange_spacing);
		emit(out, "hud_coordinates.primary", hud.coordinates.primary);
		emit(out, "hud_coordinates.secondary", hud.coordinates.secondary);
		emit(out, "hud_coordinates.secondary_enabled", hud.coordinates.secondary_enabled);
		emit(out, "hud_coordinates.show_axis_labels", hud.coordinates.show_axis_labels);
		visit_toolbar(hud.toolbar_buttons, [&out](const std::string& name, const auto& field) {
			emit(out, "hud_toolbar." + name, field);
		});
		for (size_t i = 0; i < static_cast<size_t>(HudElementId::Count); ++i) {
			const auto id = static_cast<HudElementId>(i);
			const std::string prefix = std::string("hud_element.") + hud_element_storage_key(id) + ".";
			visit_element(hud.element(id), [&out, &prefix](const std::string& name, const auto& field) {
				emit(out, prefix + name, field);
			});
		}
		visit_loading_indicator(hud.loading_indicator, [&out](const std::string& name, const auto& field) {
			emit(out, "hud_loading_indicator." + name, field);
		});
		emit(out, "hud_summary.show_gamepad", hud.show_gamepad_in_summary);
		for (size_t i = 0; i < static_cast<size_t>(InputAction::Count); ++i) {
			const std::string action_key = action_storage_key(static_cast<InputAction>(i));
			emit(out, "hud_summary.keyboard." + action_key, static_cast<bool>(hud.keybind_summary_visible[i]));
			emit(out, "hud_summary.gamepad." + action_key, static_cast<bool>(hud.gamepad_summary_visible[i]));
		}
		visit_schematic(schematic, [&out](const std::string& name, const auto& field) {
			emit(out, "schem_" + name, field);
		});
		write_schematic_overrides(out, schematic);
	}

	static void read(const Entries& entries, HudLayoutConfig& hud, SchematicViewConfig& schematic) {
		ingest_with_fallback(entries, "hud_layout.toolbar_padding_scale", "hud_ext_toolbar_padding_scale", hud.toolbar_padding_scale);
		ingest_with_fallback(entries, "hud_layout.auto_arrange", "hud_ext_auto_arrange", hud.auto_arrange_enabled);
		ingest_with_fallback(entries, "hud_layout.auto_arrange_spacing", "hud_ext_auto_arrange_spacing", hud.auto_arrange_spacing);
		ingest_with_fallback(entries, "hud_coordinates.primary", "hud_coord_primary", hud.coordinates.primary);
		ingest_with_fallback(entries, "hud_coordinates.secondary", "hud_coord_secondary", hud.coordinates.secondary);
		ingest_with_fallback(entries, "hud_coordinates.secondary_enabled", "hud_coord_secondary_enabled", hud.coordinates.secondary_enabled);
		ingest_with_fallback(entries, "hud_coordinates.show_axis_labels", "hud_coord_axis_labels", hud.coordinates.show_axis_labels);
		hud.coordinates.primary = Observer::coordinate_system_from_index(static_cast<uint32_t>(hud.coordinates.primary));
		hud.coordinates.secondary = Observer::coordinate_system_from_index(static_cast<uint32_t>(hud.coordinates.secondary));
		visit_toolbar(hud.toolbar_buttons, [&entries](const std::string& name, auto& field) {
			ingest_with_fallback(entries, "hud_toolbar." + name, "hud_tb_" + name, field);
		});
		for (size_t i = 0; i < static_cast<size_t>(HudElementId::Count); ++i) {
			const auto id = static_cast<HudElementId>(i);
			const std::string named_prefix = std::string("hud_element.") + hud_element_storage_key(id) + ".";
			const std::string legacy_prefix = "hud_ex_" + std::to_string(i) + "_";
			auto& element = hud.element(id);
			visit_element(element, [&entries, &named_prefix, &legacy_prefix](const std::string& name, auto& field) {
				ingest_with_fallback(entries, named_prefix + name, legacy_prefix + name, field);
			});
			element.display_mode = static_cast<HudDisplayMode>(std::min<uint32_t>(static_cast<uint32_t>(element.display_mode), 2U));
			element.decimal_precision = std::clamp(element.decimal_precision, 0, 6);
			element.warning_rule.comparison = static_cast<HudColorRuleComparison>(std::min<uint32_t>(static_cast<uint32_t>(element.warning_rule.comparison), 1U));
			element.critical_rule.comparison = static_cast<HudColorRuleComparison>(std::min<uint32_t>(static_cast<uint32_t>(element.critical_rule.comparison), 1U));
		}
		visit_loading_indicator(hud.loading_indicator, [&entries](const std::string& name, auto& field) {
			ingest(entries, "hud_loading_indicator." + name, field);
		});
		hud.loading_indicator.spinner_radius = std::clamp(hud.loading_indicator.spinner_radius, 4.0f, 40.0f);
		ingest_with_fallback(entries, "hud_summary.show_gamepad", "hud_show_gamepad_in_summary", hud.show_gamepad_in_summary);
		for (size_t i = 0; i < static_cast<size_t>(InputAction::Count); ++i) {
			const std::string action_key = action_storage_key(static_cast<InputAction>(i));
			bool visible = static_cast<bool>(hud.keybind_summary_visible[i]);
			ingest_with_fallback(entries, "hud_summary.keyboard." + action_key, "hud_kbs_" + std::to_string(i), visible);
			hud.keybind_summary_visible[i] = visible;
			bool gp_visible = static_cast<bool>(hud.gamepad_summary_visible[i]);
			ingest_with_fallback(entries, "hud_summary.gamepad." + action_key, "hud_gp_vis_" + std::to_string(i), gp_visible);
			hud.gamepad_summary_visible[i] = gp_visible;
		}
		visit_schematic(schematic, [&entries](const std::string& name, auto& field) {
			ingest(entries, "schem_" + name, field);
		});
		read_schematic_overrides(entries, schematic);
		schematic.projection_mode = static_cast<Observer::ProjectionMode>(std::min<uint32_t>(static_cast<uint32_t>(schematic.projection_mode), 7U));
	}

private:
	template <typename T>
	static void emit(std::ostream& out, const std::string& key, const T& value) {
		if constexpr (std::is_enum_v<T>) {
			out << key << '=' << static_cast<uint32_t>(value) << '\n';
		} else if constexpr (std::is_same_v<T, bool>) {
			out << key << '=' << (value ? 1 : 0) << '\n';
		} else if constexpr (std::is_floating_point_v<T>) {
			out << key << '=' << std::setprecision(9) << value << '\n';
		} else {
			out << key << '=' << value << '\n';
		}
	}

	template <typename T>
	static void ingest(const Entries& entries, const std::string& key, T& target) {
		const auto it = entries.find(key);
		if (it == entries.end()) {
			return;
		}
		const char* text = it->second.c_str();
		if constexpr (std::is_enum_v<T>) {
			target = static_cast<T>(std::strtoul(text, nullptr, 10));
		} else if constexpr (std::is_same_v<T, bool>) {
			target = std::strtoul(text, nullptr, 10) != 0UL;
		} else if constexpr (std::is_floating_point_v<T>) {
			target = static_cast<T>(std::strtod(text, nullptr));
		} else {
			target = static_cast<T>(std::strtoll(text, nullptr, 10));
		}
	}

	template <typename T>
	static void ingest_with_fallback(const Entries& entries, const std::string& primary_key, const std::string& legacy_key, T& target) {
		if (entries.contains(primary_key)) {
			ingest(entries, primary_key, target);
		} else {
			ingest(entries, legacy_key, target);
		}
	}

	[[nodiscard]] static std::string action_storage_key(InputAction action) {
		const std::string_view raw = input_action_name(action);
		std::string key;
		key.reserve(raw.size());
		bool last_underscore = false;
		for (char raw_ch : raw) {
			const auto ch = static_cast<unsigned char>(raw_ch);
			if (std::isalnum(ch) != 0) {
				key.push_back(static_cast<char>(std::tolower(ch)));
				last_underscore = false;
			} else if (!last_underscore && !key.empty()) {
				key.push_back('_');
				last_underscore = true;
			}
		}
		if (!key.empty() && key.back() == '_') {
			key.pop_back();
		}
		return key.empty() ? std::string("unknown_action") : key;
	}

	template <typename LoadingConfig, typename Visitor>
	static void visit_loading_indicator(LoadingConfig& li, Visitor&& visitor) {
		visitor("show_spinner", li.show_spinner);
		visitor("spinner_radius", li.spinner_radius);
		visitor("accent_r", li.accent_color[0]);
		visitor("accent_g", li.accent_color[1]);
		visitor("accent_b", li.accent_color[2]);
		visitor("accent_a", li.accent_color[3]);
	}

	template <typename Rule, typename Visitor>
	static void visit_rule(const std::string& prefix, Rule& rule, Visitor& visitor) {
		visitor(prefix + "enabled", rule.enabled);
		visitor(prefix + "comparison", rule.comparison);
		visitor(prefix + "threshold", rule.threshold);
		visitor(prefix + "r", rule.color[0]);
		visitor(prefix + "g", rule.color[1]);
		visitor(prefix + "b", rule.color[2]);
		visitor(prefix + "a", rule.color[3]);
	}

	template <typename Element, typename Visitor>
	static void visit_element(Element& element, Visitor&& visitor) {
		visitor("nudge_x", element.nudge_x);
		visitor("nudge_y", element.nudge_y);
		visitor("display_mode", element.display_mode);
		visitor("decimal_precision", element.decimal_precision);
		visitor("show_label", element.show_label);
		visitor("horizontal_layout", element.horizontal_layout);
		visitor("draw_priority", element.draw_priority);
		visitor("refresh_interval", element.refresh_interval_seconds);
		visit_rule("warn_", element.warning_rule, visitor);
		visit_rule("crit_", element.critical_rule, visitor);
	}

	template <typename Toolbar, typename Visitor>
	static void visit_toolbar(Toolbar& tb, Visitor&& visitor) {
		visitor("play_pause", tb.play_pause);
		visitor("step", tb.step);
		visitor("reset_view", tb.reset_view);
		visitor("look_at_target_combo", tb.look_at_target_combo);
		visitor("jump_to_target", tb.jump_to_target);
		visitor("camera_mode_combo", tb.camera_mode_combo);
		visitor("hud_master_toggle", tb.hud_master_toggle);
		visitor("screenshot", tb.screenshot);
		visitor("fullscreen_toggle", tb.fullscreen_toggle);
		visitor("gpu_compute_toggle", tb.gpu_compute_toggle);
		visitor("space_skip_toggle", tb.space_skip_toggle);
		visitor("lod_toggle", tb.lod_toggle);
		visitor("exposure_controls", tb.exposure_controls);
		visitor("warp_controls", tb.warp_controls);
		visitor("tonemapper_cycle", tb.tonemapper_cycle);
		visitor("projection_cycle", tb.projection_cycle);
		visitor("skybox_cycle", tb.skybox_cycle);
		visitor("metric_cycle", tb.metric_cycle);
		visitor("integrator_cycle", tb.integrator_cycle);
		visitor("performance_preset_combo", tb.performance_preset_combo);
		visitor("quicksave_quickload", tb.quicksave_quickload);
		visitor("step_controller_cycle", tb.step_controller_cycle);
		visitor("render_distance_toggle", tb.render_distance_toggle);
		visitor("pole_precision_nudge", tb.pole_precision_nudge);
		visitor("coordinate_cycle", tb.coordinate_cycle);
		visitor("arrow_keys_mode_toggle", tb.arrow_keys_mode_toggle);
	}

	template <typename Color4, typename Visitor>
	static void visit_rgba(const std::string& prefix, Color4& c, Visitor&& visitor) {
		visitor(prefix + "_r", c[0]);
		visitor(prefix + "_g", c[1]);
		visitor(prefix + "_b", c[2]);
		visitor(prefix + "_a", c[3]);
	}

	template <typename BhStyle, typename Visitor>
	static void visit_black_hole_style(const std::string& prefix, BhStyle& bh, Visitor&& visitor) {
		visitor(prefix + "_style", bh.horizon_style);
		visit_rgba(prefix + "_fill", bh.fill_color, visitor);
		visit_rgba(prefix + "_out", bh.outline_color, visitor);
		visitor(prefix + "_out_w", bh.outline_thickness);
		visitor(prefix + "_sh_en", bh.show_shadow);
		visit_rgba(prefix + "_sh_col", bh.shadow_color, visitor);
		visitor(prefix + "_sh_w", bh.shadow_thickness);
		visitor(prefix + "_sh_lbl", bh.show_shadow_label);
		visitor(prefix + "_inner", bh.show_inner_horizon);
		visit_rgba(prefix + "_in_col", bh.inner_horizon_color, visitor);
		visitor(prefix + "_photon", bh.show_photon_sphere);
		visit_rgba(prefix + "_ph_col", bh.photon_sphere_color, visitor);
		visitor(prefix + "_ph_w", bh.photon_sphere_thickness);
		visitor(prefix + "_ergo", bh.show_ergosphere);
		visit_rgba(prefix + "_erg_col", bh.ergosphere_color, visitor);
		visitor(prefix + "_erg_fa", bh.ergosphere_fill_alpha);
		visitor(prefix + "_isco", bh.show_isco_ring);
		visit_rgba(prefix + "_isc_col", bh.isco_color, visitor);
		visitor(prefix + "_isc_w", bh.isco_thickness);
		visitor(prefix + "_disk", bh.show_accretion_disk);
		visitor(prefix + "_d_cnt", bh.disk_ring_count);
		visitor(prefix + "_d_therm", bh.disk_use_thermal_colors);
		visit_rgba(prefix + "_d_col", bh.disk_manual_color, visitor);
		visitor(prefix + "_d_op", bh.disk_opacity);
		visitor(prefix + "_d_w", bh.disk_thickness);
		visitor(prefix + "_jet", bh.show_jet_cones);
		visit_rgba(prefix + "_jet_col", bh.jet_color, visitor);
		visitor(prefix + "_spin_ax", bh.show_spin_axis);
		visit_rgba(prefix + "_sp_col", bh.spin_axis_color, visitor);
		visitor(prefix + "_sp_len", bh.spin_axis_length_scale);
		visitor(prefix + "_lbls", bh.show_labels);
		visitor(prefix + "_lbl_h", bh.show_horizon_label);
		visitor(prefix + "_lbl_i", bh.show_isco_label);
		visitor(prefix + "_lbl_d", bh.show_disk_labels);
		visitor(prefix + "_lbl_m", bh.show_mass_in_label);
		visitor(prefix + "_lbl_s", bh.show_spin_in_label);
		visitor(prefix + "_lbl_sc", bh.label_scale);
		visit_rgba(prefix + "_lbl_col", bh.label_color, visitor);
	}

	template <typename JetStyle, typename Visitor>
	static void visit_jet_style(const std::string& prefix, JetStyle& js, Visitor&& visitor) {
		visitor(prefix + "_en", js.enabled);
		visitor(prefix + "_cones", js.show_cones);
		visitor(prefix + "_fl", js.show_field_lines);
		visitor(prefix + "_acc", js.show_acceleration_zone);
		visitor(prefix + "_shk", js.show_shock_rings);
		visitor(prefix + "_cseg", js.cone_segments);
		visitor(prefix + "_fl_n", js.field_line_count);
		visitor(prefix + "_shk_n", js.shock_ring_count);
		visitor(prefix + "_len_sc", js.length_scale);
		visitor(prefix + "_open_deg", js.opening_angle_deg);
		visitor(prefix + "_op", js.opacity);
		visitor(prefix + "_thick", js.line_thickness);
		visitor(prefix + "_tint", js.use_jet_tint);
		visit_rgba(prefix + "_col", js.manual_color, visitor);
		visitor(prefix + "_lbl", js.show_labels);
	}

	template <typename BodyStyle, typename Visitor>
	static void visit_body_style(const std::string& prefix, BodyStyle& bs, Visitor&& visitor) {
		visitor(prefix + "_shape", bs.shape);
		visitor(prefix + "_sstyle", bs.sphere_style);
		visitor(prefix + "_cmode", bs.color_mode);
		visitor(prefix + "_psrc", bs.parameter_source);
		visit_rgba(prefix + "_ucol", bs.uniform_color, visitor);
		visitor(prefix + "_rscale", bs.radius_scale);
		visitor(prefix + "_ptpx", bs.point_pixel_radius);
		visitor(prefix + "_pps", bs.parameter_pixel_scale);
		visitor(prefix + "_minpx", bs.sphere_min_pixel_radius);
		visitor(prefix + "_maxpx", bs.sphere_max_pixel_radius);
		visitor(prefix + "_talpha", bs.translucency_alpha);
		visitor(prefix + "_wrings", bs.wireframe_rings);
		visitor(prefix + "_wsegs", bs.wireframe_segments);
		visitor(prefix + "_tag", bs.show_tag);
		visitor(prefix + "_tag_n", bs.show_name_in_tag);
		visitor(prefix + "_tag_i", bs.show_id_in_tag);
		visitor(prefix + "_tag_m", bs.show_mass_in_tag);
		visitor(prefix + "_tag_v", bs.show_speed_in_tag);
		visit_rgba(prefix + "_tag_col", bs.tag_color, visitor);
		visitor(prefix + "_tag_sc", bs.tag_scale);
		visitor(prefix + "_rings", bs.show_rings);
		visit_rgba(prefix + "_rcol", bs.ring_color, visitor);
		visitor(prefix + "_atmo", bs.show_atmosphere);
		visitor(prefix + "_atmo_op", bs.atmosphere_opacity);
		visitor(prefix + "_oblate", bs.respect_oblateness);
		visitor(prefix + "_orient", bs.respect_orientation);
		visitor(prefix + "_sh_amb", bs.shading.ambient_strength);
		visitor(prefix + "_sh_dif", bs.shading.diffuse_strength);
		visitor(prefix + "_sh_spc", bs.shading.specular_strength);
		visitor(prefix + "_sh_shn", bs.shading.specular_shininess);
		visitor(prefix + "_sh_lmb", bs.shading.limb_darkening_power);
		visitor(prefix + "_sh_trm", bs.shading.shadow_terminator_softness);
		visitor(prefix + "_sh_sec", bs.shading.use_secondary_color_as_shadow);
		visitor(prefix + "_ol_en", bs.outline.enabled);
		visit_rgba(prefix + "_ol_col", bs.outline.color, visitor);
		visitor(prefix + "_ol_w", bs.outline.thickness);
		visitor(prefix + "_ol_gl", bs.outline.glow_enabled);
		visitor(prefix + "_ol_gr", bs.outline.glow_radius);
		visit_rgba(prefix + "_ol_gc", bs.outline.glow_color, visitor);
		visitor(prefix + "_ol_ga", bs.outline.glow_alpha);
		visitor(prefix + "_grad_rad", bs.gradient_radial);
		visitor(prefix + "_grad_ang", bs.gradient_angle_deg);
		visitor(prefix + "_halo_str", bs.halo_strength);
		visit_rgba(prefix + "_halo_col", bs.halo_color, visitor);
		visitor(prefix + "_halo_rf", bs.halo_radius_factor);
	}

	template <typename Schematic, typename Visitor>
	static void visit_schematic(Schematic& s, Visitor&& visitor) {
		visitor("projection_mode", s.projection_mode);
		visitor("human_perspective_mode", s.human_perspective_mode);
		visitor("show_overlay_in_raytraced_view", s.show_overlay_in_raytraced_view);
		visitor("lens_body_overlays_in_raytraced_view", s.lens_body_overlays_in_raytraced_view);
		visitor("show_central_object", s.show_central_object);
		visitor("show_bodies", s.show_bodies);
		visitor("show_dark_matter", s.show_dark_matter);
		visitor("show_jets", s.show_jets);
		visitor("show_light_sources", s.show_light_sources);
		visitor("show_background_grid", s.show_background_grid);
		visitor("show_field_lines", s.show_field_lines);
		visitor("show_trails", s.show_trails);
		visitor("show_orbit_predictions", s.show_orbit_predictions);
		visitor("show_vectors", s.show_vectors);
		visitor("show_tags", s.show_tags);

		visitor("grid_opacity", s.grid_opacity);
		visitor("grid_lat", s.grid_latitude_lines);
		visitor("grid_lon", s.grid_longitude_lines);
		visitor("grid_segs", s.grid_segments);
		visitor("grid_rscale", s.grid_radius_scale);
		visitor("grid_thick", s.grid_thickness);
		visit_rgba("grid_maj_col", s.grid_major_color, visitor);
		visit_rgba("grid_min_col", s.grid_minor_color, visitor);

		visitor("trail_dur", s.trail_duration_seconds);
		visitor("trail_max", s.trail_max_points);
		visitor("trail_dt", s.trail_sample_interval_seconds);
		visitor("trail_fade", s.trail_fade_power);
		visitor("trail_thick", s.trail_line_thickness);
		visitor("trail_use_body_color", s.trail_use_body_color);
		visit_rgba("trail_ucol", s.trail_uniform_color, visitor);

		visitor("pred_segs", s.orbit_prediction_segments);
		visitor("pred_op", s.orbit_prediction_opacity);
		visitor("pred_thick", s.orbit_prediction_thickness);
		visitor("pred_ecc", s.orbit_prediction_max_eccentricity);
		visitor("pred_dur", s.orbit_prediction_duration);
		visitor("pred_sub", s.orbit_prediction_substeps);
		visitor("orbit_prediction_use_nbody", s.orbit_prediction_use_nbody);
		visitor("orbit_prediction_use_body_color", s.orbit_prediction_use_body_color);
		visit_rgba("pred_col", s.orbit_prediction_color, visitor);
		visitor("pred_unc", s.show_orbit_prediction_uncertainty);
		visitor("pred_unc_g", s.orbit_prediction_uncertainty_growth);
		visitor("pred_unc_op", s.orbit_prediction_uncertainty_opacity);

		visit_black_hole_style("bh_central", s.central_black_hole_style, visitor);
		visit_black_hole_style("bh_sub", s.subsidiary_black_hole_style, visitor);
		visit_body_style("body", s.body_style, visitor);

		visitor("dm_en", s.dark_matter_style.enabled);
		visitor("dm_shell", s.dark_matter_style.shell_style);
		visitor("dm_rs", s.dark_matter_style.show_scale_radius);
		visitor("dm_rt", s.dark_matter_style.show_truncation_radius);
		visitor("dm_cnt", s.dark_matter_style.show_density_contours);
		visitor("dm_core", s.dark_matter_style.show_core_marker);
		visitor("dm_cnt_n", s.dark_matter_style.contour_count);
		visitor("dm_wring", s.dark_matter_style.wireframe_rings);
		visitor("dm_wseg", s.dark_matter_style.wireframe_segments);
		visitor("dm_op", s.dark_matter_style.opacity);
		visitor("dm_fop", s.dark_matter_style.fill_opacity);
		visitor("dm_thick", s.dark_matter_style.line_thickness);
		visitor("dm_tint", s.dark_matter_style.use_halo_tint);
		visit_rgba("dm_col", s.dark_matter_style.manual_color, visitor);
		visitor("dm_lbl", s.dark_matter_style.show_labels);
		visitor("dm_lbl_m", s.dark_matter_style.show_mass_in_label);
		visitor("dm_lbl_p", s.dark_matter_style.show_profile_in_label);

		visit_jet_style("jet", s.jet_style, visitor);
		visit_jet_style("jet_sub", s.subsidiary_jet_style, visitor);

		visitor("ls_en", s.light_source_style.enabled);
		visitor("ls_prim", s.light_source_style.show_primary_light);
		visitor("ls_emiss", s.light_source_style.show_emissive_body_lights);
		visitor("ls_rays", s.light_source_style.show_light_rays);
		visitor("ls_ref", s.light_source_style.show_reference_sphere);
		visitor("ls_lbl", s.light_source_style.show_labels);
		visitor("ls_use_col", s.light_source_style.use_light_color);
		visit_rgba("ls_col", s.light_source_style.manual_color, visitor);
		visitor("ls_sz", s.light_source_style.marker_size_px);
		visitor("ls_rop", s.light_source_style.ray_opacity);
		visitor("ls_rcnt", s.light_source_style.ray_count);

		visitor("fl_seed_mode", s.field_lines.seed_mode);
		visitor("fl_force_filter", s.field_lines.force_filter);
		visitor("fl_color_mode", s.field_lines.color_mode);
		visit_rgba("fl_ucol", s.field_lines.uniform_color, visitor);
		visitor("fl_count", s.field_lines.line_count);
		visitor("fl_steps", s.field_lines.steps_per_line);
		visitor("fl_step_sz", s.field_lines.step_size);
		visitor("fl_ext", s.field_lines.extent_scale);
		visitor("fl_op", s.field_lines.opacity);
		visitor("fl_thick", s.field_lines.thickness);
		visitor("fl_arr", s.field_lines.inward_arrows);
		visitor("fl_arr_int", s.field_lines.arrow_interval);
		visitor("fl_arr_sz", s.field_lines.arrow_size_px);

		visitor("off_en", s.offscreen_indicator.enabled);
		visitor("off_shp", s.offscreen_indicator.shape);
		visitor("off_csrc", s.offscreen_indicator.color_source);
		visit_rgba("off_col", s.offscreen_indicator.fixed_color, visitor);
		visitor("off_sz", s.offscreen_indicator.base_size_px);
		visitor("off_scd", s.offscreen_indicator.scale_with_distance);
		visitor("off_min", s.offscreen_indicator.min_size_px);
		visitor("off_max", s.offscreen_indicator.max_size_px);
		visitor("off_fade", s.offscreen_indicator.fade_with_distance);
		visitor("off_fref", s.offscreen_indicator.fade_reference_distance);
		visitor("off_lbl", s.offscreen_indicator.show_label);
		visitor("off_ldist", s.offscreen_indicator.show_distance_in_label);
		visitor("off_marg", s.offscreen_indicator.edge_margin_px);

		for (size_t i = 0; i < s.vectors.size(); ++i) {
			const std::string vp = "vec" + std::to_string(i);
			visitor(vp + "_en", s.vectors[i].enabled);
			visitor(vp + "_plc", s.vectors[i].placement);
			visitor(vp + "_orn", s.vectors[i].orientation_mode);
			visitor(vp + "_fx0", s.vectors[i].fixed_direction[0]);
			visitor(vp + "_fx1", s.vectors[i].fixed_direction[1]);
			visitor(vp + "_fx2", s.vectors[i].fixed_direction[2]);
			visitor(vp + "_lmode", s.vectors[i].length_mode);
			visitor(vp + "_lscale", s.vectors[i].length_scale);
			visitor(vp + "_wlscale", s.vectors[i].world_length_scale);
			visitor(vp + "_log", s.vectors[i].use_log_scaling);
			visitor(vp + "_fix", s.vectors[i].fixed_screen_length);
			visitor(vp + "_minpx", s.vectors[i].min_pixel_length);
			visitor(vp + "_maxpx", s.vectors[i].max_pixel_length);
			visitor(vp + "_lstyle", s.vectors[i].line_style);
			visitor(vp + "_hstyle", s.vectors[i].head_style);
			visitor(vp + "_hsz", s.vectors[i].head_size_px);
			visitor(vp + "_thick", s.vectors[i].line_thickness_px);
			visitor(vp + "_toff", s.vectors[i].tail_offset_radii);
			visitor(vp + "_bidir", s.vectors[i].bidirectional);
			visitor(vp + "_outl", s.vectors[i].show_outline);
			visit_rgba(vp + "_ocol", s.vectors[i].outline_color, visitor);
			visitor(vp + "_acol", s.vectors[i].use_automatic_color);
			visit_rgba(vp + "_mcol", s.vectors[i].manual_color, visitor);
			visitor(vp + "_op", s.vectors[i].opacity);
			visitor(vp + "_lbl", s.vectors[i].show_value_label);
		}
	}

	static void write_schematic_overrides(std::ostream& out, const SchematicViewConfig& s) {
		emit(out, "schem_bh_ovr_count", s.black_hole_style_overrides.size());
		size_t bh_idx = 0;
		for (const auto& [id, style] : s.black_hole_style_overrides) {
			const std::string p = "schem_bh_ovr_" + std::to_string(bh_idx++) + "_";
			emit(out, p + "id", id);
			auto mutable_copy = style;
			visit_black_hole_style(p + "s", mutable_copy, [&out](const std::string& name, const auto& field) {
				emit(out, name, field);
			});
		}
		emit(out, "schem_body_ovr_count", s.body_style_overrides.size());
		size_t b_idx = 0;
		for (const auto& [id, style] : s.body_style_overrides) {
			const std::string p = "schem_body_ovr_" + std::to_string(b_idx++) + "_";
			emit(out, p + "id", id);
			auto mutable_copy = style;
			visit_body_style(p + "s", mutable_copy, [&out](const std::string& name, const auto& field) {
				emit(out, name, field);
			});
		}
		emit(out, "schem_jet_ovr_count", s.jet_style_overrides.size());
		size_t j_idx = 0;
		for (const auto& [id, style] : s.jet_style_overrides) {
			const std::string p = "schem_jet_ovr_" + std::to_string(j_idx++) + "_";
			emit(out, p + "id", id);
			auto mutable_copy = style;
			visit_jet_style(p + "s", mutable_copy, [&out](const std::string& name, const auto& field) {
				emit(out, name, field);
			});
		}
	}

	static void read_schematic_overrides(const Entries& entries, SchematicViewConfig& s) {
		s.black_hole_style_overrides.clear();
		size_t bh_count = 0;
		ingest(entries, "schem_bh_ovr_count", bh_count);
		bh_count = std::min<size_t>(bh_count, 128U);
		for (size_t i = 0; i < bh_count; ++i) {
			const std::string p = "schem_bh_ovr_" + std::to_string(i) + "_";
			uint32_t id = 0;
			ingest(entries, p + "id", id);
			if (id == 0U && !entries.contains(p + "id")) continue;
			SchematicBlackHoleStyle style = s.subsidiary_black_hole_style;
			visit_black_hole_style(p + "s", style, [&entries](const std::string& name, auto& field) {
				ingest(entries, name, field);
			});
			s.black_hole_style_overrides[id] = style;
		}

		s.body_style_overrides.clear();
		size_t b_count = 0;
		ingest(entries, "schem_body_ovr_count", b_count);
		b_count = std::min<size_t>(b_count, 256U);
		for (size_t i = 0; i < b_count; ++i) {
			const std::string p = "schem_body_ovr_" + std::to_string(i) + "_";
			uint32_t id = 0;
			ingest(entries, p + "id", id);
			if (id == 0U && !entries.contains(p + "id")) continue;
			SchematicObjectDisplayConfig style = s.body_style;
			visit_body_style(p + "s", style, [&entries](const std::string& name, auto& field) {
				ingest(entries, name, field);
			});
			s.body_style_overrides[id] = style;
		}

		s.jet_style_overrides.clear();
		size_t j_count = 0;
		ingest(entries, "schem_jet_ovr_count", j_count);
		j_count = std::min<size_t>(j_count, 128U);
		for (size_t i = 0; i < j_count; ++i) {
			const std::string p = "schem_jet_ovr_" + std::to_string(i) + "_";
			uint32_t id = 0;
			ingest(entries, p + "id", id);
			if (id == 0U && !entries.contains(p + "id")) continue;
			SchematicJetStyle style = s.subsidiary_jet_style;
			visit_jet_style(p + "s", style, [&entries](const std::string& name, auto& field) {
				ingest(entries, name, field);
			});
			s.jet_style_overrides[id] = style;
		}
	}
};

}
