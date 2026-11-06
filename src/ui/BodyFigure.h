#pragma once

#include "data/HealthData.h"
#include "world/Components.h"

#include <raylib.h>

#include <array>
#include <string>
#include <utility>
#include <vector>

namespace game
{
    // One body part as the HUD and the inventory show it.
    struct HudBodyPart
    {
        float fraction = 1.0f;   // Health left, 0..1...
        float health = 0.0f;     // ...of this much
        float maxHealth = 0.0f;
        Bleeding bleeding = Bleeding::None;
        bool fractured = false;
    };

    using HudBody = std::array<HudBodyPart, BodyPartCount>;

    // Hunger and thirst as the HUD and the inventory show them.
    struct HudNeeds
    {
        bool shown = false;      // The person has them
        float energy = 100.0f;   // 0..100
        float hydration = 100.0f;
        bool hungry = false;     // Low...
        bool starving = false;   // ...or out
        bool thirsty = false;
        bool dehydrated = false;
    };

    // The figure of the body: seven parts seen from behind (the left arm on
    // the left), in units of a box this big, placed at x, y and drawn
    // `scale` times bigger.
    inline constexpr float BodyFigureWidth = 60.0f;
    inline constexpr float BodyFigureHeight = 122.0f;

    // Where a part is drawn.
    Rectangle BodyPartBounds(std::size_t part, float x, float y, float scale);

    // Each part coloured by its health (destroyed parts black), a crack
    // across a broken limb and a drop pulsing on a bleeding part (`time` in
    // seconds drives the pulse).
    void DrawBodyFigure(const HudBody& body, float x, float y, float scale, float alpha, float time);

    // What is wrong, a line each, coloured to suit: "Heavy bleeding: left leg".
    std::vector<std::pair<std::string, Color>> BodyConditions(const HudBody& body);
    // ...and from hunger and thirst: "Thirsty".
    std::vector<std::pair<std::string, Color>> NeedsConditions(const HudNeeds& needs);

    // A part's name as a line of text uses it: "left arm".
    const char* BodyPartText(std::size_t part);
}
