# Game data

Everything the world is built from, as plain data: no behaviour lives here.

* **`*.h`**: tuning values compiled into the game, as plain structs (player, interaction, rendering), plus `RegionData.h` and `TerrainGeneratorData.h`, which describe what the JSON files below hold once loaded.
* **`assets.json`**: the asset catalogue. Every model and terrain material the game can use, with levels of detail, draw distances and colliders, and the animated characters (people): each is one glTF `file` with its mesh, skeleton and animation clips, plus the names of its ankle and toe bones (`leftAnkle`, `leftToe`, `rightAnkle`, `rightToe`), from which the game measures how fast each walking clip moves so the feet keep pace with the ground. A character that is to hold a rifle (and the player's own body) also names the bones it is posed by: its `spine` (from above the hips up to the chest), `neck`, `head`, and each arm's collarbone, upper arm, forearm and hand (`leftArm`, `rightArm`; the fingers are found from the hands), plus where its right `eye` is in the head bone's space, which is put at the player's camera. Region and location files refer to these by name.
* **`regions/<name>/region.json`**: a playable region. It sets the terrain (heightmap, splatmap, layer materials), the playable area, the spawn point, where the Stalker starts (`stalker`: its `position` and the character `model` it is; its senses and behaviour are the `stalker` section of `enemies.json`), placed locations (each with the `route` its scavengers' group walks, if any: stops `[x, z]` in the region, then home again, staying `routeWait` seconds at each), roads, wetlands, rivers and scatter rules, plus a `generator` section used only by `region_tool`.
* **`regions/<name>/height.png`, `splat.png`**: the terrain images the game loads. `preview.png` is a top-down picture for reference only.
* **`locations/*.json`**: handcrafted places (the farmhouse, the practice range, a scavengers' camp in the forest, the hunter's hut with its cot, the safe location; and four roadside places, each one model with invisible boxes for what is solid: a petrol station, a shop, a checkpoint that sits on the road, and a logging camp; the comment at the top of each says which side faces the road and how far back to put it) as lists of objects, placed into regions by `region.json`. Doors, containers, characters and rests are named in saves by the location's file name and their type and number in it (`farmhouse/container1`), or by an `id` given to them (`hunters_hut/cot`): give one to anything a save already names before adding others of its type ahead of it in the file, or old saves will not find it.
* **`weapons.json`**: the weapons (`rifle`, the Karabiner 98k; `pistol`, the Makarov; `knife`) and what can be fitted to them (`attachments`: `red_dot`, `scope_4x`, `suppressor`). Each weapon has a `kind` (`bolt`: worked by hand and loaded a round at a time; `semi`: fires each pull and changes its magazine, with `magazineOutTime`, `magazineInTime`, `rackTime` and where the magazine is drawn to, `magazineDraw`; `melee`: no rounds, a thrust taking `strikeTime` that lands `strikeAt` of the way through on whoever is within `reach`), the prefix of its `sounds` in `sounds.json`, its model's own layout (`boreHeight`, `muzzleZ`, `caseExit`, `boltTravel`: the bolt's or slide's), where it sits from the eye (`aimOffset`, `hipOffset`, `gripPivot`), whether both hands hold it (`twoHanded`); its `hands` are grips (`wrist`, `fingers`, `palm`, `elbow`, joint angles `curl`/`index`/`ring`/`pinky`/`thumb`; `thumbAim` points the thumb's first bone, in the hand's own frame (along the fingers, across towards the index finger, the way the palm faces), and the rest of it then closes round the grip by `thumb`'s second and third angles, or, with `thumbTip`, points that way instead: a thumb laid over the fingers of an empty fist; `spread` is how far the fingers fan apart, 1 as the skeleton has them and 0 side by side), and a one-handed weapon's `free` grip is where the empty left hand is kept, in the view's frame (x right, y up, -z ahead), and what it takes (`attachments`, a list of keys; a sight's mount is at `opticMount` on the `opticRail` model, drawn only with a sight). An attachment names its `item` and `model`; a sight has its `zoom`, where its line of sight and rear lens are (`axisHeight`, `eyepieceZ`), how far behind that the eye sits aiming (`eyeRelief`; 0: wherever the weapon's own sights put it), and how much longer it takes to bring up and how much more it wavers (`aimTimeScale`, `swayScale`); the suppressor its `length` and what it does to the shot (`noiseScale`, `velocityScale`, `recoilScale`). For the rifle as before: the player's rifle (ammunition, ballistics, accuracy, recoil, handling times, the spent case it throws out, and where the `hands` hold it: on the grip, under the fore-end, on the bolt knob and loading, each as a wrist position in the rifle's own frame with the way the fingers point, the palm faces and the elbow points, and how far the finger joints bend, and the `wounds` its bullets give: the chances, 0 to 1, of a light or heavy bleed and of breaking a limb hit) and the practice targets. The fields are explained in `CombatData.h`.
* **`enemies.json`**: the scavengers: how they notice the player (`perception`: field of view, how quickly they spot someone at a distance, how much standing still, crouching or running changes that, how little of someone must show through the fog for them to be made out at all (`minClarity`; the fog is the region's own, as drawn), what they hear, how what they know of where the player is gets less sure with time and when something new is believed over it (`driftSpeed`, `maxUncertainty`, `toldError`, `teammateShotError`, `leadTime`), how long they remember) how the members of a group work together (`group`: `shareRadius`, how near one must be to another to pass on what it knows; how they travel together, how long they stay at home and at each stop of their round, how they regroup after a disturbance, how far ahead the scout walks and how far round the flanker goes, and what share of it must be lost before it falls back home, and from how far), and how they behave (`behaviour`: how far they wander, how quickly they react and aim and how far off their aim starts and ends up (and how much worse it is at a figure half lost in the fog, `fogAimError`), shots before taking cover, where they look for cover, how long they hide and look out, how they search, when they fall back hurt, and the rounds they carry), what else they carry (`carried`: how many `slots`, and `items`, each an `item` key with a `count`, a number or `[least, most]`, and a `chance`; found on the body) and what they say (`voice`: the voices they speak with, in turn, and how likely each line is; a line is the sound `voice_<voice>_<line>` in `sounds.json`). The fields are explained in `EnemyData.h`.
* **`items.json`**: everything that can be picked up and carried: each item's `key` (how data files and saves name it, so it must never change once used), `name` and `description`, its `kind` (`ammunition`, `weapon`, `medical`, `food`, `document` or `attachment`: something fitted to a weapon, linked to `weapons.json`'s attachment that names it), how many fit in one inventory slot (`stackSize`), the `model` it is drawn with where it lies (from `assets.json`, scaled by `modelScale`), and what it does: for medical supplies and food the `useTime` and what they stop, set, heal or give (`stopsLightBleeding`, `stopsHeavyBleeding`, `setsFracture`, `heals`, `energy`, `hydration`), a weapon's `ammunition` (an item key; none for a knife), a document's `text`; and, in `inventory`, what the player carries: how many `slots` (each holds one stack, as many as an item's `stackSize`), the `weapon` in their hands, and what they `start` with (`["item key", quantity]` pairs). The fields are explained in `ItemData.h`.
* **`health.json`**: people's body-part health (the player's and the characters'): each of the seven `parts` (`head`, `thorax`, `stomach`, `leftArm`, `rightArm`, `leftLeg`, `rightLeg`, all required) with its `health`, whether it is `vital` (destroyed, it kills), its `spreadScale` (once destroyed, damage to it is shared among the other parts, scaled by this) and its `hitRadius` (how thick its hit zones round the bones are, in metres); how fast `bleeding` drains and when it stops by itself; how `fall`s hurt the legs; the `effects` of injured legs and arms; and the `needs`, hunger and thirst (energy and water to start with, how fast they run down, when a person is hungry or thirsty and what that does, and the health lost once either runs out). The fields are explained in `HealthData.h`.
* **`sounds.json`**: every sound the game plays, by name, the looping ambience and the occasional ambient sounds. See [Sounds](#sounds) below.

The JSON files allow `//` comments. Distances are in metres. Angles are in degrees, and yaw 0 faces north (−Z). Positions in a region are `[x, z]`; positions inside a location are `[x, y, z]` relative to the location's origin, which sits on the ground. Unknown keys are reported as warnings in `logs/game.log`, which catches typos. Missing or mistyped values stop the region from loading, and the error names the file and the field, e.g. `locations/farmhouse.json: objects[3].size: expected 3 numbers`.

## Terrain

The heightmap is a 16-bit greyscale PNG with one pixel per metre: black is the region's `minHeight` and white its `maxHeight`. The splatmap is an RGB PNG covering the same ground. Red, green and blue say how much of terrain layers 1–3 (grass, mud, rock) cover each point, and whatever is left is layer 0 (forest floor), so black means all forest floor.

Both images are made by the region tool from the `generator` section (noise, hills, ridgelines) together with the region's roads, wetlands and locations:

```bat
cmake --build --preset release
build\tools\Release\region_tool.exe regions/sample_region/region.json
```

**Rivers** (`rivers`): each is a line of `points`, `[x, z, water level]` from its source down (the level must never rise), with a `width` bank to bank, a `depth` mid-stream and a `bank`, the distance either side over which the ground is brought down (or, where the land is lower than the water, up) to the water's edge. Where the level drops sharply between two points close together the river falls: a waterfall. The game draws a fall as a sheet of water thrown clear of the lip (it lands a couple of metres beyond the foot, with white water below it), and nothing is scattered in or beside one. Rivers are cut last, so one cuts through a road, which keeps its height right up to the channel: put a bridge there (`locations/bridge.json`; a location with `flattenRadius` 0 fills nothing in). The bed is painted as stones (rock) and the water's edge as mud. The game draws the water as a ribbon along the course and plays its sound from the nearest of it (`ambience` entries with an `emitter` in `sounds.json`).

**Escarpments** (the generator's `cliffs`): the ground to the left of each line of `points` (as it runs from its first point to its last) stands `height` higher than the ground to its right, the step `width` metres across (narrow: a cliff), its edge wandering by `roughness` metres, and the whole dying away over `taper` metres towards either end, where the high ground can be walked up to.

The tool levels the ground under locations and along roads, sinks wetlands, cuts rivers, paints the layers (rock on steep slopes and ridge crests, grass in meadows, along road verges and around locations, mud in wetlands and on roads) and reports how many objects each scatter rule places. It is deterministic: the same file always gives the same images.

Both images can also be touched up by hand in Krita, GIMP or Photoshop; keep the heightmap 16-bit greyscale. Running the tool again overwrites hand edits, so make generator changes first.

## Scattering

Scatter rules place trees, rocks, logs, stumps and ferns from the region's fixed seed, so the same region always gets the same forest. Rules run in order: trees first, then smaller things fill the gaps. For each rule:

* `density`: objects per 100 m² where conditions are ideal.
* `spacing`: the minimum distance between objects of the same rule. `footprint` is the radius other rules keep clear of.
* `layerWeights`: how much each terrain layer suits the rule (forest floor, grass, mud, rock).
* `maxSlope`: the steepest ground allowed, as rise per metre. `minSlope`: the flattest (rock faces want steep ground). `faceDownhill`: the model's front (+Z) is turned to look down the slope and its foot stands on the ground under its front, so a rock face is set into a bank and faces out of it.
* `area`: `[x, z, radius]`, only within that circle (thinning out over the last `areaBlend` metres, 15 by default): a stand of old trees, a thicket. `first`: placed before every rule without it, wherever it is in the list, so it takes the ground it wants and the ordinary forest fills in round it (the sample region's "old wood", the Stalker's ground, is five such rules; the generator's `painting.woods`, a list of `[x, z, radius]`, keeps meadow out of it).
* `scale`: the random size range. `sink` pushes objects into the ground (more on slopes), so nothing floats. `baseRadius` is the spread of an object's base (a tree's roots): it rests on the lowest ground under that circle, so no side hangs in the air on a slope. `alignToGround` tilts objects to follow the slope.

Nothing is placed on roads, in water (wetlands and rivers), or inside a location's `clearRadius`. Models get their collider from `assets.json`, scaled with the object. A model there may also have a `screen` (`radius`, `height`): thick enough to hide someone behind it though it stops nobody and no bullet (bushes, young firs). The Stalker counts these as hiding places and as blocking its view; scavengers' sight does not use them yet.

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
| `box` | the centre | `size`, `rotation` or `yaw`, `color`, `solid` (tilted boxes are never solid), `visible` (`false` = collision only, e.g. the walls of a modelled building), `material` |
| `model` | the model's origin | `model` (from `assets.json`), `yaw`, `scale`, `solid`, `material` (overrides the catalogue's) |
| `door` | the bottom of the hinge edge | `size` (the panel extends along +X), `yaw`, `color`, `openAngle`, `model` (drawn with this model, whose origin is the middle of its hinge edge, instead of a box) |
| `container` | the centre of the bottom face | `size` (the body, without its lid), `yaw`, `color`, `contents` as `["item key", quantity]` pairs (keys from `items.json`) in `slots` slots (default 8, or as many as the contents need), `model` (the body is drawn with this model and the lid with `<model>_lid`, whose origin is its hinge), `hinge` (where the lid turns, relative to `position`; by default the middle of the body's top back edge. Put it on the lid's own back bottom edge, or the open lid floats away from the body) |

| `rest` | the centre of the bottom | `size` (the box that is solid and looked at), `yaw`, `model` (drawn with it; otherwise a box of `color`), `radius` (the safe location round it, default 3 m), `id`. Somewhere to rest: looked at and E pressed, it saves the game (unless the scavengers are hunting the player) |
| `item` | where it rests | `item` (a key from `items.json`), `quantity` (default 1), `yaw` or `rotation`. Something lying there to be picked up, drawn with the item's model; aim at it (no collider: it is never in the way) |
| `target` | where it stands | `yaw`. A straw training dummy on a post (its front faces +Z): two rifle hits to the body or one to the head knock it down, and it stands back up a few seconds later (set in `weapons.json`) |
| `character` | where it stands | `model` (a character from `assets.json`), `yaw` (its front faces +Z), `crouched`, `armed` (carries a rifle like the player's, held as its animation carries one), `patrol` (points `[x, z]` in the location's own coordinates: it walks from where it stands to each in turn and round again, finding its own way between them on the navigation grid, opening doors, and waiting a few seconds at each) with `run` to run it, or `walkRadius` with `walkSpeed` (metres per second) to walk round a circle that passes through `position`, curving to its left. With `enemy`, it is a scavenger (armed; see `enemies.json`), one of the location's group unless `group` names another, with a `role` in it (`leader`, `scout`, `flanker` or `rifleman`, the default; with no leader named the first placed leads): it notices the player and fights, and without a `patrol` it wanders round where it stands; killed, it stays dead and drops its rifle. Otherwise it is a test fixture: it can be shot (body-part health from `health.json`), and gets back up 10 s after being killed |

Every object can also have:

* `onGround`: `true` stands it on the terrain directly under it, with `position.y` as the height above that, rather than at the location's ground height. Use it in long locations where the ground rises and falls; targets and characters always do this.
* `material`: what its collider is made of, which picks the sound and look of bullet impacts and footsteps: `dirt`, `forest`, `grass`, `mud`, `rock`, `wood`, `metal` or `flesh`. Boxes, doors and containers are `wood` unless they say otherwise. In `assets.json`, a model's `collider` can have a `material` too (trees, logs and buildings are wood, rocks are rock, the car is metal). The terrain's material comes from its layers: forest floor, grass, mud, rock.

A model's `collider` only stops characters. Bullets (and other rays) hit the model itself: the opaque triangles of its most detailed level, so they strike a rock's real surface and a tree's trunk and branches but pass through needles and leaves (alpha-blended or alpha-masked materials). Movable things (doors, lids, targets) use their simple shapes for both.

`flattenRadius` and `flattenBlend` tell the terrain generator how much ground to level for the location, and `clearRadius` keeps scattered objects away.

## Sounds

`sounds.json` names every sound gameplay can ask for. Each one either plays a clip from its `folder` (every `.ogg` there is a variation, picked at random but never the same twice in a row), or is a group of `layers` played together. The rifle shot is three layers that take over from one another with distance: the crack close up, the shot rolling over open ground, and the dull report from far away.

* `volume`, `pitch` and `volumeVariation`: the volume, and random ranges per play.
* `minDistance`, `maxDistance`, `rolloff`: full volume within `minDistance`, then falling off as in open air (-6 dB per doubling of distance with `rolloff` 1), fading to silence before `maxDistance`.
* `fade`: four distances for a layer: silent before the first, full volume from the second, fading out from the third and silent beyond the fourth.
* `delayed`: distant sounds arrive after the time sound takes to travel (`speedOfSound`, 343 m/s), so a shot 350 m away is heard a second after the muzzle flash. Switch it off for sounds that should always feel immediate.
* `voices`: how many copies of each clip can play at once.
* `duckAmbience`: how far (0–1) the ambience dips when the sound is heard at full volume, as ears do after a gunshot. It comes back over `duckRecovery` seconds (set once, at the top of the file). Quieter, more distant plays dip it less.

`ambience` lists looping background sounds (`file`, `volume`): the summer birdsong, kept low, and running water. One with an `emitter` is heard only near wherever the game says that emitter is: `river` (the nearest of a river's course) or `waterfall` (the nearest fall), at full volume within `nearDistance` metres and gone `range` metres beyond, from its side. `stalked` and `attacked` are wherever you are while the Stalker is about, or coming at you (your own heartbeat); `fade` is how fast such a loop comes up and dies away (volumes per second, 1.5 by default). `ambientEvents` lists sounds that happen now and then (at the moment only the gusts of wind):

* `sound`: one of the sounds above.
* `interval`: seconds from one to the next, picked at random in this range.
* `distance` and `height`: where it is heard from, in a random direction around the player (a bird in the trees). Without a distance it is heard all around, like the wind.
* `repeat`, `repeatGap` and `pitch`: a singer sings this many phrases (a random number in the range) from the same place at the same pitch, this many seconds apart, before the next one starts somewhere else.
* `hush`: seconds it stays silent after a loud sound (one that dips the ambience by 30% or more, such as the player's own shot): the birds go quiet after a gunshot.

Gameplay builds some names from surface materials: `footstep_<material>`, `impact_<material>` and `casing_<material>`, so every material needs one of each. The player's own sounds (footsteps, the rifle) are heard centred at full volume; everything else is placed left or right, fades with distance and is slightly quieter behind the listener. The clips themselves are made by the asset pipeline (`tools/asset_pipeline`). A test checks that every sound has clips on disk.
