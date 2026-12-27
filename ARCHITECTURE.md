# Kairo architecture

One package and namespace keep the initial Blood surface small. The source files separate responsibilities. External package reuse still needs a library split and official package tests.

| Owner | Responsibility |
|---|---|
| games/empire/ | Separate `kairo-empire` prototype (`kairo.empire` namespace): persistent household, needs, skills, careers, business/home ownership, unloaded city households, JSON saves and Empire HUD |
| editor/ | Standalone `kairo-editor` entry, 2D Blood UI canvas & 5×7 pixel font, scene hierarchy, inspector, 3D Move/Rotate/Scale gizmos, prefab asset browser and reversible play mode |
| examples/ | Configuration, procedural layouts, material palette and grid benchmark |
| engine/core.blood and clock.blood | Context lifetime, polling, simulation, presentation, capture and status reporting |
| engine/math.blood and camera.blood | Numeric value types, transforms, camera state and projection |
| engine/world.blood, collision.blood, placement.blood, layout.blood | Generational slots, component columns, named furniture groups, integration, intersections, picking, atomic placement and JSON layout serialization |
| engine/geometry.blood, contact.blood, renderer.blood | Mesh generation, indexed ranges, floor texture, materials and draw submission |
| engine/platform.blood | Explicit Native service with scalar values and borrowed slices |
| native/platform.c and gles.c | Single X11/EGL context, events, monotonic timestamps, shader compilation, viewport/depth-clear, GPU object operations, 2D UI triangle submission and framebuffer readback |
| shaders/ | GLSL ES 3.00 forward 3D pass and 2D editor UI overlay pass |

## Frame contract

Initialize once. Upload the combined vertex and index arrays and contact map. Each frame polls input, updates the clock, runs fixed steps, moves the camera, resolves clicks, submits visible objects, optionally captures and swaps. Release GL resources before destroying the context. No worker threads or GPU pointer retention. Uniform staging reuses a vector after initial growth.

The monotonic clock drives interactive elapsed time. Clamp real delta to 250 ms and rate to 0–4. Integrate at 60 Hz, capped at eight steps per frame. Drop remaining whole ticks after stalls. Rotation samples ticks plus fractional remainder. Position integration uses completed ticks. Pausing freezes the timeline and allows one step per press. The camera follows frame time independently. Fixed capture uses a synthetic frame interval. The simulation is tested for equivalent step grouping within one build only.

## Space and math

Right-handed, +Y up, local forward −Z, one unit per metre, angles in radians. Column-major matrices multiply column vectors. Model = translation × rotation × scale. Clip = projection × view × model × position. OpenGL NDC depth ranges from −1 to +1. CCW fronts and less-than depth testing. The viewport origin is bottom left, X11 pointer coordinates and saved images use top left.

Vec3 has arithmetic, dot, cross, normalization and interpolation. Vec2, Vec4 and Mat3 are mainly data types. Mat4 supports multiplication, inverse, perspective, orthographic and view transforms. Tiny determinants fail inversion. Zero normalization returns zero. Camera construction requires distinct eye and target and nonparallel up. Quaternion rotation assumes unit inputs. Interpolation uses normalized short-arc linear interpolation.

## Entity storage

Use generation and index pairs. Each slot indexes parallel arrays for transform, velocity and optional visual data. A zero index count hides an entity. Free slots are reused in LIFO order. Destruction advances the generation. Simulation visits live slots in ascending order even without a visible mesh. Draws and picks use the same sampled orientation. Picking transforms a normalized screen ray into local space, preserving the ray parameter for nearest-hit comparisons. Box, sphere and finite cylinder shapes have separate intersection routines.

Static interior parts can be fixed or assembled into named furniture groups (`SceneGroup`, referenced by 1-based index on `Slot`). Each movable group carries a unique stable string identity and tracks its live world anchor across edits. A placement edit snaps the clicked part to the ground grid, validates every translated part against room limits and other bounds, then applies the delta atomically. Cutaways hide side-tagged pieces without deleting entities or changing placement constraints. `engine/layout.blood` encodes and reloads group anchors as versioned JSON, validating every moved group together so swapped furniture sets commit or fail atomically. These scene identities remain separate from persistent Empire game state.

This choice favors predictable iteration and cheap creation for a small fixed set of common components. Sparse sets could reduce storage for rare components. Archetypes could accelerate frequent multi-component queries at the cost of moving entities on edits. Neither alternative has been benchmarked. Measure occupancy and query costs before changing storage. Current scans include holes.

## Boundaries

The native bridge is single-context and main-thread only. The renderer uses ordinary uniforms, an interleaved static vertex buffer, a 32-bit index buffer, a VAO, one R8 texture and a dynamic 2D UI triangle stream (`kairo_ui`). The sandbox shader has a directional light, ambient and a point source. Interior materials use up to eight visible warm lights packed from Blood. The 256×256 contact map darkens grounded footprints. Group placement, rotation, scaling, spawning and layout reloads trigger a fresh bake and texture update. There is no dynamic shadow pass. See [ADR 001](GRAPHICS_BACKEND.md).

## Standalone editor

`kairo-editor` (`editor/main.blood`, `editor/editor.blood`, `editor/ui.blood`, `editor/gizmo.blood`, `editor/assets.blood`) compiles as a separate Blood executable sharing the engine modules. All layout computation, hit testing, 5×7 bitmap text rasterization, 3D gizmo picking/dragging and play-mode state live in Blood. The 3D scene renders into the central viewport rect via `Native.viewport`, followed by a depth-cleared gizmo pass and a full-window 2D UI pass. Entering Play Mode snapshots all entity transforms, the simulation clock and the editor camera before launching the walk controller against the live edited apartment (including rotated furniture and newly spawned props); stopping Play Mode restores the exact pre-play scene and panels.

## Apartment exploration

The apartment starts in management mode. V saves the camera, clears selection and builds a collision snapshot from live non-ground parts, including hidden walls. Editing is disabled until V restores management. Local rest points on group bases translate with the furniture. If an edit covers the previous standing position, re-entry samples rings around the origin for free floor space.

The controller in engine/walker.blood advances a vertical capsule (radius 0.245 m, height 1.78 m) on y=0. Each fixed tick tests X and Z separately against the nearest points on world-space boxes. Movement is bounded to less than 5 cm per tick. A padded camera ray limits the orbit, with a high angle to see over partitions and a low angle to clear overhead fixtures. Focus, pitch and opening distance ease smoothly frame-to-frame while re-clipping immediately against solids; the requested orbit is retained independently of the obstructed view. Rest interactions blend smoothly over fixed ticks between standing and seated/sleeping poses.

The optional WalkerRig pairs a mesh with a posing function. The example poses a separate set of reusable mesh instances in examples/resident.blood. The walker faces its resolved displacement. Limb angles follow distance travelled and blend smoothly into seated or sleeping poses. The rig samples floor height at each shoe's sole center so the supporting sole stays flush on wood, rug and tile without lifting early at surface edges. The capsule remains on the flat simulation plane. Knees, ankles, elbows and wrists are computed relative to their parent joints. The body shares depth and lighting with the apartment but stays out of picking, contact baking and collision. Sitting and sleeping retain the last safe standing position.
