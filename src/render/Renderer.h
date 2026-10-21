#pragma once

#include "render/LitShader.h"
#include "render/Lod.h"
#include "render/ModelLibrary.h"
#include "render/ShadowMap.h"
#include "world/Components.h"
#include "world/WorldQuery.h"

#include <raylib.h>

#include <array>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace game
{
    class World;

    struct RenderStats
    {
        int modelInstances = 0;
        std::array<int, 3> instancesPerLod{}; // LOD 0, 1, 2+
        std::int64_t triangles = 0;           // Model triangles submitted to the main pass
        int drawCalls = 0;                    // Instanced draw calls in the main pass

        bool shadows = false;
        int shadowCasters = 0;
        std::int64_t shadowTriangles = 0;
        int shadowDrawCalls = 0;
    };

    // Draws the world from a camera. Reads world state only; gameplay
    // decisions never happen here.
    //
    // Owns GPU resources (shaders, shadow map, models, textures): create after
    // the window opens and destroy before it closes.
    class Renderer
    {
    public:
        // `groundHeight` shapes the ground mesh (flat when empty); pass the same
        // function the collision world uses.
        explicit Renderer(GroundHeightFunction groundHeight = {});

        // Renders the shadow map, clears the frame and draws all models and
        // placeholder shapes. Call between BeginDrawing() and EndDrawing().
        RenderStats Render(const World& world, const Camera3D& camera);

        void CycleLodMode();
        LodMode GetLodMode() const { return lodMode; }

        void ToggleShadows();
        bool ShadowsEnabled() const { return shadowsEnabled; }

        Lighting lighting;

    private:
        struct ModelBatch
        {
            std::vector<std::vector<Matrix>> byLod; // Main pass: transforms per level of detail
            std::vector<Vector3> positions;         // All instances, for shadow-caster selection
            std::vector<float> scales;
            std::vector<Matrix> transforms;
            std::vector<Matrix> shadowCasters;      // Scratch for the shadow pass
        };

        void LoadAssets(const GroundHeightFunction& groundHeight);
        void CollectInstances(const World& world, Vector3 cameraPosition, RenderStats& stats);
        void DrawShadowPass(const World& world, const Camera3D& camera, RenderStats& stats);
        void DrawModels(RenderStats& stats);
        void DrawShapes(const World& world) const;
        static void DrawShape(const ShapeRenderable& renderable);

        // Declaration order matters: shaders and the shadow map must exist
        // before the model library, and are destroyed after it.
        LitShader modelShader{ LitShader::Variant::InstancedModels };
        LitShader shapeShader{ LitShader::Variant::Batch };
        ShadowMap shadowMap;
        ModelLibrary models;

        LodMode lodMode = LodMode::Auto;
        bool shadowsEnabled = true;

        // Per-frame scratch space, kept between frames to avoid reallocating.
        std::unordered_map<ModelId, ModelBatch> batches;
        std::unordered_set<ModelId> reportedMissing;
    };
}
