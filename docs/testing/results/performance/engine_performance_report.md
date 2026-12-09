# Engine performance report

| Property | Value |
| --- | --- |
| Generated | 2026-12-08 18:16:31 UTC |
| Profile | quick |
| Cases executed | 16 |
| Total duration | 3.2385 s |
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
| Schwarzschild | 1 | 56.631 | 2.8648 | 19.77x |
| Kerr | 1 | 85.719 | 5.1003 | 16.81x |

## Body count scaling

Exponent of the power law fitted to frame time against (1 + total bodies); 1 means linear growth.

| Metric | Path | Preset | Exponent | Time at lowest count (ms) | Time at highest count (ms) |
| --- | --- | --- | --- | --- | --- |

## Secondary black hole cost

Additional median frame time per secondary black hole, with no celestial bodies.

| Metric | Path | Preset | Black holes | Baseline ms | Loaded ms | Cost per black hole (ms) |
| --- | --- | --- | --- | --- | --- | --- |
| Schwarzschild | CPU | 1 | 1 | 56.631 | 193.49 | 136.85 |
| Schwarzschild | GPU | 1 | 1 | 2.8648 | 28.195 | 25.331 |
| Kerr | CPU | 1 | 1 | 85.719 | 240.63 | 154.91 |
| Kerr | GPU | 1 | 1 | 5.1003 | 22.763 | 17.663 |

## Space skipping gain

| Metric | Path | Preset | Bodies | Black holes | Without ms | With ms | Gain |
| --- | --- | --- | --- | --- | --- | --- | --- |

## Throughput leaderboard

| Rank | Case | Resolution | MPix/s | Median ms |
| --- | --- | --- | --- | --- |
| 1 | Schwarzschild bodies=0 black_holes=0 preset=1 skip=off path=gpu | 80x45 | 1.2566 | 2.8648 |
| 2 | Kerr bodies=0 black_holes=0 preset=1 skip=off path=gpu | 80x45 | 0.70584 | 5.1003 |
| 3 | Schwarzschild bodies=16 black_holes=0 preset=1 skip=off path=gpu | 80x45 | 0.60827 | 5.9184 |
| 4 | Kerr bodies=16 black_holes=0 preset=1 skip=off path=gpu | 80x45 | 0.48656 | 7.3989 |
| 5 | Kerr bodies=0 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 0.15815 | 22.763 |
| 6 | Schwarzschild bodies=16 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 0.1312 | 27.439 |
| 7 | Schwarzschild bodies=0 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 0.12768 | 28.195 |
| 8 | Kerr bodies=16 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 0.11779 | 30.564 |
| 9 | Schwarzschild bodies=0 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 0.063569 | 56.631 |
| 10 | Kerr bodies=0 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 0.041998 | 85.719 |

## Slowest cases

| Rank | Case | Resolution | Median ms | Average iterations |
| --- | --- | --- | --- | --- |
| 1 | Kerr bodies=0 black_holes=1 preset=1 skip=off path=cpu | 80x45 | 240.63 | 31.485 |
| 2 | Schwarzschild bodies=16 black_holes=1 preset=1 skip=off path=cpu | 80x45 | 203.93 | 26.082 |
| 3 | Kerr bodies=16 black_holes=1 preset=1 skip=off path=cpu | 80x45 | 201.01 | 23.869 |
| 4 | Schwarzschild bodies=0 black_holes=1 preset=1 skip=off path=cpu | 80x45 | 193.49 | 35.349 |
| 5 | Kerr bodies=16 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 142.53 | 12.197 |
| 6 | Schwarzschild bodies=16 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 88.756 | 12.866 |
| 7 | Kerr bodies=0 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 85.719 | 12.378 |
| 8 | Schwarzschild bodies=0 black_holes=0 preset=1 skip=off path=cpu | 80x45 | 56.631 | 12.385 |
| 9 | Kerr bodies=16 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 30.564 | 23.869 |
| 10 | Schwarzschild bodies=0 black_holes=1 preset=1 skip=off path=gpu | 80x45 | 28.195 | 35.349 |

## Complete results

