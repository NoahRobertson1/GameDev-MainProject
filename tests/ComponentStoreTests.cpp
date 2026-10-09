#include "TestFramework.h"

#include "world/ComponentStore.h"

#include <map>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    TEST_CASE(StoreSetAndGet)
    {
        ComponentStore<int> store;
        store.Set(1, 10);
        store.Set(2, 20);

        CHECK(store.Size() == 2);
        CHECK(store.Has(1));
        CHECK(store.Get(1) != nullptr && *store.Get(1) == 10);
        CHECK(store.Get(2) != nullptr && *store.Get(2) == 20);
        CHECK(store.Get(3) == nullptr);
        CHECK(!store.Has(3));
    }

    TEST_CASE(StoreSetReplacesExistingComponent)
    {
        ComponentStore<int> store;
        store.Set(1, 10);
        store.Set(1, 11);

        CHECK(store.Size() == 1);
        CHECK(*store.Get(1) == 11);
    }

    TEST_CASE(StoreRemoveKeepsOtherComponentsCorrect)
    {
        ComponentStore<int> store;
        store.Set(1, 10);
        store.Set(2, 20);
        store.Set(3, 30);
        store.Set(4, 40);

        // Removing from the middle moves the last component into the gap.
        CHECK(store.Remove(2));
        CHECK(store.Size() == 3);
        CHECK(!store.Has(2));
        CHECK(*store.Get(1) == 10);
        CHECK(*store.Get(3) == 30);
        CHECK(*store.Get(4) == 40);

        // Removing the last element.
        CHECK(store.Remove(4));
        CHECK(*store.Get(1) == 10);
        CHECK(*store.Get(3) == 30);

        // The moved entry can still be removed and re-added.
        CHECK(store.Remove(3));
        store.Set(3, 33);
        CHECK(*store.Get(3) == 33);
        CHECK(store.Size() == 2);
    }

    TEST_CASE(StoreRemoveMissingReturnsFalse)
    {
        ComponentStore<int> store;
        CHECK(!store.Remove(1));

        store.Set(1, 10);
        CHECK(store.Remove(1));
        CHECK(!store.Remove(1));
        CHECK(store.Size() == 0);
    }

    TEST_CASE(StoreForEachVisitsEveryComponentOnce)
    {
        ComponentStore<int> store;
        store.Set(1, 10);
        store.Set(2, 20);
        store.Set(3, 30);
        store.Remove(1);

        std::map<EntityID, int> visited;
        store.ForEach([&](EntityID entity, int& value) {
            ++visited[entity];
            value += 1;
        });

        CHECK(visited.size() == 2);
        CHECK(visited[2] == 1);
        CHECK(visited[3] == 1);
        CHECK(*store.Get(2) == 21);
        CHECK(*store.Get(3) == 31);
    }

    TEST_CASE(StoreEntitiesMatchesStoredComponents)
    {
        ComponentStore<int> store;
        store.Set(5, 50);
        store.Set(6, 60);

        CHECK(store.Entities().size() == 2);
        for (const EntityID entity : store.Entities())
        {
            CHECK(store.Has(entity));
        }
    }
}
