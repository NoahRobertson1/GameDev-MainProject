#pragma once

#include "core/Png16.h"

#include <raylib.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace game
{
    // Heightmap terrain: a square grid of height samples centred on the
    // origin, plus a splatmap saying how much of each of four layers (forest
    // floor, grass, mud, rock) covers each point.
    //
    // The splatmap is an RGB image: red, green and blue are how much of
    // layers 1, 2 and 3 cover a point, and whatever is left over is layer 0.
    // Black is therefore all layer 0, which keeps hand painting simple.
    //
    // Heights between samples follow the same two triangles per grid cell as
    // the rendered terrain mesh, so the player's feet are exactly on the
    // ground they see. CPU-side data only: rendering lives in src/render/.
    class Terrain
    {
    public:
        using LayerWeights = std::array<float, 4>; // Sum to 1

        Terrain() = default;

        // `heights` has samplesPerSide * samplesPerSide values, row by row
        // from -Z to +Z, each row from -X to +X. samplesPerSide must be >= 2.
        Terrain(float size, int samplesPerSide, std::vector<float> heights);

        bool IsEmpty() const { return heights.empty(); }
        float Size() const { return size; }
        float HalfSize() const { return size * 0.5f; }
        int SamplesPerSide() const { return samplesPerSide; }
        float Spacing() const { return spacing; } // Metres between samples
        float MinHeight() const { return minHeight; }
        float MaxHeight() const { return maxHeight; }

        float SampleHeight(int column, int row) const; // Clamped to the grid
        Vector3 SamplePosition(int column, int row) const;
        bool Contains(float x, float z) const;

        // Height of the surface; outside the terrain, the nearest edge height.
        float Height(float x, float z) const;
        // Smooth surface normal (central differences), as used for lighting.
        Vector3 Normal(float x, float z) const;
        // Steepness: rise per metre in the steepest direction (0 = flat, 1 = 45 degrees).
        float Slope(float x, float z) const;

        // Splatmap: width x height RGB pixels covering the whole terrain,
        // row by row from -Z to +Z. Without one, everything is layer 0.
        void SetSplat(int width, int height, std::vector<std::array<std::uint8_t, 3>> pixels);
        bool HasSplat() const { return !splat.empty(); }
        int SplatWidth() const { return splatWidth; }
        int SplatHeight() const { return splatHeight; }
        const std::vector<std::array<std::uint8_t, 3>>& SplatPixels() const { return splat; }
        LayerWeights Layers(float x, float z) const; // Bilinearly filtered and normalised

        // 16-bit heightmap encoding: 0 = minHeight, 65535 = maxHeight.
        GrayImage16 ToHeightmap(float minHeight, float maxHeight) const;
        static Terrain FromHeightmap(const GrayImage16& image, float size, float minHeight, float maxHeight);

    private:
        float size = 0.0f;
        int samplesPerSide = 0;
        float spacing = 1.0f;
        float minHeight = 0.0f;
        float maxHeight = 0.0f;
        std::vector<float> heights;

        int splatWidth = 0;
        int splatHeight = 0;
        std::vector<std::array<std::uint8_t, 3>> splat;
    };

    // Loads a heightmap (16-bit PNG) and optionally a splatmap (RGB PNG).
    // Returns nothing and fills `error` if a file is missing or unreadable.
    std::optional<Terrain> LoadTerrain(const std::filesystem::path& heightmap, const std::filesystem::path& splatmap,
                                       float size, float minHeight, float maxHeight, std::string* error = nullptr);
}
