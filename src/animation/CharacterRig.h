#pragma once

#include "animation/Skeleton.h"
#include "world/Components.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace game
{
    // A walking clip as PrepareLocomotion() measured it.
    struct StrideClip
    {
        int clip = -1;        // Index into the rig's clips; -1 = the rig has none
        float speed = 0.0f;   // Ground speed it was made for (metres per second)
        float stride = 0.0f;  // Ground covered in one cycle of the clip (metres)
        float offset = 0.0f;  // Where in the clip (0..1) the left foot is furthest forward
    };

    // The clips a character stands and walks with (by name: "idle", "walk",
    // "jog", "sprint", "crouch_idle", "crouch_walk"; carrying a rifle, the
    // same with "rifle_" in front, "rifle_run" for the jog).
    struct Locomotion
    {
        int idle = -1;
        int crouchIdle = -1;
        int aimIdle = -1;     // Carrying a rifle: standing aiming it ("rifle_aim")
        StrideClip walk;
        StrideClip jog;
        StrideClip sprint;
        StrideClip crouchWalk;
    };

    // One arm, collarbone to hand, and the hand's fingers.
    struct ArmBones
    {
        int shoulder = -1; // Collarbone
        int upperArm = -1;
        int forearm = -1;
        int hand = -1;
        std::vector<std::vector<int>> fingers; // Index finger first, little finger last; each knuckle to tip
        std::vector<int> thumb;
        float side = 1.0f;                     // +1 left, -1 right
        Quaternion frameOffset{ 0.0f, 0.0f, 0.0f, 1.0f }; // The hand bone's rotation within the hand's frame (see PrepareHumanoid)
        Vector3 hinge{ 0.0f, 0.0f, 0.0f };     // The elbow's hinge axis in the upper arm's space (zero: not known)
    };

    // The bones a person is posed by in code: turning the upper body,
    // holding a rifle, hiding the player's own head.
    struct HumanoidBones
    {
        std::vector<int> spine;   // From above the hips up to the chest
        int neck = -1;
        int head = -1;
        ArmBones left;
        ArmBones right;
        Vector3 eye{ 0.0f, 0.0f, 0.0f }; // The right eye, in the head bone's space
        float standingEyeHeight = 0.0f;  // Above the feet, standing idle (model space)
        float crouchingEyeHeight = 0.0f; // Crouched idle
        bool valid = false;
    };

    // A capsule round part of a bone that bullets hit (see animation/HitZones):
    // a line in the bone's own space (model units) and a radius.
    struct HitZone
    {
        BodyPart part = BodyPart::Thorax;
        int bone = -1;
        Vector3 from{ 0.0f, 0.0f, 0.0f };
        Vector3 to{ 0.0f, 0.0f, 0.0f };
        float radius = 0.05f;
    };

    // How a person goes limp (see animation/Ragdoll): points at their joints
    // held apart by links (which also stand in for joint limits), and which
    // bones the points turn.
    struct RagdollRig
    {
        enum Point : int
        {
            Pelvis, HipLeft, HipRight, KneeLeft, KneeRight, AnkleLeft, AnkleRight, ToeLeft, ToeRight,
            Belly, Chest, ShoulderLeft, ShoulderRight, ElbowLeft, ElbowRight, WristLeft, WristRight, HeadTop,
            PointCount
        };

        // Frames worked out from the points, which turn the bones on them.
        enum Frame : int
        {
            PelvisFrame, TorsoFrame, HeadFrame, ThighLeft, ThighRight, ShinLeft, ShinRight, FootLeft, FootRight,
            UpperArmLeft, UpperArmRight, ForearmLeft, ForearmRight,
            FrameCount
        };

        // Keeps two points between `shortest` and `longest` apart (equal: a rigid link).
        struct Link
        {
            int a = 0;
            int b = 0;
            float shortest = 0.0f;
            float longest = 0.0f;
        };

        std::array<int, PointCount> bones{};       // The bone whose joint each point is (HeadTop: the head bone, at headTop)
        std::array<float, PointCount> radius{};    // How far each point stays off the ground (metres)
        Vector3 headTop{ 0.0f, 0.0f, 0.0f };       // The top of the head in the head bone's space
        std::vector<Link> links;
        std::vector<int> boneFrame;                // Per bone: the frame that turns it, or -1 (it keeps its pose)
        std::vector<Quaternion> boneInFrame;       // Per bone: its model-space rotation within that frame
        int hips = -1;                             // Put at the Pelvis point
        bool valid = false;
    };

    // A character's skeleton and animation clips, read from its glTF file
    // (made by the asset pipeline's export_character.py). No graphics: the
    // simulation and tests use it without a window.
    struct CharacterRig
    {
        std::string name;
        Skeleton skeleton;
        std::vector<AnimationClip> clips;
        Locomotion locomotion; // Filled in by PrepareLocomotion()
        Locomotion armed;      // ...and its clips for carrying a rifle (none: the plain ones are used)
        HumanoidBones humanoid; // Filled in by PrepareHumanoid()
        std::vector<HitZone> hitZones; // Filled in by PrepareHitZones()
        RagdollRig ragdoll;            // Filled in by PrepareRagdoll()

        int ClipIndex(std::string_view clipName) const; // -1 if missing
        const AnimationClip* Clip(std::string_view clipName) const; // nullptr if missing
    };

    // Reads the first skin and every animation of a glTF file, sampling the
    // animations at `frameRate`. Returns std::nullopt (and logs why) on failure.
    std::optional<CharacterRig> LoadCharacterRig(const std::string& path, std::string_view name, float frameRate = 30.0f);

    // The loaded rigs, by character name.
    class CharacterRigLibrary
    {
    public:
        void Add(CharacterRig rig);
        const CharacterRig* Find(ModelId id) const;
        std::size_t Count() const { return rigs.size(); }

    private:
        std::unordered_map<ModelId, CharacterRig> rigs;
    };
}
