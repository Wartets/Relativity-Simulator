#pragma once

#include "relativistic/core/engine_log.hpp"
#include "relativistic/render/embedded_shaders.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/vulkan/vulkan_context.hpp"
#include "relativistic/render/vulkan/vulkan_pipeline_cache.hpp"
#include "relativistic/startup/startup_progress.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Relativistic::Render {

enum class ShaderCacheStatus : uint32_t {
	WarmCacheReady = 0,
	ColdCompileRequired = 1,
	AbiIncompatible = 2,
	DeviceIncompatible = 3,
	Corrupted = 4,
	MissingBinary = 5
};

enum class ShaderOrigin : uint32_t {
	CurrentBuild = 0,
	ArchivedVersion = 1
};

enum class ShaderSortMode : uint32_t {
	DateDescending = 0,
	Precision = 1,
	CompileTime = 2,
	DiskSize = 3,
	Status = 4
};

struct ShaderCatalogEntry {
	std::string entry_id{};
	PrecisionMode precision{PrecisionMode::NativeFloat64};
	ShaderOptimizationLevel opt_level{ShaderOptimizationLevel::MaxPerformance};
	std::string shader_name{};
	ShaderOrigin origin{ShaderOrigin::CurrentBuild};
	ShaderCacheStatus status{ShaderCacheStatus::ColdCompileRequired};
	bool pinned{false};
	bool active{false};
	bool embedded_fallback{false};
	std::filesystem::path spirv_path{};
	std::filesystem::path cache_path{};
	std::filesystem::path meta_path{};
	uint64_t abi_hash{kShaderAbiHash};
	uint32_t vendor_id{0};
	uint32_t device_id{0};
	uint32_t driver_version{0};
	std::string spirv_sha256{};
	int64_t timestamp{0};
	double cold_compile_seconds{0.0};
	double cold_uncertainty_seconds{0.0};
	uint32_t cold_sample_count{0};
	double warm_load_seconds{0.0};
	double warm_uncertainty_seconds{0.0};
	uint32_t warm_sample_count{0};
	uint64_t spirv_bytes{0};
	uint64_t cache_bytes{0};
	std::string label{};
	std::string status_reason{};
};

class ShaderCatalogManager {
private:
	static constexpr const char* kArchiveRoot = "shaders/compiled/archive";

	std::vector<ShaderCatalogEntry> entries_{};

	[[nodiscard]] static uint32_t rotr(uint32_t x, uint32_t n) noexcept {
		return (x >> n) | (x << (32U - n));
	}

public:
	[[nodiscard]] static std::string compute_sha256_bytes(const uint8_t* data, size_t size) {
		static constexpr std::array<uint32_t, 64> k = {
			0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
			0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
			0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
			0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
			0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
			0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
			0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
			0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
		};
		std::array<uint32_t, 8> h = {
			0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
			0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U
		};

		const uint64_t bit_len = static_cast<uint64_t>(size) * 8ULL;
		const size_t rem = size % 64U;
		const size_t pad_len = (rem < 56U) ? (56U - rem) : (120U - rem);
		std::vector<uint8_t> padded;
		padded.reserve(size + pad_len + 8U);
		if (size > 0U && data != nullptr) {
			padded.insert(padded.end(), data, data + size);
		}
		padded.push_back(0x80U);
		padded.insert(padded.end(), pad_len - 1U, 0x00U);
		for (int i = 7; i >= 0; --i) {
			padded.push_back(static_cast<uint8_t>((bit_len >> (static_cast<unsigned>(i) * 8U)) & 0xFFU));
		}

		for (size_t offset = 0; offset < padded.size(); offset += 64U) {
			std::array<uint32_t, 64> w{};
			for (size_t i = 0; i < 16U; ++i) {
				const size_t idx = offset + i * 4U;
				w[i] = (static_cast<uint32_t>(padded[idx]) << 24U)
					| (static_cast<uint32_t>(padded[idx + 1U]) << 16U)
					| (static_cast<uint32_t>(padded[idx + 2U]) << 8U)
					| static_cast<uint32_t>(padded[idx + 3U]);
			}
			for (size_t i = 16U; i < 64U; ++i) {
				const uint32_t s0 = rotr(w[i - 15U], 7U) ^ rotr(w[i - 15U], 18U) ^ (w[i - 15U] >> 3U);
				const uint32_t s1 = rotr(w[i - 2U], 17U) ^ rotr(w[i - 2U], 19U) ^ (w[i - 2U] >> 10U);
				w[i] = w[i - 16U] + s0 + w[i - 7U] + s1;
			}
			uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
			uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
			for (size_t i = 0; i < 64U; ++i) {
				const uint32_t S1 = rotr(e, 6U) ^ rotr(e, 11U) ^ rotr(e, 25U);
				const uint32_t ch = (e & f) ^ ((~e) & g);
				const uint32_t temp1 = hh + S1 + ch + k[i] + w[i];
				const uint32_t S0 = rotr(a, 2U) ^ rotr(a, 13U) ^ rotr(a, 22U);
				const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
				const uint32_t temp2 = S0 + maj;
				hh = g; g = f; f = e; e = d + temp1;
				d = c; c = b; b = a; a = temp1 + temp2;
			}
			h[0] += a; h[1] += b; h[2] += c; h[3] += d;
			h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
		}

		static constexpr char kHex[] = "0123456789abcdef";
		std::string out;
		out.reserve(64);
		for (uint32_t word : h) {
			for (int shift = 28; shift >= 0; shift -= 4) {
				out.push_back(kHex[(word >> static_cast<unsigned>(shift)) & 0xFU]);
			}
		}
		return out;
	}

