#pragma once

#include <cstdint>

namespace game
{
    // Stable identifier for anything that exists in the world. IDs are never
    // reused within a session, so a stale ID can be detected rather than
    // silently referring to a different entity.
    using EntityID = std::uint32_t;

    inline constexpr EntityID InvalidEntity = 0;
}
