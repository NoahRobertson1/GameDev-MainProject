#pragma once

#include "data/RenderTuning.h"

#include <raylib.h>

namespace game
{
    // Moves a point so that, seen from the sun, it lands exactly on a shadow-map
    // texel. Keeping the shadow camera on the texel grid stops shadow edges
    // from shimmering as the view moves.
    Vector3 SnapToShadowTexels(Vector3 point, Vector3 sunDirection, float texelWorldSize);

    // A single directional (sun) shadow map that follows the camera.
    // Owns GPU resources: create after the window opens, destroy before it closes.
    class ShadowMap
    {
    public:
        explicit ShadowMap(ShadowSettings settings = {});
        ~ShadowMap();
        ShadowMap(const ShadowMap&) = delete;
        ShadowMap& operator=(const ShadowMap&) = delete;

        bool IsValid() const { return valid; }

        // Places the light camera over the area around and ahead of viewCamera,
        // then starts rendering depth into the shadow map. Draw casters, then End().
        void Begin(const Camera3D& viewCamera, Vector3 sunDirection);
        void End();

        // Whether something at position with the given radius can cast a shadow
        // inside the area covered this frame (call after Begin()).
        bool Covers(Vector3 position, float radius) const;

        Shader InstancedDepthShader() const { return instancedDepthShader; }
        Shader BatchDepthShader() const { return batchDepthShader; }
        Shader SkinnedDepthShader() const { return skinnedDepthShader; }

        Matrix LightViewProjection() const { return lightViewProjection; }
        unsigned int DepthTextureId() const { return depthTexture; }
        float TexelSize() const { return 1.0f / static_cast<float>(settings.resolution); }
        float NormalOffset() const;
        float DepthBias() const;
        const ShadowSettings& Settings() const { return settings; }

    private:
        ShadowSettings settings;
        bool valid = false;

        unsigned int framebuffer = 0;
        unsigned int depthTexture = 0; // Freed together with the framebuffer
        unsigned int colorTexture = 0; // Only if the driver needs a colour attachment

        Shader instancedDepthShader{};
        Shader batchDepthShader{};
        Shader skinnedDepthShader{};

        Matrix lightViewProjection{};
        double savedNearPlane = 0.0;
        double savedFarPlane = 0.0;

        Vector3 coverageCentre{};
        Vector3 lightRight{};
        Vector3 lightUp{};
    };
}
