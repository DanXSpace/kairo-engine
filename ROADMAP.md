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

Linux acceptance used a real RTX 3070 Ti with Xvfb readback, a separate direct Xvfb Mesa run, and a Radeon RX 9070 XT (Mesa 26.3.1 GLES 3.2 and RADV Vulkan via SDL3 3.4.22). Apple Silicon remains open.

## Next work

1. Verify the isolated SDL3 GPU triangle probe with Metal/MSL on Apple Silicon when an Apple host is available.
2. Milestone 6 adds the standalone editor: scene hierarchy, property inspector, transform gizmos, asset browser and play mode built on the stable scene identities and JSON layout format.
3. Milestones 7 and 8 start the separate Empire prototype, then expand into a persistent neighborhood.
