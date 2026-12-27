# Kairo roadmap

| Milestone | Verified scope |
|---|---|
| 0 · Toolchain | Official Blood 0.0.25 pinned and installed, hello program executed, Clang linking and slice ABI verified. |
| 1 · Triangle | Native X11 window, keyboard exit, portrait and landscape resizing, framebuffer checks, GPU capture. |
| 2 · First scene | Perspective and orthographic cameras, indexed meshes, rotation, depth, lights and input tested. |
| 3 · Sandbox | Generational ECS, scene setup, transforms, selection, copies, sampled texture, normals, statistics, benchmark. |
| 4 · Apartment | First procedural interior demo with four rooms, furniture, window skyline, local lights, rotatable cutaways, smooth zoom and collision-checked group moves. |
| 5 · First resident | Walk mode, grounded capsule, wall sliding, follow camera, procedural gait, routes to the kitchen, bathroom, sofa and bed, sitting and sleeping. |

Linux acceptance used a real RTX 3070 Ti with Xvfb readback and a separate direct Xvfb Mesa run. A direct Arch desktop launch used a Radeon RX 9070 XT. Apple Silicon remains open.

## Next work

1. Smooth the camera and rest transitions. Refine foot placement at surface edges. Verify more routes after furniture edits.
2. Add stable serialized scene identities and a reloadable furniture layout before the editor. Try an isolated SDL3 GPU triangle on both target platforms.
3. Milestone 6 adds the standalone editor, hierarchy, inspector, gizmos, asset browser and play mode.
4. Milestones 7 and 8 start the separate Empire prototype, then expand into a persistent neighborhood.