	[[nodiscard]] static std::string compute_sha256_spirv(std::span<const uint32_t> words) {
		return compute_sha256_bytes(reinterpret_cast<const uint8_t*>(words.data()), words.size() * sizeof(uint32_t));
	}

	[[nodiscard]] static const char* precision_folder_name(PrecisionMode mode) noexcept {
		switch (mode) {
			case PrecisionMode::NativeFloat64: return "fp64";
			case PrecisionMode::DoubleSingleEmulation: return "ds";
			case PrecisionMode::NativeFloat32: return "fp32";
		}
		return "fp64";
	}

	[[nodiscard]] static const char* precision_label(PrecisionMode mode) noexcept {
		switch (mode) {
			case PrecisionMode::NativeFloat64: return "IEEE 754 Float64";
			case PrecisionMode::DoubleSingleEmulation: return "Double-Single";
			case PrecisionMode::NativeFloat32: return "IEEE 754 Float32";
		}
		return "Unknown";
	}

	[[nodiscard]] static const char* status_label(ShaderCacheStatus status) noexcept {
		switch (status) {
			case ShaderCacheStatus::WarmCacheReady: return "Warm Cache Ready";
			case ShaderCacheStatus::ColdCompileRequired: return "Cold Compile Required";
			case ShaderCacheStatus::AbiIncompatible: return "ABI Incompatible";
			case ShaderCacheStatus::DeviceIncompatible: return "Device Incompatible";
			case ShaderCacheStatus::Corrupted: return "Corrupted";
			case ShaderCacheStatus::MissingBinary: return "Missing Binary";
		}
		return "Unknown";
	}

	[[nodiscard]] static std::string shader_name_for_precision(PrecisionMode mode) noexcept {
		switch (mode) {
			case PrecisionMode::NativeFloat64: return "geodesic_tracer_fp64.comp.spv";
			case PrecisionMode::DoubleSingleEmulation: return "geodesic_tracer_ds.comp.spv";
			case PrecisionMode::NativeFloat32: return "geodesic_tracer_fp32.comp.spv";
		}
		return "geodesic_tracer_fp64.comp.spv";
	}

	[[nodiscard]] static std::filesystem::path archive_root_path() {
		return std::filesystem::path(kArchiveRoot);
	}

