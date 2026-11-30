#include "player/PlayerBody.h"

#include "animation/Animator.h"
#include "animation/Humanoid.h"
#include "animation/PoseEditor.h"
#include "animation/Ragdoll.h"
#include "health/BodyHealth.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>

namespace game
{
    namespace
    {
        constexpr float Pi = 3.14159265359f;
        constexpr float TwoPi = 2.0f * Pi;
        constexpr Vector3 Up{ 0.0f, 1.0f, 0.0f };

        constexpr float MovingSpeed = 0.3f;        // Metres per second: slower than this counts as standing
        constexpr float BackwardsFrom = 1.75f;     // Radians off the view (~100 degrees): going this far back, the legs step backwards...
        constexpr float ForwardsAgainFrom = 1.40f; // ...until it is less than this (~80 degrees)
        constexpr float FacedAgain = 0.05f;        // Radians: turning on the spot stops this close

        float MoveTowards(float current, float target, float maxDelta)
        {
            return current + std::clamp(target - current, -maxDelta, maxDelta);
        }

        float LerpAngle(float from, float to, float t)
        {
            return from + std::remainder(to - from, TwoPi) * t;
        }

        // The way the body faces (characters face +Z) when looking along the player's yaw.
        float Facing(const PlayerController& controller)
        {
            return controller.yaw + Pi;
        }

        bool IsDead(const World& world, EntityID player)
        {
            const BodyHealth* health = world.BodyHealths().Get(player);
            return health != nullptr && health->dead;
        }

        Matrix ModelToWorld(float scale, float yaw, Vector3 position)
        {
            return MatrixMultiply(MatrixMultiply(MatrixScale(scale, scale, scale), MatrixRotateY(yaw)),
                                  MatrixTranslate(position.x, position.y, position.z));
        }
    }

