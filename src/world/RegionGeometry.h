#pragma once

#include "data/RegionData.h"

#include <raylib.h>

#include <cstdint>
#include <span>
#include <vector>

namespace game
{
    // Geometry shared by the terrain generator (which shapes the ground) and
    // the region builder (which keeps scattered objects off roads), so both
    // agree on exactly where things are.

    // A road's centre line as a smooth curve through its points
    // (Catmull-Rom), sampled roughly every `step` metres.
    std::vector<Vector2> RoadCentreLine(const RoadDefinition& road, float step = 2.0f);

    struct PolylineDistance
    {
        float distance = 0.0f; // To the nearest point on the line
        float along = 0.0f;    // Metres along the line to that point
    };

    PolylineDistance DistanceToPolyline(Vector2 point, std::span<const Vector2> line);

    // How far (x, z) is outside the rectangle [min, max]; 0 inside, negative
    // values give the distance to the nearest edge from inside.
    float SignedDistanceOutside(Vector2 point, Vector2 min, Vector2 max);

    // Smooth gradient noise in about [-1, 1]; the same inputs always give the same value.
    float GradientNoise(float x, float z, std::uint32_t seed);

    // Several octaves of GradientNoise: the first has the given wavelength,
    // each next one is twice as fine and `persistence` times as strong.
    float FractalNoise(float x, float z, float wavelength, int octaves, float persistence, std::uint32_t seed);

    float SmoothStep(float edge0, float edge1, float x);

    // Distance from a wetland's centre in units of its radius, with the radius
    // varying around the edge so the shore is irregular rather than a circle.
    // Below 1 is inside the wetland; water is drawn only where this is below
    // WetlandWaterReach (and the ground is below the water level).
    float WetlandDistance(const WetlandDefinition& wetland, Vector2 point);
    inline constexpr float WetlandWaterReach = 1.5f;
}