| Metric | Bodies | BH | Preset | Skip | Path | Resolution | Steps | Median ms | Min ms | Max ms | Stddev ms | MPix/s | Avg iter | Horizon % | Disk % | Body % | Saturated % |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Schwarzschild | 0 | 0 | 1 | off | CPU | 80x45 | 1024 | 56.631 | 56.631 | 56.631 | 0 | 0.063569 | 12.385 | 5.889 | 73.39 | 0 | 0 |
| Schwarzschild | 0 | 0 | 1 | off | GPU | 80x45 | 1024 | 2.8648 | 2.8648 | 2.8648 | 0 | 1.2566 | 13.272 | 5.889 | 1.472 | 0 | 1.472 |
| Schwarzschild | 0 | 1 | 1 | off | CPU | 80x45 | 1024 | 193.49 | 193.49 | 193.49 | 0 | 0.018606 | 35.349 | 3.389 | 77.53 | 0 | 1.472 |
| Schwarzschild | 0 | 1 | 1 | off | GPU | 80x45 | 1024 | 28.195 | 28.195 | 28.195 | 0 | 0.12768 | 35.349 | 3.389 | 77.53 | 0 | 1.472 |
| Schwarzschild | 16 | 0 | 1 | off | CPU | 80x45 | 1024 | 88.756 | 88.756 | 88.756 | 0 | 0.040561 | 12.866 | 5.889 | 15.58 | 2.25 | 3.722 |
| Schwarzschild | 16 | 0 | 1 | off | GPU | 80x45 | 1024 | 5.9184 | 5.9184 | 5.9184 | 0 | 0.60827 | 13.064 | 5.889 | 3.611 | 2.278 | 3.75 |
| Schwarzschild | 16 | 1 | 1 | off | CPU | 80x45 | 1024 | 203.93 | 203.93 | 203.93 | 0 | 0.017653 | 26.082 | 3.083 | 91.5 | 0.1944 | 56.83 |
| Schwarzschild | 16 | 1 | 1 | off | GPU | 80x45 | 1024 | 27.439 | 27.439 | 27.439 | 0 | 0.1312 | 26.082 | 3.083 | 91.5 | 0.1944 | 56.83 |
| Kerr | 0 | 0 | 1 | off | CPU | 80x45 | 1024 | 85.719 | 85.719 | 85.719 | 0 | 0.041998 | 12.378 | 1.861 | 3.472 | 0 | 3.472 |
| Kerr | 0 | 0 | 1 | off | GPU | 80x45 | 1024 | 5.1003 | 5.1003 | 5.1003 | 0 | 0.70584 | 12.378 | 1.861 | 3.472 | 0 | 3.472 |
| Kerr | 0 | 1 | 1 | off | CPU | 80x45 | 1024 | 240.63 | 240.63 | 240.63 | 0 | 0.014961 | 31.485 | 5.25 | 82.06 | 0 | 2.667 |
| Kerr | 0 | 1 | 1 | off | GPU | 80x45 | 1024 | 22.763 | 22.763 | 22.763 | 0 | 0.15815 | 31.485 | 5.25 | 82.06 | 0 | 2.667 |
| Kerr | 16 | 0 | 1 | off | CPU | 80x45 | 1024 | 142.53 | 142.53 | 142.53 | 0 | 0.025258 | 12.197 | 1.861 | 3.806 | 2.167 | 5.639 |
| Kerr | 16 | 0 | 1 | off | GPU | 80x45 | 1024 | 7.3989 | 7.3989 | 7.3989 | 0 | 0.48656 | 12.197 | 1.861 | 5.528 | 2.167 | 5.639 |
| Kerr | 16 | 1 | 1 | off | CPU | 80x45 | 1024 | 201.01 | 201.01 | 201.01 | 0 | 0.01791 | 23.869 | 3.944 | 95.11 | 0.3056 | 58.42 |
| Kerr | 16 | 1 | 1 | off | GPU | 80x45 | 1024 | 30.564 | 30.564 | 30.564 | 0 | 0.11779 | 23.869 | 3.944 | 95.11 | 0.3056 | 58.42 |
