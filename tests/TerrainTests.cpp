#include "TestFramework.h"

#include "SampleRegion.h"
#include "core/Png16.h"
#include "player/PlayerController.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
#include "world/RegionBuilder.h"
#include "world/TerrainGenerator.h"
#include "world/World.h"

#include <cmath>
#include <optional>
#include <vector>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        constexpr float Step = 1.0f / 60.0f;

        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        // A rounded hill 3 m high at the origin.
        float Hill(float x, float z)
        {
            return 3.0f * std::exp(-(x * x + z * z) / 50.0f);
        }

        Vector3 CameraOffset(const World& world, EntityID player)
        {
            const PlayerSettings settings;
            const Vector3 eye = EyePosition(world, player, settings);
            const Vector3 camera = PlayerCamera(world, player, settings, 1.0f).position;
            return { camera.x - eye.x, camera.y - eye.y, camera.z - eye.z };
        }
    }

    TEST_CASE(GroundFunctionDrivesGroundQueries)
    {
        CollisionWorld collision;
        CHECK(Near(collision.GroundHeight(0.0f, 0.0f), 0.0f)); // Flat by default

        collision.SetGround(Hill);
        CHECK(Near(collision.GroundHeight(0.0f, 0.0f), 3.0f));
        CHECK(Near(collision.SupportHeight({ 0.0f, 3.0f, 0.0f }, 0.35f, 0.35f), 3.0f));
        CHECK(Near(collision.GroundHeight(20.0f, 0.0f), 0.0f, 0.01f));
    }

    TEST_CASE(RaycastHitsUnevenGround)
    {
        CollisionWorld collision;
        collision.SetGround(Hill);

        // Straight down onto the summit.
        const auto down = collision.Raycast({ 0.0f, 10.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, 20.0f);
        CHECK(down && down->entity == InvalidEntity);
        CHECK(down && Near(down->distance, 7.0f, 0.01f));
        CHECK(down && Near(down->normal.y, 1.0f, 0.01f));

        // Horizontally into the side of the hill: the normal faces back towards the ray.
        const auto side = collision.Raycast({ -15.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, 30.0f);
        CHECK(side.has_value());
        CHECK(side && Near(Hill(side->point.x, side->point.z), 1.0f, 0.01f));
        CHECK(side && side->normal.x < 0.0f);

        // Over the top and away: no hit.
        CHECK(!collision.Raycast({ -15.0f, 5.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, 30.0f).has_value());
    }

    TEST_CASE(PlayerWalksOverAHill)
    {
        World world;
        CollisionWorld collision;
        collision.SetGround(Hill);
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 15.0f }, 0.0f); // South of the hill, facing it

        // Walk straight over it, checking the feet stay on the ground and the
        // camera never lags into the slope.
        bool stayedOnGround = true;
        bool cameraSteady = true;
        float highest = 0.0f;
        for (int i = 0; i < 16 * 60; ++i)
        {
            UpdatePlayer(world, player, collision, { 1.0f, 0.0f, false, false }, settings, Step);
            const Vector3 feet = world.Transforms().Get(player)->position;
            stayedOnGround = stayedOnGround && Near(feet.y, Hill(feet.x, feet.z), 0.02f);
            cameraSteady = cameraSteady && std::fabs(CameraOffset(world, player).y) < settings.camera.bobHeight * 2.0f;
            highest = std::max(highest, feet.y);
        }
        CHECK(stayedOnGround);
        CHECK(cameraSteady);
        CHECK(Near(highest, 3.0f, 0.05f));                      // Went over the summit
        CHECK(world.Transforms().Get(player)->position.z < -10.0f); // And down the far side
    }

    TEST_CASE(SlopeSlowdownCurve)
    {
        const PlayerSettings settings;
        CHECK(Near(SlopeSpeedScale(0.0f, settings), 1.0f));
        CHECK(Near(SlopeSpeedScale(-0.5f, settings), 1.0f));            // Downhill: unaffected
        CHECK(Near(SlopeSpeedScale(0.18f, settings), 0.763f, 0.01f));   // ~10 degrees
        CHECK(Near(SlopeSpeedScale(0.36f, settings), 0.583f, 0.01f));   // ~20 degrees
        CHECK(Near(SlopeSpeedScale(5.0f, settings), settings.minSlopeSpeedScale)); // Never slower than this
    }

    TEST_CASE(PlayerSlowsWalkingUphillButNotDownhill)
    {
        // A steady ramp rising 0.3 m per metre towards -Z.
        const auto ramp = [](float, float z) { return -0.3f * z; };
        const PlayerSettings settings;
        const auto steadySpeed = [&](PlayerCommand command) {
            World world;
            CollisionWorld collision;
            collision.SetGround(ramp);
            const EntityID player = CreatePlayer(world, {}, 0.0f);
            for (int i = 0; i < 2 * 60; ++i)
            {
                UpdatePlayer(world, player, collision, command, settings, Step);
            }
            const Vector3 v = world.Players().Get(player)->velocity;
            return std::sqrt(v.x * v.x + v.z * v.z);
        };

        // Up (forwards, -Z): slowed. Down (backwards, +Z): normal backwards speed.
        CHECK(Near(steadySpeed({ 1.0f, 0.0f, false, false }), settings.walkSpeed * SlopeSpeedScale(0.3f, settings), 0.05f));
        CHECK(Near(steadySpeed({ -1.0f, 0.0f, false, false }), settings.walkSpeed * settings.backwardSpeedScale, 0.05f));
        // Across the slope (sideways, +X): no rise, no slowdown.
        CHECK(Near(steadySpeed({ 0.0f, 1.0f, false, false }), settings.walkSpeed, 0.05f));
    }

    TEST_CASE(PlayerClimbsStairs)
    {
        // Five 18 cm risers with 30 cm treads, climbing towards -Z, onto a platform.
        World world;
        CollisionWorld collision;
        for (int i = 0; i < 4; ++i)
        {
            const float top = 0.18f * static_cast<float>(i + 1);
            collision.AddBox(1, { 0.0f, top * 0.5f, -2.0f - 0.3f * (static_cast<float>(i) + 0.5f) }, { 1.6f, top, 0.3f }, 0.0f);
        }
        collision.AddBox(1, { 0.0f, 0.45f, -2.0f - 1.2f - 1.5f }, { 3.0f, 0.9f, 3.0f }, 0.0f);

        // Walk until well onto the platform (it ends at z = -6.2).
        const EntityID player = CreatePlayer(world, {}, 0.0f);
        bool cameraTrailedFeet = false;
        int guard = 0;
        while (world.Transforms().Get(player)->position.z > -4.5f && guard++ < 600)
        {
            UpdatePlayer(world, player, collision, { 1.0f, 0.0f, false, false }, {}, Step);
            // While climbing, the camera trails the feet instead of jumping up each step.
            cameraTrailedFeet = cameraTrailedFeet || CameraOffset(world, player).y < -0.1f;
        }
        CHECK(world.Transforms().Get(player)->position.z <= -4.5f);
        CHECK(Near(world.Transforms().Get(player)->position.y, 0.9f));
        CHECK(cameraTrailedFeet);
    }

    TEST_CASE(TerrainHeightFollowsTheMeshTriangles)
    {
        // One 10 m cell. Corners: (-5, -5) = 0, (5, -5) = 1, (-5, 5) = 2, (5, 5) = 5.
        const Terrain terrain(10.0f, 2, { 0.0f, 1.0f, 2.0f, 5.0f });
        CHECK(Near(terrain.Height(-5.0f, -5.0f), 0.0f));
        CHECK(Near(terrain.Height(5.0f, -5.0f), 1.0f));
        CHECK(Near(terrain.Height(-5.0f, 5.0f), 2.0f));
        CHECK(Near(terrain.Height(5.0f, 5.0f), 5.0f));

        // The cell is split along the diagonal from (+X, -Z) to (-X, +Z), like the mesh.
        CHECK(Near(terrain.Height(0.0f, 0.0f), 1.5f));    // On the diagonal: between its two corners
        CHECK(Near(terrain.Height(-2.5f, -2.5f), 0.75f)); // First triangle
        CHECK(Near(terrain.Height(2.5f, 2.5f), 3.25f));   // Second triangle
        CHECK(Near(terrain.Height(-50.0f, -50.0f), 0.0f)); // Outside: the nearest edge
    }

    TEST_CASE(TerrainSlopeAndNormalOfARamp)
    {
        // Rises 0.5 m per metre towards +X.
        std::vector<float> heights(11 * 11);
        for (int row = 0; row < 11; ++row)
        {
            for (int column = 0; column < 11; ++column)
            {
                heights[static_cast<std::size_t>(row * 11 + column)] = 0.5f * static_cast<float>(column - 5);
            }
        }
        const Terrain terrain(10.0f, 11, heights);
        CHECK(Near(terrain.Slope(0.3f, -1.2f), 0.5f));
        CHECK(terrain.Normal(0.0f, 0.0f).x < -0.4f); // Leans away from the rise
        CHECK(Near(terrain.MinHeight(), -2.5f));
        CHECK(Near(terrain.MaxHeight(), 2.5f));
    }

    TEST_CASE(TerrainLayersComeFromTheSplatmap)
    {
        Terrain terrain(10.0f, 2, { 0.0f, 0.0f, 0.0f, 0.0f });
        CHECK(Near(terrain.Layers(0.0f, 0.0f)[0], 1.0f)); // No splatmap: all layer 0

        // Black (layer 0), red (layer 1), green (layer 2), red + green (over-painted: shared)
        terrain.SetSplat(2, 2, { { 0, 0, 0 }, { 255, 0, 0 }, { 0, 255, 0 }, { 255, 255, 0 } });
        CHECK(Near(terrain.Layers(-2.5f, -2.5f)[0], 1.0f));
        CHECK(Near(terrain.Layers(2.5f, -2.5f)[1], 1.0f));
        CHECK(Near(terrain.Layers(-2.5f, 2.5f)[2], 1.0f));
        const Terrain::LayerWeights shared = terrain.Layers(2.5f, 2.5f);
        CHECK(Near(shared[1], 0.5f) && Near(shared[2], 0.5f) && Near(shared[0], 0.0f));
    }

    TEST_CASE(HeightmapSurvivesSavingAsPng)
    {
        std::vector<float> heights(33 * 33);
        for (std::size_t i = 0; i < heights.size(); ++i)
        {
            heights[i] = -10.0f + 60.0f * std::fmod(static_cast<float>(i) * 0.618f, 1.0f);
        }
        const Terrain original(64.0f, 33, heights);
        const std::optional<GrayImage16> decoded = Png16::Decode(Png16::Encode(original.ToHeightmap(-10.0f, 50.0f)));
        CHECK(decoded.has_value());
        if (decoded)
        {
            const Terrain loaded = Terrain::FromHeightmap(*decoded, 64.0f, -10.0f, 50.0f);
            CHECK(loaded.SamplesPerSide() == 33);
            bool same = true;
            for (int row = 0; row < 33; ++row)
            {
                for (int column = 0; column < 33; ++column)
                {
                    // 16 bits over 60 m: steps of under a millimetre.
                    same = same && Near(loaded.SampleHeight(column, row), original.SampleHeight(column, row), 1e-3f);
                }
            }
            CHECK(same);
        }
    }

    namespace
    {
        RegionDefinition SmallRegion()
        {
            RegionDefinition region;
            region.terrain.size = 200.0f;
            region.terrain.minHeight = -10.0f;
            region.terrain.maxHeight = 60.0f;
            region.playableMin = { -80.0f, -80.0f };
            region.playableMax = { 80.0f, 80.0f };

            LocationPlacement pad;
            pad.position = { 40.0f, -20.0f };
            pad.location.flattenRadius = 10.0f;
            pad.location.flattenBlend = 6.0f;
            pad.location.clearRadius = 14.0f;
            region.locations.push_back(pad);

            RoadDefinition road;
            road.points = { { -90.0f, -90.0f }, { 90.0f, 90.0f } };
            region.roads.push_back(road);

            WetlandDefinition wetland;
            wetland.centre = { -50.0f, 40.0f };
            wetland.radius = 15.0f;
            wetland.waterLevel = 1.0f;
            region.wetlands.push_back(wetland);
            return region;
        }

        TerrainGeneratorDefinition SmallGenerator()
        {
            TerrainGeneratorDefinition generator;
            generator.baseHeight = 4.0f;
            generator.noise.push_back({ 3.0f, 60.0f, 3, 0.5f });
            generator.hills.push_back({ { 0.0f, -50.0f }, 10.0f, 15.0f });
            return generator;
        }
    }

    TEST_CASE(GeneratorIsDeterministic)
    {
        const GeneratedTerrain a = GenerateTerrain(SmallRegion(), SmallGenerator());
        const GeneratedTerrain b = GenerateTerrain(SmallRegion(), SmallGenerator());
        CHECK(a.terrain.SamplesPerSide() == 201);
        bool same = a.splat == b.splat;
        for (int row = 0; row < 201; row += 7)
        {
            for (int column = 0; column < 201; column += 7)
            {
                same = same && a.terrain.SampleHeight(column, row) == b.terrain.SampleHeight(column, row);
            }
        }
        CHECK(same);
    }

    TEST_CASE(GeneratorShapesAndPaintsTheFeatures)
    {
        const RegionDefinition region = SmallRegion();
        const Terrain terrain = GenerateTerrain(region, SmallGenerator()).terrain;

        // The location pad is level, and grassy.
        CHECK(Near(terrain.Height(40.0f, -20.0f), terrain.Height(46.0f, -16.0f), 0.01f));
        CHECK(terrain.Layers(40.0f, -20.0f)[1] > 0.8f);

        // The road is level from side to side, and muddy (a dirt road).
        const float centre = terrain.Height(10.0f, 10.0f);
        CHECK(Near(terrain.Height(11.4f, 8.6f), centre, 0.05f)); // 2 m to one side
        CHECK(Near(terrain.Height(8.6f, 11.4f), centre, 0.05f)); // and the other
        CHECK(terrain.Layers(10.0f, 10.0f)[2] > 0.8f);

        // The wetland sinks below its water level; the hill rises; hills rise beyond the playable area.
        CHECK(terrain.Height(-50.0f, 40.0f) < 1.0f);
        CHECK(terrain.Height(0.0f, -50.0f) > terrain.Height(0.0f, -78.0f) + 5.0f);
        CHECK(terrain.Height(95.0f, 0.0f) > terrain.Height(70.0f, 0.0f) + 3.0f);
    }

    TEST_CASE(SampleRegionObjectsSitOnTheGround)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        World world;
        BuildRegion(world, data.region, data.catalogue, data.terrain);

        // Every scattered model stands on the terrain: pushed in a little (more on slopes)
        // and resting on the lowest ground under its base. (Locations place their own
        // models by hand, on floors, in door frames, lying on their sides.)
        auto inLocation = [&](Vector3 p) {
            for (const LocationPlacement& location : data.region.locations)
            {
                const float dx = p.x - location.position.x;
                const float dz = p.z - location.position.y;
                if (dx * dx + dz * dz < location.location.clearRadius * location.location.clearRadius)
                {
                    return true;
                }
            }
            return false;
        };
        bool allOnGround = true;
        for (const EntityID entity : world.ModelRenderables().Entities())
        {
            const Vector3 p = world.Transforms().Get(entity)->position;
            if (inLocation(p) || world.Doors().Has(entity))
            {
                continue; // (A door's place is the middle of its hinge edge: the gates in the fence)
            }
            const float ground = data.terrain.Height(p.x, p.z);
            // (A rock face on a steep slope is set into it: its foot is on the ground under its
            // front, well below the ground over its middle.)
            const float deepest = data.terrain.Slope(p.x, p.z) > 0.8f ? 8.0f : 1.5f;
            allOnGround = allOnGround && p.y <= ground + 1e-3f && p.y >= ground - deepest;
        }
        CHECK(allOnGround);

        // The farmhouse's floor sits on its levelled pad.
        const LocationPlacement& farmhouse = data.region.locations.front();
        const float padHeight = data.terrain.Height(farmhouse.position.x, farmhouse.position.y);
        CHECK(Near(data.terrain.Height(farmhouse.position.x + 6.0f, farmhouse.position.y + 4.0f), padHeight, 0.02f));
    }
}