	[[nodiscard]] static std::filesystem::path archive_entry_dir(PrecisionMode mode, std::string_view entry_id) {
		return archive_root_path() / precision_folder_name(mode) / std::string(entry_id);
	}

private:
	static bool write_meta_file(const std::filesystem::path& path, const ShaderCatalogEntry& e) noexcept {
		try {
			std::error_code ec;
			std::filesystem::create_directories(path.parent_path(), ec);
			std::filesystem::path tmp = path;
			tmp += ".tmp";
			{
				std::ofstream out(tmp, std::ios::trunc);
				if (!out.is_open()) return false;
				out << "entry_id=" << e.entry_id << "\n";
				out << "precision=" << static_cast<uint32_t>(e.precision) << "\n";
				out << "opt_level=" << static_cast<uint32_t>(e.opt_level) << "\n";
				out << "shader_name=" << e.shader_name << "\n";
				out << "pinned=" << (e.pinned ? 1 : 0) << "\n";
				out << "abi_hash=" << e.abi_hash << "\n";
				out << "vendor_id=" << e.vendor_id << "\n";
				out << "device_id=" << e.device_id << "\n";
				out << "driver_version=" << e.driver_version << "\n";
				out << "spirv_sha256=" << e.spirv_sha256 << "\n";
				out << "timestamp=" << e.timestamp << "\n";
				out << "cold_compile_seconds=" << e.cold_compile_seconds << "\n";
				out << "warm_load_seconds=" << e.warm_load_seconds << "\n";
				out << "spirv_bytes=" << e.spirv_bytes << "\n";
				out << "cache_bytes=" << e.cache_bytes << "\n";
				out << "label=" << e.label << "\n";
				if (!out.good()) return false;
			}
			std::filesystem::rename(tmp, path, ec);
			if (ec) {
				ec.clear();
				std::filesystem::remove(path, ec);
				ec.clear();
				std::filesystem::rename(tmp, path, ec);
			}
			return !ec;
		} catch (...) {
			return false;
		}
	}

	static bool read_meta_file(const std::filesystem::path& path, ShaderCatalogEntry& out_entry) noexcept {
		try {
			std::ifstream in(path);
			if (!in.is_open()) return false;
			std::string line;
			while (std::getline(in, line)) {
				if (!line.empty() && line.back() == '\r') line.pop_back();
				const size_t eq = line.find('=');
				if (eq == std::string::npos) continue;
				const std::string key = line.substr(0, eq);
				const std::string val = line.substr(eq + 1);
				if (key == "entry_id") out_entry.entry_id = val;
				else if (key == "precision") out_entry.precision = static_cast<PrecisionMode>(std::min<unsigned long>(std::strtoul(val.c_str(), nullptr, 10), 2UL));
				else if (key == "opt_level") out_entry.opt_level = static_cast<ShaderOptimizationLevel>(std::min<unsigned long>(std::strtoul(val.c_str(), nullptr, 10), 2UL));
				else if (key == "shader_name") out_entry.shader_name = val;
				else if (key == "pinned") out_entry.pinned = (val == "1" || val == "true");
				else if (key == "abi_hash") out_entry.abi_hash = std::strtoull(val.c_str(), nullptr, 10);
				else if (key == "vendor_id") out_entry.vendor_id = static_cast<uint32_t>(std::strtoul(val.c_str(), nullptr, 10));
				else if (key == "device_id") out_entry.device_id = static_cast<uint32_t>(std::strtoul(val.c_str(), nullptr, 10));
				else if (key == "driver_version") out_entry.driver_version = static_cast<uint32_t>(std::strtoul(val.c_str(), nullptr, 10));
				else if (key == "spirv_sha256") out_entry.spirv_sha256 = val;
				else if (key == "timestamp") out_entry.timestamp = std::strtoll(val.c_str(), nullptr, 10);
				else if (key == "cold_compile_seconds") out_entry.cold_compile_seconds = std::strtod(val.c_str(), nullptr);
				else if (key == "warm_load_seconds") out_entry.warm_load_seconds = std::strtod(val.c_str(), nullptr);
				else if (key == "spirv_bytes") out_entry.spirv_bytes = std::strtoull(val.c_str(), nullptr, 10);
				else if (key == "cache_bytes") out_entry.cache_bytes = std::strtoull(val.c_str(), nullptr, 10);
				else if (key == "label") out_entry.label = val;
			}
			return !out_entry.entry_id.empty() && !out_entry.shader_name.empty();
		} catch (...) {
			return false;
		}
	}

