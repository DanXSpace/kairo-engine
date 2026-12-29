# Kairo Engine

Kairo is an experimental 3D game engine written in [Blood](https://github.com/anomalyco/blood). The default Linux GLES3 renderer supports weighted resident animation, multi-material static glTF scenes, embedded PNG/JPEG maps, HDR image-based lighting, soft shadows, screen-space reflections and contact shadows, AgX tone mapping and FXAA. A separate SDL3 GPU Vulkan probe exercises the basic forward renderer.

The apartment demo, standalone editor and playable Empire studio share [original fixtures, CC0 models and materials](assets/README.md). The world, geometry, camera, collision, navigation, layout and game simulation run in Blood.

[Build and run](#build-and-run) · [Contributing](CONTRIBUTING.md) · [Roadmap](ROADMAP.md) · [Known limitations](KNOWN_ISSUES.md) · [License status](#license-status)

![Kairo lounge rendered on the Radeon RX 9070 XT](docs/captures/room.png)

[Apartment overview](docs/captures/apartment.png) · [Reverse view](docs/captures/reverse.png) · [Moved table](docs/captures/moved.png) · [Standalone editor](docs/captures/editor.png) · [Editor play mode](docs/captures/editor_play.png) · [Empire studio](docs/captures/empire.png) · [Empire cafe](docs/captures/empire_cafe.png) · [Empire tech hub](docs/captures/empire_labs.png) · [Empire plaza](docs/captures/empire_plaza.png) · [Empire away at work](docs/captures/empire_away.png) · [SDL3 GPU scene](docs/captures/sdl3_scene.png) · [Triangle](docs/captures/triangle.png) · [Cubes](docs/captures/cube.png) · [Sandbox](docs/captures/sandbox.png) · [Normals](docs/captures/normals.png) · [Benchmark](docs/captures/grid.png)

## Build and run

The tested platform is **Linux x86-64-v3** with Blood 0.0.25, Clang 16+, EGL, OpenGL ES 3 and X11. macOS and Windows support is planned.

On Ubuntu, install the build and test dependencies.

```sh
sudo apt install git curl make clang libx11-dev libegl-dev libgl-dev libgles-dev libpng-dev libturbojpeg0-dev \
    python3 python3-pil xvfb xauth xdotool
git clone https://github.com/DanXSpace/kairo-engine.git
cd kairo-engine
```

Follow the [pinned Blood installation instructions](BLOOD_NOTES.md#installation). If you already have Blood 0.0.25 on PATH, skip the download. Build from the repository root; the compiled binaries resolve `shaders/` and `assets/` automatically relative to the executable (or from `KAIRO_ROOT` when set).

```sh
. tools/env.sh
blood --version
make official
make MODE=release build
KAIRO_DEMO=3 KAIRO_WIDTH=1600 KAIRO_HEIGHT=1000 build/release/kairo
```

The last command opens an X11 window. Right-drag to rotate, scroll to zoom and click the coffee table to select it. Point at an empty area of floor and press **B** to move the table and everything on it.

### Inspect the apartment

The shipped GLBs, 2K parquet maps, window panorama and prefiltered lighting data load from `assets/` without a network connection (from any working directory, or from `KAIRO_ROOT`). This camera starts inside the room.

```sh
KAIRO_DEMO=3 KAIRO_ROOM_VIEW=1 KAIRO_WIDTH=1600 KAIRO_HEIGHT=1000 build/release/kairo
```

Choose a `KAIRO_ROOM_VIEW` value to inspect the [lounge](docs/captures/room.png) (1), [kitchen](docs/captures/kitchen.png) (2), [resident](docs/captures/resident.png) (3), [bedroom](docs/captures/bedroom.png) (4) or [bathroom](docs/captures/bath.png) (5). Views 6 and 7 show the seated and sleeping poses. The portrait and rest views add a stationary subject for inspection. Omit the variable for regular play. Set `KAIRO_SIMPLE=1` to use the procedural furniture, capsule figures and lighting fallback.

### Walk through the apartment

Press **V** in demo 3 to switch between furniture editing and character control. Use **WASD** relative to the camera, **left Shift** for a faster walk, right drag or the arrows to orbit and the wheel to zoom. Press **F** in front of the middle sofa cushion or beside the left edge of the bed to rest. Press **F** again to stand. Space pauses movement and period advances one tick. Returning to management restores the previous camera.

![Resident walking in the apartment](docs/captures/stride.png)

[Seated pose](docs/captures/sitting.png) · [Sleeping pose](docs/captures/sleeping.png)

### Standalone editor

Build and launch the standalone editor with:

```sh
make MODE=release editor
build/release/kairo-editor
```

Select furniture groups from the left **Hierarchy** or directly in the 3D viewport, edit position/yaw/scale in the **Inspector**, drag interactive 3D **Move (`1`) / Rotate (`2`) / Scale (`3`)** gizmos, undo/redo edits via **`[UNDO]` / `[REDO]`**, place or quick-spawn props from the bottom **Asset Browser** (or import a glTF 2.0 `.glb`/`.gltf` via `KAIRO_GLTF` or an ASCII Wavefront OBJ via `KAIRO_OBJ`), save/reload full lot layout JSON including spawned props (`K` / `L` or toolbar), and press **P** or **`> PLAY`** to walk through your live edits in full-viewport Play Mode (press **P** / **`STOP`** to restore the pre-play editor state).

To try an embedded multi-material model, run `KAIRO_GLTF=assets/plant.glb build/release/kairo-editor`, then select **CUSTOM GLTF** in the asset browser. Use self-contained static triangle scenes with UV0. See [import limits](KNOWN_ISSUES.md#engine).

![Kairo standalone editor](docs/captures/editor.png)

[Editor play mode](docs/captures/editor_play.png)

### Empire prototype

Build and run the separate Empire life/economy prototype under `games/empire/`:

```sh
make MODE=release empire
build/release/kairo-empire
```

Manage Ren Takahashi's daily schedule, needs (energy, hunger, comfort, mood), skills (coding, cooking, business), career promotions, Roastery Cafe business upgrades, and studio buyout across **4 visitable neighborhood lots** (**Kairo Studio**, **Roastery Cafe**, **Kuroda Tech Hub**, and **Sakura Plaza** with a stepped stone terrace) while **5 persistent city residents** follow daily schedules and stream dynamically in and out of the active lot with autonomous A* wandering. Travel via the **Neighborhood** panel (or keys `1`–`3` / `KAIRO_LOT`), chat with nearby neighbors (`F` / **CHAT**), grab espresso at the cafe, pair-code at Kuroda Tech Hub (`+50%` XP), or relax by the Sakura Plaza fountain. Clicking **COOK** or **STUDY** autonomously routes Ren via A* (`WASD` cancels autopilot); sending Ren to work unloads the 3D resident representation until the shift finishes. Save or reload progress with `K`/`L` or the HUD buttons (`KAIRO_EMPIRE_SAVE`), and optionally load custom studio layouts with `KAIRO_LAYOUT`.

![Empire prototype in Kairo studio](docs/captures/empire.png)

[Roastery Cafe](docs/captures/empire_cafe.png) · [Kuroda Tech Hub](docs/captures/empire_labs.png) · [Sakura Plaza](docs/captures/empire_plaza.png) · [Resident away at work (visual unloaded)](docs/captures/empire_away.png)

### Without a desktop

To render a single apartment frame on a compatible EGL driver, run the following command after building.

```sh
KAIRO_DEMO=3 KAIRO_WIDTH=1600 KAIRO_HEIGHT=1000 KAIRO_OFFSCREEN=1 \
    KAIRO_CAPTURE=build/apartment.ppm build/release/kairo
```

For simulation alone, use `KAIRO_HEADLESS=1`. See [validation](#validation) for test commands and [the graphics decision](GRAPHICS_BACKEND.md) for the virtual display path.

## Examples

| KAIRO_DEMO | Scene |
|---|---|
| 0 (default) | Lit rotating cubes on a tiled plane |
| 1 | Indexed colored triangle |
| 2 | Sandbox with procedural spheres, cylinders and cubes |
| 3 | Apartment with furniture groups, wood floors and local lights |
| 4 | 1,000 static and 100 rotating objects, framed for 16:9 |

| Input | Action |
|---|---|
| V, F | Toggle walk mode in the apartment, use nearby sofa or bed / stand up |
| WASD, Q/E, left Shift | Move, lower/raise, move faster |
| Arrow keys or right drag | Rotate camera |
| Wheel | Smooth orbit distance or orthographic scale |
| Tab, O, R | Toggle orbit/free movement, toggle projection, reset scene camera |
| Left click, N | Select an object or group, toggle surface normals |
| B | Point at open floor and move selected apartment furniture there. In the sandbox, place a copy. |
| K, L | Save or reload apartment furniture layout JSON (`KAIRO_LAYOUT` or `build/apartment-layout.json`) |
| Delete | Remove a placed sandbox copy |
| Space, period, minus/equal | Pause, step while paused, halve/double rate |
| Escape or window close | Quit |

Placement snaps to a 25 cm grid. A blocked move leaves the original arrangement intact. Edits last until exit. Free perspective uses view-aligned forward motion and wheel changes focus distance. Interval statistics appear in the title and console.

## Validation

```sh
make official
make MODE=release test
blood test --engine vm --all-reaching
make smoke
make window-test
make probe-sdl3-backend
make bench
KAIRO_HEADLESS=1 KAIRO_ENTITIES=10000 KAIRO_FRAMES=600 build/release/kairo
```

Official runs include the hello probe, check, native tests, build and lint. Smoke tests verify framebuffer pixels and lifecycle errors and save PNGs in build/. Window tests use an isolated Xvfb instance. Set KAIRO_X11_READBACK=1 to use GPU readback on a virtual display without direct GPU presentation. Check the renderer string. Headless simulation skips EGL entirely but links the same native libraries.

## Configuration

Numeric flags use 1 for enabled. KAIRO_WIDTH and KAIRO_HEIGHT default to 960 and 540. KAIRO_FRAMES bounds a run. KAIRO_OFFSCREEN creates an EGL pbuffer. KAIRO_FIXED feeds 1/60 second per frame. KAIRO_CAPTURE overwrites its target with a binary PPM of the final frame before swap. Offscreen, capture and headless runs default to one frame. KAIRO_PICK selects the screen center on frame one. KAIRO_NORMALS starts in normal view. KAIRO_ROOT overrides the data root directory for `shaders/` and `assets/` (disabling working-directory and executable-ancestor fallback). KAIRO_LAYOUT specifies a JSON furniture layout path loaded at startup (if present) and used by K/L in demo 3.

See [architecture](ARCHITECTURE.md), [graphics decision](GRAPHICS_BACKEND.md), [measurements](PERFORMANCE.md), [open issues](KNOWN_ISSUES.md), [roadmap](ROADMAP.md), [development history](DEVELOPMENT_LOG.md), [agent guidance](AGENTS.md) and [Empire](EMPIRE_DESIGN.md).

## Contributing

Bug reports, reproductions and feedback on running Kairo on other Linux systems are welcome. Start with the [contributor guide](CONTRIBUTING.md) and [open issues](https://github.com/DanXSpace/kairo-engine/issues).

## License status

The [packaged art](assets/README.md) is CC0. Kairo is public for review. An open-source license has not been selected yet.
