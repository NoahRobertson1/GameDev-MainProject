#include "TestFramework.h"

#include "world/RegionGeometry.h"
#include "world/Scatter.h"

#include <cmath>
#include <vector>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        // 100 m of flat ground, all layer 0.
        Terrain FlatTerrain()
        {
            return Terrain(100.0f, 101, std::vector<float>(101 * 101, 2.0f));
        }

        RegionDefinition RegionWithTrees()
        {
            RegionDefinition region;
            region.scatter.seed = 42;
            ScatterRule trees;
            trees.name = "trees";
            trees.models = { "a", "b" };
            trees.density = 6.0f;
            trees.spacing = 3.0f;
            trees.footprint = 0.5f;
            trees.minScale = 0.8f;
            trees.maxScale = 1.2f;
            region.scatter.rules.push_back(trees);
            return region;
        }

        float Distance(Vector2 a, Vector2 b)
        {
            return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
        }
    }

    TEST_CASE(ScatterIsTheSameEveryTime)
    {
        const std::vector<ScatterPlacement> a = ScatterObjects(RegionWithTrees(), FlatTerrain());
        const std::vector<ScatterPlacement> b = ScatterObjects(RegionWithTrees(), FlatTerrain());
        CHECK(a.size() > 200);
        CHECK(a.size() == b.size());
        bool same = a.size() == b.size();
        for (std::size_t i = 0; same && i < a.size(); ++i)
        {
            same = a[i].model == b[i].model && a[i].position.x == b[i].position.x && a[i].position.z == b[i].position.z &&
                   a[i].scale == b[i].scale;
        }
        CHECK(same);

        RegionDefinition reseeded = RegionWithTrees();
        reseeded.scatter.seed = 43;
        const std::vector<ScatterPlacement> c = ScatterObjects(reseeded, FlatTerrain());
        CHECK(!c.empty() && (c.size() != a.size() || c[0].position.x != a[0].position.x)); // A different forest
    }

    TEST_CASE(ScatterKeepsItsSpacingAndScale)
    {
        const std::vector<ScatterPlacement> placements = ScatterObjects(RegionWithTrees(), FlatTerrain());
        bool spaced = true;
        bool scaled = true;
        bool grounded = true;
        for (std::size_t i = 0; i < placements.size(); ++i)
        {
            const ScatterPlacement& p = placements[i];
            scaled = scaled && p.scale >= 0.8f && p.scale <= 1.2f && (p.model == "a" || p.model == "b");
            grounded = grounded && std::fabs(p.position.y - 2.0f) < 1e-4f;
            for (std::size_t j = i + 1; j < placements.size(); ++j)
            {
                spaced = spaced && Distance({ p.position.x, p.position.z }, { placements[j].position.x, placements[j].position.z }) >= 3.0f;
            }
        }
        CHECK(spaced);
        CHECK(scaled);
        CHECK(grounded);
    }

    TEST_CASE(ScatterKeepsOffRoadsLocationsAndUnsuitableGround)
    {
        RegionDefinition region = RegionWithTrees();
        RoadDefinition road;
        road.points = { { -50.0f, 0.0f }, { 50.0f, 0.0f } };
        road.width = 6.0f;
        region.roads.push_back(road);
        LocationPlacement location;
        location.position = { 20.0f, 25.0f };
        location.location.clearRadius = 12.0f;
        region.locations.push_back(location);

        // The south half (+Z) is painted red (layer 1), which trees do not like.
        Terrain terrain = FlatTerrain();
        std::vector<std::array<std::uint8_t, 3>> splat(100 * 100, { 0, 0, 0 });
        for (int row = 50; row < 100; ++row)
        {
            for (int column = 0; column < 100; ++column)
            {
                splat[static_cast<std::size_t>(row * 100 + column)] = { 255, 0, 0 };
            }
        }
        terrain.SetSplat(100, 100, splat);
        region.scatter.rules[0].layerWeights = { 1.0f, 0.0f, 1.0f, 1.0f };

        const std::vector<ScatterPlacement> placements = ScatterObjects(region, terrain);
        CHECK(placements.size() > 50);
        bool clear = true;
        for (const ScatterPlacement& p : placements)
        {
            const Vector2 xz{ p.position.x, p.position.z };
            clear = clear && std::fabs(xz.y) > road.width * 0.5f + 0.5f; // Off the road (plus the tree's footprint)
            clear = clear && Distance(xz, location.position) > 12.0f;   // Outside the location
            clear = clear && xz.y < 1.0f;                               // Only on the north half
        }
        CHECK(clear);
    }

    TEST_CASE(ScatterAvoidsSteepGround)
    {
        // A slope rising 1.2 m per metre (50 degrees) across the whole terrain.
        std::vector<float> heights(101 * 101);
        for (int row = 0; row < 101; ++row)
        {
            for (int column = 0; column < 101; ++column)
            {
                heights[static_cast<std::size_t>(row * 101 + column)] = 1.2f * static_cast<float>(column);
            }
        }
        RegionDefinition region = RegionWithTrees();
        region.scatter.rules[0].maxSlope = 0.8f;
        CHECK(ScatterObjects(region, Terrain(100.0f, 101, heights)).empty());
    }

    TEST_CASE(RoadCentreLinePassesThroughItsPoints)
    {
        RoadDefinition road;
        road.points = { { 0.0f, 0.0f }, { 10.0f, 0.0f }, { 20.0f, 10.0f } };
        const std::vector<Vector2> line = RoadCentreLine(road, 1.0f);
        CHECK(line.size() > 20);
        CHECK(Distance(line.front(), road.points.front()) < 1e-4f);
        CHECK(Distance(line.back(), road.points.back()) < 1e-4f);
        CHECK(DistanceToPolyline({ 10.0f, 0.0f }, line).distance < 0.05f);
        // The curve bends a little between points, so beside it is roughly, not exactly, 4 m away.
        const float beside = DistanceToPolyline({ 5.0f, 4.0f }, line).distance;
        CHECK(beside > 3.0f && beside < 5.0f);
    }

    TEST_CASE(ScatterRestsObjectsOnTheLowestGroundUnderTheirBase)
    {
        // A slope rising 0.5 m per metre towards +X: the downhill side of a
        // 1 m base is 0.5 m lower than its centre.
        std::vector<float> heights(101 * 101);
        for (int row = 0; row < 101; ++row)
        {
            for (int column = 0; column < 101; ++column)
            {
                heights[static_cast<std::size_t>(row * 101 + column)] = 0.5f * static_cast<float>(column);
            }
        }
        const Terrain terrain(100.0f, 101, heights);
        RegionDefinition region = RegionWithTrees();
        region.scatter.rules[0].minScale = 1.0f;
        region.scatter.rules[0].maxScale = 1.0f;
        region.scatter.rules[0].baseRadius = 1.0f;

        const std::vector<ScatterPlacement> placements = ScatterObjects(region, terrain);
        CHECK(!placements.empty());
        bool lowest = true;
        for (const ScatterPlacement& p : placements)
        {
            const float downhill = terrain.Height(p.position.x - 1.0f, p.position.z);
            lowest = lowest && std::fabs(p.position.y - downhill) < 0.01f;
        }
        CHECK(lowest);
    }
}
