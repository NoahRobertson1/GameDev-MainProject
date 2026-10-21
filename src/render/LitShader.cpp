#include "render/LitShader.h"

#include "core/AssetPaths.h"
#include "core/Log.h"
#include "render/ShadowMap.h"

#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace game
{
    namespace
    {
        constexpr float AlphaCutoff = DefaultMaterialSettings.alphaCutoff;
        constexpr float ShapeRoughness = DefaultMaterialSettings.shapeRoughness;

        float SrgbToLinear(unsigned char value)
        {
            return std::pow(static_cast<float>(value) / 255.0f, 2.2f);
        }

        Vector3 ToLinear(Color color, float scale = 1.0f)
        {
            return { SrgbToLinear(color.r) * scale, SrgbToLinear(color.g) * scale, SrgbToLinear(color.b) * scale };
        }

        // Must match ToneMap() in lit.fs.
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
        const char* vertexFile = variant == Variant::InstancedModels ? "shaders/lit_instanced.vs" : "shaders/lit_batch.vs";
        const std::string vertexPath = Assets::Path(vertexFile).string();
        const std::string fragmentPath = Assets::Path("shaders/lit.fs").string();
        shader = LoadShader(vertexPath.c_str(), fragmentPath.c_str());

        if (!IsShaderValid(shader))
        {
            Log::Error("Failed to load the lit shader from '{}' and '{}'", vertexPath, fragmentPath);
            return;
        }

        // raylib binds material map N to texture unit N when shader.locs[SHADER_LOC_MAP_DIFFUSE + N] is set.
        shader.locs[SHADER_LOC_MAP_ALBEDO] = GetShaderLocation(shader, "albedoMap");
        shader.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(shader, "normalMap");
        shader.locs[SHADER_LOC_MAP_ROUGHNESS] = GetShaderLocation(shader, "roughnessMap");
        shader.locs[SHADER_LOC_MAP_OCCLUSION] = GetShaderLocation(shader, "occlusionMap");
        shader.locs[SHADER_LOC_MAP_METALNESS] = -1; // Not used: everything outdoors is dielectric for now

        viewPosLoc = GetShaderLocation(shader, "viewPos");
        sunDirectionLoc = GetShaderLocation(shader, "sunDirection");
        sunColorLoc = GetShaderLocation(shader, "sunColor");
        skyAmbientLoc = GetShaderLocation(shader, "skyAmbient");
        groundAmbientLoc = GetShaderLocation(shader, "groundAmbient");
        fogColorLoc = GetShaderLocation(shader, "fogColor");
        fogDensityLoc = GetShaderLocation(shader, "fogDensity");
        fogHeightFalloffLoc = GetShaderLocation(shader, "fogHeightFalloff");
        exposureLoc = GetShaderLocation(shader, "exposure");
        useNormalMapLoc = GetShaderLocation(shader, "useNormalMap");
        useRoughnessMapLoc = GetShaderLocation(shader, "useRoughnessMap");
        useOcclusionMapLoc = GetShaderLocation(shader, "useOcclusionMap");
        roughnessFactorLoc = GetShaderLocation(shader, "roughnessFactor");
        alphaCutoffLoc = GetShaderLocation(shader, "alphaCutoff");
        shadowEnabledLoc = GetShaderLocation(shader, "shadowEnabled");
        lightViewProjectionLoc = GetShaderLocation(shader, "lightViewProjection");
        shadowTexelSizeLoc = GetShaderLocation(shader, "shadowTexelSize");
        shadowNormalOffsetLoc = GetShaderLocation(shader, "shadowNormalOffset");
        shadowDepthBiasLoc = GetShaderLocation(shader, "shadowDepthBias");

        SetShaderValue(shader, alphaCutoffLoc, &AlphaCutoff, SHADER_UNIFORM_FLOAT);
        const int shadowUnit = ShadowMapTextureUnit;
        SetShaderValue(shader, GetShaderLocation(shader, "shadowMap"), &shadowUnit, SHADER_UNIFORM_SAMPLER2D);

        if (variant == Variant::Batch)
        {
            // Placeholder shapes have no texture maps; their colour comes from the vertices.
            const int off = 0;
            SetShaderValue(shader, useNormalMapLoc, &off, SHADER_UNIFORM_INT);
            SetShaderValue(shader, useRoughnessMapLoc, &off, SHADER_UNIFORM_INT);
            SetShaderValue(shader, useOcclusionMapLoc, &off, SHADER_UNIFORM_INT);
            SetShaderValue(shader, roughnessFactorLoc, &ShapeRoughness, SHADER_UNIFORM_FLOAT);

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

    void LitShader::SetFrame(const Lighting& lighting, Vector3 cameraPosition, const ShadowMap* shadows) const
    {
        const float length = std::sqrt(lighting.sunDirection.x * lighting.sunDirection.x +
                                       lighting.sunDirection.y * lighting.sunDirection.y +
                                       lighting.sunDirection.z * lighting.sunDirection.z);
        const Vector3 sunDirection{ lighting.sunDirection.x / length, lighting.sunDirection.y / length, lighting.sunDirection.z / length };
        const Vector3 sunColor = ToLinear(lighting.sunColor, lighting.sunIntensity);
        const Vector3 skyAmbient = ToLinear(lighting.skyAmbient, lighting.ambientIntensity);
        const Vector3 groundAmbient = ToLinear(lighting.groundAmbient, lighting.ambientIntensity);
        const Vector3 fogColor = ToLinear(lighting.fogColor);

        SetShaderValue(shader, viewPosLoc, &cameraPosition, SHADER_UNIFORM_VEC3);
        SetShaderValue(shader, sunDirectionLoc, &sunDirection, SHADER_UNIFORM_VEC3);
        SetShaderValue(shader, sunColorLoc, &sunColor, SHADER_UNIFORM_VEC3);
        SetShaderValue(shader, skyAmbientLoc, &skyAmbient, SHADER_UNIFORM_VEC3);
        SetShaderValue(shader, groundAmbientLoc, &groundAmbient, SHADER_UNIFORM_VEC3);
        SetShaderValue(shader, fogColorLoc, &fogColor, SHADER_UNIFORM_VEC3);
        SetShaderValue(shader, fogDensityLoc, &lighting.fogDensity, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader, fogHeightFalloffLoc, &lighting.fogHeightFalloff, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader, exposureLoc, &lighting.exposure, SHADER_UNIFORM_FLOAT);

        const int shadowEnabled = (shadows != nullptr && shadows->IsValid()) ? 1 : 0;
        SetShaderValue(shader, shadowEnabledLoc, &shadowEnabled, SHADER_UNIFORM_INT);
        if (shadowEnabled == 1)
        {
            const float texelSize = shadows->TexelSize();
            const float normalOffset = shadows->NormalOffset();
            const float depthBias = shadows->DepthBias();
            SetShaderValueMatrix(shader, lightViewProjectionLoc, shadows->LightViewProjection());
            SetShaderValue(shader, shadowTexelSizeLoc, &texelSize, SHADER_UNIFORM_FLOAT);
            SetShaderValue(shader, shadowNormalOffsetLoc, &normalOffset, SHADER_UNIFORM_FLOAT);
            SetShaderValue(shader, shadowDepthBiasLoc, &depthBias, SHADER_UNIFORM_FLOAT);
        }
    }

    void LitShader::SetMaterial(const Material& material) const
    {
        const int useNormal = HasTexture(material, MATERIAL_MAP_NORMAL) ? 1 : 0;
        const int useRoughness = HasTexture(material, MATERIAL_MAP_ROUGHNESS) ? 1 : 0;
        const int useOcclusion = HasTexture(material, MATERIAL_MAP_OCCLUSION) ? 1 : 0;
        const float roughness = material.maps[MATERIAL_MAP_ROUGHNESS].value > 0.0f ? material.maps[MATERIAL_MAP_ROUGHNESS].value : 1.0f;

        SetShaderValue(shader, useNormalMapLoc, &useNormal, SHADER_UNIFORM_INT);
        SetShaderValue(shader, useRoughnessMapLoc, &useRoughness, SHADER_UNIFORM_INT);
        SetShaderValue(shader, useOcclusionMapLoc, &useOcclusion, SHADER_UNIFORM_INT);
        SetShaderValue(shader, roughnessFactorLoc, &roughness, SHADER_UNIFORM_FLOAT);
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
