#include "health/BodyHealth.h"

#include "world/World.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace game
{
    namespace
    {
        constexpr std::array<std::string_view, BodyPartCount> Names{ "head", "thorax", "stomach", "leftArm",
                                                                     "rightArm", "leftLeg", "rightLeg" };
        constexpr std::array<std::string_view, BodyPartCount> DisplayNames{ "head", "thorax", "stomach", "left arm",
                                                                            "right arm", "left leg", "right leg" };

        std::size_t Index(BodyPart part)
        {
            return static_cast<std::size_t>(part);
        }

        // xorshift32, like the firearms': small, fast and deterministic.
        float NextRandom(std::uint32_t& state)
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return static_cast<float>(state >> 8) / static_cast<float>(1u << 24); // [0, 1)
        }

        // Takes up to `damage` from one part (no sharing out); returns what it could not take.
        float TakeFrom(BodyHealth& health, BodyPart part, float damage, DamageKind kind)
        {
            BodyHealth::Part& state = health.parts[Index(part)];
            const float taken = std::min(state.current, damage);
            state.current -= taken;
            if (state.current <= 0.0f)
            {
                state.current = 0.0f;
                if (health.definition.parts[Index(part)].vital && !health.dead)
                {
                    health.dead = true;
                    health.causeOfDeath = kind;
                    health.fatalPart = part;
                }
            }
            return damage - taken;
        }

        // A new bleed (a heavy one replaces a light one); returns the bleeding started, if any.
        Bleeding StartBleeding(BodyHealth::Part& state, Bleeding bleeding)
        {
            if (bleeding == Bleeding::None || static_cast<int>(state.bleeding) >= static_cast<int>(bleeding))
            {
                return Bleeding::None;
            }
            state.bleeding = bleeding;
            state.bleedingTime = 0.0f;
            return bleeding;
        }
    }

    std::string_view ToString(BodyPart part)
    {
        return Index(part) < BodyPartCount ? Names[Index(part)] : "unknown";
    }

    std::string_view DisplayName(BodyPart part)
    {
        return Index(part) < BodyPartCount ? DisplayNames[Index(part)] : "unknown";
    }

    bool BodyPartFromString(std::string_view name, BodyPart& part)
    {
        const auto found = std::find(Names.begin(), Names.end(), name);
        if (found == Names.end())
        {
            return false;
        }
        part = static_cast<BodyPart>(found - Names.begin());
        return true;
    }

    bool IsArm(BodyPart part)
    {
        return part == BodyPart::LeftArm || part == BodyPart::RightArm;
    }

    bool IsLeg(BodyPart part)
    {
        return part == BodyPart::LeftLeg || part == BodyPart::RightLeg;
    }

    BodyHealth MakeBodyHealth(const HealthDefinitions& definition)
    {
        BodyHealth health;
        health.definition = definition;
        for (std::size_t i = 0; i < BodyPartCount; ++i)
        {
            health.parts[i].current = definition.parts[i].health;
        }
        return health;
    }

    float MaximumHealth(const BodyHealth& health, BodyPart part)
    {
        return health.definition.parts[Index(part)].health;
    }

    float CurrentHealth(const BodyHealth& health, BodyPart part)
    {
        return health.parts[Index(part)].current;
    }

    bool IsDestroyed(const BodyHealth& health, BodyPart part)
    {
        return health.parts[Index(part)].current <= 0.0f;
    }

    float TotalHealth(const BodyHealth& health)
    {
        float total = 0.0f;
        for (const BodyHealth::Part& part : health.parts)
        {
            total += part.current;
        }
        return total;
    }

    float TotalMaximumHealth(const BodyHealth& health)
    {
        float total = 0.0f;
        for (const BodyPartDefinition& part : health.definition.parts)
        {
            total += part.health;
        }
        return total;
    }

    bool IsInjured(const BodyHealth& health, BodyPart part)
    {
        return health.parts[Index(part)].fractured || IsDestroyed(health, part);
    }

    float DamageBodyPart(BodyHealth& health, BodyPart part, float damage, DamageKind kind)
    {
        if (health.dead || damage <= 0.0f)
        {
            return 0.0f;
        }
        const float before = TotalHealth(health);
        const float left = TakeFrom(health, part, damage, kind);
        if (left > 0.0f && !health.dead)
        {
            std::array<BodyPart, BodyPartCount> others{};
            std::size_t count = 0;
            for (std::size_t i = 0; i < BodyPartCount; ++i)
            {
                if (i != Index(part) && health.parts[i].current > 0.0f)
                {
                    others[count++] = static_cast<BodyPart>(i);
                }
            }
            const float share = left * health.definition.parts[Index(part)].spreadScale / static_cast<float>(std::max<std::size_t>(count, 1));
            for (std::size_t i = 0; i < count && !health.dead; ++i)
            {
                TakeFrom(health, others[i], share, kind);
            }
        }
        return before - TotalHealth(health);
    }

    WoundResult Wound(BodyHealth& health, BodyPart part, float damage, const WoundChances& chances, DamageKind kind,
                      Vector3 direction, EntityID attacker)
    {
        WoundResult result;
        if (health.dead)
        {
            return result;
        }
        ++health.hits;
        health.lastHitPart = part;
        health.lastHitDirection = direction;
        health.lastAttacker = attacker;

        result.damage = DamageBodyPart(health, part, damage, kind);
        result.killed = health.dead;
        if (health.dead)
        {
            return result;
        }

        BodyHealth::Part& state = health.parts[Index(part)];
        if (NextRandom(health.randomState) < chances.heavyBleeding)
        {
            result.bleeding = StartBleeding(state, Bleeding::Heavy);
        }
        else if (NextRandom(health.randomState) < chances.lightBleeding)
        {
            result.bleeding = StartBleeding(state, Bleeding::Light);
        }
        if ((IsArm(part) || IsLeg(part)) && !state.fractured && NextRandom(health.randomState) < chances.fracture)
        {
            state.fractured = true;
            result.fracture = true;
        }
        return result;
    }

    WoundResult Fall(BodyHealth& health, float height)
    {
        WoundResult result;
        const FallDefinition& fall = health.definition.fall;
        if (health.dead || height <= fall.safeHeight)
        {
            return result;
        }
        ++health.hits;
        health.lastHitPart = BodyPart::LeftLeg;
        health.lastHitDirection = { 0.0f, -1.0f, 0.0f };
        health.lastAttacker = InvalidEntity;

        const float damage = (height - fall.safeHeight) * fall.damagePerMetre;
        for (const BodyPart leg : { BodyPart::LeftLeg, BodyPart::RightLeg })
        {
            result.damage += DamageBodyPart(health, leg, damage, DamageKind::Fall);
            BodyHealth::Part& state = health.parts[Index(leg)];
            if (!health.dead && height >= fall.fractureHeight && !state.fractured &&
                NextRandom(health.randomState) < fall.fractureChance)
            {
                state.fractured = true;
                result.fracture = true;
            }
        }
        result.killed = health.dead;
        return result;
    }

    void UpdateBodyHealth(BodyHealth& health, float deltaSeconds)
    {
        if (health.dead)
        {
            return;
        }
        const BleedingDefinition& bleeding = health.definition.bleeding;
        for (std::size_t i = 0; i < BodyPartCount && !health.dead; ++i)
        {
            BodyHealth::Part& part = health.parts[i];
            if (part.bleeding == Bleeding::None)
            {
                continue;
            }
            part.bleedingTime += deltaSeconds;
            const bool heavy = part.bleeding == Bleeding::Heavy;
            const float clotTime = heavy ? bleeding.heavyClotTime : bleeding.lightClotTime;
            DamageBodyPart(health, static_cast<BodyPart>(i), (heavy ? bleeding.heavyRate : bleeding.lightRate) * deltaSeconds,
                           DamageKind::Bleeding);
            if (clotTime > 0.0f && part.bleedingTime >= clotTime)
            {
                part.bleeding = Bleeding::None;
                part.bleedingTime = 0.0f;
            }
        }
    }

    void UpdateBodyHealths(World& world, float deltaSeconds)
    {
        world.BodyHealths().ForEach([&](EntityID, BodyHealth& health) { UpdateBodyHealth(health, deltaSeconds); });
    }

    InjuryEffects Effects(const BodyHealth& health)
    {
        const InjuryEffectsDefinition& definition = health.definition.effects;
        InjuryEffects effects;
        const int legs = static_cast<int>(IsInjured(health, BodyPart::LeftLeg)) + static_cast<int>(IsInjured(health, BodyPart::RightLeg));
        if (legs > 0)
        {
            effects.moveSpeedScale = legs == 1 ? definition.oneLegSpeedScale : definition.bothLegsSpeedScale;
            effects.canRun = false;
        }
        const float arms = static_cast<float>(static_cast<int>(IsInjured(health, BodyPart::LeftArm)) +
                                              static_cast<int>(IsInjured(health, BodyPart::RightArm)));
        effects.swayScale = 1.0f + (definition.armSwayScale - 1.0f) * arms;
        effects.handlingScale = 1.0f + (definition.armHandlingScale - 1.0f) * arms;
        return effects;
    }

    float LimpingLeg(const BodyHealth& health)
    {
        const bool left = IsInjured(health, BodyPart::LeftLeg);
        const bool right = IsInjured(health, BodyPart::RightLeg);
        return left == right || health.dead ? 0.0f : (left ? 1.0f : -1.0f);
    }
}
