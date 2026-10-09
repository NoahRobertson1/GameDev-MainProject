#include "world/TestScene.h"

#include "world/World.h"

#include <cmath>
#include <numbers>
#include <random>

namespace game
{
    namespace
    {
        // Muted palette following the art direction in the design document.
        constexpr Color GroundColor{ 72, 80, 58, 255 };
        constexpr Color RoadColor{ 96, 88, 76, 255 };
        constexpr Color PineTrunkColor{ 78, 62, 48, 255 };
        constexpr Color PineCanopyColor{ 42, 64, 46, 255 };
        constexpr Color BirchTrunkColor{ 190, 186, 172, 255 };
        constexpr Color BirchCanopyColor{ 78, 100, 60, 255 };
        constexpr Color WallColor{ 122, 108, 92, 255 };
        constexpr Color RoofColor{ 70, 52, 46, 255 };
        constexpr Color DoorColor{ 52, 40, 34, 255 };
        constexpr Color CarBodyColor{ 88, 98, 104, 255 };
        constexpr Color CarCabinColor{ 60, 66, 70, 255 };
        constexpr Color CrateColor{ 146, 116, 70, 255 };
        constexpr Color MarkerColor{ 168, 58, 48, 255 };

        constexpr float GroundSize = 160.0f;
        constexpr float DegreesToRadians = std::numbers::pi_v<float> / 180.0f;

        EntityID AddShape(World& world, Vector3 position, ShapeKind shape, Vector3 size, Color color,
                          Vector3 rotation = { 0.0f, 0.0f, 0.0f }, Vector3 scale = { 1.0f, 1.0f, 1.0f })
        {
            const EntityID entity = world.CreateEntity();
            world.Transforms().Set(entity, Transform{ position, rotation, scale });
            world.Renderables().Set(entity, ShapeRenderable{ shape, size, color });
            return entity;
        }

        void AddTree(World& world, float x, float z, float scale, float yaw, bool birch)
        {
            const Vector3 trunkSize = birch ? Vector3{ 0.3f, 3.0f, 0.0f } : Vector3{ 0.4f, 2.0f, 0.0f };
            const Vector3 canopySize = birch ? Vector3{ 2.0f, 3.5f, 0.0f } : Vector3{ 2.6f, 4.5f, 0.0f };
            const float canopyBase = trunkSize.y * 0.7f;

            const Vector3 rotation{ 0.0f, yaw, 0.0f };
            const Vector3 uniformScale{ scale, scale, scale };

            AddShape(world, { x, trunkSize.y * 0.5f * scale, z }, ShapeKind::Cylinder, trunkSize,
                     birch ? BirchTrunkColor : PineTrunkColor, rotation, uniformScale);
            AddShape(world, { x, (canopyBase + canopySize.y * 0.5f) * scale, z }, ShapeKind::Cone, canopySize,
                     birch ? BirchCanopyColor : PineCanopyColor, rotation, uniformScale);
        }

        void AddFarmhouse(World& world, float x, float z)
        {
            constexpr float Width = 8.0f;
            constexpr float Height = 4.0f;
            constexpr float Depth = 6.0f;
            constexpr float RoofPitch = 35.0f * DegreesToRadians;
            constexpr float RoofSlabLength = 5.2f;

            AddShape(world, { x, Height * 0.5f, z }, ShapeKind::Box, { Width, Height, Depth }, WallColor);

            // Two sloped slabs form a gabled roof.
            const float slabHalfRun = RoofSlabLength * 0.5f * std::cos(RoofPitch);
            const float slabCentreY = Height + RoofSlabLength * 0.5f * std::sin(RoofPitch);
            const Vector3 slabSize{ RoofSlabLength, 0.3f, Depth + 0.6f };
            AddShape(world, { x - slabHalfRun, slabCentreY, z }, ShapeKind::Box, slabSize, RoofColor, { 0.0f, 0.0f, RoofPitch });
            AddShape(world, { x + slabHalfRun, slabCentreY, z }, ShapeKind::Box, slabSize, RoofColor, { 0.0f, 0.0f, -RoofPitch });

            AddShape(world, { x, 1.1f, z + Depth * 0.5f + 0.05f }, ShapeKind::Box, { 1.2f, 2.2f, 0.1f }, DoorColor);
        }

        void AddAbandonedCar(World& world, float x, float z, float yaw)
        {
            const Vector3 rotation{ 0.0f, yaw, 0.0f };
            AddShape(world, { x, 0.7f, z }, ShapeKind::Box, { 1.9f, 0.9f, 4.2f }, CarBodyColor, rotation);
            AddShape(world, { x, 1.5f, z }, ShapeKind::Box, { 1.7f, 0.7f, 2.2f }, CarCabinColor, rotation);
        }

        bool IsInsideRect(float x, float z, float minX, float maxX, float minZ, float maxZ)
        {
            return x >= minX && x <= maxX && z >= minZ && z <= maxZ;
        }

        void AddForest(World& world)
        {
            constexpr int Attempts = 260;
            constexpr float HalfExtent = GroundSize * 0.5f - 5.0f;
            constexpr float RoadClearance = 5.0f;
            constexpr float ClearingRadius = 14.0f;

            std::mt19937 random(1337); // Fixed seed: same forest every run
            std::uniform_real_distribution<float> position(-HalfExtent, HalfExtent);
            std::uniform_real_distribution<float> scale(0.8f, 1.4f);
            std::uniform_real_distribution<float> yaw(0.0f, 2.0f * std::numbers::pi_v<float>);
            std::bernoulli_distribution birch(0.25);

            for (int attempt = 0; attempt < Attempts; ++attempt)
            {
                const float x = position(random);
                const float z = position(random);

                const bool onRoad = std::abs(x) < RoadClearance;
                const bool inClearing = x * x + z * z < ClearingRadius * ClearingRadius;
                const bool nearFarmhouse = IsInsideRect(x, z, 7.0f, 21.0f, -19.0f, -5.0f);
                if (onRoad || inClearing || nearFarmhouse)
                {
                    continue;
                }

                AddTree(world, x, z, scale(random), yaw(random), birch(random));
            }
        }

        void AddSpinningMarkers(World& world)
        {
            // A crate slowly turning on the spot.
            const EntityID crate = AddShape(world, { 6.0f, 0.5f, 3.0f }, ShapeKind::Box, { 1.0f, 1.0f, 1.0f }, CrateColor);
            world.Spins().Set(crate, Spin{ { 0.0f, 0.6f, 0.0f } });

            // A floating debug marker tumbling on all three axes.
            const EntityID marker = AddShape(world, { 0.0f, 2.5f, -4.0f }, ShapeKind::Box, { 0.8f, 0.8f, 0.8f }, MarkerColor);
            world.Spins().Set(marker, Spin{ { 0.9f, 1.3f, 0.5f } });
        }
    }

    void BuildTestScene(World& world)
    {
        // Ground slab whose top surface sits at y = 0.
        AddShape(world, { 0.0f, -0.25f, 0.0f }, ShapeKind::Box, { GroundSize, 0.5f, GroundSize }, GroundColor);

        // Dirt road running north-south through the clearing.
        AddShape(world, { 0.0f, 0.01f, 0.0f }, ShapeKind::Box, { 5.0f, 0.02f, GroundSize }, RoadColor);

        AddFarmhouse(world, 14.0f, -12.0f);
        AddAbandonedCar(world, -1.0f, -22.0f, 0.25f);
        AddForest(world);
        AddSpinningMarkers(world);
    }
}
