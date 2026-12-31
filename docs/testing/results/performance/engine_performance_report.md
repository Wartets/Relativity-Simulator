# Engine performance report

| Property | Value |
| --- | --- |
| Generated | 2026-12-31 18:47:16 UTC |
| Profile | quick |
| Cases executed | 16 |
| Total duration | 11.876 s |
| Hardware threads | 12 |
| GPU compute available | yes |
| GPU device | NVIDIA GeForce GTX 1060 |
| Base width at scale 1.0 | 160 px |
| Timed repetitions | 1 |
| Ray step cap | 1024 |
| Projection mode | 0 |

## Capability envelope on Schwarzschild

Largest total body count whose median frame time stays within the target, with no secondary black hole and no space skipping.

| Path | Preset | Resolution | >= 30 FPS | >= 10 FPS | >= 1 FPS |
| --- | --- | --- | --- | --- | --- |
| CPU | 1 | 80x45 | none | 16 | 16 |
| GPU | 1 | 80x45 | 16 | 16 | 16 |

## Metric cost without bodies

Median frame time per metric, no bodies, no secondary black hole, no space skipping.

| Metric | Preset | CPU ms | GPU ms | GPU speedup |
| --- | --- | --- | --- | --- |
| Schwarzschild | 1 | 56.319 | 3.398 | 16.57x |
| Kerr | 1 | 81.936 | 46.477 | 1.763x |

## Body count scaling

Exponent of the power law fitted to frame time against (1 + total bodies); 1 means linear growth.

| Metric | Path | Preset | Exponent | Time at lowest count (ms) | Time at highest count (ms) |
| --- | --- | --- | --- | --- | --- |

## Secondary black hole cost

Additional median frame time per secondary black hole, with no celestial bodies.

| Metric | Path | Preset | Black holes | Baseline ms | Loaded ms | Cost per black hole (ms) |
| --- | --- | --- | --- | --- | --- | --- |
| Schwarzschild | CPU | 1 | 1 | 56.319 | 732.25 | 675.94 |
| Schwarzschild | GPU | 1 | 1 | 3.398 | 134.88 | 131.48 |
| Kerr | CPU | 1 | 1 | 81.936 | 758.76 | 676.83 |
| Kerr | GPU | 1 | 1 | 46.477 | 116.4 | 69.919 |

## Space skipping gain

| Metric | Path | Preset | Bodies | Black holes | Without ms | With ms | Gain |
| --- | --- | --- | --- | --- | --- | --- | --- |

## Throughput leaderboard

| Rank | Case | Resolution | MPix/s | Median ms |
| --- | --- | --- | --- | --- |
| 1 | Schwarzschild bodies=0 black_holes=0 preset=1 skip=off path=gpu | 80x45 | 1.0594 | 3.398 |
| 2 | Schwarzschild bodies=16 black_holes=0 preset=1 skip=off path=gpu | 80x45 | 0.72443 | 4.9694 |
| 3 | Kerr bodies=0 black_holes=0 preset=1 skip=off path=gpu | 80x45 | 0.077458 | 46.477 |
| 4 | Schwarzschild bodies=0 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 0.063922 | 56.319 |
| 5 | Kerr bodies=16 black_holes=0 preset=1 skip=off path=gpu | 80x45 | 0.062646 | 57.466 |
| 6 | Kerr bodies=16 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 0.044166 | 81.51 |
| 7 | Kerr bodies=0 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 0.043937 | 81.936 |
| 8 | Schwarzschild bodies=16 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 0.043449 | 82.855 |
| 9 | Schwarzschild bodies=16 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 0.040437 | 89.027 |
| 10 | Kerr bodies=16 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 0.037702 | 95.485 |

## Slowest cases

| Rank | Case | Resolution | Median ms | Average iterations |
| --- | --- | --- | --- | --- |
| 1 | Kerr bodies=0 black_holes=1 preset=1 skip=off path=cpu | 80x45 | 758.76 | 77.005 |
| 2 | Schwarzschild bodies=0 black_holes=1 preset=1 skip=off path=cpu | 80x45 | 732.25 | 87.66 |
| 3 | Kerr bodies=16 black_holes=1 preset=1 skip=off path=cpu | 80x45 | 696.48 | 62.132 |
| 4 | Schwarzschild bodies=16 black_holes=1 preset=1 skip=off path=cpu | 80x45 | 557.9 | 74.109 |
| 5 | Schwarzschild bodies=0 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 134.88 | 87.66 |
| 6 | Kerr bodies=0 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 116.4 | 77.005 |
| 7 | Kerr bodies=16 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 95.485 | 62.132 |
| 8 | Schwarzschild bodies=16 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 89.027 | 74.109 |
| 9 | Schwarzschild bodies=16 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 82.855 | 12.866 |
| 10 | Kerr bodies=0 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 81.936 | 12.378 |

