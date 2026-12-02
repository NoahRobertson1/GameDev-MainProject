#include "TestFramework.h"
#include "SampleRegion.h"

#include "world/RegionGeometry.h"
#include "world/RegionLoader.h"
#include "world/Scatter.h"
#include "world/TerrainGenerator.h"

#include <raymath.h>

#include <cmath>
#include <optional>
#include <vector>

// Rivers and their falls, escarpments, and what the scatterer does with
// steep ground. (The rest of the generator is in TerrainTests, the rest of
// the scatterer in ScatterTests.)
namespace game
{
    namespace
    {
        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        // A river running south down the middle (x = 0) from z = -60 to z = 60: level 10 to z = -5, then a drop to 4.
        RiverDefinition FallingRiver()
        {
            RiverDefinition river;
            river.points = { { { 0.0f, -60.0f }, 10.0f }, { { 0.0f, -5.0f }, 9.8f }, { { 0.0f, 0.0f }, 4.2f }, { { 0.0f, 60.0f }, 4.0f } };
            river.width = 6.0f;
            river.depth = 1.0f;
            river.bank = 8.0f;
            return river;
        }

        // 200 m of ground at height 12 with nothing on it but what the test adds.
        RegionDefinition Plain()
        {
            RegionDefinition region;
            region.terrain.size = 200.0f;
            region.terrain.minHeight = -10.0f;
            region.terrain.maxHeight = 60.0f;
            region.playableMin = { -90.0f, -90.0f };
            region.playableMax = { 90.0f, 90.0f };
            return region;
        }

        TerrainGeneratorDefinition Level()
        {
            TerrainGeneratorDefinition generator;
            generator.baseHeight = 12.0f;
            generator.edgeHeight = 0.0f;
            return generator;
        }
    }

    TEST_CASE(RiverLineFollowsItsPointsAndItsWaterNeverRises)
    {
        const RiverLine line = RiverCentreLine(FallingRiver());
        CHECK(line.points.size() > 40 && line.points.size() == line.levels.size() && line.points.size() == line.along.size());
        CHECK(Near(line.halfWidth, 3.0f) && Near(line.levels.front(), 10.0f) && Near(line.levels.back(), 4.0f));
        bool falling = true;
        bool onward = true;
        for (std::size_t i = 1; i < line.points.size(); ++i)
        {
            falling = falling && line.levels[i] <= line.levels[i - 1] + 1e-4f;
            onward = onward && line.along[i] > line.along[i - 1];
        }
        CHECK(falling && onward);
        CHECK(line.along.back() > 119.0f && line.along.back() < 128.0f); // 120 m as the crow flies; a little more round its curve
        CHECK(line.min.y <= -59.9f && line.max.y >= 59.9f);

        // Asked from beside it: how far, and how high the water stands there.
        const RiverNearest above = NearestOnRiver(line, { 5.0f, -30.0f });
        CHECK(Near(above.distance, 5.0f, 0.05f) && above.level > 9.8f && above.level < 10.0f);
        const RiverNearest below = NearestOnRiver(line, { -2.0f, 30.0f });
        CHECK(Near(below.distance, 2.0f, 0.05f) && below.level > 4.0f && below.level < 4.2f);
        CHECK(below.along > above.along);

        // The region's water: in the river bank to bank, in a wetland out to its reach; nowhere else.
        std::vector<WetlandDefinition> wetlands{ { { 60.0f, 60.0f }, 10.0f, 2.0f, 1.0f } };
        const RegionWaters waters(wetlands, { FallingRiver() });
        CHECK(waters.LevelAt({ 1.0f, -30.0f }).has_value() && !waters.LevelAt({ 6.0f, -30.0f }).has_value());
        CHECK(waters.LevelAt({ 6.0f, -30.0f }, 4.0f).has_value()); // With a margin
        CHECK(waters.LevelAt({ 60.0f, 60.0f }) == std::optional<float>(2.0f));
        CHECK(!waters.LevelAt({ -60.0f, 60.0f }));
        CHECK(waters.Covers({ 0.0f, 30.0f }, 3.5f) && !waters.Covers({ 0.0f, 30.0f }, 4.5f) && waters.Covers({ 0.0f, 30.0f }, 4.5f, 1.0f));
        CHECK(!waters.Covers({ 40.0f, 0.0f }, -5.0f)); // Low ground with no water over it is dry
    }

