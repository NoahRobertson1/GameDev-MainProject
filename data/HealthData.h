#pragma once

// Body-part health: how much each part of a person can take, bleeding,
// fractures, falls, and what injuries do to them. Data only: data/health.json
// is read into these structs by src/health/HealthLoader, and the rules live
// in src/health/. Times are seconds, distances metres.

#include <array>
#include <cstddef>
#include <cstdint>

namespace game
{
    // The parts a person's health is kept in (as in Escape from Tarkov).
    enum class BodyPart : std::uint8_t
    {
        Head,
        Thorax,
        Stomach,
        LeftArm,
        RightArm,
        LeftLeg,
        RightLeg,
        Count
    };

    inline constexpr std::size_t BodyPartCount = static_cast<std::size_t>(BodyPart::Count);

    struct BodyPartDefinition
    {
        float health = 60.0f;
        bool vital = false;       // Destroyed (no health left): death (the head and thorax)
        // Once destroyed, damage to the part is shared out among the parts
        // that are not, scaled by this (a ruined stomach passes on more than
        // a ruined arm).
        float spreadScale = 1.0f;
        float hitRadius = 0.06f;  // How thick its hit zones round the bones are (metres)
    };

    // The chances (0..1) that a wound bleeds or breaks the bone. A bullet's
    // come from its firearm (data/weapons.json); fractures are only of limbs.
    struct WoundChances
    {
        float lightBleeding = 0.0f;
        float heavyBleeding = 0.0f;
        float fracture = 0.0f;
    };

    struct BleedingDefinition
    {
        float lightRate = 0.4f;     // Health lost per second from the bleeding part
        float heavyRate = 1.6f;
        // Seconds until a bleed stops by itself (0 = it never does: it needs
        // a bandage or tourniquet, which arrive with the inventory).
        float lightClotTime = 90.0f;
        float heavyClotTime = 0.0f;
    };

    // Falls hurt the legs once they are higher than a person can land from safely.
    struct FallDefinition
    {
        float safeHeight = 3.0f;       // Metres fallen with no harm
        float damagePerMetre = 25.0f;  // Each leg, per metre beyond the safe height
        float fractureHeight = 4.0f;   // From this high, a leg may break...
        float fractureChance = 0.5f;   // ...this likely (each leg)
    };

    // What injuries do. A leg or arm counts as injured when it is broken
    // or destroyed.
    struct InjuryEffectsDefinition
    {
        float oneLegSpeedScale = 0.75f;   // Limping on one injured leg (no running)
        float bothLegsSpeedScale = 0.55f; // Both legs injured
        float armSwayScale = 2.5f;        // Each injured arm: the aim wavers this much more
        float armHandlingScale = 1.3f;    // Each injured arm: working the bolt and loading take this much longer
    };

    // Hunger and thirst: energy and water (0..100 percentage points) run
    // down slowly; low, they make a person shaky, and at nothing they hurt.
    struct NeedsDefinition
    {
        float energyStart = 80.0f;        // What a person starts with
        float hydrationStart = 70.0f;
        float energyPerMinute = 0.8f;     // Used up walking about (and standing)...
        float hydrationPerMinute = 1.2f;
        float runningScale = 2.0f;        // ...this much faster running
        float low = 20.0f;                // At or below this, hungry or thirsty:
        float hungryHandlingScale = 1.15f; // the bolt, loading and raising the sights take longer...
        float thirstySwayScale = 1.3f;    // ...the aim wavers more
        float starvingDamage = 0.03f;     // At nothing: health lost per second (spread over the body), and no running
        float dehydratedDamage = 0.06f;
    };

    struct HealthDefinitions
    {
        std::array<BodyPartDefinition, BodyPartCount> parts{};
        BleedingDefinition bleeding;
        FallDefinition fall;
        InjuryEffectsDefinition effects;
        NeedsDefinition needs;
    };
}
