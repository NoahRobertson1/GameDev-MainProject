#include "world/RegionBuilder.h"

#include "data/InteractionTuning.h"
#include "world/EntityFactory.h"
#include "world/RegionLoader.h"
#include "world/Scatter.h"
#include "world/World.h"

#include <cmath>

namespace game
{
    namespace
    {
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

        void SetModelCollider(World& world, EntityID entity, const AssetCatalogue& catalogue, const std::string& model)
        {
            if (const ModelDefinition* definition = FindModel(catalogue, model); definition != nullptr && definition->collider)
            {
                world.Colliders().Set(entity, *definition->collider);
            }
        }

        EntityID AddModel(World& world, const std::string& model, Vector3 position, Vector3 rotation, float scale)
        {
            const EntityID entity = world.CreateEntity();
            world.Transforms().Set(entity, Transform{ position, rotation, { scale, scale, scale } });
            world.ModelRenderables().Set(entity, ModelRenderable{ ModelIdFromName(model) });
            return entity;
        }

        // A box-shaped container (crate, chest) with a lid hinged along its
        // back edge. The front faces +Z before yaw is applied.
        void AddContainer(World& world, Vector3 base, Vector3 size, float yaw, Color color, std::vector<ItemStack> contents)
        {
            const EntityID body = world.CreateEntity();
            world.Transforms().Set(body, Transform{ Add(base, { 0.0f, size.y * 0.5f, 0.0f }), { 0.0f, yaw, 0.0f } });
            world.Renderables().Set(body, ShapeRenderable{ ShapeKind::Box, size, color });
            world.Colliders().Set(body, Collider{ ColliderShape::Box, size });
            world.Interactables().Set(body, Interactable{ InteractionKind::Container, DefaultInteractionTuning.containerReach });

            constexpr float LidThickness = 0.06f;
            constexpr float LidOverhang = 0.04f;
            const EntityID lid = world.CreateEntity();
            const Vector3 hinge = Add(base, RotateYaw({ 0.0f, size.y, -size.z * 0.5f }, yaw));
            world.Transforms().Set(lid, Transform{ hinge, { 0.0f, yaw, 0.0f } });
            world.Renderables().Set(lid, ShapeRenderable{ ShapeKind::Box,
                                                          { size.x + LidOverhang, LidThickness, size.z + LidOverhang },
                                                          color,
                                                          { 0.0f, LidThickness * 0.5f, size.z * 0.5f } });

            Container container;
            container.lid = lid;
            container.contents = std::move(contents);
            world.Containers().Set(body, std::move(container));
        }

        // A door hinged at `hinge` (the bottom of its hinge edge); the panel
        // extends along +X before yaw is applied.
        void AddDoor(World& world, Vector3 hinge, Vector3 size, float yaw, Color color, float openAngle)
        {
            const Vector3 panelOffset{ size.x * 0.5f, 0.0f, 0.0f };
            const EntityID door = world.CreateEntity();
            world.Transforms().Set(door, Transform{ Add(hinge, { 0.0f, size.y * 0.5f, 0.0f }), { 0.0f, yaw, 0.0f } });
            world.Renderables().Set(door, ShapeRenderable{ ShapeKind::Box, size, color, panelOffset });
            Collider collider{ ColliderShape::Box, size, panelOffset };
            collider.movable = true;
            world.Colliders().Set(door, collider);
            world.Interactables().Set(door, Interactable{ InteractionKind::Door, DefaultInteractionTuning.doorReach });

            Door state;
            state.closedYaw = yaw;
            if (openAngle != 0.0f)
            {
                state.openAngle = openAngle;
            }
            world.Doors().Set(door, state);
        }

        std::size_t BuildLocation(World& world, const LocationPlacement& placement, const AssetCatalogue& catalogue,
                                  const Terrain& terrain)
        {
            const Vector3 origin{ placement.position.x, terrain.Height(placement.position.x, placement.position.y), placement.position.y };
            const float yaw = placement.yaw;

            for (const LocationObject& object : placement.location.objects)
            {
                const Vector3 position = Add(origin, RotateYaw(object.position, yaw));
                const Vector3 rotation{ object.rotation.x, object.rotation.y + yaw, object.rotation.z };

                switch (object.type)
                {
                case LocationObjectType::Box:
                {
                    const EntityID entity = world.CreateEntity();
                    world.Transforms().Set(entity, Transform{ position, rotation });
                    world.Renderables().Set(entity, ShapeRenderable{ ShapeKind::Box, object.size, object.color });
                    if (object.solid)
                    {
                        world.Colliders().Set(entity, Collider{ ColliderShape::Box, object.size });
                    }
                    break;
                }
                case LocationObjectType::Model:
                {
                    const EntityID entity = AddModel(world, object.model, position, rotation, object.scale);
                    if (object.solid)
                    {
                        SetModelCollider(world, entity, catalogue, object.model);
                    }
                    break;
                }
                case LocationObjectType::Door:
                    AddDoor(world, position, object.size, rotation.y, object.color, object.openAngle);
                    break;
                case LocationObjectType::Container:
                    AddContainer(world, position, object.size, rotation.y, object.color, object.contents);
                    break;
                }
            }
            return placement.location.objects.size();
        }

        void AddInvisibleWall(World& world, Vector3 centre, Vector3 size)
        {
            const EntityID entity = world.CreateEntity();
            world.Transforms().Set(entity, Transform{ centre });
            world.Colliders().Set(entity, Collider{ ColliderShape::Box, size });
        }

        void AddPlayableAreaWalls(World& world, const RegionDefinition& region, const Terrain& terrain)
        {
            // Tall enough to cover the terrain from its lowest to its highest point.
            const float bottom = terrain.MinHeight() - 10.0f;
            const float top = terrain.MaxHeight() + 10.0f;
            const float height = top - bottom;
            const float y = (top + bottom) * 0.5f;
            const Vector2 min = region.playableMin;
            const Vector2 max = region.playableMax;
            const float width = max.x - min.x + 2.0f;
            const float depth = max.y - min.y + 2.0f;
            const float midX = (min.x + max.x) * 0.5f;
            const float midZ = (min.y + max.y) * 0.5f;
            AddInvisibleWall(world, { midX, y, min.y - 0.5f }, { width, height, 1.0f });
            AddInvisibleWall(world, { midX, y, max.y + 0.5f }, { width, height, 1.0f });
            AddInvisibleWall(world, { min.x - 0.5f, y, midZ }, { 1.0f, height, depth });
            AddInvisibleWall(world, { max.x + 0.5f, y, midZ }, { 1.0f, height, depth });
        }
    }

    RegionBuildStats BuildRegion(World& world, const RegionDefinition& region, const AssetCatalogue& catalogue,
                                 const Terrain& terrain)
    {
        RegionBuildStats stats;
        for (const LocationPlacement& placement : region.locations)
        {
            stats.locationObjects += BuildLocation(world, placement, catalogue, terrain);
        }

        stats.scatteredPerRule.assign(region.scatter.rules.size(), 0);
        for (const ScatterPlacement& placement : ScatterObjects(region, terrain))
        {
            const EntityID entity = AddModel(world, placement.model, placement.position, placement.rotation, placement.scale);
            SetModelCollider(world, entity, catalogue, placement.model);
            ++stats.scatteredPerRule[placement.rule];
            ++stats.scatteredObjects;
        }

        AddPlayableAreaWalls(world, region, terrain);

        const Vector2 spawn = region.spawnPosition;
        CreatePlayer(world, { spawn.x, terrain.Height(spawn.x, spawn.y), spawn.y }, region.spawnYaw);
        return stats;
    }
}