	static void evaluate_entry_status(ShaderCatalogEntry& e, const VulkanContext* ctx) noexcept {
		std::error_code ec;
		if (e.origin == ShaderOrigin::ArchivedVersion) {
			if (e.abi_hash != kShaderAbiHash) {
				e.status = ShaderCacheStatus::AbiIncompatible;
				e.status_reason = "Shader ABI hash mismatch with current executable; blocked to prevent GPU memory corruption.";
				return;
			}
			const auto code = VulkanPipelineCache::load_spirv_bytecode(e.spirv_path);
			if (!code.has_value()) {
				e.status = ShaderCacheStatus::Corrupted;
				e.status_reason = "Archived SPIR-V binary is missing, truncated, or invalid.";
				return;
			}
			if (!e.spirv_sha256.empty() && compute_sha256_spirv(*code) != e.spirv_sha256) {
				e.status = ShaderCacheStatus::Corrupted;
				e.status_reason = "Archived SPIR-V SHA-256 checksum verification failed.";
				return;
			}
		}

		if (ctx != nullptr && ctx->has_compute_device()) {
			if (e.precision == PrecisionMode::NativeFloat64 && !ctx->supports_fp64()) {
				e.status = ShaderCacheStatus::DeviceIncompatible;
				e.status_reason = "Active Vulkan GPU does not support shaderFloat64.";
				return;
			}
			if (!e.cache_path.empty() && std::filesystem::exists(e.cache_path, ec)) {
				const auto blob = VulkanPipelineCache::read_cache_file(e.cache_path);
				if (blob.size() >= 1024U && VulkanPipelineCache::matches_device(ctx->physical_device(), blob)) {
					e.cache_bytes = blob.size();
					e.status = ShaderCacheStatus::WarmCacheReady;
					e.status_reason = "Driver PSO cache matches the active GPU and driver.";
					return;
				}
				e.status = ShaderCacheStatus::ColdCompileRequired;
				e.status_reason = "Stored driver cache is from another GPU or driver version; driver recompilation required.";
				return;
			}
		}

		e.status = ShaderCacheStatus::ColdCompileRequired;
		e.status_reason = "No valid driver PSO cache found; first launch will compile from SPIR-V.";
	}

public:
	void scan(
		const VulkanContext* ctx,
		PrecisionMode active_precision,
		ShaderOptimizationLevel active_opt,
		std::string_view active_archive_id = {},
		bool gpu_pipeline_active = true
	) {
		entries_.clear();
		std::error_code ec;

		for (PrecisionMode pm : {PrecisionMode::NativeFloat64, PrecisionMode::DoubleSingleEmulation, PrecisionMode::NativeFloat32}) {
			const std::string shader_name = shader_name_for_precision(pm);
			const auto disk_spv = VulkanPipelineCache::find_named_spirv_path(shader_name);
			std::span<const uint32_t> embedded{};
			if (pm == PrecisionMode::NativeFloat64) embedded = embedded_geodesic_tracer_fp64();
			else if (pm == PrecisionMode::DoubleSingleEmulation) embedded = embedded_geodesic_tracer_ds();
			else embedded = embedded_geodesic_tracer_fp32();

			for (ShaderOptimizationLevel opt : {ShaderOptimizationLevel::DevFastCompile, ShaderOptimizationLevel::Balanced, ShaderOptimizationLevel::MaxPerformance}) {
				ShaderCatalogEntry cur{};
				cur.entry_id = std::string("current.") + precision_folder_name(pm) + "." + shader_optimization_level_key(opt);
				cur.precision = pm;
				cur.opt_level = opt;
				cur.shader_name = shader_name;
				cur.origin = ShaderOrigin::CurrentBuild;
				cur.active = (gpu_pipeline_active && active_archive_id.empty() && pm == active_precision && opt == active_opt);
				cur.abi_hash = kShaderAbiHash;
				cur.label = std::string("Current ") + precision_label(pm) + " (" + shader_optimization_level_label(opt) + ")";

				if (disk_spv.has_value()) {
					cur.spirv_path = *disk_spv;
					cur.spirv_bytes = std::filesystem::file_size(*disk_spv, ec);
				} else if (!embedded.empty() && embedded.front() == 0x07230203U) {
					cur.embedded_fallback = true;
					cur.spirv_bytes = embedded.size() * sizeof(uint32_t);
				} else {
					cur.status = ShaderCacheStatus::MissingBinary;
					cur.status_reason = "Neither compiled SPIR-V file nor embedded bytecode is available.";
					entries_.push_back(std::move(cur));
					continue;
				}

				std::filesystem::path cp = VulkanPipelineCache::cache_file_path(shader_name, opt);
				std::string timing_shader_name = shader_name;
				if (!std::filesystem::exists(cp, ec) && pm == PrecisionMode::NativeFloat64) {
					for (const char* variant_name : {"geodesic_complex_fp64.comp.spv", "geodesic_extended_fp64.comp.spv", "geodesic_core_fp64.comp.spv"}) {
						const auto variant_cp = VulkanPipelineCache::cache_file_path(variant_name, opt);
						if (std::filesystem::exists(variant_cp, ec)) {
							cp = variant_cp;
							timing_shader_name = variant_name;
							break;
						}
					}
				} else if (!std::filesystem::exists(cp, ec) && pm == PrecisionMode::NativeFloat32) {
					for (const char* variant_name : {"geodesic_complex_fp32.comp.spv", "geodesic_extended_fp32.comp.spv", "geodesic_core_fp32.comp.spv"}) {
						const auto variant_cp = VulkanPipelineCache::cache_file_path(variant_name, opt);
						if (std::filesystem::exists(variant_cp, ec)) {
							cp = variant_cp;
							timing_shader_name = variant_name;
							break;
						}
					}
				} else if (!std::filesystem::exists(cp, ec) && pm == PrecisionMode::DoubleSingleEmulation) {
					for (const char* variant_name : {"geodesic_complex_ds.comp.spv", "geodesic_extended_ds.comp.spv", "geodesic_core_ds.comp.spv"}) {
						const auto variant_cp = VulkanPipelineCache::cache_file_path(variant_name, opt);
						if (std::filesystem::exists(variant_cp, ec)) {
							cp = variant_cp;
							timing_shader_name = variant_name;
							break;
						}
					}
				}
				if (!std::filesystem::exists(cp, ec) && opt == ShaderOptimizationLevel::MaxPerformance) {
					const auto legacy_cp = VulkanPipelineCache::resolve_cache_directory() / (shader_name + ".cache");
					if (std::filesystem::exists(legacy_cp, ec)) {
						cp = legacy_cp;
					}
				}
				cur.cache_path = cp;
				auto timing = VulkanPipelineCache::read_timing_file(shader_name, opt);
				if (timing.cold_samples == 0U && timing.warm_samples == 0U && timing_shader_name != shader_name) {
					timing = VulkanPipelineCache::read_timing_file(timing_shader_name, opt);
				}
				const bool device_matches = (ctx == nullptr || !ctx->has_compute_device() || timing.device_id == 0U || (timing.device_id == ctx->device_info().device_id && timing.driver_version == ctx->device_info().driver_version));
				if (device_matches) {
					cur.cold_compile_seconds = (timing.cold_mean_seconds > 0.0) ? timing.cold_mean_seconds : ((timing.ema_cold_seconds > 0.0) ? timing.ema_cold_seconds : timing.cold_seconds);
					cur.cold_sample_count = timing.cold_samples;
					cur.cold_uncertainty_seconds = VulkanPipelineCache::compute_uncertainty(cur.cold_compile_seconds, timing.cold_m2, timing.cold_samples, false);
					cur.warm_load_seconds = (timing.warm_mean_seconds > 0.0) ? timing.warm_mean_seconds : timing.warm_seconds;
					cur.warm_sample_count = timing.warm_samples;
					cur.warm_uncertainty_seconds = VulkanPipelineCache::compute_uncertainty(cur.warm_load_seconds, timing.warm_m2, timing.warm_samples, true);
				}
				cur.timestamp = timing.last_compile_timestamp;
				evaluate_entry_status(cur, ctx);
				entries_.push_back(std::move(cur));
			}
		}

		const std::filesystem::path root = archive_root_path();
		if (std::filesystem::exists(root, ec) && std::filesystem::is_directory(root, ec)) {
			for (const auto& prec_dir : std::filesystem::directory_iterator(root, ec)) {
				if (!prec_dir.is_directory()) continue;
				for (const auto& item_dir : std::filesystem::directory_iterator(prec_dir.path(), ec)) {
					if (!item_dir.is_directory()) continue;
					const std::filesystem::path meta = item_dir.path() / "shader.meta";
					ShaderCatalogEntry arch{};
					arch.origin = ShaderOrigin::ArchivedVersion;
					arch.meta_path = meta;
					if (!std::filesystem::exists(meta, ec) || !read_meta_file(meta, arch)) {
						arch.entry_id = item_dir.path().filename().string();
						arch.status = ShaderCacheStatus::Corrupted;
						arch.status_reason = "Missing or unreadable shader.meta manifest.";
						entries_.push_back(std::move(arch));
						continue;
					}
					arch.spirv_path = item_dir.path() / arch.shader_name;
					arch.cache_path = item_dir.path() / "pipeline.cache";
					arch.active = (gpu_pipeline_active && !active_archive_id.empty() && arch.entry_id == active_archive_id);
					evaluate_entry_status(arch, ctx);
					entries_.push_back(std::move(arch));
				}
			}
		}
	}