    void UpdatePlayerBody(World& world, EntityID player, const CharacterRigLibrary& rigs, const PlayerSettings& settings,
                          float deltaSeconds)
    {
        CharacterBody* body = world.Characters().Get(player);
        const PlayerController* controller = world.Players().Get(player);
        const CharacterRig* rig = body != nullptr ? rigs.Find(body->character) : nullptr;
        if (controller == nullptr || rig == nullptr)
        {
            return;
        }
        const PlayerBodySettings& tuning = settings.body;
        body->previousYaw = body->yaw;
        body->previousHandOnBolt = body->handOnBolt;
        body->previousHandLoading = body->handLoading;

        body->animator.armed = world.Firearms().Has(player); // Walks and runs as one carrying a rifle...
        body->animator.armedCrouch = false;                  // ...but crouches deep, so the eyes reach the camera

        // Killed: the body goes limp and falls where it stands (or, without
        // a ragdoll, plays its death).
        if (IsDead(world, player))
        {
            if (rig->ragdoll.valid)
            {
                if (!world.Ragdolls().Has(player))
                {
                    StartCharacterRagdoll(world, *rig, player, deltaSeconds);
                }
            }
            else if (!body->animator.actionHold || body->animator.action != rig->ClipIndex("death"))
            {
                PlayAction(*rig, body->animator, "death", true);
            }
            body->handOnBolt = 0.0f;
            body->handLoading = 0.0f;
            body->moveSpeed = 0.0f;
            UpdateAnimator(*rig, body->animator, 0.0f, body->crouch, deltaSeconds);
            return;
        }

        // The legs: towards the way the player moves, as far as they can turn
        // from the view; standing still, they stay put until the view turns
        // too far, then step round to face it.
        const float facing = Facing(*controller);
        const float speed = std::hypot(controller->velocity.x, controller->velocity.z);
        float target = body->yaw;
        float stepping = speed;
        if (speed > MovingSpeed)
        {
            float relative = std::remainder(std::atan2(controller->velocity.x, controller->velocity.z) - facing, TwoPi);
            body->animator.backwards = std::fabs(relative) > (body->animator.backwards ? ForwardsAgainFrom : BackwardsFrom);
            if (body->animator.backwards)
            {
                relative = std::remainder(relative + Pi, TwoPi);
            }
            target = facing + std::clamp(relative, -tuning.maxLegTwist, tuning.maxLegTwist);
            body->turningOnTheSpot = false;
        }
        else
        {
            const float twist = std::remainder(body->yaw - facing, TwoPi);
            body->turningOnTheSpot = body->turningOnTheSpot ? std::fabs(twist) > FacedAgain : std::fabs(twist) > tuning.standingTwist;
            if (body->turningOnTheSpot)
            {
                target = facing;
                stepping = std::max(speed, tuning.turnStepSpeed);
                body->animator.backwards = false;
            }
        }
        const float turn = std::clamp(std::remainder(target - body->yaw, TwoPi), -tuning.legTurnSpeed * deltaSeconds,
                                      tuning.legTurnSpeed * deltaSeconds);
        body->yaw = std::remainder(body->yaw + turn, TwoPi);

        // The right hand leaves the grip for the bolt as soon as the shot is
        // away, and goes to the magazine to load.
        float onBolt = 0.0f;
        float loading = 0.0f;
        float handRate = 1.0f;
        if (const Firearm* firearm = world.Firearms().Get(player))
        {
            switch (firearm->action)
            {
            case FirearmAction::Recovering:
            case FirearmAction::OpeningBolt:
            case FirearmAction::ClosingBolt:
                onBolt = firearm->definition.kind == FirearmKind::BoltAction ? 1.0f : 0.0f;
                break;
            case FirearmAction::Loading:
                onBolt = 1.0f;
                loading = 1.0f;
                break;
            default: // Ready; a pistol's magazine and slide, a knife's strike: the hands stay where they are
                break;
            }
            handRate = 1.0f / firearm->definition.hands.moveTime;
        }
        body->handOnBolt = MoveTowards(body->handOnBolt, onBolt, handRate * deltaSeconds);
        body->handLoading = MoveTowards(body->handLoading, loading, handRate * deltaSeconds);

        // Crouching only as low as the player's eyes go (the clips may crouch deeper).
        float crouchDepth = 1.0f;
        if (const HumanoidBones& bones = rig->humanoid; bones.valid && bones.standingEyeHeight > bones.crouchingEyeHeight)
        {
            crouchDepth = std::clamp((bones.standingEyeHeight * body->scale - settings.crouchingEyeHeight) /
                                         ((bones.standingEyeHeight - bones.crouchingEyeHeight) * body->scale),
                                     0.0f, 1.0f);
        }
        body->crouch = controller->crouchBlend * crouchDepth;
        body->moveSpeed = stepping;
        if (const BodyHealth* health = world.BodyHealths().Get(player))
        {
            SetLimp(body->animator, LimpingLeg(*health), deltaSeconds);
        }
        UpdateAnimator(*rig, body->animator, stepping, body->crouch, deltaSeconds);
    }

