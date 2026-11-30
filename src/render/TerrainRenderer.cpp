#include "render/TerrainRenderer.h"

#include "core/AssetPaths.h"
#include "core/Log.h"
#include "render/Frustum.h"
#include "render/ShaderLoader.h"
#include "render/ShadowMap.h"
#include "world/RegionGeometry.h"
#include "world/Terrain.h"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

namespace game
{
    namespace
    {
        constexpr int FirstAlbedoUnit = 1; // Units 1-4 (unit 0 is the splatmap, bound by raylib)
        constexpr int FirstNormalUnit = 5; // Units 5-8

        void SetSampler(Shader shader, const char* name, int unit)
        {
            SetShaderValue(shader, GetShaderLocation(shader, name), &unit, SHADER_UNIFORM_SAMPLER2D);
        }

        void PrepareTexture(Texture2D& texture, int anisotropy, bool repeat)
        {
            GenTextureMipmaps(&texture);
            SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
            rlTextureParameters(texture.id, RL_TEXTURE_FILTER_ANISOTROPIC, anisotropy);
            SetTextureWrap(texture, repeat ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
        }

        Mesh ChunkMesh(const Terrain& terrain, int firstColumn, int firstRow, int columns, int rows, Vector3& min, Vector3& max)
        {
            const int perRow = columns + 1;
            const int vertexCount = perRow * (rows + 1);
            Mesh mesh{};
            mesh.vertexCount = vertexCount;
            mesh.triangleCount = columns * rows * 2;
            mesh.vertices = static_cast<float*>(MemAlloc(static_cast<unsigned int>(vertexCount * 3 * sizeof(float))));
            mesh.normals = static_cast<float*>(MemAlloc(static_cast<unsigned int>(vertexCount * 3 * sizeof(float))));
            mesh.texcoords = static_cast<float*>(MemAlloc(static_cast<unsigned int>(vertexCount * 2 * sizeof(float))));
            mesh.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned int>(mesh.triangleCount * 3 * sizeof(unsigned short))));

            min = { INFINITY, INFINITY, INFINITY };
            max = { -INFINITY, -INFINITY, -INFINITY };
            for (int row = 0; row <= rows; ++row)
            {
                for (int column = 0; column <= columns; ++column)
                {
                    const int v = row * perRow + column;
                    const Vector3 p = terrain.SamplePosition(firstColumn + column, firstRow + row);
                    const Vector3 n = terrain.Normal(p.x, p.z);
                    mesh.vertices[v * 3 + 0] = p.x;
                    mesh.vertices[v * 3 + 1] = p.y;
                    mesh.vertices[v * 3 + 2] = p.z;
                    mesh.normals[v * 3 + 0] = n.x;
                    mesh.normals[v * 3 + 1] = n.y;
                    mesh.normals[v * 3 + 2] = n.z;
                    mesh.texcoords[v * 2 + 0] = (p.x + terrain.HalfSize()) / terrain.Size();
                    mesh.texcoords[v * 2 + 1] = (p.z + terrain.HalfSize()) / terrain.Size();
                    min = Vector3Min(min, p);
                    max = Vector3Max(max, p);
                }
            }

            int i = 0;
            for (int row = 0; row < rows; ++row)
            {
                for (int column = 0; column < columns; ++column)
                {
                    // Same split as Terrain::Height(): the diagonal runs from (+X, -Z) to (-X, +Z).
                    const auto topLeft = static_cast<unsigned short>(row * perRow + column);
                    const auto topRight = static_cast<unsigned short>(topLeft + 1);
                    const auto bottomLeft = static_cast<unsigned short>(topLeft + perRow);
                    const auto bottomRight = static_cast<unsigned short>(bottomLeft + 1);
                    mesh.indices[i++] = topLeft;
                    mesh.indices[i++] = bottomLeft;
                    mesh.indices[i++] = topRight;
                    mesh.indices[i++] = topRight;
                    mesh.indices[i++] = bottomLeft;
                    mesh.indices[i++] = bottomRight;
                }
            }
            UploadMesh(&mesh, false);
            return mesh;
        }