	[[nodiscard]] const std::vector<ShaderCatalogEntry>& entries() const noexcept {
		return entries_;
	}

	[[nodiscard]] std::vector<ShaderCatalogEntry> filtered_entries(
		std::optional<PrecisionMode> precision_filter,
		bool compatible_only,
		ShaderSortMode sort_mode
	) const {
		std::vector<ShaderCatalogEntry> out;
		for (const auto& e : entries_) {
			if (precision_filter.has_value() && e.precision != *precision_filter) continue;
			if (compatible_only && (e.status == ShaderCacheStatus::AbiIncompatible || e.status == ShaderCacheStatus::DeviceIncompatible || e.status == ShaderCacheStatus::Corrupted || e.status == ShaderCacheStatus::MissingBinary)) {
				continue;
			}
			out.push_back(e);
		}
		std::sort(out.begin(), out.end(), [sort_mode](const ShaderCatalogEntry& a, const ShaderCatalogEntry& b) {
			if (a.origin != b.origin) return static_cast<uint32_t>(a.origin) < static_cast<uint32_t>(b.origin);
			switch (sort_mode) {
				case ShaderSortMode::Precision:
					if (a.precision != b.precision) return static_cast<uint32_t>(a.precision) < static_cast<uint32_t>(b.precision);
					return a.timestamp > b.timestamp;
				case ShaderSortMode::CompileTime:
					return a.cold_compile_seconds < b.cold_compile_seconds;
				case ShaderSortMode::DiskSize:
					return (a.spirv_bytes + a.cache_bytes) > (b.spirv_bytes + b.cache_bytes);
				case ShaderSortMode::Status:
					if (a.status != b.status) return static_cast<uint32_t>(a.status) < static_cast<uint32_t>(b.status);
					return a.timestamp > b.timestamp;
				case ShaderSortMode::DateDescending:
				default:
					return a.timestamp > b.timestamp;
			}
		});
		return out;
	}

