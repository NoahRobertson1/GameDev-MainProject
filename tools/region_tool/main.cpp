// region_tool: generates a region's terrain from the "generator" section of
// its region file and saves the heightmap (16-bit PNG), splatmap (RGB PNG)
// and a preview image next to it. Also reports how many objects the scatter
// rules place, so a region can be tuned without starting the game.
//
// Usage: region_tool <region file, relative to data/>
//   e.g. region_tool regions/sample_region/region.json

#include "core/AssetPaths.h"
#include "core/Log.h"
#include "core/Png16.h"
#include "world/RegionGeometry.h"
#include "world/RegionLoader.h"
#include "world/Scatter.h"
#include "world/TerrainGenerator.h"

#include <raylib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    using namespace game;

    Color Mix(Color a, Color b, float t)
    {
        auto channel = [&](unsigned char x, unsigned char y) {
            return static_cast<unsigned char>(std::lround(std::lerp(static_cast<float>(x), static_cast<float>(y), t)));
        };
        return { channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), 255 };
    }

    // Top-down view: layer colours shaded by the light from the north-west,
    // water in blue, roads from the splatmap, locations as red dots and the
    // playable area outlined.
    Image MakePreview(const RegionDefinition& region, const GeneratedTerrain& generated)
    {
        const Terrain& terrain = generated.terrain;
        const int size = generated.splatSize;
        Image image = GenImageColor(size, size, BLACK);
        const std::array<Color, 4> layerColours{ Color{ 70, 82, 46, 255 }, Color{ 124, 150, 70, 255 }, Color{ 96, 74, 52, 255 },
                                                 Color{ 132, 130, 124, 255 } };
        const Vector3 light{ -0.6f, 0.55f, -0.5f }; // From the north-west, fairly low
        const float pixel = terrain.Size() / static_cast<float>(size);

        for (int row = 0; row < size; ++row)
        {
            for (int column = 0; column < size; ++column)
            {
                const float x = -terrain.HalfSize() + (static_cast<float>(column) + 0.5f) * pixel;
                const float z = -terrain.HalfSize() + (static_cast<float>(row) + 0.5f) * pixel;
                const Terrain::LayerWeights layers = terrain.Layers(x, z);
                float r = 0.0f;
                float g = 0.0f;
                float b = 0.0f;
                for (std::size_t i = 0; i < layers.size(); ++i)
                {
                    r += layers[i] * layerColours[i].r;
                    g += layers[i] * layerColours[i].g;
                    b += layers[i] * layerColours[i].b;
                }
                // Relief shading with the slopes exaggerated three times, and higher ground lighter.
                const Vector3 n = terrain.Normal(x, z);
                const Vector3 steep{ n.x * 3.0f, n.y, n.z * 3.0f };
                const float steepLength = std::sqrt(steep.x * steep.x + steep.y * steep.y + steep.z * steep.z);
                const float lightLength = std::sqrt(light.x * light.x + light.y * light.y + light.z * light.z);
                const float relief = std::max(0.0f, (steep.x * light.x + steep.y * light.y + steep.z * light.z) / (steepLength * lightLength));
                const float height = (terrain.Height(x, z) - terrain.MinHeight()) / std::max(terrain.MaxHeight() - terrain.MinHeight(), 1.0f);
                const float shade = (0.35f + 0.85f * relief) * (0.75f + 0.5f * height);
                Color colour{ static_cast<unsigned char>(std::clamp(r * shade, 0.0f, 255.0f)),
                              static_cast<unsigned char>(std::clamp(g * shade, 0.0f, 255.0f)),
                              static_cast<unsigned char>(std::clamp(b * shade, 0.0f, 255.0f)), 255 };

                for (const WetlandDefinition& wetland : region.wetlands)
                {
                    if (terrain.Height(x, z) < wetland.waterLevel && WetlandDistance(wetland, { x, z }) < WetlandWaterReach)
                    {
                        colour = Mix(colour, Color{ 40, 70, 90, 255 }, 0.75f);
                    }
                }
                if (std::fabs(SignedDistanceOutside({ x, z }, region.playableMin, region.playableMax)) < pixel)
                {
                    colour = Mix(colour, WHITE, 0.6f);
                }
                ImageDrawPixel(&image, column, row, colour);
            }
        }

        for (const LocationPlacement& location : region.locations)
        {
            const int column = static_cast<int>((location.position.x + terrain.HalfSize()) / pixel);
            const int row = static_cast<int>((location.position.y + terrain.HalfSize()) / pixel);
            ImageDrawCircle(&image, column, row, 4, Color{ 200, 40, 30, 255 });
        }
        const int spawnColumn = static_cast<int>((region.spawnPosition.x + terrain.HalfSize()) / pixel);
        const int spawnRow = static_cast<int>((region.spawnPosition.y + terrain.HalfSize()) / pixel);
        ImageDrawCircle(&image, spawnColumn, spawnRow, 3, Color{ 250, 220, 60, 255 });
        return image;
    }

    bool SaveSplat(const std::filesystem::path& path, const GeneratedTerrain& generated)
    {
        std::vector<unsigned char> bytes;
        bytes.reserve(generated.splat.size() * 3);
        for (const auto& pixel : generated.splat)
        {
            bytes.insert(bytes.end(), pixel.begin(), pixel.end());
        }
        Image image{ bytes.data(), generated.splatSize, generated.splatSize, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8 };
        return ExportImage(image, path.string().c_str());
    }
}

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::cerr << "Usage: region_tool <region file, relative to data/>\n"
                     "  e.g. region_tool regions/sample_region/region.json\n";
        return 2;
    }

    Log::Init("logs/region_tool.log");
    Log::SetMinimumLevel(LogLevel::Warning); // Only our own messages, not raylib's chatter
    SetTraceLogLevel(LOG_WARNING);
    if (!Assets::Init(GetApplicationDirectory()))
    {
        return 1;
    }

    const std::string file = argv[1];
    LoadMessages messages;
    const std::optional<RegionDefinition> region = LoadRegion(Assets::DataRoot(), file, messages);
    const std::optional<TerrainGeneratorDefinition> generator =
        region ? LoadTerrainGenerator(Assets::DataRoot(), file, messages) : std::nullopt;
    for (const std::string& warning : messages.warnings)
    {
        std::cout << "warning: " << warning << '\n';
    }
    if (!region || !generator)
    {
        std::cerr << "error: " << messages.error << '\n';
        return 1;
    }

    const auto start = std::chrono::steady_clock::now();
    const GeneratedTerrain generated = GenerateTerrain(*region, *generator);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    const std::filesystem::path directory = Assets::DataPath(region->directory);
    const std::filesystem::path heightmap = directory / region->terrain.heightmap;
    const std::filesystem::path splatmap = directory / region->terrain.splatmap;
    const std::filesystem::path preview = directory / "preview.png";

    bool saved = Png16::Save(heightmap, generated.terrain.ToHeightmap(region->terrain.minHeight, region->terrain.maxHeight));
    saved = !region->terrain.splatmap.empty() && SaveSplat(splatmap, generated) && saved;
    Image previewImage = MakePreview(*region, generated);
    saved = ExportImage(previewImage, preview.string().c_str()) && saved;
    UnloadImage(previewImage);
    if (!saved)
    {
        std::cerr << "error: could not save the images in '" << directory.string() << "'\n";
        return 1;
    }

    std::cout << region->name << ": " << generated.terrain.SamplesPerSide() << " x " << generated.terrain.SamplesPerSide()
              << " heights over " << region->terrain.size << " m, generated in " << seconds << " s\n";
    std::cout << "  heights " << generated.terrain.MinHeight() << " to " << generated.terrain.MaxHeight() << " m";
    if (generated.clampedSamples > 0)
    {
        std::cout << " (" << generated.clampedSamples << " samples clamped to the region's " << region->terrain.minHeight << " to "
                  << region->terrain.maxHeight << " m range)";
    }
    std::cout << "\n  saved " << heightmap.filename().string() << ", " << splatmap.filename().string() << " and "
              << preview.filename().string() << '\n';

    const std::vector<ScatterPlacement> placements = ScatterObjects(*region, generated.terrain);
    std::vector<std::size_t> perRule(region->scatter.rules.size(), 0);
    for (const ScatterPlacement& placement : placements)
    {
        ++perRule[placement.rule];
    }
    std::cout << "  scatter: " << placements.size() << " objects\n";
    for (std::size_t i = 0; i < perRule.size(); ++i)
    {
        std::cout << "    " << region->scatter.rules[i].name << ": " << perRule[i] << '\n';
    }

    Log::Shutdown();
    return 0;
}
