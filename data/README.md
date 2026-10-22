# Game data

Everything the world is built from, as plain data: no behaviour lives here.

* **`*.h`**: tuning values compiled into the game, as plain structs (player, interaction, rendering), plus `RegionData.h` and `TerrainGeneratorData.h`, which describe what the JSON files below hold once loaded.
* **`assets.json`**: the asset catalogue. Every model and terrain material the game can use, with levels of detail, draw distances and colliders. Region and location files refer to these by name.
* **`regions/<name>/region.json`**: a playable region. It sets the terrain (heightmap, splatmap, layer materials), the playable area, the spawn point, placed locations, roads, wetlands and scatter rules, plus a `generator` section used only by `region_tool`.
* **`regions/<name>/height.png`, `splat.png`**: the terrain images the game loads. `preview.png` is a top-down picture for reference only.
* **`locations/*.json`**: handcrafted places (the farmhouse) as lists of objects, placed into regions by `region.json`.

The JSON files allow `//` comments. Distances are in metres. Angles are in degrees, and yaw 0 faces north (−Z). Positions in a region are `[x, z]`; positions inside a location are `[x, y, z]` relative to the location's origin, which sits on the ground. Unknown keys are reported as warnings in `logs/game.log`, which catches typos. Missing or mistyped values stop the region from loading, and the error names the file and the field, e.g. `locations/farmhouse.json: objects[3].size: expected 3 numbers`.

## Terrain

The heightmap is a 16-bit greyscale PNG with one pixel per metre: black is the region's `minHeight` and white its `maxHeight`. The splatmap is an RGB PNG covering the same ground. Red, green and blue say how much of terrain layers 1–3 (grass, mud, rock) cover each point, and whatever is left is layer 0 (forest floor), so black means all forest floor.

Both images are made by the region tool from the `generator` section (noise, hills, ridgelines) together with the region's roads, wetlands and locations:

```bat
cmake --build --preset release
build\tools\Release\region_tool.exe regions/sample_region/region.json
```

The tool levels the ground under locations and along roads, sinks wetlands, paints the layers (rock on steep slopes and ridge crests, grass in meadows, along road verges and around locations, mud in wetlands and on roads) and reports how many objects each scatter rule places. It is deterministic: the same file always gives the same images.

Both images can also be touched up by hand in Krita, GIMP or Photoshop; keep the heightmap 16-bit greyscale. Running the tool again overwrites hand edits, so make generator changes first.

## Scattering

Scatter rules place trees, rocks, logs, stumps and ferns from the region's fixed seed, so the same region always gets the same forest. Rules run in order: trees first, then smaller things fill the gaps. For each rule:

* `density`: objects per 100 m² where conditions are ideal.
* `spacing`: the minimum distance between objects of the same rule. `footprint` is the radius other rules keep clear of.
* `layerWeights`: how much each terrain layer suits the rule (forest floor, grass, mud, rock).
* `maxSlope`: the steepest ground allowed, as rise per metre.
* `scale`: the random size range. `sink` pushes objects into the ground (more on slopes), so nothing floats. `baseRadius` is the spread of an object's base (a tree's roots): it rests on the lowest ground under that circle, so no side hangs in the air on a slope. `alignToGround` tilts objects to follow the slope.

Nothing is placed on roads, in standing water, or inside a location's `clearRadius`. Models get their collider from `assets.json`, scaled with the object.

## Grass

The `grass` section has one entry per terrain layer (forest floor, grass, mud, rock):

* `density`: tufts per square metre.
* `mix`: how they divide between the four kinds of tuft (short, tall, dry, flowering).

Grass is drawn only near the player and shrinks away at the edge of that range. It never grows on roads (beyond their verges), in standing water, or under anything solid. The tufts themselves (blade counts, heights, colours), the draw range and the wind are set in `GrassSettings` in `RenderTuning.h`.

## Fog

The `fog` section sets the overall haze (`color`, `density`, `heightFalloff`) and a low ground mist that collects in valleys and over wetlands:

* `mistDensity`: how thick the mist is (0 turns it off).
* `mistHeight`: the world height where it is thickest.
* `mistFalloff`: how quickly it thins above that height.
* `mistPatchSize`, `mistWindSpeed`, `mistWindDirection`: the size of its drifting patches, and their speed and direction.

Any value left out keeps the default from `Lighting` in `RenderTuning.h`.

## Locations

A location is a list of objects:

| `type` | `position` is | Other fields |
| --- | --- | --- |
| `box` | the centre | `size`, `rotation` or `yaw`, `color`, `solid` (tilted boxes are never solid), `visible` (`false` = collision only, e.g. the walls of a modelled building) |
| `model` | the model's origin | `model` (from `assets.json`), `yaw`, `scale`, `solid` |
| `door` | the bottom of the hinge edge | `size` (the panel extends along +X), `yaw`, `color`, `openAngle`, `model` (drawn with this model, whose origin is the middle of its hinge edge, instead of a box) |
| `container` | the centre of the bottom face | `size` (the body, without its lid), `yaw`, `color`, `contents` as `[item, quantity]` pairs, `model` (the body is drawn with this model and the lid with `<model>_lid`, whose origin is its hinge), `hinge` (where the lid turns, relative to `position`; by default the middle of the body's top back edge. Put it on the lid's own back bottom edge, or the open lid floats away from the body) |

`flattenRadius` and `flattenBlend` tell the terrain generator how much ground to level for the location, and `clearRadius` keeps scattered objects away.
