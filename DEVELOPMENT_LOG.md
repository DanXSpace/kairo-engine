# Development log

## 2026-12-27 · Linux proof

* Inspected the tagged upstream release, examples, guide, skill and package sources. Pinned 0.0.25. Shell networking and binary transfer blocked installation. Local subset probe exited zero. Mesa EGL probe returned (255,0,255).
* Offline debug tests passed for bounded stepping, pause and scaling, triangle geometry. Captured and inspected docs/captures/triangle.png. Native X11 initialization failed cleanly with no display. Xvfb failed to bind sockets.
* Discarded submission-only timing. With offscreen glFinish, 240 release frames at 960×540 took 0.317 ms/frame on llvmpipe. No hardware or official compiler claim.
* Added right-handed math, inverse matrices, quaternion interpolation, camera controls, a procedural cube and ground, forward lighting and normal visualization. Nine offline tests and both frame checks passed. Inspected docs/captures/cube.png at tick 90. The floor draws last to expose depth regressions. At 960×540, 600 release frames averaged 0.772 ms on llvmpipe. Live input is still unverified.
* Began sandbox work with generational slots, transform and velocity arrays, optional visuals, pick rays and box selection. Thirteen offline tests passed in debug and release. A release run of 10,000 non-rendered entities for 600 fixed ticks measured 0.0469 ms/update. This is a position integration test only.
* Added the sandbox, indexed spheres and cylinders, an R8 contact texture, highlight and surface-normal modes. Inspection exposed a square patch beneath each cylinder. Adjusted the bake for circular footprints and inspected again. Saved four PNGs under docs/captures. The application loop now lives in engine/core.blood.
* Fourteen tests passed in both offline configurations. Frame checks and lifecycle checks passed in debug. Measured 600 frames per release workload, including the 1080p sandbox. See PERFORMANCE.md.
* Release smoke and lifecycle checks passed. The release PNGs matched all four debug PNGs byte for byte on this host. Added the architecture, operating guide, roadmap, performance record and issue reproductions. No remote configured.

## 2026-12-27 · Official compiler and GPU

* With network and device access restored, verified the pinned release digest, installed Blood and Clang locally and moved symlink-bearing dependencies outside the package. Used a Clang wrapper to resolve isolated include and library directories.
* Official Blood ran the hello probe and all 14 existing tests, including native release and VM runs. Both Mesa and the RTX 3070 Ti ran the engine. The Mesa tick-90 sandbox matched the earlier baseline exactly. The hardware run passed all four framebuffer checks and lifecycle tests. Removed the temporary translator. Lint flagged six APIs only used from tests and three large Copy records for follow-up.
* Added opt-in X11 readback presentation for the case where Xvfb and the GPU are separate. The regular path still swaps directly. XTest exercised window map, portrait and landscape resizing, Escape shutdown in all three examples plus pause, step, selection, normals, projection, right drag, wheel and free movement in the sandbox. Passed with direct Xvfb Mesa and readback on NVIDIA in debug, and NVIDIA release. Inspected the actual X11 image in docs/captures/window.png.
* Blood check, lint (zero findings), probe, 17 debug and release tests and the renderer passed. Added analytic sphere and cylinder picking, tick interpolation, explicit clones for larger numeric records, and snap-to-ground copy placement with bounds checks. Tested B and Delete via X11 input. Copies share GPU mesh ranges.
* Built demo 3, a procedural four-room apartment with timber flooring, city window shaders, local light sources, grouped furniture and camera-dependent cutaways. First reverse capture exposed wall cabinets after the wall vanished. Assigned them to the same cutaway side and inspected again. XTest moved the coffee table with its cup and books, then turned the camera around. At the default angle the apartment submitted 302 draws and 30,548 triangles across 316 active entities. The official suite passed 19 tests and five framebuffer checks.
* Added the 44 × 25 draw-call benchmark. Checked projected centers in Blood and 1,100 individual colors in the captured frame. Official debug, release and VM suites each passed 20 tests, with zero lint findings. Ran the 600-tick workloads recorded in PERFORMANCE.md.

## 2026-12-27 · Public preview

* Prepared a source snapshot with clone and build instructions, a contributor guide, bug report and pull request templates. The license decision remains open.

## 2026-12-27 · Arch desktop

* Verified the official 0.0.25 archive and Clang 23.1.5, 20 native tests in both modes and software smoke. Installed Xvfb and xdotool under the optional local prefix. Traced a desktop crash to implicit EGL platform selection. After specifying X11, a direct 180-frame apartment run used Radeon RX 9070 XT GLES 3.2. Direct Xvfb used llvmpipe and readback used Radeon.

## 2026-12-27 · First apartment resident

* Added V to switch modes, camera-relative walking, fixed-tick capsule contact and sliding, a collision-limited follow camera and a distance-driven articulated pose. The example supplies the posing function and furniture offsets. F switches between standing and resting at the sofa or bed. Moved the coffee table 20 cm and dining set 15 cm for clearance.
* Verified 25 tests each with Blood 0.0.25 native debug, native release and VM, with zero lint findings. Verified six smoke scenes and lifecycle checks on Radeon. Static pixels varied by one channel level across cube frames, so the motion mask ignores only that difference. Direct Xvfb and Radeon readback both passed window tests including walking and switching back.
* Inspected depth, motion, selection, normals, management, moved furniture, cutaways, gait and rest captures. Drove both rest interactions using XTest single steps and corrected the sleeping orientation. Refreshed the apartment images. A final direct desktop release run completed 240 frames. No benchmark run or new performance comparison.

