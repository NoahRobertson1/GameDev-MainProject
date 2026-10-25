#include "TestFramework.h"

#include "render/ViewModel.h"

#include <raymath.h>

#include <cmath>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        ViewModelInput LookingNorth()
        {
            ViewModelInput input;
            input.camera.position = { 3.0f, 1.65f, -2.0f };
            input.camera.target = { 3.0f, 1.65f, -12.0f };
            input.camera.up = { 0.0f, 1.0f, 0.0f };
            input.camera.fovy = 60.0f;
            return input;
        }

        // How far `point` is from the view's centre line.
        float OffCentre(const ViewModelInput& input, Vector3 point)
        {
            const Vector3 forward = Vector3Normalize(Vector3Subtract(input.camera.target, input.camera.position));
            const Vector3 relative = Vector3Subtract(point, input.camera.position);
            const Vector3 along = Vector3Scale(forward, Vector3DotProduct(relative, forward));
            return Vector3Length(Vector3Subtract(relative, along));
        }
    }

    TEST_CASE(ViewModelSightsLineUpWhenAiming)
    {
        ViewModelInput input = LookingNorth();
        input.aim = 1.0f;
        const ViewModelPose pose = ComputeViewModelPose(input);

        // Rear sight notch and front sight post tip (model space) are both on the view's centre line.
        const Vector3 rear = Vector3Transform({ 0.0f, 0.0f, 0.0f }, pose.rifle);
        const Vector3 front = Vector3Transform({ 0.0f, 0.0f, -0.495f }, pose.rifle);
        CHECK(OffCentre(input, rear) < 1e-3f);
        CHECK(OffCentre(input, front) < 1e-3f);
        CHECK(Near(Vector3Distance(rear, input.camera.position), -RifleAimOffset.z));
        CHECK(front.z < rear.z); // Pointing the way the camera looks
    }

    TEST_CASE(ViewModelHipIsLowAndToTheRight)
    {
        ViewModelInput input = LookingNorth();
        const ViewModelPose pose = ComputeViewModelPose(input);
        const Vector3 rear = Vector3Transform({ 0.0f, 0.0f, 0.0f }, pose.rifle);
        CHECK(rear.x > input.camera.position.x + 0.05f);
        CHECK(rear.y < input.camera.position.y - 0.05f);
    }

    TEST_CASE(ViewModelRecoilPushesBackThenSettles)
    {
        ViewModelInput input = LookingNorth();
        input.aim = 1.0f;
        const Vector3 settled = Vector3Transform({ 0.0f, 0.0f, 0.0f }, ComputeViewModelPose(input).rifle);
        input.timeSinceShot = 0.03f;
        const ViewModelPose kicked = ComputeViewModelPose(input);
        const Vector3 back = Vector3Transform({ 0.0f, 0.0f, 0.0f }, kicked.rifle);
        CHECK(back.z > settled.z + 0.03f); // Into the shoulder
        CHECK(kicked.flash > 0.0f);
        input.timeSinceShot = 1.0f;
        const ViewModelPose later = ComputeViewModelPose(input);
        CHECK(Vector3Distance(Vector3Transform({ 0.0f, 0.0f, 0.0f }, later.rifle), settled) < 0.002f);
        CHECK(later.flash == 0.0f);
    }

    TEST_CASE(ViewModelBoltOpensAndCloses)
    {
        const BoltPosition closed = BoltPositionFor(FirearmAction::Ready, 1.0f);
        CHECK(closed.lift == 0.0f && closed.slide == 0.0f);

        // Opening: the handle lifts before the bolt slides back.
        const BoltPosition lifting = BoltPositionFor(FirearmAction::OpeningBolt, 0.2f);
        CHECK(lifting.lift > 0.0f && lifting.slide == 0.0f);
        const BoltPosition open = BoltPositionFor(FirearmAction::OpeningBolt, 1.0f);
        CHECK(Near(open.lift, RifleBoltLift) && Near(open.slide, RifleBoltTravel));
        CHECK(Near(BoltPositionFor(FirearmAction::Loading, 0.5f).slide, RifleBoltTravel));

        // Closing: forward first, then the handle turns down.
        const BoltPosition forward = BoltPositionFor(FirearmAction::ClosingBolt, 0.6f);
        CHECK(forward.slide < 0.01f && Near(forward.lift, RifleBoltLift));
        const BoltPosition locked = BoltPositionFor(FirearmAction::ClosingBolt, 1.0f);
        CHECK(Near(locked.lift, 0.0f) && Near(locked.slide, 0.0f));
    }

    TEST_CASE(ViewModelSleeveSlidesWithTheBoltWithoutTurning)
    {
        ViewModelInput input = LookingNorth();
        input.aim = 1.0f;
        input.action = FirearmAction::OpeningBolt;
        input.actionProgress = 1.0f;
        const ViewModelPose pose = ComputeViewModelPose(input);

        // The handle's root turns up about the bore and slides back; the
        // safety on top of the sleeve only slides back.
        const Vector3 handle{ 0.012f, RifleBoreHeight, 0.222f };
        const Vector3 safety{ 0.0f, RifleBoreHeight + 0.0102f, 0.246f };
        const auto inRifle = [&](Vector3 world) { return Vector3Transform(world, MatrixInvert(pose.rifle)); };
        const Vector3 handleMoved = inRifle(Vector3Transform(handle, pose.bolt));
        const Vector3 safetyMoved = inRifle(Vector3Transform(safety, pose.sleeve));
        CHECK(Near(handleMoved.x, 0.0f) && Near(handleMoved.y, RifleBoreHeight + 0.012f)); // Turned 90 degrees up
        CHECK(Near(handleMoved.z, handle.z + RifleBoltTravel));
        CHECK(Near(safetyMoved.x, safety.x) && Near(safetyMoved.y, safety.y));
        CHECK(Near(safetyMoved.z, safety.z + RifleBoltTravel));
    }
}
