# GameDev-MainProject

Single-player first-person survival horror / exploration shooter built with C++20, raylib and CMake. Design details are in [docs/gdd.md](docs/gdd.md); third-party downloads and AI disclosure are listed in [ATTRIBUTION.md](ATTRIBUTION.md).

## Status

**Milestone 1 — Technical Foundation: complete.** The application opens a window, renders a placeholder forest scene and updates it on a fixed simulation step. It includes logging, an action-based input layer, a basic entity system and a free-flying debug camera.

**Milestone 2 — Player and Interaction: complete.** First-person movement (walk, run, crouch) with mouse-look, collision against walls, trees, vehicles and buildings (sliding along walls, stepping over kerbs, no standing up under low ceilings), and interaction: aim at a door or container and press E. The test scene has an enterable farmhouse with a hinged door and a chest inside, and a supply crate by the road. Collision goes through a `WorldQuery` interface so Milestone 3 can add terrain behind it. Proportions are realistic rather than arcade-like: you must be within about arm's length plus a step to use something (1.3 m from the eye for doors, 1.6 m for low containers), the field of view is 60° vertical (~90° horizontal), and the camera moves with the body — head bob tied to each footstep, a slight lean when moving sideways, a dip on landing, and smoothing when stepping up or down. Tuning values live in `data/`. The hand-built test scene used for this milestone (with a test hill, kerb and stairs) was replaced by the data-driven sample region in Milestone 3.

**Milestone 3 — World Foundation: complete.** The world is now built from data files instead of code: a 640 × 640 m sample region (500 × 500 m of it playable) with heightmap terrain (rolling hills, a rocky ridgeline, two wetlands with standing water, a dirt road), four ground materials blended by a splatmap, a farmstead location, and about 20,000 scattered trees, saplings, rocks, fallen logs, stumps and ferns placed from a fixed seed. Everything solid has collision, kept in a spatial grid so queries stay fast. Rendering draws only what is in view (frustum culling) out to 400 m, with distant trees drawn as impostors (baked pictures on flat cards). On an RTX 5060 Ti (Release, 1280x720, `--uncapped`) it runs at about 210–300 fps at ground level depending on the view; loading the region takes about 4 s. Grass grows over the ground near the player (short, tall, dry and flowering tufts, swaying in the wind), and a low ground mist collects in valleys and over the wetlands. The forest mixes firs, tall pines, young firs and saplings. See [data/README.md](data/README.md) for the data files and the terrain tool, and [tools/asset_pipeline/README.md](tools/asset_pipeline/README.md) for the asset pipeline that downloads and prepares every third-party asset. The farmstead is the region's handcrafted location. Its farmhouse is an abandoned house modelled in code (`tools/asset_pipeline/blender/build_farmhouse.py`): weathered siding, a rusty corrugated roof, a stone foundation, boarded-up windows, a porch and a plank door. Around it are a chest and a supply crate whose lids open, a car left under a tarp, and some clutter in the yard.

