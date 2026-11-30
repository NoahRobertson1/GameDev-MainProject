#include "render/ViewModel.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>

namespace game
{
    namespace
    {
        constexpr float MuzzleFlashSeconds = 0.05f;
        constexpr float SlideCycleSeconds = 0.09f; // A pistol's slide, back and home again after a shot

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

        const FirearmDefinition& DefaultRifle()
        {
            static const FirearmDefinition rifle;
            return rifle;
        }
    }

    BoltPosition BoltPositionFor(FirearmAction action, float progress)
    {
        switch (action)
        {
        case FirearmAction::OpeningBolt:
            // Lift the handle, then draw the bolt back.
            return { RifleBoltLift * Phase(progress, 0.0f, 0.4f), RifleBoltTravel * Phase(progress, 0.35f, 1.0f) };
        case FirearmAction::Loading:
            return { RifleBoltLift, RifleBoltTravel };
        case FirearmAction::ClosingBolt:
            // Push it forward, then turn the handle down to lock it.
            return { RifleBoltLift * (1.0f - Phase(progress, 0.6f, 1.0f)), RifleBoltTravel * (1.0f - Phase(progress, 0.0f, 0.65f)) };
        default:
            return {};
        }
    }

    float SlideBack(FirearmAction action, float progress, float timeSinceShot, bool locked)
    {
        float back = locked ? 1.0f : 0.0f;
        if (action == FirearmAction::Racking)
        {
            // Pulled back, then let fly home.
            back = std::max(back, progress < 0.6f ? Phase(progress, 0.0f, 0.6f) : 1.0f - Phase(progress, 0.6f, 0.8f));
            if (progress >= 0.6f)
            {
                back = 1.0f - Phase(progress, 0.6f, 0.8f); // Let go: it is no longer held back
            }
        }
        if (timeSinceShot >= 0.0f && timeSinceShot < SlideCycleSeconds)
        {
            const float t = timeSinceShot / SlideCycleSeconds;
            back = std::max(back, t < 0.4f ? t / 0.4f : 1.0f - (t - 0.4f) / 0.6f);
        }
        return std::clamp(back, 0.0f, 1.0f);
    }

    float MagazineOut(FirearmAction action, float progress)
    {
        switch (action)
        {
        case FirearmAction::MagazineOut:
            return Phase(progress, 0.25f, 0.9f);
        case FirearmAction::MagazineIn:
            return 1.0f - Phase(progress, 0.2f, 0.8f);
        default:
            return 0.0f;
        }
    }

    Vector3 AimOffsetFor(const FirearmDefinition& weapon, const AttachmentDefinition* sight)
    {
        Vector3 offset = weapon.aimOffset;
        if (sight != nullptr)
        {
            offset.x -= weapon.opticMount.x;
            offset.y -= weapon.opticMount.y + sight->axisHeight;
            if (sight->eyeRelief > 0.0f)
            {
                offset.z = -sight->eyeRelief - (weapon.opticMount.z + sight->eyepieceZ);
            }
        }
        return offset;
    }

    void MoveViewModel(ViewModelPose& pose, const Matrix& rifle)
    {
        const Matrix toRifle = MatrixInvert(pose.rifle);
        const auto move = [&](Matrix& matrix) { matrix = MatrixMultiply(MatrixMultiply(matrix, toRifle), rifle); };
        const auto movePoint = [&](Vector3& point) { point = Vector3Transform(Vector3Transform(point, toRifle), rifle); };
        move(pose.bolt);
        move(pose.sleeve);
        for (ViewModelPart& part : pose.parts)
        {
            move(part.transform);
        }
        movePoint(pose.muzzle);
        movePoint(pose.caseExit);
        const Vector3 ahead = Vector3Add(pose.sightEye, pose.sightAhead);
        Vector3 aheadMoved = ahead;
        movePoint(pose.sightEye);
        movePoint(aheadMoved);
        pose.sightAhead = Vector3Normalize(Vector3Subtract(aheadMoved, pose.sightEye));
        pose.rifle = rifle;
    }

