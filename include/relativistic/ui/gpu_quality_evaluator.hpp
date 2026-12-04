#pragma once

#include "relativistic/orchestrator/performance_auto_tuner.hpp"
#include <GLFW/glfw3.h>
#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#else
#include <GL/gl.h>
#endif
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Relativistic::UI {

class GpuQualityEvaluator {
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
	static constexpr GLenum kGlTexture1 = 0x84C1;
	static constexpr GLenum kGlRgba32f = 0x8814;
	static constexpr GLenum kGlRgba16f = 0x881A;
	static constexpr GLint kGlClampToEdge = 0x812F;

	static constexpr uint32_t kRefWidth = 256U;
	static constexpr uint32_t kRefHeight = 144U;
	static constexpr uint32_t kGridWidth = 16U;
	static constexpr uint32_t kGridHeight = 16U;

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
	PfnGenFramebuffers pfn_gen_framebuffers_{nullptr};
	PfnDeleteFramebuffers pfn_delete_framebuffers_{nullptr};
	PfnBindFramebuffer pfn_bind_framebuffer_{nullptr};
	PfnFramebufferTexture2D pfn_framebuffer_texture2d_{nullptr};
	PfnCheckFramebufferStatus pfn_check_framebuffer_status_{nullptr};
	PfnGenVertexArrays pfn_gen_vertex_arrays_{nullptr};
	PfnDeleteVertexArrays pfn_delete_vertex_arrays_{nullptr};
	PfnBindVertexArray pfn_bind_vertex_array_{nullptr};
	PfnActiveTexture pfn_active_texture_{nullptr};

	GLuint copy_program_{0};
	GLuint eval_program_{0};
	GLuint vao_{0};
	GLuint fbo_{0};
	GLuint ref_texture_{0};
	GLuint metric_texture_{0};
	GLint loc_copy_tex_{-1};
	GLint loc_eval_ref_{-1};
	GLint loc_eval_cand_{-1};

	bool initialized_{false};
	bool failed_{false};
	bool has_reference_{false};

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
			&& pfn_uniform1i_ && pfn_gen_framebuffers_ && pfn_delete_framebuffers_ && pfn_bind_framebuffer_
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

	[[nodiscard]] GLuint build_program(const char* vs_src, const char* fs_src) const noexcept {
		const GLuint vs = compile_shader(kGlVertexShader, vs_src);
		const GLuint fs = compile_shader(kGlFragmentShader, fs_src);
		if (vs == 0 || fs == 0) {
			if (vs != 0) pfn_delete_shader_(vs);
			if (fs != 0) pfn_delete_shader_(fs);
			return 0;
		}
		const GLuint prog = pfn_create_program_();
		pfn_attach_shader_(prog, vs);
		pfn_attach_shader_(prog, fs);
		pfn_link_program_(prog);
		pfn_delete_shader_(vs);
		pfn_delete_shader_(fs);
		GLint linked = 0;
		pfn_get_programiv_(prog, kGlLinkStatus, &linked);
		if (linked == 0) {
			pfn_delete_program_(prog);
			return 0;
		}
		return prog;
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

		static constexpr const char* kCopyFragment = R"GLSL(#version 330 core
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uSourceTex;
void main() {
	FragColor = texture(uSourceTex, vUv);
}
)GLSL";

		static constexpr const char* kEvalFragment = R"GLSL(#version 330 core
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uRefTex;
uniform sampler2D uCandTex;

float luma(vec3 c) {
	return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

void main() {
	vec2 block_size = vec2(1.0 / 16.0, 1.0 / 16.0);
	vec2 base_uv = floor(vUv * 16.0) * block_size;
	vec2 step_uv = block_size * 0.25;
	vec2 grad_eps = vec2(1.0 / 256.0, 1.0 / 144.0);

	float sum_r = 0.0;
	float sum_c = 0.0;
	float sum_rr = 0.0;
	float sum_cc = 0.0;
	float sum_rc = 0.0;
	float mse_sum = 0.0;
	float edge_sum = 0.0;
	const float N = 16.0;

	for (int iy = 0; iy < 4; ++iy) {
		for (int ix = 0; ix < 4; ++ix) {
			vec2 uv = base_uv + (vec2(float(ix), float(iy)) + 0.5) * step_uv;
			vec3 ref_rgb = clamp(texture(uRefTex, uv).rgb, 0.0, 1.0);
			vec3 cand_rgb = clamp(texture(uCandTex, uv).rgb, 0.0, 1.0);
			vec3 diff = ref_rgb - cand_rgb;
			mse_sum += dot(diff, diff) / 3.0;

			float lr = luma(ref_rgb);
			float lc = luma(cand_rgb);
			sum_r += lr;
			sum_c += lc;
			sum_rr += lr * lr;
			sum_cc += lc * lc;
			sum_rc += lr * lc;

			float gr_x = luma(texture(uRefTex, uv + vec2(grad_eps.x, 0.0)).rgb) - luma(texture(uRefTex, uv - vec2(grad_eps.x, 0.0)).rgb);
			float gr_y = luma(texture(uRefTex, uv + vec2(0.0, grad_eps.y)).rgb) - luma(texture(uRefTex, uv - vec2(0.0, grad_eps.y)).rgb);
			float gc_x = luma(texture(uCandTex, uv + vec2(grad_eps.x, 0.0)).rgb) - luma(texture(uCandTex, uv - vec2(grad_eps.x, 0.0)).rgb);
			float gc_y = luma(texture(uCandTex, uv + vec2(0.0, grad_eps.y)).rgb) - luma(texture(uCandTex, uv - vec2(0.0, grad_eps.y)).rgb);
			float mag_r = length(vec2(gr_x, gr_y));
			float mag_c = length(vec2(gc_x, gc_y));
			float denom_g = max(mag_r + mag_c, 0.04);
			edge_sum += clamp(1.0 - abs(mag_r - mag_c) / denom_g, 0.0, 1.0);
		}
	}

	float mu_r = sum_r / N;
	float mu_c = sum_c / N;
	float var_r = max(sum_rr / N - mu_r * mu_r, 0.0);
	float var_c = max(sum_cc / N - mu_c * mu_c, 0.0);
	float cov_rc = sum_rc / N - mu_r * mu_c;

	const float c1 = 0.0001;
	const float c2 = 0.0009;
	float ssim = ((2.0 * mu_r * mu_c + c1) * (2.0 * cov_rc + c2)) / ((mu_r * mu_r + mu_c * mu_c + c1) * (var_r + var_c + c2));

	FragColor = vec4(mse_sum / N, clamp(ssim, 0.0, 1.0), edge_sum / N, 1.0);
}
)GLSL";

		copy_program_ = build_program(kVertexSource, kCopyFragment);
		eval_program_ = build_program(kVertexSource, kEvalFragment);
		if (copy_program_ == 0 || eval_program_ == 0) {
			shutdown();
			failed_ = true;
			return false;
		}

		loc_copy_tex_ = pfn_get_uniform_location_(copy_program_, "uSourceTex");
		loc_eval_ref_ = pfn_get_uniform_location_(eval_program_, "uRefTex");
		loc_eval_cand_ = pfn_get_uniform_location_(eval_program_, "uCandTex");

		pfn_gen_vertex_arrays_(1, &vao_);
		pfn_gen_framebuffers_(1, &fbo_);

		glGenTextures(1, &ref_texture_);
		glBindTexture(GL_TEXTURE_2D, ref_texture_);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kGlClampToEdge);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kGlClampToEdge);
		glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(kGlRgba16f), static_cast<GLsizei>(kRefWidth), static_cast<GLsizei>(kRefHeight), 0, GL_RGBA, GL_FLOAT, nullptr);

		glGenTextures(1, &metric_texture_);
		glBindTexture(GL_TEXTURE_2D, metric_texture_);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kGlClampToEdge);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kGlClampToEdge);
		glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(kGlRgba32f), static_cast<GLsizei>(kGridWidth), static_cast<GLsizei>(kGridHeight), 0, GL_RGBA, GL_FLOAT, nullptr);

		initialized_ = (vao_ != 0 && fbo_ != 0 && ref_texture_ != 0 && metric_texture_ != 0);
		if (!initialized_) {
			shutdown();
			failed_ = true;
			return false;
		}
		return true;
	}

	struct SavedGlState {
		GLint viewport[4]{0, 0, 0, 0};
		GLint fbo{0};
		GLint program{0};
		GLint vao{0};
		GLint active_tex{0};
		GLint tex2d{0};
		GLboolean blend{GL_FALSE};
		GLboolean cull{GL_FALSE};
		GLboolean depth{GL_FALSE};
		GLboolean scissor{GL_FALSE};
	};

	[[nodiscard]] SavedGlState push_state() const noexcept {
		SavedGlState s{};
		glGetIntegerv(GL_VIEWPORT, s.viewport);
		glGetIntegerv(kGlFramebufferBinding, &s.fbo);
		glGetIntegerv(kGlCurrentProgram, &s.program);
		glGetIntegerv(kGlVertexArrayBinding, &s.vao);
		glGetIntegerv(kGlActiveTexture, &s.active_tex);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.tex2d);
		s.blend = glIsEnabled(GL_BLEND);
		s.cull = glIsEnabled(GL_CULL_FACE);
		s.depth = glIsEnabled(GL_DEPTH_TEST);
		s.scissor = glIsEnabled(GL_SCISSOR_TEST);
		if (s.blend) glDisable(GL_BLEND);
		if (s.cull) glDisable(GL_CULL_FACE);
		if (s.depth) glDisable(GL_DEPTH_TEST);
		if (s.scissor) glDisable(GL_SCISSOR_TEST);
		return s;
	}

	void pop_state(const SavedGlState& s) const noexcept {
		if (s.blend) glEnable(GL_BLEND);
		if (s.cull) glEnable(GL_CULL_FACE);
		if (s.depth) glEnable(GL_DEPTH_TEST);
		if (s.scissor) glEnable(GL_SCISSOR_TEST);
		pfn_bind_vertex_array_(static_cast<GLuint>(s.vao));
		pfn_use_program_(static_cast<GLuint>(s.program));
		pfn_bind_framebuffer_(kGlFramebuffer, static_cast<GLuint>(s.fbo));
		pfn_active_texture_(static_cast<GLenum>(s.active_tex));
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(s.tex2d));
		glViewport(s.viewport[0], s.viewport[1], s.viewport[2], s.viewport[3]);
	}

