#pragma once

#include <span>
#include <string_view>

namespace game
{
    // How the renderer picks a level of detail (LOD) for each model instance.
    enum class LodMode
    {
        Auto,        // By distance from the camera
        ForceHighest, // Always the most detailed level (LOD index 0)
        ForceLowest   // Always the least detailed level
    };

    LodMode NextLodMode(LodMode mode);
    std::string_view ToString(LodMode mode);

    // Picks a level for a model with switchDistances.size() + 1 levels.
    // switchDistances must be ascending: level i is used up to switchDistances[i].
    int SelectLod(float distance, std::span<const float> switchDistances, LodMode mode = LodMode::Auto);
}
