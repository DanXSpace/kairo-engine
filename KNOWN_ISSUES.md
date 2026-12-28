# Known limitations

## Platform and toolchain

* Linux x86-64 is the tested platform. The default `package.blood` backend is X11/EGL/GLES3. A full drop-in SDL3 GPU Vulkan backend (`native/sdl3_backend.c` + `shaders/sdl3/`) is verified offscreen on Linux RADV (`make probe-sdl3-backend`), while macOS (Apple Silicon Metal/MSL) and Windows (D3D12/Vulkan) remain untested.
* Running a window without `DISPLAY` exits 3. On headless test servers Xvfb direct presentation reports Mesa `llvmpipe`. Set `KAIRO_X11_READBACK=1` with an X display to present GPU pbuffer frames through `XPutImage`. This copies each frame, expects little-endian XRGB8888 and should stay off on a normal accelerated desktop. A bounded desktop X11 launch also passed on Arch under Wayland.
* The original Ubuntu test server's NVIDIA installation was compute-only; matching graphics libraries for 595.112.07 were extracted into a user-local directory. The project ships no driver binaries.
* Blood checks every package directory for symlinks. Keep extracted development packages outside the repository, including outside ignored `build/`. See `BLOOD_NOTES.md` for the local linker setup.

## Engine

* Single GPU context, single combined vertex/index buffer (updated atomically via `kairo_reupload` when runtime meshes are registered) and one R8 contact texture. Shader loading expects the repository root as the working directory; launching from another directory exits 4.
* Apartment walls switch at camera direction boundaries. Window views are procedural flat skyline materials. The 2048×2048 directional shadow map uses a single orthographic frustum centered on the camera focus rather than cascaded shadow maps (CSM). Contact darkening approximates upright footprints on a 16 m square and refreshes after grouped moves, spawning, or layout reloads.
* Group placement, rotation and scaling validate destination overlap atomically using a 2D `SpatialGrid` broadphase, with no swept continuous collision. Some architectural items are fixed.
* `AssetRegistry` supports procedural meshes, 2D `RGBA8` PBR texture sets (`engine/pbr_textures.blood`, shared Albedo/Normal/ORM units 2–4), runtime glTF 2.0 static mesh import (`engine/gltf.blood`, `.glb`/`.gltf` with `POSITION`/`NORMAL`/`TEXCOORD_0`/indices via `KAIRO_GLTF`), and ASCII Wavefront OBJ import (`parse_obj_mesh`, `KAIRO_OBJ`). Per-material texture atlases/bindless arrays, embedded glTF image decoding (PNG/JPEG), glTF skinning/animation, and rigid-body physics remain future work.
* The walker supports exact local-space OBB capsule collision, multi-height stepped floors (up to 28 cm step-up), and pure Blood A* navigation (`engine/nav.blood`), though limbs can still clip near tight obstacles and only the middle sofa seat and left side of the bed have rest interaction points.
* Empire currently runs a single-resident player household across 4 visitable neighborhood lots with 5 scheduled city residents and 3 background households; multi-resident player households and editable non-studio lots remain future work.

## Exit status

2 invalid options or invalid `KAIRO_LAYOUT`, 3 display or EGL/SDL3 initialization, 4 shader or upload, 5 draw, 6 capture, 7 swap or resize and 8 headless displacement mismatch.
