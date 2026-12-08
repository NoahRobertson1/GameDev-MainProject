# Checkpoint

A single-player, first-person survival horror game. You wake in a hunter's hut at the north end of a forest region at dusk. The only way out is the army checkpoint at the far south, now held by armed scavengers, and something in a black coat is following you.

![The title screen](store/screenshots/06_title.png)

Built with C++20, [raylib](https://www.raylib.com/) and CMake. A play-through takes about 10–15 minutes.

## The game

* **Goal:** cross the region and get out past the checkpoint. The fence behind it is locked, so you need one of two gate keys, each kept at a guarded place.
* **Scavengers** hold the petrol station, the farm, two camps and the checkpoint. They patrol, hear shots, take cover, flank and search for you. Fights at one place do not bring the next.
* **The Stalker** watches from the edge of the fog on the walk between places, leaves when you look at it, and after you have seen it twice it may lie in wait. It cannot be hurt until it comes at you.
* **You** have a bolt-action rifle, a knife, 15 rounds, and whatever you find: a pistol, a scope, a red dot, a suppressor, food, water, bandages, splints and notes that say where things are.
* **Saving** happens by itself when you enter a main building, and by resting on the cot in the hut.

## Playing the release

No build is needed to play.

1. Download `Checkpoint-win64.zip` from the repository's [Releases](../../releases) page (the release tagged `final`).
2. Unzip the whole folder somewhere. Do not run it from inside the zip.
3. Double-click `Checkpoint.exe`, keeping it beside the `assets` and `data` folders.
4. If Windows shows "Windows protected your PC", click **More info**, then **Run anyway**. The game is not signed.

It needs 64-bit Windows 10 or 11 and a graphics card with OpenGL 3.3. Nothing has to be installed. If it does not start, `logs/game.log` beside the program says why.

## Building from source

You need CMake 3.25 or newer, a C++20 compiler (developed with Visual Studio 2022 on Windows), and an internet connection for the first configure, which downloads raylib and nlohmann/json.

```bat
cmake --preset default
cmake --build --preset release
build\src\Release\game.exe
```

Tests: `ctest --preset debug` (unit tests plus windowed smoke tests) or `ctest --preset unit` (unit tests only).

## Controls

| Action | Input |
| --- | --- |
| Move / look | W A S D / mouse |
| Run | Hold Left Shift |
| Crouch | Hold Left Ctrl or C |
| Interact (doors, containers, pick up) | E |
| Inventory | Tab or I |
| Fire (knife: thrust) | Left mouse button |
| Aim | Hold right mouse button |
| Reload | R |
| Rifle / pistol / knife | 1 / 2 / 3 |
| Show your body's health | Hold H |
| Borderless fullscreen | F11 |
| Maximised window (for screen recorders) | Shift+F11 |
| Main menu | Esc |

Debug and demo keys:

| Action | Input |
| --- | --- |
| Move very fast | Hold Left Alt |
| The Stalker turns up now / attacks now | F1 / Shift+F1 |
| Scavengers ignore you | F6 |
| Fly camera | F2 |
| Debug overlay | F3 |
| Go back to the last save | F12 |

The rest of the debug keys and every command-line option are in [docs/development.md](docs/development.md).

## Project layout

```text
src/             the game's code
assets/          models, textures, sounds, shaders
data/            tuning values and level data (JSON)
docs/
  gdd.md             Game Design Document
  postmortem.md      postmortem
  architecture.md    architecture diagram
  playtest-notes.md  playtest notes, with before/after values
  development.md     milestone history, command-line options, source folders
store/           the store kit: store.md, trailer, screenshots
tests/           unit tests
tools/           the asset pipeline, region tool and hand editor
ATTRIBUTION.md   every download with its source and licence, and the AI disclosure
README.md
```

`CMakeLists.txt`, `CMakePresets.json` and `cmake/` are the build. The data files are explained in [data/README.md](data/README.md).

## Credits

Third-party assets and libraries, their licences, and the AI disclosure are in [ATTRIBUTION.md](ATTRIBUTION.md).