    bool PosePlayerBody(const World& world, EntityID player, const CharacterRigLibrary& rigs, const PlayerSettings& settings,
                        const PlayerBodyView& view, CharacterDraw& out)
    {
        const CharacterBody* body = world.Characters().Get(player);
        const PlayerController* controller = world.Players().Get(player);
        const Transform* transform = world.Transforms().Get(player);
        const CharacterRig* rig = body != nullptr ? rigs.Find(body->character) : nullptr;
        if (controller == nullptr || transform == nullptr || rig == nullptr)
        {
            return false;
        }
        const PlayerBodySettings& tuning = settings.body;
        const HumanoidBones& bones = rig->humanoid;
        const bool dead = IsDead(world, player);
        const bool holding = !dead && bones.valid && view.rifle != nullptr && view.bolt != nullptr && view.hands != nullptr;

        thread_local Pose pose;
        thread_local std::vector<Matrix> modelSpace;

        // Gone limp: drawn where the ragdoll has fallen, seen from inside its head.
        if (const Ragdoll* ragdoll = world.Ragdolls().Get(player); ragdoll != nullptr && rig->ragdoll.valid)
        {
            RagdollModelSpace(*rig, *ragdoll, view.alpha, modelSpace);
            out.character = body->character;
            out.transform = ragdoll->modelToWorld;
            out.position = transform->position;
            out.cull = false;
            SkinningMatrices(rig->skeleton, modelSpace, out.bones);
            out.hidden.clear();
            out.overlayHidden.clear();
            if (view.firstPerson && bones.valid)
            {
                out.hidden.assign(rig->skeleton.Count(), 0.0f);
                out.hidden[static_cast<std::size_t>(bones.head)] = 1.0f;
                out.hidden[static_cast<std::size_t>(bones.neck)] = 1.0f;
            }
            return true;
        }

        // The walking, a little further on to match the camera (as for other characters).
        AnimatorState state = body->animator;
        UpdateAnimator(*rig, state, state.speed, state.crouch, view.alpha * view.stepSeconds);
        EvaluateAnimator(*rig, state, pose);
        PoseEditor editor(rig->skeleton, pose, modelSpace);

        // Holding the rifle, the upper body stays steady as the legs walk:
        // its standing pose (upright on crouched legs too), with only a little
        // of the stride's sway.
        if (holding)
        {
            thread_local Pose steadyPose;
            thread_local std::vector<Matrix> steady;
            AnimatorState still = state;
            still.speed = 0.0f;
            still.crouch = 0.0f;
            still.limp = 0.0f;
            EvaluateAnimator(*rig, still, steadyPose);
            ModelSpacePose(rig->skeleton, steadyPose, steady);
            SteadyUpperBody(editor, bones, steady, tuning.steadyUpperBody * (1.0f - view.lowered)); // Running, it moves with the run
        }

        // The upper body faces the view (a rifle held to the right shoulder
        // turns the chest a little right) and bends with it; the head turns
        // back to look straight along the view.
        const float legs = LerpAngle(body->previousYaw, body->yaw, view.alpha);
        const float facing = Facing(*controller);
        const float stance = holding ? tuning.stanceTwist * (1.0f - view.lowered) : 0.0f;
        if (bones.valid && !dead)
        {
            const float bend = controller->pitch > 0.0f ? tuning.spineBend : tuning.spineBendDown;
            TurnUpperBody(editor, bones, std::remainder(facing - legs, TwoPi) - stance, controller->pitch * bend);
            editor.Rotate(bones.neck, QuaternionFromAxisAngle(Up, stance));
            const Vector3 right = Vector3RotateByQuaternion({ -1.0f, 0.0f, 0.0f }, QuaternionFromAxisAngle(Up, std::remainder(facing - legs, TwoPi)));
            editor.Rotate(bones.neck, QuaternionFromAxisAngle(right, controller->pitch * (1.0f - bend)));
        }

        // Placed so its eye is at the camera (the feet stay near the ground).
        const Vector3 feet = Vector3Lerp(controller->previousPosition, transform->position, view.alpha);
        const float scale = body->scale;
        Vector3 position = feet;
        if (bones.valid && !dead)
        {
            const Vector3 eye = Vector3RotateByQuaternion(Vector3Scale(editor.Point(bones.head, bones.eye), scale),
                                                          QuaternionFromAxisAngle(Up, legs));
            position = { view.eye.x - eye.x,
                         std::clamp(view.eye.y - eye.y, feet.y - tuning.maxBodyShift, feet.y + tuning.maxBodyShift),
                         view.eye.z - eye.z };
        }
        const Matrix modelToWorld = ModelToWorld(scale, legs, position);

        // The hands on the rifle.
        if (holding)
        {
            const Matrix worldToModel = MatrixInvert(modelToWorld);
            FirearmHold hold;
            hold.rifle = MatrixMultiply(*view.rifle, worldToModel);
            hold.bolt = MatrixMultiply(*view.bolt, worldToModel);
            if (view.lowered > 0.0f && view.twoHanded)
            {
                // Running: moved towards where the run's own hands carry it.
                const Matrix boltInRifle = MatrixMultiply(hold.bolt, MatrixInvert(hold.rifle));
                const Matrix carried = CarriedFirearm(editor, bones, *view.hands, { 0.0f, 1.0f, 0.0f });
                const Quaternion turn = QuaternionSlerp(RotationOf(hold.rifle), RotationOf(carried), view.lowered);
                const Vector3 at = Vector3Lerp({ hold.rifle.m12, hold.rifle.m13, hold.rifle.m14 }, { carried.m12, carried.m13, carried.m14 },
                                               view.lowered);
                const float size = Vector3Length({ hold.rifle.m0, hold.rifle.m1, hold.rifle.m2 }); // Its true size in the scaled body
                hold.rifle = MatrixMultiply(MatrixMultiply(MatrixScale(size, size, size), QuaternionToMatrix(turn)),
                                            MatrixTranslate(at.x, at.y, at.z));
                hold.bolt = MatrixMultiply(boltInRifle, hold.rifle);
                if (view.carried != nullptr)
                {
                    *view.carried = MatrixMultiply(hold.rifle, modelToWorld);
                }
            }
            hold.hands = view.hands;
            hold.leftHand = view.twoHanded;
            Matrix viewInModel{};
            if (view.viewFrame != nullptr)
            {
                viewInModel = MatrixMultiply(*view.viewFrame, worldToModel);
                hold.view = &viewInModel;
            }
            hold.onBolt = body->previousHandOnBolt + (body->handOnBolt - body->previousHandOnBolt) * view.alpha;
            hold.loading = body->previousHandLoading + (body->handLoading - body->previousHandLoading) * view.alpha;
            HoldFirearm(editor, bones, hold, rig->skeleton.rest);
        }

        out.character = body->character;
        out.transform = modelToWorld;
        out.position = feet;
        out.cull = false;
        SkinningMatrices(rig->skeleton, modelSpace, out.bones);

        // Seen from inside: no head, and the arms holding the rifle are drawn
        // with it, over the world.
        out.hidden.clear();
        out.overlayHidden.clear();
        if (view.firstPerson && bones.valid)
        {
            out.hidden.assign(rig->skeleton.Count(), 0.0f);
            out.hidden[static_cast<std::size_t>(bones.head)] = 1.0f;
            out.hidden[static_cast<std::size_t>(bones.neck)] = 1.0f;
            if (holding)
            {
                out.overlayHidden.assign(rig->skeleton.Count(), 1.0f);
                for (const ArmBones* arm : { &bones.left, &bones.right })
                {
                    for (const int bone : BonesBelow(rig->skeleton, arm->upperArm))
                    {
                        out.hidden[static_cast<std::size_t>(bone)] = 1.0f;
                        out.overlayHidden[static_cast<std::size_t>(bone)] = 0.0f;
                    }
                }
            }
        }
        return true;
    }

