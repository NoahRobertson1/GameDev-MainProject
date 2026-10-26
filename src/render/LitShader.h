#pragma once

#include "data/RenderTuning.h"
#include "render/LightingUniforms.h"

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

        static constexpr int ShadowMapTextureUnit = LightingUniforms::ShadowMapTextureUnit;

        // The colour the sky must be cleared to so distant fog blends into it.
        static Color FogClearColor(const Lighting& lighting);

    private:
        Shader shader{};
        LightingUniforms lighting;

        int useNormalMapLoc = -1;
        int useRoughnessMapLoc = -1;
        int useOcclusionMapLoc = -1;
        int useMetalnessMapLoc = -1;
        int roughnessFactorLoc = -1;
        int metalnessFactorLoc = -1;
        int alphaCutoffLoc = -1;
    };
}
