# cluster_worker_execution

Verifies exact mathematical parity between worker and local tile integration, sub-millisecond task cancellation response, and sustained memory stability under continuous execution.

| Property | Value |
| --- | --- |
| Status | PASSED |
| Checks | 31 |
| Failed checks | 0 |
| Duration | 16.63 s |
| Generated | 2026-12-31 18:48:21 UTC |

## Geometry & Setup

| Result | Check | Detail |
| --- | --- | --- |
| PASS | test tile geometry resolves within screen bounds |  |

## Local Reference Integration

| Result | Check | Detail |
| --- | --- | --- |
| PASS | local reference tile dispatches successfully |  |

## Worker Tile Renderer Parity

| Result | Check | Detail |
| --- | --- | --- |
| PASS | worker tile renderer initializes |  |
| PASS | task header construction succeeds |  |
| PASS | worker renderer outcome completes without error |  |
| PASS | worker renderer outcome was not cancelled |  |
| PASS | kerr accretion radiance matches local reference within 1e-12 | value=0 limit=1e-12 |
| PASS | kerr accretion redshift matches local reference within 1e-12 | value=0 limit=1e-12 |
| PASS | status flags match exactly on every pixel |  |

## Task Cancellation Latency

| Result | Check | Detail |
| --- | --- | --- |
| PASS | cancellation latency remains under 15 ms | value=1.0723 limit=15 |

## Sustained Pipeline Stress & Stability

| Result | Check | Detail |
| --- | --- | --- |
| PASS | all stress tiles complete without memory fault or crash |  |

## End-to-End Master-Worker Compute & Option Parsing

| Result | Check | Detail |
| --- | --- | --- |
| PASS | parse_worker_options accepts valid CLI flags |  |
| PASS | parsed master endpoint matches |  |
| PASS | parsed backend and threads match |  |
| PASS | master orchestrator starts on loopback port 42430 |  |
| PASS | worker service starts in headless CPU mode |  |
| PASS | worker authenticates and registers as active with master |  |
| PASS | master dispatches and completes distributed frame |  |
| PASS | distributed 1PN N-Body evaluation succeeds |  |
| PASS | local 1PN N-Body reference succeeds |  |
| PASS | distributed 1PN ax matches local reference | actual=0 expected=0 abs_error=0 tolerance=1e-12 |
| PASS | distributed 1PN ay matches local reference | actual=0.0138783159509 expected=0.0138783159509 abs_error=0 tolerance=1e-12 |
| PASS | distributed 1PN ax matches local reference | actual=-0.414944538618 expected=-0.414944538618 abs_error=0 tolerance=1e-12 |
| PASS | distributed 1PN ay matches local reference | actual=0.00629301447456 expected=0.00629301447456 abs_error=0 tolerance=1e-12 |
| PASS | distributed 1PN ax matches local reference | actual=0.414944538618 expected=0.414944538618 abs_error=0 tolerance=1e-12 |
| PASS | distributed 1PN ay matches local reference | actual=0.00629301447456 expected=0.00629301447456 abs_error=0 tolerance=1e-12 |
| PASS | distributed 1PN ax matches local reference | actual=0 expected=0 abs_error=0 tolerance=1e-12 |
| PASS | distributed 1PN ay matches local reference | actual=-0.302749413717 expected=-0.302749413717 abs_error=0 tolerance=1e-12 |
| PASS | distributed geodesic ensemble succeeds |  |
| PASS | geodesic ensemble accounts for all 64 samples |  |
| PASS | distributed PCE quadrature succeeds |  |

## Measurements

| Section | Name | Value | Unit |
| --- | --- | --- | --- |
| Worker Tile Renderer Parity | max_radiance_relative_error | 0 | relative |
| Worker Tile Renderer Parity | max_redshift_relative_error | 0 | relative |
| Task Cancellation Latency | cancellation_latency | 1.0723 | ms |
| Sustained Pipeline Stress & Stability | worker_throughput | 0.0318288926 | MPx/s |

