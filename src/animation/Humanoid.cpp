#include "animation/Humanoid.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <tuple>

namespace game
{
    namespace
    {
        constexpr Vector3 Up{ 0.0f, 1.0f, 0.0f };
        constexpr Vector3 BodyRight{ -1.0f, 0.0f, 0.0f }; // Characters face +Z, so their right is -X

        Vector3 Direction(Vector3 v, const Matrix& frame)
        {
            const Vector3 origin = Vector3Transform(Vector3Zero(), frame);
            return Vector3Normalize(Vector3Subtract(Vector3Transform(v, frame), origin));
        }

        Vector3 Flatten(Vector3 v, Vector3 axis)
        {
            return Vector3Subtract(v, Vector3Scale(axis, Vector3DotProduct(v, axis)));
        }

        std::vector<std::vector<int>> Children(const Skeleton& skeleton)
        {
            std::vector<std::vector<int>> children(skeleton.Count());
            for (std::size_t bone = 0; bone < skeleton.Count(); ++bone)
            {
                if (const int parent = skeleton.parents[bone]; parent >= 0)
                {
                    children[static_cast<std::size_t>(parent)].push_back(static_cast<int>(bone));
                }
            }
            return children;
        }

        // Fills in an arm's fingers and its hand's frame from the rest pose:
        // the hand's frame has x along the fingers (wrist to knuckles), y
        // across them towards the index finger and z = x cross y, which is
        // the palm's way on the left hand and the back's on the right.
        bool PrepareArm(const std::vector<std::vector<int>>& children,
                        const std::vector<Matrix>& rest, ArmBones& arm)
        {
            const auto at = [&](int bone) {
                const Matrix& m = rest[static_cast<std::size_t>(bone)];
                return Vector3{ m.m12, m.m13, m.m14 };
            };
            std::vector<std::vector<int>> chains;
            for (int knuckle : children[static_cast<std::size_t>(arm.hand)])
            {
                std::vector<int> chain{ knuckle };
                while (!children[static_cast<std::size_t>(chain.back())].empty())
                {
                    chain.push_back(children[static_cast<std::size_t>(chain.back())].front());
                }
                chains.push_back(std::move(chain));
            }
            if (chains.size() < 3)
            {
                return false; // Needs a thumb and at least two fingers
            }

            // The thumb starts nearest the wrist; the index finger nearest the thumb.
            const Vector3 wrist = at(arm.hand);
            const auto thumb = std::min_element(chains.begin(), chains.end(), [&](const auto& a, const auto& b) {
                return Vector3Distance(at(a.front()), wrist) < Vector3Distance(at(b.front()), wrist);
            });
            arm.thumb = *thumb;
            chains.erase(thumb);
            const Vector3 thumbKnuckle = at(arm.thumb.front());
            std::sort(chains.begin(), chains.end(), [&](const auto& a, const auto& b) {
                return Vector3Distance(at(a.front()), thumbKnuckle) < Vector3Distance(at(b.front()), thumbKnuckle);
            });
            arm.fingers = std::move(chains);

            Vector3 knuckles = Vector3Zero();
            for (const std::vector<int>& finger : arm.fingers)
            {
                knuckles = Vector3Add(knuckles, at(finger.front()));
            }
            knuckles = Vector3Scale(knuckles, 1.0f / static_cast<float>(arm.fingers.size()));
            const Vector3 along = Vector3Normalize(Vector3Subtract(knuckles, wrist));
            const Vector3 across = Vector3Normalize(Flatten(Vector3Subtract(at(arm.fingers.front().front()),
                                                                            at(arm.fingers.back().front())), along));
            const Quaternion frame = RotationFromAxes(along, across, Vector3CrossProduct(along, across));
            arm.frameOffset = QuaternionNormalize(QuaternionMultiply(QuaternionInvert(frame), RotationOf(rest[static_cast<std::size_t>(arm.hand)])));
            return true;
        }

        void Curl(PoseEditor& editor, const std::vector<int>& chain, const std::array<float, 3>& angles, Vector3 axis)
        {
            for (std::size_t j = 0; j < chain.size() && j < angles.size(); ++j)
            {
                editor.Rotate(chain[j], QuaternionFromAxisAngle(axis, angles[j]));
            }
        }
    }

