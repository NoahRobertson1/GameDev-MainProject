#include "render/ShadowMap.h"

#include "core/AssetPaths.h"
#include "core/Log.h"

#include <raymath.h>
#include <rlgl.h>

#include <cmath>
#include <string>

namespace game
{
    namespace
    {
        constexpr float AlphaCutoff = DefaultMaterialSettings.alphaCutoff;

        // The light camera gets its own tight clip range: raylib may give the
        // shadow map only 16-bit depth, so spreading it over raylib's default
        // 0.05-4000 m range would leave ~6 cm depth steps and blocky acne.
        constexpr double ShadowNearPlane = 1.0;

        // Right and up axes of a camera looking along -sunDirection with world up = +Y.
        void LightBasis(Vector3 sunDirection, Vector3& right, Vector3& up)
        {
            const Vector3 forward = Vector3Negate(Vector3Normalize(sunDirection));
            Vector3 worldUp{ 0.0f, 1.0f, 0.0f };
            if (std::fabs(Vector3DotProduct(forward, worldUp)) > 0.99f)
            {
                worldUp = { 0.0f, 0.0f, 1.0f }; // Sun straight overhead
            }
            right = Vector3Normalize(Vector3CrossProduct(forward, worldUp));
            up = Vector3CrossProduct(right, forward);
        }

        Shader LoadDepthShader(const char* vertexFile)
        {
            const std::string vertexPath = Assets::Path(vertexFile).string();
            const std::string fragmentPath = Assets::Path("shaders/shadow.fs").string();
            Shader shader = LoadShader(vertexPath.c_str(), fragmentPath.c_str());
            if (IsShaderValid(shader))
            {
                shader.locs[SHADER_LOC_MAP_ALBEDO] = GetShaderLocation(shader, "albedoMap");
                shader.locs[SHADER_LOC_MAP_METALNESS] = -1;
                shader.locs[SHADER_LOC_MAP_NORMAL] = -1;
                SetShaderValue(shader, GetShaderLocation(shader, "alphaCutoff"), &AlphaCutoff, SHADER_UNIFORM_FLOAT);
            }
            return shader;
        }
    }

    Vector3 SnapToShadowTexels(Vector3 point, Vector3 sunDirection, float texelWorldSize)
    {
        Vector3 right{};
        Vector3 up{};
        LightBasis(sunDirection, right, up);
        const Vector3 forward = Vector3CrossProduct(up, right);

        const float x = std::round(Vector3DotProduct(point, right) / texelWorldSize) * texelWorldSize;
        const float y = std::round(Vector3DotProduct(point, up) / texelWorldSize) * texelWorldSize;
        const float z = Vector3DotProduct(point, forward);
        return Vector3Add(Vector3Add(Vector3Scale(right, x), Vector3Scale(up, y)), Vector3Scale(forward, z));
    }

