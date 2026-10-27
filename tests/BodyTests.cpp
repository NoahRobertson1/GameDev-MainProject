#include "TestFramework.h"
#include "SampleRegion.h"

#include "animation/Animator.h"
#include "animation/CharacterRig.h"
#include "animation/Humanoid.h"
#include "animation/PoseEditor.h"
#include "combat/CombatLoader.h"
#include "combat/Firearms.h"
#include "player/PlayerBody.h"
#include "player/PlayerController.h"
#include "render/ViewModel.h"
#include "world/EntityFactory.h"
#include "world/RegionLoader.h"
#include "world/World.h"

#include <raymath.h>

#include <array>
#include <cmath>
#include <optional>
#include <string>

namespace game
{
    namespace
    {
        constexpr float Pi = 3.14159265359f;

        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        bool Near(Vector3 a, Vector3 b, float tolerance = 1e-3f)
        {
            return Vector3Distance(a, b) <= tolerance;
        }

        float AngleBetween(float a, float b)
        {
            return std::fabs(std::remainder(a - b, 2.0f * Pi));
        }

        // The mannequin, with its feet measured and its bones found as the
        // asset catalogue names them.
        const CharacterRig* Mannequin()
        {
            static const std::optional<CharacterRig> rig = []() -> std::optional<CharacterRig> {
                const auto& data = testdata::SampleRegion();
                const CharacterDefinition* definition = FindCharacter(data.catalogue, "mannequin");
                if (definition == nullptr)
                {
                    return std::nullopt;
                }
                std::optional<CharacterRig> loaded = LoadCharacterRig(
                    (data.dataRoot.parent_path() / "assets" / definition->file).string(), "mannequin");
                if (loaded)
                {
                    PrepareLocomotion(*loaded, { definition->leftAnkle, definition->leftToe, definition->rightAnkle, definition->rightToe });
                    PrepareHumanoid(*loaded, { definition->spine, definition->neck, definition->head, definition->leftArm,
                                               definition->rightArm, definition->eye });
                }
                return loaded;
            }();
            return rig ? &*rig : nullptr;
        }

        // Where the hand's knuckles are on average: the hand's "fingers" direction is from the wrist to here.
        Vector3 Knuckles(const PoseEditor& editor, const ArmBones& arm)
        {
            Vector3 sum = Vector3Zero();
            for (const std::vector<int>& finger : arm.fingers)
            {
                sum = Vector3Add(sum, editor.Position(finger.front()));
            }
            return Vector3Scale(sum, 1.0f / static_cast<float>(arm.fingers.size()));
        }

        // A bone's model-space matrix from its skinning matrix (skin = inverse bind, then model).
        Matrix ModelSpaceFromSkin(const Skeleton& skeleton, const std::vector<Matrix>& skin, int bone)
        {
            return MatrixMultiply(MatrixInvert(skeleton.inverseBind[static_cast<std::size_t>(bone)]), skin[static_cast<std::size_t>(bone)]);
        }
    }

    TEST_CASE(BonesAreSortedWithEachBonesDescendantsStraightAfterIt)
    {
        const CharacterRig* rig = Mannequin();
        CHECK(rig != nullptr);
        if (rig == nullptr)
        {
            return;
        }
        const Skeleton& skeleton = rig->skeleton;
        CHECK(skeleton.order.size() == skeleton.Count());
        for (std::size_t bone = 0; bone < skeleton.Count(); ++bone)
        {
            const int index = skeleton.orderIndex[bone];
            CHECK(skeleton.order[static_cast<std::size_t>(index)] == static_cast<int>(bone));
            if (const int parent = skeleton.parents[bone]; parent >= 0)
            {
                CHECK(skeleton.orderIndex[static_cast<std::size_t>(parent)] < index);
            }
            // Everything in its run has it as an ancestor.
            for (int k = index + 1; k < skeleton.subtreeEnd[bone]; ++k)
            {
                int ancestor = skeleton.order[static_cast<std::size_t>(k)];
                while (ancestor >= 0 && ancestor != static_cast<int>(bone))
                {
                    ancestor = skeleton.parents[static_cast<std::size_t>(ancestor)];
                }
                CHECK(ancestor == static_cast<int>(bone));
            }
        }

        Skeleton looped;
        looped.names = { "a", "b" };
        looped.parents = { 1, 0 };
        CHECK(!SortBones(looped));
    }

