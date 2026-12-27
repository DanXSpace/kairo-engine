# Known limitations

## Platform and toolchain

* Linux x86-64 is the tested backend. macOS, Windows, SDL3 GPU, Metal and Vulkan are pending.
* Running a window without DISPLAY exits 3. On the original headless test server Xvfb direct presentation reports Mesa llvmpipe. Set KAIRO_X11_READBACK=1 with an X display to present GPU pbuffer frames through XPutImage. This copies each frame, expects little-endian XRGB8888 and should stay off on a normal accelerated desktop. A bounded desktop X11 launch also passed on Arch under Wayland.
* The test server's existing NVIDIA installation was compute-only. Matching graphics components for the installed 595.112.07 driver were extracted into a user-local directory for testing. If the system driver changes, use a matching system graphics installation. The project ships no driver binaries.
* Blood checks every package directory for symlinks. Keep extracted development packages outside the repository, including outside ignored build/. See BLOOD_NOTES.md for the local linker setup.

## Engine

* One context, one combined mesh upload and one contact texture. Shader loading expects the repository root as the working directory. To exercise a missing shader, launch an offscreen example from another directory. It exits 4.
* Apartment walls switch at camera direction boundaries. Window views are procedural flat skyline materials. Contact darkening approximates upright footprints on a 16 m square. No dynamic shadows. Ground maps refresh after grouped moves, while sandbox copies share the initial static map.
* Group movement uses conservative axis-aligned boxes and checks destination overlap. It can reject a close fit and has no swept collision, undo, rotation gizmo or persistence. A blocked move leaves the selection unchanged. Some items are fixed. The table and chairs move as one group.
* The engine has no generic asset cache, general hierarchy, scene serialization, full physics, skeletal asset playback, editor or gameplay UI. Empire simulation has not started.
* The controller assumes a flat floor. The visual rig adjusts to rug and tile heights using shoe bounds, so a foot can lift early at a surface edge. Furniture uses conservative boxes. Limbs can clip near obstacles, the camera can switch angles abruptly in tight spaces, and rest poses switch instantly. Only the middle sofa seat and the left side of the bed have interaction points. Routes are player-controlled.

## Exit status

2 invalid options, 3 display or EGL initialization, 4 shader or upload, 5 draw, 6 capture, 7 swap or resize and 8 headless displacement mismatch.
