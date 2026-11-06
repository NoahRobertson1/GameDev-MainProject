#include "health/Needs.h"

#include <algorithm>
#include <cstddef>

namespace game
{
    namespace
    {
        constexpr float MaxNeed = 100.0f;

        // Health lost all over, each part in proportion to how much it can
        // take (so the body wastes evenly), the parts already gone left out.
        void Waste(BodyHealth& health, float damage, DamageKind kind)
        {
            float total = 0.0f;
            for (std::size_t i = 0; i < BodyPartCount; ++i)
            {
                if (health.parts[i].current > 0.0f)
                {
                    total += MaximumHealth(health, static_cast<BodyPart>(i));
                }
            }
            if (total <= 0.0f)
            {
                return;
            }
            for (std::size_t i = 0; i < BodyPartCount && !health.dead; ++i)
            {
                const BodyPart part = static_cast<BodyPart>(i);
                if (health.parts[i].current > 0.0f)
                {
                    DamageBodyPart(health, part, damage * MaximumHealth(health, part) / total, kind);
                }
            }
        }
    }

    Needs MakeNeeds(const NeedsDefinition& definition)
    {
        return { std::clamp(definition.energyStart, 0.0f, MaxNeed), std::clamp(definition.hydrationStart, 0.0f, MaxNeed) };
    }

    void UpdateNeeds(Needs& needs, BodyHealth& health, float deltaSeconds, bool running)
    {
        if (health.dead || deltaSeconds <= 0.0f)
        {
            return;
        }
        const NeedsDefinition& definition = health.definition.needs;
        const float minutes = deltaSeconds / 60.0f * (running ? definition.runningScale : 1.0f);
        needs.energy = std::max(0.0f, needs.energy - definition.energyPerMinute * minutes);
        needs.hydration = std::max(0.0f, needs.hydration - definition.hydrationPerMinute * minutes);
        if (Starving(needs))
        {
            Waste(health, definition.starvingDamage * deltaSeconds, DamageKind::Hunger);
        }
        if (Dehydrated(needs))
        {
            Waste(health, definition.dehydratedDamage * deltaSeconds, DamageKind::Thirst);
        }
    }

    void Nourish(Needs& needs, float energy, float hydration)
    {
        needs.energy = std::clamp(needs.energy + energy, 0.0f, MaxNeed);
        needs.hydration = std::clamp(needs.hydration + hydration, 0.0f, MaxNeed);
    }

    bool Hungry(const Needs& needs, const NeedsDefinition& definition)
    {
        return needs.energy <= definition.low;
    }

    bool Starving(const Needs& needs)
    {
        return needs.energy <= 0.0f;
    }

    bool Thirsty(const Needs& needs, const NeedsDefinition& definition)
    {
        return needs.hydration <= definition.low;
    }

    bool Dehydrated(const Needs& needs)
    {
        return needs.hydration <= 0.0f;
    }

    InjuryEffects NeedsEffects(const Needs& needs, const NeedsDefinition& definition)
    {
        InjuryEffects effects;
        if (Hungry(needs, definition))
        {
            effects.handlingScale = definition.hungryHandlingScale;
        }
        if (Thirsty(needs, definition))
        {
            effects.swayScale = definition.thirstySwayScale;
        }
        effects.canRun = !Starving(needs) && !Dehydrated(needs);
        return effects;
    }

    InjuryEffects Combine(const InjuryEffects& a, const InjuryEffects& b)
    {
        return { a.moveSpeedScale * b.moveSpeedScale, a.canRun && b.canRun, a.swayScale * b.swayScale, a.handlingScale * b.handlingScale };
    }
}
