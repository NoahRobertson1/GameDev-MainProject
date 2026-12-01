#pragma once

#include "animation/CharacterRig.h"
#include "animation/PoseEditor.h"
#include "data/CombatData.h"

#include <raylib.h>

#include <string>
#include <string_view>
#include <vector>

namespace game
{
    // The bones a person is posed by, by name (from the asset catalogue).
    struct HumanoidBoneNames
    {
        std::vector<std::string> spine;
        std::string neck;
        std::string head;
        std::vector<std::string> leftArm;  // Collarbone, upper arm, forearm, hand
        std::vector<std::string> rightArm;
        Vector3 eye{ 0.0f, 0.0f, 0.0f };
    };

    // Finds the bones (and each hand's fingers, from its bones), measures
    // the hands in the rest pose and how high the eyes are standing idle.
    // Leaves rig.humanoid invalid (and returns false) if a bone is missing.
    bool PrepareHumanoid(CharacterRig& rig, const HumanoidBoneNames& names);

    // Holding a rifle steady: the spine, neck, head and collarbones are turned
    // `weight` (0..1) of the way to how they are in `steady` (model space, a
    // standing pose), so walking and running move the legs and hips but
    // barely sway the shoulders the hands hold the rifle from.
    void SteadyUpperBody(PoseEditor& editor, const HumanoidBones& bones, const std::vector<Matrix>& steady, float weight);

    // Turns the upper body about the vertical by `yaw` and bends it back by
    // `pitch` (radians; negative leans forward), spread over the spine.
    // Characters face +Z with +Y up in model space.
    void TurnUpperBody(PoseEditor& editor, const HumanoidBones& bones, float yaw, float pitch);

    // Where a hand goes, in model space.
    struct HandPlacement
    {
        Vector3 wrist{ 0.0f, 0.0f, 0.0f };
        Vector3 fingers{ 0.0f, 0.0f, 1.0f }; // Wrist to knuckles
        Vector3 palm{ 0.0f, -1.0f, 0.0f };
        Vector3 elbow{ 0.0f, -1.0f, 0.0f };
        std::array<float, 3> curl{};
        std::array<float, 3> index{};
        std::array<float, 3> ring{};
        std::array<float, 3> pinky{};
        std::array<float, 3> thumb{};
        Vector3 thumbAim{ 0.0f, 0.0f, 0.0f }; // See HandGrip
        Vector3 thumbTip{ 0.0f, 0.0f, 0.0f };
        float spread = 1.0f;
    };

    // A grip (in a rifle's or bolt's frame) placed by that frame's matrix.
    HandPlacement PlaceGrip(const HandGrip& grip, const Matrix& frame);
    HandPlacement Blend(const HandPlacement& a, const HandPlacement& b, float t);

    // Reaches the arm's hand to `placement` (the collarbone helps when it is
    // far), turns the hand to it and bends the fingers round the grip.
    void PlaceHand(PoseEditor& editor, const ArmBones& arm, const HandPlacement& placement, const Pose& rest);
    // Only the hand itself (turned as placed, fingers and thumb closed), the arm left where it is.
    void PoseHand(PoseEditor& editor, const ArmBones& arm, const HandPlacement& placement, const Pose& rest);

    // Something carried in a hand wherever the animation has that hand (a
    // knife at the side): closes the fingers round its grip, and returns
    // where that puts it (its frame in model space).
    Matrix HoldInHand(PoseEditor& editor, const ArmBones& arm, const HandGrip& grip, const Pose& rest);

    // The same hand as it is now, as a placement (to blend from: see Blend).
    HandPlacement HandAsPlaced(const PoseEditor& editor, const ArmBones& arm, const HandGrip& grip);

    // Holding a two-handed firearm: the rifle's and bolt's frames in model
    // space, and how far the right hand has gone to the bolt (0 = on the
    // grip, 1 = on the knob) and to loading (0..1, from wherever it is).
    struct FirearmHold
    {
        Matrix rifle{};
        Matrix bolt{};
        const FirearmHands* hands = nullptr;
        float onBolt = 0.0f;
        float loading = 0.0f;
        bool leftHand = true; // The left hand holds it too (not a knife)
        const Matrix* view = nullptr; // The eye's frame in model space: where a free left hand is kept (hands->free)
    };
    void HoldFirearm(PoseEditor& editor, const HumanoidBones& bones, const FirearmHold& hold, const Pose& rest);

    // A rifle carried by a character's own animation (no camera to hold it
    // to): its frame in model space, with the right hand's grip at the right
    // hand, the barrel running towards the left hand (where the animation
    // holds the fore-end) and its top as near `up` as that allows. Then
    // HoldFirearm() puts the hands exactly on it.
    Matrix CarriedFirearm(const PoseEditor& editor, const HumanoidBones& bones, const FirearmHands& hands, Vector3 up);

    // Every bone from `bone` down (the bone itself, its children, theirs...).
    std::vector<int> BonesBelow(const Skeleton& skeleton, int bone);
}