**Milestone 4 — Combat: complete.** The player carries a Karabiner 98k bolt-action rifle (modelled in code part by part from the real rifle's dimensions, with textures baked in Blender: worn blued steel, a polished bolt, oiled walnut; `tools/asset_pipeline/blender/build_rifle.py`), held in first person with its own lighting and shadows. Shoot with the left mouse button and raise the sights with the right: the front post lines up in the rear notch, the view narrows slightly, and the sights drift with breathing. After every shot the bolt is worked by hand, flipping the spent 7.92×57 mm case out of the port: it tumbles off to the right, bounces (more on rock and wood than on grass or mud), is heard on whatever it lands on, and stays lying where it stops (the last 40 are kept), and **R** loads rounds into the magazine one at a time (firing stops the loading after the current round). Five in the magazine plus one in the chamber, 15 spare rounds, shown at the bottom right. Bullets are simulated in flight at 760 m/s, slowing and dropping with distance, and strike terrain, trees, rocks, buildings and vehicles with dust, splinters or sparks, a hole, and a sound matching the material. Damage goes through hitboxes (a head hit counts 2.5 times). A practice range 20 m from the spawn point has a shooting bench and three straw training dummies at 10, 25 and 50 m: two body hits or one head hit knock one down, and it stands back up after 8 seconds.

Bullets strike what is drawn: rocks, trees (trunks and branches, not needles), logs, stumps and the car are tested against the models' own triangles, while the player still collides with their simple shapes.

The game now has **sound**: the rifle (layered recordings that change with distance: the crack, weight and boom up close, the echo off open ground at tens of metres, a dull report far away, arriving after the time sound takes to travel; the forest goes quiet for a moment after your own shot), bullet impacts by material, footsteps by surface (forest floor, grass, mud, rock, wood) and speed, doors, container lids, and a forest around you: quiet birdsong, and now and then a gust of wind through the pines. Sounds are placed left and right and fade with distance. Everything loud (shots, impacts, footsteps, doors) is also recorded as a *noise* with how far it carries, ready for the enemies' hearing in Milestone 5. The sounds come from Sonniss's free GDC game audio bundles and Kenney's CC0 impact sounds (see [ATTRIBUTION.md](ATTRIBUTION.md)); the asset pipeline downloads only the recordings needed and cuts them into clips with ffmpeg.

The game starts on a **main menu**; choose *Play Game* to enter the world.

**Asset test (complete, before Milestone 2):** the test scene used 200 Poly Haven fir trees (with distance-based levels of detail) on an AmbientCG forest-floor texture, drawn with a lit PBR shader, instancing, sun shadows (4096 px shadow map following the camera, soft-filtered) and height fog. On an RTX 5060 Ti (Release build, 1280x720, `--uncapped`) it ran at about 150 fps with shadows (about 290 fps without), and 135 fps in the worst case: the whole forest in view at full detail with shadows (31.6 M triangles).

## Requirements

* CMake 3.25 or newer. Configure and build with the same CMake: if a build fails with "CMake … or higher is required", Visual Studio's bundled CMake tried to reconfigure, and running `cmake --preset default` again fixes it
* A C++20 compiler (developed with Visual Studio 2022 / MSVC 14.44 on Windows)
* An internet connection for the first configure, which downloads raylib 6.0 and nlohmann/json into `build/_deps`
* Only to rebuild assets: Python 3, Blender 4.2 or newer (models) and ffmpeg (sounds) (see [tools/asset_pipeline/README.md](tools/asset_pipeline/README.md))

## Building and running

```bat
cmake --preset default
cmake --build --preset debug
build\src\Debug\game.exe
```

Use `--preset release` for an optimised build (`build\src\Release\game.exe`). Opening the folder in Visual Studio also works; `game` is set as the startup project.

The build also produces `region_tool`, which generates a region's terrain images from its data file (see [data/README.md](data/README.md)):

```bat
build\tools\Release\region_tool.exe regions/sample_region/region.json
```

Logs are written to `logs/game.log` relative to the working directory, as well as to the console.

Command-line options:

* `--skip-menu` — start directly in the world instead of on the main menu
* `--uncapped` — benchmark mode: no V-Sync or frame cap; frame times are logged every 3 seconds while playing
* `--quit-after-frames N` — exit automatically after N frames (used by the smoke tests)
* `--region FILE` — the region to play, relative to `data/` (default `regions/sample_region/region.json`)
* `--view X,Y,Z,YAW,PITCH` — development: start with the fly camera at this spot (degrees; yaw 0 looks north, −Z), e.g. to compare performance from the same place
* `--screenshot FILE` — development: with `--quit-after-frames`, save the last frame as a PNG in the working directory
* `--player X,Z,YAW,PITCH` — development: start the player at this spot (degrees) instead of the spawn point, e.g. `--player 3.9,50,-92,-1` behind the practice range's bench
* `--aim`, `--fire-at F1,F2,...`, `--reload-at F1,F2,...` — development: keep the sights raised, and fire or reload on those frames, to check the rifle in a recorded run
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
| Fire | Left mouse button |
| Aim down the sights | Hold right mouse button |
| Reload (one round at a time) | R |
| Fly camera on / off (debug) | F2 — then W A S D, E / Q up / down, Shift faster |
| Debug overlay | F3 (shown by default in Debug builds) |
| Level of detail: auto / highest / lowest | F4 |
| Shadows on / off | F5 |
| Borderless fullscreen | F11 |
| Back to main menu | Esc |

## Project layout

The source tree follows the module plan in the design document (section 12.3). Only the modules needed so far exist; the rest (AI, save/load, narrative) will be added as their milestones begin.

```text
src/
├── main.cpp           Entry point: argument parsing, logging setup
├── core/              Application / main loop, logging, input
├── world/             Entities, components, World, collision, terrain, region loading, scattering
├── player/            First-person controller: movement, crouching, look, camera, footsteps
├── interaction/       Finding what the player is looking at; doors and containers
├── combat/            Firearms (bolt, loading, recoil, spread), bullets in flight, damage, practice targets
├── audio/             Sound definitions, distance and stereo placement, playback and ambience
├── render/            Shaders, models, terrain, impostors, culling, impact effects, the rifle in first
│                      person; draws the world (never changes it)
├── ui/                Main menu and in-game HUD (crosshair, prompts, ammunition, messages)
└── debug/             Fly camera and on-screen diagnostics
data/                  Game data, no behaviour: tuning structs, the asset catalogue, regions
                       (terrain images, roads, wetlands, scatter rules), locations, weapons and
                       sounds (JSON)
assets/                Game-ready models, textures, sounds and shaders (committed)
assets_src/            Raw downloaded source assets (git-ignored; see ATTRIBUTION.md)
tools/                 region_tool (terrain generator) and the asset pipeline (Python + Blender)
tests/                 Unit tests (small in-repo test framework)
cmake/                 Compiler settings and dependency downloads
docs/                  Game design document and postmortem
```
