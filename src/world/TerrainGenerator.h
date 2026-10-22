#pragma once

#include "data/RegionData.h"
#include "data/TerrainGeneratorData.h"
#include "world/Terrain.h"

#include <array>
#include <cstdint>
#include <vector>

namespace game
{
    struct GeneratedTerrain
    {
        Terrain terrain;  // Heights and splatmap
        int splatSize = 0; // The splatmap is splatSize x splatSize pixels
        std::vector<std::array<std::uint8_t, 3>> splat;
        int clampedSamples = 0; // Heights outside the region's min/max height (clamped)
    };

    // Shapes the region's terrain from its generator settings: rolling noise,
    // hills, ridgelines and hills rising beyond the playable area; then sinks
    // wetlands, levels location pads and roads; then paints the layers
    // (rock on steep slopes and ridge crests, grassy meadows, verges and
    // clearings around locations, mud in wetlands and on roads).
    //
    // Deterministic: the same inputs always give the same terrain. Used by
    // tools/region_tool, which saves the result as the region's heightmap and
    // splatmap; the game itself only loads those images.
    GeneratedTerrain GenerateTerrain(const RegionDefinition& region, const TerrainGeneratorDefinition& generator);
}
