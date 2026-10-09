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

        ComponentStore<Spin>& Spins() { return spins; }
        const ComponentStore<Spin>& Spins() const { return spins; }

        ComponentStore<ItemPickup>& ItemPickups() { return itemPickups; }
        const ComponentStore<ItemPickup>& ItemPickups() const { return itemPickups; }

        ComponentStore<SafeLocation>& SafeLocations() { return safeLocations; }
        const ComponentStore<SafeLocation>& SafeLocations() const { return safeLocations; }

    private:
        void UpdateSpins(float deltaSeconds);

        EntityRegistry registry;

        // When adding a component store, also add it to DestroyEntity().
        ComponentStore<Transform> transforms;
        ComponentStore<ShapeRenderable> renderables;
        ComponentStore<Spin> spins;
        ComponentStore<ItemPickup> itemPickups;
        ComponentStore<SafeLocation> safeLocations;

        double simulationTime = 0.0;
    };
}