    TEST_CASE(RiverFallsAreWhereTheWaterDropsSteeply)
    {
        const RiverLine line = RiverCentreLine(FallingRiver());
        const std::vector<RiverFall> falls = RiverFalls(line);
        CHECK(falls.size() == 1);
        if (falls.size() != 1)
        {
            return;
        }
        // Lip above, foot below, a few metres apart, at the drop (z from -5 to 0) and nowhere else.
        CHECK(falls[0].lip < falls[0].foot);
        CHECK(line.levels[falls[0].lip] - line.levels[falls[0].foot] > 4.0f);
        CHECK(line.points[falls[0].lip].y > -9.0f && line.points[falls[0].foot].y < 4.0f);
        // The line never doubles back on itself, even through two points that close together.
        bool onward = true;
        for (std::size_t i = 1; i < line.points.size(); ++i)
        {
            onward = onward && line.points[i].y > line.points[i - 1].y;
        }
        CHECK(onward);
        // A river that only slopes has none.
        RiverDefinition gentle;
        gentle.points = { { { 0.0f, -60.0f }, 10.0f }, { { 0.0f, 60.0f }, 4.0f } };
        CHECK(RiverFalls(RiverCentreLine(gentle)).empty());
    }

    TEST_CASE(GeneratorCutsARiverItsFallAndLeavesTheRoadStanding)
    {
        RegionDefinition region = Plain();
        region.rivers.push_back(FallingRiver());
        // A road crossing it at z = 30 (where the water stands at about 4.1).
        RoadDefinition road;
        road.points = { { -80.0f, 30.0f }, { 80.0f, 30.0f } };
        road.width = 5.0f;
        road.shoulder = 4.0f;
        region.roads.push_back(road);
        const GeneratedTerrain generated = GenerateTerrain(region, Level());
        const Terrain& terrain = generated.terrain;
        const RiverLine line = RiverCentreLine(region.rivers.front());

        // Mid-stream the bed is its depth below the water, above the fall and below it; the fall is a step in the bed.
        CHECK(Near(terrain.Height(0.0f, -30.0f), NearestOnRiver(line, { 0.0f, -30.0f }).level - 1.0f, 0.1f));
        CHECK(Near(terrain.Height(0.0f, 15.0f), NearestOnRiver(line, { 0.0f, 15.0f }).level - 1.0f, 0.1f));
        CHECK(terrain.Height(0.0f, -8.0f) - terrain.Height(0.0f, 3.0f) > 4.5f);
        // At the water's edge the ground is just above the water; the banks rise from there to the land around.
        const float level = NearestOnRiver(line, { 0.0f, -30.0f }).level;
        CHECK(terrain.Height(3.6f, -30.0f) > level && terrain.Height(3.6f, -30.0f) < level + 0.8f);
        CHECK(terrain.Height(7.0f, -30.0f) > terrain.Height(4.0f, -30.0f));
        CHECK(Near(terrain.Height(14.0f, -30.0f), 12.0f, 0.2f)); // Beyond the bank: untouched
        // The bed is stones (rock), not forest floor.
        CHECK(terrain.Layers(0.0f, -30.0f)[3] > 0.5f);

        // The road keeps its height right up to the channel (for a bridge), where the bank beside it has come down.
        CHECK(Near(terrain.Height(5.0f, 30.0f), 12.0f, 0.3f));
        CHECK(terrain.Height(5.0f, 40.0f) < 8.0f);
        CHECK(terrain.Height(0.0f, 30.0f) < 4.0f); // And the channel is open under it
    }

    TEST_CASE(GeneratorRaisesTheGroundLeftOfAnEscarpment)
    {
        RegionDefinition region = Plain();
        TerrainGeneratorDefinition generator = Level();
        TerrainCliff cliff;
        cliff.points = { { 0.0f, -80.0f }, { 0.0f, 80.0f } }; // North to south: its left is the east
        cliff.height = 10.0f;
        cliff.width = 6.0f;
        cliff.taper = 30.0f;
        cliff.roughness = 0.0f;
        generator.cliffs.push_back(cliff);
        const Terrain terrain = GenerateTerrain(region, generator).terrain;
        CHECK(Near(terrain.Height(20.0f, 0.0f), 22.0f, 0.1f));  // Up on it
        CHECK(Near(terrain.Height(-20.0f, 0.0f), 12.0f, 0.1f)); // Below it
        CHECK(terrain.Slope(0.0f, 0.0f) > 1.5f);                // The face between: steep
        CHECK(terrain.Layers(0.0f, 0.0f)[3] > 0.8f);            // ...and rock
        // It dies away towards its ends, where the high ground can be walked up to.
        CHECK(terrain.Height(20.0f, 70.0f) < 16.0f && terrain.Height(20.0f, 70.0f) > 12.2f);
        CHECK(terrain.Slope(0.0f, 76.0f) < 0.4f);
    }

