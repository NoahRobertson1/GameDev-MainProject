#pragma once

#include "world/Entity.h"

#include <cassert>
#include <cstddef>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace game
{
    // Type-erased view of a component store so the World can remove an
    // entity's components without knowing every component type.
    class IComponentStore
    {
    public:
        virtual ~IComponentStore() = default;

        virtual bool Remove(EntityID entity) = 0;
        virtual bool Has(EntityID entity) const = 0;
        virtual std::size_t Size() const = 0;
    };

    // Densely packed storage for one component type, keyed by entity.
    //
    // Pointers and references returned by Set()/Get() are invalidated by the
    // next Set() or Remove() on the same store. Hold EntityIDs, not pointers.
    template <typename T>
    class ComponentStore final : public IComponentStore
    {
    public:
        // Adds the component, or replaces it if the entity already has one.
        T& Set(EntityID entity, T component)
        {
            assert(entity != InvalidEntity);

            if (const auto found = indices.find(entity); found != indices.end())
            {
                components[found->second] = std::move(component);
                return components[found->second];
            }

            indices.emplace(entity, components.size());
            owners.push_back(entity);
            components.push_back(std::move(component));
            return components.back();
        }

        bool Remove(EntityID entity) override
        {
            const auto found = indices.find(entity);
            if (found == indices.end())
            {
                return false;
            }

            // Swap the last component into the removed slot to keep storage dense.
            const std::size_t index = found->second;
            const std::size_t last = components.size() - 1;
            if (index != last)
            {
                components[index] = std::move(components[last]);
                owners[index] = owners[last];
                indices[owners[index]] = index;
            }

            components.pop_back();
            owners.pop_back();
            indices.erase(entity);
            return true;
        }

        T* Get(EntityID entity)
        {
            const auto found = indices.find(entity);
            return found != indices.end() ? &components[found->second] : nullptr;
        }

        const T* Get(EntityID entity) const
        {
            const auto found = indices.find(entity);
            return found != indices.end() ? &components[found->second] : nullptr;
        }

        bool Has(EntityID entity) const override
        {
            return indices.contains(entity);
        }

        std::size_t Size() const override
        {
            return components.size();
        }

        std::span<const EntityID> Entities() const
        {
            return owners;
        }

        // Calls function(EntityID, T&) for every component. Do not add or
        // remove components of this type from inside the callback.
        template <typename Function>
        void ForEach(Function&& function)
        {
            for (std::size_t i = 0; i < components.size(); ++i)
            {
                function(owners[i], components[i]);
            }
        }

        template <typename Function>
        void ForEach(Function&& function) const
        {
            for (std::size_t i = 0; i < components.size(); ++i)
            {
                function(owners[i], components[i]);
            }
        }

    private:
        std::vector<T> components;
        std::vector<EntityID> owners; // owners[i] owns components[i]
        std::unordered_map<EntityID, std::size_t> indices;
    };
}
