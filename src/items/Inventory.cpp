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
                slot = { stack.item, std::min(left, item->stackSize) };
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
            DropItem(world, position, { 0.0f, yaw, 0.0f }, dropped);
        }
        return dropped;
    }

    ItemStack DropFromInventory(World& world, EntityID owner, int slot, Vector3 position, float yaw)
    {
        Inventory* inventory = world.Inventories().Get(owner);
        return inventory != nullptr ? DropFromSlots(world, inventory->slots, slot, position, yaw) : ItemStack{};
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
            // Into the hands: the rifle held (if any) is laid down where this one was, its rounds still in it.
            const Transform* where = world.Transforms().Get(pickup);
            if (where == nullptr || !item->firearm)
            {
                return "You have no way to use it.";
            }
            const Transform lyingAt = *where;
            const int loaded = std::max(lying->loadedRounds, 0);
            const ItemID heldItem = inventory->weapon;
            RemovePickup(world, pickup);
            if (const Firearm* held = world.Firearms().Get(taker); held != nullptr && heldItem != InvalidItem)
            {
                DropItem(world, lyingAt.position, lyingAt.rotation, { heldItem, 1 }, held->magazine + (held->chambered ? 1 : 0));
            }
            if (!world.Firearms().Has(taker))
            {
                world.Firearms().Set(taker, MakeFirearm(*item->firearm, 0)); // Into empty hands
            }
            Firearm* firearm = world.Firearms().Get(taker);
            firearm->definition = *item->firearm;
            firearm->chambered = loaded > 0;
            firearm->magazine = std::min(std::max(loaded - 1, 0), firearm->definition.magazineCapacity);
            firearm->caseInChamber = false;
            firearm->action = FirearmAction::Ready;
            firearm->actionTime = 0.0f;
            firearm->reloading = false;
            firearm->stopLoading = false;
            inventory->weapon = item->id;
            world.EmitSound("item_pickup", world.Transforms().Get(taker)->position, 1.0f, true);
            return std::format("Took the {} ({} round{} in it){}", item->name, loaded, loaded == 1 ? "" : "s",
                               heldItem != InvalidItem ? " and left yours." : ".");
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
