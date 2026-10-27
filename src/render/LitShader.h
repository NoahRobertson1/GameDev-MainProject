#pragma once

#include "data/RenderTuning.h"
#include "render/LightingUniforms.h"

#include <raylib.h>

#include <span>
#include <string_view>

namespace game
{
    class ShadowMap;

    // The lit PBR shader: assets/shaders/lit.fs with the instanced-model, the
    // immediate-mode batch or the skinned (character) vertex shader.
    // Owns a GPU resource: create after the window opens, destroy before it closes.
    class LitShader
    {
    public:
        enum class Variant
        {
            InstancedModels, // lit_instanced.vs, used with DrawMeshInstanced()
            Batch,           // lit_batch.vs, used with DrawCube() & co. inside BeginShaderMode()
            Skinned          // lit_skinned.vs, used with DrawMesh() after SetBones()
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

        // Skinned only: the character's skinning matrices, before drawing its meshes.
        void SetBones(const Matrix* bones, int count) const;
        // Skinned only: per bone, 1 = left out (see lit_skinned.vs); empty = all drawn.
        void SetHiddenBones(std::span<const float> hidden) const;
        static constexpr int MaxBones = 128; // As lit_skinned.vs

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
        int boneHiddenLoc = -1;
    };
}