	[[nodiscard]] bool has_any_archived_or_cached() const noexcept {
		for (const auto& e : entries_) {
			if (e.origin == ShaderOrigin::ArchivedVersion) return true;
			if (e.status == ShaderCacheStatus::WarmCacheReady) return true;
		}
		return false;
	}

	[[nodiscard]] bool has_any_archived_versions() const noexcept {
		for (const auto& e : entries_) {
			if (e.origin == ShaderOrigin::ArchivedVersion) return true;
		}
		return false;
	}

	[[nodiscard]] std::optional<ShaderCatalogEntry> find_by_id(std::string_view entry_id) const {
		for (const auto& e : entries_) {
			if (e.entry_id == entry_id) return e;
		}
		return std::nullopt;
	}

	[[nodiscard]] std::optional<std::filesystem::path> archive_current_shader(
		PrecisionMode precision,
		ShaderOptimizationLevel opt_level,
		const VulkanContext* ctx,
		std::string_view tag = {},
		bool force_overwrite = false
	) noexcept {
		try {
			const std::string shader_name = shader_name_for_precision(precision);
			std::vector<uint32_t> code;
			if (const auto spv_path = VulkanPipelineCache::find_named_spirv_path(shader_name)) {
				if (const auto loaded = VulkanPipelineCache::load_spirv_bytecode(*spv_path)) {
					code = *loaded;
				}
			}
			if (code.empty()) {
				std::span<const uint32_t> emb{};
				if (precision == PrecisionMode::NativeFloat64) emb = embedded_geodesic_tracer_fp64();
				else if (precision == PrecisionMode::DoubleSingleEmulation) emb = embedded_geodesic_tracer_ds();
				else emb = embedded_geodesic_tracer_fp32();
				if (!emb.empty() && emb.front() == 0x07230203U) {
					code.assign(emb.begin(), emb.end());
				}
			}
			if (code.empty()) {
				return std::nullopt;
			}

			const auto now_tp = std::chrono::system_clock::now();
			const int64_t ts = static_cast<int64_t>(std::chrono::system_clock::to_time_t(now_tp));
			std::string entry_id;
			if (!tag.empty()) {
				entry_id.assign(tag);
				for (char& c : entry_id) {
					if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') c = '_';
				}
			} else {
				entry_id = std::string(shader_optimization_level_key(opt_level)) + "_" + std::to_string(ts);
			}

			std::filesystem::path dir = archive_entry_dir(precision, entry_id);
			std::error_code ec;
			if (std::filesystem::exists(dir, ec) && !force_overwrite) {
				if (!tag.empty()) {
					entry_id += "_" + std::to_string(ts);
					dir = archive_entry_dir(precision, entry_id);
				}
			}
			std::filesystem::create_directories(dir, ec);
			if (ec) return std::nullopt;

			const std::filesystem::path dst_spv = dir / shader_name;
			{
				std::ofstream out(dst_spv, std::ios::binary | std::ios::trunc);
				if (!out.is_open()) return std::nullopt;
				out.write(reinterpret_cast<const char*>(code.data()), static_cast<std::streamsize>(code.size() * sizeof(uint32_t)));
				if (!out.good()) return std::nullopt;
			}

			const std::filesystem::path src_cache = VulkanPipelineCache::cache_file_path(shader_name, opt_level);
			const std::filesystem::path dst_cache = dir / "pipeline.cache";
			uint64_t cache_sz = 0;
			if (std::filesystem::exists(src_cache, ec)) {
				std::filesystem::copy_file(src_cache, dst_cache, std::filesystem::copy_options::overwrite_existing, ec);
				if (!ec) {
					cache_sz = std::filesystem::file_size(dst_cache, ec);
				}
			}

			const auto timing = VulkanPipelineCache::read_timing_file(shader_name, opt_level);
			ShaderCatalogEntry meta{};
			meta.entry_id = entry_id;
			meta.precision = precision;
			meta.opt_level = opt_level;
			meta.shader_name = shader_name;
			meta.abi_hash = kShaderAbiHash;
			if (ctx != nullptr && ctx->has_compute_device()) {
				meta.vendor_id = ctx->device_info().vendor_id;
				meta.device_id = ctx->device_info().device_id;
				meta.driver_version = ctx->device_info().driver_version;
			}
			meta.spirv_sha256 = compute_sha256_spirv(code);
			meta.timestamp = ts;
			meta.cold_compile_seconds = timing.cold_seconds;
			meta.warm_load_seconds = timing.warm_seconds;
			meta.spirv_bytes = code.size() * sizeof(uint32_t);
			meta.cache_bytes = cache_sz;
			meta.label = tag.empty() ? entry_id : std::string(tag);
			if (!write_meta_file(dir / "shader.meta", meta)) {
				return std::nullopt;
			}
			return dir;
		} catch (...) {
			return std::nullopt;
		}
	}

