#pragma once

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
    };

    // In-game overlay for the player: a crosshair, the interaction prompt for
    // whatever is being looked at, ammunition, and short feedback messages.
    class Hud
    {
    public:
        // Shows a message for a few seconds, replacing any current one.
        void ShowMessage(std::string text, float seconds = 3.0f);

        void Update(float frameSeconds);

        // `prompt` is empty when there is nothing to interact with.
        // `interactKey` names the key to press, e.g. "E".
        void Draw(const std::string& prompt, const std::string& interactKey, const HudStatus& status) const;

    private:
        std::string message;
        float messageSecondsLeft = 0.0f;
    };
}
