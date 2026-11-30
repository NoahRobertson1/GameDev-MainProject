#pragma once

#include "data/ItemData.h"
#include "world/Components.h"
#include "world/Entity.h"

#include <raylib.h>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace game
{
    class World;

    // The player's inventory as they start: empty slots, filled with the
    // starting kit, and the starting weapon in their hands (see
    // ItemDefinitions::inventory).
    Inventory MakeStartingInventory(const ItemDefinitions& items);

    // What someone else carries: `slots` slots holding `rounds` rounds for
    // `weapon` (in their hands) and each of `carried` by chance (drawn from
    // `random`, which moves on).
    Inventory MakeCarried(const ItemDefinitions& items, int slots, ItemID weapon, int rounds, std::span<const CarriedItem> carried,
                          std::uint32_t& random);

    // Puts a stack into some slots (an inventory's, a container's): topping
    // up stacks of the same item first, then into empty slots. Returns how
    // many did not fit.
    int AddToSlots(std::vector<ItemStack>& slots, const ItemDefinitions& items, ItemStack stack);
    int AddToInventory(Inventory& inventory, const ItemDefinitions& items, ItemStack stack);

    // How many of an item are carried, and takes up to `count` of them (from
    // the smallest stacks first, emptying slots that run out). Returns how
    // many were taken.
    int CountItem(const Inventory& inventory, ItemID item);
    int TakeFromInventory(Inventory& inventory, ItemID item, int count);

    // Slots holding nothing.
    int EmptySlots(const Inventory& inventory);

    // Moves the stack in one slot onto another (in the same slots or
    // others): onto more of the same item it tops that stack up (what does
    // not fit stays behind); anything else changes places with it. Returns
    // false if nothing moved.
    bool MoveStack(std::vector<ItemStack>& from, int fromSlot, std::vector<ItemStack>& to, int toSlot, const ItemDefinitions& items);
    bool MoveInInventory(Inventory& inventory, const ItemDefinitions& items, int from, int to);

    // Moves as much of the stack in one slot as fits into other slots
    // (topping up stacks first). Returns how many moved.
    int TransferStack(std::vector<ItemStack>& from, int slot, std::vector<ItemStack>& to, const ItemDefinitions& items);

    // Lays the stack in one of some slots down at `position`, turned to
    // `yaw`. Returns what was dropped (nothing: an empty slot).
    ItemStack DropFromSlots(World& world, std::vector<ItemStack>& slots, int slot, Vector3 position, float yaw);
    ItemStack DropFromInventory(World& world, EntityID owner, int slot, Vector3 position, float yaw);

    // The weapon in `holder`'s hands goes into slot `slot` of their
    // inventory (-1: the first empty one) as it is, its rounds in it and
    // what is fitted on it; a weapon already in that slot comes into the
    // hands instead. Returns why not ("" if done).
    std::string PutAwayWeapon(World& world, EntityID holder, int slot, const ItemDefinitions& items);

    // What is in slot `slot` comes to the weapon: a weapon into the hands
    // (the one held, if any, takes its slot); an attachment onto the weapon
    // held, if it takes one and has the place free. Returns why not ("" if done).
    std::string TakeToWeapon(World& world, EntityID holder, int slot, const ItemDefinitions& items);

    // Takes `kind` off the weapon in the hands, into the inventory. Returns why not ("" if done).
    std::string TakeOffWeapon(World& world, EntityID holder, AttachmentKind kind, const ItemDefinitions& items);

    // The slot of the first weapon of `kind` carried (-1: none).
    int FindWeaponSlot(const Inventory& inventory, const ItemDefinitions& items, FirearmKind kind);

    // The rounds the weapon in the hands takes (InvalidItem: none).
    ItemID AmmunitionFor(const Inventory& inventory, const ItemDefinitions& items);

    // A holder's spare rounds are the rounds in their inventory: before their
    // firearm is used, its `reserve` is set to them, and after, the rounds it
    // used are taken out. (Holders without an inventory keep their own.)
    void LoadReserve(World& world, EntityID holder, const ItemDefinitions& items);
    void SpendReserve(World& world, EntityID holder, const ItemDefinitions& items);

    // The dead other than the player who carry something can be searched:
    // each is made something to interact with (an Interactable Body).
    void MakeBodiesSearchable(World& world);

    // `taker` picks up what is lying there: into their inventory as far as
    // it fits (the rest stays where it was). A weapon goes into empty hands,
    // or else into a free slot as it is (its rounds, what is fitted); with
    // no slot free it changes places with the one held, which is laid down
    // where it was with the rounds still in it.
    // Returns what to tell them.
    std::string PickUp(World& world, EntityID taker, EntityID pickup, const ItemDefinitions& items);
}
