# Architecture

A short version of the technical section of the full design document: what the parts are and who talks to whom. Each box is a folder under `src/`.

```mermaid
flowchart TD
    data[("data/*.json<br/>regions, locations, items,<br/>weapons, enemies, health, sounds")]
    assets[("assets/<br/>models, textures,<br/>sounds, shaders")]

    subgraph core["core — Application (the main loop)"]
        input[Input]
        loop["Fixed-step simulation<br/>then one render per frame"]
    end

    subgraph sim["Simulation (no drawing, testable without a window)"]
        world["world<br/>entities + components,<br/>terrain, collision, region building"]
        player["player<br/>controller, body, footsteps"]
        interaction["interaction<br/>doors, containers, pick-ups"]
        items["items<br/>inventory, item use"]
        combat["combat<br/>firearms, ballistics, knife"]
        health["health<br/>body parts, bleeding,<br/>fractures, hunger, thirst"]
        nav["navigation<br/>grid + path following"]
        ai["ai<br/>Perception → Behaviour → Groups<br/>Director (world events)<br/>Stalker"]
        anim["animation<br/>skeletons, clips, ragdolls, hit zones"]
        save["save<br/>save / load (JSON)"]
    end

    subgraph out["Presentation"]
        render["render<br/>terrain, models, characters,<br/>shadows, fog, lamps"]
        audio["audio<br/>positional sounds, ambience"]
        ui["ui<br/>menu, HUD, inventory"]
    end

    data --> world
    data --> items & combat & health & ai
    assets --> render & audio

    input --> loop
    loop --> player & ai
    player --> interaction & combat
    interaction --> items
    combat --> health
    ai --> nav
    ai --> combat
    player & ai & combat & interaction -- "read and change" --> world
    world -- "events: shots, noises, deaths" --> ai
    world --> anim
    save <--> world

    world --> render
    anim --> render
    world -- "queued sounds" --> audio
    world --> ui
```

## How a frame runs

1. **Input** is read into actions (move, fire, interact), so nothing else knows about keys.
2. **Simulation** advances in fixed steps: the player moves, weapons and bullets update, the scavengers perceive, decide and walk, the Stalker takes its turn, health and needs tick.
3. **Rendering, audio and UI** then show the result. They only read the world; they never decide anything.

## The main ideas

| Idea | What it means here |
| --- | --- |
| Entities and components | An entity is just an id. What it is comes from the components it has (`Transform`, `Health`, `Door`, `Firearm`, `Brain`, `Stalker`, …), all kept in the `World`. |
| Data, not code | Places, items, weapons, enemies and tuning values are JSON files in `data/`. Changing a number or adding a location needs no rebuild. |
| Rendering apart from gameplay | The simulation runs without a window, which is how the unit tests play whole fights and half-hour Stalker sessions in a fraction of a second. |
| AI in layers | **Perception** (what one scavenger has seen and heard) feeds **Behaviour** (patrol, investigate, fight, take cover, search). **Groups** share what members know and hand out roles. The **Director** keeps the log of world events (shots, kills, bodies found) that the groups and the Stalker react to. |
| The Stalker is staged, not simulated | It always knows where the player is and may move while unseen. The rules it keeps are the ones that protect the illusion: it never appears, vanishes or jumps while the player could see it. |
| Honest scavengers | Scavengers only know what they saw, heard or were told, through the same fog the player sees through. |

## Where things are

| Folder | What is in it |
| --- | --- |
| `src/core` | The application loop, input, logging, JSON reading |
| `src/world` | Entities, components, terrain, collision, building a region from its data |
| `src/player` | First-person movement, camera, the player's own body |
| `src/interaction` | What the player is looking at; doors, containers, locks |
| `src/items` | Item definitions, the inventory, using items |
| `src/combat` | Firearms, bullets, the knife, practice targets |
| `src/health` | Body-part health, wounds, hunger and thirst |
| `src/navigation` | The walkable grid and path following |
| `src/ai` | Perception, behaviour, groups, the Director, the Stalker |
| `src/animation` | Skeletons, animation blending, ragdolls, hit zones |
| `src/render` | Everything drawn: terrain, models, characters, shadows, fog, lamps |
| `src/audio` | Positional sound and ambience |
| `src/save` | Saving and loading |
| `src/ui` | Main menu, HUD, inventory screen |

More detail on each folder is in [development.md](development.md).
