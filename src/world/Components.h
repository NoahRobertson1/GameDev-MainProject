#pragma once

#include <raylib.h>

#include <cstdint>

namespace game
{
    // Note: raylib also defines a global ::Transform; inside namespace game,
    // Transform always refers to this one.
    struct Transform
    {
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        Vector3 rotation{ 0.0f, 0.0f, 0.0f }; // Euler angles in radians, applied yaw (Y), then pitch (X), then roll (Z)
        Vector3 scale{ 1.0f, 1.0f, 1.0f };
    };

    enum class ShapeKind
    {
        Box,
        Sphere,
        Cylinder,
        Cone
    };

    // Placeholder visual drawn from primitives until real models exist.
    // The shape is centred on the entity's position.
    //   Box:             size = width (X), height (Y), length (Z)
    //   Sphere:          size.x = diameter
    //   Cylinder / Cone: size.x = base diameter, size.y = height
    struct ShapeRenderable
    {
        ShapeKind shape = ShapeKind::Box;
        Vector3 size{ 1.0f, 1.0f, 1.0f };
        Color color{ 130, 130, 130, 255 };
    };

    // Constant rotation. Used by the test scene to show the simulation updating.
    struct Spin
    {
        Vector3 angularVelocity{ 0.0f, 0.0f, 0.0f }; // Radians per second around each Euler axis
    };

    // Identifies an item definition (weapon, ammunition, medical supplies...).
    // The item definitions themselves arrive with the inventory in Milestone 5.
    using ItemID = std::uint32_t;

    inline constexpr ItemID InvalidItem = 0;

    // A quantity of one kind of item. Also the building block of inventories.
    struct ItemStack
    {
        ItemID item = InvalidItem;
        int quantity = 0;
    };

    // Marks an entity as items lying in the world that the player can pick up.
    struct ItemPickup
    {
        ItemStack stack;
    };

    // Marks an entity as a designated safe location, the only places the
    // player can save progress.
    struct SafeLocation
    {
        float radius = 3.0f; // The player must be within this distance to save
    };
}
