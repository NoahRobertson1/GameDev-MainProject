#include "world/EntityFactory.h"

#include "world/World.h"

#include <cmath>
#include <stdexcept>

namespace game
{
    EntityID CreateItemPickup(World& world, Vector3 position, ItemStack stack)
    {
        if (stack.item == InvalidItem || stack.quantity <= 0)
        {
            throw std::invalid_argument("An item pickup needs a valid item and a positive quantity");
        }

        const EntityID entity = world.CreateEntity();
        world.Transforms().Set(entity, Transform{ position });
        world.ItemPickups().Set(entity, ItemPickup{ stack });
        world.Interactables().Set(entity, Interactable{ InteractionKind::Pickup, DefaultInteractionTuning.pickupReach });
        return entity;
    }

    EntityID CreatePlayer(World& world, Vector3 feet, float yaw)
    {
        const EntityID entity = world.CreateEntity();
        world.Transforms().Set(entity, Transform{ feet });

        PlayerController controller;
        controller.yaw = yaw;
        controller.previousPosition = feet;
        world.Players().Set(entity, controller);
        return entity;
    }

    EntityID CreatePracticeTarget(World& world, Vector3 base, float yaw, const PracticeTargetDefinition& definition)
    {
        const EntityID root = world.CreateEntity();
        world.Transforms().Set(root, Transform{ base, { 0.0f, yaw, 0.0f } });
        world.Healths().Set(root, Health{ definition.health, definition.health });

        PracticeTarget target;
        target.base = base;
        target.yaw = yaw;
        target.resetTime = definition.resetTime;
        target.fallSpeed = definition.fallSpeed;

        // Proportions of a standing adult (~1.75 m): chest centre at 1.25 m, head at 1.62 m.
        struct PartSpec
        {
            ShapeRenderable shape;
            Collider collider;
            Vector3 offset;
            float damageScale; // 0 = not a hitbox (the post)
        };
        const Color post{ 92, 70, 50, 255 };
        const Color burlap{ 166, 140, 98, 255 };
        const Color face{ 150, 126, 88, 255 };
        const PartSpec parts[]{
            { { ShapeKind::Cylinder, { 0.09f, 0.95f, 0.09f }, post }, { ColliderShape::Cylinder, { 0.09f, 0.95f, 0.09f } },
              { 0.0f, 0.475f, 0.0f }, 0.0f },
            { { ShapeKind::Box, { 0.46f, 0.6f, 0.28f }, burlap }, { ColliderShape::Box, { 0.46f, 0.6f, 0.28f } },
              { 0.0f, 1.25f, 0.0f }, 1.0f },
            { { ShapeKind::Sphere, { 0.23f, 0.23f, 0.23f }, face }, { ColliderShape::Cylinder, { 0.21f, 0.25f, 0.21f } },
              { 0.0f, 1.66f, 0.0f }, definition.headDamageScale },
        };

        const float c = std::cos(yaw);
        const float s = std::sin(yaw);
        for (const PartSpec& spec : parts)
        {
            const EntityID part = world.CreateEntity();
            const Vector3 position{ base.x + c * spec.offset.x + s * spec.offset.z, base.y + spec.offset.y,
                                    base.z - s * spec.offset.x + c * spec.offset.z };
            world.Transforms().Set(part, Transform{ position, { 0.0f, yaw, 0.0f } });
            world.Renderables().Set(part, spec.shape);
            Collider collider = spec.collider;
            collider.movable = true; // Falls over and stands back up
            collider.material = spec.damageScale > 0.0f ? SurfaceMaterial::Flesh : SurfaceMaterial::Wood;
            world.Colliders().Set(part, collider);
            if (spec.damageScale > 0.0f)
            {
                world.Hitboxes().Set(part, Hitbox{ root, spec.damageScale });
            }
            target.parts[target.partCount++] = { part, spec.offset };
        }
        world.PracticeTargets().Set(root, target);
        return root;
    }

    EntityID CreateSafeLocation(World& world, Vector3 position, float radius)
    {
        if (!(radius > 0.0f))
        {
            throw std::invalid_argument("A safe location needs a positive radius");
        }

        const EntityID entity = world.CreateEntity();
        world.Transforms().Set(entity, Transform{ position });
        world.SafeLocations().Set(entity, SafeLocation{ radius });
        return entity;
    }
}
