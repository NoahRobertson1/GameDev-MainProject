#include "render/GrassRenderer.h"

#include "core/Log.h"
#include "render/Frustum.h"
#include "render/ShaderLoader.h"
#include "world/RegionGeometry.h"
#include "world/Terrain.h"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace game
{
    namespace
    {
        constexpr float TwoPi = 2.0f * std::numbers::pi_v<float>;

        class Random
        {
        public:
            explicit Random(std::uint32_t seed) : engine(seed) {}
            float Uniform() { return static_cast<float>(engine() >> 8) * (1.0f / 16777216.0f); } // [0, 1)
            float Range(float low, float high) { return low + (high - low) * Uniform(); }

        private:
            std::mt19937 engine;
        };

        Color Lerp(Color a, Color b, float t, float brightness)
        {
            auto channel = [&](unsigned char x, unsigned char y) {
                return static_cast<unsigned char>(std::clamp(std::lerp(static_cast<float>(x), static_cast<float>(y), t) * brightness, 0.0f, 255.0f));
            };
            return { channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), static_cast<unsigned char>(std::lround(t * 255.0f)) };
        }

        // Collects vertices and triangles for one tuft mesh.
        struct MeshBuilder
        {
            std::vector<float> positions;
            std::vector<float> normals;
            std::vector<unsigned char> colors;
            std::vector<unsigned short> indices;

            unsigned short Add(Vector3 position, Vector3 normal, Color color)
            {
                const auto index = static_cast<unsigned short>(positions.size() / 3);
                positions.insert(positions.end(), { position.x, position.y, position.z });
                normals.insert(normals.end(), { normal.x, normal.y, normal.z });
                colors.insert(colors.end(), { color.r, color.g, color.b, color.a });
                return index;
            }

            Mesh Upload()
            {
                Mesh mesh{};
                mesh.vertexCount = static_cast<int>(positions.size() / 3);
                mesh.triangleCount = static_cast<int>(indices.size() / 3);
                const auto vertexCount = static_cast<std::size_t>(mesh.vertexCount);
                mesh.vertices = static_cast<float*>(MemAlloc(static_cast<unsigned int>(positions.size() * sizeof(float))));
                mesh.normals = static_cast<float*>(MemAlloc(static_cast<unsigned int>(normals.size() * sizeof(float))));
                mesh.colors = static_cast<unsigned char*>(MemAlloc(static_cast<unsigned int>(colors.size())));
                mesh.texcoords = static_cast<float*>(MemAlloc(static_cast<unsigned int>(vertexCount * 2 * sizeof(float))));
                mesh.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned int>(indices.size() * sizeof(unsigned short))));
                std::copy(positions.begin(), positions.end(), mesh.vertices);
                std::copy(normals.begin(), normals.end(), mesh.normals);
                std::copy(colors.begin(), colors.end(), mesh.colors);
                std::fill(mesh.texcoords, mesh.texcoords + vertexCount * 2, 0.0f);
                std::copy(indices.begin(), indices.end(), mesh.indices);
                UploadMesh(&mesh, false);
                return mesh;
            }
        };

        // A blade: a tapering strip of three segments curving over towards
        // its face, ending in a point.
        void AddBlade(MeshBuilder& builder, Random& random, Vector3 base, float height, float width, Color baseColor,
                      Color tipColor)
        {
            constexpr int Segments = 3;
            const float facing = random.Range(0.0f, TwoPi);
            const Vector3 across{ std::cos(facing), 0.0f, std::sin(facing) };
            const Vector3 face{ -across.z, 0.0f, across.x };
            const float lean = random.Range(0.15f, 0.45f) * height;
            const float brightness = random.Range(0.85f, 1.15f);
            const Vector3 normal = Vector3Normalize(Vector3Add(Vector3Scale(face, 0.35f), { 0.0f, 1.0f, 0.0f }));

            unsigned short previousLeft = 0;
            unsigned short previousRight = 0;
            for (int i = 0; i <= Segments; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(Segments);
                const Vector3 centre = Vector3Add(base, Vector3Add(Vector3{ 0.0f, height * t, 0.0f }, Vector3Scale(face, lean * t * t)));
                const Color color = Lerp(baseColor, tipColor, t, brightness);
                if (i == Segments)
                {
                    const unsigned short tip = builder.Add(centre, normal, color);
                    builder.indices.insert(builder.indices.end(), { previousLeft, previousRight, tip });
                    break;
                }
                const float halfWidth = 0.5f * width * (1.0f - 0.8f * t);
                const unsigned short left = builder.Add(Vector3Subtract(centre, Vector3Scale(across, halfWidth)), normal, color);
                const unsigned short right = builder.Add(Vector3Add(centre, Vector3Scale(across, halfWidth)), normal, color);
                if (i > 0)
                {
                    builder.indices.insert(builder.indices.end(), { previousLeft, previousRight, right, previousLeft, right, left });
                }
                previousLeft = left;
                previousRight = right;
            }
        }

        // A small flower: a stem with a little star of petals facing the sky.
        void AddFlower(MeshBuilder& builder, Random& random, Vector3 base, float height, Color stemColor, Color petalColor)
        {
            AddBlade(builder, random, base, height, 0.008f, stemColor, stemColor);
            const Vector3 top{ base.x, base.y + height, base.z };
            const float size = random.Range(0.025f, 0.04f);
            const float turn = random.Range(0.0f, TwoPi);
            const Color centre{ petalColor.r, petalColor.g, petalColor.b, 255 };
            const unsigned short middle = builder.Add(top, { 0.0f, 1.0f, 0.0f }, centre);
            constexpr int Petals = 5;
            unsigned short first = 0;
            unsigned short previous = 0;
            for (int i = 0; i < Petals; ++i)
            {
                const float angle = turn + static_cast<float>(i) * TwoPi / Petals;
                const unsigned short tip =
                    builder.Add({ top.x + std::cos(angle) * size, top.y + 0.01f, top.z + std::sin(angle) * size }, { 0.0f, 1.0f, 0.0f }, centre);
                if (i > 0)
                {
                    builder.indices.insert(builder.indices.end(), { middle, previous, tip });
                }
                else
                {
                    first = tip;
                }
                previous = tip;
            }
            builder.indices.insert(builder.indices.end(), { middle, previous, first });
        }

        Mesh TuftMesh(const GrassKind& kind, std::uint32_t seed)
        {
            Random random(seed);
            MeshBuilder builder;
            for (int blade = 0; blade < kind.blades; ++blade)
            {
                const float radius = kind.spread * std::sqrt(random.Uniform());
                const float angle = random.Range(0.0f, TwoPi);
                const Vector3 base{ std::cos(angle) * radius, 0.0f, std::sin(angle) * radius };
                AddBlade(builder, random, base, kind.height * random.Range(0.6f, 1.3f), kind.width * random.Range(0.8f, 1.2f),
                         kind.baseColor, kind.tipColor);
            }
            for (int flower = 0; flower < kind.flowers; ++flower)
            {
                const float radius = kind.spread * std::sqrt(random.Uniform());
                const float angle = random.Range(0.0f, TwoPi);
                AddFlower(builder, random, { std::cos(angle) * radius, 0.0f, std::sin(angle) * radius },
                          kind.height * random.Range(1.0f, 1.5f), kind.baseColor, kind.flowerColor);
            }
            return builder.Upload();
        }

        std::uint32_t CellSeed(int column, int row)
        {
            std::uint32_t h = static_cast<std::uint32_t>(column) * 0x8DA6B343u ^ static_cast<std::uint32_t>(row) * 0xD8163841u;
            h ^= h >> 15;
            h *= 0x2C1B3C6Du;
            h ^= h >> 12;
            return h;
        }
    }

    GrassRenderer::GrassRenderer(GrassSettings settings)
        : settings(settings)
    {
        shader = LoadShaderWithIncludes("grass.vs", "grass.fs");
        if (!IsShaderValid(shader))
        {
            Log::Error("Grass shader failed to load; no grass will be drawn");
            return;
        }
        lighting = LightingUniforms(shader);
        timeLoc = GetShaderLocation(shader, "time");
        const Vector2 wind = Vector2Normalize(settings.windDirection);
        SetShaderValue(shader, GetShaderLocation(shader, "windDirection"), &wind, SHADER_UNIFORM_VEC2);
        SetShaderValue(shader, GetShaderLocation(shader, "windStrength"), &settings.windStrength, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader, GetShaderLocation(shader, "fadeStart"), &settings.fadeStart, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader, GetShaderLocation(shader, "fadeEnd"), &settings.radius, SHADER_UNIFORM_FLOAT);

        material = LoadMaterialDefault();
        material.shader = shader;
        for (std::size_t kind = 0; kind < meshes.size(); ++kind)
        {
            meshes[kind] = TuftMesh(settings.kinds[kind], 101u + static_cast<std::uint32_t>(kind) * 7919u);
            meshTriangles[kind] = meshes[kind].triangleCount;
        }
    }

    GrassRenderer::~GrassRenderer()
    {
        for (Mesh& mesh : meshes)
        {
            if (mesh.vaoId != 0)
            {
                UnloadMesh(mesh);
            }
        }
        RL_FREE(material.maps); // The shader is unloaded below; the default texture is raylib's
        material.maps = nullptr;
        if (IsShaderValid(shader))
        {
            UnloadShader(shader);
        }
    }

    void GrassRenderer::SetRegion(const Terrain& regionTerrain, const std::array<GrassLayer, 4>& regionLayers,
                                  const std::vector<WetlandDefinition>& regionWetlands, const std::vector<RoadDefinition>& roads)
    {
        terrain = &regionTerrain;
        layers = regionLayers;
        wetlands = regionWetlands;
        roadPieces.clear();
        for (const RoadDefinition& road : roads)
        {
            const std::vector<Vector2> line = RoadCentreLine(road);
            for (std::size_t i = 0; i + 1 < line.size(); ++i)
            {
                // The wheel-worn part stays bare; grass grows up to the edges.
                roadPieces.push_back({ line[i], line[i + 1], road.width * 0.5f - 0.4f });
            }
        }
        cells.clear();
    }

    void GrassRenderer::SetFrame(const Lighting& frameLighting, Vector3 cameraPosition, const ShadowMap* shadows) const
    {
        lighting.Set(frameLighting, cameraPosition, shadows);
        const auto time = static_cast<float>(GetTime());
        SetShaderValue(shader, timeLoc, &time, SHADER_UNIFORM_FLOAT);
    }

    std::int64_t GrassRenderer::CellKey(int column, int row)
    {
        return (static_cast<std::int64_t>(column) << 32) | static_cast<std::uint32_t>(row);
    }

    GrassRenderer::Cell GrassRenderer::MakeCell(int column, int row) const
    {
        Cell cell;
        const float size = settings.cellSize;
        const float x0 = static_cast<float>(column) * size;
        const float z0 = static_cast<float>(row) * size;
        cell.min = { x0, INFINITY, z0 };
        cell.max = { x0 + size, -INFINITY, z0 + size };

        float densest = 0.0f;
        for (const GrassLayer& layer : layers)
        {
            densest = std::max(densest, layer.density);
        }
        if (densest <= 0.0f || terrain == nullptr)
        {
            return cell;
        }

        // Candidates at the densest layer's rate, each kept in proportion to
        // the density where it lands. Seeded by the cell, so a cell always
        // grows the same grass when the camera comes back.
        // Only road pieces near this cell need checking.
        std::vector<RoadPiece> nearbyRoad;
        for (const RoadPiece& piece : roadPieces)
        {
            const float reach = piece.halfWidth;
            if (std::max(piece.a.x, piece.b.x) + reach >= x0 && std::min(piece.a.x, piece.b.x) - reach <= x0 + size &&
                std::max(piece.a.y, piece.b.y) + reach >= z0 && std::min(piece.a.y, piece.b.y) - reach <= z0 + size)
            {
                nearbyRoad.push_back(piece);
            }
        }

        Random random(CellSeed(column, row));
        const int candidates = static_cast<int>(size * size * densest);
        for (int i = 0; i < candidates; ++i)
        {
            const float x = x0 + random.Uniform() * size;
            const float z = z0 + random.Uniform() * size;
            const float keep = random.Uniform();
            const float pick = random.Uniform();
            const float yaw = random.Range(0.0f, TwoPi);
            const float scale = random.Range(0.75f, 1.3f);
            if (!terrain->Contains(x, z))
            {
                continue;
            }

            const Terrain::LayerWeights weights = terrain->Layers(x, z);
            std::array<float, 4> kinds{};
            float density = 0.0f;
            for (std::size_t layer = 0; layer < layers.size(); ++layer)
            {
                const float share = weights[layer] * layers[layer].density;
                density += share;
                for (std::size_t kind = 0; kind < kinds.size(); ++kind)
                {
                    kinds[kind] += share * layers[layer].mix[kind];
                }
            }
            if (keep * densest >= density || terrain->Slope(x, z) > 1.2f)
            {
                continue;
            }

            const float ground = terrain->Height(x, z);
            bool wet = false;
            for (const WetlandDefinition& wetland : wetlands)
            {
                wet = wet || (ground < wetland.waterLevel + 0.05f && WetlandDistance(wetland, { x, z }) < WetlandWaterReach);
            }
            bool onRoad = false;
            for (const RoadPiece& piece : nearbyRoad)
            {
                const Vector2 ends[2]{ piece.a, piece.b };
                onRoad = onRoad || DistanceToPolyline({ x, z }, ends).distance < piece.halfWidth;
            }
            if (wet || onRoad || (blocker && blocker(x, z)))
            {
                continue;
            }

            // Which kind: in proportion to each kind's share here.
            float total = kinds[0] + kinds[1] + kinds[2] + kinds[3];
            std::size_t kind = 0;
            for (float running = 0.0f; kind + 1 < kinds.size(); ++kind)
            {
                running += kinds[kind];
                if (pick * total < running)
                {
                    break;
                }
            }

            const Matrix matrix = MatrixMultiply(MatrixMultiply(MatrixScale(scale, scale, scale), MatrixRotateY(yaw)),
                                                 MatrixTranslate(x, ground - 0.02f, z));
            cell.tufts[kind].push_back(matrix);
            cell.min.y = std::min(cell.min.y, ground - 0.1f);
            cell.max.y = std::max(cell.max.y, ground + 1.2f);
        }
        return cell;
    }

    void GrassRenderer::UpdateCells(Vector3 cameraPosition)
    {
        const float size = settings.cellSize;
        auto distanceTo = [&](int column, int row) {
            const float x0 = static_cast<float>(column) * size;
            const float z0 = static_cast<float>(row) * size;
            const float dx = std::max({ x0 - cameraPosition.x, 0.0f, cameraPosition.x - (x0 + size) });
            const float dz = std::max({ z0 - cameraPosition.z, 0.0f, cameraPosition.z - (z0 + size) });
            return std::sqrt(dx * dx + dz * dz);
        };

        // Forget cells well out of range.
        std::erase_if(cells, [&](const auto& entry) {
            const int column = static_cast<int>(entry.first >> 32);
            const int row = static_cast<int>(static_cast<std::int32_t>(entry.first & 0xFFFFFFFF));
            return distanceTo(column, row) > settings.radius + 2.0f * size;
        });

        // Make the nearest missing cells first, a few per frame.
        std::vector<std::pair<float, std::int64_t>> missing;
        const int first = static_cast<int>(std::floor((cameraPosition.x - settings.radius) / size));
        const int last = static_cast<int>(std::floor((cameraPosition.x + settings.radius) / size));
        const int firstRow = static_cast<int>(std::floor((cameraPosition.z - settings.radius) / size));
        const int lastRow = static_cast<int>(std::floor((cameraPosition.z + settings.radius) / size));
        for (int row = firstRow; row <= lastRow; ++row)
        {
            for (int column = first; column <= last; ++column)
            {
                const float distance = distanceTo(column, row);
                if (distance <= settings.radius && !cells.contains(CellKey(column, row)))
                {
                    missing.emplace_back(distance, CellKey(column, row));
                }
            }
        }
        std::sort(missing.begin(), missing.end());
        const std::size_t count = std::min(missing.size(), static_cast<std::size_t>(std::max(settings.cellsPerFrame, 1)));
        for (std::size_t i = 0; i < count; ++i)
        {
            const std::int64_t key = missing[i].second;
            const int column = static_cast<int>(key >> 32);
            const int row = static_cast<int>(static_cast<std::int32_t>(key & 0xFFFFFFFF));
            cells.emplace(key, MakeCell(column, row));
        }
    }

    int GrassRenderer::Draw(const Frustum& frustum, Vector3 cameraPosition, std::int64_t& triangles)
    {
        if (!IsShaderValid(shader) || terrain == nullptr)
        {
            return 0;
        }
        UpdateCells(cameraPosition);

        for (std::vector<Matrix>& tufts : visible)
        {
            tufts.clear();
        }
        for (const auto& [key, cell] : cells)
        {
            if (cell.max.y < cell.min.y || !frustum.ContainsBox(cell.min, cell.max))
            {
                continue; // Empty, or out of view
            }
            for (std::size_t kind = 0; kind < visible.size(); ++kind)
            {
                visible[kind].insert(visible[kind].end(), cell.tufts[kind].begin(), cell.tufts[kind].end());
            }
        }

        int drawn = 0;
        rlDisableBackfaceCulling();
        for (std::size_t kind = 0; kind < visible.size(); ++kind)
        {
            if (visible[kind].empty())
            {
                continue;
            }
            const int count = static_cast<int>(visible[kind].size());
            DrawMeshInstanced(meshes[kind], material, visible[kind].data(), count);
            drawn += count;
            triangles += static_cast<std::int64_t>(meshTriangles[kind]) * count;
        }
        rlEnableBackfaceCulling();
        return drawn;
    }
}
