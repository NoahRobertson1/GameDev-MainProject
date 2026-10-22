# Attribution

Everything downloaded or installed for this project, with its source and license, as well as a record of AI usage.

## Downloaded

### raylib 6.0

* **Used for:** rendering, input, audio and window management
* **Author:** Ramon Santamaria (@raysan5) and contributors
* **Source:** <https://github.com/raysan5/raylib/archive/refs/tags/6.0.tar.gz> (release published 2026-04-23)
* **SHA-256:** `2b3ee1e2120c7a0796b33062c7e9a694dd8a8caa56a96319ac8c8ecf54a90d0b`
* **License:** zlib — <https://github.com/raysan5/raylib/blob/6.0/LICENSE>
* **How it is obtained:** CMake `FetchContent` (`cmake/Dependencies.cmake`) downloads and verifies the archive during configure and builds it as a static library under `build/_deps`. It is not committed to the repository. The build turns on raylib's optional JPEG support (`SUPPORT_FILEFORMAT_JPG`).
* **Bundled libraries:** raylib ships with third-party code under its own permissive licenses, including GLFW (zlib), miniaudio, the stb libraries, glad and others. See `src/external/` in the raylib source for details.

Downloaded on 2026-10-09. The same archive was also downloaded once to a temporary folder to check the raylib 6.0 API and compute the hash above.

## Installed

Development tools only; none of these ship with the game.

### Blender MCP server 1.0.2

* **Used for:** letting the AI assistant (Claude Code) inspect and edit scenes in a running Blender instance, e.g. to prepare 3D assets
* **Author:** Blender Lab
* **Source:** <https://projects.blender.org/lab/blender_mcp> (commit `dbbf836ad4b1025f14a2b3b504c43903f39e0b04`)
* **License:** GPL-3.0-or-later. Used as a separate tool, not linked into the game, so it does not affect the game's license.
* **Where:** cloned to `%USERPROFILE%\tools\blender_mcp` and installed with pip into its own virtual environment (`.venv`), together with its Python dependencies (`mcp`, `docutils`, `pyyaml` and theirs). Registered with Claude Code as a local (per-user) MCP server named `blender`.
* **Installed on:** 2026-10-10

### Installed by the developer

* Blender 5.2, with the Blender Lab "MCP" add-on 1.0.3 (GPL-3.0-or-later) from the Blender Lab extensions repository

### Already on the development machine

Listed only so the build can be reproduced:

* CMake 4.4.3
* Visual Studio 2022 Community 17.14 (MSVC 14.44) with Windows SDK 10.0.26100

## Assets

Raw downloads are kept in `assets_src/` (not committed). Processed, game-ready copies are in `assets/`. Remaining placeholder objects are raylib primitive shapes, and on-screen text uses raylib's built-in default font.

### Fir Tree 01 (Poly Haven)

* **Used for:** the forest trees (`assets/models/fir_tree_01/`)
* **Authors:** Rob Tuytel, Rico Cilliers
* **Source:** <https://polyhaven.com/a/fir_tree_01>, the 1k `.blend` version and its 1k textures. All 19 files were checked against Poly Haven's MD5 checksums.
* **License:** CC0 1.0 (public domain); credit is optional
* **Downloaded on:** 2026-10-10
* **Changes made** (in Blender 5.2, on copies; the originals are unchanged in `assets_src/`):
  * Exported only Poly Haven's own LOD1 and LOD2 meshes for variants a, b and c. Files named `_lod1` / `_lod2` keep Poly Haven's numbering; in the game they are detail levels 0 and 1.
  * Turned the `UVMap` attribute into a real UV map and removed vertex colours.
  * Replaced Poly Haven's node materials with plain PBR materials (colour, roughness, normal). This drops their procedural colour variation and the trunk-to-bark blend.
  * Packed twig colour and transparency into one RGBA texture (`fir_tree_01_twig_diff_alpha.png`).
  * Split meshes into pieces under 60,000 vertices, the limit for raylib's 16-bit mesh indices.
  * Converted textures from 16-bit PNG to 8-bit JPEG (quality 92), except the RGBA twig texture.

### Ground 037 (AmbientCG)

* **Used for:** the forest floor (`assets/textures/ground037/`)
* **Source:** <https://ambientcg.com/view?id=Ground037>, the 1K JPG set (file size matched AmbientCG's listing)
* **License:** CC0 1.0 (public domain); credit is optional
* **Downloaded on:** 2026-10-10
* **Changes made:** none. The colour, OpenGL normal, roughness and ambient occlusion maps were copied and renamed.

### Shaders

`assets/shaders/` are original to this project. The tone-mapping curve is Krzysztof Narkowicz's well-known ACES approximation.

## AI Disclosure

| Model | Date | Description of usage |
| --- | --- | --- |
| claude-opus-5-5 | 2026-10-09 | I used the model to create the 2 example states and 2 entities for CP2. It was also used to set up the raylib and CMake files and logged raylib install in ATTRIBUTION.md. Lastly it updated README.md |
| claude-opus-5-5 | 2026-10-21 | I used the model to add a movable player that collides with the enviorment. |
