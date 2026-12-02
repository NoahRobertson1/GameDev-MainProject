#pragma once

#include "data/CombatData.h"
#include "data/RegionData.h"
#include "world/Terrain.h"

#include <cstddef>
#include <string>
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
    // The inside of a main building (a location's "interior" object), in the world.
    struct InteriorVolume
    {
        std::string name;   // "farmhouse/house": its location and its own id
        Vector3 centre{};   // Of its floor
        Vector3 size{};     // The room, before `yaw`
        float yaw = 0.0f;
    };
    std::vector<InteriorVolume> RegionInteriors(const RegionDefinition& region, const Terrain& terrain);
    // Whether someone standing at `feet` is in it.
    bool Inside(const InteriorVolume& interior, Vector3 feet);

    RegionBuildStats BuildRegion(World& world, const RegionDefinition& region, const AssetCatalogue& catalogue,
                                 const Terrain& terrain, const PracticeTargetDefinition& target = {});
}
