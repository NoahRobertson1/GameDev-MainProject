# GameDev-MainProject

Single-player first-person survival horror / exploration shooter built with C++20, raylib and CMake. Design details are in [docs/gdd.md](docs/gdd.md); third-party downloads and AI disclosure are listed in [ATTRIBUTION.md](ATTRIBUTION.md).

## Status

**Milestone 1 — Technical Foundation: complete.** The application opens a window, renders a placeholder forest scene and updates it on a fixed simulation step. It includes logging, an action-based input layer, a basic entity system and a free-flying debug camera.

**Milestone 2 — Player and Interaction: complete.** First-person movement (walk, run, crouch) with mouse-look, collision against walls, trees, vehicles and buildings (sliding along walls, stepping over kerbs, no standing up under low ceilings), and interaction: aim at a door or container and press E. The test scene has an enterable farmhouse with a hinged door and a chest inside, and a supply crate by the road. Collision goes through a `WorldQuery` interface so Milestone 3 can add terrain behind it. Proportions are realistic rather than arcade-like: you must be within about arm's length plus a step to use something (1.3 m from the eye for doors, 1.6 m for low containers), the field of view is 60° vertical (~90° horizontal), and the camera moves with the body — head bob tied to each footstep, a slight lean when moving sideways, a dip on landing, and smoothing when stepping up or down. Tuning values live in `data/`. The hand-built test scene used for this milestone (with a test hill, kerb and stairs) was replaced by the data-driven sample region in Milestone 3.

**Milestone 3 — World Foundation: complete.** The world is now built from data files instead of code: a 640 × 640 m sample region (500 × 500 m of it playable) with heightmap terrain (rolling hills, a rocky ridgeline, two wetlands with standing water, a dirt road), four ground materials blended by a splatmap, a farmstead location, and about 20,000 scattered trees, saplings, rocks, fallen logs, stumps and ferns placed from a fixed seed. Everything solid has collision, kept in a spatial grid so queries stay fast. Rendering draws only what is in view (frustum culling) out to 400 m, with distant trees drawn as impostors (baked pictures on flat cards). On an RTX 5060 Ti (Release, 1280x720, `--uncapped`) it runs at about 210–300 fps at ground level depending on the view; loading the region takes about 4 s. Grass grows over the ground near the player (short, tall, dry and flowering tufts, swaying in the wind), and a low ground mist collects in valleys and over the wetlands. The forest mixes firs, tall pines, young firs and saplings. See [data/README.md](data/README.md) for the data files and the terrain tool, and [tools/asset_pipeline/README.md](tools/asset_pipeline/README.md) for the asset pipeline that downloads and prepares every third-party asset. The farmstead is the region's handcrafted location. Its farmhouse is an abandoned house modelled in code (`tools/asset_pipeline/blender/build_farmhouse.py`): weathered siding, a rusty corrugated roof, a stone foundation, boarded-up windows, a porch and a plank door. Around it are a chest and a supply crate whose lids open, a car left under a tarp, and some clutter in the yard.

