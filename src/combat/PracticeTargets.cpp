#include "combat/PracticeTargets.h"

#include "core/Log.h"
#include "world/World.h"

#include <cmath>

namespace game
{
    namespace
    {
        constexpr float StandUpSpeedScale = 0.5f; // Rising is slower than falling

        float MoveTowards(float current, float target, float maxDelta)
        {
            if (std::fabs(target - current) <= maxDelta)
            {
                return target;
            }
            return current + (target > current ? maxDelta : -maxDelta);
        }

        // Where a part sits for the target's pose: pitched about the base by
        // `fall`, then turned by the target's yaw (matching Transform's order).
        Vector3 PartPosition(const PracticeTarget& target, Vector3 offset, float fall)
        {
            const float cp = std::cos(fall);
            const float sp = std::sin(fall);
            const Vector3 pitched{ offset.x, offset.y * cp - offset.z * sp, offset.y * sp + offset.z * cp };
            const float cy = std::cos(target.yaw);
            const float sy = std::sin(target.yaw);
            return { target.base.x + cy * pitched.x + sy * pitched.z, target.base.y + pitched.y,
                     target.base.z - sy * pitched.x + cy * pitched.z };
        }
    }

    void UpdatePracticeTargets(World& world, float deltaSeconds)
    {
        world.PracticeTargets().ForEach([&](EntityID entity, PracticeTarget& target) {
            Health* health = world.Healths().Get(entity);
            if (health == nullptr)
            {
                return;
            }

            const float before = target.fallAngle;
            if (health->dead)
            {
                if (target.fallAngle == 0.0f)
                {
                    // Just defeated: fall the way the bullet was going. In the
                    // target's own space its front faces +Z, and a positive
                    // angle tips the top towards +Z.
                    const Vector3 d = health->lastHitDirection;
                    const float localZ = -std::sin(target.yaw) * d.x + std::cos(target.yaw) * d.z;
                    target.fallDirection = localZ >= 0.0f ? 1.0f : -1.0f;
                    target.downTime = 0.0f;
                    ++target.timesDefeated;
                    Log::Info("Practice target at ({:.0f}, {:.0f}) down", target.base.x, target.base.z);
                }
                const float lying = PracticeTargetLyingAngle * target.fallDirection;
                // Accelerates like something toppling: slow at first, fast at the end.
                const float progress = std::fabs(target.fallAngle) / PracticeTargetLyingAngle;
                const float speed = target.fallSpeed * (0.35f + 1.3f * progress);
                target.fallAngle = MoveTowards(target.fallAngle, lying, speed * deltaSeconds);
                if (target.fallAngle == lying)
                {
                    if (before != lying)
                    {
                        world.EmitSound("target_fall", target.base);
                    }
                    target.downTime += deltaSeconds;
                    if (target.downTime >= target.resetTime)
                    {
                        health->dead = false;
                        health->current = health->maximum;
                    }
                }
            }
            else
            {
                target.fallAngle = MoveTowards(target.fallAngle, 0.0f, target.fallSpeed * StandUpSpeedScale * deltaSeconds);
            }

            // Only solid while standing up.
            const bool upright = !health->dead && target.fallAngle == 0.0f;
            for (int i = 0; i < target.partCount; ++i)
            {
                const PracticeTarget::Part& part = target.parts[i];
                if (Transform* transform = world.Transforms().Get(part.entity))
                {
                    transform->position = PartPosition(target, part.offset, target.fallAngle);
                    transform->rotation = { target.fallAngle, target.yaw, 0.0f };
                }
                if (Collider* collider = world.Colliders().Get(part.entity))
                {
                    collider->enabled = upright;
                }
            }
        });
    }
}
