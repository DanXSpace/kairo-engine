# Performance baseline · 2026-12-28

Run `. tools/env.sh` then `make bench` at the repository root. Each row records a single 600-iteration run with no warmup exclusion. Timing begins after scene construction, context creation, shader compilation and uploads. Each iteration advances a synthetic 1/60 s tick. Offscreen timing includes `glFinish` before swap and excludes screenshot capture, X11 transfer and physical presentation. These figures do not measure display refresh or GPU-only time. Re-run on target hardware before making capacity claims.

## Current baseline · Path resolution and glTF emissive/blend (2026-12-28)

Measured on an AMD Radeon RX 9070 XT, Mesa 26.3.1-arch1.3, OpenGL ES 3.2, Arch Linux x86-64. Built with official Blood 0.0.25 `--release` (store `#e480e909`) and Clang 23.1.5. Wall times reflect the host GPU's dynamic clock state during this session (even the unchanged 1-triangle demo scaled proportionally from 0.093 ms to 0.161 ms; CPU `update` for the apartment averaged 0.0016 ms). No characters appear in the apartment benchmark.

| Workload | Resolution | Draws | Triangles | Mean wall ms/iteration |
|---|---|---:|---:|---:|
| 10,000 entities integrating velocity | Headless | 0 | 0 | 0.015 |
| Triangle | 960×540 | 1 | 1 | 0.161 |
| First 3D scene | 960×540 | 2 | 110 | 0.569 |
| Sandbox | 1920×1080 | 4 | 7,118 | 1.340 |
| Apartment | 1920×1080 | 51 | 547,963 | 2.302 |
| Grid (1,100 objects) | 1920×1080 | 1 | 13,200 | 1.335 |

## Prior baseline · Fitted fixtures and exterior scenery

Measured on an AMD Radeon RX 9070 XT, Mesa 26.3.1-arch1.3, OpenGL ES 3.2, Arch Linux x86-64. The build used official Blood 0.0.25 `--release` and Clang 23.1.5. The apartment overhead view includes the new fixtures and window shading. No characters appear in this benchmark, so the result excludes the cost of posing and drawing residents.

| Workload | Resolution | Draws | Triangles | Mean wall ms/iteration |
|---|---|---:|---:|---:|
| 10,000 entities integrating velocity | Headless | 0 | 0 | 0.014 |
| Triangle | 960×540 | 1 | 1 | 0.093 |
| First 3D scene | 960×540 | 2 | 110 | 0.332 |
| Sandbox | 1920×1080 | 4 | 7,118 | 0.862 |
| Apartment | 1920×1080 | 51 | 547,963 | 1.445 |
| Grid (1,100 objects) | 1920×1080 | 1 | 13,200 | 0.775 |

## Prior baseline · Static glTF room and screen-space lighting

Measured on AMD Radeon RX 9070 XT, Mesa 26.3.1-arch1.3, OpenGL ES 3.2, Arch Linux x86-64. Official Blood 0.0.25 `--release` and Clang 23.1.5. The apartment row uses the overhead view with the packaged room, HDR probe, screen-space reflections and contact shadows, PCSS, AgX and FXAA. Draws and triangles cover the visible geometry pass. Cold loading and image decode are outside the measurement.

| Workload | Resolution | Draws | Triangles | Mean wall ms/iteration |
|---|---|---:|---:|---:|
| 10,000 entities integrating velocity | Headless | 0 | 0 | 0.014 |
| Triangle | 960×540 | 1 | 1 | 0.100 |
| First 3D scene | 960×540 | 2 | 110 | 0.332 |
| Sandbox | 1920×1080 | 4 | 7,118 | 0.852 |
| Apartment | 1920×1080 | 22 | 425,759 | 1.227 |
| Grid (1,100 objects) | 1920×1080 | 1 | 13,200 | 0.788 |

## Prior baseline · HDR PBR + Post-Processing + Smooth Geometry

