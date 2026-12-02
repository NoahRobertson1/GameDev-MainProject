#include "render/LightingUniforms.h"

#include "render/ShadowMap.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace game
{
    Vector3 ToLinear(Color color, float scale)
    {
        auto linear = [](unsigned char value) { return std::pow(static_cast<float>(value) / 255.0f, 2.2f); };
        return { linear(color.r) * scale, linear(color.g) * scale, linear(color.b) * scale };
    }

    LightingUniforms::LightingUniforms(Shader shader)
        : shader(shader)
    {
        viewPosLoc = GetShaderLocation(shader, "viewPos");
        sunDirectionLoc = GetShaderLocation(shader, "sunDirection");
        sunColorLoc = GetShaderLocation(shader, "sunColor");
        skyAmbientLoc = GetShaderLocation(shader, "skyAmbient");
        groundAmbientLoc = GetShaderLocation(shader, "groundAmbient");
        fogColorLoc = GetShaderLocation(shader, "fogColor");
        fogDensityLoc = GetShaderLocation(shader, "fogDensity");
        fogHeightFalloffLoc = GetShaderLocation(shader, "fogHeightFalloff");
        mistDensityLoc = GetShaderLocation(shader, "mistDensity");
        mistHeightLoc = GetShaderLocation(shader, "mistHeight");
        mistFalloffLoc = GetShaderLocation(shader, "mistFalloff");
        mistPatchSizeLoc = GetShaderLocation(shader, "mistPatchSize");
        mistDriftLoc = GetShaderLocation(shader, "mistDrift");
        exposureLoc = GetShaderLocation(shader, "exposure");
        localLightCountLoc = GetShaderLocation(shader, "localLightCount");
        localLightPositionLoc = GetShaderLocation(shader, "localLightPosition");
        localLightColorLoc = GetShaderLocation(shader, "localLightColor");
        localLightDirectionLoc = GetShaderLocation(shader, "localLightDirection");
        shadowEnabledLoc = GetShaderLocation(shader, "shadowEnabled");
        lightViewProjectionLoc = GetShaderLocation(shader, "lightViewProjection");
        shadowTexelSizeLoc = GetShaderLocation(shader, "shadowTexelSize");
        shadowNormalOffsetLoc = GetShaderLocation(shader, "shadowNormalOffset");
        shadowDepthBiasLoc = GetShaderLocation(shader, "shadowDepthBias");

        const int shadowUnit = ShadowMapTextureUnit;
        SetShaderValue(shader, GetShaderLocation(shader, "shadowMap"), &shadowUnit, SHADER_UNIFORM_SAMPLER2D);
    }

    void LightingUniforms::Set(const Lighting& lighting, Vector3 cameraPosition, const ShadowMap* shadows) const
    {
        if (!IsShaderValid(shader))
        {
            return;
        }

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

        // The mist drifts with the wall clock: it is scenery, not simulation.
        const float windRadians = lighting.mistWindDirection * DEG2RAD;
        const auto drifted = static_cast<float>(GetTime()) * lighting.mistWindSpeed;
        const Vector2 drift{ -std::sin(windRadians) * drifted, -std::cos(windRadians) * drifted };
        SetShaderValue(shader, mistDensityLoc, &lighting.mistDensity, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader, mistHeightLoc, &lighting.mistHeight, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader, mistFalloffLoc, &lighting.mistFalloff, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader, mistPatchSizeLoc, &lighting.mistPatchSize, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader, mistDriftLoc, &drift, SHADER_UNIFORM_VEC2);
        SetShaderValue(shader, exposureLoc, &lighting.exposure, SHADER_UNIFORM_FLOAT);

        // The lamps near the camera.
        const int lamps = std::clamp(lighting.localLightCount, 0, MaxLocalLights);
        SetShaderValue(shader, localLightCountLoc, &lamps, SHADER_UNIFORM_INT);
        if (lamps > 0)
        {
            std::array<Vector4, MaxLocalLights> positions{};
            std::array<Vector4, MaxLocalLights> colours{};
            std::array<Vector4, MaxLocalLights> directions{};
            for (int i = 0; i < lamps; ++i)
            {
                const LocalLight& lamp = lighting.localLights[static_cast<std::size_t>(i)];
                positions[static_cast<std::size_t>(i)] = { lamp.position.x, lamp.position.y, lamp.position.z, lamp.range };
                colours[static_cast<std::size_t>(i)] = { lamp.colour.x, lamp.colour.y, lamp.colour.z, lamp.cosOuter };
                directions[static_cast<std::size_t>(i)] = { lamp.direction.x, lamp.direction.y, lamp.direction.z, lamp.cosInner };
            }
            SetShaderValueV(shader, localLightPositionLoc, positions.data(), SHADER_UNIFORM_VEC4, lamps);
            SetShaderValueV(shader, localLightColorLoc, colours.data(), SHADER_UNIFORM_VEC4, lamps);
            SetShaderValueV(shader, localLightDirectionLoc, directions.data(), SHADER_UNIFORM_VEC4, lamps);
        }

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
}
