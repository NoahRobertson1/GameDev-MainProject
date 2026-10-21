#pragma once

// Layout of the test scene. Data only: src/world/TestScene.cpp builds the
// world from these values. Positions are in metres; y is up and the ground is
// at y = 0. Yaw is in radians (0 faces -Z).

#include "data/AssetManifest.h"
#include "world/Components.h"

#include <raylib.h>

#include <array>

namespace game::TestSceneData
{
    // Muted palette for the placeholder shapes.
    struct Palette
    {
        Color road{ 96, 88, 76, 255 };
        Color wall{ 122, 108, 92, 255 };
        Color roof{ 70, 52, 46, 255 };
        Color floor{ 92, 74, 56, 255 };
        Color door{ 74, 56, 44, 255 };
        Color carBody{ 88, 98, 104, 255 };
        Color carCabin{ 60, 66, 70, 255 };
        Color crate{ 146, 116, 70, 255 };
        Color chest{ 104, 78, 52, 255 };
        Color marker{ 168, 58, 48, 255 };
    };

    struct PlayerSpawn
    {
        Vector3 feet{ 0.0f, 0.0f, 16.0f }; // On the road south of the clearing
        float yaw = -0.18f;                // Facing the farmhouse
    };

    struct Road
    {
        float width = 5.0f; // Runs north-south through the whole ground
        float thickness = 0.02f;
    };

    // An enterable house: four walls, a doorway in the front (+Z) wall with a
    // hinged door, a wooden floor, a gabled roof and a chest inside.
    struct Farmhouse
    {
        Vector2 centre{ 14.0f, -12.0f }; // x, z
        Vector3 size{ 8.0f, 4.0f, 6.0f }; // width (X), wall height, depth (Z)
        float wallThickness = 0.2f;
        float floorThickness = 0.05f;
        Vector2 doorSize{ 1.2f, 2.2f };   // width, height
        float doorThickness = 0.08f;
        float roofPitchDegrees = 35.0f;
        float roofSlabLength = 5.2f;
        float roofSlabThickness = 0.3f;
        float roofOverhang = 0.6f;

        // The chest stands against the back wall, offset this far right of centre.
        float chestOffsetX = 2.2f;
        Vector3 chestSize{ 1.0f, 0.55f, 0.6f };
    };

    inline constexpr std::array<ItemStack, 2> ChestContents{ { { 1, 2 }, { 2, 1 } } };

    struct ContainerPlacement
    {
        Vector3 base;   // Centre of the bottom face
        Vector3 size;
        float yaw;
    };

    struct Car
    {
        Vector2 position{ -1.0f, -22.0f }; // x, z
        float yaw = 0.25f;
        Vector3 bodySize{ 1.9f, 0.9f, 4.2f };
        float bodyCentreY = 0.7f;
        Vector3 cabinSize{ 1.7f, 0.7f, 2.2f };
        float cabinCentreY = 1.5f;
    };

    // Trees are scattered at random from a fixed seed (same forest every run),
    // keeping clear of the road, the clearing and the farmhouse.
    struct Forest
    {
        int treeCount = 200;
        int maxAttempts = 20000;
        unsigned int seed = 1337;
        float edgeMargin = 5.0f;     // From the edge of the ground
        float roadClearance = 5.0f;  // |x| below this is kept clear
        float clearingRadius = 14.0f;
        float minSpacing = 3.5f;
        float minScale = 0.85f;
        float maxScale = 1.15f;
        Vector2 farmhouseClearMin{ 7.0f, -19.0f }; // x, z
        Vector2 farmhouseClearMax{ 21.0f, -5.0f };

        // Only the trunk is solid; the player can push under branches.
        float trunkDiameter = 0.55f;
        float trunkColliderHeight = 4.0f;
    };

    // A smooth, rounded hill (a Gaussian bump) to test walking on slopes.
    // Steepest slope is height / radius * 0.61 (~20 degrees here).
    struct Hill
    {
        Vector2 centre{ -18.0f, 6.0f }; // x, z: west of the road, left of the spawn
        float height = 3.0f;
        float radius = 5.0f;            // Spread of the bump (one standard deviation)
    };

    // A kerb along the east edge of the road near the spawn.
    struct Kerb
    {
        float minZ = 6.0f;
        float maxZ = 18.0f;
        float height = 0.15f;
        float width = 0.3f;
        Color color{ 132, 128, 120, 255 };
    };

    // Stairs up to a raised platform, like a porch: riser and tread follow
    // typical building dimensions.
    struct Stairs
    {
        Vector3 base{ 5.0f, 0.0f, 12.0f }; // Front edge of the bottom step, at ground level
        float yaw = -1.5707963f;           // Climbing towards +X (east)
        int risers = 5;                    // The last riser steps onto the platform
        float riserHeight = 0.18f;
        float treadDepth = 0.3f;
        float width = 1.6f;
        Vector2 platformSize{ 3.0f, 3.0f }; // Width, depth
        Color color{ 140, 138, 132, 255 };
    };

    struct Marker
    {
        Vector3 position{ 0.0f, 2.5f, -4.0f };
        float size = 0.8f;
        Vector3 spin{ 0.9f, 1.3f, 0.5f }; // Radians per second
    };

    struct Layout
    {
        float groundSize = AssetManifest::ForestGround.size;
        float worldEdgeHeight = 6.0f; // Invisible walls around the ground
        Palette palette;
        PlayerSpawn spawn;
        Road road;
        Farmhouse farmhouse;
        Car car;
        Forest forest;
        ContainerPlacement supplyCrate{ { 6.0f, 0.0f, 3.0f }, { 1.0f, 0.75f, 1.0f }, 0.3f }; // Empty
        Hill hill;
        Kerb kerb;
        Stairs stairs;
        Marker marker;
    };

    inline constexpr Layout TestScene{};
}
