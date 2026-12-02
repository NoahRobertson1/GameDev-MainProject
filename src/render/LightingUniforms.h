#pragma once

#include "data/RenderTuning.h"

#include <raylib.h>

namespace game
{
    class ShadowMap;

    // The uniforms declared in assets/shaders/lighting.glsl, located once per
    // shader and set once per frame. Every lit shader (models, shapes,
    // terrain, water, impostors) uses one of these.
    class LightingUniforms
    {
    public:
        LightingUniforms() = default;
        explicit LightingUniforms(Shader shader);

        // Pass nullptr to draw without shadows.
        void Set(const Lighting& lighting, Vector3 cameraPosition, const ShadowMap* shadows) const;

        // Texture unit the shadow map is bound to; never used by material maps.
        static constexpr int ShadowMapTextureUnit = 14;

    private:
        Shader shader{};
        int viewPosLoc = -1;
        int sunDirectionLoc = -1;
        int sunColorLoc = -1;
        int skyAmbientLoc = -1;
        int groundAmbientLoc = -1;
        int fogColorLoc = -1;
        int fogDensityLoc = -1;
        int fogHeightFalloffLoc = -1;
        int mistDensityLoc = -1;
        int mistHeightLoc = -1;
        int mistFalloffLoc = -1;
        int mistPatchSizeLoc = -1;
        int mistDriftLoc = -1;
        int exposureLoc = -1;
        int localLightCountLoc = -1;
        int localLightPositionLoc = -1;
        int localLightColorLoc = -1;
        int localLightDirectionLoc = -1;
        int shadowEnabledLoc = -1;
        int lightViewProjectionLoc = -1;
        int shadowTexelSizeLoc = -1;
        int shadowNormalOffsetLoc = -1;
        int shadowDepthBiasLoc = -1;
    };

    // sRGB colour (0-255) to linear, optionally scaled.
    Vector3 ToLinear(Color color, float scale = 1.0f);
}