Measured on AMD Radeon RX 9070 XT, Mesa 26.3.1-arch1.3, OpenGL ES 3.2, Arch Linux x86-64. Official Blood 0.0.25 `--release` and Clang 23.1.5. Includes instanced draw batching (`glDrawElementsInstanced`), 6-plane frustum culling, nearest-8 light selection, 2048×2048 16-tap rotated Poisson-disk PCF directional shadows, linear Cook-Torrance GGX PBR + hemisphere/specular IBL + procedural/2D PBR texture sampling, beveled furniture + lathe vase geometry, and the `RGBA16F` HDR post-processing pipeline (symmetric-pair depth SSAO + half-res emissive Bloom + ACES filmic tone mapping + FXAA).

| Workload | Resolution | Draws | Triangles | Mean wall ms/iteration |
|---|---|---:|---:|---:|
| 10,000 entities integrating velocity | Headless | 0 | 0 | 0.015 |
| Triangle (2D bypass) | 960×540 | 1 | 1 | 0.124 |
| First 3D scene | 960×540 | 2 | 110 | 0.484 |
| Sandbox | 1920×1080 | 4 | 7,118 | 1.204 |
| Apartment | 1920×1080 | 5 | 34,188 | 1.037 |
| Grid (1,100 objects) | 1920×1080 | 1 | 13,200 | 1.223 |

With full 1080p HDR PBR + SSAO + Bloom + ACES + FXAA and beveled furniture + 2D PBR marble + lathe geometry (34,188 triangles across 317 entities in 5 instanced draws), the apartment renders at **964 FPS (1.037 ms/iteration)**. The headless workload averaged 0.0151 ms per update for 10,000 position integrations (66,193 FPS).

## Prior baseline · instanced + 3×3 PCF shadows (pre-PBR/post)

Measured on AMD Radeon RX 9070 XT, Mesa 26.3.1-arch1.3, OpenGL ES 3.2, Arch Linux x86-64. Official Blood 0.0.25 `--release` and Clang 23.1.5. Includes instanced draw batching (`glDrawElementsInstanced`), 6-plane frustum culling, nearest-8 light selection, and a 2048×2048 3×3 PCF directional shadow pass on 3D scenes, prior to HDR PBR and full-screen post-processing.

| Workload | Resolution | Draws | Triangles | Mean wall ms/iteration |
|---|---|---:|---:|---:|
| 10,000 entities integrating velocity | Headless | 0 | 0 | 0.014 |
| Triangle | 960×540 | 1 | 1 | 0.116 |
| First 3D scene | 960×540 | 2 | 110 | 0.172 |
| Sandbox | 1920×1080 | 4 | 7,118 | 0.245 |
| Apartment | 1920×1080 | 3 | 30,548 | 0.335 |
| Grid (1,100 objects) | 1920×1080 | 1 | 13,200 | 0.370 |

Instancing collapsed main-pass draw calls from 302 to 3 in the apartment (one draw per shared mesh range) and from 1,100 to 1 in the 44×25 grid while adding a 2048×2048 directional shadow pass. The headless workload averaged 0.0135 ms per update for 10,000 position integrations (73,691 FPS).

## Historical baseline · uninstanced, no dynamic shadow pass

Measured on Intel Core i9-9900X, NVIDIA GeForce RTX 3070 Ti, NVIDIA 595.112.07, OpenGL ES 3.2, Ubuntu 26.04.1 x86-64. Official Blood 0.0.25 `--release` and Clang 21.1.8, prior to instancing, frustum culling, and the 2048×2048 dynamic shadow pass.

| Workload | Resolution | Draws | Triangles | Mean wall ms/iteration |
|---|---|---:|---:|---:|
| 10,000 entities integrating velocity | Headless | 0 | 0 | 0.061 |
| Triangle | 960×540 | 1 | 1 | 0.014 |
| First 3D scene | 960×540 | 10 | 110 | 0.028 |
| Sandbox | 1920×1080 | 15 | 7,118 | 0.055 |
| Apartment | 1920×1080 | 302 | 30,548 | 0.159 |
| Grid | 1920×1080 | 1,100 | 13,200 | 0.291 |

The grid benchmark rotates every eleventh column; all 1,100 projected centers are checked in a separate capture. Headless measurements cover position integration only (no AI, physics or economy). GPU timestamps, memory counters, frame percentiles, Apple Silicon targets and 100,000 background entities remain unverified.