	bool set_pinned(std::string_view entry_id, bool pinned) noexcept {
		for (auto& e : entries_) {
			if (e.origin == ShaderOrigin::ArchivedVersion && e.entry_id == entry_id) {
				e.pinned = pinned;
				return write_meta_file(e.meta_path, e);
			}
		}
		return false;
	}

	bool remove_entry(std::string_view entry_id) noexcept {
		std::error_code ec;
		for (auto it = entries_.begin(); it != entries_.end(); ++it) {
			if (it->entry_id != entry_id) continue;
			if (it->active) return false;
			if (it->origin == ShaderOrigin::ArchivedVersion) {
				const std::filesystem::path dir = it->meta_path.parent_path();
				if (!dir.empty()) {
					std::filesystem::remove_all(dir, ec);
				}
			} else if (!it->cache_path.empty() && std::filesystem::exists(it->cache_path, ec)) {
				std::filesystem::remove(it->cache_path, ec);
			}
			entries_.erase(it);
			return !ec;
		}
		return false;
	}

	size_t enforce_retention_limit(uint32_t max_per_precision) noexcept {
		size_t removed = 0;
		const uint32_t limit = std::clamp(max_per_precision, 1U, 20U);
		for (PrecisionMode pm : {PrecisionMode::NativeFloat64, PrecisionMode::DoubleSingleEmulation, PrecisionMode::NativeFloat32}) {
			std::vector<ShaderCatalogEntry> candidates;
			for (const auto& e : entries_) {
				if (e.origin == ShaderOrigin::ArchivedVersion && e.precision == pm) {
					candidates.push_back(e);
				}
			}
			if (candidates.size() <= limit) continue;
			std::sort(candidates.begin(), candidates.end(), [](const ShaderCatalogEntry& a, const ShaderCatalogEntry& b) {
				return a.timestamp > b.timestamp;
			});
			size_t kept = 0;
			for (const auto& c : candidates) {
				if (kept < limit || c.pinned || c.active) {
					++kept;
					continue;
				}
				if (remove_entry(c.entry_id)) {
					++removed;
				}
			}
		}
		return removed;
	}

