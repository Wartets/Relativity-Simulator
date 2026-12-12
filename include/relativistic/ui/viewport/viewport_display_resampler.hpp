#pragma once

#include "relativistic/render/viewport_display_config.hpp"
#include <GLFW/glfw3.h>
#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#else
#include <GL/gl.h>
#endif
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace Relativistic::UI {

class ViewportDisplayResampler {
public:
	struct PresentOutput {
		uint32_t texture_id{0};
		float uv0_x{0.0f};
		float uv0_y{0.0f};
		float uv1_x{1.0f};
		float uv1_y{1.0f};
	};

private:
#if defined(_WIN32) && !defined(APIENTRY)
#define RELATIVISTIC_GL_APIENTRY __stdcall
#elif defined(APIENTRY)
#define RELATIVISTIC_GL_APIENTRY APIENTRY
#else
#define RELATIVISTIC_GL_APIENTRY
#endif

	using PfnCreateShader = GLuint(RELATIVISTIC_GL_APIENTRY*)(GLenum);
	using PfnShaderSource = void(RELATIVISTIC_GL_APIENTRY*)(GLuint, GLsizei, const char* const*, const GLint*);
	using PfnCompileShader = void(RELATIVISTIC_GL_APIENTRY*)(GLuint);
	using PfnGetShaderiv = void(RELATIVISTIC_GL_APIENTRY*)(GLuint, GLenum, GLint*);
	using PfnDeleteShader = void(RELATIVISTIC_GL_APIENTRY*)(GLuint);
	using PfnCreateProgram = GLuint(RELATIVISTIC_GL_APIENTRY*)();
	using PfnAttachShader = void(RELATIVISTIC_GL_APIENTRY*)(GLuint, GLuint);
	using PfnLinkProgram = void(RELATIVISTIC_GL_APIENTRY*)(GLuint);
	using PfnGetProgramiv = void(RELATIVISTIC_GL_APIENTRY*)(GLuint, GLenum, GLint*);
	using PfnDeleteProgram = void(RELATIVISTIC_GL_APIENTRY*)(GLuint);
	using PfnUseProgram = void(RELATIVISTIC_GL_APIENTRY*)(GLuint);
	using PfnGetUniformLocation = GLint(RELATIVISTIC_GL_APIENTRY*)(GLuint, const char*);
	using PfnUniform1i = void(RELATIVISTIC_GL_APIENTRY*)(GLint, GLint);
	using PfnUniform1f = void(RELATIVISTIC_GL_APIENTRY*)(GLint, GLfloat);
	using PfnUniform2f = void(RELATIVISTIC_GL_APIENTRY*)(GLint, GLfloat, GLfloat);
	using PfnUniform4f = void(RELATIVISTIC_GL_APIENTRY*)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
	using PfnGenFramebuffers = void(RELATIVISTIC_GL_APIENTRY*)(GLsizei, GLuint*);
	using PfnDeleteFramebuffers = void(RELATIVISTIC_GL_APIENTRY*)(GLsizei, const GLuint*);
	using PfnBindFramebuffer = void(RELATIVISTIC_GL_APIENTRY*)(GLenum, GLuint);
	using PfnFramebufferTexture2D = void(RELATIVISTIC_GL_APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint);
	using PfnCheckFramebufferStatus = GLenum(RELATIVISTIC_GL_APIENTRY*)(GLenum);
	using PfnGenVertexArrays = void(RELATIVISTIC_GL_APIENTRY*)(GLsizei, GLuint*);
	using PfnDeleteVertexArrays = void(RELATIVISTIC_GL_APIENTRY*)(GLsizei, const GLuint*);
	using PfnBindVertexArray = void(RELATIVISTIC_GL_APIENTRY*)(GLuint);
	using PfnActiveTexture = void(RELATIVISTIC_GL_APIENTRY*)(GLenum);

#undef RELATIVISTIC_GL_APIENTRY

	static constexpr GLenum kGlFragmentShader = 0x8B30;
	static constexpr GLenum kGlVertexShader = 0x8B31;
	static constexpr GLenum kGlCompileStatus = 0x8B81;
	static constexpr GLenum kGlLinkStatus = 0x8B82;
	static constexpr GLenum kGlFramebuffer = 0x8D40;
	static constexpr GLenum kGlFramebufferBinding = 0x8CA6;
	static constexpr GLenum kGlCurrentProgram = 0x8B8D;
	static constexpr GLenum kGlVertexArrayBinding = 0x85B5;
	static constexpr GLenum kGlActiveTexture = 0x84E0;
	static constexpr GLenum kGlColorAttachment0 = 0x8CE0;
	static constexpr GLenum kGlFramebufferComplete = 0x8CD5;
	static constexpr GLenum kGlTexture0 = 0x84C0;
	static constexpr GLenum kGlRgba16f = 0x881A;
	static constexpr GLenum kGlRgba8 = 0x8058;
	static constexpr GLint kGlClampToEdge = 0x812F;

	PfnCreateShader pfn_create_shader_{nullptr};
	PfnShaderSource pfn_shader_source_{nullptr};
	PfnCompileShader pfn_compile_shader_{nullptr};
	PfnGetShaderiv pfn_get_shaderiv_{nullptr};
	PfnDeleteShader pfn_delete_shader_{nullptr};
	PfnCreateProgram pfn_create_program_{nullptr};
	PfnAttachShader pfn_attach_shader_{nullptr};
	PfnLinkProgram pfn_link_program_{nullptr};
	PfnGetProgramiv pfn_get_programiv_{nullptr};
	PfnDeleteProgram pfn_delete_program_{nullptr};
	PfnUseProgram pfn_use_program_{nullptr};
	PfnGetUniformLocation pfn_get_uniform_location_{nullptr};
	PfnUniform1i pfn_uniform1i_{nullptr};
	PfnUniform1f pfn_uniform1f_{nullptr};
	PfnUniform2f pfn_uniform2f_{nullptr};
	PfnUniform4f pfn_uniform4f_{nullptr};
	PfnGenFramebuffers pfn_gen_framebuffers_{nullptr};
	PfnDeleteFramebuffers pfn_delete_framebuffers_{nullptr};
	PfnBindFramebuffer pfn_bind_framebuffer_{nullptr};
	PfnFramebufferTexture2D pfn_framebuffer_texture2d_{nullptr};
	PfnCheckFramebufferStatus pfn_check_framebuffer_status_{nullptr};
	PfnGenVertexArrays pfn_gen_vertex_arrays_{nullptr};
	PfnDeleteVertexArrays pfn_delete_vertex_arrays_{nullptr};
	PfnBindVertexArray pfn_bind_vertex_array_{nullptr};
	PfnActiveTexture pfn_active_texture_{nullptr};

	GLuint program_{0};
	GLuint vao_{0};
	GLuint fbo_{0};
	GLuint output_texture_{0};
	uint32_t output_w_{0};
	uint32_t output_h_{0};

	GLint loc_source_tex_{-1};
	GLint loc_source_size_{-1};
	GLint loc_target_size_{-1};
	GLint loc_uv_rect_{-1};
	GLint loc_filter_mode_{-1};
	GLint loc_filter_radius_{-1};
	GLint loc_filter_sigma_{-1};
	GLint loc_mitchell_bc_{-1};
	GLint loc_anti_ringing_{-1};
	GLint loc_grade_enabled_{-1};
	GLint loc_grade_contrast_{-1};
	GLint loc_grade_saturation_{-1};
	GLint loc_grade_lift_{-1};
	GLint loc_grade_inv_gamma_{-1};
	GLint loc_grade_gain_{-1};
	GLint loc_grade_highlights_{-1};
	GLint loc_grade_shadows_{-1};
	GLint loc_grade_vignette_{-1};

	bool initialized_{false};
	bool failed_{false};

	template <typename Fn>
	[[nodiscard]] static Fn load_proc(const char* name) noexcept {
		return reinterpret_cast<Fn>(glfwGetProcAddress(name));
	}

	[[nodiscard]] bool load_gl_functions() noexcept {
		pfn_create_shader_ = load_proc<PfnCreateShader>("glCreateShader");
		pfn_shader_source_ = load_proc<PfnShaderSource>("glShaderSource");
		pfn_compile_shader_ = load_proc<PfnCompileShader>("glCompileShader");
		pfn_get_shaderiv_ = load_proc<PfnGetShaderiv>("glGetShaderiv");
		pfn_delete_shader_ = load_proc<PfnDeleteShader>("glDeleteShader");
		pfn_create_program_ = load_proc<PfnCreateProgram>("glCreateProgram");
		pfn_attach_shader_ = load_proc<PfnAttachShader>("glAttachShader");
		pfn_link_program_ = load_proc<PfnLinkProgram>("glLinkProgram");
		pfn_get_programiv_ = load_proc<PfnGetProgramiv>("glGetProgramiv");
		pfn_delete_program_ = load_proc<PfnDeleteProgram>("glDeleteProgram");
		pfn_use_program_ = load_proc<PfnUseProgram>("glUseProgram");
		pfn_get_uniform_location_ = load_proc<PfnGetUniformLocation>("glGetUniformLocation");
		pfn_uniform1i_ = load_proc<PfnUniform1i>("glUniform1i");
		pfn_uniform1f_ = load_proc<PfnUniform1f>("glUniform1f");
		pfn_uniform2f_ = load_proc<PfnUniform2f>("glUniform2f");
		pfn_uniform4f_ = load_proc<PfnUniform4f>("glUniform4f");
		pfn_gen_framebuffers_ = load_proc<PfnGenFramebuffers>("glGenFramebuffers");
		pfn_delete_framebuffers_ = load_proc<PfnDeleteFramebuffers>("glDeleteFramebuffers");
		pfn_bind_framebuffer_ = load_proc<PfnBindFramebuffer>("glBindFramebuffer");
		pfn_framebuffer_texture2d_ = load_proc<PfnFramebufferTexture2D>("glFramebufferTexture2D");
		pfn_check_framebuffer_status_ = load_proc<PfnCheckFramebufferStatus>("glCheckFramebufferStatus");
		pfn_gen_vertex_arrays_ = load_proc<PfnGenVertexArrays>("glGenVertexArrays");
		pfn_delete_vertex_arrays_ = load_proc<PfnDeleteVertexArrays>("glDeleteVertexArrays");
		pfn_bind_vertex_array_ = load_proc<PfnBindVertexArray>("glBindVertexArray");
		pfn_active_texture_ = load_proc<PfnActiveTexture>("glActiveTexture");

		return pfn_create_shader_ && pfn_shader_source_ && pfn_compile_shader_ && pfn_get_shaderiv_
			&& pfn_delete_shader_ && pfn_create_program_ && pfn_attach_shader_ && pfn_link_program_
			&& pfn_get_programiv_ && pfn_delete_program_ && pfn_use_program_ && pfn_get_uniform_location_
			&& pfn_uniform1i_ && pfn_uniform1f_ && pfn_uniform2f_ && pfn_uniform4f_
			&& pfn_gen_framebuffers_ && pfn_delete_framebuffers_ && pfn_bind_framebuffer_
			&& pfn_framebuffer_texture2d_ && pfn_check_framebuffer_status_
			&& pfn_gen_vertex_arrays_ && pfn_delete_vertex_arrays_ && pfn_bind_vertex_array_
			&& pfn_active_texture_;
	}

	[[nodiscard]] GLuint compile_shader(GLenum type, const char* source) const noexcept {
		const GLuint shader = pfn_create_shader_(type);
		if (shader == 0) return 0;
		pfn_shader_source_(shader, 1, &source, nullptr);
		pfn_compile_shader_(shader);
		GLint ok = 0;
		pfn_get_shaderiv_(shader, kGlCompileStatus, &ok);
		if (ok == 0) {
			pfn_delete_shader_(shader);
			return 0;
		}
		return shader;
	}

	[[nodiscard]] bool ensure_initialized() noexcept {
		if (initialized_) return true;
		if (failed_) return false;

		if (!load_gl_functions()) {
			failed_ = true;
			return false;
		}

		static constexpr const char* kVertexSource = R"GLSL(#version 330 core
out vec2 vUv;
void main() {
	vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
	vUv = pos * 0.5 + 0.5;
	gl_Position = vec4(pos, 0.0, 1.0);
}
)GLSL";

		static constexpr const char* kFragmentSource = R"GLSL(#version 330 core
in vec2 vUv;
out vec4 FragColor;

uniform sampler2D uSourceTex;
uniform vec2 uSourceSize;
uniform vec2 uTargetSize;
uniform vec4 uUvRect;
uniform int uFilterMode;
uniform float uFilterRadius;
uniform float uFilterSigma;
uniform vec2 uMitchellBC;
uniform int uAntiRinging;
uniform int uGradeEnabled;
uniform float uGradeContrast;
uniform float uGradeSaturation;
uniform float uGradeLift;
uniform float uGradeInvGamma;
uniform float uGradeGain;
uniform float uGradeHighlights;
uniform float uGradeShadows;
uniform float uGradeVignette;

const float kPi = 3.14159265358979323846;

float grade_channel(float c) {
	c = clamp(c + uGradeLift * (1.0 - c), 0.0, 4.0);
	c = (c - 0.5) * uGradeContrast + 0.5;
	c = max(c, 0.0);
	c = (c > 0.0) ? (pow(c, uGradeInvGamma) * uGradeGain) : 0.0;
	if (uGradeHighlights != 0.0) {
		float w = clamp((c - 0.6) / 0.4, 0.0, 1.0);
		c += uGradeHighlights * w * (1.0 - c) * 0.5;
	}
	if (uGradeShadows != 0.0) {
		float w = clamp(1.0 - c / 0.4, 0.0, 1.0);
		c += uGradeShadows * w * c * 0.5;
	}
	return clamp(c, 0.0, 1.0);
}

vec4 apply_color_grading(vec4 col) {
	if (uGradeEnabled == 0) {
		return col;
	}
	float gr = grade_channel(col.r);
	float gg = grade_channel(col.g);
	float gb = grade_channel(col.b);
	float luma = 0.2126 * gr + 0.7152 * gg + 0.0722 * gb;
	gr = clamp(luma + (gr - luma) * uGradeSaturation, 0.0, 1.0);
	gg = clamp(luma + (gg - luma) * uGradeSaturation, 0.0, 1.0);
	gb = clamp(luma + (gb - luma) * uGradeSaturation, 0.0, 1.0);
	if (uGradeVignette > 0.0) {
		vec2 d = vUv - vec2(0.5);
		float dist_sq = min(dot(d, d) * 2.0, 1.0);
		float falloff = 1.0 - uGradeVignette * dist_sq;
		gr *= falloff;
		gg *= falloff;
		gb *= falloff;
	}
	return vec4(gr, gg, gb, clamp(col.a, 0.0, 1.0));
}

float sinc_pi(float x) {
	float ax = abs(x);
	if (ax < 1.0e-5) return 1.0;
	float px = kPi * ax;
	return sin(px) / px;
}

float bessel_j1(float x) {
	float ax = abs(x);
	if (ax < 3.75) {
		float y = (x / 3.75) * (x / 3.75);
		return x * (0.5 + y * (-0.56249985 + y * (0.21093573 + y * (-0.03954289 + y * 0.00443319))));
	}
	float y = 3.75 / ax;
	float f0 = 0.79788456 + y * (-0.00000077 + y * (-0.00552740 + y * 0.00009512));
	float theta0 = ax - 2.35619449 + y * (0.04411179 + y * (-0.00008449 - y * 0.00076126));
	float res = (f0 / sqrt(ax)) * cos(theta0);
	return (x < 0.0) ? -res : res;
}

float jinc_pi(float r) {
	if (r < 1.0e-4) return 1.0;
	float pr = kPi * r;
	return 2.0 * bessel_j1(pr) / pr;
}

float keys_cubic(float x, float a) {
	float ax = abs(x);
	if (ax < 1.0) {
		return ((a + 2.0) * ax - (a + 3.0)) * ax * ax + 1.0;
	}
	if (ax < 2.0) {
		return (((a * ax - 5.0 * a) * ax + 8.0 * a) * ax) - 4.0 * a;
	}
	return 0.0;
}

float mitchell_cubic(float x, float B, float C) {
	float ax = abs(x);
	float ax2 = ax * ax;
	float ax3 = ax2 * ax;
	if (ax < 1.0) {
		return ((12.0 - 9.0 * B - 6.0 * C) * ax3 + (-18.0 + 12.0 * B + 6.0 * C) * ax2 + (6.0 - 2.0 * B)) * (1.0 / 6.0);
	}
	if (ax < 2.0) {
		return ((-B - 6.0 * C) * ax3 + (6.0 * B + 30.0 * C) * ax2 + (-12.0 * B - 48.0 * C) * ax + (8.0 * B + 24.0 * C)) * (1.0 / 6.0);
	}
	return 0.0;
}

float eval_1d_kernel(float x, int mode, float radius, float sigma, float B, float C, float scale_axis) {
	float ax = abs(x);
	if (mode == 1) {
		return max(1.0 - ax, 0.0);
	}
	if (mode == 2) {
		return keys_cubic(x, -0.75);
	}
	if (mode == 3) {
		if (ax >= radius) return 0.0;
		return sinc_pi(x) * sinc_pi(x / radius);
	}
	if (mode == 4) {
		return mitchell_cubic(x, 1.0, 0.0);
	}
	if (mode == 5) {
		if (ax >= radius) return 0.0;
		return sinc_pi(x);
	}
	if (mode == 6) {
		if (ax >= 1.0) return 0.0;
		return (2.0 * ax - 3.0) * ax * ax + 1.0;
	}
	if (mode == 7) {
		return mitchell_cubic(x, B, C);
	}
	if (mode == 8) {
		return mitchell_cubic(x, 0.0, 0.5);
	}
	if (mode == 10) {
		float box_r = max(0.5, 0.5 * scale_axis);
		return (ax <= box_r) ? 1.0 : 0.0;
	}
	if (mode == 11) {
		if (ax >= radius) return 0.0;
		return sinc_pi(x) * (0.54 + 0.46 * cos(kPi * x / radius));
	}
	if (mode == 12) {
		if (ax >= radius) return 0.0;
		return sinc_pi(x) * (0.42 + 0.50 * cos(kPi * x / radius) + 0.08 * cos(2.0 * kPi * x / radius));
	}
	if (mode == 13) {
		if (ax >= radius) return 0.0;
		return exp(-0.5 * (ax * ax) / max(sigma * sigma, 1.0e-4));
	}
	if (mode == 15) {
		if (ax < 0.5) return 0.75 - ax * ax;
		if (ax < 1.5) {
			float t = 1.5 - ax;
			return 0.5 * t * t;
		}
		return 0.0;
	}
	return 0.0;
}

void main() {
	vec2 sample_uv = mix(uUvRect.xy, uUvRect.zw, vUv);
	ivec2 src_dim = max(ivec2(uSourceSize + 0.5), ivec2(1));
	ivec2 max_coord = src_dim - ivec2(1);

	if (uFilterMode == 0) {
		ivec2 p = clamp(ivec2(floor(sample_uv * uSourceSize)), ivec2(0), max_coord);
		FragColor = apply_color_grading(texelFetch(uSourceTex, p, 0));
		return;
	}

	vec2 tex_pos = sample_uv * uSourceSize - 0.5;
	ivec2 base_i = ivec2(floor(tex_pos));

	if (uFilterMode == 9) {
		vec2 edge_pos = sample_uv * uSourceSize;
		vec2 scale = max((uUvRect.zw - uUvRect.xy) * uSourceSize / max(uTargetSize, vec2(1.0)), vec2(1.0e-4));
		vec2 half_span = 0.5 * scale;
		ivec2 min_i = ivec2(floor(edge_pos - half_span));
		ivec2 max_i = ivec2(floor(edge_pos + half_span));
		int rx = clamp(max_i.x - min_i.x, 0, 8);
		int ry = clamp(max_i.y - min_i.y, 0, 8);
		float stride_x = (max_i.x - min_i.x > 8) ? float(max_i.x - min_i.x) / 8.0 : 1.0;
		float stride_y = (max_i.y - min_i.y > 8) ? float(max_i.y - min_i.y) / 8.0 : 1.0;
		vec4 accum = vec4(0.0);
		float wsum = 0.0;
		for (int sy = 0; sy <= ry; ++sy) {
			int iy = min_i.y + int(floor(float(sy) * stride_y + 0.5));
			float oy = max(0.0, min(edge_pos.y + half_span.y, float(iy + 1)) - max(edge_pos.y - half_span.y, float(iy)));
			int cy = clamp(iy, 0, max_coord.y);
			for (int sx = 0; sx <= rx; ++sx) {
				int ix = min_i.x + int(floor(float(sx) * stride_x + 0.5));
				float ox = max(0.0, min(edge_pos.x + half_span.x, float(ix + 1)) - max(edge_pos.x - half_span.x, float(ix)));
				float w = ox * oy;
				if (w > 0.0) {
					accum += texelFetch(uSourceTex, ivec2(clamp(ix, 0, max_coord.x), cy), 0) * w;
					wsum += w;
				}
			}
		}
		vec4 area_res = (wsum > 1.0e-8) ? (accum / wsum) : texelFetch(uSourceTex, clamp(ivec2(floor(edge_pos)), ivec2(0), max_coord), 0);
		FragColor = apply_color_grading(area_res);
		return;
	}

	float R = 2.0;
	if (uFilterMode == 1 || uFilterMode == 6) {
		R = 1.0;
	} else if (uFilterMode == 3 || uFilterMode == 5 || uFilterMode == 11 || uFilterMode == 12 || uFilterMode == 14) {
		R = clamp(uFilterRadius, 2.0, 4.0);
	} else if (uFilterMode == 13) {
		R = clamp(ceil(uFilterSigma * 3.0), 2.0, 4.0);
	} else if (uFilterMode == 10) {
		vec2 scale_box = max((uUvRect.zw - uUvRect.xy) * uSourceSize / max(uTargetSize, vec2(1.0)), vec2(1.0));
		R = clamp(max(scale_box.x, scale_box.y) * 0.5, 1.0, 4.0);
	}

	int ir = int(ceil(R));
	int tap_min = 1 - ir;
	int tap_max = ir;

	if (uFilterMode == 14) {
		vec4 accum = vec4(0.0);
		float wsum = 0.0;
		for (int dy = tap_min; dy <= tap_max; ++dy) {
			int cy = clamp(base_i.y + dy, 0, max_coord.y);
			float fy = float(base_i.y + dy) - tex_pos.y;
			for (int dx = tap_min; dx <= tap_max; ++dx) {
				float fx = float(base_i.x + dx) - tex_pos.x;
				float dist = sqrt(fx * fx + fy * fy);
				if (dist < R) {
					float win = 0.42 + 0.50 * cos(kPi * dist / R) + 0.08 * cos(2.0 * kPi * dist / R);
					float w = jinc_pi(dist) * win;
					accum += texelFetch(uSourceTex, ivec2(clamp(base_i.x + dx, 0, max_coord.x), cy), 0) * w;
					wsum += w;
				}
			}
		}
		vec4 res = (abs(wsum) > 1.0e-6) ? (accum / wsum) : texelFetch(uSourceTex, clamp(base_i, ivec2(0), max_coord), 0);
		if (uAntiRinging != 0) {
			vec3 n00 = texelFetch(uSourceTex, clamp(base_i, ivec2(0), max_coord), 0).rgb;
			vec3 n10 = texelFetch(uSourceTex, clamp(base_i + ivec2(1, 0), ivec2(0), max_coord), 0).rgb;
			vec3 n01 = texelFetch(uSourceTex, clamp(base_i + ivec2(0, 1), ivec2(0), max_coord), 0).rgb;
			vec3 n11 = texelFetch(uSourceTex, clamp(base_i + ivec2(1, 1), ivec2(0), max_coord), 0).rgb;
			vec3 lo = min(min(n00, n10), min(n01, n11));
			vec3 hi = max(max(n00, n10), max(n01, n11));
			res.rgb = clamp(res.rgb, lo, hi);
		}
		FragColor = apply_color_grading(vec4(clamp(res.rgb, 0.0, 1.0), clamp(res.a, 0.0, 1.0)));
		return;
	}

	vec2 scale_axis = max((uUvRect.zw - uUvRect.xy) * uSourceSize / max(uTargetSize, vec2(1.0)), vec2(1.0));
	float wx[8];
	float wy[8];
	int count = tap_max - tap_min + 1;
	for (int i = 0; i < count; ++i) {
		int d = tap_min + i;
		wx[i] = eval_1d_kernel(float(base_i.x + d) - tex_pos.x, uFilterMode, R, uFilterSigma, uMitchellBC.x, uMitchellBC.y, scale_axis.x);
		wy[i] = eval_1d_kernel(float(base_i.y + d) - tex_pos.y, uFilterMode, R, uFilterSigma, uMitchellBC.x, uMitchellBC.y, scale_axis.y);
	}

	vec4 accum = vec4(0.0);
	float wsum = 0.0;
	for (int j = 0; j < count; ++j) {
		int cy = clamp(base_i.y + tap_min + j, 0, max_coord.y);
		float w_row = wy[j];
		if (w_row == 0.0) continue;
		vec4 row_sum = vec4(0.0);
		float row_w = 0.0;
		for (int i = 0; i < count; ++i) {
			float w_col = wx[i];
			if (w_col == 0.0) continue;
			int cx = clamp(base_i.x + tap_min + i, 0, max_coord.x);
			row_sum += texelFetch(uSourceTex, ivec2(cx, cy), 0) * w_col;
			row_w += w_col;
		}
		accum += row_sum * w_row;
		wsum += row_w * w_row;
	}

	vec4 res = (abs(wsum) > 1.0e-6) ? (accum / wsum) : texelFetch(uSourceTex, clamp(base_i, ivec2(0), max_coord), 0);
	if (uAntiRinging != 0) {
		vec3 n00 = texelFetch(uSourceTex, clamp(base_i, ivec2(0), max_coord), 0).rgb;
		vec3 n10 = texelFetch(uSourceTex, clamp(base_i + ivec2(1, 0), ivec2(0), max_coord), 0).rgb;
		vec3 n01 = texelFetch(uSourceTex, clamp(base_i + ivec2(0, 1), ivec2(0), max_coord), 0).rgb;
		vec3 n11 = texelFetch(uSourceTex, clamp(base_i + ivec2(1, 1), ivec2(0), max_coord), 0).rgb;
		vec3 lo = min(min(n00, n10), min(n01, n11));
		vec3 hi = max(max(n00, n10), max(n01, n11));
		res.rgb = clamp(res.rgb, lo, hi);
	}
	FragColor = apply_color_grading(vec4(clamp(res.rgb, 0.0, 1.0), clamp(res.a, 0.0, 1.0)));
}
)GLSL";

		const GLuint vs = compile_shader(kGlVertexShader, kVertexSource);
		const GLuint fs = compile_shader(kGlFragmentShader, kFragmentSource);
		if (vs == 0 || fs == 0) {
			if (vs != 0) pfn_delete_shader_(vs);
			if (fs != 0) pfn_delete_shader_(fs);
			failed_ = true;
			return false;
		}

		program_ = pfn_create_program_();
		pfn_attach_shader_(program_, vs);
		pfn_attach_shader_(program_, fs);
		pfn_link_program_(program_);
		pfn_delete_shader_(vs);
		pfn_delete_shader_(fs);

		GLint linked = 0;
		pfn_get_programiv_(program_, kGlLinkStatus, &linked);
		if (linked == 0) {
			pfn_delete_program_(program_);
			program_ = 0;
			failed_ = true;
			return false;
		}

		loc_source_tex_ = pfn_get_uniform_location_(program_, "uSourceTex");
		loc_source_size_ = pfn_get_uniform_location_(program_, "uSourceSize");
		loc_target_size_ = pfn_get_uniform_location_(program_, "uTargetSize");
		loc_uv_rect_ = pfn_get_uniform_location_(program_, "uUvRect");
		loc_filter_mode_ = pfn_get_uniform_location_(program_, "uFilterMode");
		loc_filter_radius_ = pfn_get_uniform_location_(program_, "uFilterRadius");
		loc_filter_sigma_ = pfn_get_uniform_location_(program_, "uFilterSigma");
		loc_mitchell_bc_ = pfn_get_uniform_location_(program_, "uMitchellBC");
		loc_anti_ringing_ = pfn_get_uniform_location_(program_, "uAntiRinging");
		loc_grade_enabled_ = pfn_get_uniform_location_(program_, "uGradeEnabled");
		loc_grade_contrast_ = pfn_get_uniform_location_(program_, "uGradeContrast");
		loc_grade_saturation_ = pfn_get_uniform_location_(program_, "uGradeSaturation");
		loc_grade_lift_ = pfn_get_uniform_location_(program_, "uGradeLift");
		loc_grade_inv_gamma_ = pfn_get_uniform_location_(program_, "uGradeInvGamma");
		loc_grade_gain_ = pfn_get_uniform_location_(program_, "uGradeGain");
		loc_grade_highlights_ = pfn_get_uniform_location_(program_, "uGradeHighlights");
		loc_grade_shadows_ = pfn_get_uniform_location_(program_, "uGradeShadows");
		loc_grade_vignette_ = pfn_get_uniform_location_(program_, "uGradeVignette");

		pfn_gen_vertex_arrays_(1, &vao_);
		pfn_gen_framebuffers_(1, &fbo_);
		initialized_ = (vao_ != 0 && fbo_ != 0);
		if (!initialized_) {
			shutdown();
			failed_ = true;
			return false;
		}
		return true;
	}

	[[nodiscard]] bool ensure_fbo_target(uint32_t target_w, uint32_t target_h) noexcept {
		if (output_texture_ != 0 && output_w_ == target_w && output_h_ == target_h) {
			return true;
		}

		if (output_texture_ == 0) {
			glGenTextures(1, &output_texture_);
		}
		glBindTexture(GL_TEXTURE_2D, output_texture_);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kGlClampToEdge);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kGlClampToEdge);
		glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(kGlRgba16f), static_cast<GLsizei>(target_w), static_cast<GLsizei>(target_h), 0, GL_RGBA, GL_FLOAT, nullptr);

		GLint prev_fbo = 0;
		glGetIntegerv(kGlFramebufferBinding, &prev_fbo);
		pfn_bind_framebuffer_(kGlFramebuffer, fbo_);
		pfn_framebuffer_texture2d_(kGlFramebuffer, kGlColorAttachment0, GL_TEXTURE_2D, output_texture_, 0);
		if (pfn_check_framebuffer_status_(kGlFramebuffer) != kGlFramebufferComplete) {
			glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(kGlRgba8), static_cast<GLsizei>(target_w), static_cast<GLsizei>(target_h), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			pfn_framebuffer_texture2d_(kGlFramebuffer, kGlColorAttachment0, GL_TEXTURE_2D, output_texture_, 0);
			if (pfn_check_framebuffer_status_(kGlFramebuffer) != kGlFramebufferComplete) {
				pfn_bind_framebuffer_(kGlFramebuffer, static_cast<GLuint>(prev_fbo));
				return false;
			}
		}
		pfn_bind_framebuffer_(kGlFramebuffer, static_cast<GLuint>(prev_fbo));

		output_w_ = target_w;
		output_h_ = target_h;
		return true;
	}

