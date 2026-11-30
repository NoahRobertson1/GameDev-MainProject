#include "items/Inventory.h"

#include "combat/Firearms.h"
#include "data/InteractionTuning.h"
#include "items/Items.h"
#include "world/World.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numeric>
#include <utility>

namespace game
{
    Inventory MakeStartingInventory(const ItemDefinitions& items)
    {
        Inventory inventory;
        inventory.slots.assign(static_cast<std::size_t>(std::max(items.inventory.slots, 0)), ItemStack{});
        inventory.weapon = items.inventory.weapon.empty() ? InvalidItem : ItemIdFromName(items.inventory.weapon);
        for (const auto& [key, quantity] : items.inventory.start)
        {
            AddToInventory(inventory, items, { ItemIdFromName(key), quantity });
        }
        return inventory;
    }

    Inventory MakeCarried(const ItemDefinitions& items, int slots, ItemID weapon, int rounds, std::span<const CarriedItem> carried,
                          std::uint32_t& random)
    {
        const auto next = [&] {
            random = random * 1664525u + 1013904223u;
            return static_cast<float>(random >> 8) / static_cast<float>(1u << 24);
        };
        Inventory inventory;
        inventory.slots.assign(static_cast<std::size_t>(std::max(slots, 0)), ItemStack{});
        inventory.weapon = weapon;
        if (const ItemID ammunition = AmmunitionFor(inventory, items); ammunition != InvalidItem && rounds > 0)
        {
            AddToSlots(inventory.slots, items, { ammunition, rounds });
        }
        for (const CarriedItem& item : carried)
        {
            if (next() < item.chance)
            {
                const int count = item.least + static_cast<int>(next() * static_cast<float>(item.most - item.least + 1));
                AddToSlots(inventory.slots, items, { ItemIdFromName(item.item), std::min(count, item.most) });
            }
        }
        return inventory;
    }

    int AddToInventory(Inventory& inventory, const ItemDefinitions& items, ItemStack stack)
    {
        return AddToSlots(inventory.slots, items, stack);
    }

    int AddToSlots(std::vector<ItemStack>& slots, const ItemDefinitions& items, ItemStack stack)
    {
        const ItemDefinition* item = items.Find(stack.item);
        if (item == nullptr || stack.quantity <= 0)
        {
            return std::max(stack.quantity, 0);
        }
        int left = stack.quantity;
        for (ItemStack& slot : slots)
        {
            if (left > 0 && slot.item == stack.item && slot.quantity < item->stackSize)
            {
                const int moved = std::min(left, item->stackSize - slot.quantity);
                slot.quantity += moved;
                left -= moved;
            }
        }
        for (ItemStack& slot : slots)
        {
            if (left > 0 && slot.item == InvalidItem)
            {
                slot = { stack.item, std::min(left, item->stackSize), stack.loaded, stack.fitted };
                left -= slot.quantity;
            }
        }
        return left;
    }

    int CountItem(const Inventory& inventory, ItemID item)
    {
        return std::accumulate(inventory.slots.begin(), inventory.slots.end(), 0,
                               [&](int total, const ItemStack& slot) { return total + (slot.item == item ? slot.quantity : 0); });
    }

    int TakeFromInventory(Inventory& inventory, ItemID item, int count)
    {
        int taken = 0;
        while (taken < count)
        {
            // The smallest stack first, so the others stay full.
            ItemStack* smallest = nullptr;
            for (ItemStack& slot : inventory.slots)
            {
                if (slot.item == item && slot.quantity > 0 && (smallest == nullptr || slot.quantity < smallest->quantity))
                {
                    smallest = &slot;
                }
            }
            if (smallest == nullptr)
            {
                break;
            }
            const int moved = std::min(count - taken, smallest->quantity);
            smallest->quantity -= moved;
            taken += moved;
            if (smallest->quantity == 0)
            {
                *smallest = ItemStack{};
            }
        }
        return taken;
    }

    int EmptySlots(const Inventory& inventory)
    {
        return static_cast<int>(std::count_if(inventory.slots.begin(), inventory.slots.end(),
                                              [](const ItemStack& slot) { return slot.item == InvalidItem; }));
    }

