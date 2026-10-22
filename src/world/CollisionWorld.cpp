#include "world/CollisionWorld.h"

#include "world/World.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace game
{
    namespace
    {
        constexpr float Epsilon = 1e-6f;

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

    void CollisionWorld::Clear()
    {
        boxes.clear();
        cylinders.clear();
    }

    void CollisionWorld::Rebuild(const World& world)
    {
        Clear();
        world.Colliders().ForEach([&](EntityID entity, const Collider& collider) {
            const Transform* transform = world.Transforms().Get(entity);
            if (transform == nullptr)
            {
                return;
            }

            const float yaw = transform->rotation.y;
            const float c = std::cos(yaw);
            const float s = std::sin(yaw);
            const Vector3 scaledOffset{ collider.offset.x * transform->scale.x, collider.offset.y * transform->scale.y,
                                        collider.offset.z * transform->scale.z };
            const Vector2 offset = LocalToWorld(scaledOffset.x, scaledOffset.z, c, s);
            const Vector3 centre{ transform->position.x + offset.x, transform->position.y + scaledOffset.y,
                                  transform->position.z + offset.y };

            switch (collider.shape)
            {
            case ColliderShape::Box:
                AddBox(entity, centre,
                       { collider.size.x * transform->scale.x, collider.size.y * transform->scale.y, collider.size.z * transform->scale.z },
                       yaw);
                break;
            case ColliderShape::Cylinder:
                AddCylinder(entity, centre, collider.size.x * 0.5f * std::max(transform->scale.x, transform->scale.z),
                            collider.size.y * transform->scale.y);
                break;
            }
        });
    }

    void CollisionWorld::AddBox(EntityID entity, Vector3 centre, Vector3 size, float yaw)
    {
        boxes.push_back({ entity, centre, { size.x * 0.5f, size.y * 0.5f, size.z * 0.5f }, std::cos(yaw), std::sin(yaw) });
    }

    void CollisionWorld::AddCylinder(EntityID entity, Vector3 centre, float radius, float height)
    {
        cylinders.push_back({ entity, centre, radius, height * 0.5f });
    }

    float CollisionWorld::GroundHeight(float x, float z) const
    {
        return ground ? ground(x, z) : 0.0f;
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

        for (const Box& box : boxes)
        {
            const float top = box.centre.y + box.half.y;
            if (top > support && top <= reach &&
                CircleOutOfRectangle(feet.x, feet.z, footprint, box.centre, box.half, box.cosYaw, box.sinYaw, unused))
            {
                support = top;
            }
        }
        for (const Cylinder& cylinder : cylinders)
        {
            const float top = cylinder.centre.y + cylinder.halfHeight;
            if (top > support && top <= reach &&
                CircleOutOfCircle(feet.x, feet.z, footprint, cylinder.centre, cylinder.radius, unused))
            {
                support = top;
            }
        }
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

            for (const Box& box : boxes)
            {
                Push push{};
                if (BlocksCharacter(box.centre.y - box.half.y, box.centre.y + box.half.y, position.y, height, stepHeight) &&
                    CircleOutOfRectangle(position.x, position.z, radius, box.centre, box.half, box.cosYaw, box.sinYaw, push))
                {
                    apply(push);
                }
            }
            for (const Cylinder& cylinder : cylinders)
            {
                Push push{};
                if (BlocksCharacter(cylinder.centre.y - cylinder.halfHeight, cylinder.centre.y + cylinder.halfHeight,
                                    position.y, height, stepHeight) &&
                    CircleOutOfCircle(position.x, position.z, radius, cylinder.centre, cylinder.radius, push))
                {
                    apply(push);
                }
            }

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

        for (const Box& box : boxes)
        {
            if (box.centre.y + box.half.y > bottom && box.centre.y - box.half.y < top &&
                CircleOutOfRectangle(feet.x, feet.z, radius, box.centre, box.half, box.cosYaw, box.sinYaw, unused))
            {
                return true;
            }
        }
        for (const Cylinder& cylinder : cylinders)
        {
            if (cylinder.centre.y + cylinder.halfHeight > bottom && cylinder.centre.y - cylinder.halfHeight < top &&
                CircleOutOfCircle(feet.x, feet.z, radius, cylinder.centre, cylinder.radius, unused))
            {
                return true;
            }
        }
        return false;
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
        auto consider = [&](EntityID entity, float t, Vector3 normal) {
            if (t >= 0.0f && t <= maxDistance && (!best || t < best->distance))
            {
                best = RayHit{ entity, t, { origin.x + dir.x * t, origin.y + dir.y * t, origin.z + dir.z * t }, normal };
            }
        };

        if (const std::optional<RayHit> groundHit = RaycastGround(origin, dir, maxDistance))
        {
            consider(InvalidEntity, groundHit->distance, groundHit->normal);
        }

        for (const Box& box : boxes)
        {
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
                continue; // Missed, behind the ray, or the ray starts inside the box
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
            consider(box.entity, tNear, normal);
        }

        for (const Cylinder& cylinder : cylinders)
        {
            const float ox = origin.x - cylinder.centre.x;
            const float oy = origin.y - cylinder.centre.y;
            const float oz = origin.z - cylinder.centre.z;
            if (ox * ox + oz * oz <= cylinder.radius * cylinder.radius && std::fabs(oy) <= cylinder.halfHeight)
            {
                continue; // Ray starts inside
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
                        consider(cylinder.entity, t, { nx / n, 0.0f, nz / n });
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
                        consider(cylinder.entity, t, { 0.0f, capY > 0.0f ? 1.0f : -1.0f, 0.0f });
                    }
                }
            }
        }

        return best;
    }
}
