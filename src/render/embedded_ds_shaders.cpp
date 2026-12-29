#include "relativistic/render/embedded_shaders.hpp"

#if defined(__has_include)
#if __has_include("relativistic/shaders/geodesic_tracer_ds.spv.hpp")
#include "relativistic/shaders/geodesic_tracer_ds.spv.hpp"
#define RELATIVISTIC_HAS_DS_SPV 1
#endif
#if __has_include("relativistic/shaders/cluster_tile_tracer_ds.spv.hpp")
#include "relativistic/shaders/cluster_tile_tracer_ds.spv.hpp"
#define RELATIVISTIC_HAS_CLUSTER_TILE_DS_SPV 1
#endif
#if __has_include("relativistic/shaders/geodesic_core_ds.spv.hpp")
#include "relativistic/shaders/geodesic_core_ds.spv.hpp"
#define RELATIVISTIC_HAS_CORE_DS_SPV 1
#endif
#if __has_include("relativistic/shaders/geodesic_extended_ds.spv.hpp")
#include "relativistic/shaders/geodesic_extended_ds.spv.hpp"
#define RELATIVISTIC_HAS_EXTENDED_DS_SPV 1
#endif
#if __has_include("relativistic/shaders/geodesic_complex_ds.spv.hpp")
#include "relativistic/shaders/geodesic_complex_ds.spv.hpp"
#define RELATIVISTIC_HAS_COMPLEX_DS_SPV 1
#endif
#endif

namespace Relativistic::Render {

std::span<const uint32_t> embedded_geodesic_tracer_ds() noexcept {
#if defined(RELATIVISTIC_HAS_DS_SPV)
	return geodesic_tracer_ds_spv;
#else
	return {};
#endif
}

std::span<const uint32_t> embedded_cluster_tile_tracer_ds() noexcept {
#if defined(RELATIVISTIC_HAS_CLUSTER_TILE_DS_SPV)
	return cluster_tile_tracer_ds_spv;
#else
	return {};
#endif
}

std::span<const uint32_t> embedded_geodesic_core_ds() noexcept {
#if defined(RELATIVISTIC_HAS_CORE_DS_SPV)
	return geodesic_core_ds_spv;
#else
	return embedded_geodesic_tracer_ds();
#endif
}

std::span<const uint32_t> embedded_geodesic_extended_ds() noexcept {
#if defined(RELATIVISTIC_HAS_EXTENDED_DS_SPV)
	return geodesic_extended_ds_spv;
#else
	return embedded_geodesic_tracer_ds();
#endif
}

std::span<const uint32_t> embedded_geodesic_complex_ds() noexcept {
#if defined(RELATIVISTIC_HAS_COMPLEX_DS_SPV)
	return geodesic_complex_ds_spv;
#else
	return embedded_geodesic_tracer_ds();
#endif
}

}
