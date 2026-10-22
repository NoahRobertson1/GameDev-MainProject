#include "TestFramework.h"

#include "render/Lod.h"
#include "world/Components.h"

#include <array>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    TEST_CASE(LodPicksLevelByDistance)
    {
        const std::array<float, 2> switches{ 40.0f, 100.0f };

        CHECK(SelectLod(0.0f, switches) == 0);
        CHECK(SelectLod(39.9f, switches) == 0);
        CHECK(SelectLod(40.0f, switches) == 1);
        CHECK(SelectLod(99.0f, switches) == 1);
        CHECK(SelectLod(100.0f, switches) == 2);
        CHECK(SelectLod(5000.0f, switches) == 2);
    }

    TEST_CASE(LodSingleLevelModelAlwaysUsesLevelZero)
    {
        CHECK(SelectLod(0.0f, {}) == 0);
        CHECK(SelectLod(1000.0f, {}) == 0);
        CHECK(SelectLod(1000.0f, {}, LodMode::ForceLowest) == 0);
    }

    TEST_CASE(LodForcedModesIgnoreDistance)
    {
        const std::array<float, 1> switches{ 40.0f };

        CHECK(SelectLod(500.0f, switches, LodMode::ForceHighest) == 0);
        CHECK(SelectLod(1.0f, switches, LodMode::ForceLowest) == 1);
    }

    TEST_CASE(LodModeCyclesThroughAllModes)
    {
        CHECK(NextLodMode(LodMode::Auto) == LodMode::ForceHighest);
        CHECK(NextLodMode(LodMode::ForceHighest) == LodMode::ForceLowest);
        CHECK(NextLodMode(LodMode::ForceLowest) == LodMode::Auto);
    }

    TEST_CASE(ModelIdsAreStableAndDistinct)
    {
        // Model IDs can be worked out at compile time, so they are checked at compile time.
        static_assert(ModelIdFromName("fir_tree_01_a") == ModelIdFromName("fir_tree_01_a"));
        static_assert(ModelIdFromName("fir_tree_01_a") != ModelIdFromName("fir_tree_01_b"));
        static_assert(ModelIdFromName("fir_tree_01_b") != ModelIdFromName("fir_tree_01_c"));
        CHECK(ModelIdFromName("") == 2166136261u); // FNV-1a offset basis
    }
}