        // The water of one wetland: a flat grid at the water level covering
        // only the cells near the wetland where the ground dips below the
        // water (the ground hides the rest). Returns an empty mesh if none do.
        Mesh WaterMesh(const Terrain& terrain, const WetlandDefinition& wetland, Vector3& min, Vector3& max)
        {
            const float reach = wetland.radius * WetlandWaterReach * 1.5f; // The shore wobbles out to about this
            const float step = std::max(terrain.Spacing(), reach * 2.0f / 250.0f); // At most 251 x 251 vertices
            const int perSide = static_cast<int>(std::ceil(reach * 2.0f / step)) + 1;
            const Vector2 origin{ wetland.centre.x - reach, wetland.centre.y - reach };
            auto corner = [&](int column, int row) {
                return Vector2{ origin.x + static_cast<float>(column) * step, origin.y + static_cast<float>(row) * step };
            };

            std::vector<unsigned short> indices;
            for (int row = 0; row + 1 < perSide; ++row)
            {
                for (int column = 0; column + 1 < perSide; ++column)
                {
                    const Vector2 a = corner(column, row);
                    const Vector2 centre{ a.x + step * 0.5f, a.y + step * 0.5f };
                    const float lowest = std::min({ terrain.Height(a.x, a.y), terrain.Height(a.x + step, a.y),
                                                    terrain.Height(a.x, a.y + step), terrain.Height(a.x + step, a.y + step) });
                    if (lowest >= wetland.waterLevel || WetlandDistance(wetland, centre) >= WetlandWaterReach)
                    {
                        continue;
                    }
                    const auto topLeft = static_cast<unsigned short>(row * perSide + column);
                    const auto topRight = static_cast<unsigned short>(topLeft + 1);
                    const auto bottomLeft = static_cast<unsigned short>(topLeft + perSide);
                    const auto bottomRight = static_cast<unsigned short>(bottomLeft + 1);
                    indices.insert(indices.end(), { topLeft, bottomLeft, topRight, topRight, bottomLeft, bottomRight });
                }
            }
            if (indices.empty())
            {
                return Mesh{};
            }

            Mesh mesh{};
            mesh.vertexCount = perSide * perSide;
            mesh.triangleCount = static_cast<int>(indices.size() / 3);
            mesh.vertices = static_cast<float*>(MemAlloc(static_cast<unsigned int>(mesh.vertexCount * 3 * sizeof(float))));
            mesh.normals = static_cast<float*>(MemAlloc(static_cast<unsigned int>(mesh.vertexCount * 3 * sizeof(float))));
            mesh.texcoords = static_cast<float*>(MemAlloc(static_cast<unsigned int>(mesh.vertexCount * 2 * sizeof(float))));
            mesh.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned int>(indices.size() * sizeof(unsigned short))));
            for (int row = 0; row < perSide; ++row)
            {
                for (int column = 0; column < perSide; ++column)
                {
                    const int v = row * perSide + column;
                    const Vector2 p = corner(column, row);
                    mesh.vertices[v * 3 + 0] = p.x;
                    mesh.vertices[v * 3 + 1] = wetland.waterLevel;
                    mesh.vertices[v * 3 + 2] = p.y;
                    mesh.normals[v * 3 + 0] = 0.0f;
                    mesh.normals[v * 3 + 1] = 1.0f;
                    mesh.normals[v * 3 + 2] = 0.0f;
                    mesh.texcoords[v * 2 + 0] = static_cast<float>(column) / static_cast<float>(perSide - 1);
                    mesh.texcoords[v * 2 + 1] = static_cast<float>(row) / static_cast<float>(perSide - 1);
                }
            }
            std::copy(indices.begin(), indices.end(), mesh.indices);
            UploadMesh(&mesh, false);
            min = { origin.x, wetland.waterLevel, origin.y };
            max = { origin.x + reach * 2.0f, wetland.waterLevel, origin.y + reach * 2.0f };
            return mesh;
        }

        // A stretch of a river's surface: a ribbon across its width (a little
        // wider: the banks hide the rest) following the water's height from
        // sample `first` to `last` of its centre line. Texture coordinates
        // are (metres from mid-stream, metres downstream).
        constexpr float FallThrow = 2.6f;       // Metres beyond its foot that a fall lands
        constexpr float FallChurnLength = 7.0f; // Metres downstream over which the white water thins

        // The vertex colour's red is how churned the water is (white water under and below a fall).
        Mesh RiverMesh(const RiverLine& line, const std::vector<RiverFall>& falls, std::size_t first, std::size_t last, Vector3& min,
                       Vector3& max)
        {
            constexpr int Across = 5;       // Vertices from bank to bank
            constexpr float Overlap = 1.2f; // Metres the water reaches under each bank
            const int rows = static_cast<int>(last - first) + 1;
            Mesh mesh{};
            mesh.vertexCount = rows * Across;
            mesh.triangleCount = (rows - 1) * (Across - 1) * 2;
            mesh.vertices = static_cast<float*>(MemAlloc(static_cast<unsigned int>(mesh.vertexCount * 3 * sizeof(float))));
            mesh.normals = static_cast<float*>(MemAlloc(static_cast<unsigned int>(mesh.vertexCount * 3 * sizeof(float))));
            mesh.texcoords = static_cast<float*>(MemAlloc(static_cast<unsigned int>(mesh.vertexCount * 2 * sizeof(float))));
            mesh.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned int>(mesh.triangleCount * 3 * sizeof(unsigned short))));
            mesh.colors = static_cast<unsigned char*>(MemAlloc(static_cast<unsigned int>(mesh.vertexCount * 4)));
            min = { 1e9f, 1e9f, 1e9f };
            max = { -1e9f, -1e9f, -1e9f };
            const float reach = line.halfWidth + Overlap;
            for (int row = 0; row < rows; ++row)
            {
                const std::size_t i = first + static_cast<std::size_t>(row);
                const std::size_t before = i > 0 ? i - 1 : i;
                const std::size_t after = i + 1 < line.points.size() ? i + 1 : i;
                Vector2 flow{ line.points[after].x - line.points[before].x, line.points[after].y - line.points[before].y };
                const float run = std::max(std::sqrt(flow.x * flow.x + flow.y * flow.y), 1e-4f);
                flow = { flow.x / run, flow.y / run };
                const Vector2 side{ -flow.y, flow.x };
                // The surface leans with the water's fall.
                const float fall = (line.levels[after] - line.levels[before]) / run;
                const float length = std::sqrt(1.0f + fall * fall);
                const Vector3 normal{ -flow.x * fall / length, 1.0f / length, -flow.y * fall / length };
                // White water where a fall lands, thinning out downstream, and a little as it quickens to the lip.
                float churn = 0.0f;
                for (const RiverFall& drop : falls)
                {
                    if (i >= drop.foot)
                    {
                        churn = std::max(churn, std::exp(-(line.along[i] - line.along[drop.foot]) / FallChurnLength));
                    }
                    else if (i <= drop.lip)
                    {
                        churn = std::max(churn, 0.35f * std::exp(-(line.along[drop.lip] - line.along[i]) / 2.5f));
                    }
                }
                for (int column = 0; column < Across; ++column)
                {
                    const float across = (static_cast<float>(column) / static_cast<float>(Across - 1) * 2.0f - 1.0f) * reach;
                    const int v = row * Across + column;
                    const Vector3 position{ line.points[i].x + side.x * across, line.levels[i], line.points[i].y + side.y * across };
                    mesh.vertices[v * 3 + 0] = position.x;
                    mesh.vertices[v * 3 + 1] = position.y;
                    mesh.vertices[v * 3 + 2] = position.z;
                    mesh.normals[v * 3 + 0] = normal.x;
                    mesh.normals[v * 3 + 1] = normal.y;
                    mesh.normals[v * 3 + 2] = normal.z;
                    mesh.texcoords[v * 2 + 0] = across;
                    mesh.texcoords[v * 2 + 1] = line.along[i];
                    mesh.colors[v * 4 + 0] = static_cast<unsigned char>(std::clamp(churn, 0.0f, 1.0f) * 255.0f);
                    mesh.colors[v * 4 + 1] = 0;
                    mesh.colors[v * 4 + 2] = 0;
                    mesh.colors[v * 4 + 3] = 255;
                    min = { std::min(min.x, position.x), std::min(min.y, position.y), std::min(min.z, position.z) };
                    max = { std::max(max.x, position.x), std::max(max.y, position.y), std::max(max.z, position.z) };
                }
            }
            int index = 0;
            for (int row = 0; row + 1 < rows; ++row)
            {
                // Nothing down the drop itself: the falling sheet is its own mesh.
                const std::size_t i = first + static_cast<std::size_t>(row);
                const bool inFall = std::any_of(falls.begin(), falls.end(), [&](const RiverFall& drop) { return i >= drop.lip && i < drop.foot; });
                for (int column = 0; column + 1 < Across && !inFall; ++column)
                {
                    const auto a = static_cast<unsigned short>(row * Across + column);
                    const auto b = static_cast<unsigned short>(a + 1);
                    const auto c = static_cast<unsigned short>(a + Across);
                    const auto d = static_cast<unsigned short>(c + 1);
                    for (const unsigned short corner : { a, b, c, b, d, c })
                    {
                        mesh.indices[index++] = corner;
                    }
                }
            }
            mesh.triangleCount = index / 3;
            UploadMesh(&mesh, false);
            return mesh;
        }

        // A waterfall: the sheet of water thrown clear of the lip, falling in
        // an arc to the pool below (it lands FallThrow metres beyond the
        // foot, so it stands off the rock behind it). Texture coordinates go
        // on from the river's: (metres from the middle, metres down the arc).
        Mesh FallMesh(const RiverLine& line, const RiverFall& drop, Vector3& min, Vector3& max)
        {
            constexpr int Across = 9;
            constexpr int Rows = 18;
            Mesh mesh{};
            mesh.vertexCount = Rows * Across;
            mesh.triangleCount = (Rows - 1) * (Across - 1) * 2;
            mesh.vertices = static_cast<float*>(MemAlloc(static_cast<unsigned int>(mesh.vertexCount * 3 * sizeof(float))));
            mesh.normals = static_cast<float*>(MemAlloc(static_cast<unsigned int>(mesh.vertexCount * 3 * sizeof(float))));
            mesh.texcoords = static_cast<float*>(MemAlloc(static_cast<unsigned int>(mesh.vertexCount * 2 * sizeof(float))));
            mesh.colors = static_cast<unsigned char*>(MemAlloc(static_cast<unsigned int>(mesh.vertexCount * 4)));
            mesh.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned int>(mesh.triangleCount * 3 * sizeof(unsigned short))));
            min = { 1e9f, 1e9f, 1e9f };
            max = { -1e9f, -1e9f, -1e9f };
            const Vector2 lip = line.points[drop.lip];
            const Vector2 foot = line.points[drop.foot];
            Vector2 flow{ foot.x - lip.x, foot.y - lip.y };
            const float run = std::max(std::sqrt(flow.x * flow.x + flow.y * flow.y), 1e-4f);
            flow = { flow.x / run, flow.y / run };
            const Vector2 side{ -flow.y, flow.x };
            const float throwDistance = run + FallThrow;
            const float top = line.levels[drop.lip];
            const float height = top - line.levels[drop.foot] + 0.25f; // Into the pool a little
            float arc = line.along[drop.lip];
            Vector2 previous{ 0.0f, 0.0f };
            for (int row = 0; row < Rows; ++row)
            {
                // Thrown level off the lip and falling ever faster: a parabola.
                const float s = static_cast<float>(row) / static_cast<float>(Rows - 1);
                const Vector2 at{ throwDistance * s, height * s * s };
                arc += std::sqrt((at.x - previous.x) * (at.x - previous.x) + (at.y - previous.y) * (at.y - previous.y));
                previous = at;
                const float steepness = 2.0f * height * s;
                const float length = std::sqrt(throwDistance * throwDistance + steepness * steepness);
                const Vector3 normal{ flow.x * steepness / length, throwDistance / length, flow.y * steepness / length };
                const float halfWidth = line.halfWidth * (1.0f - 0.1f * s);
                for (int column = 0; column < Across; ++column)
                {
                    const float across = (static_cast<float>(column) / static_cast<float>(Across - 1) * 2.0f - 1.0f) * halfWidth;
                    const int v = row * Across + column;
                    const Vector3 position{ lip.x + flow.x * at.x + side.x * across, top - at.y, lip.y + flow.y * at.x + side.y * across };
                    mesh.vertices[v * 3 + 0] = position.x;
                    mesh.vertices[v * 3 + 1] = position.y;
                    mesh.vertices[v * 3 + 2] = position.z;
                    mesh.normals[v * 3 + 0] = normal.x;
                    mesh.normals[v * 3 + 1] = normal.y;
                    mesh.normals[v * 3 + 2] = normal.z;
                    mesh.texcoords[v * 2 + 0] = across * line.halfWidth / halfWidth; // The edge stays the edge as it narrows
                    mesh.texcoords[v * 2 + 1] = arc;
                    mesh.colors[v * 4 + 0] = static_cast<unsigned char>(s * 255.0f);
                    mesh.colors[v * 4 + 1] = 255; // A falling sheet: its edges are ragged, not hidden under a bank
                    mesh.colors[v * 4 + 2] = 0;
                    mesh.colors[v * 4 + 3] = 255;
                    min = { std::min(min.x, position.x), std::min(min.y, position.y), std::min(min.z, position.z) };
                    max = { std::max(max.x, position.x), std::max(max.y, position.y), std::max(max.z, position.z) };
                }
            }
            int index = 0;
            for (int row = 0; row + 1 < Rows; ++row)
            {
                for (int column = 0; column + 1 < Across; ++column)
                {
                    const auto a = static_cast<unsigned short>(row * Across + column);
                    const auto b = static_cast<unsigned short>(a + 1);
                    const auto c = static_cast<unsigned short>(a + Across);
                    const auto d = static_cast<unsigned short>(c + 1);
                    for (const unsigned short corner : { a, b, c, b, d, c })
                    {
                        mesh.indices[index++] = corner;
                    }
                }
            }
            UploadMesh(&mesh, false);
            return mesh;
        }

        // The terrain binds most of its textures by hand, as it needs more
        // than raylib's material slots; raylib only binds the splatmap (as the
        // albedo map, to unit 0). Note that DrawMesh() binds every map with a
        // texture, whether or not the shader uses it.
        void DisableMaterialMaps(Shader& shader)
        {
            for (int map = SHADER_LOC_MAP_ALBEDO; map <= SHADER_LOC_MAP_BRDF; ++map)
            {
                shader.locs[map] = -1;
            }
        }
    }

    TerrainRenderer::TerrainRenderer(TerrainRenderSettings settings)
        : settings(settings)
    {
        terrainShader = LoadShaderWithIncludes("terrain.vs", "terrain.fs");
        waterShader = LoadShaderWithIncludes("terrain.vs", "water.fs");
        if (!IsShaderValid(terrainShader) || !IsShaderValid(waterShader))
        {
            Log::Error("Terrain shaders failed to load; terrain will not be drawn");
            return;
        }
        riverShader = LoadShaderWithIncludes("river.vs", "river.fs");
        if (IsShaderValid(riverShader))
        {
            DisableMaterialMaps(riverShader);
            riverLighting = LightingUniforms(riverShader);
            riverTimeLoc = GetShaderLocation(riverShader, "time");
            riverHalfWidthLoc = GetShaderLocation(riverShader, "halfWidth");
            const Vector3 riverLinear = ToLinear(settings.waterColor);
            SetShaderValue(riverShader, GetShaderLocation(riverShader, "waterColor"), &riverLinear, SHADER_UNIFORM_VEC3);
            riverMaterial = LoadMaterialDefault();
            riverMaterial.shader = riverShader;
        }
        else
        {
            Log::Error("River shader failed to load; rivers will have no water");
        }

        DisableMaterialMaps(terrainShader);
        DisableMaterialMaps(waterShader);
        terrainShader.locs[SHADER_LOC_MAP_ALBEDO] = GetShaderLocation(terrainShader, "splatMap");
        terrainLighting = LightingUniforms(terrainShader);
        waterLighting = LightingUniforms(waterShader);
        waterTimeLoc = GetShaderLocation(waterShader, "time");

        const char* albedoNames[4]{ "layer0Albedo", "layer1Albedo", "layer2Albedo", "layer3Albedo" };
        const char* normalNames[4]{ "layer0Normal", "layer1Normal", "layer2Normal", "layer3Normal" };
        for (int layer = 0; layer < 4; ++layer)
        {
            SetSampler(terrainShader, albedoNames[layer], FirstAlbedoUnit + layer);
            SetSampler(terrainShader, normalNames[layer], FirstNormalUnit + layer);
        }
        const Vector3 waterLinear = ToLinear(settings.waterColor);
        SetShaderValue(waterShader, GetShaderLocation(waterShader, "waterColor"), &waterLinear, SHADER_UNIFORM_VEC3);

        terrainMaterial = LoadMaterialDefault();
        terrainMaterial.shader = terrainShader;
        waterMaterial = LoadMaterialDefault();
        waterMaterial.shader = waterShader;
        depthMaterial = LoadMaterialDefault();
    }

    TerrainRenderer::~TerrainRenderer()
    {
        Unload();
        // The materials' shaders are unloaded separately; free only their map arrays.
        for (Material* material : { &terrainMaterial, &waterMaterial, &depthMaterial })
        {
            RL_FREE(material->maps);
            material->maps = nullptr;
        }
        if (IsShaderValid(terrainShader))
        {
            UnloadShader(terrainShader);
        }
        if (IsShaderValid(waterShader))
        {
            UnloadShader(waterShader);
        }
        if (IsShaderValid(riverShader))
        {
            RL_FREE(riverMaterial.maps);
            riverMaterial.maps = nullptr;
            UnloadShader(riverShader);
        }
    }

    void TerrainRenderer::Unload()
    {
        for (Chunk& chunk : chunks)
        {
            UnloadMesh(chunk.mesh);
        }
        chunks.clear();
        for (RiverSurface& surface : rivers)
        {
            UnloadMesh(surface.mesh);
        }
        rivers.clear();
        for (WaterSurface& surface : water)
        {
            UnloadMesh(surface.mesh);
        }
        water.clear();
        for (Texture2D* texture : { &splatTexture, &albedoTextures[0], &albedoTextures[1], &albedoTextures[2], &albedoTextures[3],
                                    &normalTextures[0], &normalTextures[1], &normalTextures[2], &normalTextures[3] })
        {
            if (texture->id != 0)
            {
                UnloadTexture(*texture);
                *texture = {};
            }
        }
    }

    Texture2D TerrainRenderer::PackLayerTexture(const TerrainMaterialDefinition& material, bool normalTexture)
    {
        // Albedo + roughness, or normal + ambient occlusion, in one RGBA texture,
        // so four layers need eight textures rather than sixteen.
        const std::string first = Assets::Path(normalTexture ? material.normal : material.color).string();
        const std::string second = Assets::Path(normalTexture ? material.occlusion : material.roughness).string();
        Image base = LoadImage(first.c_str());
        Image extra = LoadImage(second.c_str());
        if (!IsImageValid(base) || !IsImageValid(extra))
        {
            Log::Error("Terrain material '{}': could not load '{}' or '{}'", material.name, first, second);
            UnloadImage(base);
            UnloadImage(extra);
            return Texture2D{};
        }
        ImageFormat(&base, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        ImageFormat(&extra, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
        if (extra.width != base.width || extra.height != base.height)
        {
            ImageResize(&extra, base.width, base.height);
        }

        auto* pixels = static_cast<unsigned char*>(base.data);
        const auto* values = static_cast<const unsigned char*>(extra.data);
        const int count = base.width * base.height;
        for (int i = 0; i < count; ++i)
        {
            pixels[i * 4 + (normalTexture ? 2 : 3)] = values[i]; // AO into blue (the normal's Z is rebuilt), roughness into alpha
        }

        Texture2D texture = LoadTextureFromImage(base);
        UnloadImage(base);
        UnloadImage(extra);
        PrepareTexture(texture, settings.anisotropicFiltering, true);
        return texture;
    }

    bool TerrainRenderer::Build(const Terrain& terrain, const std::array<const TerrainMaterialDefinition*, 4>& layers,
                                const std::vector<WetlandDefinition>& wetlands, const std::vector<RiverDefinition>& riverDefinitions)
    {
        if (!IsShaderValid(terrainShader) || terrain.IsEmpty())
        {
            return false;
        }
        const auto start = std::chrono::steady_clock::now();
        Unload();

        // Chunk meshes
        const int cells = terrain.SamplesPerSide() - 1;
        const int chunkCells = std::clamp(settings.chunkCells, 1, 254); // 255 x 255 vertices is the 16-bit index limit
        for (int row = 0; row < cells; row += chunkCells)
        {
            for (int column = 0; column < cells; column += chunkCells)
            {
                Chunk chunk;
                chunk.mesh = ChunkMesh(terrain, column, row, std::min(chunkCells, cells - column), std::min(chunkCells, cells - row),
                                       chunk.min, chunk.max);
                chunks.push_back(chunk);
            }
        }

        // Material: splatmap + four packed layers
        std::vector<unsigned char> splatBytes;
        if (terrain.HasSplat())
        {
            for (const auto& pixel : terrain.SplatPixels())
            {
                splatBytes.insert(splatBytes.end(), pixel.begin(), pixel.end());
            }
        }
        else
        {
            splatBytes.assign(3, 0); // One black pixel: all layer 0
        }
        const Image splatImage{ splatBytes.data(), terrain.HasSplat() ? terrain.SplatWidth() : 1,
                                terrain.HasSplat() ? terrain.SplatHeight() : 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8 };
        splatTexture = LoadTextureFromImage(splatImage);
        PrepareTexture(splatTexture, 1, false);
        terrainMaterial.maps[MATERIAL_MAP_ALBEDO].texture = splatTexture; // Bound by DrawMesh() to unit 0

        float tiling[4]{ 0.25f, 0.25f, 0.25f, 0.25f };
        for (int layer = 0; layer < 4; ++layer)
        {
            const TerrainMaterialDefinition* material = layers[static_cast<std::size_t>(layer)];
            if (material == nullptr)
            {
                Log::Error("Terrain layer {} has no material", layer);
                return false;
            }
            albedoTextures[static_cast<std::size_t>(layer)] = PackLayerTexture(*material, false);
            normalTextures[static_cast<std::size_t>(layer)] = PackLayerTexture(*material, true);
            tiling[layer] = 1.0f / std::max(material->tileSize, 0.01f);
        }
        SetShaderValue(terrainShader, GetShaderLocation(terrainShader, "layerTiling"), tiling, SHADER_UNIFORM_VEC4);
        const Vector2 origin{ -terrain.HalfSize(), -terrain.HalfSize() };
        const float size = terrain.Size();
        SetShaderValue(terrainShader, GetShaderLocation(terrainShader, "terrainOrigin"), &origin, SHADER_UNIFORM_VEC2);
        SetShaderValue(terrainShader, GetShaderLocation(terrainShader, "terrainSize"), &size, SHADER_UNIFORM_FLOAT);

        // Rivers, in pieces short enough to leave out when they are not in view.
        if (IsShaderValid(riverShader))
        {
            constexpr std::size_t PieceSamples = 48;
            for (const RiverDefinition& definition : riverDefinitions)
            {
                const RiverLine line = RiverCentreLine(definition);
                const std::vector<RiverFall> falls = RiverFalls(line);
                for (std::size_t first = 0; first + 1 < line.points.size(); first += PieceSamples)
                {
                    RiverSurface surface;
                    surface.halfWidth = line.halfWidth;
                    surface.mesh = RiverMesh(line, falls, first, std::min(first + PieceSamples, line.points.size() - 1), surface.min, surface.max);
                    rivers.push_back(surface);
                }
                for (const RiverFall& drop : falls)
                {
                    RiverSurface surface;
                    surface.halfWidth = line.halfWidth;
                    surface.mesh = FallMesh(line, drop, surface.min, surface.max);
                    rivers.push_back(surface);
                }
            }
        }

        // Water: only where the ground dips below each wetland's water level.
        for (const WetlandDefinition& wetland : wetlands)
        {
            WaterSurface surface;
            surface.mesh = WaterMesh(terrain, wetland, surface.min, surface.max);
            if (surface.mesh.vertexCount > 0)
            {
                water.push_back(surface);
            }
        }

        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        Log::Info("Terrain: {} chunks of {} x {} cells, {} water surfaces ({:.2f} s)", chunks.size(), chunkCells, chunkCells,
                  water.size(), seconds);
        return true;
    }

    void TerrainRenderer::SetFrame(const Lighting& lighting, Vector3 cameraPosition, const ShadowMap* shadows, float time) const
    {
        terrainLighting.Set(lighting, cameraPosition, shadows);
        waterLighting.Set(lighting, cameraPosition, shadows);
        SetShaderValue(waterShader, waterTimeLoc, &time, SHADER_UNIFORM_FLOAT);
        if (IsShaderValid(riverShader))
        {
            riverLighting.Set(lighting, cameraPosition, shadows);
            SetShaderValue(riverShader, riverTimeLoc, &time, SHADER_UNIFORM_FLOAT);
        }
    }

    void TerrainRenderer::BindTextures() const
    {
        for (int layer = 0; layer < 4; ++layer)
        {
            rlActiveTextureSlot(FirstAlbedoUnit + layer);
            rlEnableTexture(albedoTextures[static_cast<std::size_t>(layer)].id);
            rlActiveTextureSlot(FirstNormalUnit + layer);
            rlEnableTexture(normalTextures[static_cast<std::size_t>(layer)].id);
        }
        rlActiveTextureSlot(0);
    }

    void TerrainRenderer::UnbindTextures() const
    {
        for (int unit = FirstAlbedoUnit; unit < FirstNormalUnit + 4; ++unit)
        {
            rlActiveTextureSlot(unit);
            rlDisableTexture();
        }
        rlActiveTextureSlot(0);
    }

    TerrainRenderStats TerrainRenderer::Draw(const Frustum& frustum, float viewDistance, Vector3 cameraPosition)
    {
        TerrainRenderStats stats;
        stats.chunkCount = static_cast<int>(chunks.size());
        if (chunks.empty())
        {
            return stats;
        }

        BindTextures();
        for (const Chunk& chunk : chunks)
        {
            // Skip chunks out of view or entirely beyond the view distance.
            const Vector3 nearest = Vector3Clamp(cameraPosition, chunk.min, chunk.max);
            if (!frustum.ContainsBox(chunk.min, chunk.max) || Vector3Distance(nearest, cameraPosition) > viewDistance)
            {
                continue;
            }
            DrawMesh(chunk.mesh, terrainMaterial, MatrixIdentity());
            ++stats.chunksDrawn;
            stats.triangles += chunk.mesh.triangleCount;
        }
        UnbindTextures();
        return stats;
    }

    void TerrainRenderer::DrawShadowCasters(const ShadowMap& shadows, Shader depthShader)
    {
        // Only the faces turned away from the sun go into the shadow map. They
        // are dark anyway, so lit slopes never shadow themselves (no striped
        // "acne"), while hills still shade what lies behind them.
        depthMaterial.shader = depthShader;
        rlSetCullFace(RL_CULL_FACE_FRONT);
        for (const Chunk& chunk : chunks)
        {
            const Vector3 centre = Vector3Scale(Vector3Add(chunk.min, chunk.max), 0.5f);
            const float radius = Vector3Distance(chunk.min, chunk.max) * 0.5f;
            if (shadows.Covers(centre, radius))
            {
                DrawMesh(chunk.mesh, depthMaterial, MatrixIdentity());
            }
        }
        rlDrawRenderBatchActive();
        rlSetCullFace(RL_CULL_FACE_BACK);
    }

    void TerrainRenderer::DrawWater(const Frustum& frustum)
    {
        if (water.empty() && rivers.empty())
        {
            return;
        }
        rlDisableDepthMask(); // See-through: must not hide what is behind it
        BeginBlendMode(BLEND_ALPHA);
        rlDisableBackfaceCulling(); // A fall is seen from either side
        for (const RiverSurface& surface : rivers)
        {
            if (frustum.ContainsBox(surface.min, surface.max))
            {
                SetShaderValue(riverShader, riverHalfWidthLoc, &surface.halfWidth, SHADER_UNIFORM_FLOAT);
                DrawMesh(surface.mesh, riverMaterial, MatrixIdentity());
            }
        }
        rlEnableBackfaceCulling();
        for (const WaterSurface& surface : water)
        {
            if (frustum.ContainsBox(surface.min, surface.max))
            {
                DrawMesh(surface.mesh, waterMaterial, MatrixIdentity());
            }
        }
        EndBlendMode();
        rlEnableDepthMask();
    }
}