    bool MoveInInventory(Inventory& inventory, const ItemDefinitions& items, int from, int to)
    {
        return MoveStack(inventory.slots, from, inventory.slots, to, items);
    }

    bool MoveStack(std::vector<ItemStack>& from, int fromSlot, std::vector<ItemStack>& to, int toSlot, const ItemDefinitions& items)
    {
        if ((&from == &to && fromSlot == toSlot) || fromSlot < 0 || toSlot < 0 || fromSlot >= static_cast<int>(from.size()) ||
            toSlot >= static_cast<int>(to.size()))
        {
            return false;
        }
        ItemStack& moving = from[static_cast<std::size_t>(fromSlot)];
        ItemStack& onto = to[static_cast<std::size_t>(toSlot)];
        if (moving.item == InvalidItem)
        {
            return false;
        }
        const ItemDefinition* item = items.Find(moving.item);
        if (onto.item == moving.item && item != nullptr)
        {
            const int moved = std::min(moving.quantity, item->stackSize - onto.quantity);
            if (moved <= 0)
            {
                return false; // Already full
            }
            onto.quantity += moved;
            moving.quantity -= moved;
            if (moving.quantity == 0)
            {
                moving = ItemStack{};
            }
            return true;
        }
        std::swap(moving, onto);
        return true;
    }

    int TransferStack(std::vector<ItemStack>& from, int slot, std::vector<ItemStack>& to, const ItemDefinitions& items)
    {
        if (slot < 0 || slot >= static_cast<int>(from.size()) || from[static_cast<std::size_t>(slot)].item == InvalidItem)
        {
            return 0;
        }
        ItemStack& moving = from[static_cast<std::size_t>(slot)];
        const int moved = moving.quantity - AddToSlots(to, items, moving);
        moving.quantity -= moved;
        if (moving.quantity <= 0)
        {
            moving = ItemStack{};
        }
        return moved;
    }

    ItemStack DropFromSlots(World& world, std::vector<ItemStack>& slots, int slot, Vector3 position, float yaw)
    {
        if (slot < 0 || slot >= static_cast<int>(slots.size()))
        {
            return {};
        }
        const ItemStack dropped = std::exchange(slots[static_cast<std::size_t>(slot)], ItemStack{});
        if (dropped.item != InvalidItem)
        {
            DropItem(world, position, { 0.0f, yaw, 0.0f }, dropped, dropped.loaded);
        }
        return dropped;
    }

    ItemStack DropFromInventory(World& world, EntityID owner, int slot, Vector3 position, float yaw)
    {
        Inventory* inventory = world.Inventories().Get(owner);
        return inventory != nullptr ? DropFromSlots(world, inventory->slots, slot, position, yaw) : ItemStack{};
    }

    namespace
    {
        // The weapon in the hands as a stack (nothing: empty hands).
        ItemStack HeldStack(const World& world, EntityID holder)
        {
            const Inventory* inventory = world.Inventories().Get(holder);
            const Firearm* firearm = world.Firearms().Get(holder);
            if (inventory == nullptr || firearm == nullptr || inventory->weapon == InvalidItem)
            {
                return {};
            }
            return { inventory->weapon, 1, LoadedRounds(*firearm), firearm->fitted };
        }

        // Puts `stack` (a weapon; nothing: none) into the hands.
        void Hold(World& world, EntityID holder, ItemStack stack, const ItemDefinitions& items)
        {
            Inventory& inventory = *world.Inventories().Get(holder);
            const ItemDefinition* item = items.Find(stack.item);
            if (item == nullptr || !item->firearm)
            {
                world.Firearms().Remove(holder);
                inventory.weapon = InvalidItem;
                return;
            }
            Firearm firearm = MakeFirearm(*item->firearm, stack.loaded, stack.fitted, items.attachments);
            firearm.lowered = 1.0f; // Brought up from below
            if (const Firearm* old = world.Firearms().Get(holder))
            {
                firearm.randomState = old->randomState;
                firearm.shotsFired = old->shotsFired;
            }
            world.Firearms().Set(holder, firearm);
            inventory.weapon = item->id;
        }
    }

