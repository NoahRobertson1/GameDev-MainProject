#include "ui/Hud.h"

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

        // Body parts: whole, half gone, nearly gone; destroyed parts are black.
        constexpr Color HealthyColor{ 196, 204, 186, 255 };
        constexpr Color HurtColor{ 222, 178, 72, 255 };
        constexpr Color CriticalColor{ 196, 48, 36, 255 };
        constexpr Color DestroyedColor{ 18, 16, 16, 255 };
        constexpr Color BleedingColor{ 200, 20, 20, 255 };
        constexpr Color OutlineColor{ 10, 10, 10, 255 };

        // The body figure, seen from behind (the left arm on the left), in
        // units of a 60 x 122 box.
        struct PartShape
        {
            float x, y, width, height;
            bool round; // The head
        };
        constexpr std::array<PartShape, BodyPartCount> Shapes{ {
            { 21.0f, 0.0f, 18.0f, 18.0f, true },   // Head
            { 17.0f, 21.0f, 26.0f, 31.0f, false }, // Thorax
            { 18.0f, 54.0f, 24.0f, 20.0f, false }, // Stomach
            { 4.0f, 22.0f, 11.0f, 46.0f, false },  // Left arm
            { 45.0f, 22.0f, 11.0f, 46.0f, false }, // Right arm
            { 17.0f, 76.0f, 12.0f, 46.0f, false }, // Left leg
            { 31.0f, 76.0f, 12.0f, 46.0f, false }, // Right leg
        } };
        constexpr float FigureWidth = 60.0f;
        constexpr float FigureHeight = 122.0f;

        constexpr std::array<const char*, BodyPartCount> PartNames{ "head", "thorax", "stomach", "left arm",
                                                                    "right arm", "left leg", "right leg" };

        Color WithAlpha(Color color, float alpha)
        {
            return { color.r, color.g, color.b, static_cast<unsigned char>(std::clamp(color.a * alpha, 0.0f, 255.0f)) };
        }

        void DrawShadowedText(const char* text, int x, int y, int fontSize, Color color)
        {
            DrawText(text, x + 1, y + 1, fontSize, Color{ TextShadow.r, TextShadow.g, TextShadow.b,
                                                          static_cast<unsigned char>(TextShadow.a * color.a / 255) });
            DrawText(text, x, y, fontSize, color);
        }

        Color PartColor(const HudBodyPart& part)
        {
            if (part.fraction <= 0.0f)
            {
                return DestroyedColor;
            }
            const float f = std::clamp(part.fraction, 0.0f, 1.0f);
            return f >= 0.5f ? ColorLerp(HurtColor, HealthyColor, (f - 0.5f) * 2.0f) : ColorLerp(CriticalColor, HurtColor, f * 2.0f);
        }

        bool Hurt(const HudStatus& status)
        {
            return std::any_of(status.body.begin(), status.body.end(), [](const HudBodyPart& part) {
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
            return a.hits != b.hits;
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

    void Hud::DrawBody(const HudStatus& status, float x, float y, float scale, float alpha) const
    {
        const float pulse = 0.6f + 0.4f * std::sin(time * 6.0f);
        for (std::size_t i = 0; i < BodyPartCount; ++i)
        {
            const PartShape& shape = Shapes[i];
            const HudBodyPart& part = status.body[i];
            const Rectangle box{ x + shape.x * scale, y + shape.y * scale, shape.width * scale, shape.height * scale };
            const Color fill = WithAlpha(PartColor(part), alpha);
            const Color outline = WithAlpha(part.fraction <= 0.0f ? CriticalColor : OutlineColor, alpha);
            if (shape.round)
            {
                const Vector2 centre{ box.x + box.width * 0.5f, box.y + box.height * 0.5f };
                DrawCircleV(centre, box.width * 0.5f, fill);
                DrawCircleLinesV(centre, box.width * 0.5f, outline);
            }
            else
            {
                DrawRectangleRounded(box, 0.35f, 4, fill);
                DrawRectangleRoundedLinesEx(box, 0.35f, 4, std::max(1.0f, scale), outline);
            }

            // A broken bone: a white crack across the limb.
            if (part.fractured)
            {
                const Vector2 from{ box.x + box.width * 0.15f, box.y + box.height * 0.45f };
                const Vector2 middle{ box.x + box.width * 0.6f, box.y + box.height * 0.52f };
                const Vector2 to{ box.x + box.width * 0.85f, box.y + box.height * 0.6f };
                const Vector2 bend{ box.x + box.width * 0.45f, box.y + box.height * 0.56f };
                for (const auto& [colour, width] : { std::pair{ OutlineColor, 3.5f }, std::pair{ Color{ 245, 245, 240, 255 }, 1.6f } })
                {
                    DrawLineEx(from, bend, width * scale, WithAlpha(colour, alpha));
                    DrawLineEx(bend, middle, width * scale, WithAlpha(colour, alpha));
                    DrawLineEx(middle, to, width * scale, WithAlpha(colour, alpha));
                }
            }
            // Bleeding: a pulsing drop on the part (bigger for a heavy bleed).
            if (part.bleeding != Bleeding::None)
            {
                const float radius = (part.bleeding == Bleeding::Heavy ? 4.5f : 3.0f) * scale;
                const Vector2 centre{ box.x + box.width * 0.5f, box.y + box.height * (shape.round ? 0.5f : 0.3f) };
                DrawCircleV(centre, radius + scale, WithAlpha(OutlineColor, alpha));
                DrawCircleV(centre, radius, WithAlpha(BleedingColor, alpha * pulse));
            }
        }
    }

    void Hud::Draw(const std::string& prompt, const std::string& interactKey, const HudStatus& status) const
    {
        const int centreX = GetScreenWidth() / 2;
        const int centreY = GetScreenHeight() / 2;

        DrawEdgeGlow(BleedingColor, 0.45f * damageFlash * damageFlash);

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
                const float y = static_cast<float>(GetScreenHeight() - Margin) - FigureHeight * scale;
                std::vector<std::pair<std::string, Color>> lines;
                for (std::size_t i = 0; i < BodyPartCount; ++i)
                {
                    const HudBodyPart& part = status.body[i];
                    if (part.bleeding == Bleeding::Heavy)
                    {
                        lines.emplace_back(std::format("Heavy bleeding: {}", PartNames[i]), Color{ 235, 80, 70, 255 });
                    }
                    else if (part.bleeding == Bleeding::Light)
                    {
                        lines.emplace_back(std::format("Bleeding: {}", PartNames[i]), Color{ 225, 130, 110, 255 });
                    }
                    if (part.fractured)
                    {
                        lines.emplace_back(std::format("Fracture: {}", PartNames[i]), PromptColor);
                    }
                    if (part.fraction <= 0.0f)
                    {
                        lines.emplace_back(std::format("Destroyed: {}", PartNames[i]), Color{ 160, 156, 150, 255 });
                    }
                }
                const std::string total = std::format("{:.0f} / {:.0f}", std::ceil(status.health), status.maxHealth);

                // A dark panel behind it all, so it reads over a bright view.
                int textWidth = MeasureText(total.c_str(), AmmoFontSize);
                for (const auto& [text, colour] : lines)
                {
                    textWidth = std::max(textWidth, MeasureText(text.c_str(), ConditionFontSize));
                }
                const int textX = static_cast<int>(x + (FigureWidth + 12.0f) * scale);
                const float textHeight = static_cast<float>(AmmoFontSize + 6 + static_cast<int>(lines.size()) * (ConditionFontSize + 4));
                const float panelTop = std::min(y, y + FigureHeight * scale - textHeight) - 8.0f;
                const Rectangle panel{ x - 8.0f, panelTop, static_cast<float>(textX + textWidth) - x + 16.0f,
                                       y + FigureHeight * scale + 8.0f - panelTop };
                DrawRectangleRounded(panel, 0.08f, 6, WithAlpha(Color{ 0, 0, 0, 110 }, alpha));
                DrawBody(status, x, y, scale, alpha);

                int textY = static_cast<int>(y + FigureHeight * scale) - ConditionFontSize;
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
            DrawShadowedText(line.c_str(), (width - MeasureText(line.c_str(), size)) / 2, y, size, WithAlpha(color, text));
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
            DrawBody(status, (static_cast<float>(width) - FigureWidth * bodyScale) * 0.5f, static_cast<float>(y) + 16.0f * scale,
                     bodyScale, text);
            y += static_cast<int>((FigureHeight + 40.0f) * bodyScale);
        }
        centred("[Enter] Try again        [Esc] Main menu", smallSize, PromptColor);
    }
}
