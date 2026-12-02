#include "world/World.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <utility>

namespace game
{
    namespace
    {
        constexpr float TwoPi = 2.0f * std::numbers::pi_v<float>;

        // Keeps accumulated angles in [-pi, pi] so they never lose precision.
        float WrapAngle(float radians)
        {
            return std::remainder(radians, TwoPi);
        }
    }

    EntityID World::CreateEntity()
    {
        return registry.Create();
    }

    void World::ResetTo(const World& other)
    {
        if (&other == this)
        {
            return;
        }
        const double now = simulationTime;
        // Every member is copied (the copy operations are only hidden to
        // stop worlds being copied by accident).
        registry = other.registry;
        transforms = other.transforms;
        renderables = other.renderables;
        modelRenderables = other.modelRenderables;
        spins = other.spins;
        itemPickups = other.itemPickups;
        inventories = other.inventories;
        needs = other.needs;
        itemUses = other.itemUses;
        stableIds = other.stableIds;
        groups = other.groups;
        groupMembers = other.groupMembers;
        safeLocations = other.safeLocations;
        colliders = other.colliders;
        players = other.players;
        interactables = other.interactables;
        doors = other.doors;
        containers = other.containers;
        healths = other.healths;
        hitboxes = other.hitboxes;
        practiceTargets = other.practiceTargets;
        firearms = other.firearms;
        characters = other.characters;
        walkCircles = other.walkCircles;
        bodyHealths = other.bodyHealths;
        revivals = other.revivals;
        ragdolls = other.ragdolls;
        navAgents = other.navAgents;
        perceptions = other.perceptions;
        brains = other.brains;
        stalkers = other.stalkers;
        sightScreens = other.sightScreens;
        projectiles = other.projectiles;
        spentCases = other.spentCases;
        worldEvents = other.worldEvents;
        director = other.director;
        soundCues.clear();
        noises.clear();
        impacts.clear();
        simulationTime = now;
    }

    bool World::DestroyEntity(EntityID entity)
    {
        if (!registry.Destroy(entity))
        {
            return false;
        }

        const std::initializer_list<IComponentStore*> stores{
            &transforms, &renderables, &modelRenderables, &spins, &itemPickups, &inventories, &needs, &itemUses, &stableIds, &groups, &groupMembers, &safeLocations,
            &colliders, &players, &interactables, &doors, &containers, &healths, &hitboxes, &practiceTargets,
            &firearms, &characters, &walkCircles, &bodyHealths, &revivals, &ragdolls, &navAgents, &perceptions, &brains,
            &stalkers, &sightScreens,
        };
        for (IComponentStore* store : stores)
        {
            store->Remove(entity);
        }
        return true;
    }

    bool World::IsAlive(EntityID entity) const
    {
        return registry.IsAlive(entity);
    }

    std::size_t World::EntityCount() const
    {
        return registry.Count();
    }

    void World::Update(float deltaSeconds)
    {
        UpdateSpins(deltaSeconds);
        simulationTime += deltaSeconds;
        std::erase_if(noises, [&](const NoiseEvent& noise) { return simulationTime - noise.time > NoiseMemorySeconds; });
        std::erase_if(worldEvents, [&](const WorldEvent& event) { return simulationTime - event.time > EventMemorySeconds; });
    }

    void World::EmitSound(std::string_view name, Vector3 position, float volume, bool attached)
    {
        SoundCue cue;
        cue.sound = SoundIdFromName(name);
        cue.position = position;
        cue.volume = volume;
        cue.attached = attached;
        soundCues.push_back(cue);
    }

    std::vector<SoundCue> World::TakeSoundCues()
    {
        return std::exchange(soundCues, {});
    }

    void World::EmitNoise(NoiseKind kind, Vector3 position, float radius, EntityID source)
    {
        noises.push_back(NoiseEvent{ kind, position, radius, source, simulationTime });
    }

    WorldEvent& World::RecordEvent(WorldEventType type, Vector3 location, EntityID source, EntityID subject, float radius)
    {
        worldEvents.push_back(WorldEvent{ type, location, source, subject, simulationTime, radius });
        return worldEvents.back();
    }

    std::vector<ImpactEvent> World::TakeImpacts()
    {
        return std::exchange(impacts, {});
    }

    EntityID World::FindPlayer() const
    {
        const auto entities = players.Entities();
        return entities.empty() ? InvalidEntity : entities.front();
    }

    double World::GetSimulationTime() const
    {
        return simulationTime;
    }

    void World::UpdateSpins(float deltaSeconds)
    {
        spins.ForEach([&](EntityID entity, const Spin& spin) {
            Transform* transform = transforms.Get(entity);
            if (transform == nullptr)
            {
                return;
            }

            transform->rotation.x = WrapAngle(transform->rotation.x + spin.angularVelocity.x * deltaSeconds);
            transform->rotation.y = WrapAngle(transform->rotation.y + spin.angularVelocity.y * deltaSeconds);
            transform->rotation.z = WrapAngle(transform->rotation.z + spin.angularVelocity.z * deltaSeconds);
        });
    }
}
