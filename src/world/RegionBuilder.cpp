#include "world/RegionBuilder.h"

#include "data/InteractionTuning.h"
#include "world/EntityFactory.h"
#include "world/RegionLoader.h"
#include "world/Scatter.h"
#include "world/World.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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

        void SetModelCollider(World& world, EntityID entity, const AssetCatalogue& catalogue, const std::string& model,
                              std::optional<SurfaceMaterial> material = std::nullopt)
        {
            if (const ModelDefinition* definition = FindModel(catalogue, model); definition != nullptr && definition->collider)
            {
                Collider collider = *definition->collider;
                collider.material = material.value_or(collider.material);
                world.Colliders().Set(entity, collider);
            }
            if (const ModelDefinition* definition = FindModel(catalogue, model); definition != nullptr && definition->screenRadius > 0.0f)
            {
                world.SightScreens().Set(entity, SightScreen{ definition->screenRadius, definition->screenHeight });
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
        // back edge; `size` is the body without the lid. The front faces +Z
        // before yaw is applied. Drawn as boxes, or with `model` for the body
        // (origin: the middle of its bottom) and `model`_lid for the lid, whose
        // origin is its hinge. The hinge is at `hinge` (relative to the base),
        // by default the middle of the body's top back edge.
        EntityID AddContainer(World& world, Vector3 base, Vector3 size, float yaw, Color color, std::vector<ItemStack> contents,
                          const std::string& model, std::optional<Vector3> hingeOffset, SurfaceMaterial material)
        {
            const EntityID body = world.CreateEntity();
            const Vector3 half{ 0.0f, size.y * 0.5f, 0.0f };
            if (model.empty())
            {
                world.Transforms().Set(body, Transform{ Add(base, half), { 0.0f, yaw, 0.0f } });
                world.Renderables().Set(body, ShapeRenderable{ ShapeKind::Box, size, color });
                world.Colliders().Set(body, Collider{ ColliderShape::Box, size, {}, material });
            }
            else
            {
                world.Transforms().Set(body, Transform{ base, { 0.0f, yaw, 0.0f } });
                world.ModelRenderables().Set(body, ModelRenderable{ ModelIdFromName(model) });
                world.Colliders().Set(body, Collider{ ColliderShape::Box, size, half, material });
            }
            world.Interactables().Set(body, Interactable{ InteractionKind::Container, DefaultInteractionTuning.containerReach });

            constexpr float LidThickness = 0.06f;
            constexpr float LidOverhang = 0.04f;
            const EntityID lid = world.CreateEntity();
            const Vector3 hinge = Add(base, RotateYaw(hingeOffset.value_or(Vector3{ 0.0f, size.y, -size.z * 0.5f }), yaw));
            world.Transforms().Set(lid, Transform{ hinge, { 0.0f, yaw, 0.0f } });
            if (model.empty())
            {
                world.Renderables().Set(lid, ShapeRenderable{ ShapeKind::Box,
                                                              { size.x + LidOverhang, LidThickness, size.z + LidOverhang },
                                                              color,
                                                              { 0.0f, LidThickness * 0.5f, size.z * 0.5f } });
            }
            else
            {
                world.ModelRenderables().Set(lid, ModelRenderable{ ModelIdFromName(model + "_lid") });
            }

            Container container;
            container.lid = lid;
            container.contents = std::move(contents);
            world.Containers().Set(body, std::move(container));
            return body;
        }

        // A door hinged at `hinge` (the bottom of its hinge edge); the panel
        // extends along +X before yaw is applied. Drawn as a box, or with
        // `model`, whose origin is the middle of its hinge edge.
        EntityID AddDoor(World& world, Vector3 hinge, Vector3 size, float yaw, Color color, float openAngle, const std::string& model,
                     SurfaceMaterial material, const std::string& lock)
        {
            const Vector3 panelOffset{ size.x * 0.5f, 0.0f, 0.0f };
            const EntityID door = world.CreateEntity();
            world.Transforms().Set(door, Transform{ Add(hinge, { 0.0f, size.y * 0.5f, 0.0f }), { 0.0f, yaw, 0.0f } });
            if (model.empty())
            {
                world.Renderables().Set(door, ShapeRenderable{ ShapeKind::Box, size, color, panelOffset });
            }
            else
            {
                world.ModelRenderables().Set(door, ModelRenderable{ ModelIdFromName(model) });
            }
            Collider collider{ ColliderShape::Box, size, panelOffset, material };
            collider.movable = true;
            world.Colliders().Set(door, collider);
            world.Interactables().Set(door, Interactable{ InteractionKind::Door, DefaultInteractionTuning.doorReach });

            Door state;
            state.closedYaw = yaw;
            state.key = lock.empty() ? InvalidItem : ItemIdFromName(lock);
            if (openAngle != 0.0f)
            {
                state.openAngle = openAngle;
            }
            world.Doors().Set(door, state);
            return door;
        }

        // The name a location placed in the region goes by in saves: its
        // file's name ("farmhouse"), numbered if the file is placed again.
        std::string PlacementName(const RegionDefinition& region, std::size_t index)
        {
            const std::string stem = std::filesystem::path(region.locations[index].file).stem().string();
            int before = 0;
            for (std::size_t i = 0; i < index; ++i)
            {
                before += region.locations[i].file == region.locations[index].file ? 1 : 0;
            }
            return before == 0 ? stem : stem + "#" + std::to_string(before + 1);
        }

        std::size_t BuildLocation(World& world, const LocationPlacement& placement, const std::string& placementName,
                                  const AssetCatalogue& catalogue, const Terrain& terrain,
                                  const PracticeTargetDefinition& targetDefinition)
        {
            // What saves keep track of is named the same way every time: its
            // own "id", or its type and number in the location.
            int doors = 0;
            int containers = 0;
            int characters = 0;
            int rests = 0;
            std::vector<std::pair<std::string, EntityID>> groups; // The location's groups so far, by name
            // The scavenger joins its group (made the first time it is named).
            const auto join = [&](EntityID entity, const LocationObject& object, Vector3 at) {
                const std::string groupName = object.group.empty() ? placementName : placementName + ":" + object.group;
                auto found = std::find_if(groups.begin(), groups.end(), [&](const auto& group) { return group.first == groupName; });
                if (found == groups.end())
                {
                    const EntityID group = world.CreateEntity();
                    Group made;
                    made.name = groupName;
                    made.home = at;
                    made.objective = at;
                    world.Groups().Set(group, std::move(made));
                    world.StableIds().Set(group, StableId{ placementName + "/group:" + (object.group.empty() ? "all" : object.group) });
                    groups.emplace_back(groupName, group);
                    found = groups.end() - 1;
                }
                GroupRole role = GroupRole::Rifleman;
                GroupRoleFromString(object.role, role);
                Group& group = *world.Groups().Get(found->second);
                group.members.push_back(entity);
                if (role == GroupRole::Leader || group.leader == InvalidEntity)
                {
                    group.leader = group.leader != InvalidEntity && role != GroupRole::Leader ? group.leader : entity;
                }
                world.GroupMembers().Set(entity, GroupMember{ found->second, role });
            };
            const auto name = [&](EntityID entity, const LocationObject& object, const char* type, int& count) {
                ++count;
                world.StableIds().Set(entity, StableId{ placementName + "/" + (object.id.empty() ? type + std::to_string(count) : object.id) });
            };
            const Vector3 origin{ placement.position.x, terrain.Height(placement.position.x, placement.position.y), placement.position.y };
            const float yaw = placement.yaw;

            for (const LocationObject& object : placement.location.objects)
            {
                Vector3 position = Add(origin, RotateYaw(object.position, yaw));
                if (object.onGround)
                {
                    position.y = terrain.Height(position.x, position.z) + object.position.y;
                }
                const Vector3 rotation{ object.rotation.x, object.rotation.y + yaw, object.rotation.z };
                const SurfaceMaterial material = object.material.value_or(SurfaceMaterial::Wood);

                switch (object.type)
                {
                case LocationObjectType::Box:
                {
                    const EntityID entity = world.CreateEntity();
                    world.Transforms().Set(entity, Transform{ position, rotation });
                    if (object.visible)
                    {
                        world.Renderables().Set(entity, ShapeRenderable{ ShapeKind::Box, object.size, object.color });
                    }
                    if (object.solid)
                    {
                        world.Colliders().Set(entity, Collider{ ColliderShape::Box, object.size, {}, material });
                    }
                    break;
                }
                case LocationObjectType::Model:
                {
                    const EntityID entity = AddModel(world, object.model, position, rotation, object.scale);
                    if (object.solid)
                    {
                        SetModelCollider(world, entity, catalogue, object.model, object.material);
                    }
                    break;
                }
                case LocationObjectType::Door:
                    name(AddDoor(world, position, object.size, rotation.y, object.color, object.openAngle, object.model, material,
                                 object.lock),
                         object, "door", doors);
                    break;
                case LocationObjectType::Interior:
                    break; // Nothing is made of it (see RegionInteriors)
                case LocationObjectType::Light:
                    break; // Nor of this: the renderer has them (see RegionLights)
                case LocationObjectType::Container:
                {
                    // Its slots: what it holds, then empty ones.
                    std::vector<ItemStack> contents;
                    for (const auto& [key, quantity] : object.contents)
                    {
                        contents.push_back({ ItemIdFromName(key), quantity });
                    }
                    const int slots = object.slots > 0 ? object.slots : DefaultInteractionTuning.containerSlots;
                    contents.resize(std::max(contents.size(), static_cast<std::size_t>(slots)));
                    name(AddContainer(world, position, object.size, rotation.y, object.color, std::move(contents), object.model,
                                      object.hinge, material),
                         object, "container", containers);
                    break;
                }
                case LocationObjectType::Target:
                    CreatePracticeTarget(world, position, rotation.y, targetDefinition);
                    break;
                case LocationObjectType::Rest:
                {
                    // Somewhere to rest (a cot): solid, looked at to save, a safe location round it.
                    const EntityID entity = world.CreateEntity();
                    const Vector3 half{ 0.0f, object.size.y * 0.5f, 0.0f };
                    if (object.model.empty())
                    {
                        world.Transforms().Set(entity, Transform{ Add(position, half), { 0.0f, rotation.y, 0.0f } });
                        world.Renderables().Set(entity, ShapeRenderable{ ShapeKind::Box, object.size, object.color });
                        world.Colliders().Set(entity, Collider{ ColliderShape::Box, object.size, {}, material });
                    }
                    else
                    {
                        world.Transforms().Set(entity, Transform{ position, { 0.0f, rotation.y, 0.0f } });
                        world.ModelRenderables().Set(entity, ModelRenderable{ ModelIdFromName(object.model) });
                        world.Colliders().Set(entity, Collider{ ColliderShape::Box, object.size, half, material });
                    }
                    world.Interactables().Set(entity, Interactable{ InteractionKind::Rest, DefaultInteractionTuning.restReach });
                    world.SafeLocations().Set(entity, SafeLocation{ object.radius });
                    name(entity, object, "rest", rests);
                    break;
                }
                case LocationObjectType::Item:
                {
                    // Its model and size come once the items are loaded (see items/Items).
                    const EntityID entity = CreateItemPickup(world, position, ItemStack{ ItemIdFromName(object.item), object.quantity });
                    world.Transforms().Get(entity)->rotation = rotation;
                    break;
                }
                case LocationObjectType::Character:
                {
                    const EntityID entity = world.CreateEntity();
                    world.Transforms().Set(entity, Transform{ position });
                    name(entity, object, "character", characters);
                    CharacterBody body;
                    body.character = ModelIdFromName(object.model);
                    body.yaw = rotation.y;
                    body.previousYaw = rotation.y;
                    body.previousPosition = position;
                    body.crouch = object.crouched ? 1.0f : 0.0f;
                    body.corpse = object.dead;
                    body.animator.armed = object.armed; // Given its rifle once the weapons are loaded
                    world.Characters().Set(entity, body);
                    if (!object.patrol.empty() || object.enemy)
                    {
                        // Its own way round the patrol, from where it stands.
                        NavAgent agent;
                        agent.running = object.run;
                        agent.crouched = object.crouched;
                        agent.route.push_back(position);
                        for (const Vector2 point : object.patrol)
                        {
                            Vector3 at = Add(origin, RotateYaw({ point.x, 0.0f, point.y }, yaw));
                            at.y = terrain.Height(at.x, at.z);
                            agent.route.push_back(at);
                        }
                        agent.routeIndex = 1;
                        if (object.patrol.empty())
                        {
                            agent.route.clear(); // Wanders instead
                        }
                        world.NavAgents().Set(entity, agent);
                        if (object.enemy)
                        {
                            // A scavenger: given its definition (and rifle) once enemies.json is loaded.
                            Brain brain;
                            brain.home = position;
                            brain.route = agent.route;
                            brain.randomState = (0x6C8E9CF5u ^ (static_cast<std::uint32_t>(entity) * 2654435761u)) | 1u;
                            world.Brains().Set(entity, brain);
                            join(entity, object, position);
                        }
                    }
                    else if (object.walkRadius > 0.0f && object.walkSpeed > 0.0f)
                    {
                        // The circle passes through where it is placed, centred to its left.
                        const Vector3 left{ std::cos(rotation.y), 0.0f, -std::sin(rotation.y) };
                        world.WalkCircles().Set(entity, WalkCircle{ Add(position, { left.x * object.walkRadius, 0.0f, left.z * object.walkRadius }),
                                                                    object.walkRadius, object.walkSpeed,
                                                                    std::atan2(-left.x, -left.z) });
                    }
                    break;
                }
                }
            }
            // The round the location's own group walks (its home, then each stop).
            const auto ownGroup = std::find_if(groups.begin(), groups.end(), [&](const auto& group) { return group.first == placementName; });
            if (ownGroup != groups.end())
            {
                Group& group = *world.Groups().Get(ownGroup->second);
                group.route.push_back(group.home);
                for (const Vector2 stop : placement.route)
                {
                    group.route.push_back({ stop.x, terrain.Height(stop.x, stop.y), stop.y });
                }
                group.stopWait = placement.routeWait;
            }
            return placement.location.objects.size();
        }

        void AddInvisibleWall(World& world, Vector3 centre, Vector3 size)
        {
            const EntityID entity = world.CreateEntity();
            world.Transforms().Set(entity, Transform{ centre });
            Collider collider{ ColliderShape::Box, size };
            collider.playerOnly = true; // Bullets and sight lines pass through the edge of the map
            world.Colliders().Set(entity, collider);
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

    std::vector<InteriorVolume> RegionInteriors(const RegionDefinition& region, const Terrain& terrain)
    {
        std::vector<InteriorVolume> interiors;
        for (std::size_t i = 0; i < region.locations.size(); ++i)
        {
            const LocationPlacement& placement = region.locations[i];
            const Vector3 origin{ placement.position.x, terrain.Height(placement.position.x, placement.position.y), placement.position.y };
            int count = 0;
            for (const LocationObject& object : placement.location.objects)
            {
                if (object.type != LocationObjectType::Interior)
                {
                    continue;
                }
                ++count;
                InteriorVolume interior;
                interior.name = PlacementName(region, i) + "/" + (object.id.empty() ? "interior" + std::to_string(count) : object.id);
                interior.centre = Add(origin, RotateYaw(object.position, placement.yaw));
                interior.size = object.size;
                interior.yaw = placement.yaw + object.rotation.y;
                interiors.push_back(std::move(interior));
            }
        }
        return interiors;
    }

    std::vector<LightSource> RegionLights(const RegionDefinition& region, const Terrain& terrain)
    {
        std::vector<LightSource> lights;
        for (const LocationPlacement& placement : region.locations)
        {
            const Vector3 origin{ placement.position.x, terrain.Height(placement.position.x, placement.position.y), placement.position.y };
            for (const LocationObject& object : placement.location.objects)
            {
                if (object.type != LocationObjectType::Light)
                {
                    continue;
                }
                LightSource light;
                light.position = Add(origin, RotateYaw(object.position, placement.yaw));
                if (object.onGround)
                {
                    light.position.y = terrain.Height(light.position.x, light.position.z) + object.position.y;
                }
                light.color = object.color;
                light.range = object.lightRange;
                light.intensity = object.lightIntensity;
                light.spot = object.lightDirection.has_value();
                if (light.spot)
                {
                    const Vector3 turned = RotateYaw(*object.lightDirection, placement.yaw);
                    const float length = std::sqrt(turned.x * turned.x + turned.y * turned.y + turned.z * turned.z);
                    light.direction = length > 1e-4f ? Vector3{ turned.x / length, turned.y / length, turned.z / length }
                                                     : Vector3{ 0.0f, -1.0f, 0.0f };
                }
                light.cone = object.lightCone;
                light.flicker = object.lightFlicker;
                light.glow = object.lightGlow;
                light.fire = object.lightFire;
                if (light.fire > 0.0f && light.flicker <= 0.0f)
                {
                    light.flicker = 0.5f; // A fire's light is never still
                }
                lights.push_back(light);
            }
        }
        return lights;
    }

    bool Inside(const InteriorVolume& interior, Vector3 feet)
    {
        const Vector3 local = RotateYaw({ feet.x - interior.centre.x, 0.0f, feet.z - interior.centre.z }, -interior.yaw);
        return std::fabs(local.x) <= interior.size.x * 0.5f && std::fabs(local.z) <= interior.size.z * 0.5f &&
               feet.y >= interior.centre.y - 0.6f && feet.y <= interior.centre.y + interior.size.y;
    }

    RegionBuildStats BuildRegion(World& world, const RegionDefinition& region, const AssetCatalogue& catalogue,
                                 const Terrain& terrain, const PracticeTargetDefinition& target)
    {
        RegionBuildStats stats;
        for (std::size_t i = 0; i < region.locations.size(); ++i)
        {
            stats.locationObjects += BuildLocation(world, region.locations[i], PlacementName(region, i), catalogue, terrain, target);
        }

        stats.scatteredPerRule.assign(region.scatter.rules.size(), 0);
        for (const ScatterPlacement& placement : ScatterObjects(region, terrain))
        {
            const EntityID entity = AddModel(world, placement.model, placement.position, placement.rotation, placement.scale);
            world.ModelRenderables().Get(entity)->fixed = true;
            SetModelCollider(world, entity, catalogue, placement.model);
            ++stats.scatteredPerRule[placement.rule];
            ++stats.scatteredObjects;
        }

        AddPlayableAreaWalls(world, region, terrain);

        const Vector2 spawn = region.spawnPosition;
        CreatePlayer(world, { spawn.x, terrain.Height(spawn.x, spawn.y), spawn.y }, region.spawnYaw);

        if (region.hasStalker)
        {
            // The Stalker: a person like any other, unarmed, finding its own way (see ai/Stalker).
            const Vector3 at{ region.stalkerPosition.x, terrain.Height(region.stalkerPosition.x, region.stalkerPosition.y),
                              region.stalkerPosition.y };
            const EntityID entity = world.CreateEntity();
            world.Transforms().Set(entity, Transform{ at });
            world.StableIds().Set(entity, StableId{ "stalker" });
            CharacterBody body;
            body.character = ModelIdFromName(region.stalkerModel);
            body.previousPosition = at;
            world.Characters().Set(entity, body);
            world.NavAgents().Set(entity, NavAgent{});
            world.Stalkers().Set(entity, Stalker{});
        }
        return stats;
    }
}
