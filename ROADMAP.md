# Kairo roadmap

| Milestone | Verified scope |
|---|---|
| 0 · Toolchain | Official Blood 0.0.25 pinned and installed, hello program executed, Clang linking and slice ABI verified. |
| 1 · Triangle | Native X11 window, keyboard exit, portrait and landscape resizing, framebuffer checks, GPU capture. |
| 2 · First scene | Perspective and orthographic cameras, indexed meshes, rotation, depth, lights and input tested. |
| 3 · Sandbox | Generational ECS, scene setup, transforms, selection, copies, sampled texture, normals, statistics, benchmark. |
| 4 · Apartment | First procedural interior demo with four rooms, furniture, window skyline, local lights, rotatable cutaways, smooth zoom and collision-checked group moves. |
| 5 · First resident | Walk mode, grounded capsule, wall sliding, follow camera, procedural gait, routes to the kitchen, bathroom, sofa and bed, sitting and sleeping. |
| 5.5 · Layout & probe | Smoothed follow camera and rest transitions, sole-center surface edge grounding, stable serialized group identities, JSON layout save/reload (`K`/`L`, `KAIRO_LAYOUT`), and isolated Linux SDL3 GPU Vulkan triangle probe. |
| 6 · Standalone editor | Standalone `kairo-editor` binary with 2D Blood UI overlay and 5×7 bitmap font, scene hierarchy, property inspector (X/Z/Yaw/Scale/Focus/Delete), interactive 3D Move/Rotate/Scale gizmos, asset browser with 6 spawnable prefabs, JSON layout save/reload, and reversible full-viewport Play Mode. |
| 7 · Empire prototype | Separate `kairo-empire` executable under `games/empire/` (`kairo.empire` namespace, zero Empire state in `engine/`): persistent household/resident identity, accounts, needs, skills, 4-tier career ladder, business ownership, studio buyout, daily background city households, visual resident spawn/unload when leaving for work, JSON save/load and Empire HUD. |

Linux acceptance used a real RTX 3070 Ti with Xvfb readback, a separate direct Xvfb Mesa run, and a Radeon RX 9070 XT (Mesa 26.3.1 GLES 3.2 and RADV Vulkan via SDL3 3.4.22). Apple Silicon remains open.

## Next work

1. Milestone 8 expands Empire into a persistent neighborhood with multiple visitable lots, streamed visual residents, and richer city schedules.
2. Verify the isolated SDL3 GPU triangle probe with Metal/MSL on Apple Silicon when an Apple host is available.
