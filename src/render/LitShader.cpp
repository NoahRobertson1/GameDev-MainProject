#include "render/LitShader.h"

#include "core/Log.h"
#include "render/ShaderLoader.h"

#include <rlgl.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace game
{
    namespace
    {
        constexpr float AlphaCutoff = DefaultMaterialSettings.alphaCutoff;
        constexpr float ShapeRoughness = DefaultMaterialSettings.shapeRoughness;

        // Must match ToneMap() in lighting.glsl.
        float ToneMap(float x)
        {
            return std::clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f);
        }

        bool HasTexture(const Material& material, int map)
        {
            const unsigned int id = material.maps[map].texture.id;
            return id > 0 && id != rlGetTextureIdDefault();
        }
    }

    LitShader::LitShader(Variant variant)
    {
        const char* vertexFile = variant == Variant::InstancedModels ? "lit_instanced.vs"
                               : variant == Variant::Batch          ? "lit_batch.vs"
                                                                    : "lit_skinned.vs";
        shader = LoadShaderWithIncludes(vertexFile, "lit.fs");
        if (!IsShaderValid(shader))
        {
            return;
        }

        // raylib binds material map N to texture unit N when shader.locs[SHADER_LOC_MAP_DIFFUSE + N] is set.
        shader.locs[SHADER_LOC_MAP_ALBEDO] = GetShaderLocation(shader, "albedoMap");
        shader.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(shader, "normalMap");
        shader.locs[SHADER_LOC_MAP_ROUGHNESS] = GetShaderLocation(shader, "roughnessMap");
        shader.locs[SHADER_LOC_MAP_OCCLUSION] = GetShaderLocation(shader, "occlusionMap");
        shader.locs[SHADER_LOC_MAP_METALNESS] = GetShaderLocation(shader, "metalnessMap");

        lighting = LightingUniforms(shader);
        useNormalMapLoc = GetShaderLocation(shader, "useNormalMap");
        useRoughnessMapLoc = GetShaderLocation(shader, "useRoughnessMap");
        useOcclusionMapLoc = GetShaderLocation(shader, "useOcclusionMap");
        useMetalnessMapLoc = GetShaderLocation(shader, "useMetalnessMap");
        roughnessFactorLoc = GetShaderLocation(shader, "roughnessFactor");
        metalnessFactorLoc = GetShaderLocation(shader, "metalnessFactor");
        alphaCutoffLoc = GetShaderLocation(shader, "alphaCutoff");
        SetShaderValue(shader, alphaCutoffLoc, &AlphaCutoff, SHADER_UNIFORM_FLOAT);
        boneHiddenLoc = GetShaderLocation(shader, "boneHidden");

        if (variant == Variant::Batch)
        {
            // Placeholder shapes have no texture maps; their colour comes from the vertices.
            const int off = 0;
            SetShaderValue(shader, useNormalMapLoc, &off, SHADER_UNIFORM_INT);
            SetShaderValue(shader, useRoughnessMapLoc, &off, SHADER_UNIFORM_INT);
            SetShaderValue(shader, useOcclusionMapLoc, &off, SHADER_UNIFORM_INT);
            SetShaderValue(shader, useMetalnessMapLoc, &off, SHADER_UNIFORM_INT);
            SetShaderValue(shader, roughnessFactorLoc, &ShapeRoughness, SHADER_UNIFORM_FLOAT);
            const float dielectric = 0.0f;
            SetShaderValue(shader, metalnessFactorLoc, &dielectric, SHADER_UNIFORM_FLOAT);

            // DrawMesh*() sets colDiffuse per material, but raylib's batch does not.
            const float white[4]{ 1.0f, 1.0f, 1.0f, 1.0f };
            SetShaderValue(shader, GetShaderLocation(shader, "colDiffuse"), white, SHADER_UNIFORM_VEC4);
        }

        Log::Info("Lit shader loaded ({})", vertexFile);
    }

    LitShader::~LitShader()
    {
        if (IsShaderValid(shader))
        {
            UnloadShader(shader);
        }
    }

    bool LitShader::IsValid() const
    {
        return IsShaderValid(shader);
    }

    void LitShader::SetFrame(const Lighting& frameLighting, Vector3 cameraPosition, const ShadowMap* shadows) const
    {
        lighting.Set(frameLighting, cameraPosition, shadows);
    }

    void LitShader::SetBones(const Matrix* bones, int count) const
    {
        rlEnableShader(shader.id);
        rlSetUniformMatrices(shader.locs[SHADER_LOC_MATRIX_BONETRANSFORMS], bones, count);
    }

    void LitShader::SetHiddenBones(std::span<const float> hidden) const
    {
        if (boneHiddenLoc < 0)
        {
            return;
        }
        std::array<float, MaxBones> values{};
        std::copy_n(hidden.begin(), std::min(hidden.size(), values.size()), values.begin());
        rlEnableShader(shader.id);
        rlSetUniform(boneHiddenLoc, values.data(), RL_SHADER_UNIFORM_VEC4, MaxBones / 4);
    }

    void LitShader::SetMaterial(const Material& material) const
    {
        const int useNormal = HasTexture(material, MATERIAL_MAP_NORMAL) ? 1 : 0;
        const int useRoughness = HasTexture(material, MATERIAL_MAP_ROUGHNESS) ? 1 : 0;
        const int useOcclusion = HasTexture(material, MATERIAL_MAP_OCCLUSION) ? 1 : 0;
        const int useMetalness = HasTexture(material, MATERIAL_MAP_METALNESS) ? 1 : 0;
        const float roughness = material.maps[MATERIAL_MAP_ROUGHNESS].value > 0.0f ? material.maps[MATERIAL_MAP_ROUGHNESS].value : 1.0f;
        // glTF's metallic factor: 0 unless the model says otherwise (it scales the metal map).
        const float metalness = material.maps[MATERIAL_MAP_METALNESS].value;

        SetShaderValue(shader, useNormalMapLoc, &useNormal, SHADER_UNIFORM_INT);
        SetShaderValue(shader, useRoughnessMapLoc, &useRoughness, SHADER_UNIFORM_INT);
        SetShaderValue(shader, useOcclusionMapLoc, &useOcclusion, SHADER_UNIFORM_INT);
        SetShaderValue(shader, useMetalnessMapLoc, &useMetalness, SHADER_UNIFORM_INT);
        SetShaderValue(shader, roughnessFactorLoc, &roughness, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader, metalnessFactorLoc, &metalness, SHADER_UNIFORM_FLOAT);
    }

    Color LitShader::FogClearColor(const Lighting& lighting)
    {
        const Vector3 fog = ToLinear(lighting.fogColor, lighting.exposure);
        auto encode = [](float linear) {
            return static_cast<unsigned char>(std::lround(std::pow(ToneMap(linear), 1.0f / 2.2f) * 255.0f));
        };
        return Color{ encode(fog.x), encode(fog.y), encode(fog.z), 255 };
    }
}