    TEST_CASE(PoseEditorTurnsBonesInModelSpaceAndKeepsThePoseInStep)
    {
        const CharacterRig* rig = Mannequin();
        CHECK(rig != nullptr && rig->humanoid.valid);
        if (rig == nullptr || !rig->humanoid.valid)
        {
            return;
        }
        Pose pose = rig->skeleton.rest;
        std::vector<Matrix> modelSpace;
        PoseEditor editor(rig->skeleton, pose, modelSpace);
        const int forearm = rig->humanoid.left.forearm;
        const int hand = rig->humanoid.left.hand;
        const float forearmLength = Vector3Distance(editor.Position(forearm), editor.Position(hand));

        const Quaternion wanted = QuaternionFromEuler(0.3f, -0.8f, 0.5f);
        editor.SetRotation(forearm, wanted);
        const Quaternion got = editor.Rotation(forearm);
        CHECK(std::fabs(got.x * wanted.x + got.y * wanted.y + got.z * wanted.z + got.w * wanted.w) > 0.9999f);
        CHECK(Near(Vector3Distance(editor.Position(forearm), editor.Position(hand)), forearmLength));

        // The matrices kept up to date bone by bone match working the whole pose out again.
        editor.Rotate(rig->humanoid.spine.front(), QuaternionFromAxisAngle({ 0.0f, 1.0f, 0.0f }, 0.4f));
        std::vector<Matrix> fresh;
        ModelSpacePose(rig->skeleton, pose, fresh);
        for (std::size_t bone = 0; bone < fresh.size(); ++bone)
        {
            CHECK(Near(Vector3Transform(Vector3Zero(), fresh[bone]), Vector3Transform(Vector3Zero(), modelSpace[bone])));
            CHECK(Near(Vector3Transform({ 0.0f, 0.1f, 0.0f }, fresh[bone]), Vector3Transform({ 0.0f, 0.1f, 0.0f }, modelSpace[bone])));
        }
    }

    TEST_CASE(LimbReachesItsTargetWithTheElbowWhereAsked)
    {
        const CharacterRig* rig = Mannequin();
        CHECK(rig != nullptr && rig->humanoid.valid);
        if (rig == nullptr || !rig->humanoid.valid)
        {
            return;
        }
        const ArmBones& arm = rig->humanoid.right;
        Pose pose;
        std::vector<Matrix> modelSpace;
        SampleClip(*rig->Clip("idle"), rig->skeleton.Count(), 0.0f, true, pose);
        PoseEditor editor(rig->skeleton, pose, modelSpace);
        const Vector3 shoulder = editor.Position(arm.upperArm);
        const float upperLength = Vector3Distance(shoulder, editor.Position(arm.forearm));
        const float lowerLength = Vector3Distance(editor.Position(arm.forearm), editor.Position(arm.hand));

        // In front of the chest, elbow out to the right (-X) and down.
        const Vector3 target = Vector3Add(shoulder, { 0.15f, -0.1f, 0.35f });
        const Vector3 bend{ -1.0f, -0.5f, 0.0f };
        ReachWithLimb(editor, arm.upperArm, arm.forearm, arm.hand, target, bend);
        CHECK(Near(editor.Position(arm.hand), target, 2e-3f));
        CHECK(Near(Vector3Distance(editor.Position(arm.upperArm), editor.Position(arm.forearm)), upperLength));
        CHECK(Near(Vector3Distance(editor.Position(arm.forearm), editor.Position(arm.hand)), lowerLength));
        const Vector3 line = Vector3Normalize(Vector3Subtract(target, shoulder));
        Vector3 elbow = Vector3Subtract(editor.Position(arm.forearm), shoulder);
        elbow = Vector3Subtract(elbow, Vector3Scale(line, Vector3DotProduct(elbow, line)));
        Vector3 wanted = Vector3Subtract(bend, Vector3Scale(line, Vector3DotProduct(bend, line)));
        CHECK(Vector3DotProduct(Vector3Normalize(elbow), Vector3Normalize(wanted)) > 0.99f);

        // Out of reach: straight out towards it.
        const Vector3 far = Vector3Add(shoulder, { 0.0f, 0.0f, 2.0f });
        ReachWithLimb(editor, arm.upperArm, arm.forearm, arm.hand, far, bend);
        CHECK(Near(Vector3Distance(shoulder, editor.Position(arm.hand)), upperLength + lowerLength, 5e-3f));
        CHECK(Vector3DotProduct(Vector3Normalize(Vector3Subtract(editor.Position(arm.hand), shoulder)), { 0.0f, 0.0f, 1.0f }) > 0.999f);
    }

