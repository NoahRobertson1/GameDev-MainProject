# Postmortem: Checkpoint

> **First draft.** Written from my notes on what went well and what did not, filled out with the specifics from the project's history. To be revised.

*Checkpoint* is a first-person survival horror game: cross a forest region at dusk, get a gate key from one of the places armed scavengers hold, and leave through the army checkpoint in the south, while a figure in a black coat follows you. It was built over about ten weeks (late September to early December 2026) in C++20 with raylib, across nine milestones. A run takes 10–15 minutes.

## Three things that went well

### 1. AI did the building, so I could spend my time on direction

All of the code was written by an AI model (Claude, through Claude Code), working one milestone step at a time and stopping after each step for me to play it. That split worked better than I expected. The model set up a sensible baseline for each system, and for the look of the game, and my job became the part I actually care about: playing it, saying what felt wrong, and making the creative and balancing calls.

What made it work:

* **Small steps with a pause after each.** Every milestone was broken into steps (for example: perception, then behaviour, then enemy sounds), and I tried each before the next began. Problems were caught while they were one step old.
* **Everything tunable lives in data files.** Speeds, ranges, damage, where items lie and where places stand are JSON in `data/`. Most of my balancing requests were a number changing, not a rewrite.
* **Tests that play the game.** The simulation runs without a window, so there are unit tests that run a whole firefight or half an hour of being stalked in under a second. By the end there were over 300 of them, and they caught regressions I would never have found by hand.
* **Development switches for everything.** Flags and keys to start anywhere, hold any weapon, make scavengers ignore me, summon the Stalker, or cross the map at six times running speed made it quick to check one thing.
* **I could describe a mood and get a starting point.** The clearest case was the title screen. I asked for the Stalker standing and watching the camera, with freedom over time of day and lighting. The result was a dusk scene on a misty road that I liked enough to ask for the whole game to be lit that way, with street lamps and lights at the buildings.

Where I had to step in was mostly taste. Two examples: the first plan for the Stalker was an honest simulation that only knew what it saw and heard, and I overruled it, because realism is not the same as immersion and I wanted real, frightening ambushes. And when the model spent several rounds adjusting how the hand held the knife from screenshots, I asked for a tool so I could pose the fingers myself.

### 2. The game is fair, the fights are fun, and it is not too easy

Everything in the game has a counter, and I think that is why it feels fair:

* **Scavengers only know what they have seen, heard or been told.** They see through the same fog I do, so I can break contact. They hear shots, so a suppressor matters. Thickets hide me from them just as they hide the Stalker from me.
* **Every guarded place has more than one way through.** The camp under the cliff empties when its four men walk their round, and a notebook tells you so. The checkpoint can be fought through, or avoided entirely by the loggers' cutting if you take the other key.
* **The Stalker follows rules you can learn.** It leaves when you look at it. It only comes on the walk between places. It needs to have been seen twice before it will ambush. A heartbeat tells you when it is about.

Getting there took tuning in both directions. The first scavengers behaved well but were no threat: measured, they hit 17% of shots at 25 m and gave up after two. After tightening their aim and making them keep firing, that became about 68%. Later the opposite problem appeared: I walked straight from the start to the checkpoint, shot the four men there and left. That led to the largest set of changes in the project: the start moved to the far end of the map, a fence with locked gates went up behind the checkpoint, the keys went to guarded places, and the checkpoint got six men.

On my first run of the final layout I did not make it out. That felt right.

### 3. The look of it: graphics, assets, world and atmosphere

I am very happy with how the game looks.

* **I dropped the low-poly plan early.** The design document called for a PS2-era look. A test with scanned trees and ground textures from Poly Haven and AmbientCG ran at about 150 fps with shadows, so I went with high-quality free assets instead. Nothing in the game was paid for.
* **The forest.** Scanned firs and pines, birches, dead standing trees, ferns, rocks and deadwood, placed by rule over generated terrain: about 140,000 objects, with a river, a waterfall and an escarpment. It holds 150–200 fps.
* **Places built for the game.** The farmhouse, petrol station, shop, checkpoint, logging camp, bridge and fence, and the rifle, pistol, knife and attachments, are original models built by scripts in Blender, so they match each other and the world.
* **Fog and dusk.** The fog was there from early on and does a lot of work: it hides the far distance, it limits what enemies see, and it is where the Stalker stands. Moving the game to just after sunset, with sodium street lamps glowing through the mist and fires at the camps, was the last big change and the one that pulled the look together.
* **The Stalker itself.** A long black hooded coat, a pale mask and a knife. It was one of the few models that looked right first time.

## Three things that did not go well

### 1. Animations and character models were hard to get right

This took more rounds of back-and-forth than anything else, and it is still the weakest part of what is on screen.

* **People.** The first scavengers were a stand-in mannequin with oversized hands. The MakeHuman characters that replaced them arrived dressed as farmers, which did not fit, and had to be redressed as survivors. Then the masks looked wrong, hats clipped through hair, shoulders were pulled back, and hands slid off the rifle when they moved. Each was a separate fix.
* **Hands on weapons.** Working the rifle's bolt while aiming swung an arm across most of the view. The knife grip went through several attempts before I asked for an in-game hand editor and posed it myself. The underlying problem is that the model cannot see motion: it can only check poses from still screenshots, and I can only describe what looks off.
* **Animation sources.** Free animation is scattered. Carrying a rifle needed Mixamo clips that I had to download by hand, and they cannot be redistributed, so the repository has to stay private.
* **What is still missing.** Scavengers do not work their bolts or show a muzzle flash. Broadleaf trees and bushes look stylised next to the scanned firs. Early on I described the controller as "a camera gliding around", and although a body, footsteps and camera movement were added, it never got a proper feel pass.

