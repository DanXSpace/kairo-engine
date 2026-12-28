# Kairo roadmap

| Milestone | Verified scope |
|---|---|
| 0 · Toolchain | Official Blood 0.0.25 pinned and installed, hello program executed, Clang linking and slice ABI verified. |
| 1 · Triangle | Native X11 window, keyboard exit, portrait and landscape resizing, framebuffer checks, GPU capture. |
| 2 · First scene | Perspective and orthographic cameras, indexed meshes, rotation, depth, lights and input tested. |
| 3 · Sandbox | Generational ECS, scene setup, transforms, selection, copies, sampled texture, normals, statistics, benchmark. |
| 4 · Apartment | First procedural interior demo with four rooms, furniture, window skyline, local lights, rotatable cutaways, smooth zoom and collision-checked group moves. Hidden walls also block copy placement. |
| 5 · First resident | Walk mode, grounded capsule, wall sliding, follow camera, procedural gait, routes to the kitchen, bathroom, sofa and bed, sitting and sleeping. |
| 5.5 · Layout & probe | Smoothed follow camera and rest transitions, sole-center surface edge grounding, stable serialized group identities, JSON layout save/reload (`K`/`L`, `KAIRO_LAYOUT`), and isolated Linux SDL3 GPU Vulkan triangle probe. |
| 6 · Standalone editor | Standalone `kairo-editor` binary with 2D Blood UI overlay and 5×7 bitmap font, scene hierarchy, property inspector (X/Z/Yaw/Scale/Focus/Delete), interactive 3D Move/Rotate/Scale gizmos, asset browser with 6 spawnable prefabs, JSON layout save/reload, and reversible full-viewport Play Mode. |
| 7 · Empire prototype | Separate `kairo-empire` executable under `games/empire/` (`kairo.empire` namespace, zero Empire state in `engine/`): persistent household/resident identity, accounts, needs, skills, 4-tier career ladder, business ownership, studio buyout, daily background city households, visual resident spawn/unload when leaving for work, JSON save/load and Empire HUD. |
| 7.5 · Engine upgrades | Instanced draw batching (`glDrawElementsInstanced`), 6-plane frustum culling, nearest-8 light selection, 2048×2048 3×3 PCF dynamic directional shadow map, parent-child transform hierarchy, 2D `SpatialGrid` broadphase, exact local-space OBB capsule collision, stepped floors, pure Blood A* `NavGrid` pathfinding (wired into Empire `COOK`/`STUDY`), `AssetRegistry` + Wavefront OBJ loader, full lot serialization with spawned props, 64-step editor undo/redo, and a drop-in SDL3 GPU Vulkan full-ABI backend (`native/sdl3_backend.c`). |
| 8 · Empire neighborhood | Persistent 4-lot neighborhood (`Kairo Studio`, `Roastery Cafe`, `Kuroda Tech Hub`, `Sakura Plaza` with stepped stone terrace) under `games/empire/`, 5 persistent city residents with daily schedules streaming dynamically in/out of the active lot with autonomous A* wandering and distinct rigs, lot-contextual actions (`ESPRESSO`, `+50%` `PAIR CODE`, `RELAX`, `CHAT` relationships), Neighborhood HUD switcher (`1`–`3` / click / `KAIRO_LOT`), and full JSON persistence. |
| 9 · Realism graphics (Tiers 1–3) | Linear Cook-Torrance GGX PBR + hemisphere/specular IBL + 16-tap rotated Poisson-disk PCF shadows + analytic normal mapping + brushed metal, animated/still water and physical sky dome; `RGBA16F` HDR FBO with symmetric-pair depth SSAO, half-res emissive Bloom, ACES filmic tone mapping and FXAA; procedural `beveled_box`, `capsule` and `lathe` geometry with rounded capsule character rigs and beveled furniture; pure Blood 2D `RGBA8` PBR texture pipeline (Albedo/Normal/ORM) and pure Blood glTF 2.0 (`.glb`/`.gltf`) mesh loader (`KAIRO_GLTF` in `kairo-editor`). |
| 9.1 · Photographic materials | Static glTF scene graphs with signed tangents, embedded PNG/JPEG maps and cutouts, five packaged CC0 models, 2K parquet, filtered HDR cubemaps, PCSS, clearcoat and sheen, screen-space contact shadows and reflections, AgX and an interior camera preset on GLES. |
| 9.2 · Residents, fixtures and skyline | Two weighted resident models with camera culling, grounded sitting, standing and lying down including mid-stride cancellations, eased steps with whole-shoe contact and bending knees, shared camera and shadow passes, fitted kitchen and bathroom fixtures, version 1 collision volumes behind every apartment model, draped bedding, a two-tier fountain, scene-defined buildings and river reflections on GLES. |

Linux acceptance used a real RTX 3070 Ti with Xvfb readback, a separate direct Xvfb Mesa run, and a Radeon RX 9070 XT (Mesa 26.3.1 GLES 3.2 and RADV Vulkan via SDL3 3.4.22). Apple Silicon remains open.

## Next work

Further visual work includes room-specific bounced light, shadows from local lights, more facial and clothing variation, animated hands, street-level scenery and SDL3 material parity.

1. Verify the SDL3 GPU backend (`native/sdl3_backend.c`) with Metal/MSL on Apple Silicon when an Apple host is available.
2. Expand Empire with purchasable commercial/residential lots across the district, multi-resident player households, and editable neighborhood lots saved from `kairo-editor`.
