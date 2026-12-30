#pragma once

#if defined(__has_include)
#if __has_include(<glad/glad.h>)
#include <glad/glad.h>
#elif __has_include(<GL/glew.h>)
#include <GL/glew.h>
#elif __has_include(<imgui_impl_opengl3_loader.h>)
#include <imgui_impl_opengl3_loader.h>
#elif __has_include(<GLFW/glfw3.h>)
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include <GLFW/glfw3.h>
#endif
#if !defined(GLFW_VERSION_MAJOR) && __has_include(<GLFW/glfw3.h>)
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#endif
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Relativistic::Render {

class AsyncPboUploader {
public:
	static constexpr size_t kMinRingDepth = 2;
	static constexpr size_t kMaxRingDepth = 3;

private:
#if defined(GL_RGBA)
	static constexpr GLenum kPixelUnpackBuffer = 0x88EC;
	static constexpr GLenum kStreamDraw = 0x88E0;
	static constexpr GLbitfield kMapWriteBit = 0x0002;
	static constexpr GLbitfield kMapInvalidateBufferBit = 0x0008;

#ifndef APIENTRY
#define RELATIVISTIC_PBO_CALL
#else
#define RELATIVISTIC_PBO_CALL APIENTRY
#endif

#if !defined(GL_PIXEL_UNPACK_BUFFER)
	using PfnGenBuffers = void (RELATIVISTIC_PBO_CALL*)(GLsizei, GLuint*);
	using PfnDeleteBuffers = void (RELATIVISTIC_PBO_CALL*)(GLsizei, const GLuint*);
	using PfnBindBuffer = void (RELATIVISTIC_PBO_CALL*)(GLenum, GLuint);
	using PfnBufferData = void (RELATIVISTIC_PBO_CALL*)(GLenum, std::ptrdiff_t, const void*, GLenum);

	PfnGenBuffers fn_gen_buffers_{nullptr};
	PfnDeleteBuffers fn_delete_buffers_{nullptr};
	PfnBindBuffer fn_bind_buffer_{nullptr};
	PfnBufferData fn_buffer_data_{nullptr};
	bool buffer_api_probed_{false};

	[[nodiscard]] bool ensure_buffer_api_loaded() noexcept {
		if (!buffer_api_probed_) {
			buffer_api_probed_ = true;
#if defined(GLFW_VERSION_MAJOR)
			fn_gen_buffers_ = reinterpret_cast<PfnGenBuffers>(glfwGetProcAddress("glGenBuffers"));
			fn_delete_buffers_ = reinterpret_cast<PfnDeleteBuffers>(glfwGetProcAddress("glDeleteBuffers"));
			fn_bind_buffer_ = reinterpret_cast<PfnBindBuffer>(glfwGetProcAddress("glBindBuffer"));
			fn_buffer_data_ = reinterpret_cast<PfnBufferData>(glfwGetProcAddress("glBufferData"));
#endif
		}
		return fn_gen_buffers_ != nullptr
			&& fn_delete_buffers_ != nullptr
			&& fn_bind_buffer_ != nullptr
			&& fn_buffer_data_ != nullptr;
	}
#else
	[[nodiscard]] static bool ensure_buffer_api_loaded() noexcept {
		return true;
	}
#endif

#if !defined(__glad_h_) && !defined(__GLEW_H__)
	using PfnMapBufferRange = void* (RELATIVISTIC_PBO_CALL*)(GLenum, std::ptrdiff_t, std::ptrdiff_t, GLbitfield);
	using PfnUnmapBuffer = GLboolean (RELATIVISTIC_PBO_CALL*)(GLenum);

	PfnMapBufferRange fn_map_buffer_range_{nullptr};
	PfnUnmapBuffer fn_unmap_buffer_{nullptr};
	bool map_api_probed_{false};

	[[nodiscard]] bool ensure_map_api_loaded() noexcept {
		if (!map_api_probed_) {
			map_api_probed_ = true;
#if defined(GLFW_VERSION_MAJOR)
			fn_map_buffer_range_ = reinterpret_cast<PfnMapBufferRange>(glfwGetProcAddress("glMapBufferRange"));
			fn_unmap_buffer_ = reinterpret_cast<PfnUnmapBuffer>(glfwGetProcAddress("glUnmapBuffer"));
#endif
		}
		return fn_map_buffer_range_ != nullptr && fn_unmap_buffer_ != nullptr;
	}
#else
	[[nodiscard]] static bool ensure_map_api_loaded() noexcept {
		return true;
	}
#endif

#undef RELATIVISTIC_PBO_CALL

	[[nodiscard]] bool ensure_api_loaded() noexcept {
		return ensure_buffer_api_loaded() && ensure_map_api_loaded();
	}

	void api_gen_buffers(GLsizei n, GLuint* buffers) const noexcept {
#if defined(GL_PIXEL_UNPACK_BUFFER)
		glGenBuffers(n, buffers);
#else
		fn_gen_buffers_(n, buffers);
#endif
	}

	void api_delete_buffers(GLsizei n, const GLuint* buffers) const noexcept {
#if defined(GL_PIXEL_UNPACK_BUFFER)
		glDeleteBuffers(n, buffers);
#else
		fn_delete_buffers_(n, buffers);
#endif
	}

	void api_bind_buffer(GLenum target, GLuint buffer) const noexcept {
#if defined(GL_PIXEL_UNPACK_BUFFER)
		glBindBuffer(target, buffer);
#else
		fn_bind_buffer_(target, buffer);
#endif
	}

	void api_buffer_data(GLenum target, std::ptrdiff_t size, const void* data, GLenum usage) const noexcept {
#if defined(GL_PIXEL_UNPACK_BUFFER)
		glBufferData(target, size, data, usage);
#else
		fn_buffer_data_(target, size, data, usage);
#endif
	}

	[[nodiscard]] void* api_map_buffer_range(GLenum target, std::ptrdiff_t offset, std::ptrdiff_t length, GLbitfield access) const noexcept {
#if defined(__glad_h_) || defined(__GLEW_H__)
		return glMapBufferRange(target, offset, length, access);
#else
		return fn_map_buffer_range_(target, offset, length, access);
#endif
	}

	void api_unmap_buffer(GLenum target) const noexcept {
#if defined(__glad_h_) || defined(__GLEW_H__)
		static_cast<void>(glUnmapBuffer(target));
#else
		static_cast<void>(fn_unmap_buffer_(target));
#endif
	}

	std::array<GLuint, kMaxRingDepth> pbos_{};
#else
	std::array<uint32_t, kMaxRingDepth> pbos_{};
#endif
	size_t ring_depth_{kMinRingDepth};
	size_t write_index_{0};
	uint32_t allocated_width_{0};
	uint32_t allocated_height_{0};
	size_t buffer_bytes_{0};
	size_t capacity_bytes_{0};
	bool initialized_{false};

public:
	AsyncPboUploader() noexcept = default;

	~AsyncPboUploader() noexcept {
		shutdown();
	}

	AsyncPboUploader(const AsyncPboUploader&) = delete;
	AsyncPboUploader& operator=(const AsyncPboUploader&) = delete;

	void shutdown() noexcept {
		if (!initialized_) {
			return;
		}
#if defined(GL_RGBA)
		if (ensure_api_loaded()) {
			api_bind_buffer(kPixelUnpackBuffer, 0);
			api_delete_buffers(static_cast<GLsizei>(ring_depth_), pbos_.data());
		}
#endif
		pbos_.fill(0);
		initialized_ = false;
		allocated_width_ = 0;
		allocated_height_ = 0;
		buffer_bytes_ = 0;
		capacity_bytes_ = 0;
		write_index_ = 0;
	}

	void configure(size_t depth, uint32_t width, uint32_t height) noexcept {
		const size_t clamped_depth = std::clamp(depth, kMinRingDepth, kMaxRingDepth);
		const size_t required_bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4U;
		if (initialized_ && clamped_depth == ring_depth_ && required_bytes > 0U && required_bytes <= capacity_bytes_) {
			allocated_width_ = width;
			allocated_height_ = height;
			buffer_bytes_ = required_bytes;
			return;
		}
		shutdown();
		ring_depth_ = clamped_depth;
		allocated_width_ = width;
		allocated_height_ = height;
		buffer_bytes_ = required_bytes;
		capacity_bytes_ = required_bytes;
		write_index_ = 0;
		if (width == 0U || height == 0U || required_bytes == 0U) {
			return;
		}
#if defined(GL_RGBA)
		if (!ensure_api_loaded()) {
			return;
		}
		api_gen_buffers(static_cast<GLsizei>(ring_depth_), pbos_.data());
		for (size_t i = 0; i < ring_depth_; ++i) {
			if (pbos_[i] == 0U) {
				shutdown();
				return;
			}
			api_bind_buffer(kPixelUnpackBuffer, pbos_[i]);
			api_buffer_data(kPixelUnpackBuffer, static_cast<std::ptrdiff_t>(capacity_bytes_), nullptr, kStreamDraw);
		}
		api_bind_buffer(kPixelUnpackBuffer, 0);
		initialized_ = true;
#endif
	}

	[[nodiscard]] bool upload_rgba8(uint32_t texture_id, uint32_t width, uint32_t height, size_t depth, const uint8_t* src_pixels) noexcept {
#if defined(GL_RGBA)
		if (texture_id == 0U || width == 0U || height == 0U || src_pixels == nullptr) {
			return false;
		}
		configure(depth, width, height);
		if (!initialized_) {
			return false;
		}
		const GLuint pbo = pbos_[write_index_];
		api_bind_buffer(kPixelUnpackBuffer, pbo);
		api_buffer_data(kPixelUnpackBuffer, static_cast<std::ptrdiff_t>(capacity_bytes_), nullptr, kStreamDraw);
		void* mapped = api_map_buffer_range(
			kPixelUnpackBuffer,
			0,
			static_cast<std::ptrdiff_t>(buffer_bytes_),
			kMapWriteBit | kMapInvalidateBufferBit
		);
		if (mapped == nullptr) {
			api_bind_buffer(kPixelUnpackBuffer, 0);
			return false;
		}
		std::memcpy(mapped, src_pixels, buffer_bytes_);
		api_unmap_buffer(kPixelUnpackBuffer);
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture_id));
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height), GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		api_bind_buffer(kPixelUnpackBuffer, 0);
		write_index_ = (write_index_ + 1U) % ring_depth_;
		return true;
#else
		static_cast<void>(texture_id);
		static_cast<void>(width);
		static_cast<void>(height);
		static_cast<void>(depth);
		static_cast<void>(src_pixels);
		return false;
#endif
	}

	void upload_rgba8_with_fallback(uint32_t texture_id, uint32_t width, uint32_t height, size_t depth, const uint8_t* src_pixels) noexcept {
		if (upload_rgba8(texture_id, width, height, depth, src_pixels)) {
			return;
		}
#if defined(GL_RGBA)
		if (texture_id == 0U || width == 0U || height == 0U || src_pixels == nullptr) {
			return;
		}
		if (ensure_api_loaded()) {
			api_bind_buffer(kPixelUnpackBuffer, 0);
		}
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture_id));
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height), GL_RGBA, GL_UNSIGNED_BYTE, src_pixels);
#endif
	}
};

}