	size_t purge_obsolete() noexcept {
		size_t removed = 0;
		std::vector<std::string> to_remove;
		for (const auto& e : entries_) {
			if (e.active || e.pinned) continue;
			if (e.status == ShaderCacheStatus::AbiIncompatible || e.status == ShaderCacheStatus::DeviceIncompatible || e.status == ShaderCacheStatus::Corrupted) {
				to_remove.push_back(e.entry_id);
			}
		}
		for (const auto& id : to_remove) {
			if (remove_entry(id)) {
				++removed;
			}
		}
		return removed;
	}

	[[nodiscard]] Startup::StartupCatalogSummary build_startup_summary(const VulkanContext& ctx) const {
		Startup::StartupCatalogSummary summary{};
		summary.vulkan_available = ctx.has_compute_device();
		summary.device_name = ctx.device_info().device_name;
		summary.probe_details = ctx.probe_details();
		summary.supports_fp64 = ctx.supports_fp64();
		summary.has_archives = has_any_archived_versions();
		for (const auto& e : entries_) {
			if (e.origin == ShaderOrigin::CurrentBuild) {
				const uint32_t oi = std::min<uint32_t>(static_cast<uint32_t>(e.opt_level), 2U);
				Startup::StartupPrecisionSummary* target = (e.precision == PrecisionMode::NativeFloat64)
					? &summary.fp64[oi]
					: ((e.precision == PrecisionMode::DoubleSingleEmulation) ? &summary.ds[oi] : &summary.fp32[oi]);
				target->supported = (e.status != ShaderCacheStatus::DeviceIncompatible);
				target->binary_available = (e.status != ShaderCacheStatus::MissingBinary);
				target->warm_cache_ready = (e.status == ShaderCacheStatus::WarmCacheReady);
				target->estimated_cold_seconds = e.cold_compile_seconds;
				target->estimated_cold_uncertainty = e.cold_uncertainty_seconds;
				target->cold_sample_count = e.cold_sample_count;
				target->estimated_warm_seconds = e.warm_load_seconds;
				target->estimated_warm_uncertainty = e.warm_uncertainty_seconds;
				target->warm_sample_count = e.warm_sample_count;
				target->reason = e.status_reason;
			} else {
				Startup::StartupArchiveItem item{};
				item.entry_id = e.entry_id;
				item.label = e.label.empty() ? e.entry_id : e.label;
				item.precision = static_cast<uint32_t>(e.precision);
				item.opt_level = static_cast<uint32_t>(e.opt_level);
				item.compatible = (e.status != ShaderCacheStatus::AbiIncompatible && e.status != ShaderCacheStatus::DeviceIncompatible && e.status != ShaderCacheStatus::Corrupted);
				item.warm_cache_ready = (e.status == ShaderCacheStatus::WarmCacheReady);
				item.estimated_seconds = item.warm_cache_ready ? e.warm_load_seconds : e.cold_compile_seconds;
				item.estimated_uncertainty = item.warm_cache_ready ? e.warm_uncertainty_seconds : e.cold_uncertainty_seconds;
				item.sample_count = item.warm_cache_ready ? e.warm_sample_count : e.cold_sample_count;
				item.status_text = status_label(e.status);
				item.reason = e.status_reason;
				summary.archives.push_back(std::move(item));
			}
		}
		return summary;
	}
};

}
