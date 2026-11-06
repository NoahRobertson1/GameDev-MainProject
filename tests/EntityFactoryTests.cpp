#include "TestFramework.h"

#include "items/ItemLoader.h"
#include "world/EntityFactory.h"
#include "SampleRegion.h"
#include "world/RegionBuilder.h"
#include "world/World.h"

#include <optional>
#include <set>
#include <string>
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

    TEST_CASE(SampleRegionHasItemsLyingAboutAndASafeLocation)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        World world;
        BuildRegion(world, data.region, data.catalogue, data.terrain);
        LoadMessages messages;
        const std::optional<ItemDefinitions> items = LoadItemDefinitions(data.dataRoot, "items.json", messages);
        CHECK(items.has_value());

        // Every item lying about or in a container is one items.json knows, and can be taken.
        CHECK(world.ItemPickups().Size() >= 5);
        world.ItemPickups().ForEach([&](EntityID entity, const ItemPickup& pickup) {
            CHECK(items && items->Find(pickup.stack.item) != nullptr);
            CHECK(pickup.stack.quantity >= 1);
            const Interactable* interactable = world.Interactables().Get(entity);
            CHECK(interactable != nullptr && interactable->kind == InteractionKind::Pickup);
        });
        world.Containers().ForEach([&](EntityID, const Container& container) {
            CHECK(container.contents.size() >= 8); // Its slots, the empty ones too
            for (const ItemStack& stack : container.contents)
            {
                CHECK(stack.item == InvalidItem || (items && items->Find(stack.item) != nullptr));
            }
        });

        // One safe location: the cot in the hunter's hut, rested on to save.
        CHECK(world.SafeLocations().Size() == 1);
        world.SafeLocations().ForEach([&](EntityID entity, const SafeLocation& safe) {
            const Interactable* interactable = world.Interactables().Get(entity);
            CHECK(interactable != nullptr && interactable->kind == InteractionKind::Rest && world.Colliders().Has(entity));
            CHECK(world.StableIds().Has(entity) && world.StableIds().Get(entity)->id == "hunters_hut/cot" && safe.radius > 0.0f);
        });

        // What saves keep track of is named, each name once.
        std::set<std::string> names;
        world.StableIds().ForEach([&](EntityID, const StableId& name) { CHECK(names.insert(name.id).second); });
        world.Doors().ForEach([&](EntityID entity, const Door&) { CHECK(world.StableIds().Has(entity)); });
        world.Containers().ForEach([&](EntityID entity, const Container&) { CHECK(world.StableIds().Has(entity)); });
        world.Characters().ForEach([&](EntityID entity, const CharacterBody&) { CHECK(world.StableIds().Has(entity)); });
        CHECK(names.contains("farmhouse/container1") && names.contains("forest_camp/character2"));
    }
}
