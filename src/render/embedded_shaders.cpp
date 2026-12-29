#include "relativistic/render/embedded_shaders.hpp"

#if __has_include("relativistic/shaders/geodesic_tracer_fp64.spv.hpp")
#include "relativistic/shaders/geodesic_tracer_fp64.spv.hpp"
#define RELATIVISTIC_HAS_EMBEDDED_FP64_SPV 1
#endif

#if __has_include("relativistic/shaders/geodesic_tracer_fp32.spv.hpp")
#include "relativistic/shaders/geodesic_tracer_fp32.spv.hpp"
#define RELATIVISTIC_HAS_EMBEDDED_FP32_SPV 1
#endif

#if __has_include("relativistic/shaders/cluster_tile_tracer_fp64.spv.hpp")
#include "relativistic/shaders/cluster_tile_tracer_fp64.spv.hpp"
#define RELATIVISTIC_HAS_EMBEDDED_TILE_FP64_SPV 1
#endif

#if __has_include("relativistic/shaders/cluster_tile_tracer_fp32.spv.hpp")
#include "relativistic/shaders/cluster_tile_tracer_fp32.spv.hpp"
#define RELATIVISTIC_HAS_EMBEDDED_TILE_FP32_SPV 1
#endif

#if __has_include("relativistic/shaders/nbody_accel_fp64.spv.hpp")
#include "relativistic/shaders/nbody_accel_fp64.spv.hpp"
#define RELATIVISTIC_HAS_EMBEDDED_NBODY_SPV 1
#endif

#if __has_include("relativistic/shaders/geodesic_core_fp64.spv.hpp")
#include "relativistic/shaders/geodesic_core_fp64.spv.hpp"
#define RELATIVISTIC_HAS_EMBEDDED_CORE_FP64_SPV 1
#endif

#if __has_include("relativistic/shaders/geodesic_core_fp32.spv.hpp")
#include "relativistic/shaders/geodesic_core_fp32.spv.hpp"
#define RELATIVISTIC_HAS_EMBEDDED_CORE_FP32_SPV 1
#endif

#if __has_include("relativistic/shaders/geodesic_extended_fp64.spv.hpp")
#include "relativistic/shaders/geodesic_extended_fp64.spv.hpp"
#define RELATIVISTIC_HAS_EMBEDDED_EXTENDED_FP64_SPV 1
#endif

#if __has_include("relativistic/shaders/geodesic_extended_fp32.spv.hpp")
#include "relativistic/shaders/geodesic_extended_fp32.spv.hpp"
#define RELATIVISTIC_HAS_EMBEDDED_EXTENDED_FP32_SPV 1
#endif

#if __has_include("relativistic/shaders/geodesic_complex_fp64.spv.hpp")
#include "relativistic/shaders/geodesic_complex_fp64.spv.hpp"
#define RELATIVISTIC_HAS_EMBEDDED_COMPLEX_FP64_SPV 1
#endif

#if __has_include("relativistic/shaders/geodesic_complex_fp32.spv.hpp")
#include "relativistic/shaders/geodesic_complex_fp32.spv.hpp"
#define RELATIVISTIC_HAS_EMBEDDED_COMPLEX_FP32_SPV 1
#endif

