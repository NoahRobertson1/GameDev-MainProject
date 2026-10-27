#pragma once

#include <raylib.h>

#include <string>
#include <string_view>
#include <vector>

namespace game
{
    // One bone's place relative to its parent: translate * rotate * scale.
    struct BoneTransform
    {
        Vector3 translation{ 0.0f, 0.0f, 0.0f };
        Quaternion rotation{ 0.0f, 0.0f, 0.0f, 1.0f };
        Vector3 scale{ 1.0f, 1.0f, 1.0f };
    };

    // Every bone's transform relative to its parent (a "local" pose).
    using Pose = std::vector<BoneTransform>;

    // A character's bones. Bone indices are the skin's joint order, which the
    // mesh's vertex weights refer to.
    struct Skeleton
    {
        std::vector<std::string> names;
        std::vector<int> parents;           // -1: attached to the model itself
        std::vector<int> order;             // Depth first: every bone after its parent, its descendants straight after it
        std::vector<int> orderIndex;        // Per bone: where it is in `order`...
        std::vector<int> subtreeEnd;        // ...and where its descendants end there (one past the last)
        Pose rest;                          // The pose the mesh was modelled in
        std::vector<Matrix> inverseBind;    // Model space to each bone's space, in the rest pose
        Matrix root{};                      // Model space of the bones' common parent (the armature)

        std::size_t Count() const { return names.size(); }
        int Find(std::string_view name) const; // -1 if there is no such bone
    };

    // An animation, sampled at a fixed rate: frames[frame * boneCount + bone].
    struct AnimationClip
    {
        std::string name;
        float frameRate = 30.0f;
        int frameCount = 0;
        std::vector<BoneTransform> frames;

        float Duration() const { return frameCount > 1 ? static_cast<float>(frameCount - 1) / frameRate : 0.0f; }
    };

    // Works out `order`, `orderIndex` and `subtreeEnd` from `parents`.
    // False if the bones loop back on themselves.
    bool SortBones(Skeleton& skeleton);

    BoneTransform Lerp(const BoneTransform& a, const BoneTransform& b, float t);
    Matrix ToMatrix(const BoneTransform& transform);

    // The clip at `time` seconds (wrapped round when looping, held at the
    // ends otherwise), between the two nearest frames.
    void SampleClip(const AnimationClip& clip, std::size_t boneCount, float time, bool loop, Pose& out);

    // out = a blended towards b by t (0 = a, 1 = b). out may be a or b.
    void BlendPoses(const Pose& a, const Pose& b, float t, Pose& out);

    // Each bone's transform in model space (bone space to model space).
    void ModelSpacePose(const Skeleton& skeleton, const Pose& pose, std::vector<Matrix>& out);

    // The matrices the skinning shader uses: the rest pose to this pose, per bone.
    void SkinningMatrices(const Skeleton& skeleton, const std::vector<Matrix>& modelSpace, std::vector<Matrix>& out);
}
