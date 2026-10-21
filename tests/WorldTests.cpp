#include "TestFramework.h"

#include "player/PlayerController.h"
#include "world/CollisionWorld.h"
#include "world/TestScene.h"
#include "world/World.h"

#include <cmath>
#include <numbers>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        bool NearlyEqual(float a, float b, float tolerance = 1e-4f)
        {
            return std::abs(a - b) <= tolerance;
        }
    }

    TEST_CASE(WorldDestroyRemovesAllComponents)
    {
        World world;
        const EntityID entity = world.CreateEntity();
        world.Transforms().Set(entity, Transform{});
        world.Renderables().Set(entity, ShapeRenderable{});
        world.Spins().Set(entity, Spin{});

        CHECK(world.DestroyEntity(entity));
        CHECK(!world.IsAlive(entity));
        CHECK(world.Transforms().Get(entity) == nullptr);
        CHECK(world.Renderables().Get(entity) == nullptr);
        CHECK(world.Spins().Get(entity) == nullptr);
        CHECK(world.EntityCount() == 0);
    }

    TEST_CASE(WorldDestroyLeavesOtherEntitiesIntact)
    {
        World world;
        const EntityID doomed = world.CreateEntity();
        const EntityID survivor = world.CreateEntity();
        world.Transforms().Set(doomed, Transform{ { 1.0f, 0.0f, 0.0f } });
        world.Transforms().Set(survivor, Transform{ { 2.0f, 0.0f, 0.0f } });

        world.DestroyEntity(doomed);

        CHECK(world.IsAlive(survivor));
        const Transform* transform = world.Transforms().Get(survivor);
        CHECK(transform != nullptr && transform->position.x == 2.0f);
    }

    TEST_CASE(WorldDestroyTwiceFails)
    {
        World world;
        const EntityID entity = world.CreateEntity();
        CHECK(world.DestroyEntity(entity));
        CHECK(!world.DestroyEntity(entity));
    }

    TEST_CASE(WorldUpdateAppliesSpin)
    {
        World world;
        const EntityID entity = world.CreateEntity();
        world.Transforms().Set(entity, Transform{});
        world.Spins().Set(entity, Spin{ { 0.0f, 1.0f, 0.0f } });

        for (int tick = 0; tick < 60; ++tick)
        {
            world.Update(1.0f / 60.0f);
        }

        CHECK(NearlyEqual(world.Transforms().Get(entity)->rotation.y, 1.0f));
        CHECK(NearlyEqual(static_cast<float>(world.GetSimulationTime()), 1.0f));
    }

    TEST_CASE(WorldSpinAnglesStayWrapped)
    {
        World world;
        const EntityID entity = world.CreateEntity();
        world.Transforms().Set(entity, Transform{});
        world.Spins().Set(entity, Spin{ { 10.0f, 10.0f, 10.0f } });

        for (int tick = 0; tick < 600; ++tick)
        {
            world.Update(1.0f / 60.0f);
        }

        const Vector3 rotation = world.Transforms().Get(entity)->rotation;
        constexpr float Pi = std::numbers::pi_v<float>;
        CHECK(std::abs(rotation.x) <= Pi + 1e-4f);
        CHECK(std::abs(rotation.y) <= Pi + 1e-4f);
        CHECK(std::abs(rotation.z) <= Pi + 1e-4f);
    }

    TEST_CASE(WorldSpinWithoutTransformIsIgnored)
    {
        World world;
        const EntityID entity = world.CreateEntity();
        world.Spins().Set(entity, Spin{ { 1.0f, 1.0f, 1.0f } });

        world.Update(1.0f / 60.0f);

        CHECK(world.Transforms().Get(entity) == nullptr);
    }

    TEST_CASE(TestSceneBuildsConsistentWorld)
    {
        World world;
        BuildTestScene(world);

        CHECK(world.EntityCount() > 0);
        CHECK(world.Spins().Size() >= 1);

        // 200 trees plus the ground are models.
        CHECK(world.ModelRenderables().Size() == 201);

        // Every renderable must belong to a living entity and have a transform.
        for (const EntityID entity : world.Renderables().Entities())
        {
            CHECK(world.IsAlive(entity));
            CHECK(world.Transforms().Has(entity));
        }
        for (const EntityID entity : world.ModelRenderables().Entities())
        {
            CHECK(world.IsAlive(entity));
            CHECK(world.Transforms().Has(entity));
            CHECK(!world.Renderables().Has(entity));
        }

        // Everything solid or usable is positioned, and usable things can be hit by the look ray.
        for (const EntityID entity : world.Colliders().Entities())
        {
            CHECK(world.Transforms().Has(entity));
        }
        for (const EntityID entity : world.Interactables().Entities())
        {
            CHECK(world.Colliders().Has(entity));
            CHECK(world.Doors().Has(entity) || world.Containers().Has(entity));
        }
        CHECK(world.Doors().Size() >= 1);
        CHECK(world.Containers().Size() >= 1);
        for (const EntityID entity : world.Containers().Entities())
        {
            CHECK(world.Transforms().Has(world.Containers().Get(entity)->lid));
        }
    }

    TEST_CASE(TestScenePlayerSpawnsInFreeSpace)
    {
        World world;
        BuildTestScene(world);

        CHECK(world.Players().Size() == 1);
        const EntityID player = world.FindPlayer();
        CHECK(player != InvalidEntity);

        CollisionWorld collision;
        collision.Rebuild(world);
        const PlayerSettings settings;
        const Vector3 feet = world.Transforms().Get(player)->position;
        CHECK(!collision.OverlapsCharacter(feet, settings.radius, settings.standingHeight, settings.stepHeight));
    }
}
