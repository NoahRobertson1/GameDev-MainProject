#include "TestFramework.h"

#include "render/Frustum.h"

#include <raymath.h>

#include <cmath>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        // At the origin, looking along -Z, 60 degrees vertical, 16:9.
        Frustum TestFrustum()
        {
            Camera3D camera{};
            camera.position = { 0.0f, 0.0f, 0.0f };
            camera.target = { 0.0f, 0.0f, -1.0f };
            camera.up = { 0.0f, 1.0f, 0.0f };
            camera.fovy = 60.0f;
            return Frustum::FromCamera(camera, 16.0f / 9.0f, 0.1f, 200.0f);
        }
    }

    TEST_CASE(FrustumSeesWhatIsInFront)
    {
        const Frustum frustum = TestFrustum();
        CHECK(frustum.ContainsSphere({ 0.0f, 0.0f, -10.0f }, 0.5f));
        CHECK(!frustum.ContainsSphere({ 0.0f, 0.0f, 10.0f }, 0.5f));   // Behind
        CHECK(!frustum.ContainsSphere({ 0.0f, 0.0f, -250.0f }, 1.0f)); // Beyond the far plane
        CHECK(frustum.ContainsSphere({ 0.0f, 0.0f, 5.0f }, 6.0f));     // Behind, but big enough to reach into view
    }

    TEST_CASE(FrustumEdgesMatchTheFieldOfView)
    {
        const Frustum frustum = TestFrustum();
        const float halfHeight = std::tan(30.0f * DEG2RAD);  // At 1 m ahead
        const float halfWidth = halfHeight * 16.0f / 9.0f;

        // 100 m ahead: just inside and just outside each edge.
        CHECK(frustum.ContainsSphere({ halfWidth * 99.0f, 0.0f, -100.0f }, 0.01f));
        CHECK(!frustum.ContainsSphere({ halfWidth * 101.0f, 0.0f, -100.0f }, 0.01f));
        CHECK(frustum.ContainsSphere({ -halfWidth * 99.0f, 0.0f, -100.0f }, 0.01f));
        CHECK(!frustum.ContainsSphere({ -halfWidth * 101.0f, 0.0f, -100.0f }, 0.01f));
        CHECK(frustum.ContainsSphere({ 0.0f, halfHeight * 99.0f, -100.0f }, 0.01f));
        CHECK(!frustum.ContainsSphere({ 0.0f, halfHeight * 101.0f, -100.0f }, 0.01f));
        CHECK(!frustum.ContainsSphere({ 0.0f, -halfHeight * 101.0f, -100.0f }, 0.01f));
    }

    TEST_CASE(FrustumBoxTest)
    {
        const Frustum frustum = TestFrustum();
        CHECK(frustum.ContainsBox({ -1.0f, -1.0f, -20.0f }, { 1.0f, 1.0f, -10.0f }));
        CHECK(!frustum.ContainsBox({ -1.0f, -1.0f, 10.0f }, { 1.0f, 1.0f, 20.0f }));
        // A large ground chunk under and around the camera is partly in view.
        CHECK(frustum.ContainsBox({ -32.0f, -2.0f, -32.0f }, { 32.0f, -1.0f, 32.0f }));
    }
}
