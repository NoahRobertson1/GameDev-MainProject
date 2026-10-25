#pragma once

#include "data/PlayerTuning.h"
#include "world/Components.h"
#include "world/Entity.h"

#include <raylib.h>

#include <cstdint>

namespace game
{
    class World;
    class WorldQuery;

    // What PlayerSounds remembers between simulation steps.
    struct PlayerSoundState
    {
        std::uint32_t footsteps = 0;
        bool grounded = true;
        float fallSpeed = 0.0f; // Downward speed at the last step in the air
        bool initialised = false;
    };

    // What the player is standing on: the solid shape under their feet (a
    // porch, a floor), or else the ground's material.
    SurfaceMaterial SurfaceUnder(const WorldQuery& query, Vector3 feet);

    // How loud a footstep is (0..1) and how far it carries, from the walking
    // speed: crouching is nearly silent, running is heard from far off.
    float FootstepVolume(float speed, const PlayerSettings& settings);
    float FootstepNoiseRadius(float speed, const PlayerSettings& settings);

    // Call after UpdatePlayer each step: queues a footstep sound and noise
    // for every step taken since the last call, and a heavier one on landing.
    void EmitPlayerSounds(World& world, EntityID player, const WorldQuery& query, const PlayerSettings& settings,
                          PlayerSoundState& state);
}
