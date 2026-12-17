#pragma once

#include "relativistic/io/capture/screenshot_exporter.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>

namespace Relativistic::IO {

struct ScreenshotCaptureSettings {
	std::string output_directory{"./screenshots"};
	std::string filename_pattern{"%auto%_%Y%m%d_%H%M%S"};
	ScreenshotFormat format{ScreenshotFormat::PNG};
	float resolution_scale{2.0f};
	ScreenshotOverwritePolicy overwrite_policy{ScreenshotOverwritePolicy::AutoIncrement};
	bool watermark_enabled{false};
	std::string watermark_text{"Relativistic Engine"};
};

struct ScreenshotCaptureContext {
	std::string metric_name{"Unknown"};
	double mass{1.0};
	double spin{0.0};
	uint32_t width{0};
	uint32_t height{0};
	uint64_t tick_index{0};
	double charge{0.0};
	double cosmological_lambda{0.0};
	bool has_primary_black_hole{true};
	std::string scenario_name{};
	uint32_t body_count{0};
	std::string primary_body_name{};
	bool dark_matter_enabled{false};
	uint32_t dark_matter_halo_count{0};
	bool accretion_disk_enabled{false};
	bool jet_enabled{false};
	std::string projection_name{};
	std::string tonemapper_name{};
	std::string camera_mode_name{};
	double fov_deg{60.0};
	double exposure_ev{0.0};
	uint32_t supersampling{1};
	std::string capture_mode{"still"};
	double frames_per_second{0.0};
	std::string script_name{};
	double logical_time{0.0};
	double warp_factor{1.0};
	std::string integrator_name{};
};

class ScreenshotFilenameBuilder {
public:
	[[nodiscard]] static std::string sanitize_token(std::string_view raw, std::string_view fallback) {
		std::string sanitized;
		sanitized.reserve(raw.size());
		for (const char c : raw) {
			if (std::isalnum(static_cast<unsigned char>(c)) != 0) {
				sanitized.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			} else if (!sanitized.empty() && sanitized.back() != '_') {
				sanitized.push_back('_');
			}
		}
		while (!sanitized.empty() && sanitized.back() == '_') {
			sanitized.pop_back();
		}
		return sanitized.empty() ? std::string(fallback) : sanitized;
	}

