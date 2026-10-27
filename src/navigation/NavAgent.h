#pragma once

#include "data/NavigationTuning.h"
#include "world/Entity.h"

#include <raylib.h>

namespace game
{
    class NavGrid;
    class World;
    class WorldQuery;

    // Sends a character with a NavAgent somewhere (it plans the way itself),
    // running or walking (standing up if it was crouched), or creeping
    // crouched. Replaces any patrol route with this one point.
    void SendTo(World& world, EntityID character, Vector3 destination, bool running, bool crouched = false);

    // One simulation step of every character finding its way (call after
    // UpdateCharacters): plans paths when it needs one, walks along them with
    // the same collision as the player (stepping up and down, sliding along
    // walls), keeps out of other characters' way, opens closed doors in its
    // path and waits for them to swing open, turns to face where it goes,
    // and looks for another way when it stops getting anywhere. Patrols wait
    // a while at each point. The dead stay where they fell.
    void UpdateNavAgents(World& world, const NavGrid& grid, const WorldQuery& query, const NavigationSettings& settings,
                         float deltaSeconds);
}
