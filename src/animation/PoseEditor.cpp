#include "animation/PoseEditor.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>

namespace game
{
    namespace
    {
        constexpr float Tiny = 1e-6f;

        // The angle turning `from` onto `to` about `axis` (both seen along the axis).
        float SignedAngle(Vector3 from, Vector3 to, Vector3 axis)
        {
            return std::atan2(Vector3DotProduct(Vector3CrossProduct(from, to), axis), Vector3DotProduct(from, to));
        }

        // `v` with its part along the unit `axis` taken out.
        Vector3 Flatten(Vector3 v, Vector3 axis)
        {
            return Vector3Subtract(v, Vector3Scale(axis, Vector3DotProduct(v, axis)));
        }
    }

    Quaternion RotationOf(const Matrix& m)
    {
        // Columns are the bone's axes in raymath's layout (Vector3Transform).
        const Vector3 x = Vector3Normalize({ m.m0, m.m1, m.m2 });
        const Vector3 y = Vector3Normalize({ m.m4, m.m5, m.m6 });
        const Vector3 z = Vector3Normalize({ m.m8, m.m9, m.m10 });
        return RotationFromAxes(x, y, z);
    }

    Quaternion RotationFromAxes(Vector3 x, Vector3 y, Vector3 z)
    {
        Matrix m = MatrixIdentity();
        m.m0 = x.x;
        m.m1 = x.y;
        m.m2 = x.z;
        m.m4 = y.x;
        m.m5 = y.y;
        m.m6 = y.z;
        m.m8 = z.x;
        m.m9 = z.y;
        m.m10 = z.z;
        return QuaternionNormalize(QuaternionFromMatrix(m));
    }

    PoseEditor::PoseEditor(const Skeleton& skeleton, Pose& pose, std::vector<Matrix>& modelSpace)
        : skeleton(skeleton), pose(pose), modelSpace(modelSpace)
    {
        ModelSpacePose(skeleton, pose, modelSpace);
    }

    Vector3 PoseEditor::Position(int bone) const
    {
        const Matrix& m = modelSpace[static_cast<std::size_t>(bone)];
        return { m.m12, m.m13, m.m14 };
    }

    Quaternion PoseEditor::Rotation(int bone) const
    {
        return RotationOf(modelSpace[static_cast<std::size_t>(bone)]);
    }

    Vector3 PoseEditor::Point(int bone, Vector3 local) const
    {
        return Vector3Transform(local, modelSpace[static_cast<std::size_t>(bone)]);
    }

    void PoseEditor::SetRotation(int bone, Quaternion rotation)
    {
        // Model = parent * local, so local = parent^-1 * model.
        const int parent = skeleton.parents[static_cast<std::size_t>(bone)];
        const Quaternion parentRotation = parent >= 0 ? Rotation(parent) : RotationOf(skeleton.root);
        pose[static_cast<std::size_t>(bone)].rotation =
            QuaternionNormalize(QuaternionMultiply(QuaternionInvert(parentRotation), QuaternionNormalize(rotation)));
        Refresh(bone);
    }

    void PoseEditor::Rotate(int bone, Quaternion delta)
    {
        SetRotation(bone, QuaternionMultiply(delta, Rotation(bone)));
    }

    void PoseEditor::ResetRotation(int bone, const Pose& from)
    {
        pose[static_cast<std::size_t>(bone)].rotation = from[static_cast<std::size_t>(bone)].rotation;
        Refresh(bone);
    }

    void PoseEditor::Refresh(int bone)
    {
        // Only the bone and those on it move: they follow it in the depth-first order.
        if (skeleton.subtreeEnd.size() != skeleton.Count())
        {
            ModelSpacePose(skeleton, pose, modelSpace);
            return;
        }
        const int end = skeleton.subtreeEnd[static_cast<std::size_t>(bone)];
        for (int k = skeleton.orderIndex[static_cast<std::size_t>(bone)]; k < end; ++k)
        {
            const std::size_t b = static_cast<std::size_t>(skeleton.order[static_cast<std::size_t>(k)]);
            const int parent = skeleton.parents[b];
            modelSpace[b] = MatrixMultiply(ToMatrix(pose[b]), parent >= 0 ? modelSpace[static_cast<std::size_t>(parent)] : skeleton.root);
        }
    }

