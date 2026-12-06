#pragma once

#include <cstdint>
#include <span>

namespace Relativistic::Render {

[[nodiscard]] std::span<const uint32_t> embedded_geodesic_tracer_fp64() noexcept;
[[nodiscard]] std::span<const uint32_t> embedded_geodesic_tracer_fp32() noexcept;
[[nodiscard]] std::span<const uint32_t> embedded_geodesic_tracer_ds() noexcept;
[[nodiscard]] std::span<const uint32_t> embedded_cluster_tile_tracer_fp64() noexcept;
[[nodiscard]] std::span<const uint32_t> embedded_cluster_tile_tracer_fp32() noexcept;
[[nodiscard]] std::span<const uint32_t> embedded_cluster_tile_tracer_ds() noexcept;
[[nodiscard]] std::span<const uint32_t> embedded_nbody_accel_fp64() noexcept;

}
