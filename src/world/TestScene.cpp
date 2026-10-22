#include "world/TestScene.h"

#include "data/InteractionTuning.h"
#include "data/TestSceneData.h"
#include "world/EntityFactory.h"
#include "world/ModelIds.h"
#include "world/World.h"

#include <cmath>
#include <numbers>
#include <random>
#include <vector>

namespace game
{
    namespace
    {
        using namespace TestSceneData;

        constexpr float DegreesToRadians = std::numbers::pi_v<float> / 180.0f;

        EntityID AddShape(World& world, Vector3 position, ShapeKind shape, Vector3 size, Color color,
                          Vector3 rotation = { 0.0f, 0.0f, 0.0f }, Vector3 scale = { 1.0f, 1.0f, 1.0f })
        {
            const EntityID entity = world.CreateEntity();
            world.Transforms().Set(entity, Transform{ position, rotation, scale });
            world.Renderables().Set(entity, ShapeRenderable{ shape, size, color });
            return entity;
        }

        // A box that is both drawn and solid.
        EntityID AddSolidBox(World& world, Vector3 centre, Vector3 size, Color color, float yaw = 0.0f)
        {
            const EntityID entity = AddShape(world, centre, ShapeKind::Box, size, color, { 0.0f, yaw, 0.0f });
            world.Colliders().Set(entity, Collider{ ColliderShape::Box, size });
            return entity;
        }

        // An invisible wall.
        void AddInvisibleWall(World& world, Vector3 centre, Vector3 size)
        {
            const EntityID entity = world.CreateEntity();
            world.Transforms().Set(entity, Transform{ centre });
            world.Colliders().Set(entity, Collider{ ColliderShape::Box, size });
        }

        EntityID AddModel(World& world, ModelId model, Vector3 position, float yaw = 0.0f, float scale = 1.0f)
        {
            const EntityID entity = world.CreateEntity();
            world.Transforms().Set(entity, Transform{ position, { 0.0f, yaw, 0.0f }, { scale, scale, scale } });
            world.ModelRenderables().Set(entity, ModelRenderable{ model });
            return entity;
        }

        // Rotates a local offset by yaw, matching how entities are rotated.
        Vector3 RotateYaw(Vector3 local, float yaw)
        {
            const float c = std::cos(yaw);
            const float s = std::sin(yaw);
            return { c * local.x + s * local.z, local.y, -s * local.x + c * local.z };
        }

        Vector3 Add(Vector3 a, Vector3 b)
        {
            return { a.x + b.x, a.y + b.y, a.z + b.z };
        }

        // A box-shaped container (crate, chest) with a lid hinged along its
        // back edge. The front faces +Z before yaw is applied.
        EntityID AddContainer(World& world, const ContainerPlacement& placement, Color color, std::vector<ItemStack> contents)
        {
            const Vector3 size = placement.size;
            const EntityID body = AddSolidBox(world, Add(placement.base, { 0.0f, size.y * 0.5f, 0.0f }), size, color, placement.yaw);
            world.Interactables().Set(body, Interactable{ InteractionKind::Container, DefaultInteractionTuning.containerReach });

            constexpr float LidThickness = 0.06f;
            constexpr float LidOverhang = 0.04f;
            const EntityID lid = world.CreateEntity();
            const Vector3 hinge = Add(placement.base, RotateYaw({ 0.0f, size.y, -size.z * 0.5f }, placement.yaw));
            world.Transforms().Set(lid, Transform{ hinge, { 0.0f, placement.yaw, 0.0f } });
            world.Renderables().Set(lid, ShapeRenderable{ ShapeKind::Box,
                                                          { size.x + LidOverhang, LidThickness, size.z + LidOverhang },
                                                          color,
                                                          { 0.0f, LidThickness * 0.5f, size.z * 0.5f } });

            Container container;
            container.lid = lid;
            container.contents = std::move(contents);
            world.Containers().Set(body, std::move(container));
            return body;
        }

