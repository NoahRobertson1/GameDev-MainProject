# GameDev-MainProject

Single-player first-person survival horror / exploration shooter built with C++20, raylib and CMake. Design details are in [docs/gdd.md](docs/gdd.md); third-party downloads and AI disclosure are listed in [ATTRIBUTION.md](ATTRIBUTION.md).

## Status

**Milestone 1 — Technical Foundation: complete.** The application opens a window, renders a placeholder forest scene and updates it on a fixed simulation step. It includes logging, an action-based input layer, a basic entity system and a free-flying debug camera.

**Milestone 2 — Player and Interaction: complete.** First-person movement (walk, run, crouch) with mouse-look, collision against walls, trees, vehicles and buildings (sliding along walls, stepping over kerbs, no standing up under low ceilings), and interaction: aim at a door or container and press E. The test scene has an enterable farmhouse with a hinged door and a chest inside, and a supply crate by the road. Collision goes through a `WorldQuery` interface so Milestone 3 can add terrain behind it. Proportions are realistic rather than arcade-like: you must be within about arm's length plus a step to use something (1.3 m from the eye for doors, 1.6 m for low containers), the field of view is 60° vertical (~90° horizontal), and the camera moves with the body — head bob tied to each footstep, a slight lean when moving sideways, a dip on landing, and smoothing when stepping up or down. Tuning values and the test-scene layout live in `data/`. To try movement on uneven ground, the test scene has a small hill west of the spawn (~3 m high, up to ~20°), a kerb along the road edge, and stairs (18 cm risers) up to a platform east of the spawn; the hill uses a ground-height function shared by collision and the rendered ground — an early slice of Milestone 3's terrain.

The game starts on a **main menu**; choose *Play Game* to enter the world.

**Asset test (complete):** the test scene uses 200 Poly Haven fir trees (with distance-based levels of detail) on an AmbientCG forest-floor texture, drawn with a lit PBR shader, instancing, sun shadows (4096 px shadow map following the camera, soft-filtered) and height fog. On an RTX 5060 Ti (Release build, 1280x720, `--uncapped`) it runs at about 150 fps with shadows (about 290 fps without), and 135 fps in the worst case: the whole forest in view at full detail with shadows (31.6 M triangles).

## Requirements

* CMake 3.25 or newer
* A C++20 compiler (developed with Visual Studio 2022 / MSVC 14.44 on Windows)
* An internet connection for the first configure, which downloads raylib 6.0 into `build/_deps`

## Building and running

```bat
cmake --preset default
cmake --build --preset debug
build\src\Debug\game.exe
```

Use `--preset release` for an optimised build (`build\src\Release\game.exe`). Opening the folder in Visual Studio also works; `game` is set as the startup project.

Logs are written to `logs/game.log` relative to the working directory, as well as to the console.

Command-line options:

* `--skip-menu` — start directly in the world instead of on the main menu
* `--uncapped` — benchmark mode: no V-Sync or frame cap; frame times are logged every 3 seconds while playing
* `--quit-after-frames N` — exit automatically after N frames (used by the smoke tests)
* `--help` — show usage

## Testing

```text
ctest --preset debug   # unit tests + windowed smoke tests (menu and world)
ctest --preset unit    # unit tests only (no window or GPU needed)
```

## Controls

### Main menu

| Action | Input |
| --- | --- |
| Choose a button | Up / Down arrows, W / S, or the mouse |
| Select | Enter, Space, or left click |
| Quit | Esc |

### In the world

| Action | Input |
| --- | --- |
| Move | W A S D |
| Look | Mouse |
| Run (forwards only) | Hold Left Shift |
| Crouch | Hold Left Ctrl or C |
| Interact (doors, containers) | E |
| Fly camera on / off (debug) | F2 — then W A S D, E / Q up / down, Shift faster |
| Debug overlay | F3 (shown by default in Debug builds) |
| Level of detail: auto / highest / lowest | F4 |
| Shadows on / off | F5 |
| Borderless fullscreen | F11 |
| Back to main menu | Esc |

## Project layout

The source tree follows the module plan in the design document (section 12.3). Only the modules needed so far exist; the rest (combat, AI, audio, save/load, narrative) will be added as their milestones begin.

```text
src/
├── main.cpp           Entry point: argument parsing, logging setup
├── core/              Application / main loop, logging, input
├── world/             Entities, components, World, collision (WorldQuery / CollisionWorld), test scene
├── player/            First-person controller: movement, crouching, look, camera
├── interaction/       Finding what the player is looking at; doors and containers
├── render/            Lit shader, model loading, levels of detail; draws the world (never changes it)
├── ui/                Main menu and in-game HUD (crosshair, prompts, messages)
└── debug/             Fly camera and on-screen diagnostics
data/                  Tuning values and level/world data: plain structs, no behaviour
                       (player, interaction and render tuning, asset manifest, test-scene layout)
assets/                Game-ready models, textures and shaders (committed)
assets_src/            Raw downloaded source assets (git-ignored; see ATTRIBUTION.md)
tests/                 Unit tests (small in-repo test framework)
cmake/                 Compiler settings and dependency downloads
docs/                  Game design document and postmortem
```
