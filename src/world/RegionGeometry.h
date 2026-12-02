#pragma once

#include "data/RegionData.h"

#include <raylib.h>

#include <cstdint>
#include <optional>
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

    // Whether someone standing there has reached the region's way out.
    bool AtExit(const RegionDefinition& region, Vector3 position);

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

    // A river's centre line as a smooth curve through its points, sampled
    // roughly every `step` metres, with the water's height at each sample
    // (falling evenly from one of the river's points to the next) and how
    // far along the river each is.
    struct RiverLine
    {
        std::vector<Vector2> points;
        std::vector<float> levels;
        std::vector<float> along;
        float halfWidth = 3.5f;
        Vector2 min{ 0.0f, 0.0f }; // The box round it (centre line only)
        Vector2 max{ 0.0f, 0.0f };
    };
    RiverLine RiverCentreLine(const RiverDefinition& river, float step = 1.5f);

    // Where a river falls: the samples of its centre line at the lip and the
    // foot of each stretch where the water drops steeply (a waterfall).
    struct RiverFall
    {
        std::size_t lip = 0;
        std::size_t foot = 0;
    };
    std::vector<RiverFall> RiverFalls(const RiverLine& river, float steepness = 0.6f, float leastDrop = 1.5f);

    // The nearest place on a river to a point: how far, how far along, and
    // how high the water stands there.
    struct RiverNearest
    {
        float distance = 0.0f;
        float along = 0.0f;
        float level = 0.0f;
    };
    RiverNearest NearestOnRiver(const RiverLine& river, Vector2 point);

    // The water of a region, for asking whether somewhere is under it:
    // wetlands (out to WetlandWaterReach) and rivers (bank to bank).
    class RegionWaters
    {
    public:
        RegionWaters() = default;
        RegionWaters(const std::vector<WetlandDefinition>& wetlands, const std::vector<RiverDefinition>& rivers);

        // How high the water stands over (x, z): the highest of the bodies
        // of water reaching there (rivers `margin` metres wider than they
        // are). Nothing: no water there, however low the ground.
        std::optional<float> LevelAt(Vector2 point, float margin = 0.0f) const;

        // Whether ground at this height there is under water (or within `above` of its surface).
        bool Covers(Vector2 point, float ground, float above = 0.0f) const;

        const std::vector<RiverLine>& Rivers() const { return rivers; }

    private:
        std::vector<WetlandDefinition> wetlands;
        std::vector<RiverLine> rivers;
    };
}
