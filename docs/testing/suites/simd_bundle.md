# SIMD geodesic bundle benchmark

Executable: `benchmark_simd_bundle` - Source: `tests/benchmark_simd_bundle.cpp` - Results: [benchmark_simd_bundle.md](../results/benchmark_simd_bundle.md)

## Purpose

Validates `GeodesicBundle::step_rk4_schwarzschild` against an independent scalar RK4 integrator of the full four-dimensional Schwarzschild geodesic equations, and measures bundle throughput.

## Scenario

16384 null rays start at r = 25 M in the equatorial plane with impact parameters from 3 to 13 M. Each ray advances 100 RK4 steps of 0.01 affine units. The scalar reference implements the same Christoffel symbols, horizon threshold (1.001 r_s), escape radius (50 r_s) and guards as the bundle.

## Covered modes

- Scalar reference RK4 Schwarzschild geodesic integrator
- `GeodesicBundle<double, 4>` (`GeodesicBundle4d`) via `step_rk4_schwarzschild`
- `GeodesicBundle<double, 8>` (`GeodesicBundle8d`) via `step_rk4_schwarzschild`

## Checks

| Check | Tolerance | Justification |
| --- | --- | --- |
| 4-wide and 8-wide positions vs scalar reference | Relative deviation <= `1e-9` | Both implementations evaluate identical double-precision RK4 Schwarzschild equations; `1e-9` catches algorithmic divergence while allowing FMA and instruction reordering differences. |
| 4-wide and 8-wide momenta vs scalar reference | Relative deviation <= `1e-9` | Same double-precision RK4 momentum integration with a `1e-12` scale floor for zero-valued equatorial components. |
| 4-wide and 8-wide affine parameter vs scalar reference | Absolute deviation <= `1e-12` | Fixed step accumulation (`100 * 0.01`) should agree to machine-level rounding. |
| 4-wide and 8-wide lane masks vs scalar reference | `0` mismatches | Active, horizon, and celestial flags must transition identically at `1.001 r_s` and `50 r_s`. |
| Null condition (`g_mu_nu p^mu p^nu`) for scalar, 4-wide, and 8-wide | Absolute residual <= `1e-7` | Fourth-order RK4 preserves the null constraint over 100 steps at `dt = 0.01` well within `1e-7`. |

## Measurements

After discarding one warm-up pass, five timed passes are recorded for the scalar reference and both bundle widths (`min`, `max`, `median`, `mean`, `stddev` in ms), along with throughput in millions of ray-steps per second and speed-up ratios. Measurements are informational; the bundle currently executes lane loops, so ratios near one are expected until explicit SIMD intrinsics are used.

## Limits and acceptance criteria

- All 11 correctness checks must pass with zero failed assertions.
- Timing measurements never cause failure on their own.

## History

The previous benchmark could not pass: the bundle did not integrate the time component of the momentum and froze `p0 = 1/f`, and the old reference used a different escape radius. The bundle now integrates `dp0 = -2 Gamma^0_01 p0 p1` and uses the evolving `p0` in the radial equation.

## Recorded results

- Markdown report: [../results/benchmark_simd_bundle.md](../results/benchmark_simd_bundle.md)
- JSON report: [../results/benchmark_simd_bundle.json](../results/benchmark_simd_bundle.json)
