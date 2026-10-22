#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace game
{
    // A single-channel 16-bit image, row by row from the top-left.
    struct GrayImage16
    {
        int width = 0;
        int height = 0;
        std::vector<std::uint16_t> pixels;

        std::uint16_t At(int x, int y) const { return pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)]; }
    };

    // Reads and writes 16-bit greyscale PNGs, used for heightmaps: 8 bits
    // (256 levels) would leave visible terraces on hills, and raylib only loads
    // PNGs at 8 bits per channel. 16-bit PNGs open in Krita, GIMP and Photoshop,
    // so heightmaps can be touched up by hand.
    //
    // Decoding also accepts 8-bit images and colour images (the first channel
    // is used, 8-bit values are scaled to 16 bits), as image editors do not
    // always save in the format they were given. Interlaced and palette images
    // are not supported.
    namespace Png16
    {
        std::vector<std::uint8_t> Encode(const GrayImage16& image);
        std::optional<GrayImage16> Decode(std::span<const std::uint8_t> bytes, std::string* error = nullptr);

        bool Save(const std::filesystem::path& path, const GrayImage16& image);
        std::optional<GrayImage16> Load(const std::filesystem::path& path, std::string* error = nullptr);
    }
}
