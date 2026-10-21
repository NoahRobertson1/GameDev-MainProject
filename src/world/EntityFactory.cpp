#include "world/EntityFactory.h"

#include "world/World.h"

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
