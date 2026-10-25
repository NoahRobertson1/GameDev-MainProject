#include "player/PlayerSounds.h"

#include "world/World.h"
#include "world/WorldQuery.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace game
{
    namespace
    {
        // Landings faster than this are heard (a hop off a step is not).
        constexpr float AudibleLandingSpeed = 2.5f;

        void EmitFootstep(World& world, EntityID player, const WorldQuery& query, Vector3 feet, float volume, float radius)
        {
            const SurfaceMaterial surface = SurfaceUnder(query, feet);
            world.EmitSound("footstep_" + std::string(ToString(surface)), feet, volume, true);
            world.EmitNoise(NoiseKind::Footstep, feet, radius, player);
        }
    }

    SurfaceMaterial SurfaceUnder(const WorldQuery& query, Vector3 feet)
    {
        constexpr float Above = 0.3f; // Start the ray a little above the feet...
        constexpr float Below = 0.3f; // ...and look this far below them
        const auto hit = query.Raycast({ feet.x, feet.y + Above, feet.z }, { 0.0f, -1.0f, 0.0f }, Above + Below);
        return hit ? hit->material : SurfaceMaterial::Dirt;
    }

    float FootstepVolume(float speed, const PlayerSettings& settings)
    {
        // Crouching ~0.3, walking ~0.65, running 1.
        const float t = std::clamp(speed / settings.runSpeed, 0.0f, 1.0f);
        return 0.15f + 0.85f * std::sqrt(t);
    }

    float FootstepNoiseRadius(float speed, const PlayerSettings& settings)
    {
        // Crouching ~2 m, walking ~8 m, running ~25 m.
        const float t = std::clamp(speed / settings.runSpeed, 0.0f, 1.0f);
        return 1.0f + 24.0f * t * t;
    }

    void EmitPlayerSounds(World& world, EntityID player, const WorldQuery& query, const PlayerSettings& settings,
                          PlayerSoundState& state)
    {
        const PlayerController* controller = world.Players().Get(player);
        const Transform* transform = world.Transforms().Get(player);
        if (controller == nullptr || transform == nullptr)
        {
            return;
        }
        if (!state.initialised)
        {
            state.footsteps = controller->footsteps;
            state.grounded = controller->grounded;
            state.initialised = true;
        }

        const Vector3 feet = transform->position;
        const float speed = std::sqrt(controller->velocity.x * controller->velocity.x +
                                      controller->velocity.z * controller->velocity.z);

        if (controller->footsteps != state.footsteps)
        {
            EmitFootstep(world, player, query, feet, FootstepVolume(speed, settings), FootstepNoiseRadius(speed, settings));
            state.footsteps = controller->footsteps;
        }

        if (!controller->grounded)
        {
            state.fallSpeed = std::max(-controller->velocity.y, 0.0f);
        }
        else if (!state.grounded && state.fallSpeed > AudibleLandingSpeed)
        {
            // Both feet coming down at once: louder than a step.
            const float impact = std::min(state.fallSpeed / 8.0f, 1.0f);
            EmitFootstep(world, player, query, feet, 0.8f + 0.5f * impact, 10.0f + 20.0f * impact);
        }
        state.grounded = controller->grounded;
    }
}