    std::optional<Camera3D> DeadPlayerView(const World& world, EntityID player, const CharacterRigLibrary& rigs, float alpha,
                                           float stepSeconds)
    {
        const CharacterBody* body = world.Characters().Get(player);
        const PlayerController* controller = world.Players().Get(player);
        const Transform* transform = world.Transforms().Get(player);
        const CharacterRig* rig = body != nullptr ? rigs.Find(body->character) : nullptr;
        if (!IsDead(world, player) || controller == nullptr || transform == nullptr || rig == nullptr || !rig->humanoid.valid)
        {
            return std::nullopt;
        }
        thread_local Pose pose;
        thread_local std::vector<Matrix> modelSpace;
        Matrix modelToWorld{};
        if (const Ragdoll* ragdoll = world.Ragdolls().Get(player); ragdoll != nullptr && rig->ragdoll.valid)
        {
            RagdollModelSpace(*rig, *ragdoll, alpha, modelSpace);
            modelToWorld = ragdoll->modelToWorld;
        }
        else
        {
            AnimatorState state = body->animator;
            UpdateAnimator(*rig, state, state.speed, state.crouch, alpha * stepSeconds);
            EvaluateAnimator(*rig, state, pose);
            ModelSpacePose(rig->skeleton, pose, modelSpace);
            const Vector3 feet = Vector3Lerp(controller->previousPosition, transform->position, alpha);
            modelToWorld = ModelToWorld(body->scale, LerpAngle(body->previousYaw, body->yaw, alpha), feet);
        }

        // The head's own frame: +Z out of the face, +Y up through the crown.
        const Matrix head = MatrixMultiply(modelSpace[static_cast<std::size_t>(rig->humanoid.head)], modelToWorld);
        const Vector3 origin = Vector3Transform(Vector3Zero(), head);
        Camera3D camera{};
        camera.position = Vector3Transform(rig->humanoid.eye, head);
        camera.target = Vector3Add(camera.position, Vector3Normalize(Vector3Subtract(Vector3Transform({ 0.0f, 0.0f, 1.0f }, head), origin)));
        camera.up = Vector3Normalize(Vector3Subtract(Vector3Transform({ 0.0f, 1.0f, 0.0f }, head), origin));
        camera.projection = CAMERA_PERSPECTIVE;
        return camera;
    }
}
