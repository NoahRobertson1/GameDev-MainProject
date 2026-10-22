#include "core/Png16.h"

#include <raylib.h>

#include <array>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string_view>

namespace game::Png16
{
    namespace
    {
        constexpr std::array<std::uint8_t, 8> Signature{ 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };

        void SetError(std::string* error, std::string_view message)
        {
            if (error != nullptr)
            {
                *error = message;
            }
        }

        void PutU32(std::vector<std::uint8_t>& out, std::uint32_t value)
        {
            out.push_back(static_cast<std::uint8_t>(value >> 24));
            out.push_back(static_cast<std::uint8_t>(value >> 16));
            out.push_back(static_cast<std::uint8_t>(value >> 8));
            out.push_back(static_cast<std::uint8_t>(value));
        }

        std::uint32_t GetU32(const std::uint8_t* p)
        {
            return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
                   (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
        }

        void PutChunk(std::vector<std::uint8_t>& out, const char (&type)[5], std::span<const std::uint8_t> data)
        {
            PutU32(out, static_cast<std::uint32_t>(data.size()));
            const std::size_t typeStart = out.size();
            out.insert(out.end(), type, type + 4);
            out.insert(out.end(), data.begin(), data.end());
            // The CRC covers the chunk type and data.
            const unsigned int crc = ComputeCRC32(out.data() + typeStart, static_cast<int>(out.size() - typeStart));
            PutU32(out, crc);
        }

        std::uint32_t Adler32(std::span<const std::uint8_t> data)
        {
            std::uint32_t a = 1;
            std::uint32_t b = 0;
            for (const std::uint8_t byte : data)
            {
                a = (a + byte) % 65521u;
                b = (b + a) % 65521u;
            }
            return (b << 16) | a;
        }

        int Paeth(int a, int b, int c)
        {
            const int p = a + b - c;
            const int pa = std::abs(p - a);
            const int pb = std::abs(p - b);
            const int pc = std::abs(p - c);
            if (pa <= pb && pa <= pc)
            {
                return a;
            }
            return pb <= pc ? b : c;
        }

        int ChannelCount(int colorType)
        {
            switch (colorType)
            {
            case 0: return 1; // Greyscale
            case 2: return 3; // RGB
            case 4: return 2; // Greyscale + alpha
            case 6: return 4; // RGBA
            default: return 0;
            }
        }
    }

    std::vector<std::uint8_t> Encode(const GrayImage16& image)
    {
        // Each row: a filter byte, then big-endian samples. The "Sub" filter
        // (difference from the pixel to the left) compresses smooth terrain well.
        const std::size_t rowBytes = static_cast<std::size_t>(image.width) * 2;
        std::vector<std::uint8_t> raw;
        raw.reserve((rowBytes + 1) * static_cast<std::size_t>(image.height));
        for (int y = 0; y < image.height; ++y)
        {
            raw.push_back(1); // Sub
            std::uint16_t previous = 0;
            for (int x = 0; x < image.width; ++x)
            {
                const std::uint16_t value = image.At(x, y);
                // Sub works per byte, which for 16-bit samples means per byte of the pair.
                const std::uint8_t high = static_cast<std::uint8_t>(value >> 8);
                const std::uint8_t low = static_cast<std::uint8_t>(value);
                raw.push_back(static_cast<std::uint8_t>(high - static_cast<std::uint8_t>(previous >> 8)));
                raw.push_back(static_cast<std::uint8_t>(low - static_cast<std::uint8_t>(previous)));
                previous = value;
            }
        }

        int compressedSize = 0;
        unsigned char* compressed = CompressData(raw.data(), static_cast<int>(raw.size()), &compressedSize);

        // A zlib stream is a two-byte header, raw DEFLATE data and an Adler-32 checksum.
        std::vector<std::uint8_t> zlib{ 0x78, 0x01 };
        zlib.insert(zlib.end(), compressed, compressed + compressedSize);
        MemFree(compressed);
        PutU32(zlib, Adler32(raw));

        std::vector<std::uint8_t> header;
        PutU32(header, static_cast<std::uint32_t>(image.width));
        PutU32(header, static_cast<std::uint32_t>(image.height));
        header.insert(header.end(), { 16, 0, 0, 0, 0 }); // 16 bits, greyscale, deflate, adaptive filtering, no interlace

        std::vector<std::uint8_t> out(Signature.begin(), Signature.end());
        PutChunk(out, "IHDR", header);
        PutChunk(out, "IDAT", zlib);
        PutChunk(out, "IEND", {});
        return out;
    }

