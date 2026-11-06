#include "ui/BodyFigure.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace game
{
    namespace
    {
        // Body parts: whole, half gone, nearly gone; destroyed parts are black.
        constexpr Color HealthyColor{ 196, 204, 186, 255 };
        constexpr Color HurtColor{ 222, 178, 72, 255 };
        constexpr Color CriticalColor{ 196, 48, 36, 255 };
        constexpr Color DestroyedColor{ 18, 16, 16, 255 };
        constexpr Color BleedingColor{ 200, 20, 20, 255 };
        constexpr Color OutlineColor{ 10, 10, 10, 255 };
        constexpr Color TextColor{ 235, 232, 220, 255 };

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

        constexpr std::array<const char*, BodyPartCount> PartTexts{ "head", "thorax", "stomach", "left arm",
                                                                    "right arm", "left leg", "right leg" };

        Color WithAlpha(Color color, float alpha)
        {
            return { color.r, color.g, color.b, static_cast<unsigned char>(std::clamp(color.a * alpha, 0.0f, 255.0f)) };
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
    }

    Rectangle BodyPartBounds(std::size_t part, float x, float y, float scale)
    {
        const PartShape& shape = Shapes[std::min(part, BodyPartCount - 1)];
        return { x + shape.x * scale, y + shape.y * scale, shape.width * scale, shape.height * scale };
    }

    void DrawBodyFigure(const HudBody& body, float x, float y, float scale, float alpha, float time)
    {
        const float pulse = 0.6f + 0.4f * std::sin(time * 6.0f);
        for (std::size_t i = 0; i < BodyPartCount; ++i)
        {
            const PartShape& shape = Shapes[i];
            const HudBodyPart& part = body[i];
            const Rectangle box = BodyPartBounds(i, x, y, scale);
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

    std::vector<std::pair<std::string, Color>> BodyConditions(const HudBody& body)
    {
        std::vector<std::pair<std::string, Color>> lines;
        for (std::size_t i = 0; i < BodyPartCount; ++i)
        {
            const HudBodyPart& part = body[i];
            if (part.bleeding == Bleeding::Heavy)
            {
                lines.emplace_back(std::format("Heavy bleeding: {}", PartTexts[i]), Color{ 235, 80, 70, 255 });
            }
            else if (part.bleeding == Bleeding::Light)
            {
                lines.emplace_back(std::format("Bleeding: {}", PartTexts[i]), Color{ 225, 130, 110, 255 });
            }
            if (part.fractured)
            {
                lines.emplace_back(std::format("Fracture: {}", PartTexts[i]), TextColor);
            }
            if (part.fraction <= 0.0f)
            {
                lines.emplace_back(std::format("Destroyed: {}", PartTexts[i]), Color{ 160, 156, 150, 255 });
            }
        }
        return lines;
    }

    std::vector<std::pair<std::string, Color>> NeedsConditions(const HudNeeds& needs)
    {
        std::vector<std::pair<std::string, Color>> lines;
        if (!needs.shown)
        {
            return lines;
        }
        constexpr Color Low{ 222, 178, 72, 255 };
        constexpr Color Out{ 225, 120, 90, 255 };
        if (needs.starving || needs.hungry)
        {
            lines.emplace_back(needs.starving ? "Starving" : "Hungry", needs.starving ? Out : Low);
        }
        if (needs.dehydrated || needs.thirsty)
        {
            lines.emplace_back(needs.dehydrated ? "Dehydrated" : "Thirsty", needs.dehydrated ? Out : Low);
        }
        return lines;
    }

    const char* BodyPartText(std::size_t part)
    {
        return PartTexts[std::min(part, BodyPartCount - 1)];
    }
}
