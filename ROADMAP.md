# Kairo roadmap

| Milestone | Verified scope |
|---|---|
| 0 · Toolchain | Official Blood 0.0.25 pinned and installed, hello program executed, Clang linking and slice ABI verified. |
| 1 · Triangle | Native X11 window, keyboard exit, portrait and landscape resizing, framebuffer checks, GPU capture. |
| 2 · First scene | Perspective and orthographic cameras, indexed meshes, rotation, depth, lights and input tested. |
| 3 · Sandbox | Generational ECS, scene setup, transforms, selection, copies, sampled texture, normals, statistics, benchmark. |
| 4 · Apartment | First procedural interior demo with four rooms, furniture, window skyline, local lights, rotatable cutaways, smooth zoom and collision-checked group moves. |

Linux acceptance used a real RTX 3070 Ti with Xvfb readback and a separate direct Xvfb Mesa run. Physical monitor and Apple Silicon work remain open.

## Next work

1. Milestone 5 begins with a capsule controller for the apartment, floor and wall contact tests, sliding and collision-aware follow camera. Add a proportioned articulated walker, walking cycle, interaction points for sitting and sleeping, and paths between rooms.
2. Add stable serialized scene identities and a reloadable furniture layout before the editor. Verify native presentation on a physical Linux desktop and try an isolated SDL3 GPU triangle on both target platforms.
3. Milestone 6 adds the standalone editor, hierarchy, inspector, gizmos, asset browser and play mode.
4. Milestones 7 and 8 start the separate Empire prototype, then expand into a persistent neighborhood.
