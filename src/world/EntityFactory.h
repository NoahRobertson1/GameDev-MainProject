#pragma once

#include "world/Components.h"
#include "world/Entity.h"

#include <raylib.h>

namespace game
{
    class World;

    // Each function assembles one kind of entity from components. An entity
    // is only an ID; all of its data lives in the World's component stores.
    //
    // These are not placed in the sample region yet. Gameplay that uses them
    // (looting, saving) arrives in Milestone 6.

    // Items lying in the world, e.g. a box of ammunition on a table.
    // Requires a valid item and a positive quantity.
    EntityID CreateItemPickup(World& world, Vector3 position, ItemStack stack);

    // A designated save point. Requires a positive radius.
    EntityID CreateSafeLocation(World& world, Vector3 position, float radius);

    // The first-person player, feet at `feet`, facing `yaw` (0 = along -Z).
    EntityID CreatePlayer(World& world, Vector3 feet, float yaw);

    // A training dummy standing at `base`, its front facing +Z turned by
    // `yaw`: a straw-sack body and head on a wooden post, about as tall as a
    // person. Returns the entity holding its Health and PracticeTarget; the
    // body, head and post are entities of their own (see PracticeTarget).
    EntityID CreatePracticeTarget(World& world, Vector3 base, float yaw, const PracticeTargetDefinition& definition);
}
