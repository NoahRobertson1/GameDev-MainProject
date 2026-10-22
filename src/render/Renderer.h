#pragma once

#include "data/RegionData.h"
#include "render/GrassRenderer.h"
#include "render/Impostors.h"
#include "render/LitShader.h"
#include "render/Lod.h"
#include "render/ModelLibrary.h"
#include "render/ShadowMap.h"
#include "render/TerrainRenderer.h"
#include "world/Components.h"

#include <raylib.h>

#include <array>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace game
{
    class Frustum;
    class Terrain;
    class World;

    struct RenderStats
    {
        int modelInstances = 0;               // Drawn (in view and in range)
        int culledInstances = 0;              // Skipped: out of view or too far away
        std::array<int, 3> instancesPerLod{}; // Meshes at detail level 0, 1, 2+
        int impostors = 0;                    // Drawn as flat cards
        std::int64_t triangles = 0;           // Model and terrain triangles in the main pass
        int drawCalls = 0;                    // Instanced model draw calls in the main pass
        int terrainChunks = 0;
        int terrainChunkCount = 0;
        int grassTufts = 0;

        bool shadows = false;
        int shadowCasters = 0;
        std::int64_t shadowTriangles = 0;
        int shadowDrawCalls = 0;
    };

    // Draws the world from a camera. Reads world state only; gameplay
    // decisions never happen here.
    //
    // Only what the camera can see, within the view distance, is drawn
    // (frustum culling); distant copies of a model switch to lower detail
    // levels and finally to impostor cards.
    //
    // Owns GPU resources (shaders, shadow map, models, textures): create after
    // the window opens and destroy before it closes.
    class Renderer
    {
    public:
        Renderer();

        // Loads every model in the catalogue (baking impostors where asked
        // for) and builds the region's terrain. Returns false if the terrain
        // could not be built; models that fail to load are logged and skipped.
        bool LoadRegion(const AssetCatalogue& catalogue, const RegionDefinition& region, const Terrain& terrain);

        // Renders the shadow map, clears the frame and draws the terrain,
        // models, placeholder shapes and water. Call between BeginDrawing()
        // and EndDrawing(). `time` (seconds) animates the water.
        RenderStats Render(const World& world, const Camera3D& camera, float time);

        // Lets the grass keep clear of solid things (call after loading the region).
        void SetGrassBlocker(GrassBlocker blocker) { grass.SetBlocker(std::move(blocker)); }

        void CycleLodMode();
        LodMode GetLodMode() const { return lodMode; }

        void ToggleShadows();
        bool ShadowsEnabled() const { return shadowsEnabled; }

        Lighting lighting;
        ViewSettings view;

    private:
        struct ModelBatch
        {
            std::vector<std::vector<Matrix>> byLod; // Main pass: transforms per level of detail
            std::vector<Matrix> impostors;          // Main pass: drawn as cards
            // Copies near enough to throw a shadow into the shadow map's area
            std::vector<Vector3> casterPositions;
            std::vector<float> casterRadii;
            std::vector<float> casterDistances;
            std::vector<Matrix> casterTransforms;
            std::vector<Matrix> shadowMeshes;       // Scratch for the shadow pass
            std::vector<Matrix> shadowCards;
        };

        void CollectInstances(const World& world, const Frustum& frustum, Vector3 cameraPosition, bool shadows, RenderStats& stats);
        void DrawShadowPass(const World& world, const Camera3D& camera, RenderStats& stats);
        void DrawModels(RenderStats& stats);
        void DrawShapes(const World& world) const;
        static void DrawShape(const ShapeRenderable& renderable);

        // Declaration order matters: shaders and the shadow map must exist
        // before the model library, and are destroyed after it.
        LitShader modelShader{ LitShader::Variant::InstancedModels };
        LitShader shapeShader{ LitShader::Variant::Batch };
        ShadowMap shadowMap;
        Impostors impostors;
        TerrainRenderer terrain;
        GrassRenderer grass;
        ModelLibrary models;

        std::unordered_map<ModelId, float> impostorDistances;
        std::unordered_map<ModelId, float> drawDistances; // Only models with their own, shorter limit

        LodMode lodMode = LodMode::Auto;
        bool shadowsEnabled = true;

        // Per-frame scratch space, kept between frames to avoid reallocating.
        std::unordered_map<ModelId, ModelBatch> batches;
        std::unordered_set<ModelId> reportedMissing;
    };
}
