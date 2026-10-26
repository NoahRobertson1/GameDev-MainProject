#include "world/Components.h"

#include <array>

namespace game
{
    namespace
    {
        constexpr std::array<std::string_view, static_cast<std::size_t>(SurfaceMaterial::Count)> MaterialNames{
            "dirt", "forest", "grass", "mud", "rock", "wood", "metal", "flesh"
        };
    }

    std::string_view ToString(SurfaceMaterial material)
    {
        const auto index = static_cast<std::size_t>(material);
        return index < MaterialNames.size() ? MaterialNames[index] : "dirt";
    }

    bool SurfaceMaterialFromString(std::string_view name, SurfaceMaterial& material)
    {
        for (std::size_t i = 0; i < MaterialNames.size(); ++i)
        {
            if (MaterialNames[i] == name)
            {
                material = static_cast<SurfaceMaterial>(i);
                return true;
            }
        }
        return false;
    }

    std::string_view ToString(FirearmAction action)
    {
        switch (action)
        {
        case FirearmAction::Ready:
            return "Ready";
        case FirearmAction::Recovering:
            return "Recovering";
        case FirearmAction::OpeningBolt:
            return "OpeningBolt";
        case FirearmAction::Loading:
            return "Loading";
        case FirearmAction::ClosingBolt:
            return "ClosingBolt";
        }
        return "Unknown";
    }
}