    std::string PutAwayWeapon(World& world, EntityID holder, int slot, const ItemDefinitions& items)
    {
        Inventory* inventory = world.Inventories().Get(holder);
        const ItemStack held = HeldStack(world, holder);
        if (inventory == nullptr || held.item == InvalidItem)
        {
            return "Nothing in hand.";
        }
        if (slot < 0)
        {
            const auto empty = std::find_if(inventory->slots.begin(), inventory->slots.end(),
                                            [](const ItemStack& stack) { return stack.item == InvalidItem; });
            if (empty == inventory->slots.end())
            {
                return "No room for it.";
            }
            slot = static_cast<int>(empty - inventory->slots.begin());
        }
        if (slot >= static_cast<int>(inventory->slots.size()))
        {
            return "No room for it.";
        }
        ItemStack& there = inventory->slots[static_cast<std::size_t>(slot)];
        const ItemDefinition* other = items.Find(there.item);
        if (there.item != InvalidItem && (other == nullptr || other->kind != ItemKind::Weapon || !other->firearm))
        {
            return "That slot is taken.";
        }
        const ItemStack coming = there;
        there = held;
        Hold(world, holder, coming, items);
        return {};
    }

    std::string TakeToWeapon(World& world, EntityID holder, int slot, const ItemDefinitions& items)
    {
        Inventory* inventory = world.Inventories().Get(holder);
        if (inventory == nullptr || slot < 0 || slot >= static_cast<int>(inventory->slots.size()))
        {
            return "Nothing there.";
        }
        ItemStack& there = inventory->slots[static_cast<std::size_t>(slot)];
        const ItemDefinition* item = items.Find(there.item);
        if (item == nullptr)
        {
            return "Nothing there.";
        }
        if (item->kind == ItemKind::Weapon)
        {
            if (!item->firearm)
            {
                return "You have no way to use it.";
            }
            const ItemStack held = HeldStack(world, holder);
            const ItemStack coming = there;
            there = held;
            Hold(world, holder, coming, items);
            return {};
        }
        if (item->kind == ItemKind::Attachment && item->attachment)
        {
            Firearm* firearm = world.Firearms().Get(holder);
            if (firearm == nullptr)
            {
                return "Nothing in hand to fit it to.";
            }
            if ((firearm->definition.allowedAttachments & AttachmentBit(*item->attachment)) == 0)
            {
                return std::format("It will not fit the {}.", firearm->definition.name);
            }
            if (!CanFit(*firearm, *item->attachment))
            {
                return IsSight(*item->attachment) ? "It has a sight on already." : "It has one on already.";
            }
            if (firearm->action != FirearmAction::Ready)
            {
                return "Not while your hands are busy with it.";
            }
            FitAttachments(*firearm, static_cast<Attachments>(firearm->fitted | AttachmentBit(*item->attachment)), items.attachments);
            if (--there.quantity <= 0)
            {
                there = ItemStack{};
            }
            return {};
        }
        return "That does not go on a weapon.";
    }

    std::string TakeOffWeapon(World& world, EntityID holder, AttachmentKind kind, const ItemDefinitions& items)
    {
        Inventory* inventory = world.Inventories().Get(holder);
        Firearm* firearm = world.Firearms().Get(holder);
        if (inventory == nullptr || firearm == nullptr || !IsFitted(*firearm, kind))
        {
            return "Nothing to take off.";
        }
        const ItemID item = ItemIdFromName(items.attachments[static_cast<std::size_t>(kind)].item);
        if (items.Find(item) == nullptr || AddToInventory(*inventory, items, { item, 1 }) > 0)
        {
            return "No room for it.";
        }
        FitAttachments(*firearm, static_cast<Attachments>(firearm->fitted & ~AttachmentBit(kind)), items.attachments);
        return {};
    }

