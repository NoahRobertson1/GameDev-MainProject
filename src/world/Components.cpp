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

    std::string_view ToString(GroupRole role)
    {
        switch (role)
        {
        case GroupRole::Leader: return "leader";
        case GroupRole::Scout: return "scout";
        case GroupRole::Flanker: return "flanker";
        case GroupRole::Rifleman: break;
        }
        return "rifleman";
    }

    bool GroupRoleFromString(std::string_view name, GroupRole& role)
    {
        for (const GroupRole each : { GroupRole::Rifleman, GroupRole::Leader, GroupRole::Scout, GroupRole::Flanker })
        {
            if (name == ToString(each))
            {
                role = each;
                return true;
            }
        }
        return false;
    }

    std::string_view ToString(GroupState state)
    {
        switch (state)
        {
        case GroupState::Patrolling: return "patrolling";
        case GroupState::Traveling: return "travelling";
        case GroupState::Investigating: return "investigating";
        case GroupState::Searching: return "searching";
        case GroupState::Combat: return "fighting";
        case GroupState::Regrouping: return "regrouping";
        case GroupState::FallingBack: return "fallen back";
        case GroupState::Resting: return "resting";
        }
        return "patrolling";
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
        case FirearmAction::MagazineOut:
            return "MagazineOut";
        case FirearmAction::MagazineIn:
            return "MagazineIn";
        case FirearmAction::Racking:
            return "Racking";
        case FirearmAction::Striking:
            return "Striking";
        }
        return "Unknown";
    }
}
