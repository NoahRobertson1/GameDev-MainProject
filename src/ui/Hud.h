#pragma once

#include "data/HealthData.h"
#include "world/Components.h"

#include <array>
#include <cstdint>
#include <string>

namespace game
{
    // One body part as the HUD shows it.
    struct HudBodyPart
    {
        float fraction = 1.0f;   // Health left, 0..1
        Bleeding bleeding = Bleeding::None;
        bool fractured = false;
    };

    // What the HUD shows about the player's state this frame.
    struct HudStatus
    {
        bool crosshair = true;   // Hidden while aiming down the sights
        bool firearm = false;    // Holding one: show its ammunition
        int magazine = 0;        // Rounds in the magazine
        bool chambered = false;  // Plus one in the chamber
        int reserve = 0;         // Loose rounds carried

        bool hasBody = false;    // Has body-part health to show
        std::array<HudBodyPart, BodyPartCount> body{};
        float health = 0.0f;     // In all, and the most there can be
        float maxHealth = 0.0f;
        std::uint32_t hits = 0;  // Wounds taken: a change flashes the screen
        bool showHealth = false; // The key to show the body is held
    };

    // The death screen: why, and for how long the player lived.
    struct DeathScreen
    {
        std::string cause;           // "Shot in the head"
        float secondsSinceDeath = 0.0f;
        float secondsSurvived = 0.0f;
    };

    // In-game overlay for the player: a crosshair, the interaction prompt for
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

    private:
        void DrawBody(const HudStatus& status, float x, float y, float scale, float alpha) const;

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
