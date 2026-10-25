#include "combat/Firearms.h"

#include "combat/Ballistics.h"
#include "world/World.h"
#include "world/WorldQuery.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace game
{
    namespace
    {
        constexpr float TwoPi = 6.28318530718f;

        // A thrown-out case lands beside the shooter's right foot after this long.
        constexpr float CaseFallSeconds = 0.45f;
        constexpr float CaseThrowDistance = 0.9f;

        // xorshift32: small, fast and deterministic for a given firearm.
        float NextRandom(std::uint32_t& state)
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return static_cast<float>(state >> 8) / static_cast<float>(1u << 24); // [0, 1)
        }

        float SmoothStep(float t)
        {
            t = std::clamp(t, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        Vector3 Cross(Vector3 a, Vector3 b)
        {
            return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
        }

        Vector3 Normalised(Vector3 v)
        {
            const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            return length > 1e-6f ? Vector3{ v.x / length, v.y / length, v.z / length } : Vector3{ 0.0f, 0.0f, -1.0f };
        }

        // `look` turned by small pitch / yaw angles (radians) about the view's own axes.
        Vector3 Deflect(Vector3 look, Vector3 right, float pitch, float yaw)
        {
            const Vector3 up = Normalised(Cross(right, look));
            return Normalised({ look.x + up.x * std::tan(pitch) + right.x * std::tan(yaw),
                                look.y + up.y * std::tan(pitch) + right.y * std::tan(yaw),
                                look.z + up.z * std::tan(pitch) + right.z * std::tan(yaw) });
        }

        void StartAction(World& world, Firearm& firearm, FirearmAction action, Vector3 soundPosition)
        {
            firearm.action = action;
            firearm.actionTime = ActionDuration(firearm);
            switch (action)
            {
            case FirearmAction::OpeningBolt:
                world.EmitSound("rifle_bolt_open", soundPosition, 1.0f, true);
                break;
            case FirearmAction::ClosingBolt:
                world.EmitSound("rifle_bolt_close", soundPosition, 1.0f, true);
                break;
            default:
                break;
            }
        }

        // The next action once the current one has finished.
        void FinishAction(World& world, Firearm& firearm, const FirearmHolder& pose)
        {
            switch (firearm.action)
            {
            case FirearmAction::Ready:
                break;

            case FirearmAction::Recovering:
                StartAction(world, firearm, FirearmAction::OpeningBolt, pose.eye);
                break;

            case FirearmAction::OpeningBolt:
                if (firearm.caseInChamber)
                {
                    // Thrown out to the right; heard when it lands.
                    firearm.caseInChamber = false;
                    firearm.caseFallTime = CaseFallSeconds;
                    firearm.caseLanding = { pose.feet.x + pose.right.x * CaseThrowDistance, pose.feet.y,
                                            pose.feet.z + pose.right.z * CaseThrowDistance };
                }
                if (firearm.reloading && RoomInMagazine(firearm) > 0 && firearm.reserve > 0 && !firearm.stopLoading)
                {
                    StartAction(world, firearm, FirearmAction::Loading, pose.eye);
                }
                else
                {
                    StartAction(world, firearm, FirearmAction::ClosingBolt, pose.eye);
                }
                break;

            case FirearmAction::Loading:
                ++firearm.magazine;
                --firearm.reserve;
                world.EmitSound("rifle_load_round", pose.eye, 1.0f, true);
                if (RoomInMagazine(firearm) > 0 && firearm.reserve > 0 && !firearm.stopLoading)
                {
                    StartAction(world, firearm, FirearmAction::Loading, pose.eye);
                }
                else
                {
                    StartAction(world, firearm, FirearmAction::ClosingBolt, pose.eye);
                }
                break;

            case FirearmAction::ClosingBolt:
                if (!firearm.chambered && firearm.magazine > 0)
                {
                    --firearm.magazine;
                    firearm.chambered = true;
                }
                firearm.reloading = false;
                firearm.stopLoading = false;
                firearm.action = FirearmAction::Ready;
                firearm.actionTime = 0.0f;
                break;
            }
        }

        void Fire(World& world, EntityID holder, Firearm& firearm, const FirearmHolder& pose, FirearmStep& step)
        {
            const FirearmDefinition& definition = firearm.definition;
            firearm.chambered = false;
            firearm.caseInChamber = true;
            ++firearm.shotsFired;

            // Where the sights point (with the aiming sway), then a random
            // direction inside the spread cone around it.
            const Vector2 sway = AimSway(firearm);
            const Vector3 aimed = Deflect(pose.look, pose.right, sway.x, sway.y);
            const float spread = CurrentSpread(firearm, pose.movement);
            const float angle = spread * std::sqrt(NextRandom(firearm.randomState)); // Uniform over the cone's disc
            const float around = TwoPi * NextRandom(firearm.randomState);
            const Vector3 direction = Deflect(aimed, pose.right, angle * std::sin(around), angle * std::cos(around));

            FireProjectile(world, holder, pose.eye, direction, definition);
            world.EmitSound("rifle_shot", pose.eye, 1.0f, true);
            world.EmitNoise(NoiseKind::Gunshot, pose.eye, definition.shotNoiseRadius, holder);

            const float kick = definition.recoilPitch;
            step.pitch += kick;
            step.yaw += definition.recoilYaw * (2.0f * NextRandom(firearm.randomState) - 1.0f);
            firearm.recoilPitch += kick * definition.recoilRecovery;
            step.fired = true;

            firearm.action = FirearmAction::Recovering;
            firearm.actionTime = definition.fireRecovery;
        }
    }

    Firearm MakeFirearm(const FirearmDefinition& definition, int reserve)
    {
        Firearm firearm;
        firearm.definition = definition;
        firearm.magazine = std::max(definition.magazineCapacity - 1, 0);
        firearm.chambered = definition.magazineCapacity > 0;
        firearm.reserve = std::max(reserve, 0);
        return firearm;
    }

    float ActionDuration(const Firearm& firearm)
    {
        const FirearmDefinition& definition = firearm.definition;
        switch (firearm.action)
        {
        case FirearmAction::Ready:
            return 0.0f;
        case FirearmAction::Recovering:
            return definition.fireRecovery;
        case FirearmAction::OpeningBolt:
            return definition.boltOpenTime;
        case FirearmAction::Loading:
            return definition.loadRoundTime;
        case FirearmAction::ClosingBolt:
            return definition.boltCloseTime;
        }
        return 0.0f;
    }

    float ActionProgress(const Firearm& firearm)
    {
        const float duration = ActionDuration(firearm);
        return duration > 0.0f ? std::clamp(1.0f - firearm.actionTime / duration, 0.0f, 1.0f) : 1.0f;
    }

    int RoomInMagazine(const Firearm& firearm)
    {
        return std::max(firearm.definition.magazineCapacity - firearm.magazine, 0);
    }

    float CurrentSpread(const Firearm& firearm, float movement)
    {
        const FirearmDefinition& definition = firearm.definition;
        const float aim = SmoothStep(firearm.aimBlend);
        const float base = definition.hipSpread + (definition.aimSpread - definition.hipSpread) * aim;
        return base + definition.moveSpread * std::max(movement, 0.0f);
    }

    Vector2 AimSway(const Firearm& firearm)
    {
        const FirearmDefinition& definition = firearm.definition;
        const float t = firearm.swayTime * definition.swayRate * TwoPi;
        const float amount = definition.swayAmplitude * SmoothStep(firearm.aimBlend);
        // Two unrelated frequencies, so the drift never repeats exactly: a slow figure of eight.
        return { amount * std::sin(t), amount * 0.8f * std::sin(t * 0.53f + 1.3f) };
    }

    FirearmStep UpdateFirearm(World& world, EntityID holder, const WorldQuery& query, const FirearmCommand& command,
                              const FirearmHolder& pose, float deltaSeconds)
    {
        FirearmStep step;
        Firearm* firearm = world.Firearms().Get(holder);
        if (firearm == nullptr)
        {
            return step;
        }
        const FirearmDefinition& definition = firearm->definition;

        // Raise or lower the sights. They come down while loading: the rifle
        // is turned to reach the magazine.
        const bool canAim = command.aim && firearm->action != FirearmAction::Loading;
        const float aimRate = deltaSeconds / std::max(definition.aimTime, 1e-3f);
        firearm->aimBlend = std::clamp(firearm->aimBlend + (canAim ? aimRate : -aimRate), 0.0f, 1.0f);
        firearm->swayTime += deltaSeconds;

        // Pull the muzzle back down after a shot.
        const float recover = firearm->recoilPitch * (1.0f - std::exp(-definition.recoilRecoverySpeed * deltaSeconds));
        firearm->recoilPitch -= recover;
        step.pitch -= recover;

        // A thrown-out case landing: heard on whatever it falls onto.
        if (firearm->caseFallTime > 0.0f)
        {
            firearm->caseFallTime -= deltaSeconds;
            if (firearm->caseFallTime <= 0.0f)
            {
                const Vector3 from{ firearm->caseLanding.x, firearm->caseLanding.y + 0.5f, firearm->caseLanding.z };
                const auto hit = query.Raycast(from, { 0.0f, -1.0f, 0.0f }, 1.5f);
                const SurfaceMaterial surface = hit ? hit->material : SurfaceMaterial::Dirt;
                const Vector3 landing = hit ? hit->point : firearm->caseLanding;
                world.EmitSound("casing_" + std::string(ToString(surface)), landing);
            }
        }

        // Work through the current action; a long step may finish more than one.
        if (firearm->action != FirearmAction::Ready)
        {
            firearm->actionTime -= deltaSeconds;
            while (firearm->action != FirearmAction::Ready && firearm->actionTime <= 0.0f)
            {
                const float overshoot = firearm->actionTime;
                FinishAction(world, *firearm, pose);
                if (firearm->action != FirearmAction::Ready)
                {
                    firearm->actionTime += overshoot;
                }
            }
        }

        if (command.fire)
        {
            if (firearm->action == FirearmAction::Ready)
            {
                if (firearm->chambered)
                {
                    Fire(world, holder, *firearm, pose, step);
                }
                else
                {
                    world.EmitSound("rifle_dry_fire", pose.eye, 1.0f, true);
                }
            }
            else if (firearm->action == FirearmAction::Loading || firearm->action == FirearmAction::OpeningBolt)
            {
                firearm->stopLoading = firearm->reloading; // Finish this round, then close the bolt
            }
        }
        else if (command.reload && firearm->action == FirearmAction::Ready && RoomInMagazine(*firearm) > 0 &&
                 firearm->reserve > 0)
        {
            firearm->reloading = true;
            firearm->stopLoading = false;
            StartAction(world, *firearm, FirearmAction::OpeningBolt, pose.eye);
        }
        return step;
    }
}
