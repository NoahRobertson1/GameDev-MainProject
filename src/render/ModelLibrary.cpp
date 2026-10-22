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

        // A size x size grid on the XZ plane, centred on the origin, raised by
        // `height` (flat when empty). Normals and tangents follow the slope.
        Mesh GenerateGroundMesh(float size, float textureTileSize, int cells, const GroundHeightFunction& height)
        {
            auto heightAt = [&](float x, float z) { return height ? height(x, z) : 0.0f; };

            const int verticesPerSide = cells + 1;
            const int vertexCount = verticesPerSide * verticesPerSide;

            Mesh mesh{};
            mesh.vertexCount = vertexCount;
            mesh.triangleCount = cells * cells * 2;
            mesh.vertices = static_cast<float*>(MemAlloc(static_cast<unsigned int>(vertexCount * 3 * sizeof(float))));
            mesh.normals = static_cast<float*>(MemAlloc(static_cast<unsigned int>(vertexCount * 3 * sizeof(float))));
            mesh.texcoords = static_cast<float*>(MemAlloc(static_cast<unsigned int>(vertexCount * 2 * sizeof(float))));
            mesh.tangents = static_cast<float*>(MemAlloc(static_cast<unsigned int>(vertexCount * 4 * sizeof(float))));
            mesh.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned int>(mesh.triangleCount * 3 * sizeof(unsigned short))));

            const float half = size * 0.5f;
            const float step = size / static_cast<float>(cells);
            for (int z = 0; z < verticesPerSide; ++z)
            {
                for (int x = 0; x < verticesPerSide; ++x)
                {
                    const int v = z * verticesPerSide + x;
                    const float px = -half + static_cast<float>(x) * step;
                    const float pz = -half + static_cast<float>(z) * step;

                    // Slope from central differences.
                    const float slopeX = (heightAt(px + step, pz) - heightAt(px - step, pz)) / (2.0f * step);
                    const float slopeZ = (heightAt(px, pz + step) - heightAt(px, pz - step)) / (2.0f * step);
                    const float normalLength = std::sqrt(slopeX * slopeX + 1.0f + slopeZ * slopeZ);
                    const float tangentLength = std::sqrt(1.0f + slopeX * slopeX);

                    mesh.vertices[v * 3 + 0] = px;
                    mesh.vertices[v * 3 + 1] = heightAt(px, pz);
                    mesh.vertices[v * 3 + 2] = pz;
                    mesh.normals[v * 3 + 0] = -slopeX / normalLength;
                    mesh.normals[v * 3 + 1] = 1.0f / normalLength;
                    mesh.normals[v * 3 + 2] = -slopeZ / normalLength;
                    mesh.texcoords[v * 2 + 0] = px / textureTileSize;
                    mesh.texcoords[v * 2 + 1] = pz / textureTileSize;
                    mesh.tangents[v * 4 + 0] = 1.0f / tangentLength; // +U runs along +X, following the slope
                    mesh.tangents[v * 4 + 1] = slopeX / tangentLength;
                    mesh.tangents[v * 4 + 2] = 0.0f;
                    mesh.tangents[v * 4 + 3] = 1.0f;
                }
            }

            int i = 0;
            for (int z = 0; z < cells; ++z)
            {
                for (int x = 0; x < cells; ++x)
                {
                    const auto topLeft = static_cast<unsigned short>(z * verticesPerSide + x);
                    const auto topRight = static_cast<unsigned short>(topLeft + 1);
                    const auto bottomLeft = static_cast<unsigned short>(topLeft + verticesPerSide);
                    const auto bottomRight = static_cast<unsigned short>(bottomLeft + 1);

                    // Counter-clockwise when seen from above
                    mesh.indices[i++] = topLeft;
                    mesh.indices[i++] = bottomLeft;
                    mesh.indices[i++] = topRight;
                    mesh.indices[i++] = topRight;
                    mesh.indices[i++] = bottomLeft;
                    mesh.indices[i++] = bottomRight;
                }
            }

            UploadMesh(&mesh, false);
            return mesh;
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
                                std::vector<float> switchDistances)
    {
        if (levelFiles.empty() || switchDistances.size() + 1 != levelFiles.size())
        {
            Log::Error("Model '{}': need one switch distance fewer than levels", name);
            return false;
        }

        const auto start = std::chrono::steady_clock::now();
        LodModel lodModel{ std::string(name), {}, std::move(switchDistances), {} };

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

    bool ModelLibrary::CreateGroundPlane(std::string_view name, float size, float textureTileSize,
                                         std::string_view colorTexture, std::string_view normalTexture,
                                         std::string_view roughnessTexture, std::string_view occlusionTexture,
                                         const GroundHeightFunction& height)
    {
        // About one vertex per metre, so small hills keep their shape, while
        // staying under the 16-bit index limit (at most 255 x 255 cells).
        const int cells = std::clamp(static_cast<int>(std::ceil(size)), 1, 255);
        Model model = LoadModelFromMesh(GenerateGroundMesh(size, textureTileSize, cells, height));
        Material& material = model.materials[0];
        material.maps[MATERIAL_MAP_ALBEDO].texture = LoadTrackedTexture(colorTexture);
        material.maps[MATERIAL_MAP_NORMAL].texture = LoadTrackedTexture(normalTexture);
        material.maps[MATERIAL_MAP_ROUGHNESS].texture = LoadTrackedTexture(roughnessTexture);
        material.maps[MATERIAL_MAP_ROUGHNESS].value = 1.0f;
        material.maps[MATERIAL_MAP_OCCLUSION].texture = LoadTrackedTexture(occlusionTexture);
        PrepareModel(model);

        for (const int map : { MATERIAL_MAP_ALBEDO, MATERIAL_MAP_NORMAL, MATERIAL_MAP_ROUGHNESS, MATERIAL_MAP_OCCLUSION })
        {
            if (material.maps[map].texture.id == 0)
            {
                Log::Error("Ground '{}': a texture failed to load", name);
                UnloadModel(model);
                return false;
            }
        }

        LodModel ground{ std::string(name), { model }, {}, { CountTriangles(model) } };
        ground.boundingRadius = BoundingRadius(model);
        ground.castsShadows = false; // Flat ground only receives shadows
        models[ModelIdFromName(name)] = std::move(ground);
        Log::Info("Ground '{}': {} x {} m, texture tiles every {} m", name, size, size, textureTileSize);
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

    Texture2D ModelLibrary::LoadTrackedTexture(std::string_view relativePath)
    {
        const std::string path = Assets::Path(relativePath).string();
        Texture2D texture = LoadTexture(path.c_str());
        if (!IsTextureValid(texture))
        {
            Log::Error("Failed to load texture '{}'", path);
        }
        return texture;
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
