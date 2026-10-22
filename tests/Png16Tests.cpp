#include "TestFramework.h"

#include "core/Png16.h"

#include <raylib.h>

#include <cstdint>
#include <filesystem>
#include <vector>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    TEST_CASE(Png16RoundTripsEveryValue)
    {
        GrayImage16 image{ 37, 5, {} };
        for (int i = 0; i < image.width * image.height; ++i)
        {
            image.pixels.push_back(static_cast<std::uint16_t>((i * 1777) % 65536)); // Includes 0 and large jumps
        }
        image.pixels.back() = 65535;

        const std::vector<std::uint8_t> bytes = Png16::Encode(image);
        const std::optional<GrayImage16> decoded = Png16::Decode(bytes);
        CHECK(decoded.has_value());
        CHECK(decoded && decoded->width == 37 && decoded->height == 5);
        CHECK(decoded && decoded->pixels == image.pixels);
    }

    TEST_CASE(Png16ReadsEightBitImagesFromOtherTools)
    {
        // raylib (stb_image_write) saves 8-bit PNGs with its own choice of row
        // filters, which exercises the decoder's other filter types.
        Image image = GenImageGradientLinear(40, 30, 45, BLACK, WHITE);
        ImageFormat(&image, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
        const std::filesystem::path path = std::filesystem::temp_directory_path() / "game_tests_gradient.png";
        CHECK(ExportImage(image, path.string().c_str()));

        std::string error;
        const std::optional<GrayImage16> decoded = Png16::Load(path, &error);
        CHECK(decoded.has_value());
        if (decoded)
        {
            const auto* expected = static_cast<const unsigned char*>(image.data);
            bool same = decoded->width == 40 && decoded->height == 30;
            for (int i = 0; same && i < 40 * 30; ++i)
            {
                same = decoded->pixels[static_cast<std::size_t>(i)] == expected[i] * 257; // 8 bits scaled to 16
            }
            CHECK(same);
        }
        UnloadImage(image);
        std::filesystem::remove(path);
    }

    TEST_CASE(Png16RejectsOtherFiles)
    {
        std::string error;
        const std::vector<std::uint8_t> notPng{ 'h', 'e', 'l', 'l', 'o' };
        CHECK(!Png16::Decode(notPng, &error).has_value());
        CHECK(!error.empty());
        CHECK(!Png16::Load("this/file/does/not/exist.png", &error).has_value());
    }
}
