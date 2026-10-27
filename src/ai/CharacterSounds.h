#pragma once

namespace game
{
    class World;
    class WorldQuery;

    // What people other than the player sound like as they move: a footstep
    // each time a foot comes down in the walking animation (on whatever is
    // underfoot, louder running, barely heard crouched), and the thud of a
    // body hitting the ground when it falls dead (the player's own too).
    // Call after UpdateRagdolls each simulation step. (The player's own
    // footsteps come from player/PlayerSounds.)
    void EmitCharacterSounds(World& world, const WorldQuery& query, float deltaSeconds);
}
