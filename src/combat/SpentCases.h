#pragma once

#include "world/Events.h"

#include <cstddef>

namespace game
{
    class World;
    class WorldQuery;

    // A spent case is about 12 mm across and 57 mm long (7.92x57 mm): it is
    // simulated as a small sphere for its flight and bounces, and lies on
    // its side once it has stopped.
    inline constexpr float SpentCaseRadius = 0.006f;

    // Cases left lying about; the oldest disappear first.
    inline constexpr std::size_t MaxSpentCases = 40;

    // Adds a case just thrown out.
    void EjectCase(World& world, const SpentCase& thrown);

    // Moves every case one step: it falls and tumbles, bounces off what it
    // hits (more off rock, wood and metal than off soft ground), then rolls
    // and slides to a stop lying on its side. Each landing and bounce hard
    // enough to hear plays "casing_<surface>", louder the harder it lands.
    void UpdateSpentCases(World& world, const WorldQuery& query, float deltaSeconds);
}