public:
	ViewportDisplayResampler() = default;

	~ViewportDisplayResampler() noexcept {
		shutdown();
	}

	ViewportDisplayResampler(const ViewportDisplayResampler&) = delete;
	ViewportDisplayResampler& operator=(const ViewportDisplayResampler&) = delete;

	void shutdown() noexcept {
		if (output_texture_ != 0) {
			glDeleteTextures(1, &output_texture_);
			output_texture_ = 0;
		}
		output_w_ = 0;
		output_h_ = 0;
		if (fbo_ != 0 && pfn_delete_framebuffers_ != nullptr) {
			pfn_delete_framebuffers_(1, &fbo_);
			fbo_ = 0;
		}
		if (vao_ != 0 && pfn_delete_vertex_arrays_ != nullptr) {
			pfn_delete_vertex_arrays_(1, &vao_);
			vao_ = 0;
		}
		if (program_ != 0 && pfn_delete_program_ != nullptr) {
			pfn_delete_program_(program_);
			program_ = 0;
		}
		initialized_ = false;
	}

	[[nodiscard]] bool has_failed() const noexcept {
		return failed_;
	}

	[[nodiscard]] PresentOutput present(
		uint32_t source_texture,
		uint32_t source_w,
		uint32_t source_h,
		uint32_t target_w,
		uint32_t target_h,
		float uv0_x,
		float uv0_y,
		float uv1_x,
		float uv1_y,
		const Render::ViewportDisplayConfig& cfg,
		const Render::ViewportColorGradingConfig& grading = {}
	) noexcept {
		PresentOutput fallback{source_texture, uv0_x, uv0_y, uv1_x, uv1_y};
		if (source_texture == 0 || source_w == 0U || source_h == 0U || target_w == 0U || target_h == 0U) {
			return fallback;
		}

		const bool use_gpu_grading = grading.enabled && !grading.is_identity();
		if (!use_gpu_grading && cfg.pixel_filter == Render::ViewportPixelFilterMode::NearestNeighbor) {
			glBindTexture(GL_TEXTURE_2D, source_texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			return fallback;
		}

		if (!use_gpu_grading && cfg.pixel_filter == Render::ViewportPixelFilterMode::Bilinear) {
			glBindTexture(GL_TEXTURE_2D, source_texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			return fallback;
		}

		if (!ensure_initialized()) {
			glBindTexture(GL_TEXTURE_2D, source_texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			return fallback;
		}

		const uint32_t clamped_w = std::clamp(target_w, 1U, 8192U);
		const uint32_t clamped_h = std::clamp(target_h, 1U, 8192U);
		if (!ensure_fbo_target(clamped_w, clamped_h)) {
			glBindTexture(GL_TEXTURE_2D, source_texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			return fallback;
		}

		GLint prev_viewport[4]{0, 0, 0, 0};
		GLint prev_fbo = 0;
		GLint prev_program = 0;
		GLint prev_vao = 0;
		GLint prev_active_tex = 0;
		GLint prev_tex2d = 0;
		glGetIntegerv(GL_VIEWPORT, prev_viewport);
		glGetIntegerv(kGlFramebufferBinding, &prev_fbo);
		glGetIntegerv(kGlCurrentProgram, &prev_program);
		glGetIntegerv(kGlVertexArrayBinding, &prev_vao);
		glGetIntegerv(kGlActiveTexture, &prev_active_tex);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex2d);

		const GLboolean was_blend = glIsEnabled(GL_BLEND);
		const GLboolean was_cull = glIsEnabled(GL_CULL_FACE);
		const GLboolean was_depth = glIsEnabled(GL_DEPTH_TEST);
		const GLboolean was_scissor = glIsEnabled(GL_SCISSOR_TEST);
		if (was_blend) glDisable(GL_BLEND);
		if (was_cull) glDisable(GL_CULL_FACE);
		if (was_depth) glDisable(GL_DEPTH_TEST);
		if (was_scissor) glDisable(GL_SCISSOR_TEST);

		pfn_bind_framebuffer_(kGlFramebuffer, fbo_);
		glViewport(0, 0, static_cast<GLsizei>(clamped_w), static_cast<GLsizei>(clamped_h));
		pfn_use_program_(program_);
		pfn_bind_vertex_array_(vao_);
		pfn_active_texture_(kGlTexture0);
		glBindTexture(GL_TEXTURE_2D, source_texture);

		pfn_uniform1i_(loc_source_tex_, 0);
		pfn_uniform2f_(loc_source_size_, static_cast<float>(source_w), static_cast<float>(source_h));
		pfn_uniform2f_(loc_target_size_, static_cast<float>(clamped_w), static_cast<float>(clamped_h));
		pfn_uniform4f_(loc_uv_rect_, uv0_x, uv0_y, uv1_x, uv1_y);
		pfn_uniform1i_(loc_filter_mode_, static_cast<int>(cfg.pixel_filter));
		pfn_uniform1f_(loc_filter_radius_, cfg.filter_radius);
		pfn_uniform1f_(loc_filter_sigma_, cfg.filter_sigma);
		pfn_uniform2f_(loc_mitchell_bc_, cfg.filter_mitchell_b, cfg.filter_mitchell_c);
		pfn_uniform1i_(loc_anti_ringing_, cfg.filter_anti_ringing ? 1 : 0);
		pfn_uniform1i_(loc_grade_enabled_, use_gpu_grading ? 1 : 0);
		pfn_uniform1f_(loc_grade_contrast_, grading.contrast);
		pfn_uniform1f_(loc_grade_saturation_, grading.saturation);
		pfn_uniform1f_(loc_grade_lift_, grading.lift);
		pfn_uniform1f_(loc_grade_inv_gamma_, 1.0f / std::max(grading.gamma, 0.01f));
		pfn_uniform1f_(loc_grade_gain_, grading.gain);
		pfn_uniform1f_(loc_grade_highlights_, grading.highlights);
		pfn_uniform1f_(loc_grade_shadows_, grading.shadows);
		pfn_uniform1f_(loc_grade_vignette_, grading.vignette_strength);

		glDrawArrays(GL_TRIANGLES, 0, 3);

		if (was_blend) glEnable(GL_BLEND);
		if (was_cull) glEnable(GL_CULL_FACE);
		if (was_depth) glEnable(GL_DEPTH_TEST);
		if (was_scissor) glEnable(GL_SCISSOR_TEST);

		pfn_bind_vertex_array_(static_cast<GLuint>(prev_vao));
		pfn_use_program_(static_cast<GLuint>(prev_program));
		pfn_bind_framebuffer_(kGlFramebuffer, static_cast<GLuint>(prev_fbo));
		pfn_active_texture_(static_cast<GLenum>(prev_active_tex));
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev_tex2d));
		glViewport(prev_viewport[0], prev_viewport[1], prev_viewport[2], prev_viewport[3]);

		return PresentOutput{output_texture_, 0.0f, 0.0f, 1.0f, 1.0f};
	}
};

}
