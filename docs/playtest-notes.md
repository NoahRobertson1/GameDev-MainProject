# Playtest notes

> **Draft.** There were no formal playtest sessions with outside players. These notes are put together from my own play-throughs during development and the changes that followed each one. The values are the real ones from the data files and the project history. Rows marked *(to fill in)* are placeholders for proper sessions.

## Sessions

| Date | Who | Build | What was played |
| --- | --- | --- | --- |
| 2026-10-21 | Me | Milestone 2 | Walking, doors, containers |
| 2026-10-27 | Me | Milestone 5 | First fights with scavengers at the farm |
| 2026-11-05 | Me | Milestone 6 | Looting, saving, fights in fog |
| 2026-11-30 | Me | Milestone 8 | The Stalker: watching, ambush, attack |
| 2026-12-01 | Me | Milestone 9 | Three full runs of the region, start to checkpoint |
| 2026-12-02 | Me | Milestone 9 + dusk | Title screen, dusk lighting, lamps and fires |
| *(to fill in)* | *(outside player)* | | |

## What was observed, what changed

### The player

| Observation | Value | Before | After |
| --- | --- | --- | --- |
| Reaching for doors felt arcade-like: you could open them from across a room | Interaction reach | 2.6 m | 1.3 m |
| Inventory space was not an interesting limit at this length of game | Inventory slots | 10 (2 across) | 50 (5 across, scrolling) |
| Hard to keep a bearing across a larger map | Compass | none | strip along the top of the screen |

### Scavengers

| Observation | Value | Before | After |
| --- | --- | --- | --- |
| Behaved well but were not a threat: they fired twice, then dithered | Aim error once settled on a target | 1.5° | 0.3° (starts at 1.5°, tightens) |
| | Hit rate standing, at 25 / 50 / 100 m | 17% / 8% / 0% | about 68% / 40% / 15% |
| Death cries carried much too far | Dying cry: volume, furthest heard | *(louder and further; not recorded)* | 0.55, 35 m |
| They saw you at any distance with a clear line, even in thick fog | Sight | line of sight only | line of sight through the same fog the player sees |
| They chased across the whole map | Chase radius from their own place | unlimited | 70 m |
| A fight at one place pulled in the next place's group | Distance at which a shot alerts them | as far as it could be heard | 200 m (further off, it only makes them uneasy) |
| The checkpoint was too easy to shoot through | Men at the checkpoint | 4 | 6 |

### The Stalker

| Observation | Value | Before | After |
| --- | --- | --- | --- |
| A simulated Stalker lost the player and could not stage a scare | What it knows | only what it saw and heard | always knows where you are; moves only while unseen |
| Too slow to be frightening, most of all in the attack | Speed: walking / leaving / attacking (your run is 5.2 m/s) | *(slower; not recorded)* | 2.2 / 7.0 / 9.5 m/s |
| A stab you could shrug off was not frightening | A stab | wounds | kills |
| I could simply shoot it while it stood watching | Can be hurt | always | only while lying in wait or attacking; a shot at it otherwise makes it leave |
| The heartbeat was on nearly all the time, so it meant nothing | Heartbeat plays | whenever it was anywhere about | only while it watches, leaves, lies in wait or attacks |
| It turned up about two minutes in, before the game had started | First appearance | about 2 minutes after the start, wherever you were | held back until you have been inside a building other than the hut, then 60 s of walking |
| In a full run I was never ambushed | Ambush allowed after | more sightings than one run gave | 2 sightings |
| Encounters happened in the middle of looting or fighting | When it comes | any time | only on the walk between places (its timer stops within 25 m of a place) |
| | Time between visits | *(longer; not recorded)* | 60–150 s of walking |

### The world and the route

| Observation | Value | Before | After |
| --- | --- | --- | --- |
| Places were close enough to hear each other's fights | Region size (playable) | about 500 × 500 m | about 900 × 900 m (everything 1.8× as far apart) |
| | Nearest two guarded places | about 100 m | 252 m |
| I walked straight to the checkpoint, shot the men there and left; nothing else on the map mattered | Start | middle of the region, near the farm | hunter's hut in the far north-east |
| | Way out | open road past the checkpoint | fence across the south with two locked gates; each key is at a guarded place |
| The long walks between places were empty | Unguarded places with something to find | a few, near the road | six more between the guarded ones (log landing, bus shelter, felled stand, graves, pond seat, survey station) |
| I never found the scope or the pistol; the east was never used | Scope | loggers' cabin (far west) | farmhouse chest |
| | Pistol | checkpoint | shop storeroom, near the start |
| | East side | nothing needed there | road gate key and red dot at the forest camp; hunter's stand; observation post |
| Had to find a cot to save | Saving | resting on a cot only | also automatic on entering a main building |

### Look and feel

| Observation | Value | Before | After |
| --- | --- | --- | --- |
| Wanted the mood of the title screen in the game itself | Time of day | afternoon sun | just after sunset, with street lamps, lit buildings and fires |
| Flickering lamps were distracting | Electric lamps | some flickering | all steady (fires still waver) |
| The brazier's light floated above it and did not look like fire | Fires | a point of light | flames and sparks rising from the drum |
| Title lettering too big and too round | Title font | Arial, 54 px | Palatino, 38 px, spaced capitals |

## How a run went (2026-12-01, third run)

* Target length: 10–15 minutes. That felt right.
* I did not finish on the first attempt.
* Found: the suppressor. Did not find: the scope, the pistol.
* Never went east.
* Saw the Stalker, but it never attacked.

All five points led to changes in the tables above.

## Still to test with other players *(to fill in)*

* Does a new player understand from the hut's note where to go?
* Do they find a gate key without being told there is a fence?
* How long does a first run take, and how many deaths?
* Is the Stalker noticed at all on its first visit?
* Which route do they take: the road and the checkpoint, or the loggers' cutting?