    bool PrepareHumanoid(CharacterRig& rig, const HumanoidBoneNames& names)
    {
        rig.humanoid = {};
        const Skeleton& skeleton = rig.skeleton;
        HumanoidBones bones;
        for (const std::string& name : names.spine)
        {
            bones.spine.push_back(skeleton.Find(name));
        }
        bones.neck = skeleton.Find(names.neck);
        bones.head = skeleton.Find(names.head);
        if (bones.spine.empty() || std::find(bones.spine.begin(), bones.spine.end(), -1) != bones.spine.end() ||
            bones.neck < 0 || bones.head < 0 || names.leftArm.size() != 4 || names.rightArm.size() != 4)
        {
            return false;
        }

        std::vector<Matrix> rest;
        ModelSpacePose(skeleton, skeleton.rest, rest);
        const std::vector<std::vector<int>> children = Children(skeleton);
        for (auto [arm, armNames, side] : { std::tuple{ &bones.left, &names.leftArm, 1.0f }, std::tuple{ &bones.right, &names.rightArm, -1.0f } })
        {
            arm->shoulder = skeleton.Find((*armNames)[0]);
            arm->upperArm = skeleton.Find((*armNames)[1]);
            arm->forearm = skeleton.Find((*armNames)[2]);
            arm->hand = skeleton.Find((*armNames)[3]);
            arm->side = side;
            if (arm->shoulder < 0 || arm->upperArm < 0 || arm->forearm < 0 || arm->hand < 0 ||
                !PrepareArm(children, rest, *arm))
            {
                return false;
            }
        }
        bones.eye = names.eye;

        // Each elbow's hinge, from the clips' frame where it bends most (the
        // way it bends there is forwards). A rig standing with straight arms
        // does not show it at rest.
        {
            Pose pose;
            std::vector<Matrix> model;
            std::array<float, 2> most{ 0.0f, 0.0f };
            for (const AnimationClip& clip : rig.clips)
            {
                for (int frame = 0; frame < clip.frameCount; frame += 2)
                {
                    SampleClip(clip, skeleton.Count(), static_cast<float>(frame) / clip.frameRate, false, pose);
                    ModelSpacePose(skeleton, pose, model);
                    for (int side = 0; side < 2; ++side)
                    {
                        ArmBones& arm = side == 0 ? bones.left : bones.right;
                        const auto at = [&](int bone) {
                            const Matrix& m = model[static_cast<std::size_t>(bone)];
                            return Vector3{ m.m12, m.m13, m.m14 };
                        };
                        const Vector3 upper = Vector3Subtract(at(arm.forearm), at(arm.upperArm));
                        const Vector3 lower = Vector3Subtract(at(arm.hand), at(arm.forearm));
                        const float bend = Vector3Angle(upper, lower);
                        if (bend > most[static_cast<std::size_t>(side)] && bend > 0.5f)
                        {
                            most[static_cast<std::size_t>(side)] = bend;
                            const Vector3 axis = Vector3Normalize(Vector3CrossProduct(upper, lower));
                            arm.hinge = Vector3RotateByQuaternion(axis, QuaternionInvert(RotationOf(model[static_cast<std::size_t>(arm.upperArm)])));
                        }
                    }
                }
            }
        }

        // Eye heights standing and crouched idle (the rest pose without the clips).
        const auto eyeHeight = [&](std::string_view clipName) {
            Pose pose = skeleton.rest;
            if (const AnimationClip* clip = rig.Clip(clipName))
            {
                SampleClip(*clip, skeleton.Count(), 0.0f, true, pose);
            }
            std::vector<Matrix> model;
            ModelSpacePose(skeleton, pose, model);
            return Vector3Transform(bones.eye, model[static_cast<std::size_t>(bones.head)]).y;
        };
        bones.standingEyeHeight = eyeHeight("idle");
        bones.crouchingEyeHeight = eyeHeight("crouch_idle");
        bones.valid = true;
        rig.humanoid = std::move(bones);
        return true;
    }

