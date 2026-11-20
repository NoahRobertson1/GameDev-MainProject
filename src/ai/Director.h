#pragma once

#include "world/Events.h"

namespace game
{
    class World;

    // The AI Director: a world-level record of what has happened. It knows
    // the simulated truth; each person acts only on what they have seen,
    // heard or been told (ai/Perception), never on this.
    //
    // One simulation step (call first in the step, after World::Update):
    // what was heard last step (shots, doors and lids, footsteps), who has
    // died, and which scavengers have just made out the player, each
    // recorded once as a WorldEvent (World::WorldEvents). A walker's
    // footsteps are one event, moved along as they go.
    void UpdateDirector(World& world);

    // The latest event of a kind (nullptr: none remembered).
    const WorldEvent* LatestEvent(const World& world, WorldEventType type);
}
