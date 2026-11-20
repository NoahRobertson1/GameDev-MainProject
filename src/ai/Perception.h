#pragma once

#include "data/EnemyData.h"
#include "data/RenderTuning.h"
#include "world/Components.h"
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

    // How far off (metres) what is known of the player may be by now: its
    // error when learned, and how far they may have moved since.
    float Uncertainty(const AIInformation& known, const PerceptionDefinition& definition, double now);
    // The same as a confidence, 1 (seen this moment) down towards 0.
    float Confidence(const AIInformation& known, const PerceptionDefinition& definition, double now);
    // Where they are expected to be by now: where they were, carried on the
    // way they were seen moving (for a few seconds: see leadTime).
    Vector3 Expected(const AIInformation& known, const PerceptionDefinition& definition, double now);

    // Takes in something learned of where the player is, if it is no less
    // sure than what is already known (what is seen always is). Returns
    // whether it was believed.
    bool Learn(Perception& perception, const AIInformation& learned, double now);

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
    //  - another scavenger's shots alert it, towards that scavenger (what
    //    the members of a group tell each other is ai/Groups');
    //  - memory: alerted, it stays so until it has neither seen nor heard the
    //    player for its memory's length.
    // What it does about it is ai/Behaviour's.
    // `fog` is the region's (none: clear air).
    // Where one of the dead lies (the middle of the body).
    Vector3 BodyPosition(const World& world, EntityID corpse);

    // `finder` comes to know that `corpse`, one of their own, lies dead.
    // Unless it is already alerted (it knows there is a fight), that alerts
    // it, the player being somewhere about there for all it knows, and is
    // recorded as a body discovered. Returns whether it was news.
    bool NoticeBody(World& world, EntityID finder, EntityID corpse);

    void UpdatePerception(World& world, const WorldQuery& query, float deltaSeconds, const Lighting* fog = nullptr);

    // Every scavenger forgets the player at once: unaware again, with no idea
    // where they are (so they go back to their patrols).
    void ForgetPlayer(World& world);
}
