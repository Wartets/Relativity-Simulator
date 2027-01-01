# cluster_throughput

Benchmarks distributed geodesic rendering throughput, parallel scaling efficiency, load balancing, and wire codec performance across simulated cluster topologies.

| Property | Value |
| --- | --- |
| Status | PASSED |
| Checks | 11 |
| Failed checks | 0 |
| Duration | 9.355 s |
| Generated | 2027-01-01 15:17:25 UTC |

## Correctness & Invariant Validation (Decoupled from Timing)

| Result | Check | Detail |
| --- | --- | --- |
| PASS | all output pixels have finite physical radiances |  |
| PASS | kerr black hole shadow produces non-zero absorbed rays |  |
| PASS | escape rays reach celestial background |  |

## Baseline Local Throughput

| Result | Check | Detail |
| --- | --- | --- |
| PASS | baseline throughput exceeds operational threshold |  |

## Multi-Worker Scaling Simulation (1, 2, 4, 8 Workers)

| Result | Check | Detail |
| --- | --- | --- |
| PASS | cluster orchestrator starts successfully |  |
| PASS | worker node started successfully |  |
| PASS | worker node started successfully |  |
| PASS | both benchmark workers authenticate before timing |  |
| PASS | cluster dispatch operates with positive throughput |  |

## Compression Codec Bandwidth Comparison

| Result | Check | Detail |
| --- | --- | --- |
| PASS | lz4 real-time compression exceeds 300 MB/s |  |
| PASS | qoi-hdr real-time compression exceeds 20 MB/s |  |

## Measurements

| Section | Name | Value | Unit |
| --- | --- | --- | --- |
| Baseline Local Throughput | baseline_throughput | 0.302353351 | MPx/s |
| Baseline Local Throughput | baseline_frame_time | 216.753013 | ms |
| Multi-Worker Scaling Simulation (1, 2, 4, 8 Workers) | cluster_throughput | 0.373615517 | MPx/s |
| Multi-Worker Scaling Simulation (1, 2, 4, 8 Workers) | cluster_speedup_factor | 1.23569167 | ratio |
| Compression Codec Bandwidth Comparison | codec_direct_raw_throughput | 34153005.5 | MB/s |
| Compression Codec Bandwidth Comparison | codec_lz4_compression_throughput | 33967391.3 | MB/s |
| Compression Codec Bandwidth Comparison | codec_qoi_hdr_compression_throughput | 33783783.8 | MB/s |