    std::optional<GrayImage16> Decode(std::span<const std::uint8_t> bytes, std::string* error)
    {
        if (bytes.size() < Signature.size() || std::memcmp(bytes.data(), Signature.data(), Signature.size()) != 0)
        {
            SetError(error, "not a PNG file");
            return std::nullopt;
        }

        int width = 0;
        int height = 0;
        int bitDepth = 0;
        int colorType = -1;
        std::vector<std::uint8_t> zlib;

        std::size_t offset = Signature.size();
        while (offset + 12 <= bytes.size())
        {
            const std::uint32_t length = GetU32(bytes.data() + offset);
            const std::string_view type(reinterpret_cast<const char*>(bytes.data() + offset + 4), 4);
            const std::size_t dataStart = offset + 8;
            if (dataStart + length + 4 > bytes.size())
            {
                SetError(error, "truncated chunk");
                return std::nullopt;
            }
            const std::uint8_t* data = bytes.data() + dataStart;

            if (type == "IHDR" && length >= 13)
            {
                width = static_cast<int>(GetU32(data));
                height = static_cast<int>(GetU32(data + 4));
                bitDepth = data[8];
                colorType = data[9];
                if (data[12] != 0)
                {
                    SetError(error, "interlaced PNGs are not supported");
                    return std::nullopt;
                }
            }
            else if (type == "IDAT")
            {
                zlib.insert(zlib.end(), data, data + length);
            }
            else if (type == "IEND")
            {
                break;
            }
            offset = dataStart + length + 4;
        }

        const int channels = ChannelCount(colorType);
        if (width <= 0 || height <= 0 || channels == 0 || (bitDepth != 8 && bitDepth != 16))
        {
            SetError(error, "unsupported PNG format (needs 8 or 16 bits, greyscale or colour, no palette)");
            return std::nullopt;
        }
        if (zlib.size() < 6 || (zlib[0] & 0x0F) != 8 || (zlib[1] & 0x20) != 0)
        {
            SetError(error, "unsupported compressed data");
            return std::nullopt;
        }

        const int bytesPerSample = bitDepth / 8;
        const std::size_t pixelBytes = static_cast<std::size_t>(channels * bytesPerSample);
        const std::size_t rowBytes = pixelBytes * static_cast<std::size_t>(width);
        const std::size_t expected = (rowBytes + 1) * static_cast<std::size_t>(height);

        // Skip the two-byte zlib header and the four-byte checksum: raylib inflates raw DEFLATE.
        int rawSize = 0;
        unsigned char* inflated = DecompressData(zlib.data() + 2, static_cast<int>(zlib.size() - 6), &rawSize);
        if (inflated == nullptr || static_cast<std::size_t>(rawSize) < expected)
        {
            MemFree(inflated);
            SetError(error, "compressed data is damaged or too short");
            return std::nullopt;
        }
        std::vector<std::uint8_t> raw(inflated, inflated + expected);
        MemFree(inflated);

        // Undo the per-row filters in place.
        std::vector<std::uint8_t> previousRow(rowBytes, 0);
        GrayImage16 image{ width, height, std::vector<std::uint16_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) };
        for (int y = 0; y < height; ++y)
        {
            std::uint8_t* row = raw.data() + static_cast<std::size_t>(y) * (rowBytes + 1);
            const std::uint8_t filter = row[0];
            std::uint8_t* pixels = row + 1;
            for (std::size_t i = 0; i < rowBytes; ++i)
            {
                const int left = i >= pixelBytes ? pixels[i - pixelBytes] : 0;
                const int up = previousRow[i];
                const int upLeft = i >= pixelBytes ? previousRow[i - pixelBytes] : 0;
                int predictor = 0;
                switch (filter)
                {
                case 0: predictor = 0; break;
                case 1: predictor = left; break;
                case 2: predictor = up; break;
                case 3: predictor = (left + up) / 2; break;
                case 4: predictor = Paeth(left, up, upLeft); break;
                default:
                    SetError(error, "invalid row filter");
                    return std::nullopt;
                }
                pixels[i] = static_cast<std::uint8_t>(pixels[i] + predictor);
            }

            for (int x = 0; x < width; ++x)
            {
                const std::uint8_t* sample = pixels + static_cast<std::size_t>(x) * pixelBytes; // First channel
                const std::uint16_t value = bytesPerSample == 2 ? static_cast<std::uint16_t>((sample[0] << 8) | sample[1])
                                                                : static_cast<std::uint16_t>(sample[0] * 257);
                image.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] = value;
            }
            std::memcpy(previousRow.data(), pixels, rowBytes);
        }
        return image;
    }

    bool Save(const std::filesystem::path& path, const GrayImage16& image)
    {
        const std::vector<std::uint8_t> bytes = Encode(image);
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return static_cast<bool>(file);
    }

    std::optional<GrayImage16> Load(const std::filesystem::path& path, std::string* error)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            SetError(error, "could not open the file");
            return std::nullopt;
        }
        const std::vector<std::uint8_t> bytes{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
        return Decode(bytes, error);
    }
}
