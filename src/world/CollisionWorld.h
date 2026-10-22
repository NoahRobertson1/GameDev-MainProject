#pragma once

#include "world/Entity.h"
#include "world/WorldQuery.h"

#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace game
{
    class World;

    // WorldQuery over the ground (flat at y = 0 unless a height function is
    // set) plus the upright box and cylinder Colliders in the World.
    //
    // Static shapes (buildings, trees, rocks) are built once and sorted into
    // a grid of square cells, so a query only tests the shapes near it, not
    // the thousands in a region. Movable shapes (Collider::movable, e.g.
    // doors) are few and rebuilt every simulation step with UpdateMovable().
    class CollisionWorld final : public WorldQuery
    {
    public:
        explicit CollisionWorld(float cellSize = 8.0f);

        // Static and movable shapes from scratch (after building or changing a world).
        void Rebuild(const World& world);
        // Movable shapes only: call each simulation step.
        void UpdateMovable(const World& world);
        void Clear();

        // Static box centred at `centre`, `size` full extents, rotated by yaw about Y.
        void AddBox(EntityID entity, Vector3 centre, Vector3 size, float yaw);
        // Static upright cylinder centred at `centre`.
        void AddCylinder(EntityID entity, Vector3 centre, float radius, float height);

        // Uneven ground; an empty function means flat ground at y = 0.
        void SetGround(GroundHeightFunction function) { ground = std::move(function); }

        std::size_t ShapeCount() const { return boxes.size() + cylinders.size() + MovableShapeCount(); }
        std::size_t MovableShapeCount() const { return movableBoxes.size() + movableCylinders.size(); }
        float CellSize() const { return cellSize; }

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

        // Grid cells hold static shape indices; cylinders are marked by the top bit.
        using ShapeRef = std::uint32_t;
        static constexpr ShapeRef CylinderBit = 0x80000000u;

        void AddCollider(const World& world, EntityID entity, bool movableOnly);
        void Insert(ShapeRef shape, float minX, float minZ, float maxX, float maxZ);
        static std::int64_t CellKey(int column, int row);
        int CellIndex(float coordinate) const;

        // Calls onBox / onCylinder once for every static shape in the cells
        // overlapping the rectangle, then for every movable shape.
        template <typename OnBox, typename OnCylinder>
        void ForEachNear(float minX, float minZ, float maxX, float maxZ, OnBox onBox, OnCylinder onCylinder) const;

        std::optional<RayHit> RaycastGround(Vector3 origin, Vector3 direction, float maxDistance) const;

        GroundHeightFunction ground;
        float cellSize;
        std::vector<Box> boxes;          // Static
        std::vector<Cylinder> cylinders; // Static
        std::unordered_map<std::int64_t, std::vector<ShapeRef>> cells;
        std::vector<Box> movableBoxes;   // Tested by every query
        std::vector<Cylinder> movableCylinders;

        // Marks shapes already visited by the current query, as one shape
        // can sit in several cells.
        mutable std::vector<std::uint32_t> boxStamps;
        mutable std::vector<std::uint32_t> cylinderStamps;
        mutable std::uint32_t queryStamp = 0;
    };
}
