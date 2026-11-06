# GameDev-MainProject

Single-player first-person survival horror / exploration shooter built with C++20, raylib and CMake. Design details are in [docs/gdd.md](docs/gdd.md); third-party downloads and AI disclosure are listed in [ATTRIBUTION.md](ATTRIBUTION.md).

## Status

**Milestone 1 — Technical Foundation: complete.** The application opens a window, renders a placeholder forest scene and updates it on a fixed simulation step. It includes logging, an action-based input layer, a basic entity system and a free-flying debug camera.

**Milestone 2 — Player and Interaction: complete.** First-person movement (walk, run, crouch) with mouse-look, collision against walls, trees, vehicles and buildings (sliding along walls, stepping over kerbs, no standing up under low ceilings), and interaction: aim at a door or container and press E. The test scene has an enterable farmhouse with a hinged door and a chest inside, and a supply crate by the road. Collision goes through a `WorldQuery` interface so Milestone 3 can add terrain behind it. Proportions are realistic rather than arcade-like: you must be within about arm's length plus a step to use something (1.3 m from the eye for doors, 1.6 m for low containers), the field of view is 60° vertical (~90° horizontal), and the camera moves with the body — head bob tied to each footstep, a slight lean when moving sideways, a dip on landing, and smoothing when stepping up or down. Tuning values live in `data/`. The hand-built test scene used for this milestone (with a test hill, kerb and stairs) was replaced by the data-driven sample region in Milestone 3.

**Milestone 3 — World Foundation: complete.** The world is now built from data files instead of code: a 640 × 640 m sample region (500 × 500 m of it playable) with heightmap terrain (rolling hills, a rocky ridgeline, two wetlands with standing water, a dirt road), four ground materials blended by a splatmap, a farmstead location, and about 20,000 scattered trees, saplings, rocks, fallen logs, stumps and ferns placed from a fixed seed. Everything solid has collision, kept in a spatial grid so queries stay fast. Rendering draws only what is in view (frustum culling) out to 400 m, with distant trees drawn as impostors (baked pictures on flat cards). On an RTX 5060 Ti (Release, 1280x720, `--uncapped`) it runs at about 210–300 fps at ground level depending on the view; loading the region takes about 4 s. Grass grows over the ground near the player (short, tall, dry and flowering tufts, swaying in the wind), and a low ground mist collects in valleys and over the wetlands. The forest mixes firs, tall pines, young firs and saplings. See [data/README.md](data/README.md) for the data files and the terrain tool, and [tools/asset_pipeline/README.md](tools/asset_pipeline/README.md) for the asset pipeline that downloads and prepares every third-party asset. The farmstead is the region's handcrafted location. Its farmhouse is an abandoned house modelled in code (`tools/asset_pipeline/blender/build_farmhouse.py`): weathered siding, a rusty corrugated roof, a stone foundation, boarded-up windows, a porch and a plank door. Around it are a chest and a supply crate whose lids open, a car left under a tarp, and some clutter in the yard.

