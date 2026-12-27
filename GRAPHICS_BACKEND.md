# ADR 001 · Linux graphics proof

Provisional decision, 2026-12-27. Use EGL and OpenGL ES 3 for the current Linux proof. The [SDL3 GPU API](https://wiki.libsdl.org/SDL3/CategoryGPU) remains the preferred cross-platform candidate.

| Path | Assessment |
|---|---|
| SDL3 GPU | C API fits a scalar and slice shim. Explicit device, command buffers, copy and render passes, texture, depth, sampler, buffer and pipeline handles. Linux SPIR-V/Vulkan offscreen triangle verified in `probes/sdl3_gpu.c` (`make probe-sdl3`) with SDL3 3.4.22 on Radeon RX 9070 XT (RADV), including `SDL_VIDEODRIVER=offscreen`, matching `tools/check_frame.py triangle`. Metal/MSL on Apple Silicon still untested. |
| Metal plus Vulkan | Native debugging and explicit ownership, two shader and surface paths plus synchronization and backend-specific bindings. Linux now exposes an NVIDIA device. No Apple host available. Deferred. |
| [Blood gpu](https://github.com/anomalyco/blood/tree/v0.0.25/pkg/gpu) | Useful resource and host contracts. Its simulation layer does not rasterize. pkg/shader handles WGSL data. A real driver is still needed. |
| EGL GLES | Available now. Runtime GLSL ES compilation, driver-managed synchronization, indexed buffers, depth attachment, sampled textures and uniforms. One implicit pass per surface. Inspect compile/link logs, GL errors and framebuffer pixels. Linux only. |

The probe in probes/egl.c initialized a surfaceless Mesa pbuffer with 24-bit depth, returned ES 3.2 and read back magenta. The initial probe preceded device access. No cross-API overhead comparison has been measured. Revisit after a native SDL3 GPU triangle on both platforms. Keep simulation, geometry, camera, materials and draw ordering independent of these calls.

## Verification after integration

Official Blood 0.0.25 and Clang 21.1.8 linked the native bridge. The RTX 3070 Ti rendered through EGL and OpenGL ES 3.2 using the matching NVIDIA 595.112.07 graphics libraries in a local test directory. Mesa llvmpipe provided a second renderer. Frame checks cover depth, motion, material colors, normals, contact texture, apartment and grid output.

Three surface paths share a renderer.

* Window mode uses an EGL window surface and swaps directly. Tested on Xvfb with Mesa software rendering. Prefer this on a normal desktop.
* KAIRO_OFFSCREEN=1 creates a pbuffer on the surfaceless EGL platform. Tested with NVIDIA and Mesa.
* KAIRO_X11_READBACK=1 keeps the native X11 event loop and presents pbuffer pixels through a reusable XImage. This opt-in route supports a headless GPU paired with a separate virtual display. It incurs a CPU readback. Resize recreates the pbuffer and image, retaining the context and mesh resources.

Run from the repository root.

```sh
. tools/env.sh
make smoke
make window-test
KAIRO_X11_READBACK=1 make MODE=release window-test
```

Use the renderer string to identify the actual device. Automated input checks use Xvfb. Re-evaluate SDL3 GPU on macOS and Linux before adopting another backend.

On Arch with EGL_PLATFORM=wayland, implicit display selection sent an Xlib pointer to Wayland and crashed in wl_proxy_create_wrapper. Select EGL_PLATFORM_X11_EXT explicitly for window surfaces. The window suite sets the conflicting default to cover this case. Direct desktop X11 presentation passed a bounded apartment launch on Radeon RX 9070 XT, Mesa 26.3.1.
