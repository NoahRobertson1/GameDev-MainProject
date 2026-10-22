#pragma once

#include "world/ComponentStore.h"
#include "world/Components.h"
#include "world/Entity.h"
#include "world/EntityRegistry.h"

#include <cstddef>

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
        ComponentStore<SafeLocation> safeLocations;
        ComponentStore<Collider> colliders;
        ComponentStore<PlayerController> players;
        ComponentStore<Interactable> interactables;
        ComponentStore<Door> doors;
        ComponentStore<Container> containers;

        double simulationTime = 0.0;
    };
}