If I started again I would choose one character and animation source at the very beginning and build the hand editor in the first month, not the last.

### 2. The interface is not great

The UI works, but it was always the thing to come back to later, and later did not come.

* When the inventory first appeared I found it cluttered and asked for minimal text everywhere: no titles, no key hints, no counters, help behind a small "?" button, and Arial in place of the default pixel font. After that I said to get on with functionality and worry about the interface afterwards.
* The inventory is plain boxes. Near the end I gave up on inventory space as a mechanic altogether and asked for 50 scrolling slots.
* Health is a body figure and a few lines of text. Notes are plain text on a paper-coloured rectangle.
* The only screen that had real design attention is the title screen, in the last week. It shows what the rest could have been.
* Minimal text has a cost for a new player: nothing on screen tells you the controls, that the game saves when you enter a building, or that you are looking for a key.

### 3. Telling a story in an open world, in 10–15 minutes

This was the hardest design problem, and the one I am least sure I solved.

* **Freedom fights story.** The moment the region had a start and a goal, I ignored everything in between and went straight to the goal. Open worlds let players skip content, and a 10–15 minute game has no time for them to wander back to it. The fix was to funnel: start at the far end so the road leads past the places, and lock the exit so you must visit at least one of them. That works, but it is closer to a corridor with side rooms than the freedom the design pillars describe.
* **Spacing pulls both ways.** Places had to be far enough apart that a gunshot at one did not bring the next, so the map grew 1.8 times. Then the walks between them were empty, and six small unguarded places were added to fill them. Bigger and fuller both cost play time.
* **Content gets missed.** On a full run I never found the scope or the pistol, and never set foot in the east half of the map. Items had to be moved toward where players actually go, and the east given a key so there was a reason to walk it.
* **Story by notes.** The story is told through notes left at places: the hunter's notebook, the soldiers' log, a bus timetable written over. They do carry the mystery of the man in the black coat, and each points at somewhere real. But reading is optional, the order is not guaranteed, and a player in a hurry sees none of it.
* **Pacing a monster.** The Stalker needs time to work: glimpsed, then seen, then feared, then attacking. In 15 minutes there is barely room. It first appeared too early, then I played a whole run without being ambushed once, then the rule became "after you have seen it twice, and only on the walk between places".

A longer game, or a smaller and more linear one, would each have been easier than this middle ground. If I were to continue, I would add a second way of telling the story that does not depend on reading, and test with people who have not seen the map.

## Known bugs and limitations

I am not aware of any crashes or anything that stops a run. These are the rough edges I know about:

**Visual**

* Lamps and fires cast no shadows, so their light passes through walls and trees.
* Lamp posts are plain boxes, not modelled.
* Flames are soft glowing shapes and look stylised up close.
* Scavengers have no muzzle flash and do not work their rifle bolts.
* Broadleaf trees and bushes do not match the scanned conifers.

**AI**

* Scavengers take no notice of light: standing under a lamp does not make you easier to see.
* Scavengers and the Stalker ignore each other.
* A scavenger asked to walk a very long way (roughly 800 m) may fail to find a path and stay put.
* The road gate key at the forest camp is unguarded while the group is away on its round. This is half intended.

**Saving**

* What a scavenger was in the middle of doing is not saved; after loading they start from calm.
* The game does not pause while the inventory is open.

**Platform**

* The title screen's lettering uses a font installed with Windows; elsewhere it falls back to Arial.
* Sounds from the Sonniss bundles and the Mixamo animations may not be redistributed, so the repository must stay private, or those files must be removed first.

**Not yet tested by anyone but me**

* The whole route with a new player.
* The indoor lamps, and the two campfires, up close.

*(Add bugs here as they are found.)*

## AI disclosure

AI was used heavily on this project. The full record, one row per working session with the model and what it was used for, is the **AI Disclosure** table at the end of [ATTRIBUTION.md](../ATTRIBUTION.md). In summary:

**What was used**

* Claude, through Claude Code: `claude-opus-5-5` from the start of the project to November 2026, and `claude-fable-5-2` from late November 2026 to the end.
* The Blender MCP server, so the model could build and check models in Blender.

**What the AI did**

* Wrote all of the game's code (C++), its shaders, its unit tests and its build files.
* Wrote the Blender scripts that build the original models: the farmhouse, the four roadside places, the bridge and fence, the rifle, pistol, knife and attachments, and the Stalker's coat and mask.
* Wrote the asset pipeline that downloads, converts and trims third-party models and sounds, and chose most of those assets from free libraries.
* Wrote the data files: the region, the locations, the items and the text of the in-game notes.
* Composed and captured the title screen picture inside the game.
* Kept `ATTRIBUTION.md`, the README and the documents in `docs/` up to date, including the first drafts of them.

**What the AI did not do**

* The design. The Game Design Document, the pillars, the idea of the Stalker and the decision of what the game is are mine.
* Direction and balancing. Every change in [playtest-notes.md](playtest-notes.md) came from me playing a build and saying what was wrong. The model cannot play the game or hear its sounds; I auditioned every sound and judged every animation.
* Art and audio generation. No image, texture, model or sound in the game was produced by a generative image or audio model. Third-party assets are human-made and listed with their licences in `ATTRIBUTION.md`; original models are built by scripts.
* Version control. I reviewed, committed, pushed and merged the work.

**How the output was checked**

* I played each step before the next was started.
* The unit and smoke tests run on every build.
* The model checked its own visual work from screenshots taken in the game, and told me what it had not been able to verify.
