#include "render/Lod.h"

namespace game
{
    LodMode NextLodMode(LodMode mode)
    {
        switch (mode)
        {
        case LodMode::Auto:
            return LodMode::ForceHighest;
        case LodMode::ForceHighest:
            return LodMode::ForceLowest;
        case LodMode::ForceLowest:
            return LodMode::Auto;
        }
        return LodMode::Auto;
    }

    std::string_view ToString(LodMode mode)
    {
        switch (mode)
        {
        case LodMode::Auto:
            return "auto";
        case LodMode::ForceHighest:
            return "highest";
        case LodMode::ForceLowest:
            return "lowest";
        }
        return "unknown";
    }

    int SelectLod(float distance, std::span<const float> switchDistances, LodMode mode)
    {
        const int lowest = static_cast<int>(switchDistances.size());
        switch (mode)
        {
        case LodMode::ForceHighest:
            return 0;
        case LodMode::ForceLowest:
            return lowest;
        case LodMode::Auto:
            break;
        }

        for (int level = 0; level < lowest; ++level)
        {
            if (distance < switchDistances[static_cast<std::size_t>(level)])
            {
                return level;
            }
        }
        return lowest;
    }
}
