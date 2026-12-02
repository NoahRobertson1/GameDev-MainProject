#pragma once

#include "world/ComponentStore.h"
#include "world/Components.h"
#include "world/Entity.h"
#include "world/EntityRegistry.h"
#include "world/Events.h"

#include <cstddef>
#include <vector>

namespace game
{
    // Owns every entity and component in the simulation. Rendering reads from
    // the World but never changes it.
    //
    // Only add components to entities that are alive; DestroyEntity() removes
    // all of an entity's components so none are left pointing at a dead ID.
    class World
    {
    public:
        World() = default;
        World(const World&) = delete;
        World& operator=(const World&) = delete;

        // Puts every entity and component back as they are in `other` (a
        // copy kept of the world as it was built), for loading a save onto.
        // The clock keeps going, and what was waiting to be heard or drawn
        // (sounds, impacts) is dropped.
        void ResetTo(const World& other);

        EntityID CreateEntity();
        bool DestroyEntity(EntityID entity);
        bool IsAlive(EntityID entity) const;
        std::size_t EntityCount() const;

        // Advances the simulation by one fixed step.
        void Update(float deltaSeconds);

        double GetSimulationTime() const;

        ComponentStore<Transform>& Transforms() { return transforms; }
        const ComponentStore<Transform>& Transforms() const { return transforms; }

        ComponentStore<ShapeRenderable>& Renderables() { return renderables; }
        const ComponentStore<ShapeRenderable>& Renderables() const { return renderables; }

        ComponentStore<ModelRenderable>& ModelRenderables() { return modelRenderables; }
        const ComponentStore<ModelRenderable>& ModelRenderables() const { return modelRenderables; }

        ComponentStore<Spin>& Spins() { return spins; }
        const ComponentStore<Spin>& Spins() const { return spins; }

        ComponentStore<ItemPickup>& ItemPickups() { return itemPickups; }
        const ComponentStore<ItemPickup>& ItemPickups() const { return itemPickups; }

        ComponentStore<Inventory>& Inventories() { return inventories; }
        const ComponentStore<Inventory>& Inventories() const { return inventories; }
        ComponentStore<Group>& Groups() { return groups; }
        const ComponentStore<Group>& Groups() const { return groups; }
        ComponentStore<GroupMember>& GroupMembers() { return groupMembers; }
        const ComponentStore<GroupMember>& GroupMembers() const { return groupMembers; }
        ComponentStore<StableId>& StableIds() { return stableIds; }
        const ComponentStore<StableId>& StableIds() const { return stableIds; }
        ComponentStore<Needs>& NeedsStore() { return needs; }
        const ComponentStore<Needs>& NeedsStore() const { return needs; }
        ComponentStore<ItemUse>& ItemUses() { return itemUses; }
        const ComponentStore<ItemUse>& ItemUses() const { return itemUses; }

        ComponentStore<SafeLocation>& SafeLocations() { return safeLocations; }
        const ComponentStore<SafeLocation>& SafeLocations() const { return safeLocations; }

        ComponentStore<Collider>& Colliders() { return colliders; }
        const ComponentStore<Collider>& Colliders() const { return colliders; }

        ComponentStore<PlayerController>& Players() { return players; }
        const ComponentStore<PlayerController>& Players() const { return players; }

        ComponentStore<Interactable>& Interactables() { return interactables; }
        const ComponentStore<Interactable>& Interactables() const { return interactables; }

        ComponentStore<Door>& Doors() { return doors; }
        const ComponentStore<Door>& Doors() const { return doors; }

        ComponentStore<Container>& Containers() { return containers; }
        const ComponentStore<Container>& Containers() const { return containers; }

        ComponentStore<Health>& Healths() { return healths; }
        const ComponentStore<Health>& Healths() const { return healths; }

        ComponentStore<Hitbox>& Hitboxes() { return hitboxes; }
        const ComponentStore<Hitbox>& Hitboxes() const { return hitboxes; }

        ComponentStore<PracticeTarget>& PracticeTargets() { return practiceTargets; }
        const ComponentStore<PracticeTarget>& PracticeTargets() const { return practiceTargets; }

        ComponentStore<Firearm>& Firearms() { return firearms; }
        const ComponentStore<Firearm>& Firearms() const { return firearms; }

        ComponentStore<CharacterBody>& Characters() { return characters; }
        const ComponentStore<CharacterBody>& Characters() const { return characters; }

        ComponentStore<WalkCircle>& WalkCircles() { return walkCircles; }
        const ComponentStore<WalkCircle>& WalkCircles() const { return walkCircles; }

        ComponentStore<BodyHealth>& BodyHealths() { return bodyHealths; }
        const ComponentStore<BodyHealth>& BodyHealths() const { return bodyHealths; }

        ComponentStore<Revives>& Revivals() { return revivals; }
        const ComponentStore<Revives>& Revivals() const { return revivals; }

