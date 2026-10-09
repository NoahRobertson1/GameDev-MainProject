#include "world/EntityRegistry.h"

#include <stdexcept>

namespace game
{
    EntityID EntityRegistry::Create()
    {
        if (nextId == InvalidEntity)
        {
            throw std::overflow_error("EntityRegistry ran out of entity IDs");
        }

        const EntityID entity = nextId++;
        alive.insert(entity);
        return entity;
    }

    bool EntityRegistry::Destroy(EntityID entity)
    {
        return alive.erase(entity) > 0;
    }

    bool EntityRegistry::IsAlive(EntityID entity) const
    {
        return alive.contains(entity);
    }

    std::size_t EntityRegistry::Count() const
    {
        return alive.size();
    }
}
