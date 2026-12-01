#pragma once

#include "world/Entity.h"
#include "world/HitMesh.h"
#include "world/WorldQuery.h"

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace game
{
    class World;

    // WorldQuery over the ground (flat at y = 0 unless a height function is
    // set) plus the upright box and cylinder Colliders in the World. Rays also
    // test the triangles of models whose colliders carry a HitMesh, in place
    // of those colliders' simple shapes.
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

        // How a shape behaves for rays and footsteps.
        struct ShapeProperties
        {
            SurfaceMaterial material = SurfaceMaterial::Wood;
            bool playerOnly = false;
        };

        // Static box centred at `centre`, `size` full extents, rotated by yaw about Y.
        void AddBox(EntityID entity, Vector3 centre, Vector3 size, float yaw, ShapeProperties properties = {});
        // Static upright cylinder centred at `centre`.
        void AddCylinder(EntityID entity, Vector3 centre, float radius, float height, ShapeProperties properties = {});
        // Static triangles for rays only, placed by `transform` (model to world:
        // scale, then rotation, then translation, as the renderer draws it).
        void AddMesh(EntityID entity, std::shared_ptr<const HitMesh> mesh, Matrix transform, ShapeProperties properties = {});

        // Uneven ground; an empty function means flat ground at y = 0.
        void SetGround(GroundHeightFunction function) { ground = std::move(function); }
        // What the ground is made of; an empty function means dirt everywhere.
        void SetGroundMaterial(GroundMaterialFunction function) { groundMaterial = std::move(function); }
        SurfaceMaterial GroundMaterial(float x, float z) const;

        std::size_t ShapeCount() const { return boxes.size() + cylinders.size() + MovableShapeCount(); }
        std::size_t MeshCount() const { return meshes.size(); }
        std::size_t MovableShapeCount() const { return movableBoxes.size() + movableCylinders.size(); }
        float CellSize() const { return cellSize; }

        // One solid shape, as the navigation grid sees it.
        struct SolidShape
        {
            EntityID entity = InvalidEntity;
            bool cylinder = false;
            bool movable = false;   // A door or a target: it may not be where it is now
            Vector3 centre{ 0.0f, 0.0f, 0.0f };
            Vector3 half{ 0.0f, 0.0f, 0.0f }; // Box: half extents in its own axes; cylinder: radius, half height, radius
            float cosYaw = 1.0f;
            float sinYaw = 0.0f;
        };
        // Every shape that stops characters (static and movable).
        std::vector<SolidShape> SolidShapes() const;

        float GroundHeight(float x, float z) const override;
        float SupportHeight(Vector3 feet, float radius, float stepHeight) const override;
        Vector3 ResolveCharacter(Vector3 feet, float radius, float height, float stepHeight,
                                 std::vector<Vector3>* contactNormals = nullptr) const override;
        bool OverlapsCharacter(Vector3 feet, float radius, float height, float ignoreBelow) const override;
        std::optional<RayHit> Raycast(Vector3 origin, Vector3 direction, float maxDistance) const override;
        bool Screened(Vector3 from, Vector3 to) const override;
        std::size_t ScreenCount() const { return screens.size(); }

    private:
        // A SightScreen where it stands: its foot, radius and height.
        struct Screen
        {
            Vector3 foot;
            float radius;
            float height;
        };
        std::vector<Screen> screens;
        std::unordered_map<std::int64_t, std::vector<std::uint32_t>> screenCells;

        struct Box
        {
            EntityID entity;
            Vector3 centre;
            Vector3 half;   // Half extents in the box's own axes
            float cosYaw;
            float sinYaw;
            ShapeProperties properties;
        };

        struct Cylinder
        {
            EntityID entity;
            Vector3 centre;
            float radius;
            float halfHeight;
            ShapeProperties properties;
        };

        struct Mesh
        {
            EntityID entity;
            std::shared_ptr<const HitMesh> mesh;
            Matrix toLocal;   // World to model space
            BoundingBox bounds; // In world space
            ShapeProperties properties;
        };

        // Grid cells hold static shape indices; cylinders and meshes are
        // marked by the top two bits.
        using ShapeRef = std::uint32_t;
        static constexpr ShapeRef CylinderBit = 0x80000000u;
        static constexpr ShapeRef MeshBit = 0x40000000u;
        static constexpr ShapeRef IndexMask = ~(CylinderBit | MeshBit);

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
        GroundMaterialFunction groundMaterial;
        float cellSize;
        std::vector<Box> boxes;          // Static
        std::vector<Cylinder> cylinders; // Static
        std::vector<Mesh> meshes;        // Static, rays only
        std::unordered_map<std::int64_t, std::vector<ShapeRef>> cells;
        std::vector<Box> movableBoxes;   // Tested by every query
        std::vector<Cylinder> movableCylinders;

        // Marks shapes already visited by the current query, as one shape
        // can sit in several cells.
        mutable std::vector<std::uint32_t> boxStamps;
        mutable std::vector<std::uint32_t> cylinderStamps;
        mutable std::vector<std::uint32_t> meshStamps;
        mutable std::uint32_t queryStamp = 0;
    };
}