        void AddFarmhouse(World& world, const Farmhouse& house, const Palette& palette)
        {
            const float x = house.centre.x;
            const float z = house.centre.y;
            const float width = house.size.x;
            const float height = house.size.y;
            const float depth = house.size.z;
            const float wall = house.wallThickness;

            const float front = z + depth * 0.5f - wall * 0.5f;
            const float back = z - depth * 0.5f + wall * 0.5f;
            const float left = x - width * 0.5f;
            const float right = x + width * 0.5f;
            const float sideLength = depth - 2.0f * wall;

            // Walls
            AddSolidBox(world, { x, height * 0.5f, back }, { width, height, wall }, palette.wall);
            AddSolidBox(world, { left + wall * 0.5f, height * 0.5f, z }, { wall, height, sideLength }, palette.wall);
            AddSolidBox(world, { right - wall * 0.5f, height * 0.5f, z }, { wall, height, sideLength }, palette.wall);

            // Front wall: two sections either side of the doorway, plus a lintel above it.
            const float doorWidth = house.doorSize.x;
            const float doorHeight = house.doorSize.y;
            const float doorLeft = x - doorWidth * 0.5f;
            const float doorRight = x + doorWidth * 0.5f;
            const float sectionWidth = doorLeft - left;
            AddSolidBox(world, { left + sectionWidth * 0.5f, height * 0.5f, front }, { sectionWidth, height, wall }, palette.wall);
            AddSolidBox(world, { doorRight + sectionWidth * 0.5f, height * 0.5f, front }, { sectionWidth, height, wall }, palette.wall);
            AddSolidBox(world, { x, (doorHeight + height) * 0.5f, front }, { doorWidth, height - doorHeight, wall }, palette.wall);

            // Floor: low enough to step onto.
            AddSolidBox(world, { x, house.floorThickness * 0.5f, z }, { width - 2.0f * wall, house.floorThickness, sideLength },
                        palette.floor);

            // Two sloped slabs form a gabled roof (out of reach, so not solid).
            const float pitch = house.roofPitchDegrees * DegreesToRadians;
            const float slabHalfRun = house.roofSlabLength * 0.5f * std::cos(pitch);
            const float slabCentreY = height + house.roofSlabLength * 0.5f * std::sin(pitch);
            const Vector3 slabSize{ house.roofSlabLength, house.roofSlabThickness, depth + house.roofOverhang };
            AddShape(world, { x - slabHalfRun, slabCentreY, z }, ShapeKind::Box, slabSize, palette.roof, { 0.0f, 0.0f, pitch });
            AddShape(world, { x + slabHalfRun, slabCentreY, z }, ShapeKind::Box, slabSize, palette.roof, { 0.0f, 0.0f, -pitch });

            // Door, hinged on the left side of the doorway and swinging inwards.
            const Vector3 doorSize{ doorWidth, doorHeight, house.doorThickness };
            const Vector3 panelOffset{ doorWidth * 0.5f, 0.0f, 0.0f };
            const EntityID door = world.CreateEntity();
            world.Transforms().Set(door, Transform{ { doorLeft, doorHeight * 0.5f, front } });
            world.Renderables().Set(door, ShapeRenderable{ ShapeKind::Box, doorSize, palette.door, panelOffset });
            world.Colliders().Set(door, Collider{ ColliderShape::Box, doorSize, panelOffset });
            world.Interactables().Set(door, Interactable{ InteractionKind::Door, DefaultInteractionTuning.doorReach });
            world.Doors().Set(door, Door{});

            // A chest against the back wall (with a 30 cm gap), with something in it.
            const ContainerPlacement chest{
                { x + house.chestOffsetX, house.floorThickness, back + wall * 0.5f + house.chestSize.z * 0.5f + 0.3f },
                house.chestSize,
                0.0f,
            };
            AddContainer(world, chest, palette.chest, { ChestContents.begin(), ChestContents.end() });
        }

        void AddAbandonedCar(World& world, const Car& car, const Palette& palette)
        {
            AddSolidBox(world, { car.position.x, car.bodyCentreY, car.position.y }, car.bodySize, palette.carBody, car.yaw);
            AddSolidBox(world, { car.position.x, car.cabinCentreY, car.position.y }, car.cabinSize, palette.carCabin, car.yaw);
        }

        bool IsInsideRect(float x, float z, Vector2 min, Vector2 max)
        {
            return x >= min.x && x <= max.x && z >= min.y && z <= max.y;
        }

        void AddForest(World& world, const Forest& forest, float groundSize)
        {
            const float halfExtent = groundSize * 0.5f - forest.edgeMargin;

            // Trunks are solid; branches are not, so the player can push under them.
            const Collider trunk{ ColliderShape::Cylinder,
                                  { forest.trunkDiameter, forest.trunkColliderHeight, forest.trunkDiameter },
                                  { 0.0f, forest.trunkColliderHeight * 0.5f, 0.0f } };

            std::mt19937 random(forest.seed); // Fixed seed: same forest every run
            std::uniform_real_distribution<float> position(-halfExtent, halfExtent);
            std::uniform_real_distribution<float> scale(forest.minScale, forest.maxScale);
            std::uniform_real_distribution<float> yaw(0.0f, 2.0f * std::numbers::pi_v<float>);
            std::uniform_int_distribution<std::size_t> variant(0, Models::FirTrees.size() - 1);

            std::vector<Vector2> placed;
            placed.reserve(static_cast<std::size_t>(forest.treeCount));

            for (int attempt = 0; attempt < forest.maxAttempts && static_cast<int>(placed.size()) < forest.treeCount; ++attempt)
            {
                const float x = position(random);
                const float z = position(random);

                const bool onRoad = std::abs(x) < forest.roadClearance;
                const bool inClearing = x * x + z * z < forest.clearingRadius * forest.clearingRadius;
                const bool nearFarmhouse = IsInsideRect(x, z, forest.farmhouseClearMin, forest.farmhouseClearMax);
                if (onRoad || inClearing || nearFarmhouse)
                {
                    continue;
                }

                bool tooClose = false;
                for (const Vector2& other : placed)
                {
                    const float dx = other.x - x;
                    const float dz = other.y - z;
                    if (dx * dx + dz * dz < forest.minSpacing * forest.minSpacing)
                    {
                        tooClose = true;
                        break;
                    }
                }
                if (tooClose)
                {
                    continue;
                }

                placed.push_back({ x, z });
                const EntityID tree = AddModel(world, Models::FirTrees[variant(random)], { x, TestSceneGroundHeight(x, z), z },
                                               yaw(random), scale(random));
                world.Colliders().Set(tree, trunk);
            }
        }

