#include "render/Impostors.h"

#include "core/Log.h"
#include "render/ShaderLoader.h"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace game
{
    namespace
    {
        constexpr float ImpostorRoughness = 0.85f;

        // A unit quad standing on the origin: x in [-0.5, 0.5], y in [0, 1].
        Mesh CardMesh()
        {
            Mesh mesh{};
            mesh.vertexCount = 4;
            mesh.triangleCount = 2;
            mesh.vertices = static_cast<float*>(MemAlloc(4 * 3 * sizeof(float)));
            mesh.texcoords = static_cast<float*>(MemAlloc(4 * 2 * sizeof(float)));
            mesh.normals = static_cast<float*>(MemAlloc(4 * 3 * sizeof(float)));
            mesh.indices = static_cast<unsigned short*>(MemAlloc(6 * sizeof(unsigned short)));
            const float corners[4][2]{ { -0.5f, 0.0f }, { 0.5f, 0.0f }, { 0.5f, 1.0f }, { -0.5f, 1.0f } };
            for (int v = 0; v < 4; ++v)
            {
                mesh.vertices[v * 3 + 0] = corners[v][0];
                mesh.vertices[v * 3 + 1] = corners[v][1];
                mesh.vertices[v * 3 + 2] = 0.0f;
                mesh.texcoords[v * 2 + 0] = corners[v][0] + 0.5f;
                mesh.texcoords[v * 2 + 1] = corners[v][1];
                mesh.normals[v * 3 + 0] = 0.0f;
                mesh.normals[v * 3 + 1] = 0.0f;
                mesh.normals[v * 3 + 2] = 1.0f;
            }
            const unsigned short indices[6]{ 0, 1, 2, 0, 2, 3 };
            std::copy(std::begin(indices), std::end(indices), mesh.indices);
            UploadMesh(&mesh, false);
            return mesh;
        }

        void SetFloat(Shader shader, const char* name, float value)
        {
            SetShaderValue(shader, GetShaderLocation(shader, name), &value, SHADER_UNIFORM_FLOAT);
        }
    }

    Impostors::Impostors(ImpostorSettings settings)
        : settings(settings)
    {
        captureShader = LoadShaderWithIncludes("impostor_capture.vs", "impostor_capture.fs");
        drawShader = LoadShaderWithIncludes("impostor.vs", "impostor.fs");
        shadowShader = LoadShaderWithIncludes("impostor.vs", "impostor_shadow.fs");
        if (!IsShaderValid(captureShader) || !IsShaderValid(drawShader) || !IsShaderValid(shadowShader))
        {
            Log::Error("Impostor shaders failed to load; distant models will be drawn as meshes");
            return;
        }

        captureShader.locs[SHADER_LOC_MAP_ALBEDO] = GetShaderLocation(captureShader, "albedoMap");
        SetFloat(captureShader, "alphaCutoff", DefaultMaterialSettings.alphaCutoff);

        for (Shader* shader : { &drawShader, &shadowShader })
        {
            shader->locs[SHADER_LOC_MAP_ALBEDO] = GetShaderLocation(*shader, "albedoAtlas");
            shader->locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(*shader, "normalAtlas");
            shader->locs[SHADER_LOC_MAP_METALNESS] = -1;
            SetFloat(*shader, "alphaCutoff", settings.alphaCutoff);
            SetFloat(*shader, "viewCount", static_cast<float>(settings.views));
        }
        SetFloat(drawShader, "roughness", ImpostorRoughness);
        lighting = LightingUniforms(drawShader);

        card = CardMesh();
        drawMaterial = LoadMaterialDefault();
        drawMaterial.shader = drawShader;
        shadowMaterial = LoadMaterialDefault();
        shadowMaterial.shader = shadowShader;
    }

    Impostors::~Impostors()
    {
        for (auto& [id, impostor] : impostors)
        {
            UnloadRenderTexture(impostor.albedo);
            UnloadRenderTexture(impostor.normals);
        }
        if (card.vaoId != 0)
        {
            UnloadMesh(card);
        }
        for (Material* material : { &drawMaterial, &shadowMaterial })
        {
            RL_FREE(material->maps); // The textures and shaders are owned elsewhere
            material->maps = nullptr;
        }
        for (Shader* shader : { &captureShader, &drawShader, &shadowShader })
        {
            if (IsShaderValid(*shader))
            {
                UnloadShader(*shader);
            }
        }
    }

    bool Impostors::Bake(ModelId id, const Model& model)
    {
        if (!IsShaderValid(captureShader) || model.meshCount == 0)
        {
            return false;
        }

        // The card must cover the model from every direction: as wide as the
        // model's footprint circle, as tall as the model.
        const BoundingBox box = GetModelBoundingBox(model);
        const float radius = std::sqrt(std::max(box.min.x * box.min.x, box.max.x * box.max.x) +
                                       std::max(box.min.z * box.min.z, box.max.z * box.max.z));
        Impostor impostor;
        impostor.views = std::max(settings.views, 1);
        impostor.width = 2.0f * radius;
        impostor.height = box.max.y - box.min.y;
        impostor.bottom = box.min.y;

        const int cellWidth = settings.cellWidth;
        const int cellHeight = std::clamp(static_cast<int>(std::lround(static_cast<float>(cellWidth) * impostor.height / impostor.width)),
                                          32, settings.maxCellHeight);
        const int atlasWidth = cellWidth * impostor.views;
        impostor.albedo = LoadRenderTexture(atlasWidth, cellHeight);
        impostor.normals = LoadRenderTexture(atlasWidth, cellHeight);

        const int modeLoc = GetShaderLocation(captureShader, "captureMode");
        const int rightLoc = GetShaderLocation(captureShader, "captureRight");
        const int towardsLoc = GetShaderLocation(captureShader, "captureTowards");
        const float distance = radius + impostor.height + 10.0f;

        for (int mode = 0; mode < 2; ++mode)
        {
            RenderTexture2D& target = mode == 0 ? impostor.albedo : impostor.normals;
            SetShaderValue(captureShader, modeLoc, &mode, SHADER_UNIFORM_INT);
            BeginTextureMode(target);
            // Transparent; the colour is what blurs into the edges at small mip levels.
            ClearBackground(mode == 0 ? Color{ 52, 60, 40, 0 } : Color{ 128, 128, 255, 0 });
            rlEnableDepthTest();
            rlDisableBackfaceCulling();

            for (int view = 0; view < impostor.views; ++view)
            {
                const float angle = static_cast<float>(view) * 2.0f * std::numbers::pi_v<float> / static_cast<float>(impostor.views);
                const Vector3 towards{ std::sin(angle), 0.0f, std::cos(angle) };
                const Vector3 right = Vector3CrossProduct({ 0.0f, 1.0f, 0.0f }, towards);
                SetShaderValue(captureShader, rightLoc, &right, SHADER_UNIFORM_VEC3);
                SetShaderValue(captureShader, towardsLoc, &towards, SHADER_UNIFORM_VEC3);

                rlDrawRenderBatchActive();
                rlViewport(view * cellWidth, 0, cellWidth, cellHeight);
                rlMatrixMode(RL_PROJECTION);
                rlLoadIdentity();
                rlOrtho(-radius, radius, box.min.y, box.max.y, 0.1, 2.0 * distance);
                rlMatrixMode(RL_MODELVIEW);
                rlLoadIdentity();
                rlMultMatrixf(MatrixToFloat(MatrixLookAt(Vector3Scale(towards, distance), { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f })));

                for (int m = 0; m < model.meshCount; ++m)
                {
                    Material material = model.materials[model.meshMaterial[m]];
                    material.shader = captureShader;
                    DrawMesh(model.meshes[m], material, MatrixIdentity());
                }
            }

            rlDrawRenderBatchActive();
            rlEnableBackfaceCulling();
            rlDisableDepthTest();
            EndTextureMode();

            GenTextureMipmaps(&target.texture);
            SetTextureFilter(target.texture, TEXTURE_FILTER_TRILINEAR);
            SetTextureWrap(target.texture, TEXTURE_WRAP_CLAMP);
        }

        impostors[id] = impostor;
        Log::Info("Impostor {:#010x}: {} views of {} x {} px, card {:.1f} x {:.1f} m", id, impostor.views, cellWidth, cellHeight,
                  impostor.width, impostor.height);
        return true;
    }

    void Impostors::SetFrame(const Lighting& frameLighting, Vector3 cameraPosition, const ShadowMap* shadows) const
    {
        lighting.Set(frameLighting, cameraPosition, shadows);
        SetShaderValue(drawShader, GetShaderLocation(drawShader, "facePosition"), &cameraPosition, SHADER_UNIFORM_VEC3);
        const Vector3 none{ 0.0f, 0.0f, 0.0f };
        SetShaderValue(drawShader, GetShaderLocation(drawShader, "faceDirection"), &none, SHADER_UNIFORM_VEC3);
    }

    void Impostors::SetCardUniforms(Shader shader, const Impostor& impostor) const
    {
        const Vector2 size{ impostor.width, impostor.height };
        SetShaderValue(shader, GetShaderLocation(shader, "impostorSize"), &size, SHADER_UNIFORM_VEC2);
        SetFloat(shader, "impostorBottom", impostor.bottom);
    }

    void Impostors::Draw(ModelId id, const std::vector<Matrix>& transforms)
    {
        const auto found = impostors.find(id);
        if (found == impostors.end() || transforms.empty())
        {
            return;
        }
        SetCardUniforms(drawShader, found->second);
        drawMaterial.maps[MATERIAL_MAP_ALBEDO].texture = found->second.albedo.texture;
        drawMaterial.maps[MATERIAL_MAP_NORMAL].texture = found->second.normals.texture;
        rlDisableBackfaceCulling();
        DrawMeshInstanced(card, drawMaterial, transforms.data(), static_cast<int>(transforms.size()));
        rlEnableBackfaceCulling();
    }

    void Impostors::DrawShadowCasters(ModelId id, const std::vector<Matrix>& transforms, Vector3 sunDirection)
    {
        const auto found = impostors.find(id);
        if (found == impostors.end() || transforms.empty())
        {
            return;
        }
        Vector3 facing{ sunDirection.x, 0.0f, sunDirection.z };
        facing = Vector3LengthSqr(facing) > 1e-6f ? Vector3Normalize(facing) : Vector3{ 0.0f, 0.0f, 1.0f };
        SetShaderValue(shadowShader, GetShaderLocation(shadowShader, "faceDirection"), &facing, SHADER_UNIFORM_VEC3);
        SetCardUniforms(shadowShader, found->second);
        shadowMaterial.maps[MATERIAL_MAP_ALBEDO].texture = found->second.albedo.texture;
        rlDisableBackfaceCulling();
        DrawMeshInstanced(card, shadowMaterial, transforms.data(), static_cast<int>(transforms.size()));
        rlEnableBackfaceCulling();
    }
}
