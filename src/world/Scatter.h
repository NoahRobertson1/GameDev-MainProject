#pragma once

#include "data/RegionData.h"
#include "world/Terrain.h"

#include <raylib.h>

#include <cstdint>
#include <string>
#include <vector>

namespace game
{
    struct ScatterPlacement
    {
        std::size_t rule = 0;  // Index into the region's scatter rules
        std::string model;
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        Vector3 rotation{ 0.0f, 0.0f, 0.0f }; // Yaw, plus a lean to follow the ground if the rule asks for it
        float scale = 1.0f;
    };

    // Places the region's wilderness objects (trees, rocks, logs) over the
    // terrain, from the region's fixed seed, so the same region always gets
    // the same forest.
    //
    // Rules are applied in order (trees first, then smaller things fill the
    // gaps). Each candidate point is kept with a probability given by how well
    // the terrain layers there suit the rule and how steep the ground is, and
    // only if it keeps its distance from objects already placed. Nothing is
    // placed on roads, in standing water or inside a location's clear radius.
    std::vector<ScatterPlacement> ScatterObjects(const RegionDefinition& region, const Terrain& terrain);
}
