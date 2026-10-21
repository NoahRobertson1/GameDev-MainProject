#include "TestFramework.h"

#include "player/PlayerController.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
#include "world/World.h"

#include <algorithm>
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

        void Run(World& world, EntityID player, const CollisionWorld& collision, const PlayerCommand& command, float seconds)
        {
            const PlayerSettings settings;
            for (int i = 0; i < static_cast<int>(std::lround(seconds / Step)); ++i)
            {
                UpdatePlayer(world, player, collision, command, settings, Step);
            }
        }

        // How far the camera is from the steady eye position.
        Vector3 CameraOffset(const World& world, EntityID player)
        {
            const PlayerSettings settings;
            const Vector3 eye = EyePosition(world, player, settings);
            const Vector3 camera = PlayerCamera(world, player, settings, 1.0f).position;
            return { camera.x - eye.x, camera.y - eye.y, camera.z - eye.z };
        }
    }

    TEST_CASE(CameraUsesConfiguredFieldOfView)
    {
        World world;
        PlayerSettings settings;
        settings.camera.fieldOfView = 55.0f;
        const EntityID player = CreatePlayer(world, {}, 0.0f);
        CHECK(Near(PlayerCamera(world, player, settings, 1.0f).fovy, 55.0f));
    }

    TEST_CASE(CameraIsSteadyWhenStandingStill)
    {
        World world;
        CollisionWorld collision;
        const EntityID player = CreatePlayer(world, {}, 0.0f);
        Run(world, player, collision, {}, 1.0f);

        const Vector3 offset = CameraOffset(world, player);
        CHECK(Near(offset.x, 0.0f) && Near(offset.y, 0.0f) && Near(offset.z, 0.0f));
        CHECK(world.Players().Get(player)->footsteps == 0);
    }

    TEST_CASE(CameraBobsWhileWalkingAndCountsFootsteps)
    {
        World world;
        CollisionWorld collision;
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, {}, 0.0f);

        // Sample the camera's vertical offset across a few strides.
        float lowest = 0.0f;
        for (int i = 0; i < 180; ++i)
        {
            UpdatePlayer(world, player, collision, { 1.0f, 0.0f, false, false }, settings, Step);
            lowest = std::min(lowest, CameraOffset(world, player).y);
        }
        CHECK(lowest < -settings.camera.bobHeight * 0.5f);   // It dips...
        CHECK(lowest > -settings.camera.bobHeight * 1.5f);   // ...but only a little
        CHECK(world.Players().Get(player)->footsteps > 0);
    }

    TEST_CASE(CadenceRisesGentlyWithSpeed)
    {
        const PlayerSettings settings;
        CHECK(Near(Cadence(settings.crouchSpeed, settings), settings.crouchCadence));
        CHECK(Near(Cadence(settings.walkSpeed, settings), settings.walkCadence));
        CHECK(Near(Cadence(settings.runSpeed, settings), settings.runCadence));
        CHECK(Near(Cadence(100.0f, settings), settings.runCadence)); // Never faster than running

        // Going faster mostly lengthens the stride.
        CHECK(StepLength(settings.runSpeed, settings) > StepLength(settings.walkSpeed, settings));
        CHECK(StepLength(settings.walkSpeed, settings) > StepLength(settings.crouchSpeed, settings));
        CHECK(Near(StepLength(0.1f, settings), 0.5f)); // Shuffling: small steps, not rapid ones
    }

    TEST_CASE(FootstepsPerSecondMatchCadence)
    {
        const PlayerSettings settings;
        const auto stepsPerSecond = [&](PlayerCommand command) {
            World world;
            CollisionWorld collision;
            const EntityID player = CreatePlayer(world, {}, 0.0f);
            Run(world, player, collision, command, 1.0f); // Get up to speed
            const std::uint32_t before = world.Players().Get(player)->footsteps;
            Run(world, player, collision, command, 4.0f);
            return static_cast<float>(world.Players().Get(player)->footsteps - before) / 4.0f;
        };

        // Within a quarter step per second of the tuned cadence.
        CHECK(Near(stepsPerSecond({ 1.0f, 0.0f, false, false }), settings.walkCadence, 0.25f));
        CHECK(Near(stepsPerSecond({ 1.0f, 0.0f, true, false }), settings.runCadence, 0.25f));
        CHECK(Near(stepsPerSecond({ 1.0f, 0.0f, false, true }), settings.crouchCadence, 0.25f));
    }

    TEST_CASE(CameraDoesNotBobWhenPushingAgainstAWall)
    {
        World world;
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 1.5f, -1.0f }, { 10.0f, 3.0f, 1.0f }, 0.0f); // Wall face at z = -0.5
        const EntityID player = CreatePlayer(world, {}, 0.0f);

        Run(world, player, collision, { 1.0f, 0.0f, false, false }, 1.0f); // Reach the wall
        const std::uint32_t stepsAtWall = world.Players().Get(player)->footsteps;
        Run(world, player, collision, { 1.0f, 0.0f, false, false }, 2.0f); // Keep pushing
        CHECK(world.Players().Get(player)->footsteps == stepsAtWall);
        CHECK(world.Players().Get(player)->feel.bobStrength < 0.05f);
    }

    TEST_CASE(CameraLeansIntoSidewaysMovement)
    {
        World world;
        CollisionWorld collision;
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, {}, 0.0f);

        Run(world, player, collision, { 0.0f, 1.0f, false, false }, 1.0f); // Strafe right
        CHECK(world.Players().Get(player)->feel.roll > 0.0f);
        CHECK(PlayerCamera(world, player, settings, 1.0f).up.x > 0.0f); // Head tilts right

        Run(world, player, collision, {}, 2.0f); // Stop: straightens up again
        CHECK(Near(world.Players().Get(player)->feel.roll, 0.0f, 1e-3f));
    }

    TEST_CASE(CameraDipsOnLandingThenRecovers)
    {
        World world;
        CollisionWorld collision;
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, { 0.0f, 2.0f, 0.0f }, 0.0f);
        world.Players().Get(player)->grounded = false;

        // Fall and land, tracking the deepest dip below the eye.
        float deepest = 0.0f;
        for (int i = 0; i < 90; ++i)
        {
            UpdatePlayer(world, player, collision, {}, settings, Step);
            if (world.Players().Get(player)->grounded)
            {
                deepest = std::min(deepest, CameraOffset(world, player).y);
            }
        }
        CHECK(deepest < -0.03f);
        CHECK(deepest >= -settings.camera.maxLandingDip - 0.01f);

        Run(world, player, collision, {}, 2.0f);
        CHECK(Near(CameraOffset(world, player).y, 0.0f, 0.002f));
    }

    TEST_CASE(CameraEasesUpSteps)
    {
        World world;
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 0.15f, -3.0f }, { 4.0f, 0.3f, 4.0f }, 0.0f); // 30 cm platform from z = -1
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, {}, 0.0f);

        // Walk until the feet snap up onto the platform.
        int guard = 0;
        while (world.Transforms().Get(player)->position.y < 0.29f && guard++ < 300)
        {
            UpdatePlayer(world, player, collision, { 1.0f, 0.0f, false, false }, settings, Step);
        }
        CHECK(Near(world.Transforms().Get(player)->position.y, 0.3f));
        CHECK(CameraOffset(world, player).y < -0.2f); // The camera has not jumped up with the feet...

        Run(world, player, collision, {}, 1.0f);
        CHECK(Near(CameraOffset(world, player).y, 0.0f, 0.002f)); // ...it caught up smoothly
    }
}
