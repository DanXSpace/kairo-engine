# Known limitations

## Platform and toolchain

* Linux x86-64 is the tested platform. The default `package.blood` backend is X11/EGL/GLES3. A basic SDL3 GPU Vulkan backend (`native/sdl3_backend.c` + `shaders/sdl3/`) is verified offscreen on Linux RADV (`make probe-sdl3-backend`), while macOS (Apple Silicon Metal/MSL) and Windows (D3D12/Vulkan) remain untested.
* Running a window without `DISPLAY` exits 3. On headless test servers Xvfb direct presentation reports Mesa `llvmpipe`. Set `KAIRO_X11_READBACK=1` with an X display to present GPU pbuffer frames through `XPutImage`. This copies each frame, expects little-endian XRGB8888 and should stay off on a normal accelerated desktop. A bounded desktop X11 launch also passed on Arch under Wayland.
* The original Ubuntu test server's NVIDIA installation was compute-only; matching graphics libraries for 595.112.07 were extracted into a user-local directory. The project ships no driver binaries.
* Blood checks every package directory for symlinks. Keep extracted development packages outside the repository, including outside ignored `build/`. See `BLOOD_NOTES.md` for the local linker setup.

## Engine

* Single GPU context, single combined vertex/index buffer (updated atomically via `kairo_reupload` when runtime meshes are registered) and one R8 contact texture. Shader loading expects the repository root as the working directory; launching from another directory exits 4.
* Apartment walls switch at camera direction boundaries. The window and plaza passes support up to twelve box-shaped building volumes per scene. The distant panorama and reflected river remain image-based. Overhead cutaways frame a fixed view across the glass. The exterior is scenery with no collision or navigation. The procedural fallback uses a flat skyline. The 2048×2048 directional shadow map uses a single orthographic frustum centered on the camera focus rather than cascaded shadow maps (CSM). Contact darkening approximates upright footprints on a 16 m square and refreshes after grouped moves, spawning, or layout reloads.
* The fitted kitchen keeps the original cabinet and appliance collision shapes to preserve version 1 layouts. Small visual details can extend beyond these shapes. The collision-only parts count toward the active entity total.
* Group placement, rotation and scaling validate destination overlap atomically using a 2D `SpatialGrid` broadphase, with no swept continuous collision. Some architectural items are fixed.
* GLES loads one static glTF scene per import. Use a single embedded buffer, float32 positions, normals, UV0 and tangents, triangle primitives, unsigned 8/16/32-bit indices, PNG/JPEG images and opaque or alpha-mask materials. The loader handles TRS or matrix nodes. It does not implement external URIs, sparse or compressed attributes, additional UV sets, sampler overrides, alpha blending, full material extensions, standard glTF skins or animation clips. Only the bundled residents use the custom joint binding. Export with tangents for MikkTSpace shading. Missing tangents use a per-triangle UV frame.
* Maps are limited to 4096 × 4096 and 32 MiB encoded per image, 64 image slots across the combined geometry, and 128 MiB of embedded images per import. Geometry, map indices and buffer views are staged before publication. Actual codec errors are detected at GPU upload. Imported objects use conservative box collisions.
* The GLES room uses a fixed indoor lighting probe. Reflections and contact shadows traced against the visible depth buffer miss offscreen and occluded objects. Room lighting does not update a global illumination solution after edits. The six residents share two adult meshes and a procedural gait. Fingers are rigid, and hands or clothing may intersect furniture during pose changes. Camera culling uses conservative bounds sized for the two packaged rigs. Each visible figure submits its own materials and joint palette. Offscreen figures still cast shadows. SDL3 uses the simple kit and lacks this material and post-processing path.
* The walker supports exact local-space OBB capsule collision, multi-height stepped floors (up to 28 cm step-up), and pure Blood A* navigation (`engine/nav.blood`), though limbs can still clip near tight obstacles and only the middle sofa seat and left side of the bed have rest interaction points.
* Empire currently runs a single-resident player household across 4 visitable neighborhood lots with 5 scheduled city residents and 3 background households; multi-resident player households and editable non-studio lots remain future work.

## Exit status

2 invalid options or invalid `KAIRO_LAYOUT`, 3 display or EGL/SDL3 initialization, 4 missing room assets, shader or upload, 5 draw, 6 capture, 7 swap or resize and 8 headless displacement mismatch.
