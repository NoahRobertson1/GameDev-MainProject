#pragma once

#include "world/Entity.h"
#include "world/WorldQuery.h"

#include <utility>
#include <vector>

namespace game
{
    class World;

    // WorldQuery over the ground (flat at y = 0 unless a height function is
    // set) plus the upright box and cylinder Colliders in the World.
    // Rebuild() each simulation step picks up moving colliders such as doors.
    //
    // Queries test every shape. That is fine for the few hundred shapes in the
    // test scene; Milestone 3 (World Foundation) adds terrain and a spatial
    // grid for full-size regions.
    class CollisionWorld final : public WorldQuery
    {
    public:
        void Rebuild(const World& world);
        void Clear();

        // Box centred at `centre`, `size` full extents, rotated by yaw about Y.
        void AddBox(EntityID entity, Vector3 centre, Vector3 size, float yaw);
        // Upright cylinder centred at `centre`.
        void AddCylinder(EntityID entity, Vector3 centre, float radius, float height);

        // Uneven ground; an empty function means flat ground at y = 0.
        void SetGround(GroundHeightFunction function) { ground = std::move(function); }

        std::size_t ShapeCount() const { return boxes.size() + cylinders.size(); }

        float GroundHeight(float x, float z) const override;
        float SupportHeight(Vector3 feet, float radius, float stepHeight) const override;
        Vector3 ResolveCharacter(Vector3 feet, float radius, float height, float stepHeight,
                                 std::vector<Vector3>* contactNormals = nullptr) const override;
        bool OverlapsCharacter(Vector3 feet, float radius, float height, float ignoreBelow) const override;
        std::optional<RayHit> Raycast(Vector3 origin, Vector3 direction, float maxDistance) const override;

    private:
        struct Box
        {
            EntityID entity;
            Vector3 centre;
            Vector3 half;   // Half extents in the box's own axes
            float cosYaw;
            float sinYaw;
        };

        struct Cylinder
        {
            EntityID entity;
            Vector3 centre;
            float radius;
            float halfHeight;
        };

        std::optional<RayHit> RaycastGround(Vector3 origin, Vector3 direction, float maxDistance) const;

        GroundHeightFunction ground;
        std::vector<Box> boxes;
        std::vector<Cylinder> cylinders;
    };
}
