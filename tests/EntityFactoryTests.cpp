#include "TestFramework.h"

#include "world/EntityFactory.h"
#include "SampleRegion.h"
#include "world/RegionBuilder.h"
#include "world/World.h"

#include <stdexcept>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        template <typename Function>
        bool Throws(Function&& function)
        {
            try
            {
                function();
            }
            catch (const std::invalid_argument&)
            {
                return true;
            }
            return false;
        }
    }

    TEST_CASE(ItemPickupHasExpectedData)
    {
        World world;
        const EntityID pickup = CreateItemPickup(world, { 1.0f, 0.0f, 2.0f }, ItemStack{ 7, 30 });

        CHECK(world.IsAlive(pickup));
        const Transform* transform = world.Transforms().Get(pickup);
        CHECK(transform != nullptr && transform->position.x == 1.0f && transform->position.z == 2.0f);

        const ItemPickup* data = world.ItemPickups().Get(pickup);
        CHECK(data != nullptr && data->stack.item == 7 && data->stack.quantity == 30);
        CHECK(!world.SafeLocations().Has(pickup));
    }

    TEST_CASE(ItemPickupRejectsInvalidStacks)
    {
        World world;
        CHECK(Throws([&] { CreateItemPickup(world, {}, ItemStack{ InvalidItem, 1 }); }));
        CHECK(Throws([&] { CreateItemPickup(world, {}, ItemStack{ 7, 0 }); }));
        CHECK(world.EntityCount() == 0);
    }

    TEST_CASE(SafeLocationHasExpectedData)
    {
        World world;
        const EntityID safe = CreateSafeLocation(world, { 0.0f, 0.0f, -5.0f }, 4.0f);

        CHECK(world.IsAlive(safe));
        CHECK(world.Transforms().Has(safe));
        const SafeLocation* data = world.SafeLocations().Get(safe);
        CHECK(data != nullptr && data->radius == 4.0f);
        CHECK(!world.ItemPickups().Has(safe));
    }

    TEST_CASE(SafeLocationRejectsNonPositiveRadius)
    {
        World world;
        CHECK(Throws([&] { CreateSafeLocation(world, {}, 0.0f); }));
        CHECK(Throws([&] { CreateSafeLocation(world, {}, -1.0f); }));
        CHECK(world.EntityCount() == 0);
    }

    TEST_CASE(DestroyingFactoryEntitiesRemovesTheirData)
    {
        World world;
        const EntityID pickup = CreateItemPickup(world, {}, ItemStack{ 3, 2 });
        const EntityID safe = CreateSafeLocation(world, {}, 3.0f);

        world.DestroyEntity(pickup);
        world.DestroyEntity(safe);

        CHECK(world.ItemPickups().Size() == 0);
        CHECK(world.SafeLocations().Size() == 0);
        CHECK(world.Transforms().Size() == 0);
    }

    TEST_CASE(SampleRegionDoesNotUseNewEntitiesYet)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        World world;
        BuildRegion(world, data.region, data.catalogue, data.terrain);

        CHECK(world.ItemPickups().Size() == 0);
        CHECK(world.SafeLocations().Size() == 0);
    }
}
