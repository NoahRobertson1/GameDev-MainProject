#pragma once

#include "data/HealthData.h"
#include "health/BodyHealth.h"
#include "world/Components.h"

namespace game
{
    // A person as they start: energy and water as the definition says.
    Needs MakeNeeds(const NeedsDefinition& definition);

    // One simulation step: energy and water run down (faster running), and
    // once either has run out the body is hurt a little, all over.
    void UpdateNeeds(Needs& needs, BodyHealth& health, float deltaSeconds, bool running);

    // Eaten or drunk: percentage points more (or less: salty food), kept in 0..100.
    void Nourish(Needs& needs, float energy, float hydration);

    bool Hungry(const Needs& needs, const NeedsDefinition& definition);   // Low on energy...
    bool Starving(const Needs& needs);                                     // ...or out of it
    bool Thirsty(const Needs& needs, const NeedsDefinition& definition);
    bool Dehydrated(const Needs& needs);

    // What hunger and thirst do (alongside injuries: see Combine).
    InjuryEffects NeedsEffects(const Needs& needs, const NeedsDefinition& definition);

    // Both at once: the scales multiplied, running only if both allow it.
    InjuryEffects Combine(const InjuryEffects& a, const InjuryEffects& b);
}
