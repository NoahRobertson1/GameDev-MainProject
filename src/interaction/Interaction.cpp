#include "interaction/Interaction.h"

#include "data/InteractionTuning.h"
#include "items/Inventory.h"
#include "items/Items.h"
#include "world/World.h"
#include "world/WorldQuery.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace game
{
    namespace
    {
        // Longest reach checked by the view ray; each Interactable may allow less.
        constexpr float MaxInteractionRange = DefaultInteractionTuning.maxRayLength;

        // How far a door being opened or shut can be heard (others listen for it from Milestone 5).
        constexpr float DoorNoiseRadius = 15.0f;
        constexpr float LidNoiseRadius = 8.0f;

        // A body is aimed at as a sphere this big (metres) round its middle.
        constexpr float BodyRadius = 0.45f;

        Vector3 PositionOf(const World& world, EntityID entity)
        {
            const Transform* transform = world.Transforms().Get(entity);
            return transform != nullptr ? transform->position : Vector3{ 0.0f, 0.0f, 0.0f };
        }

        float MoveTowards(float current, float target, float maxDelta)
        {
            if (std::fabs(target - current) <= maxDelta)
            {
                return target;
            }
            return current + (target > current ? maxDelta : -maxDelta);
        }
    }

    EntityID FindInteractionTarget(const World& world, const WorldQuery& query, Vector3 eye, Vector3 lookDirection)
    {
        const std::optional<RayHit> hit = query.Raycast(eye, lookDirection, MaxInteractionRange);

        // Something lying about, or someone, in front of whatever solid thing the ray meets.
        EntityID nearest = InvalidEntity;
        float nearestDistance = hit ? hit->distance : MaxInteractionRange;
        const auto consider = [&](EntityID entity, Vector3 centre, float radius) {
            const Interactable* interactable = world.Interactables().Get(entity);
            if (interactable == nullptr)
            {
                return;
            }
            const RayCollision touch = GetRayCollisionSphere(Ray{ eye, lookDirection }, centre, radius);
            if (touch.hit && touch.distance < nearestDistance && touch.distance <= interactable->range)
            {
                nearest = entity;
                nearestDistance = touch.distance;
            }
        };
        world.ItemPickups().ForEach([&](EntityID entity, const ItemPickup& pickup) {
            if (const Transform* transform = world.Transforms().Get(entity))
            {
                consider(entity, Vector3Add(transform->position, pickup.centre), pickup.radius);
            }
        });
        world.Interactables().ForEach([&](EntityID entity, const Interactable& interactable) {
            if (interactable.kind == InteractionKind::Body)
            {
                consider(entity, SearchPoint(world, entity), BodyRadius);
            }
        });
        if (nearest != InvalidEntity)
        {
            return nearest;
        }

        if (!hit || hit->entity == InvalidEntity)
        {
            return InvalidEntity;
        }
        const Interactable* interactable = world.Interactables().Get(hit->entity);
        if (interactable == nullptr || hit->distance > interactable->range)
        {
            return InvalidEntity;
        }
        return hit->entity;
    }

    Vector3 SearchPoint(const World& world, EntityID entity)
    {
        // A body: the middle of its limp limbs, or a little above its feet.
        if (const Ragdoll* ragdoll = world.Ragdolls().Get(entity); ragdoll != nullptr && !ragdoll->points.empty())
        {
            Vector3 sum{ 0.0f, 0.0f, 0.0f };
            for (const Vector3& point : ragdoll->points)
            {
                sum = Vector3Add(sum, point);
            }
            return Vector3Scale(sum, 1.0f / static_cast<float>(ragdoll->points.size()));
        }
        const Vector3 position = PositionOf(world, entity);
        return world.Interactables().Has(entity) && world.Interactables().Get(entity)->kind == InteractionKind::Body
                   ? Vector3{ position.x, position.y + 0.3f, position.z }
                   : position;
    }

    const std::vector<ItemStack>* SearchedSlots(const World& world, EntityID target)
    {
        if (const Container* container = world.Containers().Get(target))
        {
            return &container->contents;
        }
        const Interactable* interactable = world.Interactables().Get(target);
        const Inventory* inventory = world.Inventories().Get(target);
        return interactable != nullptr && interactable->kind == InteractionKind::Body && inventory != nullptr ? &inventory->slots : nullptr;
    }

    std::vector<ItemStack>* SearchedSlots(World& world, EntityID target)
    {
        return const_cast<std::vector<ItemStack>*>(SearchedSlots(std::as_const(world), target));
    }

    void StopSearching(World& world, EntityID target)
    {
        if (Container* container = world.Containers().Get(target))
        {
            container->open = false; // Heard shutting when the lid comes down (UpdateInteractables)
        }
    }

    std::string InteractionPrompt(const World& world, EntityID target, const ItemDefinitions* items)
    {
        const Interactable* interactable = world.Interactables().Get(target);
        if (interactable == nullptr)
        {
            return {};
        }

        switch (interactable->kind)
        {
        case InteractionKind::Door:
            if (const Door* door = world.Doors().Get(target))
            {
                if (door->key != InvalidItem && !door->open)
                {
                    const Inventory* carried = world.Inventories().Get(world.FindPlayer());
                    return carried != nullptr && CountItem(*carried, door->key) > 0 ? "Unlock" : "Locked";
                }
                return door->open ? "Close door" : "Open door";
            }
            break;
        case InteractionKind::Container:
            if (const Container* container = world.Containers().Get(target))
            {
                return container->searched ? "Open" : "Search";
            }
            break;
        case InteractionKind::Body:
            return "Search";
        case InteractionKind::Rest:
            return "Rest";
        case InteractionKind::Pickup:
            if (const ItemPickup* pickup = world.ItemPickups().Get(target))
            {
                return items != nullptr ? "Take " + StackName(*items, pickup->stack) : "Take";
            }
            break;
        }
        return {};
    }

    std::string Interact(World& world, EntityID target, EntityID user, const ItemDefinitions* items)
    {
        const Interactable* interactable = world.Interactables().Get(target);
        if (interactable == nullptr)
        {
            return {};
        }

        switch (interactable->kind)
        {
        case InteractionKind::Door:
            if (Door* door = world.Doors().Get(target))
            {
                if (door->key != InvalidItem && !door->open)
                {
                    const Inventory* carried = world.Inventories().Get(user);
                    if (carried == nullptr || CountItem(*carried, door->key) == 0)
                    {
                        world.EmitSound("door_close", PositionOf(world, target)); // It rattles and holds
                        return "It is locked.";
                    }
                }
                door->open = !door->open;
                door->user = user;
                if (door->open)
                {
                    // Shutting is heard when the door reaches its frame (UpdateInteractables).
                    world.EmitSound("door_open", PositionOf(world, target));
                    world.EmitNoise(NoiseKind::Door, PositionOf(world, target), DoorNoiseRadius, user);
                }
            }
            return {};

        case InteractionKind::Container:
            // Opened to be searched (the game shows what is in it).
            if (Container* container = world.Containers().Get(target))
            {
                container->user = user;
                container->searched = true;
                if (!container->open)
                {
                    container->open = true;
                    world.EmitSound("lid_open", PositionOf(world, target));
                    world.EmitNoise(NoiseKind::Door, PositionOf(world, target), LidNoiseRadius, user);
                }
            }
            return {};
        case InteractionKind::Body:
            return {}; // Searched as it lies
        case InteractionKind::Rest:
            return {}; // The game saves (see Application)
        case InteractionKind::Pickup:
            return items != nullptr ? PickUp(world, user, target, *items) : std::string();
        }
        return {};
    }

    void UpdateInteractables(World& world, float deltaSeconds)
    {
        world.Doors().ForEach([&](EntityID entity, Door& door) {
            const float target = door.open ? door.openAngle : 0.0f;
            const bool wasShut = door.angle == 0.0f;
            door.angle = MoveTowards(door.angle, target, door.speed * deltaSeconds);
            if (!wasShut && door.angle == 0.0f)
            {
                world.EmitSound("door_close", PositionOf(world, entity));
                world.EmitNoise(NoiseKind::Door, PositionOf(world, entity), DoorNoiseRadius, door.user);
            }
            if (Transform* transform = world.Transforms().Get(entity))
            {
                transform->rotation.y = door.closedYaw + door.angle;
            }
        });

        world.Containers().ForEach([&](EntityID entity, Container& container) {
            const float target = container.open ? container.openAngle : 0.0f;
            const bool wasShut = container.angle == 0.0f;
            container.angle = MoveTowards(container.angle, target, container.speed * deltaSeconds);
            if (!wasShut && container.angle == 0.0f)
            {
                world.EmitSound("lid_close", PositionOf(world, entity));
                world.EmitNoise(NoiseKind::Door, PositionOf(world, entity), LidNoiseRadius, container.user);
            }
            if (Transform* lid = world.Transforms().Get(container.lid))
            {
                // The lid is hinged along its back edge; a negative pitch lifts the front.
                lid->rotation.x = -container.angle;
            }
        });
    }
}
