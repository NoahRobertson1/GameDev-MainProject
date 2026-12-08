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

### FFmpeg 9.0.2

* **Used for:** the asset pipeline's sound processing: cutting clips out of recordings, levelling them and encoding them as Ogg Vorbis
* **Author:** the FFmpeg developers; Windows build by Gyan Doshi
* **Source:** the `Gyan.FFmpeg` package from winget, which downloads <https://github.com/GyanD/codexffmpeg/releases/download/9.0.2/ffmpeg-9.0.2-full_build.zip> and checks its hash
* **License:** GPL-3.0 (this "full" build). It is run as a separate program by `tools/asset_pipeline/pipeline.py`; it is not linked into or shipped with the game, so it does not affect the game's license.
* **Where:** installed for the current user by winget (`winget install Gyan.FFmpeg`), which adds `ffmpeg` to the PATH
* **Installed on:** 2026-10-24

### MPFB 2.0.18 (MakeHuman for Blender)

* **Used for:** making the people (the scavengers and the player's own body) in the asset pipeline: their bodies, MakeHuman's game-engine skeleton and skin weights, and fitting clothes, hair and beards to them
* **Author:** Joel Palmius and the MakeHuman team
* **Source:** <https://extensions.blender.org/add-ons/mpfb/> (`add-on-mpfb-v2.0.18.zip`, SHA-256 `c075b3e9b94b8e5556a5f03f4653602d02ea306de08126e8f55ed6dee28a2dad`, the Blender Extensions platform's own hash)
* **License:** GPL-3.0-or-later. It runs inside Blender as a separate tool and none of its code ships with the game, so it does not affect the game's license. The characters it makes are built from MakeHuman's CC0 assets (below).
* **Where:** the pipeline (`tools/asset_pipeline/pipeline.py`) installs it into a Blender user folder of its own, `tools/asset_pipeline/build/blender_user/` (git-ignored), so the developer's own Blender is left alone. The zip is kept in `assets_src/archives/`.
* **Installed on:** 2026-10-26

### Installed by the developer

* Blender 5.2, with the Blender Lab "MCP" add-on 1.0.3 (GPL-3.0-or-later) from the Blender Lab extensions repository

### Already on the development machine

Listed only so the build can be reproduced:

* CMake 4.4.3
* Visual Studio 2022 Community 17.14 (MSVC 14.44) with Windows SDK 10.0.26100
* Python 3.12 (runs the asset pipeline, standard library only)

## Assets

Raw downloads are kept in `assets_src/` (not committed). Processed, game-ready copies are in `assets/`. Collision shapes are raylib primitive shapes (not drawn), the grass tufts are generated in code, and on-screen text uses raylib's built-in default font.

Since 2026-10-22 every third-party asset is downloaded and processed by the asset pipeline (`tools/asset_pipeline/`, see its README). It checks each download against the checksum or size its source publishes, records the file's SHA-256 in `tools/asset_pipeline/assets.lock.json`, and makes the game-ready files with the same steps every time. All of the assets below are CC0 1.0 (public domain), where credit is optional but given, except the Sonniss sounds and the Mixamo animations, which have their own licenses (see [Sounds (Sonniss)](#sounds-sonniss-gdc-game-audio-bundles) and [Mixamo](#rifle-animations-mixamo)), and the MakeHuman items marked CC BY 4.0.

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

### More rocks, cliffs, deadwood, bushes and plants (Poly Haven)

| Asset | Authors | Used for |
| --- | --- | --- |
| [Rock Moss Set 02](https://polyhaven.com/a/rock_moss_set_02) | Kless Gyzen | Scattered mossy rocks (second set) (`assets/models/rock_moss_set_02/`) |
| [Rock Face 01](https://polyhaven.com/a/rock_face_01) | Dario Barresi | Cliff pieces: a rock face (`assets/models/rock_face_01/`) |
| [Rock Face 02](https://polyhaven.com/a/rock_face_02) | Dario Barresi, Rico Cilliers | Cliff pieces: a rock outcrop (`assets/models/rock_face_02/`) |
| [Mountainside](https://polyhaven.com/a/mountainside) | Dario Barresi, Rico Cilliers | Cliff pieces: a tall rock wall (waterfall face) (`assets/models/mountainside/`) |
| [Namaqualand Cliff 01](https://polyhaven.com/a/namaqualand_cliff_01) | Jenelle van Heerden, Rico Cilliers | Cliff pieces: a long rock wall (`assets/models/namaqualand_cliff_01/`) |
| [Rock 07](https://polyhaven.com/a/rock_07) | Jenelle van Heerden | River stones (`assets/models/rock_07/`) |
| [Rock 09](https://polyhaven.com/a/rock_09) | Jenelle van Heerden | River stones (`assets/models/rock_09/`) |
| [Stone 01](https://polyhaven.com/a/stone_01) | Dario Barresi, Rico Cilliers | River stones (`assets/models/stone_01/`) |
| [Sand Rocks Small 01](https://polyhaven.com/a/sand_rocks_small_01) | Rob Tuytel, Rico Cilliers | A patch of pebbles and small stones (river beds and banks) (`assets/models/sand_rocks_small_01/`) |
| [Dead Tree Trunk 02](https://polyhaven.com/a/dead_tree_trunk_02) | Jenelle van Heerden, Rico Cilliers | Fallen logs: a broken trunk with its root plate (`assets/models/dead_tree_trunk_02/`) |
| [Dry Branches Medium 01](https://polyhaven.com/a/dry_branches_medium_01) | Rico Cilliers | Fallen branches (`assets/models/dry_branches_medium_01/`) |
| [Tree Small 02](https://polyhaven.com/a/tree_small_02) | Rico Cilliers | Dead standing trees (bare), and the leaves the broadleaf trees' cards are made from (`assets/models/tree_small_02/`) |
| [Island Tree 02](https://polyhaven.com/a/island_tree_02) | Rob Tuytel, Rico Cilliers | Dead standing trees (bare, low and spreading) (`assets/models/island_tree_02/`) |
| [Shrub 02](https://polyhaven.com/a/shrub_02) | Rico Cilliers | Bushes (`assets/models/shrub_02/`) |
| [Searsia Lucida](https://polyhaven.com/a/searsia_lucida) | James Ray Cock, Jenelle van Heerden | Bushes: leafy shrubs (`assets/models/searsia_lucida/`) |
| [Shrub 03](https://polyhaven.com/a/shrub_03) | Rico Cilliers | Undergrowth: leafy sprigs (`assets/models/shrub_03/`) |
| [Nettle Plant](https://polyhaven.com/a/nettle_plant) | Rob Tuytel, Rico Cilliers | Undergrowth: nettles (`assets/models/nettle_plant/`) |
| [Weed Plant 02](https://polyhaven.com/a/weed_plant_02) | Rob Tuytel, Rico Cilliers | Undergrowth: flat leafy weeds (`assets/models/weed_plant_02/`) |
| [Celandine 01](https://polyhaven.com/a/celandine_01) | Rob Tuytel, Rico Cilliers | Flowers: celandine (yellow, damp ground) (`assets/models/celandine_01/`) |
| [Dandelion 01](https://polyhaven.com/a/dandelion_01) | Rob Tuytel, Rico Cilliers | Flowers: dandelions (meadows and verges) (`assets/models/dandelion_01/`) |
| [Periwinkle Plant](https://polyhaven.com/a/periwinkle_plant) | Amal Kumar | Flowers: periwinkle (forest floor) (`assets/models/periwinkle_plant/`) |
| [Grass Medium 02](https://polyhaven.com/a/grass_medium_02) | Rico Cilliers | Undergrowth: tall grass clumps (`assets/models/grass_medium_02/`) |

* **Source:** the 1k glTF version of each, with its textures. Every file was checked against Poly Haven's MD5 checksums.
* **License:** CC0 1.0 (public domain)
* **Downloaded on:** 2026-11-29
* **Changes made** (by the asset pipeline in Blender 5.2):
  * Sets were split into single plants and rocks (not every variant is used), each moved to stand on its origin.
  * Detailed scans were reduced (the cliffs to 22-100% of their triangles, the stones and pebbles to a few percent), and lower levels of detail made by decimation or, for foliage, by removing a share of the leaf clusters.
  * The two trees are exported without their leaves, as dead standing trees. Their leaves modelled one by one are far too many triangles for the game; instead, pictures of Tree Small 02's leafy twigs are rendered onto the cards that make the foliage of the broadleaf trees and bushes below.
  * The cliffs, stones and pebbles are tinted towards grey to sit with the region's rock (a colour factor in the exported file; the textures are unchanged).
  * Textures of the small plants, stones and deadwood are reduced to 512 or 256 pixels; materials were simplified to colour, roughness and normal maps.

### Broadleaf trees, bushes and waterside plants

Made from code for this project: `tools/asset_pipeline/blender/build_broadleaf.py` (birches, alders and leafy bushes: trunks and limbs grown from a seed, foliage as cards carrying pictures rendered from Poly Haven's Tree Small 02, CC0; the birch bark is painted by the script, the other bark is AmbientCG's Bark 012) and `build_waterside.py` (reeds, bulrushes, rushes, lily pads and mushrooms, with a texture painted by the script). No third-party geometry.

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

### Roadside props (Poly Haven)

| Asset | Authors | Used for |
| --- | --- | --- |
| [Portable Generator](https://polyhaven.com/a/portable_generator) | James Ray Cock | The generator at the checkpoint (`assets/models/portable_generator/`) |
| [Metal Jerrycan Green](https://polyhaven.com/a/metal_jerrycan_green) | Ulan Cabanilla | Fuel cans at the checkpoint, the petrol station and the logging camp (`assets/models/metal_jerrycan_green/`) |
| [Wooden Axe](https://polyhaven.com/a/wooden_axe) | Ulan Cabanilla | The axe at the logging camp (`assets/models/wooden_axe/`) |
| [Trashbag](https://polyhaven.com/a/trashbag) | Benny Weimer | Rubbish bags at the petrol station and the shop (`assets/models/trashbag/`) |
| [Plastic Monobloc Chair 01](https://polyhaven.com/a/plastic_monobloc_chair_01) | Kuutti Siitonen | Plastic chairs at the roadside places (`assets/models/plastic_monobloc_chair_01/`) |
| [Cash Register 01](https://polyhaven.com/a/CashRegister_01) | Joe Seabuhr | The tills in the shop and the petrol station's kiosk (`assets/models/CashRegister_01/`) |

* **Source:** the 1k glTF version of each, with its textures. Every file was checked against Poly Haven's MD5 checksums.
* **License:** CC0 1.0 (public domain)
* **Downloaded on:** 2026-11-29
* **Changes made** (by the asset pipeline in Blender 5.2): each stands on its base at the origin. The generator, jerrycan and till were reduced by decimation for their most detailed level, and all but the axe got a lower level of detail the same way. Materials were simplified as for the other models.

### Items (Poly Haven)

| Asset | Authors | Used for |
| --- | --- | --- |
| [Ammo Box](https://polyhaven.com/a/ammo_box) | DanKit | 7.92 mm rounds lying about (`assets/models/ammo_box/`) |
| [Medical Box](https://polyhaven.com/a/medical_box) | Ulan Cabanilla | The medical kit (`assets/models/medical_box/`) |
| [Medical Tape](https://polyhaven.com/a/medical_tape) | Miroslav Turura | Bandages (`assets/models/medical_tape/`, as `bandage_roll`) |
| [Russian Food Cans 01](https://polyhaven.com/a/russian_food_cans_01) | Kosan Aziz | Canned fish: the fish tin only (`assets/models/russian_food_cans_01/`, as `can_fish`) |
| [Long Life Food](https://polyhaven.com/a/long_life_food) | Mia Pecina Zorko | Canned beans: the bean tin only (`assets/models/long_life_food/`, as `can_beans`) |
| [Plastic Bottle Gallon](https://polyhaven.com/a/plastic_bottle_gallon) | Rahul Chaudhary | The water jug (`assets/models/plastic_bottle_gallon/`, as `water_jug`) |
| [Plastic Thermos](https://polyhaven.com/a/plastic_thermos) | PierreB3D | The thermos of tea (`assets/models/plastic_thermos/`, as `thermos`) |
| [Office Notepads](https://polyhaven.com/a/office_notepads) | Ulan Cabanilla | A torn notepad (a document): the yellow pad only (`assets/models/office_notepads/`, as `notepad`) |
| [Clipboard](https://polyhaven.com/a/clipboard) | ProgrammerOnCoffee | A supply list (a document) (`assets/models/clipboard/`) |

* **Source:** the 1k glTF version of each, with its textures. Every file was checked against Poly Haven's MD5 checksums.
* **License:** CC0 1.0 (public domain)
* **Downloaded on:** 2026-10-27
* **Changes made** (by the asset pipeline in Blender 5.2): where a set holds several objects, only the one used was exported; the water jug, thermos and clipboard were decimated to fewer triangles, and the larger items got a lower level of detail. Materials were simplified as for the other models.

The splint (`assets/models/splint/`) is original to this project, built in code by `tools/asset_pipeline/blender/build_splint.py` with the Wood 027 texture above.

### Universal Animation Library (Quaternius)

| Asset | Author | Used for |
| --- | --- | --- |
| [Universal Animation Library](https://opengameart.org/content/universal-animation-library) (standard edition) | Quaternius | Character animations (standing, walking, running, crouching, jumping, hit reactions, death), on the stand-in mannequin (`assets/models/mannequin/`) and moved onto the MakeHuman people |

* **Source:** `universal_animation_librarystandard.zip` from OpenGameArt; its Godot `.glb` file (mannequin, skeleton and 46 animations) is the one used. The zip's SHA-256 is recorded in `tools/asset_pipeline/assets.lock.json`.
* **License:** CC0 1.0 (public domain), stated in the pack's `License.txt`
* **Downloaded on:** 2026-10-26
* **Changes made** (by the asset pipeline in Blender 5.2, `build_mannequin.py` and `export_character.py`): the mannequin's colours were changed to a neutral grey, a stray sphere in the file was removed, and only 13 of the animations were kept, renamed for the game.

### MakeHuman assets

#### CC0

| Asset | Authors | Used for |
| --- | --- | --- |
| [MakeHuman system assets](https://static.makehumancommunity.org/assets/assetpacks/makehuman_system_assets.html) | The MakeHuman team | The people's bodies, skins, eyes, eyebrows and hair (`assets/models/scavenger_a/`, `scavenger_b/`, `scavenger_c/`, `player_body/`, `stalker/`) |
| [Pants 01](https://static.makehumancommunity.org/assets/assetpacks/pants01.html): Cargo pants | Cortu | Everyone's trousers, dyed |
| [Shirts 01](https://static.makehumancommunity.org/assets/assetpacks/shirts01.html): Crude t-shirt (male) | The MakeHuman team, edited by Elvaerwyn | The undershirt under a hooded jacket |
| [Shoes 01](https://static.makehumancommunity.org/assets/assetpacks/shoes01.html): Ankle boots (male) | Margaret Toigo | Everyone's boots, dyed |
| [Gloves 01](https://static.makehumancommunity.org/assets/assetpacks/gloves01.html): Short gloves, Long gloves | Margaret Toigo | A scavenger's gloves; the Stalker's, dyed black |
| [Suits 02](https://static.makehumancommunity.org/assets/assetpacks/suits02.html): Monk's robe, Monk's hood | Donitz | The Stalker's long hooded robe, dyed black (`assets/models/stalker/`) |
| [Bodyparts 05](https://static.makehumancommunity.org/assets/assetpacks/bodyparts05.html): Viking beard, Viking moustache | Rehman Polanski | A scavenger's beard, another's moustache |

* **Source:** `makehuman_system_assets_cc0.zip`, `pants01_cc0.zip`, `shirts01_cc0.zip`, `shoes01_cc0.zip`, `gloves01_cc0.zip`, `suits02_cc0.zip` and `bodyparts05_cc0.zip` from the MakeHuman asset pack mirror (`files2.makehumancommunity.org`). Their SHA-256 hashes are recorded in `tools/asset_pipeline/assets.lock.json`.
* **License:** CC0 1.0 (public domain), as stated on each pack's page and in each item's own file. Some other items in these packs (two beards among them) state AGPL-3 in their own files; none of those is used.

#### CC BY 4.0

These must be credited wherever the game is distributed:

| Asset | Author | Used for |
| --- | --- | --- |
| [Shirts 02](https://static.makehumancommunity.org/assets/assetpacks/shirts02.html): Knitted sweater 01, Knitted sweater 02 | Mindfront | The player's sweater; two scavengers' sweaters, all dyed |
| [Shirts 02](https://static.makehumancommunity.org/assets/assetpacks/shirts02.html): Hooded sweat jacket 1 | Elvaerwyn | A scavenger's hooded jacket, dyed charcoal |
| [Equipment 03](https://static.makehumancommunity.org/assets/assetpacks/equipment03.html): Tactical vest (male) | Mindfront | Two scavengers' tactical vests |
| [Hats 03](https://static.makehumancommunity.org/assets/assetpacks/hats03.html): Patrol cap, Knitted hat 01 | Mindfront | The scavengers' patrol caps and knitted hat (dyed) |

* **Source:** `shirts02_ccby.zip`, `equipment03_cc-by.zip` and `hats03_cc-by.zip` from the same mirror (hashes in `assets.lock.json`). `hats01_cc0.zip`, `hats02_cc0.zip`, `masks01_cc0.zip`, `suits02_cc0.zip`, `shirts03_ccby.zip` and `suits04_cc-by.zip` were also downloaded once to choose from; nothing from them is used or kept in the pipeline.
* **License:** Creative Commons Attribution 4.0 — <https://creativecommons.org/licenses/by/4.0/>
* **Downloaded on:** 2026-10-26 (all MakeHuman packs)
* **Changes made** (by the asset pipeline in Blender 5.2 with MPFB, `build_person.py` and `export_character.py`): each person was made from MakeHuman's base body with the macro settings in `tools/asset_pipeline/assets.json`, given the game-engine skeleton, dressed, and had the skin under the clothes removed. Clothes were recoloured (their pattern kept, in a new colour) or darkened, detailed items (the vest and the hooded jacket) were reduced to fewer triangles, and hair under a hat was removed. The Stalker (`build_stalker.py`) is such a person in the monk's robe and hood, both dyed black, with its skin darkened to black and a mask of our own making (a pale blank oval with two dark eye holes, generated by the script) in front of its face. The Universal Animation Library's animations (above) were moved onto their skeleton. Materials were simplified as for the other models.

### Textures (AmbientCG)

| Asset | Used for |
| --- | --- |
| [Ground 037](https://ambientcg.com/view?id=Ground037) | Terrain: forest floor (`assets/textures/ground037/`) |
| [Grass 001](https://ambientcg.com/view?id=Grass001) | Terrain: grass (`assets/textures/grass001/`) |
| [Ground 071](https://ambientcg.com/view?id=Ground071) | Terrain: mud and dirt road (`assets/textures/ground071/`) |
| [Rock 064](https://ambientcg.com/view?id=Rock064) | Terrain: rock on steep slopes and ridges (`assets/textures/rock064/`); the bridge's dry-stone abutments (`assets/models/timber_bridge/textures/`) |
| [Wood Siding 008](https://ambientcg.com/view?id=WoodSiding008) | Farmhouse and hunter's hut walls (`assets/models/farmhouse/textures/`, `assets/models/hunters_hut/textures/`) |
| [Corrugated Steel 006 A](https://ambientcg.com/view?id=CorrugatedSteel006A) | Farmhouse and hut roofs; the perimeter fence's sheet and its gates (`assets/models/fence/`) |
| [Planks 037 A](https://ambientcg.com/view?id=Planks037A) | Farmhouse floor, porch, door, boards and trim; the hut's floor and trim, and the cot's frame; the abandoned tent's poles and pegs; the bridge's deck and handrails (also as a greyed copy made by `build_bridge.py`) |
| [Bricks 106 A](https://ambientcg.com/view?id=Bricks106A) | Farmhouse foundation and chimney |
| [Bark 012](https://ambientcg.com/view?id=Bark012) | Bark of the alders and leafy bushes (`assets/models/broadleaf/`) |
| [Wood 027](https://ambientcg.com/view?id=Wood027) | Rifle: the walnut grain of the stock and handguard, baked into `assets/models/k98k/textures/` |
| [Fabric 061](https://ambientcg.com/view?id=Fabric061) | The cot's canvas and blanket in the hunter's hut; the checkpoint's sandbags and tent; the abandoned tent and rucksack (`assets/models/tent/`) |
| [Asphalt 012](https://ambientcg.com/view?id=Asphalt012) | The petrol station's forecourt and the shop's car park (`assets/models/gas_station/textures/`, `assets/models/convenience_store/textures/`) |
| [Concrete 034](https://ambientcg.com/view?id=Concrete034) | Slabs, kerbs, floors and road blocks at the petrol station, the shop and the checkpoint; the perimeter fence's posts |
| [Painted Plaster 017](https://ambientcg.com/view?id=PaintedPlaster017) | The petrol station kiosk's and the shop's walls |
| [Rust 004](https://ambientcg.com/view?id=Rust004) | Rusted steel at the four roadside places: canopy columns, pumps, drums, posts, machinery; the perimeter fence's rails and gate frames, and the gate keys |
| [Painted Metal 006](https://ambientcg.com/view?id=PaintedMetal006) | The checkpoint's booth (`assets/models/checkpoint/textures/`); the tags on the gate keys |
| [Bark 014](https://ambientcg.com/view?id=Bark014) | Felled logs at the logging camp (`assets/models/logging_camp/textures/`); the bridge's stringers and kerb logs |
| [Cardboard 004](https://ambientcg.com/view?id=Cardboard004) | Downloaded for cardboard boxes at the roadside places; not used yet (they are plain colours) |

* **Source:** the 1K JPG set of each (the 2K set of Wood 027). The archive sizes matched AmbientCG's listing.
* **License:** CC0 1.0 (public domain)
* **Downloaded on:** 2026-10-10 (Ground 037), 2026-10-22 (the terrain and farmhouse textures), 2026-10-24 (Wood 027), 2026-11-05 (Fabric 061), 2026-11-29 (Asphalt 012, Concrete 034, Painted Plaster 017, Rust 004, Painted Metal 006, Bark 014, Cardboard 004)
* **Changes made:** For the terrain, the colour, OpenGL normal, roughness and ambient-occlusion maps were copied and renamed, and the game packs them into fewer textures when it loads them. The farmhouse textures are used as they are by that model, which tints some surfaces (painted trim, faded roof paint, dark window openings); the hunter's hut (`build_hut.py`) uses the same ones, tinted a little greyer, and Fabric 061 tinted olive (the cot's canvas) and grey (its blanket). Wood 027 is lightened, varied in tone, worn at the edges and darkened in the corners, then baked with the rest of the rifle's materials into its own texture atlases.

### Rifle animations (Mixamo)

| Animation | Used for |
| --- | --- |
| Rifle Idle | Standing with a rifle at low ready (`rifle_idle`) |
| Rifle Aiming Idle | Standing, aiming (`rifle_aim`) |
| Rifle Walk | Walking with a rifle (`rifle_walk`) |
| Rifle Run | Running with a rifle (`rifle_run`) |
| Idle Crouching Aiming | Crouched with a rifle (`rifle_crouch_idle`) |
| Rifle Crouch Walk | Crouch-walking with a rifle (`rifle_crouch_walk`) |

* **Source:** Adobe Mixamo (<https://www.mixamo.com>), downloaded by the developer with a free Adobe account as FBX files without skin, into `assets_src/mixamo/` (not committed). Ten more clips were downloaded alongside (firing, kneeling, putting the rifle away and so on) and are not used yet.
* **License:** Mixamo's terms (Adobe General Terms of Use; see Adobe's Mixamo FAQ, <https://community.adobe.com/t5/mixamo-discussions/mixamo-faq-licensing-royalties-ownership-eula-and-tos/m-p/13234775>): free and royalty-free to use in games, commercial or not, with no credit required (credit is given anyway). **Not CC0:** the raw animation files may not be passed on outside the project's team (for example in a public repository or an asset pack). They stay in `assets_src/`, which is not committed. The game's character files (`assets/models/scavenger_*/`, `player_body/`) contain the animations retargeted onto the MakeHuman people, which is the kind of use in a game the terms allow; if the repository is ever made public, check the terms again before publishing those files.
* **Downloaded on:** 2026-10-27
* **Changes made** (by the asset pipeline in Blender 5.2, `build_person.py`): moved bone by bone onto the MakeHuman people's skeleton, the forward travel taken out (the game moves the character itself), and resampled from 60 to 30 frames a second.

### Sounds (Sonniss GDC Game Audio Bundles)

Most of the game's sounds are cut from recordings in the free Sonniss "GDC Game Audio Bundles" (<https://sonniss.com/gameaudiogdc>), which Sonniss gives away each year.

* **License:** the Sonniss GDC Bundle License (version 2.0, effective 2026-08-27, the version in force when these were downloaded): <https://sonniss.com/gdc-bundle-license/>. Free, royalty-free and commercially usable in games without attribution (credit is given anyway). **Not CC0:** the sounds, raw or edited, may not be passed on to anyone outside the project's team as sound effects (for example in a public repository or an asset pack); finished games that use them can be published normally. This repository is private, which the license allows. If it is ever made public, `assets/sounds/` (the Sonniss clips) must be removed from it first and fetched by the pipeline instead. The sounds may not be used to train AI.
* **How they were obtained:** each bundle is a set of multi-gigabyte zips, so the asset pipeline reads only the recordings it needs out of them with HTTP range requests (`sonniss-sound` in `tools/asset_pipeline/assets.json`). Each file is checked against the CRC-32 in its zip, and its SHA-256 is recorded in `assets.lock.json`.
* **Downloaded on:** 2026-10-24. That day, while choosing sounds, about 60 recordings (1.1 GB) were also downloaded with a one-off script and the bundles' file lists were read. The recordings that ended up unused are still in `assets_src/sonniss/` and are not in the game.
* **Changes made** (by the asset pipeline with FFmpeg): clips cut out of the recordings, at times picked from measurements of the audio (single shots, steps or impacts found automatically, or listed by hand). Each clip is trimmed, faded in and out, converted to mono (sounds placed in the world) or kept in stereo (the player's rifle, ambience), resampled to 48 kHz, normalised to a peak level and encoded as Ogg Vorbis. The close rifle shots have their bass lifted and are run through a limiter, so they sound louder and fuller; the pine-wind loop and the birdsong have the low rumble of wind filtered out, and the single bird songs are given a few echoes off the trees (far ones also lose their highest notes, as over distance). The two ambience loops crossfade their ends into their starts so they repeat without a seam.

| Library | Supplier | Bundle | Used for |
| --- | --- | --- | --- |
| Mauser Karabiner 98 kurz K98k bolt-action rifle | Pole Position Production | 2020 | Rifle shots (close) and handling: pressing rounds in (`assets/sounds/weapons/`) |
| Springfield 1903A3 bolt-action rifle | Pole Position Production | 2020 | Rifle shots (close), bolt opening and closing |
| Colt M1911A1 semi-automatic pistol | Pole Position Production | 2020 | Shots heard from far away (recorded 200 m out), dry fire |
| The Outdoor Gun Acoustics Library | Pole Position Production | 2018 | The shot's boom and its echo off open ground, close up and out to a few hundred metres |
| Gun Sound Pack | Gamemaster Audio | 2017 | A designed rifle shot layered under the close recordings for weight |
| Battle Rifles & Pistols | Watson Wu | 2018 | Spent cases landing on dirt and stone |
| Bullet SFX | Stuart Duffield | 2016 | Spent cases landing on leaves and wood |
| Bullet Bys & Impacts | PMSFX | 2020 | Bullet impacts: dirt, body (`assets/sounds/impacts/`) |
| Hand Guns Sound Effects Pack | Olivier Girardot | 2020 | Bullet impacts: rock |
| Bullet Impact Sounds | Gamemaster Audio | 2017 | Bullet impacts: brick and stone, metal, body |
| Footsteps on Leaves | Sounds Visual | 2018 | Footsteps on the forest floor (`assets/sounds/footsteps/`) |
| STEPS Dry Grass & Shrubs | PMSFX | 2020 | Footsteps on the forest floor (pine needles) |
| Edward – Foleyart Collection Add-On Extended Footsteps | Tovusound | 2017 | Footsteps on grass and rock |
| Footstep | RYK-Sounds | 2023 | Footsteps on grass, mud and wooden floors |
| Civilian Footsteps | Levan Nadashvili | 2016 | Footsteps on dirt and wooden floors |
| Wood | InMotionAudio | 2024 | A twig snapping where the Stalker turns up (`assets/sounds/ambience/twig_snap/`) |
| Walther P38 semi automatic pistol | Pole Position | 2020 | The pistol's shot, and its magazine drawn and seated (`assets/sounds/weapons/pistol_shot/`, `pistol_magazine/`) |
| Tokarev TT-33 semi-automatic pistol | Pole Position | 2020 | The pistol's slide pulled and let go |
| Silenced Gun Sounds | Gamemaster Audio | 2018 | The pistol's shot through the suppressor |
| Sako TRG 22 | Pole Position Production | 2016 | The rifle's shot through the suppressor |
| Punch and Combat Sounds | Gamemaster Audio | 2018 | The knife through the air |
| Bones & Blood – Gore Elements | Articulated Sounds | 2018 | The knife going in |
| Mountain rivers and streams | Ivo Vicic | 2020 | The river, heard near it (`assets/sounds/ambience/river/`) |
| MOS001 WATER, Dam | Mononeshot | 2016 | The waterfall (`assets/sounds/ambience/waterfall/`) |
| Human | Airborne Sound | 2018 | Your own heartbeat while the Stalker is about (`assets/sounds/ambience/heartbeat/`) |
| HHDoors – Household Doors and Furnitures | SculpTunes | 2020 | Doors opening and closing (`assets/sounds/doors/`) |
| Squeaks and Creaks Two | Russell Gorsky | 2017 | Door and lid hinge creaks |
| Ambisonic Forest – Summer | Soundreorganized | 2018 | Ambience: single bird songs heard now and then, and a birdsong loop (`assets/sounds/ambience/`) |
| Baltic Quad Surroundings | HERZ | 2020 | Ambience: occasional gusts of wind in the pines, and a steady wind loop |

### Sounds (Kenney)

* **Asset:** [Impact Sounds](https://kenney.nl/assets/impact-sounds) by Kenney (kenney.nl), downloaded as `kenney_impact-sounds.zip`
* **Used for:** bullets hitting wood (trees, buildings, crates) and metal, container lids shutting, and some footsteps on grass, rock and wood
* **License:** CC0 1.0 (public domain)
* **Downloaded on:** 2026-10-24
* **Changes made:** the same processing as the Sonniss sounds (mono, 48 kHz, normalised, re-encoded as Ogg Vorbis).

### Voices (OpenGameArt)

* **Asset:** [Male Grunt/Yelling sounds](https://opengameart.org/content/male-gruntyelling-sounds) by HaelDB, downloaded as `yelling sounds.zip`
* **Used for:** the scavengers' cries of pain when hit and their last cries when killed (`assets/sounds/voices/`; four men, voices a-d)
* **License:** CC0 1.0 (public domain); the pack is also offered under OGA-BY 3.0, and we use it under CC0
* **Downloaded on:** 2026-10-27
* **Changes made:** each take trimmed to the cry itself (sorted by length into pain and death sets), faded out, normalised and re-encoded as mono Ogg Vorbis at 48 kHz.

### Farmhouse

The farmhouse model (`assets/models/farmhouse/`) is original to this project. It is built in code by `tools/asset_pipeline/blender/build_farmhouse.py`, with the AmbientCG textures above.

### Roadside places

The petrol station, the roadside shop, the checkpoint and the logging camp (`assets/models/gas_station/`, `convenience_store/`, `checkpoint/`, `logging_camp/`: each one model with everything that never moves, plus its doors) and the things they share (`assets/models/place_props/`: a footlocker, a toolbox, a chest freezer and a carton, each a body and a lid, and the chocolate, lemonade, crackers and condensed milk to be found there) are original to this project. They are built in code by `build_gas_station.py`, `build_store.py`, `build_checkpoint.py`, `build_logging_camp.py` and `build_place_props.py` in `tools/asset_pipeline/blender/`, with the helpers in `places.py`, from the AmbientCG textures above (most of them scaled down to 512 pixels, and tinted) and plain colours. The Poly Haven props standing in them are listed under "Roadside props" above.

### Rifle

The Karabiner 98k rifle held in first person (`assets/models/k98k/`: the rifle, its bolt, and the bolt's sleeve as separate models) is original to this project. It is built in code by `tools/asset_pipeline/blender/build_rifle.py` from the real rifle's published dimensions; its textures are baked in Blender from procedural materials (blued and polished steel, made in code) and the Wood 027 texture above. The spent 7.92×57 mm cartridge case it throws out (`assets/models/case_792x57/`) is also original: turned from the cartridge's published dimensions by `tools/asset_pipeline/blender/build_case.py`, with procedural brass baked into its textures. The practice-range training dummies are drawn from simple shapes in code, and the impact dust, holes, sparks and muzzle flash use textures generated at run time.

### Pistol, knife and attachments

The Makarov PM pistol (`assets/models/pm/`: its frame, slide, magazine and sight rail as separate models), its spent 9×18 mm case and box of rounds (`assets/models/ammo_9x18/`), the knife (`assets/models/knife/`, an NR-40 pattern scout's knife) and what can be fitted to the firearms (`assets/models/attachments/`: a red dot sight, a 4× scope, a suppressor and the rifle's sight rail) are original to this project. They are built in code from the real objects' published dimensions by `build_pistol.py`, `build_pistol_ammo.py`, `build_knife.py` and `build_attachments.py` in `tools/asset_pipeline/blender/`, with the rifle's helpers; their textures are baked in Blender from procedural materials made in code, plus the Wood 027 texture above for the knife's grip.

### Shaders

`assets/shaders/` are original to this project. The tone-mapping curve is Krzysztof Narkowicz's well-known ACES approximation, and the triplanar rock normals use the "UDN" blend described by Ben Golus.

### Title screen

The picture behind the main menu (`assets/textures/title/title.png`) is original to this project: a screenshot taken in the game itself, lit by `data/title_scene.json` (the command is in the README). The menu's lettering is Palatino Linotype, read from the fonts installed with Windows when the game runs (Arial, likewise, for the rest of the interface, and where Palatino is missing); no font file is downloaded or included in the repository.

### Lamps and fires

The street lamps (`data/locations/street_lamp.json`: boxes), the lights at the places, their glow and the flames of the fires are original to this project: made in code (`src/render/Renderer.cpp`, `assets/shaders/lighting.glsl`), with no downloaded textures or models.

## AI Disclosure

| Model | Date | Description of usage |
| --- | --- | --- |
| claude-opus-5-5 | 2026-10-09 | I used the model to create the 2 example states and 2 entities for CP2. It was also used to set up the raylib and CMake files and logged raylib install in ATTRIBUTION.md. Lastly it updated README.md |
| claude-opus-5-5 | 2026-10-21 | I used the model to add a movable player that collides with the enviorment as well as interactable objects such as doors and containers, lastly it moved data/settings to the \data file |
| claude-opus-5-5 | 2026-10-22 | I used the model to add differnet regions to the map, add more assets, and fog. It also updated attribution.md with the asset information |
| claude-opus-5-5 | 2026-10-22 | I used the model to create a farmhouse in blender using blender mcp, then loaded the farmhouse, new car, containers, and feild clutter assets and are now in the world |
| claude-opus-5-5 | 2026-10-24 | I used the model to create a first weapon model (Kar98) and implement impacts, weapon animations (reload, sway, shoot), as well as audio into the game |
| claude-opus-5-5 | 2026-10-25 | I used the model to create a bullet casings for the Kar98 and eject physics during reload |
| claude-opus-5-5 | 2026-10-26 | I used the model to add a health system including bleeding and fractures, a death "animation", and a death screen. |
| claude-opus-5-5 | 2026-10-27 | I used the model to overhaul many of the animations, add pathing to the AI, AI behavior including: finding cover, combat, and searching. It lastely added new audio such as grunts. |
| claude-opus-5-5 | 2026-11-05 | I used the model to implement item definitions, inventory, looting, designated save locations, and save/load. I also had it update some AI behaviors. |
| claude-opus-5-5 | 2026-11-19 | I used the model to implement group behavior between the enemies. |
| claude-opus-5-5 | 2026-11-20 I used the model to limit chase distance of enemies and began stalker enemy. |
| claude-fable-5-2 | 2026-11-28 | I used the model to give the stalker its ambush, knife attack, and breaking off when it is hurt or seen. |
| claude-fable-5-2 | 2026-11-29 | I used the model to set how often the stalker appears and add its sound cues. It also added a pistol, a knife, weapon attachments (red dot, scope, suppressor), more nature (river, waterfall, cliffs, more plants and trees), and four new places (petrol station, shop, checkpoint, logging camp), and updated attribution.md with the new assets and sounds. |
| claude-fable-5-2 | 2026-11-30 | I used the model to finish the stalker (hiding in the forest, its black cloak and mask model, saving, heartbeat) and to start the vertical slice: a starting hut, a way out with an end screen, notes that lead from place to place, and small places to find. |
| claude-fable-5-2 | 2026-12-01 | I used the model to make the map 1.8 times bigger, limit how far a gunshot alerts enemies, add a compass, add unguarded places with notes, add the perimeter fence with locked gates and keys, autosave on entering buildings, and rework when the stalker appears and when it can be hurt. |
| claude-fable-5-2 | 2026-12-02 | I used the model to move the scope to the farmhouse, make the inventory five slots wide and scrollable, and add these rows to attribution.md. |
| claude-fable-5-2 | 2026-12-02 | I used the model to make a new title screen (a picture of the stalker at dusk taken in the game, a new menu layout and lettering), name the game Checkpoint, set the region at dusk, and add street lamps, lights at the buildings and camps, and fires with flames. It also added two debug keys (move very fast, and make the stalker turn up or attack). |
| claude-Opus-5-5 | 2026-12-07 | I used the model to create the architecture.md based on a more broad GDD that I designed and followed, development.md, and playtest-notes.md |