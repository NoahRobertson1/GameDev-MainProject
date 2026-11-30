#pragma once

#include "data/RegionData.h"
#include "data/RenderTuning.h"
#include "render/LightingUniforms.h"

#include "world/RegionGeometry.h"

#include <raylib.h>

#include <array>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace game
{
    class Frustum;
    class ShadowMap;
    class Terrain;

    // Says whether something solid stands at (x, z), so no grass grows there
    // (under a house floor, a rock or a log, around a tree trunk).
    using GrassBlocker = std::function<bool(float x, float z)>;

    // Grass over the terrain texture, near the camera only: tufts of curved
    // blades of a few kinds (short, tall, dry, flowering), placed in square
    // cells as the camera moves and swaying in the wind. How much grows, and
    // which kinds, depends on the terrain layer underneath. Purely visual:
    // grass is not part of the World.
    // Owns GPU resources: create after the window opens, destroy before it closes.
    class GrassRenderer
    {
    public:
        explicit GrassRenderer(GrassSettings settings = {});
        ~GrassRenderer();
        GrassRenderer(const GrassRenderer&) = delete;
        GrassRenderer& operator=(const GrassRenderer&) = delete;

        // `terrain` must outlive the renderer's use of it.
        void SetRegion(const Terrain& terrain, const std::array<GrassLayer, 4>& layers,
                       const std::vector<WetlandDefinition>& wetlands, const std::vector<RoadDefinition>& roads,
                       const std::vector<RiverDefinition>& rivers = {});
        void SetBlocker(GrassBlocker newBlocker) { blocker = std::move(newBlocker); }

        void SetFrame(const Lighting& lighting, Vector3 cameraPosition, const ShadowMap* shadows) const;
        // Makes missing cells near the camera, forgets far ones and draws the
        // visible tufts. Returns how many tufts were drawn.
        int Draw(const Frustum& frustum, Vector3 cameraPosition, std::int64_t& triangles);

    private:
        struct Cell
        {
            std::array<std::vector<Matrix>, 4> tufts; // Per kind
            Vector3 min{};
            Vector3 max{};
        };

        static std::int64_t CellKey(int column, int row);
        Cell MakeCell(int column, int row) const;
        void UpdateCells(Vector3 cameraPosition);

        GrassSettings settings;
        Shader shader{};
        LightingUniforms lighting;
        int timeLoc = -1;
        Material material{};
        std::array<Mesh, 4> meshes{};
        std::array<int, 4> meshTriangles{};

        const Terrain* terrain = nullptr;
        std::array<GrassLayer, 4> layers{};
        RegionWaters waters;
        struct RoadPiece
        {
            Vector2 a;
            Vector2 b;
            float halfWidth;
        };
        std::vector<RoadPiece> roadPieces; // Short straight pieces of every road's centre line
        GrassBlocker blocker;

        std::unordered_map<std::int64_t, Cell> cells;
        std::array<std::vector<Matrix>, 4> visible; // Scratch: this frame's tufts per kind
    };
}
