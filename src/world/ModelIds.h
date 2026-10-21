#pragma once

#include "data/AssetManifest.h"
#include "world/Components.h"

#include <array>
#include <string_view>

namespace game::Models
{
    // Names shared by the world (which places models) and the renderer
    // (which loads them), taken from the asset manifest in data/.
    inline constexpr std::string_view FirTreeAName = AssetManifest::FirTrees[0].name;
    inline constexpr std::string_view FirTreeBName = AssetManifest::FirTrees[1].name;
    inline constexpr std::string_view FirTreeCName = AssetManifest::FirTrees[2].name;
    inline constexpr std::string_view ForestGroundName = AssetManifest::ForestGround.name;

    inline constexpr ModelId FirTreeA = ModelIdFromName(FirTreeAName);
    inline constexpr ModelId FirTreeB = ModelIdFromName(FirTreeBName);
    inline constexpr ModelId FirTreeC = ModelIdFromName(FirTreeCName);
    inline constexpr ModelId ForestGround = ModelIdFromName(ForestGroundName);

    inline constexpr std::array<ModelId, 3> FirTrees{ FirTreeA, FirTreeB, FirTreeC };
}