**Milestone 4 — Combat: complete.** The player carries a Karabiner 98k bolt-action rifle (modelled in code part by part from the real rifle's dimensions, with textures baked in Blender: worn blued steel, a polished bolt, oiled walnut; `tools/asset_pipeline/blender/build_rifle.py`), held in first person with its own lighting and shadows. Shoot with the left mouse button and raise the sights with the right: the front post lines up in the rear notch, the view narrows slightly, and the sights drift with breathing. After every shot the bolt is worked by hand, flipping the spent 7.92×57 mm case out of the port: it tumbles off to the right, bounces (more on rock and wood than on grass or mud), is heard on whatever it lands on, and stays lying where it stops (the last 40 are kept), and **R** loads rounds into the magazine one at a time (firing stops the loading after the current round). Five in the magazine plus one in the chamber, 15 spare rounds, shown at the bottom right. Bullets are simulated in flight at 760 m/s, slowing and dropping with distance, and strike terrain, trees, rocks, buildings and vehicles with dust, splinters or sparks, a hole, and a sound matching the material. Damage goes through hitboxes (a head hit counts 2.5 times). A practice range 20 m from the spawn point has a shooting bench and three straw training dummies at 10, 25 and 50 m: two body hits or one head hit knock one down, and it stands back up after 8 seconds.

**Milestone 5 — Enemies and the player's body: complete.** Animated characters: people are drawn skinned on the GPU, lit and casting shadows like everything else, and animated by blending clips by speed (standing, walking, running, sprinting, crouched or crouch-walking), with each walking clip's speed measured from its own feet so steps keep pace with the ground; one-off clips (hit reactions, a death) play over the top. The people are made with MakeHuman (CC0 and CC BY assets): three scavengers in the gear of people who have been surviving out here (a militia man in a tactical vest and camo cap, a younger one in a dark hooded jacket and knitted hat, an older militia man in a worn vest), and your own body, all on MakeHuman's game skeleton with animations from Quaternius' CC0 Universal Animation Library moved onto it, and Mixamo motion capture for carrying a rifle; a few stand, crouch and walk round circles beside the practice range, rifles in hand (the rifle goes where the animation's hands carry it, and the hands are then put exactly on its grips). Seen from outside, you run carrying the rifle the same way. **You now have a body** (true first person, Tarkov-style): look down and you see your chest, legs and feet; your hands hold the rifle (placed on the grip and fore-end by inverse kinematics, fingers wrapped round it), and the right hand goes to the bolt knob to work it and to the magazine to load. While you hold the rifle your upper body stays steady as your legs walk, so your hands stay on it; running, you carry it low across your body (it can't be fired until it is back up). Your legs walk the way you move, turning towards it when you strafe and stepping backwards when you back off, while your upper body faces where you look and bends with it; standing still, your feet step round once you turn far enough. Your body casts a shadow, rifle and all, and the fly camera (F2) shows it from outside. **Body-part health** (Tarkov-style): people's health is kept in seven parts (head 35, thorax 85, stomach 70, each arm 60, each leg 65). Bullets hit capsules round each person's bones as they are posed, so a shot lands in the part it really passes through. Losing the head or thorax kills; a destroyed limb or stomach still takes damage, which spreads to the rest of the body. Wounds may bleed (light bleeds stop after a while, heavy ones do not until medical supplies arrive) or break a limb; a broken or destroyed leg makes you limp (a quick step on the bad leg, a long one on the good, leaning over the bad one as it takes the weight; you feel it as the view sways) and stops you running, and a hurt arm makes the aim waver and the bolt slower. Falls of more than 3 m hurt the legs. The HUD shows a figure of your body when you are hurt (or hold H), coloured by each part's health, with bleeds and fractures listed. When you die your body goes limp (a ragdoll: your joints fall under gravity, held together like a skeleton and pushed by the bullet that killed you, so a shot from the front puts you on your back), the view falls with your head, and the death screen tells you what killed you and lets you start again. The mannequins by the practice range flinch when shot, limp on a hurt leg and crumple the same way when killed, and get back up 10 s later. **Navigation**: people find their own way. A grid of 0.4 m cells over the playable area (built from the terrain and every solid shape when the region loads, in about a tenth of a second) knows where a person fits, where they stand (on the ground or a floor), which steps they can climb and where the slopes are too steep; paths are searched on it (A*, keeping a little away from walls) and straightened. Characters follow them with the same collision as you, keep out of each other's way, open doors in their way and wait for them to swing open, and look for another way if they get stuck. The practice range's characters now patrol: one walks to the farmhouse, up the porch, in through the door and back out, one creeps round crouched, and one runs a loop through the trees. Press F8 to send them all to where you are looking (Shift+F8 to make them run; any crouching stand up) and F9 to see the grid and their paths. **Perception**: the scavengers notice you gradually. They see within a field of view (sharper in the middle, slower at the edges), through gaps but not trees, rocks or walls (rays to your head, chest, hips and knees decide how much of you shows); awareness builds faster the closer you are, the more of you shows and the faster you move, slower when you crouch or stand still, and fog slows it further off. They hear your footsteps (a run carries much further than a crouch) and doors, which make them suspicious, and a gunshot, a bullet striking near them or being hit alerts them at once, with a rough idea of where you are. Alerted, they remember for 45 s after they last saw or heard you. Press F10 to see what each has noticed. **Scavengers fight**: four live in the region, two round the farmhouse (one keeping watch round the house, one wandering the yard) and two at a camp in the forest to the north-east, each with a Kar98k, a pocketful of rounds and the same body-part health as you. Calm, they patrol or wander round where they live; suspicious, they walk over to look and look round. Once they see you they stop, raise the rifle and aim, their aim settling over a second or two (so the first shot is the least accurate), fire and work the bolt; they lead you when you move, though not always enough, so keeping on the move (running especially) makes you harder to hit. They keep shooting for as long as you do not shoot back (with nowhere to hide, they fight on where they stand). Once you shoot at them, after a couple of their shots, when hit, or when they lose sight of you, they run to cover: somewhere close that hides them crouched from where they think you are (a wall, a boulder, the car, the corner of the house), not towards you and not right next to you. There they crouch, reload, and stand up to look and shoot, already aimed at where they last saw you, or step out round the corner when what they hide behind is too tall to see over, then get back down; after a few looks, or once you have seen them hiding, they move to other cover. They fight together: one that can see you calls out where you are to the others within 50 m, and those further off hear its shots and come that way. If they lose you for a while they run to where they last saw or heard you and look round about, and when they have heard nothing for long enough they go back to their patrol. Badly hurt, they fall back to cover further off and stop looking out. Killed, they drop their rifle. A shot carries a long way: firing at the practice range brings the farmhouse scavengers looking. Their numbers (aim, reaction, cover, peeks, search) are in `data/enemies.json`; press F6 (or run with `--peaceful`) to have them ignore you while you look around. The characters by the practice range are still harmless test fixtures. **You hear them**: their footsteps as their feet come down (on whatever is underfoot, louder running, barely heard crouched), their rifle's bolt and reloading, a cry when hit and a last one when killed (four different men's voices, so neighbours sound different; a shot through the head is silent), the thud of a body hitting the ground (yours too) and the clatter of a dropped rifle. They are ready to shout what they are doing (spotting you, reloading, moving, searching, giving up) once those lines are recorded (`voice` in `data/enemies.json`). (Since Milestone 6, dying takes you back to your save, or starts the whole region over.) On an RTX 5060 Ti (Release, 1280x720, `--uncapped`) a fight at the farmhouse runs at about 210–250 fps; all the scavengers' thinking (sight, hearing, cover, paths) takes about 0.03 ms per simulation step.

**Milestone 6 — Inventory and Persistence: complete.** **Items** (`data/items.json`): 7.92 mm rounds, the Karabiner 98k, bandages (stop a light bleed), splints (set a fracture), a medical kit (stops all bleeding and heals), canned fish and beans, a water jug and a thermos of tea, and notes to read; each lies in the world as its own model (Poly Haven CC0, the splint built in code). The farmhouse and the forest camp have things lying about and in their chests. **The inventory**: you carry 10 slots, each holding one stack (up to 30 rounds, 4 bandages, one medical kit...), and the rifle in your hands besides. Look at something lying on the ground and press E to take it: stacks are topped up first, then empty slots used, and whatever does not fit stays where it was. Your spare rounds are the rounds you carry: reloading takes them from the inventory. A dead scavenger's rifle lies beside them with the rounds still in it; taking it puts it in your hands and leaves yours in its place. **The inventory screen** (Tab or I), over the darkened world: on the left the rifle in your hands (and a place for a second weapon, not carried yet) and what you have chosen; in the middle your body, each part coloured by its health with bleeds and fractures listed (point at a part for its health); on the right your ten slots, each with a picture of what is in it (drawn from the item's own model when the region loads) and how many. Click one to read what it is; the small ? button in the corner shows what to do. Drag a stack onto another slot to move it (onto more of the same, it tops that stack up), or out into the clear to drop it; Drop lays it on the ground in front of you, and Put down lays your rifle there too (pick it up again with E; with empty hands you just walk). Notes can be read. **Searching** (E): a chest or crate opens and what is in it shows beside your inventory, in a fourth column; a dead scavenger is searched as he lies (look at the body). Drag things between your slots and theirs, or double-click to move a stack straight across; walking away or closing the screen stops searching (a lid shuts). Each scavenger carries his spare rounds (his reloads take them from his inventory, as yours do) and, by chance, a bandage or two, a tin or a splint (`carried` in `data/enemies.json`). **Using things**: choose a bandage, splint, medical kit, food or drink and press Use (Eat, Drink), or drag it onto your body (medical supplies onto the part to treat). A bandage stops a light bleed (not a heavy one), a splint sets a broken limb, and the medical kit stops every bleed and gives back 120 health, spread over the hurt parts (the one it is put on first; a destroyed part stays destroyed). Without a part chosen, it goes where it is needed most. Using takes time (3 to 10 s, longer with an injured arm): a bar fills under the view and on the slot, your rifle is lowered and you walk slowly; running or going for the rifle (fire, aim, reload) stops it, with nothing used up. If something can't help, you are told why ("Nothing is bleeding."). **Hunger and thirst** (modest): energy and water (shown under your health in the inventory) run down slowly, a full stomach lasting about two hours of walking about and water about an hour and a half, twice as fast running. At 20 or below you are hungry (slower hands) or thirsty (shakier aim), listed with your body's conditions; at nothing you can't run and slowly waste away. You start at 80 energy and 70 water. The numbers are in `needs` in `data/health.json`. **Saving** (only at a safe location): a hunter's hut stands in the trees just behind where you start (a plank shed, its door long gone, built in code like the farmhouse); look at the cot inside and press E to rest, which saves the game ("Saved."). You can't rest while the scavengers are hunting you (alerted, or out looking into something, fighting, hiding or searching). The save is a snapshot of everything that can change: you (where you stand, your body, energy and water, what you carry and the rounds in your rifle), every scavenger and character (where they are, their health, what they carry, the dead lying as they fell), every door and container, and everything lying about (what the region placed and what has been dropped since). It is laid over the world as it was built, so loading it puts the world back exactly, with nothing kept from after the save; things are named by stable IDs (`farmhouse/container1`, or an `id` the location gives) and items by their keys, never by entity numbers. It goes to `saves/save.json` (JSON, written to a temporary file and moved over the old save, so a crash never leaves a broken one). **Dying** takes you back to the save: the death screen's Try again (or Enter) loads it, and everything since is gone, the world as it was when you rested. With no save it starts the region over from the beginning (the whole world as built: the dead alive again, the loot back, you at the start with what you start with). Main menu goes to the menu. **The main menu** has Continue (from the save) when there is one, New game, and Quit; leaving a game with Esc it also has Resume (and Load save). Starting a new game over a save asks first, as the save is then lost. F12 (debug) goes back to the save at any time. All text is drawn in Arial (the system's own; put a font at `assets/fonts/ui.ttf` to use another). The world does not stop while you look in the inventory: you can still walk (not run), your rifle carried low. Not kept in saves, by design for now: the practice range's targets and mannequins (they reset), and what the living scavengers were in the middle of (they come back calm, where they were). **The scavengers see through the same fog you do**: how much of you shows through it between their eyes and you (the region's haze and ground mist, worked out as the shader draws them) slows how quickly they notice you, and once less than an eighth of you shows they can't make you out at all, even when hunting you; they lose you and search where you were. In the sample region that is about 60–80 m on the low ground round the farmhouse, the camp and the hut, and further up on the ridges where the fog is thinner. Shooting at a faint figure, their aim is worse (up to 1.7° more). Saving takes about 1 ms and loading about 4 ms (a 17 KB file); keeping the copy of the world that saves are laid over takes about 6 ms when the region loads. On an RTX 5060 Ti (Release, 1280x720, `--uncapped`) the farmhouse runs at about 200–220 fps, in a fight or not, with the inventory open or not.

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
* `--give KEY[:N],...` — development: start carrying these items too (keys from `data/items.json`), e.g. `--give bandage:3,medkit,note_farmhouse`
* `--inventory SLOT` — development: start with the inventory screen open and that slot chosen (`-2` the rifle; add 100 to read a note), e.g. `--give note_farmhouse --inventory 101`
* `--needs ENERGY,WATER` — development: start with this much energy and water (0..100), e.g. `--needs 15,0` to start hungry and with nothing to drink
* `--save FILE` — save to (and load from) this file instead of `saves/save.json`
* `--continue` — development: skip the main menu and start from the save, as Continue does
* `--peaceful` — development: the scavengers never notice you (they patrol and wander, but do not fight), as F6 does
* `--perception` — development: show over each scavenger how aware of you it is (grey, amber suspicious, red alerted) and how much of you it sees, its field of view on the ground, and where it thinks you are, as F10 does
* `--nav` — development: show the navigation grid near the camera (red: no room for a person; blue: a doorway) and every character's path, as F9 does
* `--hit-zones` — development: draw the capsules bullets hit on each person, coloured by body part
* `--help` — show usage

## Testing

```text
ctest --preset debug   # unit tests + windowed smoke tests (menu, world, and saving then continuing)
ctest --preset unit    # unit tests only (no window or GPU needed)
```

## Controls

### Main menu

| Action | Input |
| --- | --- |
| Choose a button | Up / Down arrows, W / S, or the mouse |
| Select | Enter, Space, or left click |
| Back to the game (Resume), or quit | Esc |

### In the world

| Action | Input |
| --- | --- |
| Move | W A S D |
| Look | Mouse |
| Run (forwards only) | Hold Left Shift |
| Crouch | Hold Left Ctrl or C |
| Interact (doors, containers, pick up) | E |
| Inventory | Tab or I (Esc closes it too) |
| Fire | Left mouse button |
| Aim down the sights | Hold right mouse button |
| Reload (one round at a time) | R |
| Show your body's health | Hold H (it shows by itself while you are hurt) |
| Start again (on the death screen) | Enter |
| Fly camera on / off (debug) | F2 — then W A S D, E / Q up / down, Shift faster |
| Debug overlay | F3 (shown by default in Debug builds) |
| Level of detail: auto / highest / lowest | F4 |
| Shadows on / off | F5 |
| Peaceful: the scavengers ignore you (debug) | F6 |
| Wound yourself somewhere random (debug) | F7 |
| Go back to the last save (debug) | F12 |
| Send the characters to where you look (debug) | F8 (Shift+F8: running) |
| Show the navigation grid and paths (debug) | F9 |
| Show what the scavengers have noticed (debug) | F10 |
| Borderless fullscreen | F11 |
| Back to main menu | Esc |
| Dead: try again (back to the save) | Enter, or click Try again |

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
