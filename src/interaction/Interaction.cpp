#include "interaction/Interaction.h"

#include "data/InteractionTuning.h"
#include "world/World.h"
#include "world/WorldQuery.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace game
{
    namespace
    {
        // Longest reach checked by the view ray; each Interactable may allow less.
        constexpr float MaxInteractionRange = DefaultInteractionTuning.maxRayLength;

        // How far a door being opened or shut can be heard (others listen for it from Milestone 5).
        constexpr float DoorNoiseRadius = 15.0f;
        constexpr float LidNoiseRadius = 8.0f;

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

    std::string InteractionPrompt(const World& world, EntityID target)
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
                return door->open ? "Close door" : "Open door";
            }
            break;
        case InteractionKind::Container:
            if (const Container* container = world.Containers().Get(target))
            {
                if (container->open)
                {
                    return "Close";
                }
                return container->searched ? "Open" : "Search";
            }
            break;
        }
        return {};
    }

    std::string Interact(World& world, EntityID target, EntityID user)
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
            if (Container* container = world.Containers().Get(target))
            {
                container->open = !container->open;
                container->user = user;
                if (container->open)
                {
                    world.EmitSound("lid_open", PositionOf(world, target));
                    world.EmitNoise(NoiseKind::Door, PositionOf(world, target), LidNoiseRadius, user);
                }
                if (container->open && !container->searched)
                {
                    container->searched = true;
                    if (container->contents.empty())
                    {
                        return "It's empty.";
                    }
                    int items = 0;
                    for (const ItemStack& stack : container->contents)
                    {
                        items += stack.quantity;
                    }
                    return std::format("Found {} item{} (taking items comes with the inventory).", items, items == 1 ? "" : "s");
                }
            }
            return {};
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
