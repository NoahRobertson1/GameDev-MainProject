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

### nlohmann/json 3.12.0

* **Used for:** reading the JSON data files (regions, locations, the asset catalogue)
* **Author:** Niels Lohmann and contributors
* **Source:** <https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz>
* **SHA-256:** `42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa`
* **License:** MIT — <https://github.com/nlohmann/json/blob/v3.12.0/LICENSE.MIT>
* **How it is obtained:** CMake `FetchContent` (`cmake/Dependencies.cmake`) downloads and verifies the archive during configure, into `build/_deps`. Header-only; not committed to the repository.

Downloaded on 2026-10-22. The archive was also downloaded once to a temporary folder to compute the hash above.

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
* Python 3.12 (runs the asset pipeline, standard library only)

## Assets

Raw downloads are kept in `assets_src/` (not committed). Processed, game-ready copies are in `assets/`. Collision shapes are raylib primitive shapes (not drawn), the grass tufts are generated in code, and on-screen text uses raylib's built-in default font.

Since 2026-10-22 every third-party asset is downloaded and processed by the asset pipeline (`tools/asset_pipeline/`, see its README). It checks each download against the checksum or size its source publishes, records the file's SHA-256 in `tools/asset_pipeline/assets.lock.json`, and makes the game-ready files with the same steps every time. All of the assets below are CC0 1.0 (public domain); credit is optional but given.

### Fir Tree 01 (Poly Haven)

* **Used for:** the forest trees (`assets/models/fir_tree_01/`)
* **Authors:** Rob Tuytel, Rico Cilliers
* **Source:** <https://polyhaven.com/a/fir_tree_01>, the 1k `.blend` version and its 1k textures. All 19 files were checked against Poly Haven's MD5 checksums.
* **License:** CC0 1.0 (public domain)
* **Downloaded on:** 2026-10-10
* **Changes made** (in Blender 5.2, on copies; the originals are unchanged in `assets_src/`). These were first done by hand through the Blender MCP server, then redone by the asset pipeline on 2026-10-22 with the same triangle counts:
  * Exported only Poly Haven's own LOD1 and LOD2 meshes for variants a, b and c. Files named `_lod1` / `_lod2` keep Poly Haven's numbering; in the game they are detail levels 0 and 1.
  * Turned the `UVMap` attribute into a real UV map and removed vertex colours.
  * Replaced Poly Haven's node materials with plain PBR materials (colour, roughness, normal). This drops their procedural colour variation and the trunk-to-bark blend.
  * Packed twig colour and transparency into one RGBA texture (`fir_tree_01_twig_diff_1k_alpha.png`).
  * Split meshes into pieces under 55,000 vertices, the limit for raylib's 16-bit mesh indices.
  * Converted textures from 16-bit PNG to 8-bit JPEG (quality 92), except the RGBA twig texture.

### Pine Tree 01, Fir Sapling Medium, Fir Sapling (Poly Haven)

