#include "combat/Firearms.h"

#include "combat/Ballistics.h"
#include "combat/SpentCases.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace game
{
    namespace
    {
        constexpr float TwoPi = 6.28318530718f;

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

        // The spent case flips out of the port: up and to the right, a little
        // back, spinning as the ejector kicks its base and it pivots on the
        // extractor's claw, so its mouth swings out to the right first.
        void ThrowOutCase(World& world, Firearm& firearm, const FirearmHolder& pose)
        {
            const Vector3 up = Normalised(Cross(pose.right, pose.look));
            const Vector3 back{ -pose.look.x, -pose.look.y, -pose.look.z };
            const auto random = [&](float low, float high) { return low + (high - low) * NextRandom(firearm.randomState); };
            const float speed = firearm.definition.caseEjectSpeed;
            const float outwards = speed * random(0.8f, 1.0f);
            const float upwards = speed * random(0.55f, 0.8f);
            const float backwards = speed * random(0.05f, 0.2f);
            const float turn = -random(45.0f, 80.0f); // Radians per second about the rifle's up
            const float wobble = random(-8.0f, 8.0f);

            SpentCase spent;
            spent.model = firearm.definition.caseModel.empty() ? 0 : ModelIdFromName(firearm.definition.caseModel);
            spent.position = pose.caseExit;
            // As it lay in the chamber: its length along the barrel, mouth forwards.
            const Matrix chamber{ pose.right.x, up.x, back.x, 0.0f,
                                  pose.right.y, up.y, back.y, 0.0f,
                                  pose.right.z, up.z, back.z, 0.0f,
                                  0.0f, 0.0f, 0.0f, 1.0f };
            spent.rotation = QuaternionFromMatrix(chamber);
            spent.velocity = Vector3Add(pose.velocity, Vector3Add(Vector3Add(Vector3Scale(pose.right, outwards), Vector3Scale(up, upwards)),
                                                                  Vector3Scale(back, backwards)));
            spent.spin = Vector3Add(Vector3Add(Vector3Scale(up, turn), Vector3Scale(pose.right, wobble)), Vector3Scale(back, wobble * 0.5f));
            spent.randomState = firearm.randomState | 1u;
            EjectCase(world, spent);
        }

        void StartAction(World& world, Firearm& firearm, FirearmAction action, Vector3 soundPosition, bool attached)
        {
            firearm.action = action;
            firearm.actionTime = ActionDuration(firearm);
            switch (action)
            {
            case FirearmAction::OpeningBolt:
                world.EmitSound(firearm.definition.sounds + "_bolt_open", soundPosition, 1.0f, attached);
                break;
            case FirearmAction::ClosingBolt:
                world.EmitSound(firearm.definition.sounds + "_bolt_close", soundPosition, 1.0f, attached);
                break;
            case FirearmAction::MagazineOut:
                world.EmitSound(firearm.definition.sounds + "_magazine_out", soundPosition, 1.0f, attached);
                break;
            case FirearmAction::Racking:
                world.EmitSound(firearm.definition.sounds + "_slide", soundPosition, 1.0f, attached);
                break;
            case FirearmAction::Striking:
                firearm.struck = false;
                world.EmitSound(firearm.definition.sounds + "_swing", soundPosition, 1.0f, attached);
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
                if (firearm.definition.kind == FirearmKind::BoltAction)
                {
                    StartAction(world, firearm, FirearmAction::OpeningBolt, pose.eye, pose.attached);
                }
                else
                {
                    firearm.action = FirearmAction::Ready;
                    firearm.actionTime = 0.0f;
                }
                break;

            case FirearmAction::MagazineOut:
                StartAction(world, firearm, FirearmAction::MagazineIn, pose.eye, pose.attached);
                break;

            case FirearmAction::MagazineIn:
            {
                // One with as many rounds in it as there are to fill it with.
                const int taken = std::min(RoomInMagazine(firearm), firearm.reserve);
                firearm.magazine += taken;
                firearm.reserve -= taken;
                world.EmitSound(firearm.definition.sounds + "_magazine_in", pose.eye, 1.0f, pose.attached);
                if (!firearm.chambered && firearm.magazine > 0)
                {
                    StartAction(world, firearm, FirearmAction::Racking, pose.eye, pose.attached);
                }
                else
                {
                    firearm.reloading = false;
                    firearm.action = FirearmAction::Ready;
                    firearm.actionTime = 0.0f;
                }
                break;
            }

            case FirearmAction::Racking:
                if (!firearm.chambered && firearm.magazine > 0)
                {
                    --firearm.magazine;
                    firearm.chambered = true;
                }
                firearm.reloading = false;
                firearm.action = FirearmAction::Ready;
                firearm.actionTime = 0.0f;
                break;

            case FirearmAction::Striking:
                firearm.action = FirearmAction::Ready;
                firearm.actionTime = 0.0f;
                break;

            case FirearmAction::OpeningBolt:
                if (firearm.caseInChamber)
                {
                    firearm.caseInChamber = false;
                    ThrowOutCase(world, firearm, pose);
                }
                if (firearm.reloading && RoomInMagazine(firearm) > 0 && firearm.reserve > 0 && !firearm.stopLoading)
                {
                    StartAction(world, firearm, FirearmAction::Loading, pose.eye, pose.attached);
                }
                else
                {
                    StartAction(world, firearm, FirearmAction::ClosingBolt, pose.eye, pose.attached);
                }
                break;

            case FirearmAction::Loading:
                ++firearm.magazine;
                --firearm.reserve;
                world.EmitSound("rifle_load_round", pose.eye, 1.0f, pose.attached);
                if (RoomInMagazine(firearm) > 0 && firearm.reserve > 0 && !firearm.stopLoading)
                {
                    StartAction(world, firearm, FirearmAction::Loading, pose.eye, pose.attached);
                }
                else
                {
                    StartAction(world, firearm, FirearmAction::ClosingBolt, pose.eye, pose.attached);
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
            if (definition.kind == FirearmKind::SemiAuto)
            {
                // The slide throws the case out and strips the next round off the magazine.
                firearm.caseInChamber = false;
                ThrowOutCase(world, firearm, pose);
                if (firearm.magazine > 0)
                {
                    --firearm.magazine;
                    firearm.chambered = true;
                }
            }

            // Where the sights point (with the aiming sway), then a random
            // direction inside the spread cone around it.
            const Vector2 sway = AimSway(firearm);
            const Vector3 aimed = Deflect(pose.look, pose.right, sway.x, sway.y);
            const float spread = CurrentSpread(firearm, pose.movement);
            const float angle = spread * std::sqrt(NextRandom(firearm.randomState)); // Uniform over the cone's disc
            const float around = TwoPi * NextRandom(firearm.randomState);
            const Vector3 direction = Deflect(aimed, pose.right, angle * std::sin(around), angle * std::cos(around));

            FireProjectile(world, holder, pose.eye, direction, definition, firearm.velocityScale);
            world.EmitSound(definition.sounds + (firearm.suppressed ? "_shot_suppressed" : "_shot"), pose.eye, 1.0f, pose.attached);
            world.EmitNoise(NoiseKind::Gunshot, pose.eye, definition.shotNoiseRadius * firearm.noiseScale, holder);

            const float kick = definition.recoilPitch * firearm.recoilScale;
            step.pitch += kick;
            step.yaw += definition.recoilYaw * firearm.recoilScale * (2.0f * NextRandom(firearm.randomState) - 1.0f);
            firearm.recoilPitch += kick * definition.recoilRecovery;
            step.fired = true;

            firearm.action = FirearmAction::Recovering;
            firearm.actionTime = ActionDuration(firearm);
        }
    }

    Firearm MakeFirearm(const FirearmDefinition& definition, int reserve)
    {
        Firearm firearm;
        firearm.definition = definition;
        if (definition.kind == FirearmKind::Melee)
        {
            return firearm;
        }
        // A rifle's magazine is topped up through the open bolt, the fifth round chambered from
        // it; a pistol carries a full magazine and one more in the chamber.
        const bool extra = definition.kind == FirearmKind::SemiAuto;
        firearm.magazine = std::max(definition.magazineCapacity - (extra ? 0 : 1), 0);
        firearm.chambered = definition.magazineCapacity > 0;
        firearm.reserve = std::max(reserve, 0);
        return firearm;
    }

    Firearm MakeFirearm(const FirearmDefinition& definition, int loaded, Attachments fitted, const AttachmentSet& attachments)
    {
        Firearm firearm;
        firearm.definition = definition;
        if (definition.kind != FirearmKind::Melee)
        {
            firearm.chambered = loaded > 0;
            firearm.magazine = std::clamp(loaded - 1, 0, definition.magazineCapacity);
        }
        FitAttachments(firearm, fitted, attachments);
        return firearm;
    }

    int LoadedRounds(const Firearm& firearm)
    {
        return firearm.magazine + (firearm.chambered ? 1 : 0);
    }

    bool IsFitted(const Firearm& firearm, AttachmentKind kind)
    {
        return (firearm.fitted & AttachmentBit(kind)) != 0;
    }

    bool CanFit(const Firearm& firearm, AttachmentKind kind)
    {
        if ((firearm.definition.allowedAttachments & AttachmentBit(kind)) == 0 || IsFitted(firearm, kind))
        {
            return false;
        }
        // One sight at a time.
        return !IsSight(kind) || (!IsFitted(firearm, AttachmentKind::RedDot) && !IsFitted(firearm, AttachmentKind::Scope));
    }

    void FitAttachments(Firearm& firearm, Attachments fitted, const AttachmentSet& attachments)
    {
        fitted &= firearm.definition.allowedAttachments;
        if ((fitted & AttachmentBit(AttachmentKind::RedDot)) != 0)
        {
            fitted &= static_cast<Attachments>(~AttachmentBit(AttachmentKind::Scope)); // One sight
        }
        firearm.fitted = fitted;
        firearm.suppressed = false;
        firearm.muzzleExtra = 0.0f;
        firearm.noiseScale = 1.0f;
        firearm.velocityScale = 1.0f;
        firearm.recoilScale = 1.0f;
        firearm.zoom = 1.0f;
        firearm.aimTimeScale = 1.0f;
        firearm.opticSway = 1.0f;
        if (IsFitted(firearm, AttachmentKind::Suppressor))
        {
            const AttachmentDefinition& suppressor = attachments[static_cast<std::size_t>(AttachmentKind::Suppressor)];
            firearm.suppressed = true;
            firearm.muzzleExtra = suppressor.length;
            firearm.noiseScale = suppressor.noiseScale;
            firearm.velocityScale = suppressor.velocityScale;
            firearm.recoilScale = suppressor.recoilScale;
        }
        for (const AttachmentKind kind : { AttachmentKind::RedDot, AttachmentKind::Scope })
        {
            if (IsFitted(firearm, kind))
            {
                const AttachmentDefinition& sight = attachments[static_cast<std::size_t>(kind)];
                firearm.zoom = std::max(sight.zoom, 1.0f);
                firearm.aimTimeScale = sight.aimTimeScale;
                firearm.opticSway = sight.swayScale;
            }
        }
    }

    float AimFieldOfView(const Firearm& firearm, float fieldOfView)
    {
        if (firearm.zoom <= 1.0f)
        {
            // Open sights (or a red dot): the eye narrows on the target a little; never wider than unaimed.
            return std::min(firearm.definition.aimFieldOfView, fieldOfView);
        }
        constexpr float HalfDegree = 0.00872664626f;
        return 2.0f * std::atan(std::tan(fieldOfView * HalfDegree) / firearm.zoom) / (2.0f * HalfDegree);
    }

    float ActionDuration(const Firearm& firearm)
    {
        const FirearmDefinition& definition = firearm.definition;
        const float scale = std::max(firearm.handlingScale, 0.1f); // Slower with injured arms
        switch (firearm.action)
        {
        case FirearmAction::Ready:
            return 0.0f;
        case FirearmAction::Recovering:
            return definition.fireRecovery * scale;
        case FirearmAction::OpeningBolt:
            return definition.boltOpenTime * scale;
        case FirearmAction::Loading:
            return definition.loadRoundTime * scale;
        case FirearmAction::ClosingBolt:
            return definition.boltCloseTime * scale;
        case FirearmAction::MagazineOut:
            return definition.magazineOutTime * scale;
        case FirearmAction::MagazineIn:
            return definition.magazineInTime * scale;
        case FirearmAction::Racking:
            return definition.rackTime * scale;
        case FirearmAction::Striking:
            return definition.strikeTime * scale;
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
        const float amount = definition.swayAmplitude * firearm.swayScale * firearm.opticSway * SmoothStep(firearm.aimBlend);
        // Two unrelated frequencies, so the drift never repeats exactly: a slow figure of eight.
        return { amount * std::sin(t), amount * 0.8f * std::sin(t * 0.53f + 1.3f) };
    }

    FirearmStep UpdateFirearm(World& world, EntityID holder, const FirearmCommand& command, const FirearmHolder& pose,
                              float deltaSeconds)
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
        // Down to run with it, or back up.
        const float lowerRate = deltaSeconds / std::max(definition.lowerTime * firearm->handlingScale, 1e-3f);
        firearm->lowered = std::clamp(firearm->lowered + (command.lower ? lowerRate : -lowerRate), 0.0f, 1.0f);
        const bool ready = firearm->lowered < 0.2f;

        const bool melee = definition.kind == FirearmKind::Melee;
        const bool busyHands = firearm->action == FirearmAction::Loading || firearm->action == FirearmAction::MagazineOut ||
                               firearm->action == FirearmAction::MagazineIn || firearm->action == FirearmAction::Racking;
        const bool canAim = command.aim && !command.lower && !busyHands && !melee;
        const float aimRate = deltaSeconds / std::max(definition.aimTime * firearm->aimTimeScale * firearm->handlingScale, 1e-3f);
        firearm->aimBlend = std::clamp(firearm->aimBlend + (canAim ? aimRate : -aimRate), 0.0f, 1.0f);
        firearm->swayTime += deltaSeconds;

        // Pull the muzzle back down after a shot.
        const float recover = firearm->recoilPitch * (1.0f - std::exp(-definition.recoilRecoverySpeed * deltaSeconds));
        firearm->recoilPitch -= recover;
        step.pitch -= recover;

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

        // A knife: the blade lands part of the way through the strike.
        if (firearm->action == FirearmAction::Striking && !firearm->struck && ActionProgress(*firearm) >= definition.strikeAt)
        {
            firearm->struck = true;
            Thrust(world, holder, pose.eye, pose.look, definition);
        }

        if (melee)
        {
            if (command.fire && ready && firearm->action == FirearmAction::Ready)
            {
                ++firearm->shotsFired;
                StartAction(world, *firearm, FirearmAction::Striking, pose.eye, pose.attached);
            }
            return step;
        }

        if (command.fire && ready)
        {
            if (firearm->action == FirearmAction::Ready)
            {
                if (firearm->chambered)
                {
                    Fire(world, holder, *firearm, pose, step);
                }
                else
                {
                    world.EmitSound(definition.sounds + "_dry_fire", pose.eye, 1.0f, pose.attached);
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
            StartAction(world, *firearm, definition.kind == FirearmKind::SemiAuto ? FirearmAction::MagazineOut : FirearmAction::OpeningBolt,
                        pose.eye, pose.attached);
        }
        return step;
    }
}