    void ReachWithLimb(PoseEditor& editor, int upper, int middle, int end, Vector3 target, Vector3 bend, const Vector3* hinge)
    {
        const Vector3 root = editor.Position(upper);
        const Vector3 joint = editor.Position(middle);
        const Vector3 tip = editor.Position(end);
        const float upperLength = Vector3Distance(root, joint);
        const float lowerLength = Vector3Distance(joint, tip);
        if (upperLength < Tiny || lowerLength < Tiny)
        {
            return;
        }

        // 1. Bend the middle joint to the angle that gives the reach (law of cosines).
        const float reach = std::clamp(Vector3Distance(root, target), std::fabs(upperLength - lowerLength) + 1e-3f,
                                       upperLength + lowerLength - 1e-3f);
        const Vector3 toRoot = Vector3Subtract(root, joint);
        const Vector3 toTip = Vector3Subtract(tip, joint);
        const float current = Vector3Angle(toRoot, toTip);
        const float wanted = std::acos(std::clamp((upperLength * upperLength + lowerLength * lowerLength - reach * reach) /
                                                      (2.0f * upperLength * lowerLength), -1.0f, 1.0f));
        if (hinge != nullptr)
        {
            // The joint's own hinge: turned about it until the end is the
            // reach from the root, bent forwards whichever way it is bent now
            // (even backwards, as a straight arm may be). The lower bone need
            // not be square to the hinge: only its part across it turns.
            const Vector3 axis = Vector3Normalize(Vector3RotateByQuaternion(*hinge, editor.Rotation(upper)));
            const Vector3 across = Flatten(toTip, axis);
            const Vector3 rootAcross = Flatten(toRoot, axis);
            const float acrossLength = Vector3Length(across);
            const float rootLength = Vector3Length(rootAcross);
            if (acrossLength > 1e-5f && rootLength > 1e-5f)
            {
                // |root - tip|^2 = |root|^2 + |tip|^2 - 2 root.tip, and only the parts across the hinge change root.tip.
                const float along = Vector3DotProduct(toRoot, axis) * Vector3DotProduct(toTip, axis);
                const float dot = (upperLength * upperLength + lowerLength * lowerLength - reach * reach) * 0.5f - along;
                const float angle = -std::acos(std::clamp(dot / (rootLength * acrossLength), -1.0f, 1.0f)); // Negative: bent forwards
                editor.Rotate(middle, QuaternionFromAxisAngle(axis, angle - SignedAngle(rootAcross, across, axis)));
            }
        }
        else
        {
            Vector3 axis = Vector3CrossProduct(toRoot, toTip);
            if (Vector3Length(axis) < 1e-5f)
            {
                // Straight: any bend will do, step 3 turns it the right way.
                axis = Vector3CrossProduct(toRoot, bend);
                if (Vector3Length(axis) < 1e-5f)
                {
                    axis = Vector3CrossProduct(toRoot, { 0.0f, 1.0f, 0.0f });
                }
            }
            editor.Rotate(middle, QuaternionFromAxisAngle(Vector3Normalize(axis), wanted - current));
        }

        // 2. Swing the whole limb so its end points at the target.
        const Vector3 bentTip = editor.Position(end);
        const Vector3 toTarget = Vector3Subtract(target, root);
        if (Vector3Length(toTarget) < Tiny)
        {
            return;
        }
        editor.Rotate(upper, QuaternionFromVector3ToVector3(Vector3Normalize(Vector3Subtract(bentTip, root)),
                                                             Vector3Normalize(toTarget)));

        // 3. Turn it about the line from its root to the target, so the middle
        // joint points the way asked (the end stays where it is).
        const Vector3 line = Vector3Normalize(toTarget);
        Vector3 elbow = Flatten(Vector3Subtract(editor.Position(middle), root), line);
        if (hinge != nullptr)
        {
            // From the hinge, which way the joint points is known even when the
            // limb is (nearly) straight and the joint barely leaves the line.
            const Vector3 axis = Vector3RotateByQuaternion(*hinge, editor.Rotation(upper));
            elbow = Flatten(Vector3CrossProduct(line, axis), line);
        }
        const Vector3 wantedElbow = Flatten(bend, line);
        if (Vector3Length(elbow) > 1e-5f && Vector3Length(wantedElbow) > 1e-5f)
        {
            editor.Rotate(upper, QuaternionFromAxisAngle(line, SignedAngle(elbow, wantedElbow, line)));
        }
    }
}