    int FindWeaponSlot(const Inventory& inventory, const ItemDefinitions& items, FirearmKind kind)
    {
        for (std::size_t i = 0; i < inventory.slots.size(); ++i)
        {
            const ItemDefinition* item = items.Find(inventory.slots[i].item);
            if (item != nullptr && item->kind == ItemKind::Weapon && item->firearm && item->firearm->kind == kind)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    ItemID AmmunitionFor(const Inventory& inventory, const ItemDefinitions& items)
    {
        const ItemDefinition* weapon = items.Find(inventory.weapon);
        return weapon != nullptr && !weapon->ammunition.empty() ? ItemIdFromName(weapon->ammunition) : InvalidItem;
    }

    void LoadReserve(World& world, EntityID holder, const ItemDefinitions& items)
    {
        const Inventory* inventory = world.Inventories().Get(holder);
        if (Firearm* firearm = world.Firearms().Get(holder); firearm != nullptr && inventory != nullptr)
        {
            firearm->reserve = CountItem(*inventory, AmmunitionFor(*inventory, items));
        }
    }

    void SpendReserve(World& world, EntityID holder, const ItemDefinitions& items)
    {
        Inventory* inventory = world.Inventories().Get(holder);
        const Firearm* firearm = world.Firearms().Get(holder);
        if (firearm == nullptr || inventory == nullptr)
        {
            return;
        }
        const ItemID ammunition = AmmunitionFor(*inventory, items);
        if (const int used = CountItem(*inventory, ammunition) - firearm->reserve; used > 0)
        {
            TakeFromInventory(*inventory, ammunition, used);
        }
    }

    void MakeBodiesSearchable(World& world)
    {
        std::vector<EntityID> dead;
        world.Inventories().ForEach([&](EntityID entity, const Inventory&) {
            const BodyHealth* health = world.BodyHealths().Get(entity);
            if (health != nullptr && health->dead && !world.Players().Has(entity) && !world.Interactables().Has(entity))
            {
                dead.push_back(entity);
            }
        });
        for (const EntityID entity : dead)
        {
            world.Interactables().Set(entity, Interactable{ InteractionKind::Body, DefaultInteractionTuning.bodyReach });
        }
    }

    std::string PickUp(World& world, EntityID taker, EntityID pickup, const ItemDefinitions& items)
    {
        Inventory* inventory = world.Inventories().Get(taker);
        ItemPickup* lying = world.ItemPickups().Get(pickup);
        const ItemDefinition* item = lying != nullptr ? items.Find(lying->stack.item) : nullptr;
        if (inventory == nullptr || item == nullptr)
        {
            return {};
        }

        if (item->kind == ItemKind::Weapon)
        {
            const Transform* where = world.Transforms().Get(pickup);
            if (where == nullptr || !item->firearm)
            {
                return "You have no way to use it.";
            }
            const Transform lyingAt = *where;
            const int loaded = std::max({ lying->loadedRounds, lying->stack.loaded, 0 });
            const ItemStack taken{ item->id, 1, loaded, lying->stack.fitted };
            const ItemStack held = HeldStack(world, taker);
            const std::string rounds = item->firearm->kind == FirearmKind::Melee
                                           ? std::string() : std::format(" ({} round{} in it)", loaded, loaded == 1 ? "" : "s");
            world.EmitSound("item_pickup", world.Transforms().Get(taker)->position, 1.0f, true);
            if (held.item != InvalidItem)
            {
                // Hands full: into the pack if there is room...
                if (AddToInventory(*inventory, items, taken) == 0)
                {
                    RemovePickup(world, pickup);
                    return std::format("Took the {}{}.", item->name, rounds);
                }
                // ...or else it changes places with the one held.
                RemovePickup(world, pickup);
                DropItem(world, lyingAt.position, lyingAt.rotation, held, held.loaded);
                Hold(world, taker, taken, items);
                world.Firearms().Get(taker)->lowered = 0.0f;
                return std::format("Took the {}{} and left yours.", item->name, rounds);
            }
            RemovePickup(world, pickup);
            Hold(world, taker, taken, items);
            world.Firearms().Get(taker)->lowered = 0.0f;
            return std::format("Took the {}{}.", item->name, rounds);
        }

        const int wanted = lying->stack.quantity;
        const int left = AddToInventory(*inventory, items, lying->stack);
        if (left == wanted)
        {
            return std::format("No room for the {}.", item->name);
        }
        world.EmitSound("item_pickup", world.Transforms().Get(taker)->position, 1.0f, true);
        const std::string taken = StackName(items, { item->id, wanted - left });
        if (left > 0)
        {
            lying->stack.quantity = left;
            return std::format("Took {}: no room for the rest.", taken);
        }
        RemovePickup(world, pickup);
        return "Took " + taken + ".";
    }
}
