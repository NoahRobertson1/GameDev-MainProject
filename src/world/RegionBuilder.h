#pragma once

#include "data/CombatData.h"
#include "data/RegionData.h"
#include "world/Terrain.h"

#include <cstddef>
#include <vector>

namespace game
{
    class World;

    struct RegionBuildStats
    {
        std::size_t locationObjects = 0;
        std::size_t scatteredObjects = 0;
        std::vector<std::size_t> scatteredPerRule;
    };

    // Fills the world from a loaded region: every object of every placed
    // location (sitting on the terrain at the location's position and yaw),
    // the scattered wilderness objects, invisible walls around the playable
    // area, and the player at the spawn point.
    //
    // Models get the collider listed for them in the asset catalogue, scaled
    // with the object. Practice targets use `target`.
    RegionBuildStats BuildRegion(World& world, const RegionDefinition& region, const AssetCatalogue& catalogue,
                                 const Terrain& terrain, const PracticeTargetDefinition& target = {});
}
