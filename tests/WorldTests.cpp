#include "TestFramework.h"

#include "player/PlayerController.h"
#include "world/CollisionWorld.h"
#include "SampleRegion.h"
#include "world/RegionBuilder.h"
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

    TEST_CASE(SampleRegionBuildsConsistentWorld)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        World world;
        const RegionBuildStats stats = BuildRegion(world, data.region, data.catalogue, data.terrain);

        CHECK(world.EntityCount() > 0);
        CHECK(stats.locationObjects > 0);
        CHECK(stats.scatteredObjects > 1000); // A real forest
        CHECK(world.ModelRenderables().Size() >= stats.scatteredObjects);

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
            CHECK(world.Colliders().Has(entity) || world.ItemPickups().Has(entity)); // Items are aimed at without one
            CHECK(world.Doors().Has(entity) || world.Containers().Has(entity) || world.ItemPickups().Has(entity) ||
                  world.SafeLocations().Has(entity));
        }
        CHECK(world.Doors().Size() >= 1);
        CHECK(world.Containers().Size() >= 1);
        for (const EntityID entity : world.Containers().Entities())
        {
            CHECK(world.Transforms().Has(world.Containers().Get(entity)->lid));
        }
        // Doors swing, so collision refreshes them every step.
        for (const EntityID entity : world.Doors().Entities())
        {
            CHECK(world.Colliders().Get(entity)->movable);
        }
    }

    TEST_CASE(SampleRegionPlayerSpawnsInFreeSpaceOnTheGround)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        World world;
        BuildRegion(world, data.region, data.catalogue, data.terrain);

        CHECK(world.Players().Size() == 1);
        const EntityID player = world.FindPlayer();
        CHECK(player != InvalidEntity);

        CollisionWorld collision;
        collision.SetGround([&](float x, float z) { return data.terrain.Height(x, z); });
        collision.Rebuild(world);
        const PlayerSettings settings;
        const Vector3 feet = world.Transforms().Get(player)->position;
        CHECK(NearlyEqual(feet.y, data.terrain.Height(feet.x, feet.z), 1e-3f));
        CHECK(!collision.OverlapsCharacter(feet, settings.radius, settings.standingHeight, settings.stepHeight));
    }

    TEST_CASE(WorldForgetsOldNoises)
    {
        World world;
        world.EmitNoise(NoiseKind::Gunshot, { 1.0f, 2.0f, 3.0f }, 700.0f);
        world.Update(1.0f);
        world.EmitNoise(NoiseKind::Footstep, { 0.0f, 0.0f, 0.0f }, 8.0f);
        CHECK(world.Noises().size() == 2);
        world.Update(2.5f); // The gunshot is now 3.5 s old, the footstep 2.5 s
        CHECK(world.Noises().size() == 1);
        CHECK(world.Noises().front().kind == NoiseKind::Footstep);
    }

    TEST_CASE(WorldHandsOverQueuedSoundsAndImpactsOnce)
    {
        World world;
        world.EmitSound("rifle_shot", { 0.0f, 1.6f, 0.0f }, 1.0f, true);
        world.EmitImpact(ImpactEvent{});
        const std::vector<SoundCue> cues = world.TakeSoundCues();
        CHECK(cues.size() == 1 && cues.front().sound == SoundIdFromName("rifle_shot") && cues.front().attached);
        CHECK(world.TakeSoundCues().empty());
        CHECK(world.TakeImpacts().size() == 1);
        CHECK(world.TakeImpacts().empty());
    }

    TEST_CASE(SampleRegionHasAPracticeRange)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        World world;
        BuildRegion(world, data.region, data.catalogue, data.terrain, PracticeTargetDefinition{});
        CHECK(world.PracticeTargets().Size() == 3);
        world.PracticeTargets().ForEach([&](EntityID, const PracticeTarget& target) {
            // Standing on the terrain where it is, not at the location's ground height.
            CHECK(std::abs(target.base.y - data.terrain.Height(target.base.x, target.base.z)) < 1e-3f);
        });
    }

    TEST_CASE(SampleRegionIsLitByLamps)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        // Dusk: next to no sun, so the lamps are what there is to see by.
        CHECK(data.region.lighting.sunIntensity < 1.0f);
        const std::vector<LightSource> lights = RegionLights(data.region, data.terrain);
        CHECK(lights.size() >= 20);
        int street = 0;
        int spots = 0;
        int fires = 0;
        for (const LightSource& light : lights)
        {
            // Each is above the ground it stands on (a campfire only just), reaches somewhere, and a spotlight points somewhere.
            const float above = light.position.y - data.terrain.Height(light.position.x, light.position.z);
            CHECK(above > 0.0f && above < 8.0f && light.range > 2.0f && light.intensity > 0.0f);
            CHECK(std::abs(std::sqrt(light.direction.x * light.direction.x + light.direction.y * light.direction.y +
                                     light.direction.z * light.direction.z) - 1.0f) < 1e-3f);
            street += above > 5.5f && light.spot && light.direction.y < -0.9f ? 1 : 0;
            spots += light.spot ? 1 : 0;
            // Only fires waver: the lamps are steady.
            CHECK((light.flicker > 0.0f) == (light.fire > 0.0f));
            fires += light.fire > 0.0f ? 1 : 0;
        }
        CHECK(street >= 8 && spots > street && fires == 3);
        // Nothing is built of a light: the renderer has them.
        World world;
        const std::size_t before = world.Transforms().Size();
        BuildRegion(world, data.region, data.catalogue, data.terrain, PracticeTargetDefinition{});
        CHECK(world.Transforms().Size() > before);
    }
}