**Milestone 4 — Combat: complete.** The player carries a Karabiner 98k bolt-action rifle (modelled in code part by part from the real rifle's dimensions, with textures baked in Blender: worn blued steel, a polished bolt, oiled walnut; `tools/asset_pipeline/blender/build_rifle.py`), held in first person with its own lighting and shadows. Shoot with the left mouse button and raise the sights with the right: the front post lines up in the rear notch, the view narrows slightly, and the sights drift with breathing. After every shot the bolt is worked by hand, flipping the spent 7.92×57 mm case out of the port: it tumbles off to the right, bounces (more on rock and wood than on grass or mud), is heard on whatever it lands on, and stays lying where it stops (the last 40 are kept), and **R** loads rounds into the magazine one at a time (firing stops the loading after the current round). Five in the magazine plus one in the chamber, 15 spare rounds, shown at the bottom right. Bullets are simulated in flight at 760 m/s, slowing and dropping with distance, and strike terrain, trees, rocks, buildings and vehicles with dust, splinters or sparks, a hole, and a sound matching the material. Damage goes through hitboxes (a head hit counts 2.5 times). A practice range 20 m from the spawn point has a shooting bench and three straw training dummies at 10, 25 and 50 m: two body hits or one head hit knock one down, and it stands back up after 8 seconds.

**Milestone 5 — Enemies and the player's body: complete.** Animated characters: people are drawn skinned on the GPU, lit and casting shadows like everything else, and animated by blending clips by speed (standing, walking, running, sprinting, crouched or crouch-walking), with each walking clip's speed measured from its own feet so steps keep pace with the ground; one-off clips (hit reactions, a death) play over the top. The people are made with MakeHuman (CC0 and CC BY assets): three scavengers in the gear of people who have been surviving out here (a militia man in a tactical vest and camo cap, a younger one in a dark hooded jacket and knitted hat, an older militia man in a worn vest), and your own body, all on MakeHuman's game skeleton with animations from Quaternius' CC0 Universal Animation Library moved onto it, and Mixamo motion capture for carrying a rifle; a few stand, crouch and walk round circles beside the practice range, rifles in hand (the rifle goes where the animation's hands carry it, and the hands are then put exactly on its grips). Seen from outside, you run carrying the rifle the same way. **You now have a body** (true first person, Tarkov-style): look down and you see your chest, legs and feet; your hands hold the rifle (placed on the grip and fore-end by inverse kinematics, fingers wrapped round it), and the right hand goes to the bolt knob to work it and to the magazine to load. While you hold the rifle your upper body stays steady as your legs walk, so your hands stay on it; running, you carry it low across your body (it can't be fired until it is back up). Your legs walk the way you move, turning towards it when you strafe and stepping backwards when you back off, while your upper body faces where you look and bends with it; standing still, your feet step round once you turn far enough. Your body casts a shadow, rifle and all, and the fly camera (F2) shows it from outside. **Body-part health** (Tarkov-style): people's health is kept in seven parts (head 35, thorax 85, stomach 70, each arm 60, each leg 65). Bullets hit capsules round each person's bones as they are posed, so a shot lands in the part it really passes through. Losing the head or thorax kills; a destroyed limb or stomach still takes damage, which spreads to the rest of the body. Wounds may bleed (light bleeds stop after a while, heavy ones do not until medical supplies arrive) or break a limb; a broken or destroyed leg makes you limp (a quick step on the bad leg, a long one on the good, leaning over the bad one as it takes the weight; you feel it as the view sways) and stops you running, and a hurt arm makes the aim waver and the bolt slower. Falls of more than 3 m hurt the legs. The HUD shows a figure of your body when you are hurt (or hold H), coloured by each part's health, with bleeds and fractures listed. When you die your body goes limp (a ragdoll: your joints fall under gravity, held together like a skeleton and pushed by the bullet that killed you, so a shot from the front puts you on your back), the view falls with your head, and the death screen tells you what killed you and lets you start again. The mannequins by the practice range flinch when shot, limp on a hurt leg and crumple the same way when killed, and get back up 10 s later. **Navigation**: people find their own way. A grid of 0.4 m cells over the playable area (built from the terrain and every solid shape when the region loads, in about a tenth of a second) knows where a person fits, where they stand (on the ground or a floor), which steps they can climb and where the slopes are too steep; paths are searched on it (A*, keeping a little away from walls) and straightened. Characters follow them with the same collision as you, keep out of each other's way, open doors in their way and wait for them to swing open, and look for another way if they get stuck. The practice range's characters now patrol: one walks to the farmhouse, up the porch, in through the door and back out, one creeps round crouched, and one runs a loop through the trees. Press F8 to send them all to where you are looking (Shift+F8 to make them run; any crouching stand up) and F9 to see the grid and their paths. **Perception**: the scavengers notice you gradually. They see within a field of view (sharper in the middle, slower at the edges), through gaps but not trees, rocks or walls (rays to your head, chest, hips and knees decide how much of you shows); awareness builds faster the closer you are, the more of you shows and the faster you move, slower when you crouch or stand still, and fog slows it further off. They hear your footsteps (a run carries much further than a crouch) and doors, which make them suspicious, and a gunshot, a bullet striking near them or being hit alerts them at once, with a rough idea of where you are. Alerted, they remember for 45 s after they last saw or heard you. Press F10 to see what each has noticed. **Scavengers fight**: four live in the region, two round the farmhouse (one keeping watch round the house, one wandering the yard) and two at a camp in the forest to the north-east, each with a Kar98k, a pocketful of rounds and the same body-part health as you. Calm, they patrol or wander round where they live; suspicious, they walk over to look and look round. Once they see you they stop, raise the rifle and aim, their aim settling over a second or two (so the first shot is the least accurate), fire and work the bolt; they lead you when you move, though not always enough, so keeping on the move (running especially) makes you harder to hit. They keep shooting for as long as you do not shoot back (with nowhere to hide, they fight on where they stand). Once you shoot at them, after a couple of their shots, when hit, or when they lose sight of you, they run to cover: somewhere close that hides them crouched from where they think you are (a wall, a boulder, the car, the corner of the house), not towards you and not right next to you. There they crouch, reload, and stand up to look and shoot, already aimed at where they last saw you, or step out round the corner when what they hide behind is too tall to see over, then get back down; after a few looks, or once you have seen them hiding, they move to other cover. They fight together: one that can see you calls out where you are to the others within 50 m, and those further off hear its shots and come that way. If they lose you for a while they run to where they last saw or heard you and look round about, and when they have heard nothing for long enough they go back to their patrol. Badly hurt, they fall back to cover further off and stop looking out. Killed, they drop their rifle. A shot carries a long way: firing at the practice range brings the farmhouse scavengers looking. Their numbers (aim, reaction, cover, peeks, search) are in `data/enemies.json`; run with `--peaceful` to keep them from noticing you. The characters by the practice range are still harmless test fixtures. **You hear them**: their footsteps as their feet come down (on whatever is underfoot, louder running, barely heard crouched), their rifle's bolt and reloading, a cry when hit and a last one when killed (four different men's voices, so neighbours sound different; a shot through the head is silent), the thud of a body hitting the ground (yours too) and the clatter of a dropped rifle. They are ready to shout what they are doing (spotting you, reloading, moving, searching, giving up) once those lines are recorded (`voice` in `data/enemies.json`). The death screen's "start again" only puts you back at the spawn point: the scavengers stay as they were (the dead stay dead) until you restart the game. On an RTX 5060 Ti (Release, 1280x720, `--uncapped`) a fight at the farmhouse runs at about 210–250 fps; all the scavengers' thinking (sight, hearing, cover, paths) takes about 0.03 ms per simulation step.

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
* `--move F,R`, `--run`, `--crouch`, `--turn DEGREES` — development: hold the movement keys (forward and right, -1 to 1), run or crouch, and keep turning (degrees per second, positive left), to check the player's body
* `--follow` — development: the `--view` camera keeps its place relative to the player as they move (scripted runs work with it too), e.g. `--player 2,22,0,0 --move 0,1 --follow --view 2.2,8.6,19.4,180,-8` to watch the body strafe; `--view` heights are above sea level, not the ground
* `--hurt PART:DAMAGE[:light|heavy|fracture],...` — development: start wounded, e.g. `--hurt leftLeg:40:heavy,rightArm:10:fracture` (parts: `head`, `thorax`, `stomach`, `leftArm`, `rightArm`, `leftLeg`, `rightLeg`); `--hurt head:40` shows the death screen
* `--hurt-at FRAME` — development: give the `--hurt` wounds on that frame instead of at the start, e.g. to watch the body fall
* `--fixed-frames`, `--screenshot-frames F1,F2,...` — development: make every frame one simulation step (1/60 s) and, with `--screenshot FILE`, also save those frames (as `FILE_F1.png`, ...), to record something moving at even steps in one run, e.g. `--fixed-frames --hurt head:40 --hurt-at 60 --screenshot build/shots/fall.png --screenshot-frames 60,70,80,90 --quit-after-frames 100`
* `--watch N,ANGLE,DISTANCE` — development: the fly camera follows the Nth character (not counting the player), from ANGLE degrees round from its front (positive to its left) and DISTANCE metres away, e.g. `--watch 6,90,3` to see the practice range's runner from its left (0 and 1 are the farmhouse scavengers)
* `--peaceful` — development: the scavengers never notice you (they patrol and wander, but do not fight)
* `--perception` — development: show over each scavenger how aware of you it is (grey, amber suspicious, red alerted) and how much of you it sees, its field of view on the ground, and where it thinks you are, as F10 does
* `--nav` — development: show the navigation grid near the camera (red: no room for a person; blue: a doorway) and every character's path, as F9 does
* `--hit-zones` — development: draw the capsules bullets hit on each person, coloured by body part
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
| Show your body's health | Hold H (it shows by itself while you are hurt) |
| Start again (on the death screen) | Enter |
| Fly camera on / off (debug) | F2 — then W A S D, E / Q up / down, Shift faster |
| Debug overlay | F3 (shown by default in Debug builds) |
| Level of detail: auto / highest / lowest | F4 |
| Shadows on / off | F5 |
| Wound yourself somewhere random (debug) | F7 |
| Send the characters to where you look (debug) | F8 (Shift+F8: running) |
| Show the navigation grid and paths (debug) | F9 |
| Show what the scavengers have noticed (debug) | F10 |
| Borderless fullscreen | F11 |
| Back to main menu | Esc |

## Project layout

The source tree follows the module plan in the design document (section 12.3). Only the modules needed so far exist; the rest (save/load, narrative) will be added as their milestones begin.

```text
src/
├── main.cpp           Entry point: argument parsing, logging setup
├── core/              Application / main loop, logging, input
├── world/             Entities, components, World, collision, terrain, region loading, scattering
├── player/            First-person controller: movement, crouching, look, camera, footsteps; the player's own body
├── interaction/       Finding what the player is looking at; doors and containers
├── ai/                The scavengers: what they notice (sight, hearing, memory), what they do about it (patrol, fight, cover, search)
│                      and what they sound like (footsteps, cries, call-outs), read from data/enemies.json
├── navigation/        The walkable grid, path finding, and characters following paths (doors, patrols)
├── combat/            Firearms (bolt, loading, recoil, spread), bullets in flight, damage, practice targets
├── health/            Body-part health: wounds, spreading damage, bleeding, fractures, falls, what injuries do
├── animation/         Skeletons and clips read from glTF, blending, walking in step, character poses, arm IK and holding a rifle,
│                      hit zones round the bones, ragdolls
├── audio/             Sound definitions, distance and stereo placement, playback and ambience
├── render/            Shaders, models, terrain, impostors, culling, impact effects, the rifle in first
│                      person; draws the world (never changes it)
├── ui/                Main menu and in-game HUD (crosshair, prompts, ammunition, body health, messages, death screen)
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
