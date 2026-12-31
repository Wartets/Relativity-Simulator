#pragma once

#include "relativistic/startup/platform_bootstrap.hpp"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <system_error>
#include <vector>

namespace Relativistic::Startup {

namespace WindowIconDetail {

[[nodiscard]] inline uint16_t read_le16(const uint8_t* ptr) noexcept {
	return static_cast<uint16_t>(static_cast<uint16_t>(ptr[0]) | (static_cast<uint16_t>(ptr[1]) << 8U));
}

[[nodiscard]] inline uint32_t read_le32(const uint8_t* ptr) noexcept {
	return static_cast<uint32_t>(ptr[0])
		| (static_cast<uint32_t>(ptr[1]) << 8U)
		| (static_cast<uint32_t>(ptr[2]) << 16U)
		| (static_cast<uint32_t>(ptr[3]) << 24U);
}

[[nodiscard]] inline int32_t read_le_i32(const uint8_t* ptr) noexcept {
	const uint32_t raw = read_le32(ptr);
	int32_t value = 0;
	std::memcpy(&value, &raw, sizeof(value));
	return value;
}

[[nodiscard]] inline std::filesystem::path find_icon_file() {
	namespace fs = std::filesystem;
	std::error_code ec;
	static constexpr std::string_view kCandidates[] = {
		"resources/icon.ico",
		"include/relativistic/resources/icon.ico",
		"assets/icon.ico"
	};
	const auto probe = [&ec](fs::path base, std::string_view rel) -> fs::path {
		for (size_t depth = 0; depth <= 4 && !base.empty(); ++depth) {
			const fs::path direct = base / rel;
			ec.clear();
			if (fs::is_regular_file(direct, ec)) {
				return direct;
			}
			const fs::path shared = base / "share" / "relativistic-engine" / rel;
			ec.clear();
			if (fs::is_regular_file(shared, ec)) {
				return shared;
			}
			const fs::path parent = base.parent_path();
			if (parent == base) {
				break;
			}
			base = parent;
		}
		return {};
	};
	ec.clear();
	const fs::path cwd = fs::current_path(ec);
	const fs::path exe_dir = PlatformBootstrap::executable_directory();
	for (const std::string_view rel : kCandidates) {
		if (!cwd.empty()) {
			if (const fs::path hit = probe(cwd, rel); !hit.empty()) {
				return hit;
			}
		}
		if (!exe_dir.empty()) {
			if (const fs::path hit = probe(exe_dir, rel); !hit.empty()) {
				return hit;
			}
		}
	}
	return {};
}

}

inline void apply_glfw_window_icon(GLFWwindow* window) noexcept {
	if (window == nullptr) {
		return;
	}
	try {
		const std::filesystem::path path = WindowIconDetail::find_icon_file();
		if (path.empty()) {
			return;
		}
		std::ifstream stream(path, std::ios::binary | std::ios::ate);
		if (!stream.is_open()) {
			return;
		}
		const std::streamsize size = stream.tellg();
		if (size < 22 || size > 16 * 1024 * 1024) {
			return;
		}
		std::vector<uint8_t> data(static_cast<size_t>(size));
		stream.seekg(0);
		stream.read(reinterpret_cast<char*>(data.data()), size);
		if (!stream) {
			return;
		}

		const uint16_t reserved = WindowIconDetail::read_le16(data.data());
		const uint16_t type = WindowIconDetail::read_le16(data.data() + 2);
		const uint16_t count = WindowIconDetail::read_le16(data.data() + 4);
		if (reserved != 0U || type != 1U || count == 0U || data.size() < 6U + static_cast<size_t>(count) * 16U) {
			return;
		}

		struct DecodedImage {
			int width{0};
			int height{0};
			std::vector<uint8_t> pixels{};
		};
		std::vector<DecodedImage> decoded;

		for (uint16_t i = 0; i < count; ++i) {
			const uint8_t* entry = data.data() + 6U + static_cast<size_t>(i) * 16U;
			const uint32_t bytes_in_res = WindowIconDetail::read_le32(entry + 8);
			const uint32_t image_offset = WindowIconDetail::read_le32(entry + 12);
			if (bytes_in_res < 40U || static_cast<uint64_t>(image_offset) + bytes_in_res > data.size()) {
				continue;
			}
			const uint8_t* dib = data.data() + image_offset;
			const uint32_t header_size = WindowIconDetail::read_le32(dib);
			if (header_size != 40U) {
				continue;
			}
			const int32_t raw_w = WindowIconDetail::read_le_i32(dib + 4);
			const int32_t raw_h = WindowIconDetail::read_le_i32(dib + 8);
			const uint16_t bpp = WindowIconDetail::read_le16(dib + 14);
			const uint32_t compression = WindowIconDetail::read_le32(dib + 16);
			const int32_t actual_h = raw_h / 2;
			if (raw_w <= 0 || actual_h <= 0 || raw_w > 512 || actual_h > 512 || bpp != 32U || compression != 0U) {
				continue;
			}
			const size_t pixel_bytes = static_cast<size_t>(raw_w) * static_cast<size_t>(actual_h) * 4U;
			if (40U + pixel_bytes > bytes_in_res) {
				continue;
			}
			const uint8_t* src = dib + 40U;
			DecodedImage img;
			img.width = raw_w;
			img.height = actual_h;
			img.pixels.resize(pixel_bytes);
			const size_t stride = static_cast<size_t>(raw_w) * 4U;
			for (int32_t y = 0; y < actual_h; ++y) {
				const uint8_t* src_row = src + static_cast<size_t>(actual_h - 1 - y) * stride;
				uint8_t* dst_row = img.pixels.data() + static_cast<size_t>(y) * stride;
				for (int32_t x = 0; x < raw_w; ++x) {
					dst_row[static_cast<size_t>(x) * 4U + 0U] = src_row[static_cast<size_t>(x) * 4U + 2U];
					dst_row[static_cast<size_t>(x) * 4U + 1U] = src_row[static_cast<size_t>(x) * 4U + 1U];
					dst_row[static_cast<size_t>(x) * 4U + 2U] = src_row[static_cast<size_t>(x) * 4U + 0U];
					dst_row[static_cast<size_t>(x) * 4U + 3U] = src_row[static_cast<size_t>(x) * 4U + 3U];
				}
			}
			decoded.push_back(std::move(img));
		}

		if (!decoded.empty()) {
			std::vector<GLFWimage> glfw_images;
			glfw_images.reserve(decoded.size());
			for (auto& img : decoded) {
				glfw_images.push_back(GLFWimage{img.width, img.height, img.pixels.data()});
			}
			glfwSetWindowIcon(window, static_cast<int>(glfw_images.size()), glfw_images.data());
		}
	} catch (...) {
	}
}

}
