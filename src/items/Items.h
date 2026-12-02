#pragma once

#include "data/ItemData.h"
#include "world/Components.h"
#include "world/Entity.h"

#include <raylib.h>

#include <span>
#include <string>
#include <vector>

namespace game
{
    class HitMeshLibrary;
    class World;

    // How an item stack is named to the player: "Bandage", "Bandage (2)"
    // ("Unknown item" for one not in the definitions).
    std::string StackName(const ItemDefinitions& items, ItemStack stack);

    // A list of stacks for a message: "7.92x57 mm rounds (10), Bandage (2)".
    std::string StacksText(const ItemDefinitions& items, const std::vector<ItemStack>& stacks);

    // Measures each item's model (its bounds, from `models`), once they are loaded.
    void MeasureItems(ItemDefinitions& items, HitMeshLibrary& models);

    // Gives each weapon item the firearm (from weapons.json) whose "item" it
    // is. Returns the keys of weapons left without one.
    std::vector<std::string> LinkWeapons(ItemDefinitions& items, std::span<const FirearmDefinition> firearms);

    // The same for all of weapons.json: its rifle, pistol and knife, and its
    // attachments, each given to the attachment item it names. Returns the
    // keys of weapon and attachment items left without one.
    std::vector<std::string> LinkCombat(ItemDefinitions& items, const CombatDefinitions& combat);

    // Makes ready the items lying about that are not yet (call after
    // building the region, and whenever something may have been dropped):
    // each is drawn with its model (and its parts), at its size, and aimed at
    // as a sphere round that model. Items not in the definitions, lying
    // about or in containers, are removed and returned so they can be reported.
    std::vector<ItemID> PrepareItems(World& world, const ItemDefinitions& items);

    // Lays something down at `position`, turned by `rotation` (as Transform);
    // a weapon with `loadedRounds` in it (or as its stack says, if more).
    // Drawn from the next PrepareItems.
    EntityID DropItem(World& world, Vector3 position, Vector3 rotation, ItemStack stack, int loadedRounds = 0);

    // `holder` lays the weapon in their hands down on the ground at
    // `position`, on its side and pointing along `yaw`, with its rounds
    // still in it: their Firearm goes, and so does their inventory's weapon.
    // Returns what now lies there (InvalidEntity: they held nothing).
    EntityID LayDownWeapon(World& world, EntityID holder, Vector3 position, float yaw);

    // Takes something lying about out of the world (with its parts).
    void RemovePickup(World& world, EntityID pickup);
}