    TEST_CASE(MannequinHandsAreFoundAndPlaced)
    {
        const CharacterRig* rig = Mannequin();
        CHECK(rig != nullptr && rig->humanoid.valid);
        if (rig == nullptr || !rig->humanoid.valid)
        {
            return;
        }
        const HumanoidBones& bones = rig->humanoid;
        CHECK(bones.spine.size() == 3);
        CHECK(bones.standingEyeHeight > 1.5f && bones.standingEyeHeight < 1.8f);
        CHECK(bones.crouchingEyeHeight > 0.6f && bones.crouchingEyeHeight < bones.standingEyeHeight - 0.4f);
        for (const ArmBones* arm : { &bones.left, &bones.right })
        {
            CHECK(arm->fingers.size() == 4);
            CHECK(arm->thumb.size() == 3);
            CHECK(rig->skeleton.names[static_cast<std::size_t>(arm->thumb.front())].find("thumb") != std::string::npos);
            CHECK(rig->skeleton.names[static_cast<std::size_t>(arm->fingers.front().front())].find("index") != std::string::npos);
            CHECK(rig->skeleton.names[static_cast<std::size_t>(arm->fingers.back().front())].find("pinky") != std::string::npos);
        }
        CHECK(bones.left.side > 0.0f && bones.right.side < 0.0f);

        // Each hand placed in front of the chest, fingers forward, palms facing each other.
        Pose pose;
        std::vector<Matrix> modelSpace;
        SampleClip(*rig->Clip("idle"), rig->skeleton.Count(), 0.0f, true, pose);
        PoseEditor editor(rig->skeleton, pose, modelSpace);
        for (const ArmBones* arm : { &bones.left, &bones.right })
        {
            HandPlacement placement;
            placement.wrist = { 0.12f * arm->side, 1.2f, 0.35f };
            placement.fingers = Vector3Normalize({ 0.0f, 0.3f, 1.0f });
            placement.palm = { -arm->side, 0.0f, 0.0f }; // Towards the middle
            placement.elbow = { arm->side, -1.0f, 0.0f };
            placement.curl = { 1.0f, 1.0f, 0.5f };
            PlaceHand(editor, *arm, placement, rig->skeleton.rest);
            CHECK(Near(editor.Position(arm->hand), placement.wrist, 2e-3f));

            const Vector3 wrist = editor.Position(arm->hand);
            const Vector3 along = Vector3Normalize(Vector3Subtract(Knuckles(editor, *arm), wrist));
            CHECK(Vector3DotProduct(along, placement.fingers) > 0.99f);
            const Vector3 index = editor.Position(arm->fingers.front().front());
            const Vector3 pinky = editor.Position(arm->fingers.back().front());
            const Vector3 palm = Vector3Scale(Vector3Normalize(Vector3CrossProduct(along, Vector3Subtract(index, pinky))), arm->side);
            CHECK(Vector3DotProduct(palm, placement.palm) > 0.98f);

            // Curled fingers bend towards the palm: the tips end up on its side.
            const int tip = arm->fingers[1].back();
            CHECK(Vector3DotProduct(Vector3Subtract(editor.Position(tip), wrist), placement.palm) > 0.02f);
        }
    }