| Asset | Authors | Used for |
| --- | --- | --- |
| [Pine Tree 01](https://polyhaven.com/a/pine_tree_01) | Rob Tuytel, Rico Cilliers | Tall pines (`assets/models/pine_tree_01/`) |
| [Fir Sapling Medium](https://polyhaven.com/a/fir_sapling_medium) | Rob Tuytel, Rico Cilliers | Young firs (`assets/models/fir_sapling_medium/`) |
| [Fir Sapling](https://polyhaven.com/a/fir_sapling) | Rob Tuytel, Rico Cilliers | Small saplings in the undergrowth (`assets/models/fir_sapling/`) |

* **Source:** the 1k `.blend` version of each, with its textures. Every file was checked against Poly Haven's MD5 checksums.
* **License:** CC0 1.0 (public domain)
* **Downloaded on:** 2026-10-22
* **Changes made** (by the asset pipeline in Blender 5.2), in the same way as Fir Tree 01, plus:
  * Pines: built from Poly Haven's LOD2 meshes, keeping 30% of the needle clusters for the most detailed level. The second level keeps 12% and has its trunk decimated.
  * Young firs: Poly Haven's own LOD1 and LOD2 meshes.
  * Saplings: 8% of the needle clusters kept (from about 150,000 triangles to about 12,000 each).
  * Where a material's transparency comes from mixing in a transparent shader, its transparency image was packed into the colour image's alpha.

### Rocks, logs, stumps and ferns (Poly Haven)

| Asset | Authors | Used for |
| --- | --- | --- |
| [Rock Moss Set 01](https://polyhaven.com/a/rock_moss_set_01) | Kless Gyzen | Scattered mossy rocks (`assets/models/rock_moss_set_01/`) |
| [Boulder 01](https://polyhaven.com/a/boulder_01) | Rico Cilliers | Scattered boulders (`assets/models/boulder_01/`) |
| [Dead Tree Trunk](https://polyhaven.com/a/dead_tree_trunk) | Rob Tuytel | Fallen logs (`assets/models/dead_tree_trunk/`) |
| [Tree Stump 01](https://polyhaven.com/a/tree_stump_01) | Rob Tuytel | Tree stumps (`assets/models/tree_stump_01/`) |
| [Fern 02](https://polyhaven.com/a/fern_02) | Rob Tuytel, Rico Cilliers | Ferns (`assets/models/fern_02/`) |

* **Source:** the 1k glTF version of each, with its textures. Every file was checked against Poly Haven's MD5 checksums.
* **License:** CC0 1.0 (public domain)
* **Downloaded on:** 2026-10-22
* **Changes made** (by the asset pipeline in Blender 5.2):
  * The rock set was split into its six rocks. Each model was moved so it stands on its origin.
  * Lower levels of detail were made by decimation (removing triangles while keeping the shape). The boulder, trunk and stump were also reduced for their most detailed level; the boulder's duplicate vertices were welded first.
  * Materials were simplified to colour, roughness and normal maps (the ambient-occlusion channel of the packed `arm` textures is not used).

### Farmstead props (Poly Haven)

| Asset | Authors | Used for |
| --- | --- | --- |
| [Covered Car](https://polyhaven.com/a/covered_car) | MP | The car under a tarp in the farmhouse yard (`assets/models/covered_car/`) |
| [Wooden Military Crate](https://polyhaven.com/a/wooden_military_crate) | Prabhjinder Singh | The chest in the farmhouse (`assets/models/wooden_military_crate/`) |
| [Wooden Crate 01](https://polyhaven.com/a/wooden_crate_01) | James Ray Cock | The supply crate by the porch (`assets/models/wooden_crate_01/`) |
| [Old Tyre](https://polyhaven.com/a/old_tyre) | MP | Yard clutter (`assets/models/old_tyre/`) |
| [Rusted Wheel Rim 01](https://polyhaven.com/a/rusted_wheel_rim_01) | John Hutcheson | Yard clutter (`assets/models/rusted_wheel_rim_01/`) |
| [Rusted Spade 01](https://polyhaven.com/a/rusted_spade_01) | Blemonade | Yard clutter (`assets/models/rusted_spade_01/`) |

* **Source:** the 1k glTF version of each, with its textures. Every file was checked against Poly Haven's MD5 checksums.
* **License:** CC0 1.0 (public domain)
* **Downloaded on:** 2026-10-22
* **Changes made** (by the asset pipeline in Blender 5.2): the two crates' lids were exported as separate models with their origin on the hinge, so they can open in the game. The car got a lower level of detail by decimation. Materials were simplified as for the other models.

### Textures (AmbientCG)

| Asset | Used for |
| --- | --- |
| [Ground 037](https://ambientcg.com/view?id=Ground037) | Terrain: forest floor (`assets/textures/ground037/`) |
| [Grass 001](https://ambientcg.com/view?id=Grass001) | Terrain: grass (`assets/textures/grass001/`) |
| [Ground 071](https://ambientcg.com/view?id=Ground071) | Terrain: mud and dirt road (`assets/textures/ground071/`) |
| [Rock 064](https://ambientcg.com/view?id=Rock064) | Terrain: rock on steep slopes and ridges (`assets/textures/rock064/`) |
| [Wood Siding 008](https://ambientcg.com/view?id=WoodSiding008) | Farmhouse walls (`assets/models/farmhouse/textures/`) |
| [Corrugated Steel 006 A](https://ambientcg.com/view?id=CorrugatedSteel006A) | Farmhouse roof |
| [Planks 037 A](https://ambientcg.com/view?id=Planks037A) | Farmhouse floor, porch, door, boards and trim |
| [Bricks 106 A](https://ambientcg.com/view?id=Bricks106A) | Farmhouse foundation and chimney |

* **Source:** the 1K JPG set of each. The archive sizes matched AmbientCG's listing.
* **License:** CC0 1.0 (public domain)
* **Downloaded on:** 2026-10-10 (Ground 037), 2026-10-22 (the others)
* **Changes made:** none. For the terrain, the colour, OpenGL normal, roughness and ambient-occlusion maps were copied and renamed, and the game packs them into fewer textures when it loads them. The farmhouse textures are used as they are by the farmhouse model, which tints some surfaces (painted trim, faded roof paint, dark window openings).

### Farmhouse

The farmhouse model (`assets/models/farmhouse/`) is original to this project. It is built in code by `tools/asset_pipeline/blender/build_farmhouse.py`, with the AmbientCG textures above.

### Shaders

`assets/shaders/` are original to this project. The tone-mapping curve is Krzysztof Narkowicz's well-known ACES approximation, and the triplanar rock normals use the "UDN" blend described by Ben Golus.

## AI Disclosure

| Model | Date | Description of usage |
| --- | --- | --- |
| claude-opus-5-5 | 2026-10-09 | I used the model to create the 2 example states and 2 entities for CP2. It was also used to set up the raylib and CMake files and logged raylib install in ATTRIBUTION.md. Lastly it updated README.md |
| claude-opus-5-5 | 2026-10-21 | I used the model to add a movable player that collides with the enviorment as well as interactable objects such as doors and containers, lastly it moved data/settings to the \data file |
| claude-opus-5-5 | 2026-10-22 | I used the model to add differnet regions to the map, add more assets, and fog. It also updated attribution.md with the asset information |
| claude-opus-5-5 | 2026-10-22 | I used the model to create a farmhouse in blender using blender mcp, then loaded the farmhouse, new car, containers, and feild clutter assets and are now in the world |