        ComponentStore<Ragdoll>& Ragdolls() { return ragdolls; }
        const ComponentStore<Ragdoll>& Ragdolls() const { return ragdolls; }

        ComponentStore<NavAgent>& NavAgents() { return navAgents; }
        const ComponentStore<NavAgent>& NavAgents() const { return navAgents; }

        ComponentStore<Perception>& Perceptions() { return perceptions; }
        const ComponentStore<Perception>& Perceptions() const { return perceptions; }

        ComponentStore<Brain>& Brains() { return brains; }
        const ComponentStore<Brain>& Brains() const { return brains; }
        ComponentStore<SightScreen>& SightScreens() { return sightScreens; }
        const ComponentStore<SightScreen>& SightScreens() const { return sightScreens; }
        ComponentStore<Stalker>& Stalkers() { return stalkers; }
        const ComponentStore<Stalker>& Stalkers() const { return stalkers; }

        // Bullets in flight (src/combat/Ballistics moves them).
        std::vector<Projectile>& Projectiles() { return projectiles; }
        const std::vector<Projectile>& Projectiles() const { return projectiles; }

        // Spent cases, oldest first (src/combat/SpentCases moves them).
        std::vector<SpentCase>& SpentCases() { return spentCases; }
        const std::vector<SpentCase>& SpentCases() const { return spentCases; }

        // Sounds to play: queued by gameplay, taken by the audio system.
        void EmitSound(const SoundCue& cue) { soundCues.push_back(cue); }
        void EmitSound(std::string_view name, Vector3 position, float volume = 1.0f, bool attached = false);
        std::vector<SoundCue> TakeSoundCues();
        const std::vector<SoundCue>& PendingSoundCues() const { return soundCues; }

        // Noises others could hear, from the last NoiseMemorySeconds.
        static constexpr double NoiseMemorySeconds = 3.0;
        void EmitNoise(NoiseKind kind, Vector3 position, float radius, EntityID source = InvalidEntity);
        const std::vector<NoiseEvent>& Noises() const { return noises; }

        // What has happened, as the AI Director records it (see ai/Director):
        // the last EventMemorySeconds of it, oldest first.
        static constexpr double EventMemorySeconds = 600.0;
        WorldEvent& RecordEvent(WorldEventType type, Vector3 location, EntityID source = InvalidEntity, EntityID subject = InvalidEntity,
                                float radius = 0.0f);
        const std::vector<WorldEvent>& WorldEvents() const { return worldEvents; }
        std::vector<WorldEvent>& WorldEvents() { return worldEvents; }
        DirectorState& Director() { return director; }
        const DirectorState& Director() const { return director; }

        // Bullet impacts: queued by ballistics, taken by the renderer's effects.
        void EmitImpact(const ImpactEvent& impact) { impacts.push_back(impact); }
        std::vector<ImpactEvent> TakeImpacts();
        const std::vector<ImpactEvent>& PendingImpacts() const { return impacts; }

        // The player entity, or InvalidEntity if there is none.
        EntityID FindPlayer() const;

    private:
        void UpdateSpins(float deltaSeconds);

        EntityRegistry registry;

        // When adding a component store, also add it to DestroyEntity().
        ComponentStore<Transform> transforms;
        ComponentStore<ShapeRenderable> renderables;
        ComponentStore<ModelRenderable> modelRenderables;
        ComponentStore<Spin> spins;
        ComponentStore<ItemPickup> itemPickups;
        ComponentStore<Inventory> inventories;
        ComponentStore<Needs> needs;
        ComponentStore<StableId> stableIds;
        ComponentStore<Group> groups;
        ComponentStore<GroupMember> groupMembers;
        ComponentStore<ItemUse> itemUses;
        ComponentStore<SafeLocation> safeLocations;
        ComponentStore<Collider> colliders;
        ComponentStore<PlayerController> players;
        ComponentStore<Interactable> interactables;
        ComponentStore<Door> doors;
        ComponentStore<Container> containers;
        ComponentStore<Health> healths;
        ComponentStore<Hitbox> hitboxes;
        ComponentStore<PracticeTarget> practiceTargets;
        ComponentStore<Firearm> firearms;
        ComponentStore<CharacterBody> characters;
        ComponentStore<WalkCircle> walkCircles;
        ComponentStore<BodyHealth> bodyHealths;
        ComponentStore<Revives> revivals;
        ComponentStore<Ragdoll> ragdolls;
        ComponentStore<NavAgent> navAgents;
        ComponentStore<Perception> perceptions;
        ComponentStore<Brain> brains;
        ComponentStore<Stalker> stalkers;
        ComponentStore<SightScreen> sightScreens;

        std::vector<Projectile> projectiles;
        std::vector<SpentCase> spentCases;
        std::vector<SoundCue> soundCues;
        std::vector<NoiseEvent> noises;
        std::vector<WorldEvent> worldEvents;
        DirectorState director;
        std::vector<ImpactEvent> impacts;

        double simulationTime = 0.0;
    };
}
