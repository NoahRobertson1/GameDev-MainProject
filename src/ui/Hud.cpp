#include "ui/Hud.h"

#include "ui/UiFont.h"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <utility>
#include <vector>

namespace game
{
    namespace
    {
        constexpr int PromptFontSize = 20;
        constexpr int MessageFontSize = 20;
        constexpr int AmmoFontSize = 22;
        constexpr int AmmoLabelFontSize = 12;
        constexpr int ConditionFontSize = 14;
        constexpr int Margin = 24;
        constexpr float MessageFadeSeconds = 0.5f;
        constexpr float BodyHighlightSeconds = 5.0f; // The body shows brightly this long after it changes...
        constexpr float BodyDimAlpha = 0.8f;         // ...then dimmer while still hurt
        constexpr float BodyScale = 1.15f;           // The figure's size at 720 lines
        constexpr float DamageFlashSeconds = 0.6f;

        constexpr Color CrosshairColor{ 235, 235, 225, 200 };
        constexpr Color CrosshairShadow{ 0, 0, 0, 120 };
        constexpr Color PromptColor{ 235, 232, 220, 255 };
        constexpr Color KeyBackground{ 30, 30, 28, 190 };
        constexpr Color TextShadow{ 0, 0, 0, 160 };
        constexpr Color BleedingColor{ 200, 20, 20, 255 };

        Color WithAlpha(Color color, float alpha)
        {
            return { color.r, color.g, color.b, static_cast<unsigned char>(std::clamp(color.a * alpha, 0.0f, 255.0f)) };
        }

        void DrawShadowedText(const char* text, int x, int y, int fontSize, Color color)
        {
            DrawUiText(text, x + 1, y + 1, fontSize, Color{ TextShadow.r, TextShadow.g, TextShadow.b,
                                                          static_cast<unsigned char>(TextShadow.a * color.a / 255) });
            DrawUiText(text, x, y, fontSize, color);
        }

        bool Hurt(const HudStatus& status)
        {
            return !NeedsConditions(status.needs).empty() ||
                   std::any_of(status.body.begin(), status.body.end(), [](const HudBodyPart& part) {
                       return part.fraction < 1.0f || part.bleeding != Bleeding::None || part.fractured;
                   });
        }

        bool Changed(const HudStatus& a, const HudStatus& b)
        {
            for (std::size_t i = 0; i < BodyPartCount; ++i)
            {
                const HudBodyPart& x = a.body[i];
                const HudBodyPart& y = b.body[i];
                if (x.bleeding != y.bleeding || x.fractured != y.fractured || (x.fraction <= 0.0f) != (y.fraction <= 0.0f))
                {
                    return true;
                }
            }
            return a.hits != b.hits || a.needs.hungry != b.needs.hungry || a.needs.starving != b.needs.starving ||
                   a.needs.thirsty != b.needs.thirsty || a.needs.dehydrated != b.needs.dehydrated;
        }

        // A red glow round the edges of the screen.
        void DrawEdgeGlow(Color color, float alpha)
        {
            if (alpha <= 0.0f)
            {
                return;
            }
            const int width = GetScreenWidth();
            const int height = GetScreenHeight();
            const int band = height / 4;
            const Color edge = WithAlpha(color, alpha);
            const Color clear = WithAlpha(color, 0.0f);
            DrawRectangleGradientV(0, 0, width, band, edge, clear);
            DrawRectangleGradientV(0, height - band, width, band, clear, edge);
            DrawRectangleGradientH(0, 0, band, height, edge, clear);
            DrawRectangleGradientH(width - band, 0, band, height, clear, edge);
        }
    }

    void Hud::ShowMessage(std::string text, float seconds)
    {
        message = std::move(text);
        messageSecondsLeft = seconds;
    }

