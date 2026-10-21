#include "world/World.h"

#include <cmath>
#include <initializer_list>
#include <numbers>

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

    bool World::DestroyEntity(EntityID entity)
    {
        if (!registry.Destroy(entity))
        {
            return false;
        }

        const std::initializer_list<IComponentStore*> stores{
            &transforms, &renderables, &modelRenderables, &spins, &itemPickups, &safeLocations,
            &colliders, &players, &interactables, &doors, &containers,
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