        // A kerb along the road edge: low enough to step up onto.
        void AddKerb(World& world, const Kerb& kerb, const Road& road)
        {
            const float length = kerb.maxZ - kerb.minZ;
            AddSolidBox(world, { road.width * 0.5f + kerb.width * 0.5f, kerb.height * 0.5f, (kerb.minZ + kerb.maxZ) * 0.5f },
                        { kerb.width, kerb.height, length }, kerb.color);
        }

        // Steps up to a platform. Each step is a solid block from the ground up,
        // laid out along the stairs' forward direction (-Z before yaw).
        void AddStairs(World& world, const Stairs& stairs)
        {
            for (int i = 0; i < stairs.risers - 1; ++i)
            {
                const float top = static_cast<float>(i + 1) * stairs.riserHeight;
                const Vector3 local{ 0.0f, top * 0.5f, -(static_cast<float>(i) + 0.5f) * stairs.treadDepth };
                AddSolidBox(world, Add(stairs.base, RotateYaw(local, stairs.yaw)), { stairs.width, top, stairs.treadDepth },
                            stairs.color, stairs.yaw);
            }

            const float platformTop = static_cast<float>(stairs.risers) * stairs.riserHeight;
            const float stepsDepth = static_cast<float>(stairs.risers - 1) * stairs.treadDepth;
            const Vector3 local{ 0.0f, platformTop * 0.5f, -(stepsDepth + stairs.platformSize.y * 0.5f) };
            AddSolidBox(world, Add(stairs.base, RotateYaw(local, stairs.yaw)),
                        { stairs.platformSize.x, platformTop, stairs.platformSize.y }, stairs.color, stairs.yaw);
        }

        void AddWorldEdges(World& world, float groundSize, float height)
        {
            const float half = groundSize * 0.5f;
            AddInvisibleWall(world, { 0.0f, height * 0.5f, -half - 0.5f }, { groundSize + 2.0f, height, 1.0f });
            AddInvisibleWall(world, { 0.0f, height * 0.5f, half + 0.5f }, { groundSize + 2.0f, height, 1.0f });
            AddInvisibleWall(world, { -half - 0.5f, height * 0.5f, 0.0f }, { 1.0f, height, groundSize + 2.0f });
            AddInvisibleWall(world, { half + 0.5f, height * 0.5f, 0.0f }, { 1.0f, height, groundSize + 2.0f });
        }
    }

    float TestSceneGroundHeight(float x, float z)
    {
        const Hill& hill = TestSceneData::TestScene.hill;
        const float dx = x - hill.centre.x;
        const float dz = z - hill.centre.y;
        return hill.height * std::exp(-(dx * dx + dz * dz) / (2.0f * hill.radius * hill.radius));
    }

    void BuildTestScene(World& world)
    {
        const Layout& layout = TestSceneData::TestScene;
        const Palette& palette = layout.palette;

        // Textured forest floor; its surface is at y = 0.
        AddModel(world, Models::ForestGround, { 0.0f, 0.0f, 0.0f });

        // Dirt road running north-south through the clearing (flat, so not solid).
        AddShape(world, { 0.0f, layout.road.thickness * 0.5f, 0.0f }, ShapeKind::Box,
                 { layout.road.width, layout.road.thickness, layout.groundSize }, palette.road);

        AddFarmhouse(world, layout.farmhouse, palette);
        AddAbandonedCar(world, layout.car, palette);
        AddForest(world, layout.forest, layout.groundSize);
        AddWorldEdges(world, layout.groundSize, layout.worldEdgeHeight);
        AddKerb(world, layout.kerb, layout.road);
        AddStairs(world, layout.stairs);

        // A supply crate by the road (empty), and a floating marker that shows the simulation is running.
        AddContainer(world, layout.supplyCrate, palette.crate, {});
        const EntityID marker = AddShape(world, layout.marker.position, ShapeKind::Box,
                                         { layout.marker.size, layout.marker.size, layout.marker.size }, palette.marker);
        world.Spins().Set(marker, Spin{ layout.marker.spin });

        CreatePlayer(world, layout.spawn.feet, layout.spawn.yaw);
    }
}