    TEST_CASE(ScatterCanWantSteepGroundAndFaceDownIt)
    {
        // A ramp rising to the east across the middle third (slope 1), level either side.
        constexpr int Samples = 121;
        std::vector<float> heights(static_cast<std::size_t>(Samples) * Samples);
        for (int row = 0; row < Samples; ++row)
        {
            for (int column = 0; column < Samples; ++column)
            {
                const float x = static_cast<float>(column) - 60.0f;
                heights[static_cast<std::size_t>(row) * Samples + static_cast<std::size_t>(column)] = std::clamp(x + 20.0f, 0.0f, 40.0f);
            }
        }
        const Terrain terrain(120.0f, Samples, heights);
        RegionDefinition region;
        region.scatter.seed = 5;
        ScatterRule faces;
        faces.name = "rock faces";
        faces.models = { "cliff" };
        faces.density = 4.0f;
        faces.spacing = 4.0f;
        faces.footprint = 1.0f;
        faces.minSlope = 0.8f;
        faces.maxSlope = 5.0f;
        faces.faceDownhill = true;
        region.scatter.rules.push_back(faces);
        const std::vector<ScatterPlacement> placed = ScatterObjects(region, terrain);
        CHECK(placed.size() > 20);
        bool onTheSlope = true;
        bool facingDown = true;
        for (const ScatterPlacement& placement : placed)
        {
            onTheSlope = onTheSlope && placement.position.x > -22.0f && placement.position.x < 22.0f;
            // Downhill is west (-X): the model's front (+Z, turned by its yaw) looks that way.
            const Vector3 front{ std::sin(placement.rotation.y), 0.0f, std::cos(placement.rotation.y) };
            facingDown = facingDown && front.x < -0.95f;
        }
        CHECK(onTheSlope && facingDown);

        // Without the wish for steep ground, the same rule covers the level ground too.
        region.scatter.rules.front().minSlope = 0.0f;
        const std::vector<ScatterPlacement> everywhere = ScatterObjects(region, terrain);
        CHECK(everywhere.size() > placed.size() * 2);

        // Nothing is scattered in a river.
        RegionDefinition wet;
        wet.scatter.seed = 5;
        ScatterRule reeds = faces;
        reeds.minSlope = 0.0f;
        reeds.spacing = 1.0f;
        reeds.density = 30.0f;
        wet.scatter.rules.push_back(reeds);
        RiverDefinition river;
        river.points = { { { -50.0f, 40.0f }, 1.0f }, { { 50.0f, 40.0f }, 1.0f } }; // Along the level ground at x < -20 (height 0)
        river.width = 8.0f;
        wet.rivers.push_back(river);
        bool dry = true;
        for (const ScatterPlacement& placement : ScatterObjects(wet, terrain))
        {
            dry = dry && !(placement.position.x > -49.0f && placement.position.x < -21.0f && std::fabs(placement.position.z - 40.0f) < 3.5f);
        }
        CHECK(dry);
    }

    TEST_CASE(ScatterRulesCanKeepToAnAreaAndGoFirst)
    {
        const Terrain terrain(200.0f, 5, std::vector<float>(25, 0.0f)); // Level
        RegionDefinition region;
        region.scatter.seed = 9;
        ScatterRule everywhere;
        everywhere.name = "trees";
        everywhere.models = { "tree" };
        everywhere.density = 3.0f;
        everywhere.spacing = 3.0f;
        everywhere.footprint = 1.0f;
        region.scatter.rules.push_back(everywhere);
        ScatterRule stand = everywhere;
        stand.name = "old trees";
        stand.models = { "old" };
        stand.spacing = 8.0f;
        stand.footprint = 3.0f;
        stand.areaCentre = { 30.0f, -20.0f };
        stand.areaRadius = 40.0f;
        stand.areaBlend = 10.0f;
        region.scatter.rules.push_back(stand);

        const auto count = [](const std::vector<ScatterPlacement>& placed, std::size_t rule) {
            return std::count_if(placed.begin(), placed.end(), [&](const ScatterPlacement& p) { return p.rule == rule; });
        };
        // Last in the list, the old trees get only the gaps the others left.
        const std::vector<ScatterPlacement> after = ScatterObjects(region, terrain);
        // Marked first, they take their ground and the others keep clear of them.
        region.scatter.rules[1].first = true;
        const std::vector<ScatterPlacement> before = ScatterObjects(region, terrain);
        CHECK(count(before, 1) > 20 && count(before, 1) * 2 > count(after, 1) * 3);
        bool inside = true;
        bool clear = true;
        for (const ScatterPlacement& old : before)
        {
            if (old.rule != 1)
            {
                continue;
            }
            inside = inside && std::hypot(old.position.x - 30.0f, old.position.z + 20.0f) <= 40.0f;
            for (const ScatterPlacement& other : before)
            {
                clear = clear && (other.rule == 1 || std::hypot(other.position.x - old.position.x, other.position.z - old.position.z) >= 3.9f);
            }
        }
        CHECK(inside);
        CHECK(clear);
        // Away from the area the other rule is as it was: the same trees in the same places.
        bool same = true;
        for (const ScatterPlacement& tree : after)
        {
            if (tree.rule == 0 && std::hypot(tree.position.x - 30.0f, tree.position.z + 20.0f) > 50.0f)
            {
                same = same && std::any_of(before.begin(), before.end(), [&](const ScatterPlacement& other) {
                    return other.rule == 0 && other.position.x == tree.position.x && other.position.z == tree.position.z;
                });
            }
        }
        CHECK(same);
    }

