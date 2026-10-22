#pragma once

#include "data/RegionData.h"
#include "data/RenderTuning.h"
#include "render/LightingUniforms.h"

#include <raylib.h>

#include <array>
#include <cstdint>
#include <vector>

namespace game
{
    class Frustum;
    class ShadowMap;
    class Terrain;

    struct TerrainRenderStats
    {
        int chunksDrawn = 0;
        int chunkCount = 0;
        std::int64_t triangles = 0;
    };

    // Draws heightmap terrain as square chunks (each one mesh, so only the
    // chunks in view are drawn) with a material blending four tiling ground
    // layers by the splatmap, plus the standing water of wetlands.
    // Owns GPU resources: create after the window opens, destroy before it closes.
    class TerrainRenderer
    {
    public:
        explicit TerrainRenderer(TerrainRenderSettings settings = {});
        ~TerrainRenderer();
        TerrainRenderer(const TerrainRenderer&) = delete;
        TerrainRenderer& operator=(const TerrainRenderer&) = delete;

        // Builds the chunk meshes and material. Replaces anything built before.
        bool Build(const Terrain& terrain, const std::array<const TerrainMaterialDefinition*, 4>& layers,
                   const std::vector<WetlandDefinition>& wetlands);
        bool IsReady() const { return !chunks.empty(); }

        void SetFrame(const Lighting& lighting, Vector3 cameraPosition, const ShadowMap* shadows, float time) const;
        TerrainRenderStats Draw(const Frustum& frustum, float viewDistance, Vector3 cameraPosition);
        // Terrain casts shadows too (hills shade valleys); call between ShadowMap Begin/End.
        void DrawShadowCasters(const ShadowMap& shadows, Shader depthShader);
        // Water is see-through, so draw it after everything solid.
        void DrawWater(const Frustum& frustum);

    private:
        struct Chunk
        {
            Mesh mesh{};
            Vector3 min{};
            Vector3 max{};
        };

        struct WaterSurface
        {
            Mesh mesh{};
            Vector3 min{};
            Vector3 max{};
        };

        void Unload();
        void BindTextures() const;
        void UnbindTextures() const;
        Texture2D PackLayerTexture(const TerrainMaterialDefinition& material, bool normalTexture);

        TerrainRenderSettings settings;
        Shader terrainShader{};
        Shader waterShader{};
        LightingUniforms terrainLighting;
        LightingUniforms waterLighting;
        int waterTimeLoc = -1;
        Material terrainMaterial{};
        Material waterMaterial{};
        Material depthMaterial{};

        std::vector<Chunk> chunks;
        std::vector<WaterSurface> water;
        Texture2D splatTexture{};
        std::array<Texture2D, 4> albedoTextures{};
        std::array<Texture2D, 4> normalTextures{};
    };
}
