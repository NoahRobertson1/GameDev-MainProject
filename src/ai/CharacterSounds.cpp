#include "ai/CharacterSounds.h"

#include "animation/CharacterRig.h"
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
        constexpr float StepsBelow = 0.3f;    // Slower than this (metres per second) the feet only shuffle
        constexpr float RunningPace = 4.4f;   // As fast as people run: the loudest steps
        constexpr float HeardFall = 1.2f;     // A body coming down faster than this thuds when it stops...
        constexpr float Stopped = 0.4f;       // ...slower than this
        constexpr int MostThuds = 2;          // Knees then the body, say; then it lies still
        constexpr float FallMemory = 0.1f;    // Seconds over which how fast it was falling is forgotten

        // Footfalls (each foot, twice a stride) between two phases, either way round.
        int FootfallsBetween(float before, float after)
        {
            const float moved = std::remainder(after - before, 1.0f);
            return std::abs(static_cast<int>(std::floor((before + moved) * 2.0f)) - static_cast<int>(std::floor(before * 2.0f)));
        }
    }

    void EmitCharacterSounds(World& world, const WorldQuery& query, float deltaSeconds)
    {
        world.Characters().ForEach([&](EntityID entity, CharacterBody& body) {
            const Transform* transform = world.Transforms().Get(entity);
            if (transform == nullptr)
            {
                return;
            }

            // A body falling: a heavy thud on whatever it lands on.
            if (Ragdoll* ragdoll = world.Ragdolls().Get(entity))
            {
                if (ragdoll->asleep || ragdoll->points.size() <= RagdollRig::Chest || ragdoll->thuds >= MostThuds)
                {
                    return;
                }
                const Vector3 chest = ragdoll->points[RagdollRig::Chest];
                const float down = (ragdoll->previous[RagdollRig::Chest].y - chest.y) / std::max(deltaSeconds, 1e-4f);
                // (The fastest of the last moments: the step it lands on may be only part of a fall.)
                ragdoll->fallSpeed = std::max(down, ragdoll->fallSpeed * std::exp(-deltaSeconds / FallMemory));
                if (ragdoll->fallSpeed > HeardFall && down < Stopped)
                {
                    const SurfaceMaterial surface = SurfaceUnder(query, { chest.x, chest.y - 0.2f, chest.z });
                    world.EmitSound("bodyfall_" + std::string(ToString(surface)), chest, std::min(ragdoll->fallSpeed / 3.0f, 1.0f));
                    ++ragdoll->thuds;
                    ragdoll->fallSpeed = 0.0f;
                }
                return;
            }

            // Walking: a step each time a foot comes down (the animation's phase crosses a footfall).
            const float phase = body.animator.phase;
            const int footfalls = FootfallsBetween(body.soundPhase, phase);
            body.soundPhase = phase;
            if (footfalls == 0 || body.moveSpeed < StepsBelow || world.Players().Has(entity))
            {
                return;
            }
            const float pace = std::clamp(body.moveSpeed / RunningPace, 0.0f, 1.0f);
            const float volume = (0.2f + 0.8f * std::sqrt(pace)) * (1.0f - 0.5f * body.crouch);
            const SurfaceMaterial surface = SurfaceUnder(query, transform->position);
            world.EmitSound("footstep_" + std::string(ToString(surface)), transform->position, volume);
        });
    }
}
