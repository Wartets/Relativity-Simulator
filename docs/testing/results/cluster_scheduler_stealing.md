# cluster_scheduler_stealing

Validates capacity-weighted tile partitioning conservation, dynamic load balancing convergence, speculative work stealing on deadlines, and thread-safe scheduler node transitions.

| Property | Value |
| --- | --- |
| Status | PASSED |
| Checks | 71 |
| Failed checks | 0 |
| Duration | 0.02097 s |
| Generated | 2026-12-31 18:48:04 UTC |

## Tile Partition Conservation Across Resolutions

| Result | Check | Detail |
| --- | --- | --- |
| PASS | scheduler begins frame successfully |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | sum of node tile quotas exactly equals total active tiles |  |
| PASS | initial remaining tiles equals total |  |
| PASS | scheduler begins frame successfully |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | sum of node tile quotas exactly equals total active tiles |  |
| PASS | initial remaining tiles equals total |  |
| PASS | scheduler begins frame successfully |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | sum of node tile quotas exactly equals total active tiles |  |
| PASS | initial remaining tiles equals total |  |
| PASS | scheduler begins frame successfully |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | slot tile assignment matches allocated quota |  |
| PASS | sum of node tile quotas exactly equals total active tiles |  |
| PASS | initial remaining tiles equals total |  |

## Capacity Share Convergence & Latency Dampening

| Result | Check | Detail |
| --- | --- | --- |
| PASS | capacity shares compute successfully |  |
| PASS | capacity shares are strictly normalized to 1.0 | actual=1 expected=1 abs_error=0 tolerance=1e-12 |
| PASS | node 0 capacity share matches analytical formulation | actual=0.750469043152 expected=0.750469043152 rel_error=0 tolerance=1e-10 |
| PASS | node 1 capacity share matches analytical formulation | actual=0.240150093809 expected=0.240150093809 rel_error=0 tolerance=1e-10 |
| PASS | node 2 capacity share matches analytical formulation | actual=0.0093808630394 expected=0.0093808630394 rel_error=0 tolerance=1e-10 |

## Deadline Timeout Reclamation & Work Stealing

| Result | Check | Detail |
| --- | --- | --- |
| PASS | Scheduler initializes frame with remote and local nodes |  |
| PASS | remote slot receives non-empty tile quota |  |
| PASS | mark dispatched succeeds for remote tile |  |
| PASS | tile status is InFlight after dispatch |  |
| PASS | no tiles reclaimed prior to deadline expiration |  |
| PASS | stalled tile successfully reclaimed after deadline expiration |  |
| PASS | reclaimed tile index matches target |  |
| PASS | reclaim reason is Timeout |  |
| PASS | tile status transitioned to Reclaimed |  |
| PASS | reclaimed tile qualified for immediate local execution |  |
| PASS | local completion of stolen tile succeeds |  |
| PASS | tile status is CompletedLocal |  |
| PASS | late remote response ignored without double count |  |
| PASS | late discard telemetry incremented |  |

## Concurrent Peer Registry Access

| Result | Check | Detail |
| --- | --- | --- |
| PASS | no registration failures under concurrent multi-threaded stress |  |
| PASS | all nodes cleaned up symmetrically |  |

## Speculative Stealing, Node Loss & Skipped Importance Tiles

| Result | Check | Detail |
| --- | --- | --- |
| PASS | contiguous frame with skipped tiles initializes |  |
| PASS | zero-importance tiles marked Skipped |  |
| PASS | remaining tiles excludes skipped tiles |  |
| PASS | speculative steal reclaims partial batch past half deadline |  |
| PASS | speculative steal tags ReclaimReason::Speculative |  |
| PASS | reclaim_node recovers all remaining in-flight tiles for lost node |  |

## ClusterNode Lifecycle, Estimators & Slurm Parsing

| Result | Check | Detail |
| --- | --- | --- |
| PASS | connected node transitions to Unauthenticated |  |
| PASS | node begins handshake |  |
| PASS | ClockOffsetEstimator converges after 4 samples |  |
| PASS | symmetric RTT yields near-zero clock offset | actual=0 expected=0 abs_error=0 tolerance=0.001 |
| PASS | CapabilitiesAdvertisement encodes exact wire size |  |
| PASS | CapabilitiesAdvertisement decodes cleanly |  |
| PASS | valid advertisement accepted |  |
| PASS | node transitions to Synchronized |  |
| PASS | node transitions to Ready |  |
| PASS | Ready node accepts dispatch |  |
| PASS | dispatched node enters Computing state |  |
| PASS | completed single dispatch returns node to Ready |  |
| PASS | node times out after silence threshold |  |
| PASS | timed-out node transitions to Disconnected |  |
| PASS | SlurmInterface expands bracketed host ranges |  |
| PASS | SlurmInterface parses tasks-per-node multipliers |  |

