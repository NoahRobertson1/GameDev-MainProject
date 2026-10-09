#pragma once

#include "world/Entity.h"

#include <cstddef>
#include <unordered_set>

namespace game
{
    // Hands out entity IDs and tracks which ones are alive. It stores no data
    // about the entities themselves; that lives in component stores.
    class EntityRegistry
    {
    public:
        EntityID Create();

        // Returns false if the entity was not alive.
        bool Destroy(EntityID entity);

        bool IsAlive(EntityID entity) const;
        std::size_t Count() const;

    private:
        EntityID nextId = InvalidEntity + 1;
        std::unordered_set<EntityID> alive;
    };
}
