#include "TestFramework.h"

#include "player/PlayerController.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
#include "world/ModelIds.h"
#include "world/TestScene.h"
#include "world/World.h"

#include <cmath>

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

    TEST_CASE(TestSceneHillAndTreesSitOnTheGround)
    {
        World world;
        BuildTestScene(world);

        CHECK(TestSceneGroundHeight(-18.0f, 6.0f) > 2.9f); // The hill
        CHECK(Near(TestSceneGroundHeight(0.0f, 16.0f), 0.0f, 0.01f)); // Flat at the spawn

        // Every tree stands on the ground, including those on the hill.
        bool allOnGround = true;
        for (const EntityID tree : world.ModelRenderables().Entities())
        {
            if (world.ModelRenderables().Get(tree)->model == Models::ForestGround)
            {
                continue; // The ground itself
            }
            const Vector3 p = world.Transforms().Get(tree)->position;
            allOnGround = allOnGround && Near(p.y, TestSceneGroundHeight(p.x, p.z), 1e-3f);
        }
        CHECK(allOnGround);
    }
}
