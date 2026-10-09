#include "TestFramework.h"

#include "world/EntityRegistry.h"

#include <unordered_set>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    TEST_CASE(RegistryCreatesUniqueValidIds)
    {
        EntityRegistry registry;
        std::unordered_set<EntityID> seen;

        for (int i = 0; i < 1000; ++i)
        {
            const EntityID entity = registry.Create();
            CHECK(entity != InvalidEntity);
            CHECK(seen.insert(entity).second);
        }

        CHECK(registry.Count() == 1000);
    }

    TEST_CASE(RegistryDestroyMarksEntityDead)
    {
        EntityRegistry registry;
        const EntityID entity = registry.Create();

        CHECK(registry.IsAlive(entity));
        CHECK(registry.Destroy(entity));
        CHECK(!registry.IsAlive(entity));
        CHECK(registry.Count() == 0);
    }

    TEST_CASE(RegistryRejectsDestroyingDeadOrUnknownEntities)
    {
        EntityRegistry registry;
        const EntityID entity = registry.Create();
        registry.Destroy(entity);

        CHECK(!registry.Destroy(entity));
        CHECK(!registry.Destroy(InvalidEntity));
        CHECK(!registry.Destroy(9999));
        CHECK(!registry.IsAlive(InvalidEntity));
    }

    TEST_CASE(RegistryNeverReusesDestroyedIds)
    {
        EntityRegistry registry;
        const EntityID first = registry.Create();
        registry.Destroy(first);

        const EntityID second = registry.Create();
        CHECK(second != first);
        CHECK(!registry.IsAlive(first));
    }
}