    ShadowMap::ShadowMap(ShadowSettings settings)
        : settings(settings)
    {
        instancedDepthShader = LoadDepthShader("shaders/shadow_instanced.vs");
        batchDepthShader = LoadDepthShader("shaders/shadow_batch.vs");
        skinnedDepthShader = LoadDepthShader("shaders/shadow_skinned.vs");
        if (!IsShaderValid(instancedDepthShader) || !IsShaderValid(batchDepthShader) || !IsShaderValid(skinnedDepthShader))
        {
            Log::Error("Shadow depth shaders failed to load; shadows disabled");
            return;
        }

        const int size = settings.resolution;
        framebuffer = rlLoadFramebuffer();
        depthTexture = rlLoadTextureDepth(size, size, false);
        rlEnableFramebuffer(framebuffer);
        rlFramebufferAttach(framebuffer, depthTexture, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);

        if (!rlFramebufferComplete(framebuffer))
        {
            // Some drivers insist on a colour attachment even for depth-only passes.
            Log::Warning("Depth-only shadow framebuffer incomplete; adding a colour attachment");
            colorTexture = rlLoadTexture(nullptr, size, size, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE, 1);
            rlFramebufferAttach(framebuffer, colorTexture, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
        }
        valid = rlFramebufferComplete(framebuffer);
        rlDisableFramebuffer();

        if (valid)
        {
            Log::Info("Shadow map: {} x {}, covering {} m ({:.1f} cm per texel)", size, size, settings.coverage,
                      settings.coverage / static_cast<float>(size) * 100.0f);
        }
        else
        {
            Log::Error("Shadow framebuffer could not be completed; shadows disabled");
        }
    }

    ShadowMap::~ShadowMap()
    {
        if (framebuffer != 0)
        {
            rlUnloadFramebuffer(framebuffer); // Also frees the attached depth texture
        }
        if (colorTexture != 0)
        {
            rlUnloadTexture(colorTexture);
        }
        if (IsShaderValid(instancedDepthShader))
        {
            UnloadShader(instancedDepthShader);
        }
        if (IsShaderValid(skinnedDepthShader))
        {
            UnloadShader(skinnedDepthShader);
        }
        if (IsShaderValid(batchDepthShader))
        {
            UnloadShader(batchDepthShader);
        }
    }

    void ShadowMap::Begin(const Camera3D& viewCamera, Vector3 sunDirection)
    {
        // Centre the covered area on the ground a little ahead of the camera,
        // where most visible shadows are.
        Vector3 forward = Vector3Subtract(viewCamera.target, viewCamera.position);
        forward.y = 0.0f;
        forward = Vector3LengthSqr(forward) > 1e-6f ? Vector3Normalize(forward) : Vector3{ 0.0f, 0.0f, -1.0f };
        const Vector3 ahead = Vector3Add(viewCamera.position, Vector3Scale(forward, settings.coverage * settings.forwardShift));
        const float texelWorldSize = settings.coverage / static_cast<float>(settings.resolution);
        coverageCentre = SnapToShadowTexels({ ahead.x, 0.0f, ahead.z }, sunDirection, texelWorldSize);
        LightBasis(sunDirection, lightRight, lightUp);

        Camera3D lightCamera{};
        lightCamera.target = coverageCentre;
        lightCamera.position = Vector3Add(coverageCentre, Vector3Scale(Vector3Normalize(sunDirection), settings.lightDistance));
        lightCamera.up = lightUp;
        lightCamera.fovy = settings.coverage; // Orthographic: width of the view in world units
        lightCamera.projection = CAMERA_ORTHOGRAPHIC;

        RenderTexture2D target{};
        target.id = framebuffer;
        target.texture.width = settings.resolution;
        target.texture.height = settings.resolution;
        target.depth.id = depthTexture;
        target.depth.width = settings.resolution;
        target.depth.height = settings.resolution;

        savedNearPlane = rlGetCullDistanceNear();
        savedFarPlane = rlGetCullDistanceFar();
        rlSetClipPlanes(ShadowNearPlane, 2.0 * settings.lightDistance);

        BeginTextureMode(target);
        ClearBackground(WHITE); // Also clears depth
        BeginMode3D(lightCamera);
        lightViewProjection = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    }

    void ShadowMap::End()
    {
        EndMode3D();
        EndTextureMode();
        rlSetClipPlanes(savedNearPlane, savedFarPlane);
    }

    bool ShadowMap::Covers(Vector3 position, float radius) const
    {
        const Vector3 offset = Vector3Subtract(position, coverageCentre);
        const float limit = settings.coverage * 0.5f + radius;
        return std::fabs(Vector3DotProduct(offset, lightRight)) <= limit &&
               std::fabs(Vector3DotProduct(offset, lightUp)) <= limit;
    }

    float ShadowMap::NormalOffset() const
    {
        return settings.normalOffsetTexels * settings.coverage / static_cast<float>(settings.resolution);
    }

    float ShadowMap::DepthBias() const
    {
        // Orthographic depth is linear between the shadow pass's near and far planes.
        return settings.depthBiasMetres / static_cast<float>(2.0 * settings.lightDistance - ShadowNearPlane);
    }
}