	[[nodiscard]] static std::string sanitize_filename(std::string_view raw) {
		std::string cleaned;
		cleaned.reserve(raw.size());
		char prev = '\0';
		for (const char c : raw) {
			const bool invalid = (c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' || c == '|' || c == '?' || c == '*');
			const char mapped = invalid ? '_' : c;
			if (mapped == '_' && prev == '_') {
				continue;
			}
			cleaned.push_back(mapped);
			prev = mapped;
		}
		while (!cleaned.empty() && (cleaned.front() == '_' || cleaned.front() == ' ')) {
			cleaned.erase(cleaned.begin());
		}
		while (!cleaned.empty() && (cleaned.back() == '_' || cleaned.back() == ' ')) {
			cleaned.pop_back();
		}
		return cleaned.empty() ? std::string("capture") : cleaned;
	}

	[[nodiscard]] static std::string format_compact(double value, int precision = 3) {
		std::ostringstream ss;
		ss << std::setprecision(precision) << value;
		std::string result = ss.str();
		for (char& c : result) {
			if (c == '+') c = 'p';
		}
		return result;
	}

	[[nodiscard]] static std::string build_scene_tag(const ScreenshotCaptureContext& ctx) {
		const std::string metric_tok = sanitize_token(ctx.metric_name, "metric");
		const std::string scenario_tok = sanitize_token(ctx.scenario_name, "");
		const bool has_named_scenario = !scenario_tok.empty() && scenario_tok != "custom_spacetime" && scenario_tok != "unknown";

		std::string scene;
		if (has_named_scenario) {
			scene = scenario_tok;
		} else if (ctx.has_primary_black_hole) {
			scene = metric_tok + "_M" + format_compact(ctx.mass, 3);
			if (std::abs(ctx.spin) > 1.0e-6) {
				scene += "_a" + format_compact(ctx.spin, 3);
			}
			if (std::abs(ctx.charge) > 1.0e-6) {
				scene += "_q" + format_compact(ctx.charge, 3);
			}
		} else {
			scene = metric_tok;
		}

		if (ctx.body_count == 1U && !ctx.primary_body_name.empty()) {
			const std::string body_tok = sanitize_token(ctx.primary_body_name, "body");
			if (scene.find(body_tok) == std::string::npos) {
				scene += "_" + body_tok;
			}
		} else if (ctx.body_count > 0U) {
			scene += "_" + std::to_string(ctx.body_count) + "bodies";
		}

		if (ctx.dark_matter_enabled && ctx.dark_matter_halo_count > 0U) {
			scene += "_dm" + std::to_string(ctx.dark_matter_halo_count);
		}
		if (ctx.has_primary_black_hole && ctx.accretion_disk_enabled && !has_named_scenario) {
			scene += "_disk";
		}
		if (ctx.has_primary_black_hole && ctx.jet_enabled) {
			scene += "_jet";
		}
		return scene;
	}

	[[nodiscard]] static std::string build(const std::string& pattern, const ScreenshotCaptureContext& ctx) {
		const std::string sanitized_metric = sanitize_token(ctx.metric_name, "metric");
		const std::string sanitized_scenario = sanitize_token(ctx.scenario_name, "custom");
		const std::string sanitized_body = sanitize_token(ctx.primary_body_name, "none");
		const std::string sanitized_proj = sanitize_token(ctx.projection_name, "pinhole");
		const std::string sanitized_tonemap = sanitize_token(ctx.tonemapper_name, "linear");
		const std::string sanitized_cammode = sanitize_token(ctx.camera_mode_name, "free");
		const std::string sanitized_mode = sanitize_token(ctx.capture_mode, "still");
		const std::string sanitized_script = sanitize_token(ctx.script_name, "manual");
		const std::string sanitized_integrator = sanitize_token(ctx.integrator_name, "rk45");
		const std::string scene_tag = build_scene_tag(ctx);

		const std::string res_str = (ctx.width > 0U && ctx.height > 0U)
			? (std::to_string(ctx.width) + "x" + std::to_string(ctx.height))
			: std::string("live");
		const std::string fps_str = (ctx.frames_per_second > 0.0)
			? std::to_string(static_cast<uint32_t>(std::round(ctx.frames_per_second)))
			: std::string("0");

		std::string auto_tag = scene_tag;
		if (!ctx.script_name.empty()) {
			auto_tag += "_" + sanitized_script;
		}
		if (ctx.width > 0U && ctx.height > 0U) {
			auto_tag += "_" + res_str;
		}
		if (ctx.supersampling > 1U) {
			auto_tag += "_ss" + std::to_string(ctx.supersampling);
		}
		if (ctx.frames_per_second > 0.0) {
			auto_tag += "_" + fps_str + "fps";
		}

		std::ostringstream mass_ss;
		mass_ss << std::fixed << std::setprecision(2) << ctx.mass;
		std::ostringstream spin_ss;
		spin_ss << std::fixed << std::setprecision(2) << ctx.spin;
		std::ostringstream charge_ss;
		charge_ss << std::fixed << std::setprecision(2) << ctx.charge;
		std::ostringstream lambda_ss;
		lambda_ss << std::scientific << std::setprecision(2) << ctx.cosmological_lambda;
		std::ostringstream fov_ss;
		fov_ss << std::fixed << std::setprecision(0) << ctx.fov_deg;
		std::ostringstream ev_ss;
		ev_ss << std::fixed << std::setprecision(1) << ctx.exposure_ev;

		std::string expanded = pattern.empty() ? std::string("%auto%_%Y%m%d_%H%M%S") : pattern;
		auto replace_all = [&](std::string_view token, const std::string& value) {
			size_t pos = 0;
			while ((pos = expanded.find(token, pos)) != std::string::npos) {
				expanded.replace(pos, token.size(), value);
				pos += value.size();
			}
		};

		replace_all("%auto%", auto_tag);
		replace_all("%scene%", scene_tag);
		replace_all("%scenario%", sanitized_scenario);
		replace_all("%metric%", sanitized_metric);
		replace_all("%mass%", mass_ss.str());
		replace_all("%spin%", spin_ss.str());
		replace_all("%charge%", charge_ss.str());
		replace_all("%lambda%", lambda_ss.str());
		replace_all("%bodies%", std::to_string(ctx.body_count));
		replace_all("%body%", sanitized_body);
		replace_all("%target%", sanitized_body);
		replace_all("%halos%", std::to_string(ctx.dark_matter_enabled ? ctx.dark_matter_halo_count : 0U));
		replace_all("%dm%", (ctx.dark_matter_enabled && ctx.dark_matter_halo_count > 0U) ? ("dm" + std::to_string(ctx.dark_matter_halo_count)) : std::string("nodm"));
		replace_all("%disk%", (ctx.has_primary_black_hole && ctx.accretion_disk_enabled) ? std::string("disk") : std::string("nodisk"));
		replace_all("%jet%", (ctx.has_primary_black_hole && ctx.jet_enabled) ? std::string("jet") : std::string("nojet"));
		replace_all("%proj%", sanitized_proj);
		replace_all("%tonemap%", sanitized_tonemap);
		replace_all("%cammode%", sanitized_cammode);
		replace_all("%fov%", fov_ss.str());
		replace_all("%ev%", ev_ss.str());
		replace_all("%ss%", std::to_string(std::max(ctx.supersampling, 1U)));
		replace_all("%res%", res_str);
		replace_all("%width%", std::to_string(ctx.width));
		replace_all("%height%", std::to_string(ctx.height));
		replace_all("%tick%", std::to_string(ctx.tick_index));
		replace_all("%time%", format_compact(ctx.logical_time, 4));
		replace_all("%warp%", format_compact(ctx.warp_factor, 3));
		replace_all("%mode%", sanitized_mode);
		replace_all("%fps%", fps_str);
		replace_all("%script%", sanitized_script);
		replace_all("%integrator%", sanitized_integrator);

		return sanitize_filename(ScreenshotExporter::expand_filename_pattern(expanded));
	}
};

}
