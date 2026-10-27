#include "TestFramework.h"

#include "player/PlayerController.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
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

        // Runs the player for `seconds` with a fixed command.
        void Run(World& world, EntityID player, const CollisionWorld& collision, const PlayerCommand& command,
                 float seconds, const PlayerSettings& settings = {})
        {
            const int steps = static_cast<int>(std::lround(seconds / Step));
            for (int i = 0; i < steps; ++i)
            {
                UpdatePlayer(world, player, collision, command, settings, Step);
            }
        }

        float HorizontalSpeed(const World& world, EntityID player)
        {
            const Vector3 v = world.Players().Get(player)->velocity;
            return std::sqrt(v.x * v.x + v.z * v.z);
        }

        Vector3 Feet(const World& world, EntityID player)
        {
            return world.Transforms().Get(player)->position;
        }
    }

    TEST_CASE(PlayerLooksAlongNegativeZAtZeroYaw)
    {
        PlayerController controller;
        const Vector3 look = LookDirection(controller);
        CHECK(Near(look.x, 0.0f) && Near(look.y, 0.0f) && Near(look.z, -1.0f));

        const Vector3 right = RightFromYaw(0.0f);
        CHECK(Near(right.x, 1.0f) && Near(right.z, 0.0f));
    }

    TEST_CASE(PlayerLookTurnsAndClampsPitch)
    {
        const PlayerSettings settings;
        PlayerController controller;

        ApplyLook(controller, { 100.0f, 0.0f }, settings); // Mouse right turns right (towards +X)
        CHECK(LookDirection(controller).x > 0.0f);

        ApplyLook(controller, { 0.0f, -100000.0f }, settings); // Far up
        CHECK(Near(controller.pitch, settings.maxPitch));
        ApplyLook(controller, { 0.0f, 100000.0f }, settings); // Far down
        CHECK(Near(controller.pitch, -settings.maxPitchDown)); // Not as far down as up
    }

    TEST_CASE(PlayerWalksAtWalkingSpeed)
    {
        World world;
        CollisionWorld collision;
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);

        Run(world, player, collision, { 1.0f, 0.0f, false, false }, 2.0f);
        CHECK(Near(HorizontalSpeed(world, player), settings.walkSpeed, 0.05f));
        CHECK(Feet(world, player).z < -settings.walkSpeed * 1.5f); // Moved forward (-Z)
        CHECK(Near(Feet(world, player).x, 0.0f));
        CHECK(Near(Feet(world, player).y, 0.0f));
    }

    TEST_CASE(PlayerRunsOnlyForwards)
    {
        World world;
        CollisionWorld collision;
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);

        Run(world, player, collision, { 1.0f, 0.0f, true, false }, 2.0f);
        CHECK(Near(HorizontalSpeed(world, player), settings.runSpeed, 0.05f));

        Run(world, player, collision, { -1.0f, 0.0f, true, false }, 3.0f);
        CHECK(Near(HorizontalSpeed(world, player), settings.walkSpeed * settings.backwardSpeedScale, 0.05f));
    }

    TEST_CASE(PlayerDiagonalIsNotFaster)
    {
        World world;
        CollisionWorld collision;
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);

        Run(world, player, collision, { 1.0f, 1.0f, false, false }, 2.0f);
        CHECK(Near(HorizontalSpeed(world, player), settings.walkSpeed, 0.05f));
    }

    TEST_CASE(PlayerSlowsToAStop)
    {
        World world;
        CollisionWorld collision;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);

        Run(world, player, collision, { 1.0f, 0.0f, false, false }, 1.0f);
        Run(world, player, collision, {}, 1.5f);
        CHECK(HorizontalSpeed(world, player) < 0.01f);
    }

    TEST_CASE(PlayerIsStoppedByWall)
    {
        World world;
        CollisionWorld collision;
        const PlayerSettings settings;
        collision.AddBox(1, { 0.0f, 1.5f, -3.0f }, { 10.0f, 3.0f, 1.0f }, 0.0f); // Wall face at z = -2.5
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);

        Run(world, player, collision, { 1.0f, 0.0f, true, false }, 3.0f);
        CHECK(Near(Feet(world, player).z, -2.5f + settings.radius, 0.01f));
        CHECK(HorizontalSpeed(world, player) < 0.05f);
    }

    TEST_CASE(PlayerSlidesAlongWall)
    {
        World world;
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 1.5f, -3.0f }, { 40.0f, 3.0f, 1.0f }, 0.0f);
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, -2.0f }, 0.0f);

        // Pushing forward-right into the wall keeps moving right along it.
        Run(world, player, collision, { 1.0f, 1.0f, false, false }, 2.0f);
        CHECK(Feet(world, player).x > 2.0f);
        CHECK(Feet(world, player).z > -2.5f);
    }

    TEST_CASE(PlayerStepsOntoLowPlatform)
    {
        World world;
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 0.15f, -4.0f }, { 4.0f, 0.3f, 4.0f }, 0.0f); // 30 cm high, starts at z = -2
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);

        Run(world, player, collision, { 1.0f, 0.0f, false, false }, 2.0f);
        CHECK(Feet(world, player).z < -3.0f);
        CHECK(Near(Feet(world, player).y, 0.3f));
    }

    TEST_CASE(PlayerCannotWalkOverCrate)
    {
        World world;
        CollisionWorld collision;
        const PlayerSettings settings;
        collision.AddBox(1, { 0.0f, 0.5f, -3.0f }, { 4.0f, 1.0f, 1.0f }, 0.0f); // 1 m crate
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);

        Run(world, player, collision, { 1.0f, 0.0f, false, false }, 3.0f);
        CHECK(Near(Feet(world, player).y, 0.0f));
        CHECK(Near(Feet(world, player).z, -2.5f + settings.radius, 0.01f));
    }

    TEST_CASE(PlayerFallsToTheGround)
    {
        World world;
        CollisionWorld collision;
        const EntityID player = CreatePlayer(world, { 0.0f, 3.0f, 0.0f }, 0.0f);
        world.Players().Get(player)->grounded = false;

        Run(world, player, collision, {}, 0.25f);
        CHECK(Feet(world, player).y > 0.0f && Feet(world, player).y < 3.0f); // Still falling
        CHECK(!world.Players().Get(player)->grounded);

        Run(world, player, collision, {}, 1.0f);
        CHECK(Near(Feet(world, player).y, 0.0f));
        CHECK(world.Players().Get(player)->grounded);
    }

    TEST_CASE(PlayerCrouchIsLowerAndSlower)
    {
        World world;
        CollisionWorld collision;
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);

        Run(world, player, collision, { 1.0f, 0.0f, true, true }, 2.0f); // Running is ignored while crouched
        const PlayerController& controller = *world.Players().Get(player);
        CHECK(Near(controller.crouchBlend, 1.0f));
        CHECK(Near(CurrentHeight(controller, settings), settings.crouchingHeight));
        CHECK(Near(HorizontalSpeed(world, player), settings.crouchSpeed, 0.05f));
        CHECK(Near(EyePosition(world, player, settings).y, settings.crouchingEyeHeight));
    }

    TEST_CASE(PlayerStaysCrouchedUnderLowCeiling)
    {
        World world;
        CollisionWorld collision;
        // A low beam over the area in front of the player, from 1.4 m to 1.6 m.
        collision.AddBox(1, { 0.0f, 1.5f, -4.0f }, { 4.0f, 0.2f, 4.0f }, 0.0f);
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);

        // A standing player cannot walk under it...
        Run(world, player, collision, { 1.0f, 0.0f, false, false }, 2.0f);
        CHECK(Feet(world, player).z > -2.0f);

        // ...a crouching one can, and cannot stand up again until clear of it.
        Run(world, player, collision, { 1.0f, 0.0f, false, true }, 2.0f);
        CHECK(Feet(world, player).z < -3.0f);
        Run(world, player, collision, {}, 1.0f); // Let go of crouch underneath
        CHECK(Near(world.Players().Get(player)->crouchBlend, 1.0f));

        Run(world, player, collision, { 1.0f, 0.0f, false, false }, 4.0f); // Walk out the far side
        CHECK(Feet(world, player).z < -6.5f);
        CHECK(Near(world.Players().Get(player)->crouchBlend, 0.0f));
    }

    TEST_CASE(PlayerEyeInterpolatesBetweenSteps)
    {
        World world;
        CollisionWorld collision;
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        Run(world, player, collision, { 1.0f, 0.0f, false, false }, 1.0f);

        const PlayerController& controller = *world.Players().Get(player);
        const float previousZ = controller.previousPosition.z;
        const float currentZ = Feet(world, player).z;
        CHECK(previousZ != currentZ);
        CHECK(Near(EyePosition(world, player, settings, 0.0f).z, previousZ));
        CHECK(Near(EyePosition(world, player, settings, 1.0f).z, currentZ));
        CHECK(Near(EyePosition(world, player, settings, 0.5f).z, (previousZ + currentZ) * 0.5f));
    }
}
