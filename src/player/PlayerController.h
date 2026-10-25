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

    // What the player wants to do this simulation step (built from input).
    struct PlayerCommand
    {
        float forward = 0.0f; // -1..1
        float right = 0.0f;   // -1..1
        bool run = false;
        bool crouch = false;
        float speedScale = 1.0f; // E.g. slower while aiming down the sights
    };

    // Turns the view. Applied every rendered frame, outside the fixed
    // simulation step, so looking around stays responsive.
    void ApplyLook(PlayerController& player, Vector2 mouseDelta, const PlayerSettings& settings);

    // Advances movement, crouching, gravity and collision by one simulation step.
    void UpdatePlayer(World& world, EntityID player, const WorldQuery& query, const PlayerCommand& command,
                      const PlayerSettings& settings, float deltaSeconds);

    // Horizontal unit vectors for the player's yaw.
    Vector3 ForwardFromYaw(float yaw);
    Vector3 RightFromYaw(float yaw);

    // Unit vector the player is looking along (includes pitch).
    Vector3 LookDirection(const PlayerController& player);

    float CurrentHeight(const PlayerController& player, const PlayerSettings& settings);

    // Footsteps per second at a given horizontal speed, blended between the
    // cadences in PlayerSettings.
    float Cadence(float speed, const PlayerSettings& settings);

    // Speed multiplier for walking up a slope (rise per metre in the direction
    // of travel). 1 on flat ground and downhill.
    float SlopeSpeedScale(float slope, const PlayerSettings& settings);

    // Metres covered per footstep at a given speed (speed / cadence, never
    // shorter than a short shuffle).
    float StepLength(float speed, const PlayerSettings& settings);

    // Eye position, interpolated between the previous and current simulation
    // steps by `alpha` (0..1) for smooth rendering.
    Vector3 EyePosition(const World& world, EntityID player, const PlayerSettings& settings, float alpha = 1.0f);

    // A camera looking out of the player's eyes, with the body's motion
    // (head bob, lean, landing dip, step smoothing) added on top. Visual only:
    // aiming and interaction use EyePosition().
    Camera3D PlayerCamera(const World& world, EntityID player, const PlayerSettings& settings, float alpha);
}
