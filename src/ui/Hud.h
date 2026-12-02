#pragma once

#include "data/HealthData.h"
#include "ui/BodyFigure.h"
#include "world/Components.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace game
{
    // What the HUD shows about the player's state this frame.
    struct HudStatus
    {
        bool crosshair = true;   // Hidden while aiming down the sights
        bool firearm = false;    // Holding one: show its ammunition
        int magazine = 0;        // Rounds in the magazine
        bool chambered = false;  // Plus one in the chamber
        int reserve = 0;         // Loose rounds carried

        bool hasBody = false;    // Has body-part health to show
        HudBody body{};
        float health = 0.0f;     // In all, and the most there can be
        float maxHealth = 0.0f;
        std::uint32_t hits = 0;  // Wounds taken: a change flashes the screen
        bool showHealth = false; // The key to show the body is held
        HudNeeds needs;          // Hunger and thirst
        float useProgress = -1.0f; // Using something: how far along (0..1; negative: nothing is)
        float heading = -1.0f;   // Which way the player faces, in degrees clockwise from north (negative: no compass)
    };

    // The death screen: why, and for how long the player lived.
    struct DeathScreen
    {
        std::string cause;           // "Shot in the head"
        float secondsSinceDeath = 0.0f;
        float secondsSurvived = 0.0f;
        Vector2 mouse{ -1.0f, -1.0f }; // For the buttons under it
    };

    // The screen for having got out: for how long it took.
    struct EscapeScreen
    {
        float secondsSince = 0.0f;
        float secondsTaken = 0.0f;
        Vector2 mouse{ -1.0f, -1.0f };
    };

    // The death screen's buttons: try again (back to the save, or the start
    // with none), and the main menu.
    enum class DeathChoice
    {
        None,
        TryAgain,
        MainMenu
    };

    // Where along a compass strip `halfWidth` pixels to each side of its
    // middle, showing `span` degrees to each side of the way faced, the
    // bearing `bearing` comes: pixels right of the middle, or nothing when
    // it is off the strip. Both in degrees clockwise from north.
    std::optional<float> CompassOffset(float heading, float bearing, float span, float halfWidth);

    // In-game overlay for the player: a compass strip along the top, a
    // crosshair, the interaction prompt for
    // whatever is being looked at, ammunition, the body's health (a figure
    // of the seven body parts, shown while hurt), a red flash when hurt,
    // short feedback messages, and the death screen.
    class Hud
    {
    public:
        // Shows a message for a few seconds, replacing any current one.
        void ShowMessage(std::string text, float seconds = 3.0f);

        void Update(float frameSeconds, const HudStatus& status);

        // `prompt` is empty when there is nothing to interact with.
        // `interactKey` names the key to press, e.g. "E".
        void Draw(const std::string& prompt, const std::string& interactKey, const HudStatus& status) const;

        // Instead of Draw() once the player is dead: the view fades out to
        // the cause of death and the body as it was.
        void DrawDeathScreen(const DeathScreen& death, const HudStatus& status) const;

        // The death screen's buttons appear this long after dying...
        static constexpr float DeathButtonsAfter = 3.0f;
        // ...here (try again, then the main menu).
        static Rectangle DeathButton(int index, Vector2 screen);
        // What a click there chooses.
        static DeathChoice DeathButtonAt(Vector2 point, Vector2 screen);

        // Instead of Draw() once the player has got out: the view fades to
        // black, and one button (the main menu) comes up as on the death screen.
        void DrawEscapeScreen(const EscapeScreen& escape) const;
        static Rectangle EscapeButton(Vector2 screen);

        // Forgets what it last saw (after a save is loaded: the change is not a wound).
        void Reset();

    private:
        std::string message;
        float messageSecondsLeft = 0.0f;

        std::uint32_t lastHits = 0;
        bool seenStatus = false;
        HudStatus lastStatus;
        float bodyHighlight = 0.0f; // Seconds left of showing the body brightly after a change
        float damageFlash = 0.0f;   // 1 just hurt, fading to 0
        float time = 0.0f;          // For the bleeding marks' pulse
    };
}
