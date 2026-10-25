#include "TestFramework.h"

#include "player/PlayerController.h"
#include "player/PlayerSounds.h"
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
    }

    TEST_CASE(PlayerSurfaceIsTheFloorOrTheGround)
    {
        World world;
        const EntityID porch = world.CreateEntity();
        world.Transforms().Set(porch, Transform{ { 5.0f, 0.25f, 0.0f } });
        world.Colliders().Set(porch, Collider{ ColliderShape::Box, { 4.0f, 0.5f, 4.0f }, {}, SurfaceMaterial::Wood });

        CollisionWorld collision;
        collision.SetGroundMaterial([](float, float) { return SurfaceMaterial::Grass; });
        collision.Rebuild(world);

        CHECK(SurfaceUnder(collision, { 0.0f, 0.0f, 0.0f }) == SurfaceMaterial::Grass);
        CHECK(SurfaceUnder(collision, { 5.0f, 0.5f, 0.0f }) == SurfaceMaterial::Wood);
    }

    TEST_CASE(PlayerFootstepsGetLouderWithSpeed)
    {
        const PlayerSettings settings;
        CHECK(FootstepVolume(settings.crouchSpeed, settings) < FootstepVolume(settings.walkSpeed, settings));
        CHECK(FootstepVolume(settings.walkSpeed, settings) < FootstepVolume(settings.runSpeed, settings));
        CHECK(FootstepNoiseRadius(settings.crouchSpeed, settings) < 4.0f);  // Sneaking is nearly silent...
        CHECK(FootstepNoiseRadius(settings.runSpeed, settings) > 20.0f);    // ...running is not
    }

    TEST_CASE(PlayerWalkingMakesFootstepsOnTheSurfaceUnderfoot)
    {
        World world;
        CollisionWorld collision;
        collision.SetGroundMaterial([](float, float) { return SurfaceMaterial::Forest; });
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        PlayerSoundState state;

        PlayerCommand walk;
        walk.forward = 1.0f;
        for (int i = 0; i < 180; ++i) // Three seconds
        {
            UpdatePlayer(world, player, collision, walk, settings, Step);
            EmitPlayerSounds(world, player, collision, settings, state);
        }
        const std::uint32_t steps = world.Players().Get(player)->footsteps;
        CHECK(steps >= 4);
        CHECK(world.PendingSoundCues().size() == steps);
        for (const SoundCue& cue : world.PendingSoundCues())
        {
            CHECK(cue.sound == SoundIdFromName("footstep_forest"));
            CHECK(cue.attached);
        }
        CHECK(!world.Noises().empty() && world.Noises().back().kind == NoiseKind::Footstep);
    }

    TEST_CASE(PlayerLandingIsHeard)
    {
        World world;
        CollisionWorld collision;
        const PlayerSettings settings;
        const EntityID player = CreatePlayer(world, { 0.0f, 3.0f, 0.0f }, 0.0f);
        world.Players().Get(player)->grounded = false;
        PlayerSoundState state;
        for (int i = 0; i < 60; ++i) // Falls 3 m and lands
        {
            UpdatePlayer(world, player, collision, PlayerCommand{}, settings, Step);
            EmitPlayerSounds(world, player, collision, settings, state);
        }
        CHECK(world.Players().Get(player)->grounded);
        CHECK(world.PendingSoundCues().size() == 1);
        CHECK(world.PendingSoundCues().front().volume > FootstepVolume(settings.runSpeed, settings) * 0.79f);
    }
}