    void SteadyUpperBody(PoseEditor& editor, const HumanoidBones& bones, const std::vector<Matrix>& steady, float weight)
    {
        if (!bones.valid || weight <= 0.0f)
        {
            return;
        }
        std::vector<int> steadied = bones.spine;
        steadied.push_back(bones.neck);
        steadied.push_back(bones.head);
        steadied.push_back(bones.left.shoulder);
        steadied.push_back(bones.right.shoulder);
        for (const int bone : steadied) // Parents first
        {
            const Quaternion now = editor.Rotation(bone);
            const Quaternion wanted = RotationOf(steady[static_cast<std::size_t>(bone)]);
            editor.SetRotation(bone, QuaternionSlerp(now, wanted, weight));
        }
    }

    void TurnUpperBody(PoseEditor& editor, const HumanoidBones& bones, float yaw, float pitch)
    {
        const float share = 1.0f / static_cast<float>(bones.spine.size());
        float turned = 0.0f;
        for (const int bone : bones.spine)
        {
            turned += yaw * share;
            editor.Rotate(bone, QuaternionFromAxisAngle(Up, yaw * share));
            // Bending back turns forward (+Z) up about the body's right, as far as it has turned.
            const Vector3 right = Vector3RotateByQuaternion(BodyRight, QuaternionFromAxisAngle(Up, turned));
            editor.Rotate(bone, QuaternionFromAxisAngle(right, pitch * share));
        }
    }

    HandPlacement PlaceGrip(const HandGrip& grip, const Matrix& frame)
    {
        HandPlacement placement;
        placement.wrist = Vector3Transform(grip.wrist, frame);
        placement.fingers = Direction(grip.fingers, frame);
        placement.palm = Direction(grip.palm, frame);
        placement.elbow = Direction(grip.elbow, frame);
        placement.curl = grip.curl;
        placement.index = grip.index;
        placement.ring = grip.ring;
        placement.pinky = grip.pinky;
        placement.thumb = grip.thumb;
        placement.thumbAim = grip.thumbAim;
        placement.thumbTip = grip.thumbTip;
        placement.spread = grip.spread;
        return placement;
    }

    HandPlacement Blend(const HandPlacement& a, const HandPlacement& b, float t)
    {
        if (t <= 0.0f)
        {
            return a;
        }
        if (t >= 1.0f)
        {
            return b;
        }
        const auto direction = [t](Vector3 from, Vector3 to) { return Vector3Normalize(Vector3Lerp(from, to, t)); };
        const auto angles = [t](const std::array<float, 3>& from, const std::array<float, 3>& to) {
            return std::array<float, 3>{ from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t, from[2] + (to[2] - from[2]) * t };
        };
        HandPlacement blended;
        blended.wrist = Vector3Lerp(a.wrist, b.wrist, t);
        blended.fingers = direction(a.fingers, b.fingers);
        blended.palm = direction(a.palm, b.palm);
        blended.elbow = direction(a.elbow, b.elbow);
        blended.curl = angles(a.curl, b.curl);
        blended.index = angles(a.index, b.index);
        blended.ring = angles(a.ring, b.ring);
        blended.pinky = angles(a.pinky, b.pinky);
        blended.thumb = angles(a.thumb, b.thumb);
        blended.thumbAim = Vector3Lerp(a.thumbAim, b.thumbAim, t);
        blended.thumbTip = Vector3Lerp(a.thumbTip, b.thumbTip, t);
        blended.spread = a.spread + (b.spread - a.spread) * t;
        return blended;
    }

