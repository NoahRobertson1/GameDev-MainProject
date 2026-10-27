#include "animation/CharacterRig.h"

#include "core/Log.h"

#include <external/cgltf.h> // Compiled into raylib, which uses it to load glTF models
#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace game
{
    namespace
    {
        // glTF matrices are column-major arrays.
        Matrix FromColumnMajor(const float* c)
        {
            return { c[0], c[4], c[8], c[12], c[1], c[5], c[9], c[13], c[2], c[6], c[10], c[14], c[3], c[7], c[11], c[15] };
        }

        BoneTransform NodeTransform(const cgltf_node& node)
        {
            BoneTransform transform;
            if (node.has_matrix)
            {
                MatrixDecompose(FromColumnMajor(node.matrix), &transform.translation, &transform.rotation, &transform.scale);
                return transform;
            }
            if (node.has_translation)
            {
                transform.translation = { node.translation[0], node.translation[1], node.translation[2] };
            }
            if (node.has_rotation)
            {
                transform.rotation = { node.rotation[0], node.rotation[1], node.rotation[2], node.rotation[3] };
            }
            if (node.has_scale)
            {
                transform.scale = { node.scale[0], node.scale[1], node.scale[2] };
            }
            return transform;
        }

        // One value of an animation channel at `time` (seconds): 3 components
        // for translation and scale, 4 for rotation.
        void SampleChannel(const cgltf_animation_sampler& sampler, float time, float* out, int components)
        {
            const cgltf_accessor* times = sampler.input;
            const cgltf_accessor* values = sampler.output;
            const bool cubic = sampler.interpolation == cgltf_interpolation_type_cubic_spline;
            const auto value = [&](cgltf_size key, float* destination) {
                // Cubic splines store in-tangent, value, out-tangent per key; only the value is used.
                cgltf_accessor_read_float(values, cubic ? key * 3 + 1 : key, destination, static_cast<cgltf_size>(components));
            };

            const cgltf_size count = times->count;
            float first = 0.0f;
            float last = 0.0f;
            cgltf_accessor_read_float(times, 0, &first, 1);
            cgltf_accessor_read_float(times, count - 1, &last, 1);
            if (count == 1 || time <= first)
            {
                value(0, out);
                return;
            }
            if (time >= last)
            {
                value(count - 1, out);
                return;
            }

            // The last key at or before `time`.
            cgltf_size low = 0;
            cgltf_size high = count - 1;
            while (high - low > 1)
            {
                const cgltf_size middle = (low + high) / 2;
                float t = 0.0f;
                cgltf_accessor_read_float(times, middle, &t, 1);
                (t <= time ? low : high) = middle;
            }
            float t0 = 0.0f;
            float t1 = 0.0f;
            cgltf_accessor_read_float(times, low, &t0, 1);
            cgltf_accessor_read_float(times, high, &t1, 1);
            float a[4] = {};
            float b[4] = {};
            value(low, a);
            value(high, b);
            if (sampler.interpolation == cgltf_interpolation_type_step || t1 <= t0)
            {
                std::copy(a, a + components, out);
                return;
            }
            const float blend = (time - t0) / (t1 - t0);
            if (components == 4 && a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0.0f)
            {
                for (float& component : b)
                {
                    component = -component; // The shorter way round
                }
            }
            for (int i = 0; i < components; ++i)
            {
                out[i] = a[i] + (b[i] - a[i]) * blend;
            }
        }
    }

    int CharacterRig::ClipIndex(std::string_view clipName) const
    {
        const auto found = std::find_if(clips.begin(), clips.end(), [&](const AnimationClip& clip) { return clip.name == clipName; });
        return found != clips.end() ? static_cast<int>(found - clips.begin()) : -1;
    }

    const AnimationClip* CharacterRig::Clip(std::string_view clipName) const
    {
        const int index = ClipIndex(clipName);
        return index >= 0 ? &clips[static_cast<std::size_t>(index)] : nullptr;
    }

    std::optional<CharacterRig> LoadCharacterRig(const std::string& path, std::string_view name, float frameRate)
    {
        cgltf_options options{};
        cgltf_data* data = nullptr;
        if (cgltf_parse_file(&options, path.c_str(), &data) != cgltf_result_success)
        {
            Log::Error("Character '{}': cannot read '{}'", name, path);
            return std::nullopt;
        }
        if (cgltf_load_buffers(&options, data, path.c_str()) != cgltf_result_success || data->skins_count == 0)
        {
            Log::Error("Character '{}': '{}' has no skeleton or its data could not be read", name, path);
            cgltf_free(data);
            return std::nullopt;
        }

        const cgltf_skin& skin = data->skins[0];
        const std::size_t boneCount = skin.joints_count;
        std::unordered_map<const cgltf_node*, int> boneOf;
        for (std::size_t bone = 0; bone < boneCount; ++bone)
        {
            boneOf[skin.joints[bone]] = static_cast<int>(bone);
        }

        CharacterRig rig;
        rig.name = std::string(name);
        Skeleton& skeleton = rig.skeleton;
        skeleton.root = MatrixIdentity();
        for (std::size_t bone = 0; bone < boneCount; ++bone)
        {
            const cgltf_node* node = skin.joints[bone];
            skeleton.names.emplace_back(node->name != nullptr ? node->name : "");
            const auto parent = node->parent != nullptr ? boneOf.find(node->parent) : boneOf.end();
            skeleton.parents.push_back(parent != boneOf.end() ? parent->second : -1);
            if (parent == boneOf.end() && node->parent != nullptr)
            {
                float world[16];
                cgltf_node_transform_world(node->parent, world);
                skeleton.root = FromColumnMajor(world);
            }
            skeleton.rest.push_back(NodeTransform(*node));
            float inverseBind[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
            if (skin.inverse_bind_matrices != nullptr)
            {
                cgltf_accessor_read_float(skin.inverse_bind_matrices, bone, inverseBind, 16);
            }
            skeleton.inverseBind.push_back(FromColumnMajor(inverseBind));
        }

        if (!SortBones(skeleton))
        {
            Log::Error("Character '{}': the skeleton in '{}' loops back on itself", name, path);
            cgltf_free(data);
            return std::nullopt;
        }

        for (std::size_t a = 0; a < data->animations_count; ++a)
        {
            const cgltf_animation& animation = data->animations[a];
            float duration = 0.0f;
            for (std::size_t c = 0; c < animation.channels_count; ++c)
            {
                const cgltf_animation_channel& channel = animation.channels[c];
                if (boneOf.contains(channel.target_node) && channel.sampler->input->count > 0)
                {
                    float last = 0.0f;
                    cgltf_accessor_read_float(channel.sampler->input, channel.sampler->input->count - 1, &last, 1);
                    duration = std::max(duration, last);
                }
            }

            AnimationClip clip;
            clip.name = animation.name != nullptr ? animation.name : "";
            clip.frameRate = frameRate;
            clip.frameCount = static_cast<int>(std::round(duration * frameRate)) + 1;
            clip.frames.resize(static_cast<std::size_t>(clip.frameCount) * boneCount);
            for (int frame = 0; frame < clip.frameCount; ++frame)
            {
                std::copy(skeleton.rest.begin(), skeleton.rest.end(), clip.frames.begin() + static_cast<std::ptrdiff_t>(frame * boneCount));
            }
            for (std::size_t c = 0; c < animation.channels_count; ++c)
            {
                const cgltf_animation_channel& channel = animation.channels[c];
                const auto bone = boneOf.find(channel.target_node);
                if (bone == boneOf.end() || channel.sampler->input->count == 0)
                {
                    continue;
                }
                for (int frame = 0; frame < clip.frameCount; ++frame)
                {
                    const float time = std::min(static_cast<float>(frame) / frameRate, duration);
                    BoneTransform& target = clip.frames[static_cast<std::size_t>(frame) * boneCount + static_cast<std::size_t>(bone->second)];
                    switch (channel.target_path)
                    {
                    case cgltf_animation_path_type_translation:
                        SampleChannel(*channel.sampler, time, &target.translation.x, 3);
                        break;
                    case cgltf_animation_path_type_rotation:
                        SampleChannel(*channel.sampler, time, &target.rotation.x, 4);
                        target.rotation = QuaternionNormalize(target.rotation);
                        break;
                    case cgltf_animation_path_type_scale:
                        SampleChannel(*channel.sampler, time, &target.scale.x, 3);
                        break;
                    default:
                        break;
                    }
                }
            }
            rig.clips.push_back(std::move(clip));
        }

        cgltf_free(data);
        return rig;
    }

    void CharacterRigLibrary::Add(CharacterRig rig)
    {
        const ModelId id = ModelIdFromName(rig.name);
        rigs[id] = std::move(rig);
    }

    const CharacterRig* CharacterRigLibrary::Find(ModelId id) const
    {
        const auto found = rigs.find(id);
        return found != rigs.end() ? &found->second : nullptr;
    }
}
