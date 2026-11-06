#pragma once

#include "data/EnemyData.h"
#include "data/RenderTuning.h"
#include "world/Entity.h"

#include <raylib.h>

namespace game
{
    class World;
    class WorldQuery;

    // How quickly (awareness per second, where 1 is fully aware) a scavenger
    // comes to notice someone `distance` metres away, `angle` radians off where
    // it faces, of whom `visible` (0..1) can be seen, moving at `speed` metres
    // per second, `crouch` (0..1) crouched, `clarity` (0..1) of them showing
    // through the fog (see FogClarity). 0 outside its sight, or when too
    // little shows through the fog to make them out.
    float SpotRate(const PerceptionDefinition& definition, float distance, float angle, float visible, float speed, float crouch,
                   float clarity = 1.0f);

    // Where a character looks from, and which way it faces (unit, horizontal).
    Vector3 EyeOf(const World& world, EntityID character);
    Vector3 FacingOf(const World& world, EntityID character);

    // One simulation step of every scavenger's perception of the player (call
    // before UpdateNavAgents):
    //  - sight: every updateInterval it looks: rays from its eyes to the
    //    player's head, chest, hips and knees find how much of them shows past
    //    trees, rocks and walls, and its awareness builds at SpotRate. Seen
    //    enough to be suspicious, it knows where to look; fully, it is alerted.
    //    Seeing nothing, a suspicious one calms down again;
    //  - hearing: the player's noises within their reach (footsteps, doors)
    //    raise its suspicion, a gunshot or a bullet striking near it alerts
    //    it, and it guesses where they came from (worse the further off);
    //  - being hit by the player alerts it towards them;
    //  - another scavenger's shots alert it, towards that scavenger, and one
    //    that can see the player calls out where they are to those within
    //    its callRadius;
    //  - memory: alerted, it stays so until it has neither seen nor heard the
    //    player for its memory's length.
    // What it does about it is ai/Behaviour's.
    // `fog` is the region's (none: clear air).
    void UpdatePerception(World& world, const WorldQuery& query, float deltaSeconds, const Lighting* fog = nullptr);

    // Every scavenger forgets the player at once: unaware again, with no idea
    // where they are (so they go back to their patrols).
    void ForgetPlayer(World& world);
}