    TEST_CASE(RifleSaysWhereTheHandsHoldIt)
    {
        LoadMessages messages;
        const auto& data = testdata::SampleRegion();
        const auto combat = LoadCombatDefinitions(data.dataRoot, "weapons.json", messages);
        CHECK(combat.has_value());
        if (!combat)
        {
            return;
        }
        const FirearmHands& hands = combat->rifle.hands;
        // The right hand at the grip, behind the trigger; the left under the fore-end, ahead of the magazine.
        CHECK(hands.right.wrist.z > 0.25f && hands.right.wrist.x > 0.0f);
        CHECK(hands.left.wrist.z < hands.right.wrist.z - 0.2f && hands.left.wrist.y < 0.0f);
        CHECK(hands.left.palm.y > 0.5f);
        // Degrees in the file: the fingers curl round the grip, the trigger finger less.
        const auto total = [](const std::array<float, 3>& angles) { return angles[0] + angles[1] + angles[2]; };
        CHECK(total(hands.right.curl) > 0.5f * Pi && total(hands.right.curl) < 1.5f * Pi);
        CHECK(total(hands.right.index) < total(hands.right.curl));
        CHECK(total(hands.right.ring) > 0.0f && total(hands.right.pinky) > 0.0f);
        CHECK(hands.moveTime > 0.0f);

        LoadMessages missing;
        CHECK(!ParseCombatDefinitions(R"({ "rifle": { "name": "x", "hands": { "right": { "wrist": [0, 0, 0], "fingers": [0, 0, -1], "palm": [-1, 0, 0] } } } })",
                                      "weapons.json", missing));
        CHECK(missing.error.find("left") != std::string::npos);
    }

    TEST_CASE(PlayerLegsTurnTowardsTheWayThePlayerMoves)
    {
        const CharacterRig* rig = Mannequin();
        CHECK(rig != nullptr && rig->humanoid.valid);
        if (rig == nullptr || !rig->humanoid.valid)
        {
            return;
        }
        CharacterRigLibrary rigs;
        rigs.Add(*rig);
        PlayerSettings settings;
        const float step = 1.0f / 60.0f;
        const auto run = [&](World& world, EntityID player, int steps) {
            for (int i = 0; i < steps; ++i)
            {
                UpdatePlayerBody(world, player, rigs, settings, step);
            }
        };
        const auto makePlayer = [&](World& world) {
            const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
            CharacterBody body;
            body.character = ModelIdFromName("mannequin");
            body.yaw = Pi; // Facing the way the player looks (-Z)
            body.previousYaw = body.yaw;
            world.Characters().Set(player, body);
            return player;
        };

        {
            // Strafing right (+X): the legs turn right as far as they can.
            World world;
            const EntityID player = makePlayer(world);
            world.Players().Get(player)->velocity = { settings.walkSpeed, 0.0f, 0.0f };
            run(world, player, 60);
            const CharacterBody& body = *world.Characters().Get(player);
            CHECK(AngleBetween(body.yaw, Pi - settings.body.maxLegTwist) < 0.01f);
            CHECK(!body.animator.backwards);
            CHECK(Near(body.moveSpeed, settings.walkSpeed));
            CHECK(body.animator.speed > 0.0f);
        }
        {
            // Walking backwards (+Z): the legs keep facing forward and step backwards.
            World world;
            const EntityID player = makePlayer(world);
            world.Players().Get(player)->velocity = { 0.0f, 0.0f, 1.5f };
            run(world, player, 30);
            const CharacterBody& body = *world.Characters().Get(player);
            CHECK(AngleBetween(body.yaw, Pi) < 0.01f);
            CHECK(body.animator.backwards);
        }
        {
            // Standing: a small turn of the view leaves the feet; a big one
            // has them step round to face it.
            World world;
            const EntityID player = makePlayer(world);
            PlayerController& controller = *world.Players().Get(player);
            controller.yaw = 0.5f;
            run(world, player, 30);
            CHECK(AngleBetween(world.Characters().Get(player)->yaw, Pi) < 0.01f);
            CHECK(!world.Characters().Get(player)->turningOnTheSpot);

            controller.yaw = 1.3f;
            run(world, player, 1);
            CHECK(world.Characters().Get(player)->turningOnTheSpot);
            CHECK(Near(world.Characters().Get(player)->moveSpeed, settings.body.turnStepSpeed));
            run(world, player, 60);
            CHECK(AngleBetween(world.Characters().Get(player)->yaw, Pi + 1.3f) < 0.06f);
            CHECK(!world.Characters().Get(player)->turningOnTheSpot);
        }
        {
            // Working the bolt takes the right hand off the grip, and it comes back after.
            World world;
            const EntityID player = makePlayer(world);
            FirearmDefinition definition;
            world.Firearms().Set(player, MakeFirearm(definition, 0));
            world.Firearms().Get(player)->action = FirearmAction::OpeningBolt;
            run(world, player, 30);
            CHECK(Near(world.Characters().Get(player)->handOnBolt, 1.0f));
            world.Firearms().Get(player)->action = FirearmAction::Ready;
            run(world, player, 30);
            CHECK(Near(world.Characters().Get(player)->handOnBolt, 0.0f));
        }
    }

