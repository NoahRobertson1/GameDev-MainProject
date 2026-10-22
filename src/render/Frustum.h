#pragma once

#include <raylib.h>

#include <array>

namespace game
{
    // The volume a perspective camera can see, as six inward-facing planes.
    // Used to skip drawing anything outside it (frustum culling).
    class Frustum
    {
    public:
        // `aspect` is width / height; the planes match raylib's BeginMode3D()
        // for the same camera and clip distances.
        static Frustum FromCamera(const Camera3D& camera, float aspect, float nearPlane, float farPlane);

        bool ContainsSphere(Vector3 centre, float radius) const;
        bool ContainsBox(Vector3 min, Vector3 max) const;

    private:
        struct Plane
        {
            Vector3 normal; // Points into the frustum
            float offset;   // dot(normal, point) + offset >= 0 inside
        };

        std::array<Plane, 6> planes{};
    };
}
