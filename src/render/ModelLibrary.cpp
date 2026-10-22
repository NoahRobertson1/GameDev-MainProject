#include "render/ModelLibrary.h"

#include "core/AssetPaths.h"
#include "core/Log.h"
#include "data/RenderTuning.h"

#include <rlgl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>

namespace game
{
    namespace
    {
        constexpr int AnisotropicFiltering = DefaultMaterialSettings.anisotropicFiltering;
        constexpr int MaxIndexedVertices = 65535; // raylib meshes use 16-bit indices

        // Distance from the model origin to the farthest corner of its bounding box.
        float BoundingRadius(const Model& model)
        {
            const BoundingBox box = GetModelBoundingBox(model);
            const Vector3 corner{ std::max(std::fabs(box.min.x), std::fabs(box.max.x)),
                                  std::max(std::fabs(box.min.y), std::fabs(box.max.y)),
                                  std::max(std::fabs(box.min.z), std::fabs(box.max.z)) };
            return std::sqrt(corner.x * corner.x + corner.y * corner.y + corner.z * corner.z);
        }

        int CountTriangles(const Model& model)
        {
            int triangles = 0;
            for (int i = 0; i < model.meshCount; ++i)
            {
                triangles += model.meshes[i].triangleCount;
            }
            return triangles;
        }
    }

    ModelLibrary::ModelLibrary(Shader shader)
        : shader(shader)
    {
    }

    ModelLibrary::~ModelLibrary()
    {
        for (auto& [id, model] : models)
        {
            for (Model& level : model.levels)
            {
                UnloadModel(level);
            }
        }
        for (const unsigned int textureId : ownedTextures)
        {
            rlUnloadTexture(textureId);
        }
        Log::Info("Unloaded {} models and {} textures", models.size(), ownedTextures.size());
    }

    bool ModelLibrary::LoadGltf(std::string_view name, std::span<const std::string_view> levelFiles,
                                std::vector<float> switchDistances, bool castsShadows)
    {
        if (levelFiles.empty() || switchDistances.size() + 1 != levelFiles.size())
        {
            Log::Error("Model '{}': need one switch distance fewer than levels", name);
            return false;
        }

        const auto start = std::chrono::steady_clock::now();
        LodModel lodModel{ std::string(name), {}, std::move(switchDistances), {} };
        lodModel.castsShadows = castsShadows;

        for (const std::string_view file : levelFiles)
        {
            const std::string path = Assets::Path(file).string();
            Model model = LoadModel(path.c_str());
            if (!IsModelValid(model) || model.meshCount == 0)
            {
                Log::Error("Model '{}': failed to load '{}'", name, path);
                for (Model& loaded : lodModel.levels)
                {
                    UnloadModel(loaded);
                }
                return false;
            }

            for (int i = 0; i < model.meshCount; ++i)
            {
                if (model.meshes[i].vertexCount > MaxIndexedVertices)
                {
                    Log::Warning("Model '{}': mesh {} in '{}' has {} vertices; raylib supports {} per mesh",
                                 name, i, file, model.meshes[i].vertexCount, MaxIndexedVertices);
                }
            }

            PrepareModel(model);
            lodModel.levelTriangles.push_back(CountTriangles(model));
            lodModel.boundingRadius = std::max(lodModel.boundingRadius, BoundingRadius(model));
            lodModel.levels.push_back(model);
        }

        std::string triangles;
        for (const int count : lodModel.levelTriangles)
        {
            triangles += (triangles.empty() ? "" : " / ") + std::to_string(count);
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        Log::Info("Model '{}': {} levels, triangles {} ({:.2f} s)", name, lodModel.levels.size(), triangles, seconds);
        models[ModelIdFromName(name)] = std::move(lodModel);
        return true;
    }

    const LodModel* ModelLibrary::Find(ModelId id) const
    {
        const auto found = models.find(id);
        return found != models.end() ? &found->second : nullptr;
    }

    void ModelLibrary::PrepareModel(Model& model)
    {
        for (int m = 0; m < model.materialCount; ++m)
        {
            Material& material = model.materials[m];
            material.shader = shader;
            for (int map = 0; map <= MATERIAL_MAP_BRDF; ++map) // MATERIAL_MAP_BRDF is the last map slot
            {
                TrackTexture(material.maps[map].texture);
            }
        }
    }

    void ModelLibrary::TrackTexture(Texture2D& texture)
    {
        if (texture.id == 0 || texture.id == rlGetTextureIdDefault() || ownedTextures.contains(texture.id))
        {
            return;
        }

        // Mipmaps + trilinear + anisotropic filtering stop distant ground and
        // foliage from shimmering.
        GenTextureMipmaps(&texture);
        SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
        rlTextureParameters(texture.id, RL_TEXTURE_FILTER_ANISOTROPIC, AnisotropicFiltering);
        SetTextureWrap(texture, TEXTURE_WRAP_REPEAT);
        ownedTextures.insert(texture.id);
    }
}
