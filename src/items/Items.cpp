#include "items/Items.h"

#include "world/EntityFactory.h"
#include "world/HitMesh.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <array>
#include <format>
#include <memory>

namespace game
{
    namespace
    {
        constexpr float SmallestTarget = 0.08f; // Metres: even a notepad is this easy to aim at
        constexpr float WeaponOnItsSide = 0.035f; // Metres: a rifle lying on its side is this far above the ground at its middle

        // As the renderer turns a Transform: yaw, then pitch, then roll.
        Matrix Turn(Vector3 rotation)
        {
            return MatrixMultiply(MatrixMultiply(MatrixRotateZ(rotation.z), MatrixRotateX(rotation.x)), MatrixRotateY(rotation.y));
        }
    }

    std::string StackName(const ItemDefinitions& items, ItemStack stack)
    {
        const ItemDefinition* item = items.Find(stack.item);
        const std::string name = item != nullptr ? item->name : "Unknown item";
        return stack.quantity > 1 ? std::format("{} ({})", name, stack.quantity) : name;
    }

    std::string StacksText(const ItemDefinitions& items, const std::vector<ItemStack>& stacks)
    {
        std::string text;
        for (const ItemStack& stack : stacks)
        {
            text += (text.empty() ? "" : ", ") + StackName(items, stack);
        }
        return text;
    }

    void MeasureItems(ItemDefinitions& items, HitMeshLibrary& models)
    {
        for (ItemDefinition& item : items.items)
        {
            if (const std::shared_ptr<const HitMesh> mesh = item.model.empty() ? nullptr : models.Find(ModelIdFromName(item.model)))
            {
                item.bounds = mesh->Bounds();
            }
        }
    }

    std::vector<std::string> LinkWeapons(ItemDefinitions& items, std::span<const FirearmDefinition> firearms)
    {
        std::vector<std::string> unlinked;
        for (ItemDefinition& item : items.items)
        {
            if (item.kind != ItemKind::Weapon)
            {
                continue;
            }
            const auto firearm = std::find_if(firearms.begin(), firearms.end(),
                                              [&](const FirearmDefinition& definition) { return definition.item == item.key; });
            if (firearm != firearms.end())
            {
                item.firearm = *firearm;
            }
            else
            {
                unlinked.push_back(item.key);
            }
        }
        return unlinked;
    }

    std::vector<std::string> LinkCombat(ItemDefinitions& items, const CombatDefinitions& combat)
    {
        const std::array<FirearmDefinition, 3> firearms{ combat.rifle, combat.pistol, combat.knife };
        std::vector<std::string> unlinked = LinkWeapons(items, firearms);
        items.attachments = combat.attachments;
        for (ItemDefinition& item : items.items)
        {
            if (item.kind != ItemKind::Attachment)
            {
                continue;
            }
            const auto attachment = std::find_if(combat.attachments.begin(), combat.attachments.end(),
                                                 [&](const AttachmentDefinition& definition) { return definition.item == item.key; });
            if (attachment != combat.attachments.end())
            {
                item.attachment = attachment->kind;
            }
            else
            {
                unlinked.push_back(item.key);
            }
        }
        return unlinked;
    }

    std::vector<ItemID> PrepareItems(World& world, const ItemDefinitions& items)
    {
        std::vector<ItemID> unknown;
        std::vector<EntityID> remove;
        std::vector<std::pair<EntityID, std::string>> parts;
        world.ItemPickups().ForEach([&](EntityID entity, ItemPickup& pickup) {
            if (pickup.prepared)
            {
                return;
            }
            const ItemDefinition* item = items.Find(pickup.stack.item);
            Transform* transform = world.Transforms().Get(entity);
            if (item == nullptr || transform == nullptr)
            {
                unknown.push_back(pickup.stack.item);
                remove.push_back(entity);
                return;
            }
            pickup.prepared = true;
            transform->scale = { item->modelScale, item->modelScale, item->modelScale };
            if (!item->model.empty())
            {
                world.ModelRenderables().Set(entity, ModelRenderable{ ModelIdFromName(item->model) });
            }
            for (const std::string& part : item->parts)
            {
                parts.emplace_back(entity, part);
            }
            // The sphere round its model, turned and scaled as it lies.
            const Vector3 middle = Vector3Scale(Vector3Add(item->bounds.min, item->bounds.max), 0.5f * item->modelScale);
            pickup.centre = Vector3Transform(middle, Turn(transform->rotation));
            pickup.radius = std::max(SmallestTarget, 0.4f * Vector3Distance(item->bounds.min, item->bounds.max) * item->modelScale);
        });
        for (const auto& [owner, model] : parts)
        {
            const EntityID part = world.CreateEntity();
            world.Transforms().Set(part, *world.Transforms().Get(owner));
            world.ModelRenderables().Set(part, ModelRenderable{ ModelIdFromName(model) });
            world.ItemPickups().Get(owner)->parts.push_back(part);
        }
        for (const EntityID entity : remove)
        {
            RemovePickup(world, entity);
        }
        world.Containers().ForEach([&](EntityID, Container& container) {
            for (ItemStack& stack : container.contents) // Emptied, keeping the slot
            {
                if (stack.item != InvalidItem && items.Find(stack.item) == nullptr)
                {
                    unknown.push_back(stack.item);
                    stack = ItemStack{};
                }
            }
        });
        return unknown;
    }

    EntityID DropItem(World& world, Vector3 position, Vector3 rotation, ItemStack stack, int loadedRounds)
    {
        const EntityID entity = CreateItemPickup(world, position, stack);
        world.Transforms().Get(entity)->rotation = rotation;
        ItemPickup& pickup = *world.ItemPickups().Get(entity);
        pickup.loadedRounds = std::max(loadedRounds, stack.loaded);
        pickup.stack.loaded = pickup.loadedRounds;
        return entity;
    }

    EntityID LayDownWeapon(World& world, EntityID holder, Vector3 position, float yaw)
    {
        const Firearm* firearm = world.Firearms().Get(holder);
        if (firearm == nullptr || firearm->definition.item.empty())
        {
            return InvalidEntity;
        }
        const EntityID lying = DropItem(world, { position.x, position.y + WeaponOnItsSide, position.z }, { 0.0f, yaw, PI * 0.5f },
                                        { ItemIdFromName(firearm->definition.item), 1, 0, firearm->fitted },
                                        firearm->magazine + (firearm->chambered ? 1 : 0));
        world.Firearms().Remove(holder);
        if (Inventory* inventory = world.Inventories().Get(holder))
        {
            inventory->weapon = InvalidItem;
        }
        return lying;
    }

    void RemovePickup(World& world, EntityID pickup)
    {
        if (const ItemPickup* item = world.ItemPickups().Get(pickup))
        {
            for (const EntityID part : std::vector<EntityID>(item->parts))
            {
                world.DestroyEntity(part);
            }
        }
        world.DestroyEntity(pickup);
    }
}