    void PlaceHand(PoseEditor& editor, const ArmBones& arm, const HandPlacement& placement, const Pose& rest)
    {
        // A hand reaching far brings its shoulder forward.
        const Vector3 shoulder = editor.Position(arm.upperArm);
        const float length = Vector3Distance(shoulder, editor.Position(arm.forearm)) +
                             Vector3Distance(editor.Position(arm.forearm), editor.Position(arm.hand));
        const float distance = Vector3Distance(shoulder, placement.wrist);
        constexpr float ComfortableReach = 0.9f; // Of the arm's length
        constexpr float MostCollarTurn = 0.75f;  // Share of the way to pointing the collarbone at the hand
        if (distance > ComfortableReach * length)
        {
            // As little turn as brings the hand within comfortable reach (or the most there is).
            const Vector3 collar = editor.Position(arm.shoulder);
            const Vector3 joint = Vector3Subtract(shoulder, collar);
            const Quaternion toward = QuaternionFromVector3ToVector3(Vector3Normalize(joint),
                                                                     Vector3Normalize(Vector3Subtract(placement.wrist, collar)));
            float share = MostCollarTurn;
            for (int step = 1; step <= 12; ++step)
            {
                const float s = MostCollarTurn * static_cast<float>(step) / 12.0f;
                const Vector3 moved = Vector3Add(collar, Vector3RotateByQuaternion(joint, QuaternionSlerp(QuaternionIdentity(), toward, s)));
                if (Vector3Distance(moved, placement.wrist) <= ComfortableReach * length)
                {
                    share = s;
                    break;
                }
            }
            editor.Rotate(arm.shoulder, QuaternionSlerp(QuaternionIdentity(), toward, share));
        }
        const bool hinged = Vector3Length(arm.hinge) > 0.5f;
        ReachWithLimb(editor, arm.upperArm, arm.forearm, arm.hand, placement.wrist, placement.elbow, hinged ? &arm.hinge : nullptr);
        PoseHand(editor, arm, placement, rest);
    }

    namespace
    {
        // Which way a hand lies now: along its fingers, and the way its palm faces.
        void HandAxes(const PoseEditor& editor, const ArmBones& arm, Vector3& along, Vector3& palm)
        {
            const Quaternion frame = QuaternionMultiply(editor.Rotation(arm.hand), QuaternionInvert(arm.frameOffset));
            along = Vector3RotateByQuaternion({ 1.0f, 0.0f, 0.0f }, frame);
            palm = Vector3Scale(Vector3RotateByQuaternion({ 0.0f, 0.0f, 1.0f }, frame), arm.side);
        }
    }

    HandPlacement HandAsPlaced(const PoseEditor& editor, const ArmBones& arm, const HandGrip& grip)
    {
        HandPlacement placement;
        placement.wrist = editor.Position(arm.hand);
        HandAxes(editor, arm, placement.fingers, placement.palm);
        // The elbow where it is: out from the line from shoulder to wrist.
        const Vector3 shoulder = editor.Position(arm.upperArm);
        const Vector3 elbow = editor.Position(arm.forearm);
        const Vector3 line = Vector3Normalize(Vector3Subtract(placement.wrist, shoulder));
        const Vector3 out = Flatten(Vector3Subtract(elbow, shoulder), line);
        placement.elbow = Vector3Length(out) > 1e-4f ? Vector3Normalize(out) : Vector3{ 0.0f, -1.0f, 0.0f };
        placement.curl = grip.curl;
        placement.index = grip.index;
        placement.ring = grip.ring;
        placement.pinky = grip.pinky;
        placement.thumb = grip.thumb;
        placement.thumbAim = grip.thumbAim;
        placement.thumbTip = grip.thumbTip;
        placement.spread = grip.spread;
        return placement;
    }

    Matrix HoldInHand(PoseEditor& editor, const ArmBones& arm, const HandGrip& grip, const Pose& rest)
    {
        const HandPlacement placement = HandAsPlaced(editor, arm, grip);
        PoseHand(editor, arm, placement, rest);
        // The thing's frame: its grip's directions turned onto the hand's.
        const Vector3 gripAlong = Vector3Normalize(grip.fingers);
        const Vector3 gripPalm = Vector3Normalize(Flatten(grip.palm, gripAlong));
        const Vector3 along = Vector3Normalize(placement.fingers);
        const Vector3 palm = Vector3Normalize(Flatten(placement.palm, along));
        const Quaternion turn = QuaternionMultiply(RotationFromAxes(along, palm, Vector3CrossProduct(along, palm)),
                                                   QuaternionInvert(RotationFromAxes(gripAlong, gripPalm, Vector3CrossProduct(gripAlong, gripPalm))));
        const Vector3 origin = Vector3Subtract(placement.wrist, Vector3RotateByQuaternion(grip.wrist, turn));
        return MatrixMultiply(QuaternionToMatrix(turn), MatrixTranslate(origin.x, origin.y, origin.z));
    }