## Complete results

| Metric | Bodies | BH | Preset | Skip | Path | Resolution | Steps | Median ms | Min ms | Max ms | Stddev ms | MPix/s | Avg iter | Horizon % | Disk % | Body % | Saturated % |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Schwarzschild | 0 | 0 | 1 | off | CPU | 80x45 | 1024 | 56.319 | 56.319 | 56.319 | 0 | 0.063922 | 12.385 | 5.889 | 73.39 | 0 | 0 |
| Schwarzschild | 0 | 0 | 1 | off | GPU | 80x45 | 1024 | 3.398 | 3.398 | 3.398 | 0 | 1.0594 | 13.272 | 5.889 | 1.472 | 0 | 1.472 |
| Schwarzschild | 0 | 1 | 1 | off | CPU | 80x45 | 1024 | 732.25 | 732.25 | 732.25 | 0 | 0.0049163 | 87.66 | 0.1389 | 77.44 | 0 | 6.833 |
| Schwarzschild | 0 | 1 | 1 | off | GPU | 80x45 | 1024 | 134.88 | 134.88 | 134.88 | 0 | 0.02669 | 87.66 | 0.1389 | 77.44 | 0 | 6.833 |
| Schwarzschild | 16 | 0 | 1 | off | CPU | 80x45 | 1024 | 82.855 | 82.855 | 82.855 | 0 | 0.043449 | 12.866 | 5.889 | 15.58 | 2.25 | 3.722 |
| Schwarzschild | 16 | 0 | 1 | off | GPU | 80x45 | 1024 | 4.9694 | 4.9694 | 4.9694 | 0 | 0.72443 | 13.064 | 5.889 | 3.611 | 2.278 | 3.75 |
| Schwarzschild | 16 | 1 | 1 | off | CPU | 80x45 | 1024 | 557.9 | 557.9 | 557.9 | 0 | 0.0064528 | 74.109 | 0.05556 | 91.31 | 0.1667 | 61.58 |
| Schwarzschild | 16 | 1 | 1 | off | GPU | 80x45 | 1024 | 89.027 | 89.027 | 89.027 | 0 | 0.040437 | 74.109 | 0.05556 | 91.31 | 0.1667 | 61.58 |
| Kerr | 0 | 0 | 1 | off | CPU | 80x45 | 1024 | 81.936 | 81.936 | 81.936 | 0 | 0.043937 | 12.378 | 1.861 | 3.472 | 0 | 3.472 |
| Kerr | 0 | 0 | 1 | off | GPU | 80x45 | 1024 | 46.477 | 46.477 | 46.477 | 0 | 0.077458 | 17.012 | 5.389 | 2.694 | 0 | 2.75 |
| Kerr | 0 | 1 | 1 | off | CPU | 80x45 | 1024 | 758.76 | 758.76 | 758.76 | 0 | 0.0047446 | 77.005 | 0.6389 | 82.06 | 0 | 7.278 |
| Kerr | 0 | 1 | 1 | off | GPU | 80x45 | 1024 | 116.4 | 116.4 | 116.4 | 0 | 0.030929 | 77.005 | 0.6389 | 82.06 | 0 | 7.278 |
| Kerr | 16 | 0 | 1 | off | CPU | 80x45 | 1024 | 81.51 | 81.51 | 81.51 | 0 | 0.044166 | 12.197 | 1.861 | 3.806 | 2.167 | 5.639 |
| Kerr | 16 | 0 | 1 | off | GPU | 80x45 | 1024 | 57.466 | 57.466 | 57.466 | 0 | 0.062646 | 16.832 | 5.389 | 4.75 | 2.167 | 4.917 |
| Kerr | 16 | 1 | 1 | off | CPU | 80x45 | 1024 | 696.48 | 696.48 | 696.48 | 0 | 0.0051689 | 62.132 | 0.05556 | 95.11 | 0.3056 | 62.31 |
| Kerr | 16 | 1 | 1 | off | GPU | 80x45 | 1024 | 95.485 | 95.485 | 95.485 | 0 | 0.037702 | 62.132 | 0.05556 | 95.11 | 0.3056 | 62.31 |