    Camera3D HandInspectionCamera(const Camera3D& camera, Vector3 centre, Vector3 orbit)
    {
        const Vector3 forward = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
        const Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, camera.up));
        const Vector3 up = Vector3CrossProduct(right, forward);
        Vector3 from = Vector3Negate(forward);
        from = Vector3RotateByAxisAngle(from, up, orbit.x * DEG2RAD);
        const Vector3 side = Vector3Normalize(Vector3CrossProduct(up, from));
        from = Vector3RotateByAxisAngle(from, side, -orbit.y * DEG2RAD);
        Camera3D looking = camera;
        looking.position = Vector3Add(centre, Vector3Scale(from, orbit.z));
        looking.target = centre;
        looking.up = up;
        return looking;
    }

    ViewModelPose ComputeViewModelPose(const ViewModelInput& input)
    {
        const FirearmDefinition& weapon = input.weapon != nullptr ? *input.weapon : DefaultRifle();
        const bool rifle = weapon.kind == FirearmKind::BoltAction;
        const bool pistol = weapon.kind == FirearmKind::SemiAuto;
        const bool knife = weapon.kind == FirearmKind::Melee;
        const float aim = knife ? 0.0f : SmoothStep(input.aim);
        const float hip = 1.0f - aim;
        // A long rifle swings and lags more than something held in the hand.
        const float weight = rifle ? 1.0f : 0.55f;

        // Held lower and a little to the right at the hip, muzzle turned in
        // towards the middle of the view and canted slightly.
        Vector3 position = Vector3Lerp(weapon.hipOffset, AimOffsetFor(weapon, input.sight), aim);
        float pitch = (rifle ? -0.045f : 0.0f) * hip;
        float yaw = (rifle ? 0.07f : 0.03f) * hip;
        float roll = (rifle ? -0.08f : -0.03f) * hip;
        if (knife)
        {
            // Held in the fist, the blade stands up out of it, tipped forward
            // and in towards the middle of the view, edge out: ready to thrust.
            pitch = 1.3f;
            yaw = 0.30f;
            roll = -0.35f;
        }

        // Walking: the weapon rises and falls with each step and sways with the stride.
        const float bob = input.bobStrength * (1.0f - 0.75f * aim);
        position.x += 0.007f * bob * std::sin(input.stridePhase);
        position.y -= 0.006f * bob * (0.5f - 0.5f * std::cos(2.0f * input.stridePhase));
        roll += 0.012f * bob * std::sin(input.stridePhase);

        // Running: carried low across the body, muzzle down and to the left,
        // bouncing with each stride. It turns about the right hand's grip, so
        // the butt stays by the hip. (A pistol or a knife: brought down and in.)
        const float lowered = SmoothStep(input.lowered);
        if (lowered > 0.0f)
        {
            const Vector3 grip = weapon.gripPivot;
            const Vector3 before = Vector3Transform(grip, PoseMatrix(Vector3Zero(), pitch, yaw, roll));
            if (rifle)
            {
                yaw += 0.5f * lowered;
                pitch += -0.15f * lowered;
                roll += 0.6f * lowered;
            }
            else
            {
                yaw += 0.25f * lowered;
                pitch += -0.75f * lowered;
                roll += 0.15f * lowered;
            }
            const Vector3 after = Vector3Transform(grip, PoseMatrix(Vector3Zero(), pitch, yaw, roll));
            position = Vector3Add(position, Vector3Subtract(before, after));
            position.x += (rifle ? -0.03f : -0.02f) * lowered;
            position.y += (rifle ? -0.07f : -0.16f) * lowered;
            position.z += (rifle ? -0.10f : 0.06f) * lowered;
        }
        position.x += 0.012f * lowered * input.bobStrength * std::sin(input.stridePhase);
        position.y -= 0.014f * lowered * input.bobStrength * (0.5f - 0.5f * std::cos(2.0f * input.stridePhase));
        roll += 0.05f * lowered * input.bobStrength * std::sin(input.stridePhase);

        // Turning: the weapon's weight makes it trail behind the view (turning
        // left, positive yaw rate, leaves the muzzle pointing a little right).
        const float lag = (1.0f - 0.6f * aim) * weight;
        yaw -= std::clamp(input.turnRate.x * 0.018f, -0.07f, 0.07f) * lag;
        pitch -= std::clamp(input.turnRate.y * 0.018f, -0.06f, 0.06f) * lag;
        position.x += std::clamp(input.turnRate.x * 0.004f, -0.02f, 0.02f) * lag;

        // Aiming drift: the same angles the bullet is given.
        pitch += input.sway.x;
        yaw -= input.sway.y;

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
            // Turned further to reach the magazine, dipping with each round.
            roll += 0.32f;
            yaw -= 0.12f;
            pitch -= 0.06f;
            position.y -= 0.045f + 0.006f * std::sin(progress * 3.14159f);
            position.x -= 0.02f;
            break;
        case FirearmAction::MagazineOut:
        case FirearmAction::MagazineIn:
        case FirearmAction::Racking:
        {
            // Brought in and tipped up, the butt turned towards the other hand.
            const float in = input.action == FirearmAction::MagazineOut ? Phase(progress, 0.0f, 0.35f)
                             : input.action == FirearmAction::Racking ? 1.0f - Phase(progress, 0.75f, 1.0f) : 1.0f;
            pitch += 0.35f * in;
            roll += 0.45f * in;
            yaw -= 0.10f * in;
            position.x -= 0.03f * in;
            position.y -= 0.03f * in;
            position.z += 0.07f * in;
            if (input.action == FirearmAction::MagazineIn)
            {
                position.y += 0.012f * std::sin(Phase(progress, 0.7f, 1.0f) * 3.14159f); // Knocked home
            }
            break;
        }
        case FirearmAction::Striking:
        {
            // Thrust straight out, point first, and drawn back more slowly.
            const float at = std::clamp(weapon.strikeAt, 0.05f, 0.95f);
            const float out = progress < at ? Phase(progress, 0.0f, at) : 1.0f - Phase(progress, at + 0.1f, 1.0f);
            // (The fist drives forward and in; the blade stays up out of it, so the forearm stays below the point.)
            pitch += -0.22f * out;
            yaw += -0.2f * out;
            roll += 0.15f * out;
            position.x -= 0.07f * out;
            position.y -= 0.01f * out;
            position.z -= 0.30f * out;
            break;
        }
        default:
            break;
        }

        // Aiming, the bolt knob is a hand's width in front of the eye: while
        // the hand is on it the rifle comes down off the eye and cants, so
        // the hand works it below the line of sight, and goes back up as the
        // hand returns to the grip.
        const float offTheEye = rifle ? SmoothStep(input.handOnBolt) * aim : 0.0f;
        position.y -= 0.08f * offTheEye;
        position.x += 0.015f * offTheEye;
        position.z += 0.03f * offTheEye;
        roll += 0.2f * offTheEye;
        pitch += 0.04f * offTheEye;

        // Recoil: a sharp push back into the shoulder and the muzzle flipping
        // up, settling over a few tenths of a second. (A pistol flips more
        // and comes back sooner; a knife has none.)
        const float t = input.timeSinceShot;
        const float kick = knife || t < 0.0f ? 0.0f : (t < 0.025f ? t / 0.025f : std::exp(-(t - 0.025f) * (rifle ? 11.0f : 16.0f)));
        const float tamed = input.suppressor != nullptr ? input.suppressor->recoilScale : 1.0f;
        position.z += (rifle ? 0.055f : 0.03f) * kick * tamed;
        position.y += (rifle ? 0.008f : 0.012f) * kick * tamed;
        pitch += (rifle ? 0.10f : 0.16f) * kick * tamed;

        const Matrix local = PoseMatrix(position, pitch, yaw, roll);
        const Matrix cameraToWorld = MatrixInvert(MatrixLookAt(input.camera.position, input.camera.target, input.camera.up));

        ViewModelPose pose;
        pose.rifle = MatrixMultiply(local, cameraToWorld);
        pose.bolt = pose.rifle;
        pose.sleeve = pose.rifle;
        const bool named = input.weapon != nullptr && !weapon.viewModel.empty();
        const auto model = [&](const std::string& name) { return named && !name.empty() ? ModelIdFromName(name) : ModelId{ 0 }; };
        pose.model = model(weapon.viewModel);

        Matrix slide = MatrixIdentity(); // What a pistol's slide (and anything fitted on it) is moved by, in the weapon's frame
        if (rifle)
        {
            const BoltPosition bolt = BoltPositionFor(input.action, progress);
            const Matrix boltLocal = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0.0f, -weapon.boreHeight, 0.0f),
                                                                                  MatrixRotateZ(bolt.lift)),
                                                                   MatrixTranslate(0.0f, weapon.boreHeight, 0.0f)),
                                                    MatrixTranslate(0.0f, 0.0f, bolt.slide));
            pose.bolt = MatrixMultiply(boltLocal, pose.rifle);
            pose.sleeve = MatrixMultiply(MatrixTranslate(0.0f, 0.0f, bolt.slide), pose.rifle);
            pose.boltModel = model(weapon.viewModel + "_bolt");
            pose.sleeveModel = model(weapon.viewModel + "_sleeve");
        }
        else if (pistol)
        {
            slide = MatrixTranslate(0.0f, 0.0f, weapon.boltTravel * SlideBack(input.action, progress, t, input.slideLocked));
            const Vector3 drawn = Vector3Scale(weapon.magazineDraw, MagazineOut(input.action, progress));
            pose.parts.push_back({ model(weapon.viewModel + "_slide"), MatrixMultiply(slide, pose.rifle) });
            pose.parts.push_back({ model(weapon.viewModel + "_magazine"),
                                   MatrixMultiply(MatrixTranslate(drawn.x, drawn.y, drawn.z), pose.rifle) });
        }

        // What is fitted: a sight on its rail (on a pistol, riding the slide), a suppressor on the muzzle.
        if (input.sight != nullptr && !knife)
        {
            const Matrix onSlide = MatrixMultiply(slide, pose.rifle);
            if (!weapon.opticRail.empty())
            {
                pose.parts.push_back({ model(weapon.opticRail), onSlide });
            }
            const Matrix mount = MatrixMultiply(MatrixTranslate(weapon.opticMount.x, weapon.opticMount.y, weapon.opticMount.z), onSlide);
            pose.parts.push_back({ named ? ModelIdFromName(input.sight->model) : ModelId{ 0 }, mount });
            pose.hasSight = true;
            pose.sightEye = Vector3Transform({ 0.0f, input.sight->axisHeight, input.sight->eyepieceZ }, mount);
            const Vector3 ahead = Vector3Transform({ 0.0f, input.sight->axisHeight, input.sight->eyepieceZ - 1.0f }, mount);
            pose.sightAhead = Vector3Normalize(Vector3Subtract(ahead, pose.sightEye));
        }
        float muzzleZ = weapon.muzzleZ;
        if (input.suppressor != nullptr && !knife)
        {
            pose.parts.push_back({ named ? ModelIdFromName(input.suppressor->model) : ModelId{ 0 },
                                   MatrixMultiply(MatrixTranslate(0.0f, weapon.boreHeight, weapon.muzzleZ), pose.rifle) });
            muzzleZ -= input.suppressor->length;
        }

        pose.muzzle = Vector3Transform({ 0.0f, weapon.boreHeight, muzzleZ - 0.01f }, pose.rifle);
        pose.caseExit = Vector3Transform(weapon.caseExit, pose.rifle);
        const bool flashes = !knife && input.suppressor == nullptr;
        pose.flash = flashes && t >= 0.0f && t < MuzzleFlashSeconds ? 1.0f - t / MuzzleFlashSeconds : 0.0f;
        return pose;
    }
}