    TEST_CASE(PlayerBodyIsPutWithItsEyeAtTheCameraAndItsHandsOnTheRifle)
    {
        const CharacterRig* rig = Mannequin();
        CHECK(rig != nullptr && rig->humanoid.valid);
        if (rig == nullptr || !rig->humanoid.valid)
        {
            return;
        }
        LoadMessages messages;
        const auto combat = LoadCombatDefinitions(testdata::SampleRegion().dataRoot, "weapons.json", messages);
        CHECK(combat.has_value());
        if (!combat)
        {
            return;
        }
        CharacterRigLibrary rigs;
        rigs.Add(*rig);
        PlayerSettings settings;

        World world;
        const EntityID player = CreatePlayer(world, { 3.0f, 1.0f, -2.0f }, 0.4f);
        CharacterBody body;
        body.character = ModelIdFromName("mannequin");
        body.yaw = world.Players().Get(player)->yaw + Pi;
        body.previousYaw = body.yaw;
        body.scale = settings.standingEyeHeight / rig->humanoid.standingEyeHeight;
        world.Characters().Set(player, body);
        world.Players().Get(player)->pitch = -0.2f;

        // The rifle where the first-person view holds it.
        const Camera3D camera = PlayerCamera(world, player, settings, 1.0f);
        ViewModelInput input;
        input.camera = camera;
        const ViewModelPose held = ComputeViewModelPose(input);

        PlayerBodyView view;
        view.eye = camera.position;
        view.rifle = &held.rifle;
        view.bolt = &held.bolt;
        view.hands = &combat->rifle.hands;
        CharacterDraw draw;
        CHECK(PosePlayerBody(world, player, rigs, settings, view, draw));

        const HumanoidBones& bones = rig->humanoid;
        const Matrix head = ModelSpaceFromSkin(rig->skeleton, draw.bones, bones.head);
        const Vector3 eye = Vector3Transform(Vector3Transform(bones.eye, head), draw.transform);
        CHECK(Near(eye, camera.position, 0.01f));

        // Both wrists where the rifle's grips are (they are within reach).
        for (const auto& [arm, grip] : { std::pair{ &bones.right, &combat->rifle.hands.right }, std::pair{ &bones.left, &combat->rifle.hands.left } })
        {
            const Matrix hand = ModelSpaceFromSkin(rig->skeleton, draw.bones, arm->hand);
            const Vector3 wrist = Vector3Transform(Vector3Transform(Vector3Zero(), hand), draw.transform);
            CHECK(Near(wrist, Vector3Transform(grip->wrist, held.rifle), 0.01f));
        }

        // Seen from inside: no head; the arms are drawn with the rifle instead of with the world.
        CHECK(draw.hidden.size() == rig->skeleton.Count() && draw.overlayHidden.size() == rig->skeleton.Count());
        CHECK(draw.hidden[static_cast<std::size_t>(bones.head)] == 1.0f);
        CHECK(draw.hidden[static_cast<std::size_t>(bones.right.hand)] == 1.0f);
        CHECK(draw.overlayHidden[static_cast<std::size_t>(bones.right.hand)] == 0.0f);
        CHECK(draw.hidden[static_cast<std::size_t>(bones.spine.front())] == 0.0f);
        CHECK(draw.overlayHidden[static_cast<std::size_t>(bones.spine.front())] == 1.0f);
        CHECK(!draw.cull);

        // Seen from outside, all of it is drawn with the world.
        view.firstPerson = false;
        CHECK(PosePlayerBody(world, player, rigs, settings, view, draw));
        CHECK(draw.hidden.empty() && draw.overlayHidden.empty());
    }
}