    void Hud::Update(float frameSeconds, const HudStatus& status)
    {
        messageSecondsLeft = std::max(0.0f, messageSecondsLeft - frameSeconds);
        time += frameSeconds;
        bodyHighlight = std::max(0.0f, bodyHighlight - frameSeconds);
        damageFlash = std::max(0.0f, damageFlash - frameSeconds / DamageFlashSeconds);
        if (status.hasBody)
        {
            if (seenStatus && status.hits > lastStatus.hits)
            {
                damageFlash = 1.0f;
            }
            if (seenStatus && Changed(status, lastStatus))
            {
                bodyHighlight = BodyHighlightSeconds;
            }
            lastStatus = status;
            seenStatus = true;
        }
    }

    std::optional<float> CompassOffset(float heading, float bearing, float span, float halfWidth)
    {
        const float turn = std::remainder(bearing - heading, 360.0f); // -180..180: right of the way faced is positive
        if (std::fabs(turn) > span)
        {
            return std::nullopt;
        }
        return turn / span * halfWidth;
    }

    void Hud::Draw(const std::string& prompt, const std::string& interactKey, const HudStatus& status) const
    {
        const int centreX = GetScreenWidth() / 2;
        const int centreY = GetScreenHeight() / 2;

        DrawEdgeGlow(BleedingColor, 0.45f * damageFlash * damageFlash);

        if (status.heading >= 0.0f)
        {
            // The compass: a strip along the top showing what lies 70 degrees to each side of the way
            // faced, a tick every 15 degrees, a letter at each of the eight points, fading at its ends.
            constexpr float Span = 70.0f;
            constexpr float HalfWidth = 190.0f;
            constexpr int Top = 16;
            constexpr int LetterSize = 18;
            constexpr int SmallLetterSize = 13;
            // A dark band behind it, fading out to each side, so that it reads against a bright sky.
            const int bandHalf = static_cast<int>(HalfWidth) + 30;
            const Color dark{ 0, 0, 0, 95 };
            const Color clear{ 0, 0, 0, 0 };
            DrawRectangleGradientH(centreX - bandHalf, Top - 5, bandHalf, LetterSize + 16, clear, dark);
            DrawRectangleGradientH(centreX, Top - 5, bandHalf, LetterSize + 16, dark, clear);
            static constexpr std::array<const char*, 8> Points{ "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
            for (int bearing = 0; bearing < 360; bearing += 15)
            {
                const std::optional<float> offset = CompassOffset(status.heading, static_cast<float>(bearing), Span, HalfWidth);
                if (!offset)
                {
                    continue;
                }
                const float fade = std::clamp((1.0f - std::fabs(*offset) / HalfWidth) * 3.0f, 0.0f, 1.0f);
                const int x = centreX + static_cast<int>(std::lround(*offset));
                if (bearing % 45 == 0)
                {
                    const bool cardinal = bearing % 90 == 0;
                    const char* letter = Points[static_cast<std::size_t>(bearing / 45)];
                    const int size = cardinal ? LetterSize : SmallLetterSize;
                    const auto alpha = static_cast<unsigned char>((cardinal ? 255.0f : 200.0f) * fade);
                    DrawShadowedText(letter, x - MeasureUiText(letter, size) / 2, Top + (LetterSize - size) / 2, size,
                                     Color{ PromptColor.r, PromptColor.g, PromptColor.b, alpha });
                }
                else
                {
                    DrawRectangle(x, Top + 6, 1, 7, Color{ PromptColor.r, PromptColor.g, PromptColor.b, static_cast<unsigned char>(160.0f * fade) });
                }
            }
            // The way faced: a small mark under the middle of the strip.
            DrawRectangle(centreX - 1, Top + LetterSize + 3, 2, 6, Color{ PromptColor.r, PromptColor.g, PromptColor.b, 235 });
        }

        // A small dot: enough to aim at things without cluttering the view.
        // Aiming uses the rifle's own sights instead.
        if (status.crosshair)
        {
            DrawCircle(centreX + 1, centreY + 1, 2.5f, CrosshairShadow);
            DrawCircle(centreX, centreY, 2.0f, CrosshairColor);
        }

        if (status.useProgress >= 0.0f)
        {
            // Using something: a thin bar filling under the middle of the view.
            constexpr int BarWidth = 120;
            constexpr int BarHeight = 4;
            const int x = centreX - BarWidth / 2;
            const int y = centreY + 36;
            DrawRectangle(x - 1, y - 1, BarWidth + 2, BarHeight + 2, Color{ 0, 0, 0, 140 });
            DrawRectangle(x, y, static_cast<int>(static_cast<float>(BarWidth) * std::clamp(status.useProgress, 0.0f, 1.0f)), BarHeight,
                          CrosshairColor);
        }

        if (status.firearm)
        {
            // Bottom right: "4 + 1" (magazine + chamber) over the loose rounds carried.
            const std::string loaded = status.chambered ? std::format("{} + 1", status.magazine) : std::to_string(status.magazine);
            const std::string reserve = std::format("{} spare", status.reserve);
            const int loadedWidth = MeasureUiText(loaded.c_str(), AmmoFontSize);
            const int reserveWidth = MeasureUiText(reserve.c_str(), AmmoLabelFontSize);
            const int right = GetScreenWidth() - Margin;
            const int bottom = GetScreenHeight() - Margin;
            DrawShadowedText(loaded.c_str(), right - loadedWidth, bottom - AmmoFontSize - AmmoLabelFontSize - 4, AmmoFontSize,
                             PromptColor);
            DrawShadowedText(reserve.c_str(), right - reserveWidth, bottom - AmmoLabelFontSize, AmmoLabelFontSize,
                             Color{ PromptColor.r, PromptColor.g, PromptColor.b, 190 });
        }

        // Bottom left: the body, while hurt (brightly for a while after a
        // change) or while its key is held, with the total and what is wrong.
        if (status.hasBody)
        {
            const bool hurt = Hurt(status);
            float alpha = 0.0f;
            if (status.showHealth || bodyHighlight > 0.0f)
            {
                alpha = status.showHealth ? 1.0f : std::max(BodyDimAlpha, std::min(1.0f, bodyHighlight / 0.5f));
            }
            else if (hurt)
            {
                alpha = BodyDimAlpha;
            }
            if (alpha > 0.0f)
            {
                const float scale = std::max(0.75f, static_cast<float>(GetScreenHeight()) / 720.0f) * BodyScale;
                const float x = static_cast<float>(Margin);
                const float y = static_cast<float>(GetScreenHeight() - Margin) - BodyFigureHeight * scale;
                std::vector<std::pair<std::string, Color>> lines = BodyConditions(status.body);
                for (auto& line : NeedsConditions(status.needs))
                {
                    lines.push_back(std::move(line));
                }
                const std::string total = std::format("{:.0f} / {:.0f}", std::ceil(status.health), status.maxHealth);

                // A dark panel behind it all, so it reads over a bright view.
                int textWidth = MeasureUiText(total.c_str(), AmmoFontSize);
                for (const auto& [text, colour] : lines)
                {
                    textWidth = std::max(textWidth, MeasureUiText(text.c_str(), ConditionFontSize));
                }
                const int textX = static_cast<int>(x + (BodyFigureWidth + 12.0f) * scale);
                const float textHeight = static_cast<float>(AmmoFontSize + 6 + static_cast<int>(lines.size()) * (ConditionFontSize + 4));
                const float panelTop = std::min(y, y + BodyFigureHeight * scale - textHeight) - 8.0f;
                const Rectangle panel{ x - 8.0f, panelTop, static_cast<float>(textX + textWidth) - x + 16.0f,
                                       y + BodyFigureHeight * scale + 8.0f - panelTop };
                DrawRectangleRounded(panel, 0.08f, 6, WithAlpha(Color{ 0, 0, 0, 110 }, alpha));
                DrawBodyFigure(status.body, x, y, scale, alpha, time);

                int textY = static_cast<int>(y + BodyFigureHeight * scale) - ConditionFontSize;
                for (auto line = lines.rbegin(); line != lines.rend(); ++line)
                {
                    DrawShadowedText(line->first.c_str(), textX, textY, ConditionFontSize, WithAlpha(line->second, alpha));
                    textY -= ConditionFontSize + 4;
                }
                DrawShadowedText(total.c_str(), textX, textY - 6, AmmoFontSize, WithAlpha(PromptColor, alpha));
            }
        }

        if (!prompt.empty())
        {
            // [E] Open door
            const int keyWidth = MeasureUiText(interactKey.c_str(), PromptFontSize) + 12;
            const int textWidth = MeasureUiText(prompt.c_str(), PromptFontSize);
            const int totalWidth = keyWidth + 8 + textWidth;
            const int x = centreX - totalWidth / 2;
            const int y = centreY + 28;

            DrawRectangle(x, y - 4, keyWidth, PromptFontSize + 8, KeyBackground);
            DrawRectangleLines(x, y - 4, keyWidth, PromptFontSize + 8, PromptColor);
            DrawUiText(interactKey.c_str(), x + 6, y, PromptFontSize, PromptColor);
            DrawShadowedText(prompt.c_str(), x + keyWidth + 8, y, PromptFontSize, PromptColor);
        }

        if (messageSecondsLeft > 0.0f && !message.empty())
        {
            const float alpha = std::min(1.0f, messageSecondsLeft / MessageFadeSeconds);
            const Color color{ PromptColor.r, PromptColor.g, PromptColor.b, static_cast<unsigned char>(255.0f * alpha) };
            const int width = MeasureUiText(message.c_str(), MessageFontSize);
            DrawShadowedText(message.c_str(), centreX - width / 2, GetScreenHeight() - 90, MessageFontSize, color);
        }
    }

    void Hud::DrawDeathScreen(const DeathScreen& death, const HudStatus& status) const
    {
        // The view darkens as the body falls, then the screen goes nearly black.
        const auto phase = [&](float from, float to) {
            const float t = std::clamp((death.secondsSinceDeath - from) / (to - from), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        };
        const int width = GetScreenWidth();
        const int height = GetScreenHeight();
        DrawEdgeGlow(Color{ 90, 0, 0, 255 }, 0.7f * (1.0f - phase(2.5f, 4.0f)));
        DrawRectangle(0, 0, width, height, WithAlpha(BLACK, 0.92f * phase(1.0f, 3.5f)));

        const float text = phase(2.5f, 3.5f);
        if (text <= 0.0f)
        {
            return;
        }
        const float scale = static_cast<float>(height) / 720.0f;
        const int titleSize = static_cast<int>(56.0f * scale);
        const int lineSize = static_cast<int>(22.0f * scale);
        const int smallSize = static_cast<int>(18.0f * scale);
        int y = static_cast<int>(static_cast<float>(height) * 0.2f);

        const auto centred = [&](const std::string& line, int size, Color color) {
            DrawShadowedText(line.c_str(), (width - MeasureUiText(line.c_str(), size)) / 2, y, size, WithAlpha(color, text));
            y += size + static_cast<int>(12.0f * scale);
        };
        centred("YOU DIED", titleSize, Color{ 210, 40, 32, 255 });
        centred(death.cause, lineSize, PromptColor);
        const int seconds = static_cast<int>(death.secondsSurvived);
        centred(std::format("Survived {}:{:02}", seconds / 60, seconds % 60), smallSize, Color{ 170, 166, 158, 255 });

        // The body as it was when it gave out.
        if (status.hasBody)
        {
            const float bodyScale = 1.4f * scale;
            DrawBodyFigure(status.body, (static_cast<float>(width) - BodyFigureWidth * bodyScale) * 0.5f, static_cast<float>(y) + 16.0f * scale,
                     bodyScale, text, time);
            y += static_cast<int>((BodyFigureHeight + 40.0f) * bodyScale);
        }

        // Buttons, once the rest has faded in.
        if (death.secondsSinceDeath >= DeathButtonsAfter)
        {
            const Vector2 screen{ static_cast<float>(width), static_cast<float>(height) };
            const int size = static_cast<int>(20.0f * scale);
            for (int i = 0; i < 2; ++i)
            {
                const Rectangle bounds = DeathButton(i, screen);
                const bool hovered = CheckCollisionPointRec(death.mouse, bounds);
                DrawRectangleRec(bounds, hovered ? Color{ 78, 96, 70, 230 } : Color{ 44, 52, 46, 200 });
                DrawRectangleLinesEx(bounds, 1.0f, Color{ 120, 130, 110, 200 });
                const char* label = i == 0 ? "Try again" : "Main menu";
                DrawUiText(label, static_cast<int>(bounds.x + (bounds.width - static_cast<float>(MeasureUiText(label, size))) * 0.5f),
                           static_cast<int>(bounds.y + (bounds.height - static_cast<float>(size)) * 0.5f), size, PromptColor);
            }
        }
    }

    void Hud::DrawEscapeScreen(const EscapeScreen& escape) const
    {
        const auto phase = [&](float from, float to) {
            const float t = std::clamp((escape.secondsSince - from) / (to - from), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        };
        const int width = GetScreenWidth();
        const int height = GetScreenHeight();
        DrawRectangle(0, 0, width, height, WithAlpha(BLACK, phase(0.0f, 2.5f)));
        const float text = phase(2.0f, 3.0f);
        if (text <= 0.0f)
        {
            return;
        }
        const float scale = static_cast<float>(height) / 720.0f;
        int y = static_cast<int>(static_cast<float>(height) * 0.36f);
        const auto centred = [&](const std::string& line, int size, Color color) {
            DrawShadowedText(line.c_str(), (width - MeasureUiText(line.c_str(), size)) / 2, y, size, WithAlpha(color, text));
            y += size + static_cast<int>(12.0f * scale);
        };
        centred("YOU GOT OUT", static_cast<int>(56.0f * scale), Color{ 214, 208, 190, 255 });
        const int seconds = static_cast<int>(escape.secondsTaken);
        centred(std::format("{}:{:02}", seconds / 60, seconds % 60), static_cast<int>(18.0f * scale), Color{ 170, 166, 158, 255 });
        if (escape.secondsSince >= DeathButtonsAfter)
        {
            const Rectangle bounds = EscapeButton({ static_cast<float>(width), static_cast<float>(height) });
            const int size = static_cast<int>(20.0f * scale);
            const bool hovered = CheckCollisionPointRec(escape.mouse, bounds);
            DrawRectangleRec(bounds, hovered ? Color{ 78, 96, 70, 230 } : Color{ 44, 52, 46, 200 });
            DrawRectangleLinesEx(bounds, 1.0f, Color{ 120, 130, 110, 200 });
            const char* label = "Main menu";
            DrawUiText(label, static_cast<int>(bounds.x + (bounds.width - static_cast<float>(MeasureUiText(label, size))) * 0.5f),
                       static_cast<int>(bounds.y + (bounds.height - static_cast<float>(size)) * 0.5f), size, PromptColor);
        }
    }

    Rectangle Hud::EscapeButton(Vector2 screen)
    {
        const float scale = screen.y / 720.0f;
        const float width = 180.0f * scale;
        return { (screen.x - width) * 0.5f, screen.y * 0.82f, width, 40.0f * scale };
    }

    Rectangle Hud::DeathButton(int index, Vector2 screen)
    {
        const float scale = screen.y / 720.0f;
        const float width = 180.0f * scale;
        const float height = 40.0f * scale;
        const float gap = 20.0f * scale;
        const float left = screen.x * 0.5f - width - gap * 0.5f + static_cast<float>(index) * (width + gap);
        return { left, screen.y * 0.82f, width, height };
    }

    DeathChoice Hud::DeathButtonAt(Vector2 point, Vector2 screen)
    {
        if (CheckCollisionPointRec(point, DeathButton(0, screen)))
        {
            return DeathChoice::TryAgain;
        }
        if (CheckCollisionPointRec(point, DeathButton(1, screen)))
        {
            return DeathChoice::MainMenu;
        }
        return DeathChoice::None;
    }

    void Hud::Reset()
    {
        seenStatus = false;
        damageFlash = 0.0f;
        bodyHighlight = 0.0f;
        message.clear();
        messageSecondsLeft = 0.0f;
    }
}
