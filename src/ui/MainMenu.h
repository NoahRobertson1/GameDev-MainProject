#pragma once

#include <raylib.h>

#include <array>
#include <string>

namespace game
{
    class Input;

    enum class MainMenuChoice
    {
        None,
        Play,
        Quit
    };

    // Title screen shown before entering the world. Buttons can be chosen with
    // the mouse or with the keyboard (up/down + Enter).
    class MainMenu
    {
    public:
        explicit MainMenu(std::string title);

        // Returns the button the player chose this frame, or None.
        MainMenuChoice Update(const Input& input);

        // Call between BeginDrawing() and EndDrawing().
        void Draw() const;

    private:
        struct Button
        {
            const char* label;
            MainMenuChoice choice;
        };

        static constexpr std::array<Button, 2> Buttons{ {
            { "Play Game", MainMenuChoice::Play },
            { "Quit", MainMenuChoice::Quit },
        } };

        // Laid out from the current window size, so it follows window resizes.
        static Rectangle ButtonBounds(int index);

        std::string title;
        int selected = 0;
    };
}
