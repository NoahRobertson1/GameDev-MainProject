#pragma once

#include "animation/Skeleton.h"

#include <raylib.h>

#include <vector>

namespace game
{
    // Adjusts a pose bone by bone in model space (turning the upper body,
    // reaching with an arm), keeping the local pose and its model-space
    // matrices in step. Bones only turn: their lengths never change.
    class PoseEditor
    {
    public:
        // Works out `modelSpace` from `pose`; both are then kept up to date.
        PoseEditor(const Skeleton& skeleton, Pose& pose, std::vector<Matrix>& modelSpace);

        const Skeleton& GetSkeleton() const { return skeleton; }

        Vector3 Position(int bone) const;             // The bone's joint
        Quaternion Rotation(int bone) const;          // Bone space to model space
        Vector3 Point(int bone, Vector3 local) const; // A point in the bone's space, in model space

        // Sets the bone's model-space rotation; everything on it follows.
        void SetRotation(int bone, Quaternion rotation);
        // Turns the bone about its joint by `delta` (model space).
        void Rotate(int bone, Quaternion delta);
        // Puts the bone's local rotation back as it is in `from` (e.g. the rest pose).
        void ResetRotation(int bone, const Pose& from);

    private:
        void Refresh(int bone); // The bone's and its descendants' model-space matrices

        const Skeleton& skeleton;
        Pose& pose;
        std::vector<Matrix>& modelSpace;
    };

    // The rotation part of a matrix (scale removed).
    Quaternion RotationOf(const Matrix& matrix);

    // A rotation from three perpendicular unit axes (its x, y and z in the new frame).
    Quaternion RotationFromAxes(Vector3 x, Vector3 y, Vector3 z);

    // Two-bone reach (an arm or a leg): bends the middle joint and swings
    // the limb so that `end`'s joint reaches `target` (or as near as the limb
    // allows), with the middle joint pointing towards `bend`. The limb bends
    // in the plane it already bends in, so a rig's own elbow axis is kept;
    // given `hinge` (the joint's hinge axis in the upper bone's space, which
    // way bending forwards turns it), it bends about that instead, so a limb
    // that is straight or bent backwards now still bends the right way.
    void ReachWithLimb(PoseEditor& editor, int upper, int middle, int end, Vector3 target, Vector3 bend,
                       const Vector3* hinge = nullptr);
}
