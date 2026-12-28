# ADR 001 · Linux graphics proof and SDL3 GPU backend

Decision updated 2026-12-27. Keep EGL and OpenGL ES 3 as the default Linux X11 backend in `package.blood` (preserving zero-DRI3 `xvfb-run` + `xdotool` headless window testing), and maintain a drop-in [SDL3 GPU API](https://wiki.libsdl.org/SDL3/CategoryGPU) backend (`native/sdl3_backend.c`) implementing the full 24-symbol `kairo_*` ABI as the cross-platform Vulkan/Metal/D3D12 path.

| Path | Assessment |
|---|---|
| SDL3 GPU (`native/sdl3_backend.c`) | Full drop-in C11 implementation of all 24 `kairo_*` symbols (`kairo_open`, `kairo_upload`, `kairo_reupload`, `kairo_texture`, `kairo_shadow_begin`/`end`, `kairo_draw`, `kairo_draw_instanced`, `kairo_ui`, `kairo_viewport`, `kairo_clear_depth`, `kairo_capture`, `kairo_poll`, `kairo_key`, `kairo_axis`, etc.) backed by GLSL 450 SPIR-V shaders (`shaders/sdl3/{forward,shadow,ui}.{vert,frag}`). Verified on Linux with SDL3 3.4.22 on AMD Radeon RX 9070 XT (RADV Vulkan, Mesa 26.3.1), including `SDL_VIDEODRIVER=offscreen` and `KAIRO_GPU_DEBUG=1` with zero validation errors (`make probe-sdl3-backend`, matching `tools/check_frame.py triangle` plus lit instanced shadow-mapped 3D scene and UI bar in `docs/captures/sdl3_scene.png`). Isolated triangle probe also retained in `probes/sdl3_gpu.c` (`make probe-sdl3`). Metal/MSL on Apple Silicon and D3D12 on Windows remain untested. |
| Metal plus Vulkan | Direct native backends require maintaining two separate graphics APIs and synchronization paths. Deferred in favor of SDL3 GPU. |
| [Blood gpu](https://github.com/anomalyco/blood/tree/v0.0.25/pkg/gpu) | Useful resource and host contracts. Its simulation layer does not rasterize. `pkg/shader` handles WGSL data. A real driver is still needed. |
| EGL GLES (`native/platform.c` + `native/gles.c`) | Default Linux path in `package.blood`. Runtime GLSL ES 3.00 compilation, instanced VBOs, 2048×2048 shadow FBO with 3×3 PCF, 2D UI stream, and direct `xvfb-run` / `xdotool` compatibility without DRI3. Linux only. |

## Verification

Official Blood 0.0.25 and Clang (21.1.8 on Ubuntu RTX 3070 Ti; 23.1.5 on Arch Radeon RX 9070 XT) link the native bridge. Frame checks cover depth, motion, material colors, normals, contact texture, dynamic shadows, apartment, grid, editor and empire output.

Three EGL surface paths share the default Linux renderer:

* Window mode uses an EGL window surface and swaps directly. Tested on Xvfb with Mesa software rendering and on Arch desktop X11 with Radeon RX 9070 XT. Prefer this on a normal desktop.
* `KAIRO_OFFSCREEN=1` creates a pbuffer on the surfaceless EGL platform. Tested with NVIDIA and Mesa.
* `KAIRO_X11_READBACK=1` keeps the native X11 event loop and presents pbuffer pixels through a reusable XImage. This opt-in route supports a headless GPU paired with a separate virtual display. It incurs a CPU readback. Resize recreates the pbuffer and image, retaining the context and mesh resources.

Run from the repository root:

```sh
. tools/env.sh
make smoke
make window-test
KAIRO_X11_READBACK=1 make MODE=release window-test
make probe-sdl3
make probe-sdl3-backend
```

Use the renderer string to identify the actual device. Automated input checks use Xvfb.

On Arch with `EGL_PLATFORM=wayland`, implicit display selection sent an Xlib pointer to Wayland and crashed in `wl_proxy_create_wrapper`. Select `EGL_PLATFORM_X11_EXT` explicitly for window surfaces. The window suite sets the conflicting default to cover this case. Direct desktop X11 presentation passed a bounded apartment launch on Radeon RX 9070 XT, Mesa 26.3.1.

Switching `package.blood` to `native/sdl3_backend.c` on macOS/Windows requires compiling the `shaders/sdl3/*.{vert,frag}` shaders to MSL/DXIL (e.g. via `shadercross` or SPIRV-Cross) and testing on target hardware before promoting SDL3 GPU as the default cross-platform backend.