namespace Relativistic::Render {

std::span<const uint32_t> embedded_geodesic_tracer_fp64() noexcept {
#if defined(RELATIVISTIC_HAS_EMBEDDED_FP64_SPV)
	return std::span<const uint32_t>(reinterpret_cast<const uint32_t*>(geodesic_tracer_fp64_spv), sizeof(geodesic_tracer_fp64_spv) / sizeof(uint32_t));
#else
	return {};
#endif
}

std::span<const uint32_t> embedded_geodesic_tracer_fp32() noexcept {
#if defined(RELATIVISTIC_HAS_EMBEDDED_FP32_SPV)
	return std::span<const uint32_t>(reinterpret_cast<const uint32_t*>(geodesic_tracer_fp32_spv), sizeof(geodesic_tracer_fp32_spv) / sizeof(uint32_t));
#else
	return {};
#endif
}

std::span<const uint32_t> embedded_cluster_tile_tracer_fp64() noexcept {
#if defined(RELATIVISTIC_HAS_EMBEDDED_TILE_FP64_SPV)
	return std::span<const uint32_t>(reinterpret_cast<const uint32_t*>(cluster_tile_tracer_fp64_spv), sizeof(cluster_tile_tracer_fp64_spv) / sizeof(uint32_t));
#else
	return {};
#endif
}

std::span<const uint32_t> embedded_cluster_tile_tracer_fp32() noexcept {
#if defined(RELATIVISTIC_HAS_EMBEDDED_TILE_FP32_SPV)
	return std::span<const uint32_t>(reinterpret_cast<const uint32_t*>(cluster_tile_tracer_fp32_spv), sizeof(cluster_tile_tracer_fp32_spv) / sizeof(uint32_t));
#else
	return {};
#endif
}

std::span<const uint32_t> embedded_nbody_accel_fp64() noexcept {
#if defined(RELATIVISTIC_HAS_EMBEDDED_NBODY_SPV)
	return std::span<const uint32_t>(reinterpret_cast<const uint32_t*>(nbody_accel_fp64_spv), sizeof(nbody_accel_fp64_spv) / sizeof(uint32_t));
#else
	return {};
#endif
}

std::span<const uint32_t> embedded_geodesic_core_fp64() noexcept {
#if defined(RELATIVISTIC_HAS_EMBEDDED_CORE_FP64_SPV)
	return std::span<const uint32_t>(reinterpret_cast<const uint32_t*>(geodesic_core_fp64_spv), sizeof(geodesic_core_fp64_spv) / sizeof(uint32_t));
#else
	return embedded_geodesic_tracer_fp64();
#endif
}

std::span<const uint32_t> embedded_geodesic_core_fp32() noexcept {
#if defined(RELATIVISTIC_HAS_EMBEDDED_CORE_FP32_SPV)
	return std::span<const uint32_t>(reinterpret_cast<const uint32_t*>(geodesic_core_fp32_spv), sizeof(geodesic_core_fp32_spv) / sizeof(uint32_t));
#else
	return embedded_geodesic_tracer_fp32();
#endif
}

std::span<const uint32_t> embedded_geodesic_extended_fp64() noexcept {
#if defined(RELATIVISTIC_HAS_EMBEDDED_EXTENDED_FP64_SPV)
	return std::span<const uint32_t>(reinterpret_cast<const uint32_t*>(geodesic_extended_fp64_spv), sizeof(geodesic_extended_fp64_spv) / sizeof(uint32_t));
#else
	return embedded_geodesic_tracer_fp64();
#endif
}

std::span<const uint32_t> embedded_geodesic_extended_fp32() noexcept {
#if defined(RELATIVISTIC_HAS_EMBEDDED_EXTENDED_FP32_SPV)
	return std::span<const uint32_t>(reinterpret_cast<const uint32_t*>(geodesic_extended_fp32_spv), sizeof(geodesic_extended_fp32_spv) / sizeof(uint32_t));
#else
	return embedded_geodesic_tracer_fp32();
#endif
}

std::span<const uint32_t> embedded_geodesic_complex_fp64() noexcept {
#if defined(RELATIVISTIC_HAS_EMBEDDED_COMPLEX_FP64_SPV)
	return std::span<const uint32_t>(reinterpret_cast<const uint32_t*>(geodesic_complex_fp64_spv), sizeof(geodesic_complex_fp64_spv) / sizeof(uint32_t));
#else
	return embedded_geodesic_tracer_fp64();
#endif
}

std::span<const uint32_t> embedded_geodesic_complex_fp32() noexcept {
#if defined(RELATIVISTIC_HAS_EMBEDDED_COMPLEX_FP32_SPV)
	return std::span<const uint32_t>(reinterpret_cast<const uint32_t*>(geodesic_complex_fp32_spv), sizeof(geodesic_complex_fp32_spv) / sizeof(uint32_t));
#else
	return embedded_geodesic_tracer_fp32();
#endif
}

}
