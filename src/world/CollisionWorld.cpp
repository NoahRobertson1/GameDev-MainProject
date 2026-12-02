#include "world/CollisionWorld.h"

#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace game
{
    namespace
    {
        constexpr float Epsilon = 1e-6f;

        // Model to world: scale, then roll (Z), pitch (X) and yaw (Y), then
        // translation. Matches how the renderer places models.
        Matrix ModelMatrix(const Transform& transform)
        {
            const Matrix scale = MatrixScale(transform.scale.x, transform.scale.y, transform.scale.z);
            const Matrix rotation = MatrixMultiply(MatrixMultiply(MatrixRotateZ(transform.rotation.z), MatrixRotateX(transform.rotation.x)),
                                                   MatrixRotateY(transform.rotation.y));
            const Matrix translation = MatrixTranslate(transform.position.x, transform.position.y, transform.position.z);
            return MatrixMultiply(MatrixMultiply(scale, rotation), translation);
        }

        // The linear part of a matrix applied to a direction.
        Vector3 TransformDirection(const Matrix& m, Vector3 v)
        {
            return { m.m0 * v.x + m.m4 * v.y + m.m8 * v.z, m.m1 * v.x + m.m5 * v.y + m.m9 * v.z,
                     m.m2 * v.x + m.m6 * v.y + m.m10 * v.z };
        }

        // Rotations about +Y, matching how the renderer applies yaw:
        // local -> world:  x' = c*x + s*z,  z' = -s*x + c*z
        Vector2 LocalToWorld(float x, float z, float c, float s)
        {
            return { c * x + s * z, -s * x + c * z };
        }

        Vector2 WorldToLocal(float x, float z, float c, float s)
        {
            return { c * x - s * z, s * x + c * z };
        }

        struct Push
        {
            Vector2 normal; // World XZ, unit length
            float depth;
        };

        // How far, and in which direction, a circle must move to leave a
        // rotated rectangle (the box's footprint). Returns false if they do not overlap.
        bool CircleOutOfRectangle(float px, float pz, float radius, Vector3 centre, Vector3 half,
                                  float c, float s, Push& push)
        {
            const Vector2 local = WorldToLocal(px - centre.x, pz - centre.z, c, s);
            const float qx = std::clamp(local.x, -half.x, half.x);
            const float qz = std::clamp(local.y, -half.z, half.z);
            const float ex = local.x - qx;
            const float ez = local.y - qz;
            const float distanceSq = ex * ex + ez * ez;
            if (distanceSq >= radius * radius)
            {
                return false;
            }

            Vector2 localNormal{};
            if (distanceSq > Epsilon * Epsilon)
            {
                const float distance = std::sqrt(distanceSq);
                localNormal = { ex / distance, ez / distance };
                push.depth = radius - distance;
            }
            else
            {
                // Centre inside the rectangle: leave through the nearest edge.
                const float penetrationX = half.x - std::fabs(local.x);
                const float penetrationZ = half.z - std::fabs(local.y);
                if (penetrationX < penetrationZ)
                {
                    localNormal = { local.x >= 0.0f ? 1.0f : -1.0f, 0.0f };
                    push.depth = penetrationX + radius;
                }
                else
                {
                    localNormal = { 0.0f, local.y >= 0.0f ? 1.0f : -1.0f };
                    push.depth = penetrationZ + radius;
                }
            }

            push.normal = LocalToWorld(localNormal.x, localNormal.y, c, s);
            return true;
        }

        bool CircleOutOfCircle(float px, float pz, float radius, Vector3 centre, float otherRadius, Push& push)
        {
            const float dx = px - centre.x;
            const float dz = pz - centre.z;
            const float distanceSq = dx * dx + dz * dz;
            const float combined = radius + otherRadius;
            if (distanceSq >= combined * combined)
            {
                return false;
            }

            const float distance = std::sqrt(distanceSq);
            push.normal = distance > Epsilon ? Vector2{ dx / distance, dz / distance } : Vector2{ 1.0f, 0.0f };
            push.depth = combined - distance;
            return true;
        }

        // Does the vertical span [bottom, top] block a character whose feet are
        // at feetY? Shapes reaching no higher than a step are walked onto instead.
        bool BlocksCharacter(float bottom, float top, float feetY, float height, float stepHeight)
        {
            return top > feetY + stepHeight && bottom < feetY + height;
        }
    }

    CollisionWorld::CollisionWorld(float cellSize)
        : cellSize(cellSize)
    {
    }

    void CollisionWorld::Clear()
    {
        boxes.clear();
        cylinders.clear();
        cells.clear();
        movableBoxes.clear();
        movableCylinders.clear();
        boxStamps.clear();
        cylinderStamps.clear();
        meshes.clear();
        meshStamps.clear();
        screens.clear();
        screenCells.clear();
    }

    void CollisionWorld::Rebuild(const World& world)
    {
        Clear();
        world.Colliders().ForEach([&](EntityID entity, const Collider&) { AddCollider(world, entity, false); });
        world.SightScreens().ForEach([&](EntityID entity, const SightScreen& screen) {
            const Transform* transform = world.Transforms().Get(entity);
            if (transform == nullptr || screen.radius <= 0.0f || screen.height <= 0.0f)
            {
                return;
            }
            const Screen placed{ transform->position, screen.radius * transform->scale.x, screen.height * transform->scale.y };
            const auto index = static_cast<std::uint32_t>(screens.size());
            screens.push_back(placed);
            for (int row = CellIndex(placed.foot.z - placed.radius); row <= CellIndex(placed.foot.z + placed.radius); ++row)
            {
                for (int column = CellIndex(placed.foot.x - placed.radius); column <= CellIndex(placed.foot.x + placed.radius); ++column)
                {
                    screenCells[CellKey(column, row)].push_back(index);
                }
            }
        });
    }

    bool CollisionWorld::Screened(Vector3 from, Vector3 to) const
    {
        if (screens.empty())
        {
            return false;
        }
        const float dx = to.x - from.x;
        const float dz = to.z - from.z;
        const float lengthSq = dx * dx + dz * dz;
        // Walk the cells the line passes over (a screen is in every cell it touches, so
        // steps of half a cell miss none that matter).
        const float length = std::sqrt(lengthSq);
        const int steps = std::max(1, static_cast<int>(std::ceil(length / (cellSize * 0.5f))));
        std::int64_t lastKey = std::numeric_limits<std::int64_t>::min();
        for (int step = 0; step <= steps; ++step)
        {
            const float at = static_cast<float>(step) / static_cast<float>(steps);
            const std::int64_t key = CellKey(CellIndex(from.x + dx * at), CellIndex(from.z + dz * at));
            if (key == lastKey)
            {
                continue;
            }
            lastKey = key;
            const auto cell = screenCells.find(key);
            if (cell == screenCells.end())
            {
                continue;
            }
            for (const std::uint32_t index : cell->second)
            {
                const Screen& screen = screens[index];
                // Where the line passes nearest the screen's axis (seen from above), and how high it is there.
                const float t = lengthSq > 1e-6f
                                    ? std::clamp(((screen.foot.x - from.x) * dx + (screen.foot.z - from.z) * dz) / lengthSq, 0.0f, 1.0f)
                                    : 0.0f;
                const float nearX = from.x + dx * t - screen.foot.x;
                const float nearZ = from.z + dz * t - screen.foot.z;
                if (nearX * nearX + nearZ * nearZ > screen.radius * screen.radius)
                {
                    continue;
                }
                // Neither end is hidden by a screen it stands in: only by one between them.
                const float along = t * length;
                if (along < screen.radius || length - along < screen.radius)
                {
                    continue;
                }
                const float y = from.y + (to.y - from.y) * t;
                if (y >= screen.foot.y && y <= screen.foot.y + screen.height)
                {
                    return true;
                }
            }
        }
        return false;
    }

    void CollisionWorld::UpdateMovable(const World& world)
    {
        movableBoxes.clear();
        movableCylinders.clear();
        world.Colliders().ForEach([&](EntityID entity, const Collider& collider) {
            if (collider.movable)
            {
                AddCollider(world, entity, true);
            }
        });
    }

    void CollisionWorld::AddCollider(const World& world, EntityID entity, bool movableOnly)
    {
        const Collider* collider = world.Colliders().Get(entity);
        const Transform* transform = world.Transforms().Get(entity);
        if (collider == nullptr || transform == nullptr || (movableOnly && !collider->movable) || !collider->enabled)
        {
            return;
        }
        ShapeProperties properties{ collider->material, collider->playerOnly };
        if (collider->hitMesh && !collider->movable && !collider->playerOnly)
        {
            // Rays hit the model itself; the simple shape only stops characters.
            AddMesh(entity, collider->hitMesh, ModelMatrix(*transform), properties);
            properties.playerOnly = true;
        }

        const float yaw = transform->rotation.y;
        const float c = std::cos(yaw);
        const float s = std::sin(yaw);
        const Vector3 scaledOffset{ collider->offset.x * transform->scale.x, collider->offset.y * transform->scale.y,
                                    collider->offset.z * transform->scale.z };
        const Vector2 offset = LocalToWorld(scaledOffset.x, scaledOffset.z, c, s);
        const Vector3 centre{ transform->position.x + offset.x, transform->position.y + scaledOffset.y,
                              transform->position.z + offset.y };

        switch (collider->shape)
        {
        case ColliderShape::Box:
        {
            const Vector3 size{ collider->size.x * transform->scale.x, collider->size.y * transform->scale.y,
                                collider->size.z * transform->scale.z };
            if (collider->movable)
            {
                movableBoxes.push_back({ entity, centre, { size.x * 0.5f, size.y * 0.5f, size.z * 0.5f }, c, s, properties });
            }
            else
            {
                AddBox(entity, centre, size, yaw, properties);
            }
            break;
        }
        case ColliderShape::Cylinder:
        {
            const float radius = collider->size.x * 0.5f * std::max(transform->scale.x, transform->scale.z);
            const float height = collider->size.y * transform->scale.y;
            if (collider->movable)
            {
                movableCylinders.push_back({ entity, centre, radius, height * 0.5f, properties });
            }
            else
            {
                AddCylinder(entity, centre, radius, height, properties);
            }
            break;
        }
        }
    }

    void CollisionWorld::AddBox(EntityID entity, Vector3 centre, Vector3 size, float yaw, ShapeProperties properties)
    {
        const Vector3 half{ size.x * 0.5f, size.y * 0.5f, size.z * 0.5f };
        const auto index = static_cast<ShapeRef>(boxes.size());
        boxes.push_back({ entity, centre, half, std::cos(yaw), std::sin(yaw), properties });
        boxStamps.push_back(0);
        // Any rotation of the box fits inside the circle through its corners.
        const float reach = std::sqrt(half.x * half.x + half.z * half.z);
        Insert(index, centre.x - reach, centre.z - reach, centre.x + reach, centre.z + reach);
    }

    void CollisionWorld::AddCylinder(EntityID entity, Vector3 centre, float radius, float height, ShapeProperties properties)
    {
        const auto index = static_cast<ShapeRef>(cylinders.size());
        cylinders.push_back({ entity, centre, radius, height * 0.5f, properties });
        cylinderStamps.push_back(0);
        Insert(index | CylinderBit, centre.x - radius, centre.z - radius, centre.x + radius, centre.z + radius);
    }

    void CollisionWorld::AddMesh(EntityID entity, std::shared_ptr<const HitMesh> mesh, Matrix transform, ShapeProperties properties)
    {
        if (!mesh || mesh->TriangleCount() == 0)
        {
            return;
        }
        const BoundingBox local = mesh->Bounds();
        const float infinity = std::numeric_limits<float>::infinity();
        BoundingBox bounds{ { infinity, infinity, infinity }, { -infinity, -infinity, -infinity } };
        for (int corner = 0; corner < 8; ++corner)
        {
            const Vector3 point = Vector3Transform({ (corner & 1) ? local.max.x : local.min.x, (corner & 2) ? local.max.y : local.min.y,
                                                     (corner & 4) ? local.max.z : local.min.z },
                                                   transform);
            bounds.min = Vector3Min(bounds.min, point);
            bounds.max = Vector3Max(bounds.max, point);
        }
        const auto index = static_cast<ShapeRef>(meshes.size());
        meshes.push_back({ entity, std::move(mesh), MatrixInvert(transform), bounds, properties });
        meshStamps.push_back(0);
        Insert(index | MeshBit, bounds.min.x, bounds.min.z, bounds.max.x, bounds.max.z);
    }

    std::int64_t CollisionWorld::CellKey(int column, int row)
    {
        return (static_cast<std::int64_t>(column) << 32) | static_cast<std::uint32_t>(row);
    }

    int CollisionWorld::CellIndex(float coordinate) const
    {
        return static_cast<int>(std::floor(coordinate / cellSize));
    }

    void CollisionWorld::Insert(ShapeRef shape, float minX, float minZ, float maxX, float maxZ)
    {
        for (int row = CellIndex(minZ); row <= CellIndex(maxZ); ++row)
        {
            for (int column = CellIndex(minX); column <= CellIndex(maxX); ++column)
            {
                cells[CellKey(column, row)].push_back(shape);
            }
        }
    }

    template <typename OnBox, typename OnCylinder>
    void CollisionWorld::ForEachNear(float minX, float minZ, float maxX, float maxZ, OnBox onBox, OnCylinder onCylinder) const
    {
        ++queryStamp;
        for (int row = CellIndex(minZ); row <= CellIndex(maxZ); ++row)
        {
            for (int column = CellIndex(minX); column <= CellIndex(maxX); ++column)
            {
                const auto cell = cells.find(CellKey(column, row));
                if (cell == cells.end())
                {
                    continue;
                }
                for (const ShapeRef shape : cell->second)
                {
                    const ShapeRef index = shape & IndexMask;
                    if ((shape & MeshBit) != 0)
                    {
                        continue; // Rays only
                    }
                    if ((shape & CylinderBit) != 0)
                    {
                        if (cylinderStamps[index] != queryStamp)
                        {
                            cylinderStamps[index] = queryStamp;
                            onCylinder(cylinders[index]);
                        }
                    }
                    else if (boxStamps[index] != queryStamp)
                    {
                        boxStamps[index] = queryStamp;
                        onBox(boxes[index]);
                    }
                }
            }
        }
        for (const Box& box : movableBoxes)
        {
            onBox(box);
        }
        for (const Cylinder& cylinder : movableCylinders)
        {
            onCylinder(cylinder);
        }
    }

    std::vector<CollisionWorld::SolidShape> CollisionWorld::SolidShapes() const
    {
        std::vector<SolidShape> shapes;
        shapes.reserve(ShapeCount());
        for (const auto* list : { &boxes, &movableBoxes })
        {
            for (const Box& box : *list)
            {
                shapes.push_back({ box.entity, false, list == &movableBoxes, box.centre, box.half, box.cosYaw, box.sinYaw });
            }
        }
        for (const auto* list : { &cylinders, &movableCylinders })
        {
            for (const Cylinder& cylinder : *list)
            {
                shapes.push_back({ cylinder.entity, true, list == &movableCylinders, cylinder.centre,
                                   { cylinder.radius, cylinder.halfHeight, cylinder.radius }, 1.0f, 0.0f });
            }
        }
        return shapes;
    }

    float CollisionWorld::GroundHeight(float x, float z) const
    {
        return ground ? ground(x, z) : 0.0f;
    }

    SurfaceMaterial CollisionWorld::GroundMaterial(float x, float z) const
    {
        return groundMaterial ? groundMaterial(x, z) : SurfaceMaterial::Dirt;
    }

    std::optional<RayHit> CollisionWorld::RaycastGround(Vector3 origin, Vector3 dir, float maxDistance) const
    {
        auto above = [&](float t) {
            return origin.y + dir.y * t - GroundHeight(origin.x + dir.x * t, origin.z + dir.z * t);
        };

        if (!ground)
        {
            if (dir.y >= -Epsilon)
            {
                return std::nullopt;
            }
            const float t = -origin.y / dir.y;
            if (t < 0.0f || t > maxDistance)
            {
                return std::nullopt;
            }
            return RayHit{ InvalidEntity, t, { origin.x + dir.x * t, 0.0f, origin.z + dir.z * t }, { 0.0f, 1.0f, 0.0f } };
        }

        // Uneven ground: march along the ray until it goes below the surface,
        // then narrow down the crossing point.
        constexpr float MarchStep = 0.25f;
        if (above(0.0f) < 0.0f)
        {
            return std::nullopt; // Starts underground
        }
        float previous = 0.0f;
        for (float t = MarchStep;; t += MarchStep)
        {
            const float clamped = std::min(t, maxDistance);
            if (above(clamped) <= 0.0f)
            {
                float low = previous;
                float high = clamped;
                for (int i = 0; i < 16; ++i)
                {
                    const float mid = 0.5f * (low + high);
                    (above(mid) > 0.0f ? low : high) = mid;
                }
                const Vector3 point{ origin.x + dir.x * high, origin.y + dir.y * high, origin.z + dir.z * high };
                constexpr float Delta = 0.05f;
                const float dx = (GroundHeight(point.x + Delta, point.z) - GroundHeight(point.x - Delta, point.z)) / (2.0f * Delta);
                const float dz = (GroundHeight(point.x, point.z + Delta) - GroundHeight(point.x, point.z - Delta)) / (2.0f * Delta);
                const float length = std::sqrt(dx * dx + 1.0f + dz * dz);
                return RayHit{ InvalidEntity, high, point, { -dx / length, 1.0f / length, -dz / length } };
            }
            if (clamped >= maxDistance)
            {
                return std::nullopt;
            }
            previous = clamped;
        }
    }

    float CollisionWorld::SupportHeight(Vector3 feet, float radius, float stepHeight) const
    {
        // Only count shapes under the middle of the character, so it does not
        // balance on a corner it is barely touching.
        const float footprint = radius * 0.5f;
        const float reach = feet.y + stepHeight;
        float support = GroundHeight(feet.x, feet.z);
        Push unused{};

        ForEachNear(feet.x - footprint, feet.z - footprint, feet.x + footprint, feet.z + footprint,
            [&](const Box& box) {
                const float top = box.centre.y + box.half.y;
                if (top > support && top <= reach &&
                    CircleOutOfRectangle(feet.x, feet.z, footprint, box.centre, box.half, box.cosYaw, box.sinYaw, unused))
                {
                    support = top;
                }
            },
            [&](const Cylinder& cylinder) {
                const float top = cylinder.centre.y + cylinder.halfHeight;
                if (top > support && top <= reach &&
                    CircleOutOfCircle(feet.x, feet.z, footprint, cylinder.centre, cylinder.radius, unused))
                {
                    support = top;
                }
            });
        return support;
    }

    Vector3 CollisionWorld::ResolveCharacter(Vector3 feet, float radius, float height, float stepHeight,
                                             std::vector<Vector3>* contactNormals) const
    {
        constexpr int MaxPasses = 4; // Corners need a few passes to settle

        Vector3 position = feet;
        for (int pass = 0; pass < MaxPasses; ++pass)
        {
            bool moved = false;
            auto apply = [&](const Push& push) {
                position.x += push.normal.x * push.depth;
                position.z += push.normal.y * push.depth;
                if (contactNormals != nullptr)
                {
                    contactNormals->push_back({ push.normal.x, 0.0f, push.normal.y });
                }
                moved = true;
            };

            ForEachNear(position.x - radius, position.z - radius, position.x + radius, position.z + radius,
                [&](const Box& box) {
                    Push push{};
                    if (BlocksCharacter(box.centre.y - box.half.y, box.centre.y + box.half.y, position.y, height, stepHeight) &&
                        CircleOutOfRectangle(position.x, position.z, radius, box.centre, box.half, box.cosYaw, box.sinYaw, push))
                    {
                        apply(push);
                    }
                },
                [&](const Cylinder& cylinder) {
                    Push push{};
                    if (BlocksCharacter(cylinder.centre.y - cylinder.halfHeight, cylinder.centre.y + cylinder.halfHeight,
                                        position.y, height, stepHeight) &&
                        CircleOutOfCircle(position.x, position.z, radius, cylinder.centre, cylinder.radius, push))
                    {
                        apply(push);
                    }
                });

            if (!moved)
            {
                break;
            }
        }
        return position;
    }

    bool CollisionWorld::OverlapsCharacter(Vector3 feet, float radius, float height, float ignoreBelow) const
    {
        const float bottom = feet.y + ignoreBelow;
        const float top = feet.y + height;
        Push unused{};

        bool overlaps = false;
        ForEachNear(feet.x - radius, feet.z - radius, feet.x + radius, feet.z + radius,
            [&](const Box& box) {
                overlaps = overlaps ||
                           (box.centre.y + box.half.y > bottom && box.centre.y - box.half.y < top &&
                            CircleOutOfRectangle(feet.x, feet.z, radius, box.centre, box.half, box.cosYaw, box.sinYaw, unused));
            },
            [&](const Cylinder& cylinder) {
                overlaps = overlaps ||
                           (cylinder.centre.y + cylinder.halfHeight > bottom && cylinder.centre.y - cylinder.halfHeight < top &&
                            CircleOutOfCircle(feet.x, feet.z, radius, cylinder.centre, cylinder.radius, unused));
            });
        return overlaps;
    }

    std::optional<RayHit> CollisionWorld::Raycast(Vector3 origin, Vector3 direction, float maxDistance) const
    {
        const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
        if (length < Epsilon)
        {
            return std::nullopt;
        }
        const Vector3 dir{ direction.x / length, direction.y / length, direction.z / length };

        std::optional<RayHit> best;
        auto consider = [&](EntityID entity, float t, Vector3 normal, SurfaceMaterial material, bool movable) {
            if (t >= 0.0f && t <= maxDistance && (!best || t < best->distance))
            {
                best = RayHit{ entity, t, { origin.x + dir.x * t, origin.y + dir.y * t, origin.z + dir.z * t }, normal,
                               material, movable };
            }
        };

        auto testBox = [&](const Box& box, bool movable) {
            if (box.properties.playerOnly)
            {
                return;
            }
            // Slab test in the box's own axes.
            const Vector2 localOriginXZ = WorldToLocal(origin.x - box.centre.x, origin.z - box.centre.z, box.cosYaw, box.sinYaw);
            const Vector2 localDirXZ = WorldToLocal(dir.x, dir.z, box.cosYaw, box.sinYaw);
            const float localOrigin[3]{ localOriginXZ.x, origin.y - box.centre.y, localOriginXZ.y };
            const float localDir[3]{ localDirXZ.x, dir.y, localDirXZ.y };
            const float half[3]{ box.half.x, box.half.y, box.half.z };

            float tNear = -std::numeric_limits<float>::infinity();
            float tFar = std::numeric_limits<float>::infinity();
            int entryAxis = -1;
            float entrySign = 0.0f;
            bool missed = false;
            for (int axis = 0; axis < 3 && !missed; ++axis)
            {
                if (std::fabs(localDir[axis]) < Epsilon)
                {
                    missed = localOrigin[axis] < -half[axis] || localOrigin[axis] > half[axis];
                    continue;
                }
                float t1 = (-half[axis] - localOrigin[axis]) / localDir[axis];
                float t2 = (half[axis] - localOrigin[axis]) / localDir[axis];
                if (t1 > t2)
                {
                    std::swap(t1, t2);
                }
                if (t1 > tNear)
                {
                    tNear = t1;
                    entryAxis = axis;
                    entrySign = localDir[axis] > 0.0f ? -1.0f : 1.0f;
                }
                tFar = std::min(tFar, t2);
                missed = tNear > tFar;
            }
            if (missed || tNear < 0.0f || entryAxis < 0)
            {
                return; // Missed, behind the ray, or the ray starts inside the box
            }

            Vector3 normal{ 0.0f, 0.0f, 0.0f };
            if (entryAxis == 1)
            {
                normal.y = entrySign;
            }
            else
            {
                const Vector2 world = LocalToWorld(entryAxis == 0 ? entrySign : 0.0f, entryAxis == 2 ? entrySign : 0.0f,
                                                   box.cosYaw, box.sinYaw);
                normal = { world.x, 0.0f, world.y };
            }
            consider(box.entity, tNear, normal, box.properties.material, movable);
        };

        auto testCylinder = [&](const Cylinder& cylinder, bool movable) {
            if (cylinder.properties.playerOnly)
            {
                return;
            }
            const float ox = origin.x - cylinder.centre.x;
            const float oy = origin.y - cylinder.centre.y;
            const float oz = origin.z - cylinder.centre.z;
            if (ox * ox + oz * oz <= cylinder.radius * cylinder.radius && std::fabs(oy) <= cylinder.halfHeight)
            {
                return; // Ray starts inside
            }

            // Curved side
            const float a = dir.x * dir.x + dir.z * dir.z;
            if (a > Epsilon)
            {
                const float b = 2.0f * (ox * dir.x + oz * dir.z);
                const float c = ox * ox + oz * oz - cylinder.radius * cylinder.radius;
                const float discriminant = b * b - 4.0f * a * c;
                if (discriminant >= 0.0f)
                {
                    const float t = (-b - std::sqrt(discriminant)) / (2.0f * a);
                    const float y = oy + dir.y * t;
                    if (t >= 0.0f && std::fabs(y) <= cylinder.halfHeight)
                    {
                        const float nx = ox + dir.x * t;
                        const float nz = oz + dir.z * t;
                        const float n = std::sqrt(nx * nx + nz * nz);
                        consider(cylinder.entity, t, { nx / n, 0.0f, nz / n }, cylinder.properties.material, movable);
                    }
                }
            }

            // Flat caps
            if (std::fabs(dir.y) > Epsilon)
            {
                for (const float capY : { cylinder.halfHeight, -cylinder.halfHeight })
                {
                    const float t = (capY - oy) / dir.y;
                    const float x = ox + dir.x * t;
                    const float z = oz + dir.z * t;
                    if (t >= 0.0f && x * x + z * z <= cylinder.radius * cylinder.radius)
                    {
                        consider(cylinder.entity, t, { 0.0f, capY > 0.0f ? 1.0f : -1.0f, 0.0f }, cylinder.properties.material,
                                 movable);
                    }
                }
            }
        };

        auto testMesh = [&](const Mesh& mesh) {
            if (mesh.properties.playerOnly)
            {
                return;
            }
            // Quick reject against the world-space bounds before moving the ray into the model.
            const float reach = best ? best->distance : maxDistance;
            float tNear = 0.0f;
            float tFar = reach;
            const float o[3]{ origin.x, origin.y, origin.z };
            const float d[3]{ dir.x, dir.y, dir.z };
            const float low[3]{ mesh.bounds.min.x, mesh.bounds.min.y, mesh.bounds.min.z };
            const float high[3]{ mesh.bounds.max.x, mesh.bounds.max.y, mesh.bounds.max.z };
            for (int axis = 0; axis < 3; ++axis)
            {
                if (std::fabs(d[axis]) < Epsilon)
                {
                    if (o[axis] < low[axis] || o[axis] > high[axis])
                    {
                        return;
                    }
                    continue;
                }
                float t1 = (low[axis] - o[axis]) / d[axis];
                float t2 = (high[axis] - o[axis]) / d[axis];
                if (t1 > t2)
                {
                    std::swap(t1, t2);
                }
                tNear = std::max(tNear, t1);
                tFar = std::min(tFar, t2);
                if (tNear > tFar)
                {
                    return;
                }
            }
            // The local direction is not unit length, but the ray parameter t
            // means the same point in both spaces, so distances carry over.
            const Vector3 localOrigin = Vector3Transform(origin, mesh.toLocal);
            const Vector3 localDir = TransformDirection(mesh.toLocal, dir);
            if (const std::optional<HitMesh::Hit> hit = mesh.mesh->Raycast(localOrigin, localDir, reach))
            {
                // Normals go back to world space by the inverse transpose; toLocal is the inverse.
                const Matrix& m = mesh.toLocal;
                const Vector3 n = hit->normal;
                Vector3 normal = Vector3Normalize({ m.m0 * n.x + m.m1 * n.y + m.m2 * n.z, m.m4 * n.x + m.m5 * n.y + m.m6 * n.z,
                                                    m.m8 * n.x + m.m9 * n.y + m.m10 * n.z });
                if (Vector3DotProduct(normal, dir) > 0.0f)
                {
                    normal = Vector3Negate(normal);
                }
                consider(mesh.entity, hit->distance, normal, mesh.properties.material, false);
            }
        };

        if (const std::optional<RayHit> groundHit = RaycastGround(origin, dir, maxDistance))
        {
            consider(InvalidEntity, groundHit->distance, groundHit->normal,
                     GroundMaterial(groundHit->point.x, groundHit->point.z), false);
        }

        // Movable shapes are few: test them all.
        for (const Box& box : movableBoxes)
        {
            testBox(box, true);
        }
        for (const Cylinder& cylinder : movableCylinders)
        {
            testCylinder(cylinder, true);
        }

        // Walk the grid cells the ray passes over, nearest first, and stop as
        // soon as a hit is closer than the next cell (Amanatides & Woo).
        ++queryStamp;
        int column = CellIndex(origin.x);
        int row = CellIndex(origin.z);
        const int stepColumn = dir.x > 0.0f ? 1 : -1;
        const int stepRow = dir.z > 0.0f ? 1 : -1;
        const float infinity = std::numeric_limits<float>::infinity();
        auto firstCrossing = [&](float start, float d, int cell, int step) {
            if (std::fabs(d) < Epsilon)
            {
                return infinity;
            }
            const float boundary = static_cast<float>(step > 0 ? cell + 1 : cell) * cellSize;
            return (boundary - start) / d;
        };
        float nextColumnT = firstCrossing(origin.x, dir.x, column, stepColumn);
        float nextRowT = firstCrossing(origin.z, dir.z, row, stepRow);
        const float columnStepT = std::fabs(dir.x) < Epsilon ? infinity : cellSize / std::fabs(dir.x);
        const float rowStepT = std::fabs(dir.z) < Epsilon ? infinity : cellSize / std::fabs(dir.z);

        float cellEntryT = 0.0f;
        while (cellEntryT <= maxDistance && (!best || best->distance > cellEntryT))
        {
            if (const auto cell = cells.find(CellKey(column, row)); cell != cells.end())
            {
                for (const ShapeRef shape : cell->second)
                {
                    const ShapeRef index = shape & IndexMask;
                    if ((shape & MeshBit) != 0)
                    {
                        if (meshStamps[index] != queryStamp)
                        {
                            meshStamps[index] = queryStamp;
                            testMesh(meshes[index]);
                        }
                    }
                    else if ((shape & CylinderBit) != 0)
                    {
                        if (cylinderStamps[index] != queryStamp)
                        {
                            cylinderStamps[index] = queryStamp;
                            testCylinder(cylinders[index], false);
                        }
                    }
                    else if (boxStamps[index] != queryStamp)
                    {
                        boxStamps[index] = queryStamp;
                        testBox(boxes[index], false);
                    }
                }
            }

            if (nextColumnT == infinity && nextRowT == infinity)
            {
                break; // Straight up or down: one cell only
            }
            if (nextColumnT < nextRowT)
            {
                cellEntryT = nextColumnT;
                nextColumnT += columnStepT;
                column += stepColumn;
            }
            else
            {
                cellEntryT = nextRowT;
                nextRowT += rowStepT;
                row += stepRow;
            }
        }

        return best;
    }
}
