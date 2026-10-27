#include "render/ViewModel.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>

namespace game
{
    namespace
    {
        constexpr float MuzzleFlashSeconds = 0.05f;

        float SmoothStep(float t)
        {
            t = std::clamp(t, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        // 0 -> 1 over [from, to] of `t`, eased.
        float Phase(float t, float from, float to)
        {
            return SmoothStep((t - from) / (to - from));
        }

        // Rotation then translation, in raylib's order (applied left to right).
        Matrix PoseMatrix(Vector3 position, float pitch, float yaw, float roll)
        {
            const Matrix rotation = MatrixMultiply(MatrixMultiply(MatrixRotateZ(roll), MatrixRotateX(pitch)), MatrixRotateY(yaw));
            return MatrixMultiply(rotation, MatrixTranslate(position.x, position.y, position.z));
        }
    }

    BoltPosition BoltPositionFor(FirearmAction action, float progress)
    {
        switch (action)
        {
        case FirearmAction::Ready:
        case FirearmAction::Recovering:
            return {};
        case FirearmAction::OpeningBolt:
            // Lift the handle, then draw the bolt back.
            return { RifleBoltLift * Phase(progress, 0.0f, 0.4f), RifleBoltTravel * Phase(progress, 0.35f, 1.0f) };
        case FirearmAction::Loading:
            return { RifleBoltLift, RifleBoltTravel };
        case FirearmAction::ClosingBolt:
            // Push it forward, then turn the handle down to lock it.
            return { RifleBoltLift * (1.0f - Phase(progress, 0.6f, 1.0f)), RifleBoltTravel * (1.0f - Phase(progress, 0.0f, 0.65f)) };
        }
        return {};
    }

    void MoveViewModel(ViewModelPose& pose, const Matrix& rifle)
    {
        const Matrix toRifle = MatrixInvert(pose.rifle);
        pose.bolt = MatrixMultiply(MatrixMultiply(pose.bolt, toRifle), rifle);
        pose.sleeve = MatrixMultiply(MatrixMultiply(pose.sleeve, toRifle), rifle);
        pose.muzzle = Vector3Transform(Vector3Transform(pose.muzzle, toRifle), rifle);
        pose.caseExit = Vector3Transform(Vector3Transform(pose.caseExit, toRifle), rifle);
        pose.rifle = rifle;
    }

    ViewModelPose ComputeViewModelPose(const ViewModelInput& input)
    {
        const float aim = SmoothStep(input.aim);
        const float hip = 1.0f - aim;

        // Held lower and a little to the right at the hip, muzzle turned in
        // towards the middle of the view and canted slightly.
        Vector3 position = Vector3Lerp(RifleHipOffset, RifleAimOffset, aim);
        float pitch = -0.045f * hip;
        float yaw = 0.07f * hip;
        float roll = -0.08f * hip;

        // Walking: the rifle rises and falls with each step and sways with the stride.
        const float bob = input.bobStrength * (1.0f - 0.75f * aim);
        position.x += 0.007f * bob * std::sin(input.stridePhase);
        position.y -= 0.006f * bob * (0.5f - 0.5f * std::cos(2.0f * input.stridePhase));
        roll += 0.012f * bob * std::sin(input.stridePhase);

        // Running: carried low across the body, muzzle down and to the left,
        // bouncing with each stride. It turns about the right hand's grip, so
        // the butt stays by the hip.
        const float lowered = SmoothStep(input.lowered);
        if (lowered > 0.0f)
        {
            const Vector3 grip{ 0.0f, -0.09f, 0.33f };
            const Vector3 before = Vector3Transform(grip, PoseMatrix(Vector3Zero(), pitch, yaw, roll));
            yaw += 0.5f * lowered;
            pitch += -0.15f * lowered;
            roll += 0.6f * lowered;
            const Vector3 after = Vector3Transform(grip, PoseMatrix(Vector3Zero(), pitch, yaw, roll));
            position = Vector3Add(position, Vector3Subtract(before, after));
            position.x += -0.03f * lowered;
            position.y += -0.07f * lowered;
            position.z += -0.10f * lowered;
        }
        position.x += 0.012f * lowered * input.bobStrength * std::sin(input.stridePhase);
        position.y -= 0.014f * lowered * input.bobStrength * (0.5f - 0.5f * std::cos(2.0f * input.stridePhase));
        roll += 0.05f * lowered * input.bobStrength * std::sin(input.stridePhase);

        // Turning: the rifle's weight makes it trail behind the view (turning
        // left, positive yaw rate, leaves the muzzle pointing a little right).
        const float lag = 1.0f - 0.6f * aim;
        yaw -= std::clamp(input.turnRate.x * 0.018f, -0.07f, 0.07f) * lag;
        pitch -= std::clamp(input.turnRate.y * 0.018f, -0.06f, 0.06f) * lag;
        position.x += std::clamp(input.turnRate.x * 0.004f, -0.02f, 0.02f) * lag;

        // Aiming drift: the same angles the bullet is given.
        pitch += input.sway.x;
        yaw -= input.sway.y;

        // Working the bolt: the rifle tips a little to the right; loading
        // turns it further to reach the magazine, and dips with each round.
        const float progress = input.actionProgress;
        switch (input.action)
        {
        case FirearmAction::OpeningBolt:
        case FirearmAction::ClosingBolt:
        {
            // Rolled over to the left and brought in, so the bolt handle shows as it is worked.
            const float tilt = std::sin(progress * 3.14159f);
            roll += 0.26f * tilt;
            yaw -= 0.04f * tilt;
            position.x -= 0.025f * tilt;
            position.y -= 0.018f * tilt;
            break;
        }
        case FirearmAction::Loading:
            roll += 0.32f;
            yaw -= 0.12f;
            pitch -= 0.06f;
            position.y -= 0.045f + 0.006f * std::sin(progress * 3.14159f);
            position.x -= 0.02f;
            break;
        default:
            break;
        }

        // Aiming, the bolt knob is a hand's width in front of the eye: while
        // the hand is on it the rifle comes down off the eye and cants, so
        // the hand works it below the line of sight, and goes back up as the
        // hand returns to the grip.
        const float offTheEye = SmoothStep(input.handOnBolt) * aim;
        position.y -= 0.08f * offTheEye;
        position.x += 0.015f * offTheEye;
        position.z += 0.03f * offTheEye;
        roll += 0.2f * offTheEye;
        pitch += 0.04f * offTheEye;

        // Recoil: a sharp push back into the shoulder and the muzzle flipping
        // up, settling over a few tenths of a second.
        const float t = input.timeSinceShot;
        const float kick = t < 0.0f ? 0.0f : (t < 0.025f ? t / 0.025f : std::exp(-(t - 0.025f) * 11.0f));
        position.z += 0.055f * kick;
        position.y += 0.008f * kick;
        pitch += 0.10f * kick;

        const Matrix local = PoseMatrix(position, pitch, yaw, roll);
        const Matrix cameraToWorld = MatrixInvert(MatrixLookAt(input.camera.position, input.camera.target, input.camera.up));

        ViewModelPose pose;
        pose.rifle = MatrixMultiply(local, cameraToWorld);

        const BoltPosition bolt = BoltPositionFor(input.action, progress);
        const Matrix boltLocal = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0.0f, -RifleBoreHeight, 0.0f),
                                                                              MatrixRotateZ(bolt.lift)),
                                                               MatrixTranslate(0.0f, RifleBoreHeight, 0.0f)),
                                                MatrixTranslate(0.0f, 0.0f, bolt.slide));
        pose.bolt = MatrixMultiply(boltLocal, pose.rifle);
        pose.sleeve = MatrixMultiply(MatrixTranslate(0.0f, 0.0f, bolt.slide), pose.rifle);
        pose.muzzle = Vector3Transform({ 0.0f, RifleBoreHeight, RifleMuzzleZ - 0.01f }, pose.rifle);
        pose.caseExit = Vector3Transform(RifleCaseExit, pose.rifle);
        pose.flash = t >= 0.0f && t < MuzzleFlashSeconds ? 1.0f - t / MuzzleFlashSeconds : 0.0f;
        return pose;
    }
}