## 2026-12-27 · Walker review

* Reproduced a wall slide facing into the wall and a stride with both shoes over 2 cm off the wood. The controller now faces resolved motion, and the rig adjusts to the supporting sole on wood, rug and tile. Added kitchen and bathroom route checks, return from sleep and full-cycle floor checks.
* Moving the dining set exposed a camera failure beneath the pendant. The near plane entered the hair mesh at steep pitch. The follow camera now tries a lower angle when both requested and overhead views are obstructed. Walk controls and camera policy live outside the main loop. An optional rig enables exploration. Verified that leaving walk mode restores the management image.
* Blood 0.0.25 passed 28 tests in native debug, native release and VM, plus five temporary reviewer probes in release. Lint reported zero findings. Verified smoke and lifecycle checks, direct Xvfb on llvmpipe, Radeon readback, both rest poses and a 180-frame Radeon desktop launch. Inspected the frame captures and refreshed the stride image.

## 2026-12-27 · Pre-editor foundations and SDL3 GPU probe

* Smoothed the walk follow camera across focus, pitch changes and opening distance while clamping immediately against solids on occlusion. Added smoothstep rest transitions for hip, orientation, limbs and focus, keeping stride continuous into rest without floor dipping. Refined shoe floor sampling to use each shoe's sole center instead of its outer bounding box, eliminating early lifting at rug and tile edges. Added route checks after relocating both the coffee table and sofa.
* Added unique stable string identities (`SceneGroup`) for all 12 movable apartment furniture groups and an atomic JSON layout serializer/loader (`engine/layout.blood`) using Blood's `std.json` and `std.sys.Fs`. Supports group swaps, rejects malformed/duplicate/unknown/out-of-bounds/colliding layouts without partial edits, loads `KAIRO_LAYOUT` at startup and saves/reloads live with `K` and `L` (refreshing contact shadows).
* Added an isolated SDL3 GPU triangle probe (`probes/sdl3_gpu.c`, GLSL 450 SPIR-V shaders, `make probe-sdl3`). Verified pixel-identical triangle output on Linux with SDL3 3.4.22 (`vulkan` driver on Radeon RX 9070 XT RADV, including `SDL_VIDEODRIVER=offscreen`) using `tools/check_frame.py`. Apple Silicon Metal remains untested.
* Verified 36 tests each in Blood 0.0.25 native debug, native release and VM with zero lint findings; all six smoke captures and lifecycle checks (including invalid and valid `KAIRO_LAYOUT`) on Radeon RX 9070 XT GLES 3.2; direct Xvfb window tests on llvmpipe and GPU readback window tests on Radeon including interactive `K`/`L` save/reload; inspected all PNG captures under `build/`. No benchmark run or new performance claim.

## 2026-12-27 · Milestone 6 standalone editor

* Added minimal GL bridge support (`kairo_viewport`, `kairo_clear_depth`, `kairo_ui` with `shaders/ui.vert` and `shaders/ui.frag`, plus `1`/`2`/`3`/`P` keys) while keeping all editor UI layout, 5×7 bitmap pixel font rendering, hit testing, 3D gizmos, asset catalog and play mode state in Blood under `editor/`.
* Extended `SceneGroup` and `engine/placement.blood` with atomic `translate_group`, `rotate_group` (rotating attached `RestPoint` approaches, hips and yaws alongside furniture parts), `scale_group`, `remove_group`, `group_bounds` and `group_entity`, plus yaw persistence in `engine/layout.blood`.
* Built standalone `kairo-editor` (`kairo.editor.main`, `make editor`): scene hierarchy with live counts and scrolling, property inspector (X/Z steppers, ±90° yaw rotation, scale for spawned props, camera focus, asset delete), interactive 3D Move/Rotate/Scale gizmos rendered depth-cleared over the selected group, 6-prefab asset browser (floor lamp with live local light, potted plant, wood stool, ottoman, oak crate, side table) with floor click-to-place and quick-spawn, JSON layout save/reload, and reversible Play Mode (`P` or `> PLAY`) that snapshots transforms, clock and camera before spawning the resident into the live edited apartment.
* Verified 42 tests each in Blood 0.0.25 native debug, native release and VM with zero lint findings; all 7 smoke captures (including `build/editor.png`) and lifecycle checks on Radeon RX 9070 XT GLES 3.2; direct Xvfb window tests on llvmpipe and GPU readback window tests on Radeon for both `kairo` and `kairo-editor` (`tools/check_editor.py`, 813.84 FPS readback at 1280×720, 0.0974 ms update); inspected `editor.png`, `editor_live.png` and `editor_play.png` and archived `docs/captures/editor.png` and `docs/captures/editor_play.png`.
