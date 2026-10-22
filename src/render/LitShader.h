#pragma once

#include "data/RenderTuning.h"

#include <raylib.h>

#include <string_view>

namespace game
{
    class ShadowMap;

    // The lit PBR shader: assets/shaders/lit.fs with either the instanced-model
    // vertex shader or the immediate-mode batch vertex shader.
    // Owns a GPU resource: create after the window opens, destroy before it closes.
    class LitShader
    {
    public:
        enum class Variant
        {
            InstancedModels, // lit_instanced.vs, used with DrawMeshInstanced()
            Batch            // lit_batch.vs, used with DrawCube() & co. inside BeginShaderMode()
        };

        explicit LitShader(Variant variant);
        ~LitShader();
        LitShader(const LitShader&) = delete;
        LitShader& operator=(const LitShader&) = delete;

        bool IsValid() const;
        Shader Get() const { return shader; }

        // Call once per frame before drawing. Pass nullptr to draw without shadows.
        void SetFrame(const Lighting& lighting, Vector3 cameraPosition, const ShadowMap* shadows) const;

        // Call before each draw; tells the shader which maps the material really has.
        void SetMaterial(const Material& material) const;

        // Texture unit the shadow map is bound to; never used by material maps.
        static constexpr int ShadowMapTextureUnit = 14;

        // The colour the sky must be cleared to so distant fog blends into it.
        static Color FogClearColor(const Lighting& lighting);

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
        int exposureLoc = -1;
        int useNormalMapLoc = -1;
        int useRoughnessMapLoc = -1;
        int useOcclusionMapLoc = -1;
        int roughnessFactorLoc = -1;
        int alphaCutoffLoc = -1;
        int shadowEnabledLoc = -1;
        int lightViewProjectionLoc = -1;
        int shadowTexelSizeLoc = -1;
        int shadowNormalOffsetLoc = -1;
        int shadowDepthBiasLoc = -1;
    };
}
