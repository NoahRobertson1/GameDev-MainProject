# GameDev-MainProject

Single-player first-person survival horror / exploration shooter built with C++20, raylib and CMake. Design details are in [docs/gdd.md](docs/gdd.md); third-party downloads are listed in [ATTRIBUTION.md](ATTRIBUTION.md).

## Status

**Milestone 1 — Technical Foundation: complete.** The application opens a window, renders a placeholder forest scene and updates it on a fixed simulation step. It includes logging, an action-based input layer, a basic entity system and a free-flying debug camera.

The game starts on a **main menu**; choose *Play Game* to enter the world.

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

### In the world (debug camera)

| Action | Input |
| --- | --- |
| Move | W A S D |
| Up / down | E or Space / Q or Left Ctrl |
| Move faster | Left Shift |
| Look | Hold right mouse button |
| Debug overlay | F3 (shown by default in Debug builds) |
| Borderless fullscreen | F11 |
| Back to main menu | Esc |

## Project layout

The source tree follows the module plan in the design document (section 12.3). Only the modules needed so far exist; the rest (player, combat, AI, interaction, audio, save/load, narrative) will be added as their milestones begin.

```text
src/
├── main.cpp           Entry point: argument parsing, logging setup
├── core/              Application / main loop, logging, input
├── world/             Entity registry, component storage, World, test scene
├── render/            Draws the world (reads world state, never changes it)
├── ui/                Menus (main menu)
└── debug/             Debug camera and on-screen diagnostics
tests/                 Unit tests (small in-repo test framework)
cmake/                 Compiler settings and dependency downloads
docs/                  Game design document and postmortem
```

### Architecture notes

* **Fixed-step simulation.** `World::Update` always advances by 1/60 s, however fast frames are rendered. Rendering and the debug camera use the real frame time.
* **Game states.** `Application` switches between `GameState::MainMenu` and `GameState::Playing`. The world is built the first time *Play Game* is chosen and is only simulated while playing; Esc returns to the menu and *Play Game* resumes.
* **Entities.** An `EntityID` is a plain `uint32_t` that is never reused, so stale IDs can be detected. An entity has no data of its own: its data lives in per-type `ComponentStore` collections in the `World`, and `World::DestroyEntity` removes all of an entity's components. Hold IDs, not pointers.
* **Entity kinds.** `world/EntityFactory.h` assembles entity kinds from components. So far: *item pickup* (`Transform` + `ItemPickup`, holding an `ItemStack`) and *safe location* (`Transform` + `SafeLocation`). Neither is placed in the world yet; looting and saving arrive in Milestone 5.
* **Input.** Code asks about `InputAction`s (e.g. `MoveForward`), never raw keys, so bindings can change in one place.
* **raylib name clash.** raylib defines a global `Transform`. Project code lives in `namespace game`; avoid `using namespace game;` in files that include raylib.
