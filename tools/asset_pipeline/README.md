# Asset pipeline

Turns third-party downloads into the game-ready files in `assets/`, the same way every time.

```bat
python tools/asset_pipeline/pipeline.py list            &:: what is listed, and what is missing
python tools/asset_pipeline/pipeline.py fetch [names]   &:: download into assets_src/ (skips what is there)
python tools/asset_pipeline/pipeline.py build [names]   &:: assets_src/ -> assets/
python tools/asset_pipeline/pipeline.py all [names]     &:: fetch, then build
```

Needs Python 3 (standard library only), Blender 4.2 or newer for models, and ffmpeg for sounds (`winget install Gyan.FFmpeg`). Blender is found on `PATH` or under `C:\Program Files\Blender Foundation`, and runs in the background, so it doesn't need to be open. ffmpeg is found on `PATH` or where winget installs it.

## Files

* **`assets.json`**: every asset, where it comes from and how to process it. Add new assets here, and list them in `ATTRIBUTION.md` too.
* **`assets.lock.json`**: the SHA-256 of every download, recorded the first time. A later download that differs is an error.
* **`blender/export_model.py`**: the Blender half. It writes one glTF file per level of detail.
* **`build/`**: temporary settings files passed to Blender (git-ignored).

## Kinds of asset

**`ambientcg-texture`**: an AmbientCG material at a resolution such as `1K-JPG`. The download size is checked against AmbientCG's listing, then the colour, OpenGL normal, roughness and ambient-occlusion maps are copied to `assets/textures/<name>/<name>_<map>.jpg`. With `"sourceOnly": true` nothing is copied: the textures are only used by a built model, which carries its own copies.

**`built-model`**: a model made from code by a Blender script in `blender/` (`"script"`), such as `build_farmhouse.py` or `build_rifle.py`. The script gets the AmbientCG download folder as `TEXTURES`, and its `outputs` work like a Poly Haven model's. Object names can use wildcards (`"door_*"`), and an output can `exclude` objects. A material carrying a `game_tint` custom property (RGBA) gets it as its glTF colour factor, so one texture can be used painted or darkened. A material marked `game_ready` is exported exactly as the script made it: `build_rifle.py` bakes its procedural Cycles materials (on the GPU when there is one, about a minute) into texture atlases with colour, normal, and occlusion/roughness/metal maps, and marks the results so (set `BAKE = False` in the script to skip baking when previewing). The rifle's finish (how square the stock is, how glossy the wood and steel are, how rounded the edges look, dents and pitting) is set by the named values at the top of `build_rifle.py`. `build_case.py` makes the rifle's spent cartridge case the same way, using `build_rifle.py`'s helpers (which is why that script only builds the rifle when run by the exporter); `CASE_FINISH` at its top switches between brass and the lacquered steel of many wartime German cases. The script can also be run in an open Blender, through the MCP add-on, to preview it.

**`sonniss-sound`**: one recording from a Sonniss GDC Game Audio Bundle: `bundle` (the year), `part` (which zip) and `member` (its path in the zip). The bundles are multi-gigabyte zips, so only that recording is read out of its zip with HTTP range requests and checked against the zip's CRC-32. Clips are then cut from it (see below). The Sonniss license is not CC0: read the note in `ATTRIBUTION.md` before making the repository public.

**`kenney-sound`**: a CC0 audio pack from kenney.nl (`url` of its zip); each clip names its `file` in the pack.

Sound clips are made by ffmpeg and written to `assets/sounds/<output>/<clipName>_NN.ogg` (Ogg Vorbis, 48 kHz). Each entry has a list of `clips`:

* `{"start": 2.85, "length": 0.42}`: a stretch of the recording, in seconds. Leaving out `length` takes the rest of the file.
* `{"auto": {"count": 8, "length": 2.8, "threshold": -20, "minGap": 2.5}}`: finds the clearest onsets (where the sound rises past `threshold` dB below the loudest moment, at least `minGap` seconds apart, optionally between `from` and `to`) and cuts up to `count` clips starting there. This splits takes of single shots, footsteps or impacts without listing every time by hand.
* `{"start": 30, "length": 120, "loop": true}`: crossfades the end into the start (using the recording that follows), so ambience repeats without a seam.

`channels` (1 = mono, for sounds placed in the world; 2 = stereo), `peak` (dBFS each clip is normalised to; -6 by default, leaving headroom for the encoder's overshoot), `fadeIn`, `fadeOut`, `quality` and `filter` (an FFmpeg audio filter chain applied before normalising, e.g. `"bass=g=8:f=110,volume=14dB,alimiter=limit=0.5"` to make a gunshot fuller and louder, or `"highpass=f=250"` to take the rumble out of wind) can be set for the whole entry or per clip. Peaks are measured in floating point at the output sample rate. Several entries can write into one folder with different `clipName`s; the game uses every clip in a folder as a variation.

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
