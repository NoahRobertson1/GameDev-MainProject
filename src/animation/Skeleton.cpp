#include "animation/Skeleton.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>

namespace game
{
    int Skeleton::Find(std::string_view name) const
    {
        const auto found = std::find(names.begin(), names.end(), name);
        return found != names.end() ? static_cast<int>(found - names.begin()) : -1;
    }

    bool SortBones(Skeleton& skeleton)
    {
        const std::size_t count = skeleton.parents.size();
        std::vector<std::vector<int>> children(count);
        std::vector<int> roots;
        for (std::size_t bone = 0; bone < count; ++bone)
        {
            const int parent = skeleton.parents[bone];
            if (parent >= 0 && static_cast<std::size_t>(parent) < count)
            {
                children[static_cast<std::size_t>(parent)].push_back(static_cast<int>(bone));
            }
            else
            {
                roots.push_back(static_cast<int>(bone));
            }
        }

        skeleton.order.clear();
        skeleton.orderIndex.assign(count, -1);
        skeleton.subtreeEnd.assign(count, 0);
        struct Visit
        {
            int bone;
            bool leaving; // Its descendants are done
        };
        std::vector<Visit> stack;
        for (auto root = roots.rbegin(); root != roots.rend(); ++root)
        {
            stack.push_back({ *root, false });
        }
        while (!stack.empty())
        {
            const Visit visit = stack.back();
            stack.pop_back();
            const std::size_t bone = static_cast<std::size_t>(visit.bone);
            if (visit.leaving)
            {
                skeleton.subtreeEnd[bone] = static_cast<int>(skeleton.order.size());
                continue;
            }
            skeleton.orderIndex[bone] = static_cast<int>(skeleton.order.size());
            skeleton.order.push_back(visit.bone);
            stack.push_back({ visit.bone, true });
            for (auto child = children[bone].rbegin(); child != children[bone].rend(); ++child)
            {
                stack.push_back({ *child, false });
            }
        }
        return skeleton.order.size() == count; // Bones in a loop are never reached from a root
    }

    BoneTransform Lerp(const BoneTransform& a, const BoneTransform& b, float t)
    {
        // Normalised lerp along the shorter way round: fast, and smooth for
        // the small steps between frames and the blends between clips.
        Quaternion q = b.rotation;
        if (a.rotation.x * q.x + a.rotation.y * q.y + a.rotation.z * q.z + a.rotation.w * q.w < 0.0f)
        {
            q = QuaternionScale(q, -1.0f);
        }
        return { Vector3Lerp(a.translation, b.translation, t), QuaternionNormalize(QuaternionLerp(a.rotation, q, t)),
                 Vector3Lerp(a.scale, b.scale, t) };
    }

    Matrix ToMatrix(const BoneTransform& transform)
    {
        return MatrixMultiply(MatrixMultiply(MatrixScale(transform.scale.x, transform.scale.y, transform.scale.z),
                                             QuaternionToMatrix(transform.rotation)),
                              MatrixTranslate(transform.translation.x, transform.translation.y, transform.translation.z));
    }

    void SampleClip(const AnimationClip& clip, std::size_t boneCount, float time, bool loop, Pose& out)
    {
        out.resize(boneCount);
        if (clip.frameCount == 0 || clip.frames.size() < static_cast<std::size_t>(clip.frameCount) * boneCount)
        {
            return;
        }
        const float duration = clip.Duration();
        if (duration > 0.0f)
        {
            time = loop ? time - duration * std::floor(time / duration) : std::clamp(time, 0.0f, duration);
        }
        else
        {
            time = 0.0f;
        }
        const float frame = time * clip.frameRate;
        const int first = std::min(static_cast<int>(frame), clip.frameCount - 1);
        const int second = std::min(first + 1, clip.frameCount - 1);
        const float t = frame - static_cast<float>(first);
        const BoneTransform* a = &clip.frames[static_cast<std::size_t>(first) * boneCount];
        const BoneTransform* b = &clip.frames[static_cast<std::size_t>(second) * boneCount];
        for (std::size_t bone = 0; bone < boneCount; ++bone)
        {
            out[bone] = Lerp(a[bone], b[bone], t);
        }
    }

    void BlendPoses(const Pose& a, const Pose& b, float t, Pose& out)
    {
        const std::size_t count = std::min(a.size(), b.size());
        out.resize(count);
        for (std::size_t bone = 0; bone < count; ++bone)
        {
            out[bone] = Lerp(a[bone], b[bone], t);
        }
    }

    void ModelSpacePose(const Skeleton& skeleton, const Pose& pose, std::vector<Matrix>& out)
    {
        out.resize(skeleton.Count());
        for (const int bone : skeleton.order)
        {
            const Matrix local = ToMatrix(pose[static_cast<std::size_t>(bone)]);
            const int parent = skeleton.parents[static_cast<std::size_t>(bone)];
            out[static_cast<std::size_t>(bone)] = MatrixMultiply(local, parent >= 0 ? out[static_cast<std::size_t>(parent)] : skeleton.root);
        }
    }

    void SkinningMatrices(const Skeleton& skeleton, const std::vector<Matrix>& modelSpace, std::vector<Matrix>& out)
    {
        out.resize(skeleton.Count());
        for (std::size_t bone = 0; bone < skeleton.Count(); ++bone)
        {
            out[bone] = MatrixMultiply(skeleton.inverseBind[bone], modelSpace[bone]);
        }
    }
}