    TEST_CASE(SampleRegionHasARiverThatFallsAndABridgeOverIt)
    {
        const auto& data = testdata::SampleRegion();
        CHECK(data.loaded && data.region.rivers.size() == 1);
        if (data.region.rivers.empty())
        {
            return;
        }
        const RiverDefinition& river = data.region.rivers.front();
        const RiverLine line = RiverCentreLine(river);
        // Somewhere along it the water drops more than ten metres within ten: the waterfall.
        float greatestDrop = 0.0f;
        for (std::size_t i = 0; i < line.points.size(); ++i)
        {
            for (std::size_t j = i + 1; j < line.points.size() && line.along[j] - line.along[i] <= 10.0f; ++j)
            {
                greatestDrop = std::max(greatestDrop, line.levels[i] - line.levels[j]);
            }
        }
        CHECK(greatestDrop > 10.0f);
        // Where it runs level (not at its fall), inside the playable area: its bed is under the water, and the
        // water never stands above its banks.
        bool under = true;
        bool contained = true;
        for (std::size_t i = 0; i < line.points.size(); ++i)
        {
            const Vector2 p = line.points[i];
            if (SignedDistanceOutside(p, data.region.playableMin, data.region.playableMax) > -5.0f)
            {
                continue;
            }
            const Vector2 before = line.points[i > 0 ? i - 1 : i];
            const Vector2 after = line.points[i + 1 < line.points.size() ? i + 1 : i];
            Vector2 side{ -(after.y - before.y), after.x - before.x };
            const float length = std::max(std::sqrt(side.x * side.x + side.y * side.y), 1e-4f);
            side = { side.x / length * (line.halfWidth + 2.5f), side.y / length * (line.halfWidth + 2.5f) };
            // (Not where it falls: there the banks step down with it.)
            const bool level = i + 4 < line.points.size() && i >= 4 && line.levels[i - 4] - line.levels[i + 4] < 0.5f;
            if (level)
            {
                const bool held = data.terrain.Height(p.x + side.x, p.y + side.y) > line.levels[i] &&
                                  data.terrain.Height(p.x - side.x, p.y - side.y) > line.levels[i];
                under = under && data.terrain.Height(p.x, p.y) < line.levels[i] - 0.3f;
                contained = contained && held;
            }
        }
        CHECK(under && contained);

        // The bridge: where the road crosses, with the road standing either side of the channel.
        const LocationPlacement* bridge = nullptr;
        for (const LocationPlacement& placement : data.region.locations)
        {
            bridge = placement.file == "locations/bridge.json" ? &placement : bridge;
        }
        CHECK(bridge != nullptr);
        if (bridge != nullptr)
        {
            const RiverNearest crossing = NearestOnRiver(line, bridge->position);
            CHECK(crossing.distance < 1.0f);
            const float bed = data.terrain.Height(bridge->position.x, bridge->position.y);
            CHECK(bed < crossing.level - 0.5f);
            // Six metres up and down the road from it the ground is road again, well above the water.
            const Vector2 along{ std::sin(bridge->yaw), std::cos(bridge->yaw) };
            for (const float way : { -6.0f, 6.0f })
            {
                CHECK(data.terrain.Height(bridge->position.x + along.x * way, bridge->position.y + along.y * way) > crossing.level + 0.8f);
            }
        }

        // The loader refuses a river whose water rises downstream.
        LoadMessages messages;
        const std::string rising = R"({ "name": "r", "terrain": { "size": 100, "heightmap": "h.png", "splatmap": "s.png", "minHeight": 0, "maxHeight": 10,
            "layers": ["a", "b", "c", "d"] }, "playableArea": { "min": [-40, -40], "max": [40, 40] }, "spawn": { "position": [0, 0] },
            "rivers": [ { "points": [ [0, 0, 2], [10, 0, 3] ] } ] })";
        CHECK(!ParseRegion(rising, "region.json", messages));
        CHECK(messages.error.find("rise downstream") != std::string::npos);
    }
}
