#pragma once

#include "data/HealthData.h"
#include "world/Components.h"
#include "world/Entity.h"

#include <raylib.h>

#include <string_view>

namespace game
{
    class World;

    // The part's name in data files and flags ("leftLeg"), and for people to read ("left leg").
    std::string_view ToString(BodyPart part);
    std::string_view DisplayName(BodyPart part);
    // Returns false (leaving `part` alone) for an unknown name.
    bool BodyPartFromString(std::string_view name, BodyPart& part);

    bool IsArm(BodyPart part);
    bool IsLeg(BodyPart part);

    // Everything whole: every part at full health, no bleeding or fractures.
    BodyHealth MakeBodyHealth(const HealthDefinitions& definition);

    float MaximumHealth(const BodyHealth& health, BodyPart part);
    float CurrentHealth(const BodyHealth& health, BodyPart part);
    bool IsDestroyed(const BodyHealth& health, BodyPart part);
    float TotalHealth(const BodyHealth& health);
    float TotalMaximumHealth(const BodyHealth& health);
    bool IsInjured(const BodyHealth& health, BodyPart part); // Broken or destroyed (limbs)

    // Takes `damage` from the part. Whatever it cannot take (all of it, once
    // the part is destroyed) is shared out evenly among the parts that are
    // not destroyed, scaled by the part's spreadScale. Destroying a vital
    // part kills. Returns the health lost in all.
    float DamageBodyPart(BodyHealth& health, BodyPart part, float damage, DamageKind kind);

    struct WoundResult
    {
        float damage = 0.0f;   // Health lost in all
        bool killed = false;   // This wound killed
        Bleeding bleeding = Bleeding::None; // A bleed it started (or made heavy)
        bool fracture = false; // A bone it broke
    };

    // A wound to one part (a bullet): damage, then the chances that it
    // bleeds and, for a limb, breaks the bone. `direction` is the way the
    // bullet was going.
    WoundResult Wound(BodyHealth& health, BodyPart part, float damage, const WoundChances& chances, DamageKind kind,
                      Vector3 direction = { 0.0f, 0.0f, -1.0f }, EntityID attacker = InvalidEntity);

    // Landing from `height` metres: beyond the safe height both legs are
    // hurt, and from higher still they may break.
    WoundResult Fall(BodyHealth& health, float height);

    // One simulation step of bleeding (and bleeds stopping by themselves).
    void UpdateBodyHealth(BodyHealth& health, float deltaSeconds);
    void UpdateBodyHealths(World& world, float deltaSeconds);

    // What a person's injuries do to them.
    struct InjuryEffects
    {
        float moveSpeedScale = 1.0f;
        bool canRun = true;
        float swayScale = 1.0f;     // Aiming sway
        float handlingScale = 1.0f; // Time to work the bolt, load and raise the sights
    };
    InjuryEffects Effects(const BodyHealth& health);

    // The leg a person limps on: +1 left, -1 right, or 0 (none injured, or
    // both, which makes them shuffle instead).
    float LimpingLeg(const BodyHealth& health);
}
