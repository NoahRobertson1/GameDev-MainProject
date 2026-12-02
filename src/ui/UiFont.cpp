#include "ui/UiFont.h"

#include "core/AssetPaths.h"
#include "core/Log.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>

namespace game
{
    namespace
    {
        constexpr int SmallestSize = 8;
        constexpr int LargestSize = 160; // Bigger sizes are drawn from this one, scaled

        struct UiFonts
        {
            std::optional<std::string> file; // Not looked for yet; "": none found
            std::unordered_map<int, Font> sizes;
            std::unordered_map<std::string, std::string> faceFiles; // By name; "": not found
            std::unordered_map<std::string, Font> faces;            // By "name:size"
        };

        UiFonts& Fonts()
        {
            static UiFonts fonts;
            return fonts;
        }

        const std::string& FontFile()
        {
            UiFonts& fonts = Fonts();
            if (!fonts.file)
            {
                fonts.file = "";
                const std::array<std::filesystem::path, 5> candidates{
                    Assets::Path("fonts/ui.ttf"),
                    "C:/Windows/Fonts/arial.ttf",
                    "/usr/share/fonts/truetype/msttcorefonts/Arial.ttf",
                    "/Library/Fonts/Arial.ttf",
                    "/System/Library/Fonts/Supplemental/Arial.ttf",
                };
                for (const std::filesystem::path& candidate : candidates)
                {
                    std::error_code error;
                    if (std::filesystem::is_regular_file(candidate, error))
                    {
                        fonts.file = candidate.string();
                        Log::Info("Interface font: {}", *fonts.file);
                        break;
                    }
                }
                if (fonts.file->empty())
                {
                    Log::Warning("No Arial (or assets/fonts/ui.ttf) found; text is drawn in raylib's pixel font");
                }
            }
            return *fonts.file;
        }

        // The font for this size, or nullptr to use raylib's own.
        const Font* FontFor(int size)
        {
            if (FontFile().empty() || !IsWindowReady())
            {
                return nullptr;
            }
            size = std::clamp(size, SmallestSize, LargestSize);
            UiFonts& fonts = Fonts();
            if (const auto found = fonts.sizes.find(size); found != fonts.sizes.end())
            {
                return found->second.texture.id != 0 ? &found->second : nullptr;
            }
            const Font& font = fonts.sizes.emplace(size, LoadFontEx(FontFile().c_str(), size, nullptr, 0)).first->second;
            if (font.texture.id == 0)
            {
                return nullptr; // Tried once; raylib's own from now on
            }
            SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
            return &font;
        }
    }

    namespace
    {
        // Another typeface at this size, or nullptr where there is none.
        const Font* FaceFor(const char* face, int size)
        {
            if (face == nullptr || !IsWindowReady())
            {
                return nullptr;
            }
            UiFonts& fonts = Fonts();
            auto file = fonts.faceFiles.find(face);
            if (file == fonts.faceFiles.end())
            {
                file = fonts.faceFiles.emplace(face, "").first;
                const std::array<std::filesystem::path, 4> candidates{
                    Assets::Path(std::string("fonts/") + face),
                    std::filesystem::path("C:/Windows/Fonts") / face,
                    std::filesystem::path("/usr/share/fonts/truetype/msttcorefonts") / face,
                    std::filesystem::path("/Library/Fonts") / face,
                };
                for (const std::filesystem::path& candidate : candidates)
                {
                    std::error_code error;
                    if (std::filesystem::is_regular_file(candidate, error))
                    {
                        file->second = candidate.string();
                        break;
                    }
                }
                if (file->second.empty())
                {
                    Log::Warning("No font \"{}\" found; the interface's own is used instead", face);
                }
            }
            if (file->second.empty())
            {
                return nullptr;
            }
            size = std::clamp(size, SmallestSize, LargestSize);
            const std::string key = std::string(face) + ":" + std::to_string(size);
            if (const auto found = fonts.faces.find(key); found != fonts.faces.end())
            {
                return found->second.texture.id != 0 ? &found->second : nullptr;
            }
            const Font& font = fonts.faces.emplace(key, LoadFontEx(file->second.c_str(), size, nullptr, 0)).first->second;
            if (font.texture.id == 0)
            {
                return nullptr;
            }
            SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
            return &font;
        }
    }

    void DrawFaceText(const char* face, const char* text, int x, int y, int size, float spacing, Color colour)
    {
        const Font* font = FaceFor(face, size);
        font = font != nullptr ? font : FontFor(size);
        if (font != nullptr)
        {
            DrawTextEx(*font, text, { static_cast<float>(x), static_cast<float>(y) }, static_cast<float>(size), spacing, colour);
        }
        else
        {
            DrawText(text, x, y, size, colour);
        }
    }

    int MeasureFaceText(const char* face, const char* text, int size, float spacing)
    {
        const Font* font = FaceFor(face, size);
        font = font != nullptr ? font : FontFor(size);
        return font != nullptr ? static_cast<int>(MeasureTextEx(*font, text, static_cast<float>(size), spacing).x + 0.5f) : MeasureText(text, size);
    }

    void DrawUiText(const char* text, int x, int y, int size, Color colour)
    {
        if (const Font* font = FontFor(size))
        {
            DrawTextEx(*font, text, { static_cast<float>(x), static_cast<float>(y) }, static_cast<float>(size), 0.0f, colour);
        }
        else
        {
            DrawText(text, x, y, size, colour);
        }
    }

    int MeasureUiText(const char* text, int size)
    {
        if (const Font* font = FontFor(size))
        {
            return static_cast<int>(MeasureTextEx(*font, text, static_cast<float>(size), 0.0f).x + 0.5f);
        }
        return MeasureText(text, size);
    }

    void UnloadUiFonts()
    {
        for (auto& [size, font] : Fonts().sizes)
        {
            if (font.texture.id != 0)
            {
                UnloadFont(font);
            }
        }
        Fonts().sizes.clear();
        for (auto& [key, font] : Fonts().faces)
        {
            if (font.texture.id != 0)
            {
                UnloadFont(font);
            }
        }
        Fonts().faces.clear();
    }
}
