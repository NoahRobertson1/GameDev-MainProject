#include "ui/Hud.h"

#include <raylib.h>

#include <algorithm>
#include <format>
#include <utility>

namespace game
{
    namespace
    {
        constexpr int PromptFontSize = 20;
        constexpr int MessageFontSize = 20;
        constexpr int AmmoFontSize = 22;
        constexpr int AmmoLabelFontSize = 12;
        constexpr int Margin = 24;
        constexpr float MessageFadeSeconds = 0.5f;

        constexpr Color CrosshairColor{ 235, 235, 225, 200 };
        constexpr Color CrosshairShadow{ 0, 0, 0, 120 };
        constexpr Color PromptColor{ 235, 232, 220, 255 };
        constexpr Color KeyBackground{ 30, 30, 28, 190 };
        constexpr Color TextShadow{ 0, 0, 0, 160 };

        void DrawShadowedText(const char* text, int x, int y, int fontSize, Color color)
        {
            DrawText(text, x + 1, y + 1, fontSize, Color{ TextShadow.r, TextShadow.g, TextShadow.b,
                                                          static_cast<unsigned char>(TextShadow.a * color.a / 255) });
            DrawText(text, x, y, fontSize, color);
        }
    }

    void Hud::ShowMessage(std::string text, float seconds)
    {
        message = std::move(text);
        messageSecondsLeft = seconds;
    }

    void Hud::Update(float frameSeconds)
    {
        messageSecondsLeft = std::max(0.0f, messageSecondsLeft - frameSeconds);
    }

    void Hud::Draw(const std::string& prompt, const std::string& interactKey, const HudStatus& status) const
    {
        const int centreX = GetScreenWidth() / 2;
        const int centreY = GetScreenHeight() / 2;

        // A small dot: enough to aim at things without cluttering the view.
        // Aiming uses the rifle's own sights instead.
        if (status.crosshair)
        {
            DrawCircle(centreX + 1, centreY + 1, 2.5f, CrosshairShadow);
            DrawCircle(centreX, centreY, 2.0f, CrosshairColor);
        }

        if (status.firearm)
        {
            // Bottom right: "4 + 1" (magazine + chamber) over the loose rounds carried.
            const std::string loaded = status.chambered ? std::format("{} + 1", status.magazine) : std::to_string(status.magazine);
            const std::string reserve = std::format("{} spare", status.reserve);
            const int loadedWidth = MeasureText(loaded.c_str(), AmmoFontSize);
            const int reserveWidth = MeasureText(reserve.c_str(), AmmoLabelFontSize);
            const int right = GetScreenWidth() - Margin;
            const int bottom = GetScreenHeight() - Margin;
            DrawShadowedText(loaded.c_str(), right - loadedWidth, bottom - AmmoFontSize - AmmoLabelFontSize - 4, AmmoFontSize,
                             PromptColor);
            DrawShadowedText(reserve.c_str(), right - reserveWidth, bottom - AmmoLabelFontSize, AmmoLabelFontSize,
                             Color{ PromptColor.r, PromptColor.g, PromptColor.b, 190 });
        }

        if (!prompt.empty())
        {
            // [E] Open door
            const int keyWidth = MeasureText(interactKey.c_str(), PromptFontSize) + 12;
            const int textWidth = MeasureText(prompt.c_str(), PromptFontSize);
            const int totalWidth = keyWidth + 8 + textWidth;
            const int x = centreX - totalWidth / 2;
            const int y = centreY + 28;

            DrawRectangle(x, y - 4, keyWidth, PromptFontSize + 8, KeyBackground);
            DrawRectangleLines(x, y - 4, keyWidth, PromptFontSize + 8, PromptColor);
            DrawText(interactKey.c_str(), x + 6, y, PromptFontSize, PromptColor);
            DrawShadowedText(prompt.c_str(), x + keyWidth + 8, y, PromptFontSize, PromptColor);
        }

        if (messageSecondsLeft > 0.0f && !message.empty())
        {
            const float alpha = std::min(1.0f, messageSecondsLeft / MessageFadeSeconds);
            const Color color{ PromptColor.r, PromptColor.g, PromptColor.b, static_cast<unsigned char>(255.0f * alpha) };
            const int width = MeasureText(message.c_str(), MessageFontSize);
            DrawShadowedText(message.c_str(), centreX - width / 2, GetScreenHeight() - 90, MessageFontSize, color);
        }
    }
}