    void PoseHand(PoseEditor& editor, const ArmBones& arm, const HandPlacement& placement, const Pose& rest)
    {
        // The hand's frame (see PrepareArm): along the fingers, across them, and palm-or-back.
        const Vector3 along = Vector3Normalize(placement.fingers);
        const Vector3 palm = Vector3Normalize(Flatten(placement.palm, along));
        const Vector3 normal = Vector3Scale(palm, arm.side);
        const Vector3 across = Vector3CrossProduct(normal, along);
        editor.SetRotation(arm.hand, QuaternionMultiply(RotationFromAxes(along, across, normal), arm.frameOffset));

        // Fingers bend towards the palm about the line across the knuckles;
        // the thumb about its own.
        for (const std::vector<int>& finger : arm.fingers)
        {
            for (const int bone : finger)
            {
                editor.ResetRotation(bone, rest);
            }
        }
        for (const int bone : arm.thumb)
        {
            editor.ResetRotation(bone, rest);
        }
        const Vector3 curlAxis = Vector3Normalize(Vector3CrossProduct(along, palm));
        if (placement.spread < 0.999f)
        {
            // Brought together: each finger is turned from where the skeleton fans it towards
            // straight along the hand, so closed they lie side by side.
            for (const std::vector<int>& finger : arm.fingers)
            {
                if (finger.size() < 2)
                {
                    continue;
                }
                const Vector3 now = Vector3Normalize(Vector3Subtract(editor.Position(finger[1]), editor.Position(finger[0])));
                const Quaternion straight = QuaternionFromVector3ToVector3(now, along);
                editor.Rotate(finger[0], QuaternionSlerp(QuaternionIdentity(), straight, 1.0f - std::max(placement.spread, 0.0f)));
            }
        }
        for (std::size_t f = 0; f < arm.fingers.size(); ++f)
        {
            const std::array<float, 3>& angles = f == 0 ? placement.index : (f == 2 ? placement.ring : (f == 3 ? placement.pinky : placement.curl));
            Curl(editor, arm.fingers[f], angles, curlAxis);
        }
        if (Vector3Length(placement.thumbAim) > 1e-4f && !arm.thumb.empty())
        {
            // A fist: the thumb's first bone is pointed where it is told, and the rest of it
            // closes over the fingers, round the line they bend about, the other way.
            const Vector3 aim = Vector3Normalize(Vector3Add(Vector3Add(Vector3Scale(along, placement.thumbAim.x), Vector3Scale(across, placement.thumbAim.y)),
                                                            Vector3Scale(palm, placement.thumbAim.z)));
            if (arm.thumb.size() > 1)
            {
                const Vector3 now = Vector3Normalize(Vector3Subtract(editor.Position(arm.thumb[1]), editor.Position(arm.thumb[0])));
                editor.Rotate(arm.thumb[0], QuaternionFromVector3ToVector3(now, aim));
            }
            if (Vector3Length(placement.thumbTip) > 1e-4f && arm.thumb.size() > 2)
            {
                // Laid against the fingers: the rest of the thumb points where it is told.
                const Vector3 tip = Vector3Normalize(Vector3Add(Vector3Add(Vector3Scale(along, placement.thumbTip.x), Vector3Scale(across, placement.thumbTip.y)),
                                                                Vector3Scale(palm, placement.thumbTip.z)));
                const Vector3 now = Vector3Normalize(Vector3Subtract(editor.Position(arm.thumb[2]), editor.Position(arm.thumb[1])));
                editor.Rotate(arm.thumb[1], QuaternionFromVector3ToVector3(now, tip));
                return;
            }
            for (std::size_t j = 1; j < arm.thumb.size() && j < placement.thumb.size(); ++j)
            {
                editor.Rotate(arm.thumb[j], QuaternionFromAxisAngle(curlAxis, -placement.thumb[j]));
            }
            return;
        }
        for (std::size_t j = 0; j < arm.thumb.size() && j < placement.thumb.size(); ++j)
        {
            // The thumb bone's own direction: to the next joint (the last one carries on from its parent).
            const int bone = arm.thumb[j];
            Vector3 direction{ 0.0f, 0.0f, 0.0f };
            if (j + 1 < arm.thumb.size())
            {
                direction = Vector3Subtract(editor.Position(arm.thumb[j + 1]), editor.Position(bone));
            }
            else if (j > 0)
            {
                direction = Vector3Subtract(editor.Position(bone), editor.Position(arm.thumb[j - 1]));
            }
            const Vector3 axis = Vector3CrossProduct(direction, palm);
            if (Vector3Length(axis) > 1e-6f)
            {
                editor.Rotate(bone, QuaternionFromAxisAngle(Vector3Normalize(axis), placement.thumb[j]));
            }
        }
    }