public:
	GpuQualityEvaluator() = default;

	~GpuQualityEvaluator() noexcept {
		shutdown();
	}

	GpuQualityEvaluator(const GpuQualityEvaluator&) = delete;
	GpuQualityEvaluator& operator=(const GpuQualityEvaluator&) = delete;

	void shutdown() noexcept {
		if (ref_texture_ != 0) {
			glDeleteTextures(1, &ref_texture_);
			ref_texture_ = 0;
		}
		if (metric_texture_ != 0) {
			glDeleteTextures(1, &metric_texture_);
			metric_texture_ = 0;
		}
		if (fbo_ != 0 && pfn_delete_framebuffers_ != nullptr) {
			pfn_delete_framebuffers_(1, &fbo_);
			fbo_ = 0;
		}
		if (vao_ != 0 && pfn_delete_vertex_arrays_ != nullptr) {
			pfn_delete_vertex_arrays_(1, &vao_);
			vao_ = 0;
		}
		if (copy_program_ != 0 && pfn_delete_program_ != nullptr) {
			pfn_delete_program_(copy_program_);
			copy_program_ = 0;
		}
		if (eval_program_ != 0 && pfn_delete_program_ != nullptr) {
			pfn_delete_program_(eval_program_);
			eval_program_ = 0;
		}
		initialized_ = false;
		has_reference_ = false;
	}

	[[nodiscard]] bool capture_reference(uint32_t source_texture, uint32_t width, uint32_t height) noexcept {
		if (source_texture == 0U || width == 0U || height == 0U || !ensure_initialized()) {
			return false;
		}
		const SavedGlState saved = push_state();

		pfn_bind_framebuffer_(kGlFramebuffer, fbo_);
		pfn_framebuffer_texture2d_(kGlFramebuffer, kGlColorAttachment0, GL_TEXTURE_2D, ref_texture_, 0);
		if (pfn_check_framebuffer_status_(kGlFramebuffer) != kGlFramebufferComplete) {
			pop_state(saved);
			return false;
		}

		glViewport(0, 0, static_cast<GLsizei>(kRefWidth), static_cast<GLsizei>(kRefHeight));
		pfn_use_program_(copy_program_);
		pfn_bind_vertex_array_(vao_);
		pfn_active_texture_(kGlTexture0);
		glBindTexture(GL_TEXTURE_2D, source_texture);
		pfn_uniform1i_(loc_copy_tex_, 0);
		glDrawArrays(GL_TRIANGLES, 0, 3);

		pop_state(saved);
		has_reference_ = true;
		return true;
	}

	[[nodiscard]] Orchestrator::VisualQualityMeasurement evaluate(uint32_t candidate_texture) noexcept {
		Orchestrator::VisualQualityMeasurement result{};
		if (!has_reference_ || candidate_texture == 0U || !ensure_initialized()) {
			return result;
		}

		const SavedGlState saved = push_state();

		pfn_bind_framebuffer_(kGlFramebuffer, fbo_);
		pfn_framebuffer_texture2d_(kGlFramebuffer, kGlColorAttachment0, GL_TEXTURE_2D, metric_texture_, 0);
		if (pfn_check_framebuffer_status_(kGlFramebuffer) != kGlFramebufferComplete) {
			pop_state(saved);
			return result;
		}

		glViewport(0, 0, static_cast<GLsizei>(kGridWidth), static_cast<GLsizei>(kGridHeight));
		pfn_use_program_(eval_program_);
		pfn_bind_vertex_array_(vao_);

		pfn_active_texture_(kGlTexture0);
		glBindTexture(GL_TEXTURE_2D, ref_texture_);
		pfn_uniform1i_(loc_eval_ref_, 0);

		pfn_active_texture_(kGlTexture1);
		glBindTexture(GL_TEXTURE_2D, candidate_texture);
		pfn_uniform1i_(loc_eval_cand_, 1);

		glDrawArrays(GL_TRIANGLES, 0, 3);

		std::array<float, kGridWidth * kGridHeight * 4U> block_metrics{};
		glReadPixels(0, 0, static_cast<GLsizei>(kGridWidth), static_cast<GLsizei>(kGridHeight), GL_RGBA, GL_FLOAT, block_metrics.data());

		pop_state(saved);

		double mse_sum = 0.0;
		double ssim_sum = 0.0;
		double edge_sum = 0.0;
		constexpr size_t block_count = kGridWidth * kGridHeight;
		for (size_t i = 0; i < block_count; ++i) {
			mse_sum += static_cast<double>(block_metrics[i * 4U + 0U]);
			ssim_sum += static_cast<double>(block_metrics[i * 4U + 1U]);
			edge_sum += static_cast<double>(block_metrics[i * 4U + 2U]);
		}

		const double mean_mse = std::max(mse_sum / static_cast<double>(block_count), 1.0e-7);
		const double psnr = 10.0 * std::log10(1.0 / mean_mse);
		const double mean_ssim = std::clamp(ssim_sum / static_cast<double>(block_count), 0.0, 1.0);
		const double mean_edge = std::clamp(edge_sum / static_cast<double>(block_count), 0.0, 1.0);
		const double norm_psnr = std::clamp((psnr - 18.0) / 30.0, 0.0, 1.0);

		result.valid = true;
		result.psnr_db = psnr;
		result.ssim = mean_ssim;
		result.edge_preservation = mean_edge;
		result.gpu_fidelity = std::clamp(0.45 * mean_ssim + 0.35 * mean_edge + 0.20 * norm_psnr, 0.0, 1.0);
		return result;
	}
};

}
