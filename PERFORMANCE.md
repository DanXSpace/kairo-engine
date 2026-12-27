# Performance baseline · 2026-12-27

Measured on Intel Core i9-9900X, NVIDIA GeForce RTX 3070 Ti, NVIDIA 595.112.07, OpenGL ES 3.2, Ubuntu 26.04.1 x86-64. Official Blood 0.0.25 --release and Clang 21.1.8. Run `. tools/env.sh` then `make bench` at the repository root.

| Workload | Resolution | Draws | Triangles | Mean wall ms/iteration |
|---|---|---:|---:|---:|
| 10,000 entities integrating velocity | Headless | 0 | 0 | 0.061 |
| Triangle | 960×540 | 1 | 1 | 0.014 |
| First 3D scene | 960×540 | 10 | 110 | 0.028 |
| Sandbox | 1920×1080 | 15 | 7,118 | 0.055 |
| Apartment | 1920×1080 | 302 | 30,548 | 0.159 |
| Grid | 1920×1080 | 1,100 | 13,200 | 0.291 |

Each row records a single 600-iteration run with no warmup exclusion. Timing begins after scene construction, context creation, shader compilation and uploads. Each iteration advances a synthetic 1/60 s tick. Offscreen timing includes glFinish before swap and excludes screenshot capture, X11 transfer and physical presentation. These figures do not measure display refresh or GPU-only time. Re-run on target hardware before making capacity claims.

The grid uses one indexed draw per object without instancing. Every eleventh column rotates. Each of the 1,100 projected centers was checked in a separate capture. The headless workload took 0.0608 ms per update for 10,000 position integrations. No AI, physics or economy is involved. GPU timestamps, memory counters, frame percentiles, M3 Pro targets and 100,000 background entities remain unverified.
