#include "render/Frustum.h"

#include <raymath.h>

#include <cmath>

namespace game
{
    Frustum Frustum::FromCamera(const Camera3D& camera, float aspect, float nearPlane, float farPlane)
    {
        const Vector3 forward = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
        const Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, camera.up));
        const Vector3 up = Vector3CrossProduct(right, forward);

        const float halfHeight = std::tan(camera.fovy * DEG2RAD * 0.5f);
        const float halfWidth = halfHeight * aspect;

        auto through = [&](Vector3 normal) {
            const Vector3 n = Vector3Normalize(normal);
            return Plane{ n, -Vector3DotProduct(n, camera.position) };
        };

        Frustum frustum;
        // Side planes pass through the camera. The left edge of the view runs
        // along forward - right * halfWidth, so forward * halfWidth + right is
        // perpendicular to it and points inwards; likewise for the others.
        frustum.planes[0] = through(Vector3Add(Vector3Scale(forward, halfWidth), right));             // Left
        frustum.planes[1] = through(Vector3Subtract(Vector3Scale(forward, halfWidth), right));        // Right
        frustum.planes[2] = through(Vector3Add(Vector3Scale(forward, halfHeight), up));               // Bottom
        frustum.planes[3] = through(Vector3Subtract(Vector3Scale(forward, halfHeight), up));          // Top
        frustum.planes[4] = { forward, -Vector3DotProduct(forward, Vector3Add(camera.position, Vector3Scale(forward, nearPlane))) };
        const Vector3 back = Vector3Negate(forward);
        frustum.planes[5] = { back, -Vector3DotProduct(back, Vector3Add(camera.position, Vector3Scale(forward, farPlane))) };
        return frustum;
    }

    bool Frustum::ContainsSphere(Vector3 centre, float radius) const
    {
        for (const Plane& plane : planes)
        {
            if (Vector3DotProduct(plane.normal, centre) + plane.offset < -radius)
            {
                return false;
            }
        }
        return true;
    }

    bool Frustum::ContainsBox(Vector3 min, Vector3 max) const
    {
        for (const Plane& plane : planes)
        {
            // The box corner furthest along the plane's normal.
            const Vector3 corner{ plane.normal.x >= 0.0f ? max.x : min.x, plane.normal.y >= 0.0f ? max.y : min.y,
                                  plane.normal.z >= 0.0f ? max.z : min.z };
            if (Vector3DotProduct(plane.normal, corner) + plane.offset < 0.0f)
            {
                return false;
            }
        }
        return true;
    }
}
