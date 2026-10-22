#include "world/Terrain.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace game
{
    Terrain::Terrain(float size, int samplesPerSide, std::vector<float> heights)
        : size(size),
          samplesPerSide(samplesPerSide),
          spacing(size / static_cast<float>(std::max(samplesPerSide - 1, 1))),
          heights(std::move(heights))
    {
        if (!this->heights.empty())
        {
            const auto [low, high] = std::minmax_element(this->heights.begin(), this->heights.end());
            minHeight = *low;
            maxHeight = *high;
        }
    }

    float Terrain::SampleHeight(int column, int row) const
    {
        column = std::clamp(column, 0, samplesPerSide - 1);
        row = std::clamp(row, 0, samplesPerSide - 1);
        return heights[static_cast<std::size_t>(row) * static_cast<std::size_t>(samplesPerSide) + static_cast<std::size_t>(column)];
    }

    Vector3 Terrain::SamplePosition(int column, int row) const
    {
        return { -HalfSize() + static_cast<float>(column) * spacing, SampleHeight(column, row),
                 -HalfSize() + static_cast<float>(row) * spacing };
    }

    bool Terrain::Contains(float x, float z) const
    {
        return std::fabs(x) <= HalfSize() && std::fabs(z) <= HalfSize();
    }

    float Terrain::Height(float x, float z) const
    {
        if (heights.empty())
        {
            return 0.0f;
        }

        const float gx = std::clamp((x + HalfSize()) / spacing, 0.0f, static_cast<float>(samplesPerSide - 1));
        const float gz = std::clamp((z + HalfSize()) / spacing, 0.0f, static_cast<float>(samplesPerSide - 1));
        const int column = std::min(static_cast<int>(gx), samplesPerSide - 2);
        const int row = std::min(static_cast<int>(gz), samplesPerSide - 2);
        const float fx = gx - static_cast<float>(column);
        const float fz = gz - static_cast<float>(row);

        // Each cell is split along the diagonal from (+X, -Z) to (-X, +Z),
        // matching the triangles of the rendered mesh.
        const float h00 = SampleHeight(column, row);
        const float h10 = SampleHeight(column + 1, row);
        const float h01 = SampleHeight(column, row + 1);
        const float h11 = SampleHeight(column + 1, row + 1);
        if (fx + fz <= 1.0f)
        {
            return h00 + fx * (h10 - h00) + fz * (h01 - h00);
        }
        return h11 + (1.0f - fx) * (h01 - h11) + (1.0f - fz) * (h10 - h11);
    }

    Vector3 Terrain::Normal(float x, float z) const
    {
        const float d = spacing;
        const float slopeX = (Height(x + d, z) - Height(x - d, z)) / (2.0f * d);
        const float slopeZ = (Height(x, z + d) - Height(x, z - d)) / (2.0f * d);
        const float length = std::sqrt(slopeX * slopeX + 1.0f + slopeZ * slopeZ);
        return { -slopeX / length, 1.0f / length, -slopeZ / length };
    }

    float Terrain::Slope(float x, float z) const
    {
        const Vector3 normal = Normal(x, z);
        return std::sqrt(normal.x * normal.x + normal.z * normal.z) / std::max(normal.y, 1e-4f);
    }

    void Terrain::SetSplat(int width, int height, std::vector<std::array<std::uint8_t, 3>> pixels)
    {
        splatWidth = width;
        splatHeight = height;
        splat = std::move(pixels);
    }

    Terrain::LayerWeights Terrain::Layers(float x, float z) const
    {
        if (splat.empty())
        {
            return { 1.0f, 0.0f, 0.0f, 0.0f };
        }

        // Pixel centres sit in the middle of each pixel's square of ground.
        const float px = std::clamp((x + HalfSize()) / size * static_cast<float>(splatWidth) - 0.5f, 0.0f,
                                    static_cast<float>(splatWidth - 1));
        const float pz = std::clamp((z + HalfSize()) / size * static_cast<float>(splatHeight) - 0.5f, 0.0f,
                                    static_cast<float>(splatHeight - 1));
        const int x0 = static_cast<int>(px);
        const int z0 = static_cast<int>(pz);
        const int x1 = std::min(x0 + 1, splatWidth - 1);
        const int z1 = std::min(z0 + 1, splatHeight - 1);
        const float fx = px - static_cast<float>(x0);
        const float fz = pz - static_cast<float>(z0);

        auto pixel = [&](int column, int row) -> const std::array<std::uint8_t, 3>& {
            return splat[static_cast<std::size_t>(row) * static_cast<std::size_t>(splatWidth) + static_cast<std::size_t>(column)];
        };

        // Layers 1-3 from the colour channels; layer 0 is whatever is left.
        LayerWeights weights{};
        float painted = 0.0f;
        for (std::size_t channel = 0; channel < 3; ++channel)
        {
            const float top = std::lerp(static_cast<float>(pixel(x0, z0)[channel]), static_cast<float>(pixel(x1, z0)[channel]), fx);
            const float bottom = std::lerp(static_cast<float>(pixel(x0, z1)[channel]), static_cast<float>(pixel(x1, z1)[channel]), fx);
            weights[channel + 1] = std::lerp(top, bottom, fz) / 255.0f;
            painted += weights[channel + 1];
        }
        if (painted <= 1.0f)
        {
            weights[0] = 1.0f - painted;
            return weights;
        }
        for (float& weight : weights)
        {
            weight /= painted; // Over-painted: share between the painted layers
        }
        return weights;
    }

    GrayImage16 Terrain::ToHeightmap(float low, float high) const
    {
        GrayImage16 image{ samplesPerSide, samplesPerSide, std::vector<std::uint16_t>(heights.size()) };
        const float range = std::max(high - low, 1e-3f);
        for (std::size_t i = 0; i < heights.size(); ++i)
        {
            const float normalised = std::clamp((heights[i] - low) / range, 0.0f, 1.0f);
            image.pixels[i] = static_cast<std::uint16_t>(std::lround(normalised * 65535.0f));
        }
        return image;
    }

    Terrain Terrain::FromHeightmap(const GrayImage16& image, float size, float low, float high)
    {
        // Heightmaps are square; if an editor saved a non-square one, use the top-left square.
        const int samples = std::min(image.width, image.height);
        std::vector<float> heights(static_cast<std::size_t>(samples) * static_cast<std::size_t>(samples));
        for (int row = 0; row < samples; ++row)
        {
            for (int column = 0; column < samples; ++column)
            {
                const float normalised = static_cast<float>(image.At(column, row)) / 65535.0f;
                heights[static_cast<std::size_t>(row) * static_cast<std::size_t>(samples) + static_cast<std::size_t>(column)] =
                    low + normalised * (high - low);
            }
        }
        return Terrain(size, samples, std::move(heights));
    }

    std::optional<Terrain> LoadTerrain(const std::filesystem::path& heightmap, const std::filesystem::path& splatmap,
                                       float size, float minHeight, float maxHeight, std::string* error)
    {
        std::string decodeError;
        const std::optional<GrayImage16> image = Png16::Load(heightmap, &decodeError);
        if (!image)
        {
            if (error != nullptr)
            {
                *error = "heightmap '" + heightmap.string() + "': " + decodeError;
            }
            return std::nullopt;
        }
        if (image->width < 2 || image->height < 2)
        {
            if (error != nullptr)
            {
                *error = "heightmap '" + heightmap.string() + "' is too small";
            }
            return std::nullopt;
        }

        Terrain terrain = Terrain::FromHeightmap(*image, size, minHeight, maxHeight);

        if (!splatmap.empty())
        {
            const std::string path = splatmap.string();
            Image splat = LoadImage(path.c_str());
            if (!IsImageValid(splat))
            {
                if (error != nullptr)
                {
                    *error = "splatmap '" + path + "' could not be loaded";
                }
                return std::nullopt;
            }
            ImageFormat(&splat, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
            const auto* bytes = static_cast<const std::uint8_t*>(splat.data);
            std::vector<std::array<std::uint8_t, 3>> pixels(static_cast<std::size_t>(splat.width) * static_cast<std::size_t>(splat.height));
            for (std::size_t i = 0; i < pixels.size(); ++i)
            {
                pixels[i] = { bytes[i * 3], bytes[i * 3 + 1], bytes[i * 3 + 2] };
            }
            terrain.SetSplat(splat.width, splat.height, std::move(pixels));
            UnloadImage(splat);
        }
        return terrain;
    }
}
