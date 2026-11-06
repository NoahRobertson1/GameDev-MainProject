#pragma once

#include "data/HealthData.h"
#include "data/ItemData.h"
#include "world/Components.h"
#include "world/Entity.h"

#include <optional>
#include <string>

namespace game
{
    class World;

    // Medical supplies, food and drink are used; nothing else is.
    bool IsUsable(const ItemDefinition& item);

    // Medical supplies: whether the item would do anything for the part
    // (stop its bleeding, set its bone, heal it)...
    bool Treats(const BodyHealth& health, const ItemDefinition& item, BodyPart part);
    // ...and, put on wherever it is needed, where: a heavy bleed first, then
    // a light one, then a break, then the most hurt (none: nowhere).
    std::optional<BodyPart> PartToTreat(const BodyHealth& health, const ItemDefinition& item);

    // Why `user` can't use the item now, on `part` if one is given (empty:
    // they can). For the player to read: "Nothing is bleeding."
    std::string WhyNotUse(const World& world, EntityID user, const ItemDefinition& item, std::optional<BodyPart> part);

    // `user` starts using what is in one of their inventory slots, on `part`
    // if given: it takes the item's useTime (longer with injured arms), the
    // hands busy. Returns why not (as WhyNotUse), or empty once started.
    std::string StartUsing(World& world, EntityID user, const ItemDefinitions& items, int slot, std::optional<BodyPart> part = {});

    // Stops part way (nothing is used up).
    void StopUsing(World& world, EntityID user);

    struct ItemUseStep
    {
        ItemID finished = InvalidItem; // Used up this step (its effect given)
        bool stopped = false;          // Stopped instead: it was no longer carried, or the user died
    };

    // One simulation step of using something. When the time is up one of the
    // item is taken from the inventory and does what it does.
    ItemUseStep UpdateItemUse(World& world, EntityID user, const ItemDefinitions& items, float deltaSeconds);

    // How far along using something is (0..1; none: nothing is being used).
    std::optional<float> UseProgress(const World& world, EntityID user);

    // What the item does. Medical supplies stop bleeding and set bones (one
    // part; supplies that also heal, everywhere), and heal, spread over the
    // hurt parts (`part` first); food and drink give energy and water.
    void ApplyItem(BodyHealth* health, Needs* needs, const ItemDefinition& item, std::optional<BodyPart> part);
}
