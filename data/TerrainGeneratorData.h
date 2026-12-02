#pragma once

// The "generator" section of a region file: how tools/region_tool shapes the
// terrain and paints its layers before saving the heightmap and splatmap.
// Data only: the behaviour lives in src/world/TerrainGenerator. The game never
// reads this section; it loads the saved images.
//
// Roads, wetlands and location pads come from the rest of the region file, so
// the generator and the game always agree on where they are.

#include <raylib.h>

#include <cstdint>
#include <vector>

namespace game
{
    // Rolling ground: several octaves of smooth noise added together.
    struct TerrainNoise
    {
        float amplitude = 4.0f;    // Metres up or down from the base height (roughly)
        float wavelength = 160.0f; // Metres between bumps of the largest octave
        int octaves = 4;
        float persistence = 0.45f; // Each octave is this much weaker than the last (and twice as fine)
    };

    // A rounded hill.
    struct TerrainHill
    {
        Vector2 centre{ 0.0f, 0.0f };
        float height = 10.0f;
        float radius = 40.0f; // Spread of the hill (it fades out at about twice this)
    };

    // A long ridge following a line, with a rocky crest.
    struct TerrainRidge
    {
        std::vector<Vector2> points;
        float height = 15.0f;
        float width = 30.0f;      // Distance from the crest to where the ridge has mostly faded
        float roughness = 0.3f;   // Fraction of the height varied along the ridge by noise
    };

    // An escarpment: the ground on the left of a line (as it runs from its
    // first point to its last) stands `height` higher than on the right, the
    // step between them `width` metres across: a cliff where that is narrow.
    // It dies away over `taper` metres towards either end, where the high
    // ground can be walked up to.
    struct TerrainCliff
    {
        std::vector<Vector2> points;
        float height = 10.0f;
        float width = 6.0f;
        float taper = 40.0f;
        float roughness = 5.0f; // Metres the edge wanders in and out
    };

    // Splat painting: how the four layers (forest floor, grass, mud, rock) are spread.
    struct TerrainPainting
    {
        float rockSlopeStart = 0.45f;   // Rise per metre where rock starts showing (~24 degrees)
        float rockSlopeFull = 0.8f;     // ...and where it fully covers the ground (~39 degrees)
        float meadowWavelength = 90.0f; // Size of grassy patches
        float meadowCoverage = 0.25f;   // Fraction of the region that is grassy
        float roadVergeWidth = 3.0f;    // Grass either side of roads
        float locationGrassBlend = 6.0f; // Grass around locations fades out over this distance
        // Deep woods: no meadow inside these circles (x, z, radius), the grass
        // giving way to forest floor over the last woodsBlend metres.
        std::vector<Vector3> woods;
        float woodsBlend = 25.0f;
    };

    struct TerrainGeneratorDefinition
    {
        std::uint32_t seed = 1;
        float sampleSpacing = 1.0f; // Metres between heightmap samples (and splatmap pixels)
        float baseHeight = 4.0f;
        std::vector<TerrainNoise> noise;
        std::vector<TerrainHill> hills;
        std::vector<TerrainRidge> ridges;
        std::vector<TerrainCliff> cliffs;
        float edgeHeight = 20.0f; // Hills rising outside the playable area
        float edgeWidth = 60.0f;
        TerrainPainting painting;
    };
}
