#include "TestFramework.h"

#include "render/ShadowMap.h"

#include <raymath.h>

#include <cmath>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        const Vector3 Sun = Vector3Normalize({ -0.5f, 0.45f, -0.4f });
        constexpr float Texel = 120.0f / 4096.0f;

        // Coordinates of a point on the shadow map plane (light right/up axes).
        Vector2 LightPlane(Vector3 point)
        {
            const Vector3 forward = Vector3Negate(Sun);
            const Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, { 0.0f, 1.0f, 0.0f }));
            const Vector3 up = Vector3CrossProduct(right, forward);
            return { Vector3DotProduct(point, right), Vector3DotProduct(point, up) };
        }

        bool IsMultipleOf(float value, float step)
        {
            const float ratio = value / step;
            return std::fabs(ratio - std::round(ratio)) < 1e-2f;
        }
    }

    TEST_CASE(ShadowSnapLandsOnTexelGrid)
    {
        for (const Vector3 point : { Vector3{ 3.21f, 0.0f, -7.77f }, Vector3{ -40.5f, 0.0f, 12.34f }, Vector3{ 0.013f, 0.0f, 0.029f } })
        {
            const Vector2 snapped = LightPlane(SnapToShadowTexels(point, Sun, Texel));
            CHECK(IsMultipleOf(snapped.x, Texel));
            CHECK(IsMultipleOf(snapped.y, Texel));
        }
    }

    TEST_CASE(ShadowSnapMovesLessThanOneTexel)
    {
        const Vector3 point{ 17.3f, 0.0f, -5.9f };
        const Vector2 before = LightPlane(point);
        const Vector2 after = LightPlane(SnapToShadowTexels(point, Sun, Texel));
        CHECK(std::fabs(before.x - after.x) <= Texel * 0.5f + 1e-4f);
        CHECK(std::fabs(before.y - after.y) <= Texel * 0.5f + 1e-4f);
    }

    TEST_CASE(ShadowSnapKeepsDepthAlongSun)
    {
        // Snapping only slides the point across the shadow map, never towards or away from the sun.
        const Vector3 point{ -12.0f, 0.0f, 30.0f };
        const Vector3 snapped = SnapToShadowTexels(point, Sun, Texel);
        CHECK(std::fabs(Vector3DotProduct(point, Sun) - Vector3DotProduct(snapped, Sun)) < 1e-3f);
    }

    TEST_CASE(ShadowSnapIsStableForNearbyPoints)
    {
        // Two points within the same texel snap to the same place: no shimmer for tiny camera moves.
        const Vector3 a = SnapToShadowTexels({ 5.0f, 0.0f, 5.0f }, Sun, Texel);
        const Vector3 b = SnapToShadowTexels({ 5.0f + Texel * 0.1f, 0.0f, 5.0f }, Sun, Texel);
        const Vector2 pa = LightPlane(a);
        const Vector2 pb = LightPlane(b);
        CHECK(std::fabs(pa.x - pb.x) < 1e-4f || std::fabs(std::fabs(pa.x - pb.x) - Texel) < 1e-4f);
    }
}
