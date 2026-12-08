# Pipeline parity suite

Executable: `test_pipeline_parity` - Source: `tests/test_pipeline_parity.cpp` - Results: [pipeline_parity.md](../results/pipeline_parity.md)

## Purpose

Verifies pixel-by-pixel finiteness and `PixelFlags` status concordance between the reference GPU `NativeFloat64` pipeline and the five other execution paths (`GPU DoubleSingleEmulation`, `GPU NativeFloat32`, `CPU NativeFloat64`, `CPU DoubleSingleEmulation`, `CPU NativeFloat32`) in both full-screen and `RELATIVISTIC_CLUSTER_TILE` tile dispatch modes.

## Scenario

A 64 by 64 headless frame (2 by 2 grid of 32 by 32 tiles) evaluated across 18 scenarios: Schwarzschild with disk, Kerr, Kerr-Schild, Reissner-Nordstrom, Kerr-Newman, Schwarzschild-de Sitter, Morris-Thorne wormhole, Alcubierre warp drive, FLRW, Lemaitre-Tolman-Bondi, TeVeS, Null-Cone Quantum Black Hole, Novikov-Thorne thin disk, Fishbone-Moncrief thick torus, Blandford-Znajek jet, dark matter NFW lensing, multi-source spacetime, and 3D body with curved refractive atmosphere and procedural sky.

## Checks

| Section | Check | Criterion |
| --- | --- | --- |
| Pipeline initialization | Context and device | Vulkan context initialized, compute device present, native FP64 supported |
| Per-scenario reference | Reference execution & finiteness | GPU FP64 full-screen and tile dispatches succeed with finite RGBA, redshift, and affine_parameter |
| Per-scenario reference | Reference tile parity | GPU FP64 tile dispatch matches full-screen `status_flags` above 99 percent |
| Cross-pipeline parity | Output finiteness | All 5 alternate paths produce finite RGBA, redshift, and affine_parameter in full-screen and tile modes |
| Cross-pipeline parity | Status flag parity | Full-screen and tile `status_flags` match GPU FP64 above 92–94 percent (DS/CPU) and 88–90 percent (FP32) |
| Cross-pipeline parity | Self tile consistency | Each path's tile dispatch matches its own full-screen `status_flags` above 98 percent |

## Justification

Single-precision and double-single arithmetic can differ from native FP64 on rays grazing photon spheres, horizons, or disk edges, so 88–94 percent status concordance on a 64 by 64 frame detects broken shader/CPU logic while accommodating boundary quantization.

## Acceptance

All checks pass.

## Recorded results

See [../results/pipeline_parity.md](../results/pipeline_parity.md).
