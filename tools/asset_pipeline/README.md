# Asset pipeline

Turns third-party downloads into the game-ready files in `assets/`, the same way every time.

```bat
python tools/asset_pipeline/pipeline.py list            &:: what is listed, and what is missing
python tools/asset_pipeline/pipeline.py fetch [names]   &:: download into assets_src/ (skips what is there)
python tools/asset_pipeline/pipeline.py build [names]   &:: assets_src/ -> assets/
python tools/asset_pipeline/pipeline.py all [names]     &:: fetch, then build
```

Needs Python 3 (standard library only) and, for models, Blender 4.2 or newer. Blender is found on `PATH` or under `C:\Program Files\Blender Foundation`, and runs in the background, so it doesn't need to be open.

## Files

* **`assets.json`**: every asset, where it comes from and how to process it. Add new assets here, and list them in `ATTRIBUTION.md` too.
* **`assets.lock.json`**: the SHA-256 of every download, recorded the first time. A later download that differs is an error.
* **`blender/export_model.py`**: the Blender half. It writes one glTF file per level of detail.
* **`build/`**: temporary settings files passed to Blender (git-ignored).

## Kinds of asset

**`ambientcg-texture`**: an AmbientCG material at a resolution such as `1K-JPG`. The download size is checked against AmbientCG's listing, then the colour, OpenGL normal, roughness and ambient-occlusion maps are copied to `assets/textures/<name>/<name>_<map>.jpg`. With `"sourceOnly": true` nothing is copied: the textures are only used by a built model, which carries its own copies.

**`built-model`**: a model made from code by a Blender script in `blender/` (`"script"`), such as `build_farmhouse.py`. The script gets the AmbientCG download folder as `TEXTURES`, and its `outputs` work like a Poly Haven model's. Object names can use wildcards (`"door_*"`), and an output can `exclude` objects. A material carrying a `game_tint` custom property (RGBA) gets it as its glTF colour factor, so one texture can be used painted or darkened. The script can also be run in an open Blender, through the MCP add-on, to preview it.

**`polyhaven-model`**: a Poly Haven model as `.blend` or glTF at a resolution such as `1k`, checked against Poly Haven's MD5 checksums. Each entry in `outputs` becomes a model in `assets/models/<name>/`:

* `objects`: the source objects making up the model. Leave it out to use all of them.
* `pivot`: `origin` puts the first object's origin at (0, 0, 0). `base` puts the middle of the model's bottom there, so it stands on the ground. `[x, y, z]` puts that point (in the source's Blender coordinates) there, e.g. a lid's hinge.
* `levels`: most detailed first. Each level can use:
  * `{"objects": [...]}`: these source objects, for when the source has its own lower-detail meshes.
  * `{"decimate": 0.25}`: keep that fraction of the triangles.
  * `{"thin": {"materials": [...], "keep": 0.3}}`: keep only that share of the connected clusters of those materials' faces. This is for foliage cards, which decimation breaks apart; whole twigs disappear instead.
  * `"protect": [...]`: materials that `decimate` leaves alone. It defaults to the thinned ones. Thin branches need protecting too, because they collapse into flat triangles.

  These combine, and a level can also give a `file` name.

The Blender step makes every model work with the game:

* Materials become plain PBR (colour, roughness, normal map), traced from the source's node setup. A separate transparency image is packed into the colour image's alpha.
* Vertex colours are removed, and a geometry-nodes `UVMap` attribute becomes a real UV map.
* Duplicate vertices are welded before decimating.
* Meshes are split into pieces of fewer than 55,000 vertices, because raylib uses 16-bit indices.
* Tangents are exported for normal mapping, and textures without transparency are saved as JPEG at quality 92.

Building a model replaces its whole `assets/models/<name>/` folder.
