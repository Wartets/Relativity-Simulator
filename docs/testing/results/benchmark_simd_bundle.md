# benchmark_simd_bundle

Validates 4-wide and 8-wide GeodesicBundle Schwarzschild RK4 integration against an independent scalar reference and measures bundle throughput.

| Property | Value |
| --- | --- |
| Status | PASSED |
| Checks | 11 |
| Failed checks | 0 |
| Duration | 46.57 s |
| Generated | 2027-01-01 18:35:49 UTC |

## Notes

- Hardware concurrency: 12 threads; execution path: single-threaded CPU
- Workload: 16384 rays x 100 RK4 steps (1 warm-up pass discarded, 5 timed passes)

## Correctness against scalar reference

| Result | Check | Detail |
| --- | --- | --- |
| PASS | Scalar reference preserves the null condition for all active rays | value=6.10623e-15 limit=1e-07 |
| PASS | 4-wide bundle positions match scalar reference within relative tolerance | value=1.02657e-15 limit=1e-09 |
| PASS | 4-wide bundle momenta match scalar reference within relative tolerance | value=5.12434e-16 limit=1e-09 |
| PASS | 4-wide bundle affine parameter matches scalar reference | value=0 limit=1e-12 |
| PASS | 4-wide bundle lane masks match scalar reference | mismatches=0 |
| PASS | 4-wide bundle preserves the null condition for all active rays | value=6.10623e-15 limit=1e-07 |
| PASS | 8-wide bundle positions match scalar reference within relative tolerance | value=1.02657e-15 limit=1e-09 |
| PASS | 8-wide bundle momenta match scalar reference within relative tolerance | value=5.12434e-16 limit=1e-09 |
| PASS | 8-wide bundle affine parameter matches scalar reference | value=0 limit=1e-12 |
| PASS | 8-wide bundle lane masks match scalar reference | mismatches=0 |
| PASS | 8-wide bundle preserves the null condition for all active rays | value=6.10623e-15 limit=1e-07 |

## Measurements

| Section | Name | Value | Unit |
| --- | --- | --- | --- |
| Throughput benchmark | scalar min | 857.2888 | ms |
| Throughput benchmark | scalar max | 1192.7426 | ms |
| Throughput benchmark | scalar median | 917.1501 | ms |
| Throughput benchmark | scalar mean | 959.2814 | ms |
| Throughput benchmark | scalar stddev | 119.199481 | ms |
| Throughput benchmark | scalar throughput | 1.91114126 | Mray-steps/s |
| Throughput benchmark | bundle_4d min | 2769.9011 | ms |
| Throughput benchmark | bundle_4d max | 2952.9709 | ms |
| Throughput benchmark | bundle_4d median | 2936.592 | ms |
| Throughput benchmark | bundle_4d mean | 2902.88006 | ms |
| Throughput benchmark | bundle_4d stddev | 67.4112964 | ms |
| Throughput benchmark | bundle_4d throughput | 0.591501263 | Mray-steps/s |
| Throughput benchmark | bundle_8d min | 1976.5039 | ms |
| Throughput benchmark | bundle_8d max | 3339.8024 | ms |
| Throughput benchmark | bundle_8d median | 2719.1937 | ms |
| Throughput benchmark | bundle_8d mean | 2687.30214 | ms |
| Throughput benchmark | bundle_8d stddev | 489.811703 | ms |
| Throughput benchmark | bundle_8d throughput | 0.82893841 | Mray-steps/s |
| Throughput benchmark | speedup_4d_vs_scalar | 0.309501592 | x |
| Throughput benchmark | speedup_8d_vs_scalar | 0.433739999 | x |