    void HoldFirearm(PoseEditor& editor, const HumanoidBones& bones, const FirearmHold& hold, const Pose& rest)
    {
        if (!bones.valid || hold.hands == nullptr)
        {
            return;
        }
        const FirearmHands& hands = *hold.hands;
        // On the bolt, the hand turns with the knob, but the elbow keeps to
        // the rifle (it does not swing up as the handle is lifted).
        HandPlacement bolt = PlaceGrip(hands.bolt, hold.bolt);
        bolt.elbow = PlaceGrip(hands.bolt, hold.rifle).elbow;
        HandPlacement right = Blend(PlaceGrip(hands.right, hold.rifle), bolt, hold.onBolt);
        right = Blend(right, PlaceGrip(hands.loading, hold.rifle), hold.loading);
        if (hold.leftHand)
        {
            PlaceHand(editor, bones.left, PlaceGrip(hands.left, hold.rifle), rest);
        }
        else if (hands.hasFree && hold.view != nullptr)
        {
            // Nothing for it to hold (a knife in the right): kept where the weapon says, in the view.
            PlaceHand(editor, bones.left, PlaceGrip(hands.free, *hold.view), rest);
        }
        PlaceHand(editor, bones.right, right, rest);
    }

    Matrix CarriedFirearm(const PoseEditor& editor, const HumanoidBones& bones, const FirearmHands& hands, Vector3 up)
    {
        const Vector3 right = editor.Position(bones.right.hand);
        const Vector3 left = editor.Position(bones.left.hand);
        // The line between the grips in the rifle, turned onto the line between the hands...
        const Vector3 between = Vector3Subtract(hands.left.wrist, hands.right.wrist);
        const Vector3 wanted = Vector3Subtract(left, right);
        Quaternion rotation = QuaternionIdentity();
        if (Vector3Length(between) > 1e-4f && Vector3Length(wanted) > 1e-4f)
        {
            rotation = QuaternionFromVector3ToVector3(Vector3Normalize(between), Vector3Normalize(wanted));
            // ...then rolled about it so the rifle's top is as near `up` as can be.
            const Vector3 axis = Vector3Normalize(wanted);
            const Vector3 top = Flatten(Vector3RotateByQuaternion({ 0.0f, 1.0f, 0.0f }, rotation), axis);
            const Vector3 goal = Flatten(up, axis);
            if (Vector3Length(top) > 1e-4f && Vector3Length(goal) > 1e-4f)
            {
                const float roll = std::atan2(Vector3DotProduct(Vector3CrossProduct(top, goal), axis), Vector3DotProduct(top, goal));
                rotation = QuaternionMultiply(QuaternionFromAxisAngle(axis, roll), rotation);
            }
        }
        const Vector3 origin = Vector3Subtract(right, Vector3RotateByQuaternion(hands.right.wrist, rotation));
        return MatrixMultiply(QuaternionToMatrix(rotation), MatrixTranslate(origin.x, origin.y, origin.z));
    }

    std::vector<int> BonesBelow(const Skeleton& skeleton, int bone)
    {
        std::vector<bool> below(skeleton.Count(), false);
        std::vector<int> bones;
        for (const int b : skeleton.order)
        {
            const int parent = skeleton.parents[static_cast<std::size_t>(b)];
            if (b == bone || (parent >= 0 && below[static_cast<std::size_t>(parent)]))
            {
                below[static_cast<std::size_t>(b)] = true;
                bones.push_back(b);
            }
        }
        return bones;
    }
}
