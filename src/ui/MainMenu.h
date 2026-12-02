#pragma once

#include <raylib.h>

#include <string>
#include <vector>

namespace game
{
    class Input;

    enum class MainMenuChoice
    {
        None,
        Resume,   // Back to the game left for the menu
        Continue, // From the save
        NewGame,  // The region from the start (the save is lost)
        Quit
    };

    // The keys and mouse this frame, as the menu needs them (so it can be
    // driven without a window, in the tests).
    struct MenuInput
    {
        bool up = false;
        bool down = false;
        bool confirm = false;
        bool back = false;  // Esc
        Vector2 mouse{ 0.0f, 0.0f };
        bool mouseMoved = false;
        bool clicked = false;
        Vector2 screen{ 1280.0f, 720.0f };
    };

    // Title screen shown before entering the world, and when leaving it
    // (Esc): a picture of the region at dusk with the Stalker standing in
    // the road (a still, drifting slowly), the title and the buttons down
    // the left. Buttons can be chosen with the mouse or with the keyboard
    // (up/down + Enter). Starting a new game over a save asks first.
    class MainMenu
    {
    public:
        explicit MainMenu(std::string title);

        // The picture behind the menu (a PNG; without one the background is
        // plain). Both need the window: load after it opens, unload before
        // it closes.
        void LoadBackground(const std::string& file);
        void UnloadBackground();

        // How the words look: one of StyleCount() typefaces and sizes (see
        // MainMenu.cpp; --menu-style N tries another).
        void SetStyle(int index);
        static int StyleCount();

        // Which buttons there are: Resume while a game is under way (the
        // player alive), Continue while there is a save.
        void SetOptions(bool inProgress, bool hasSave);

        // Returns the button the player chose this frame, or None.
        MainMenuChoice Update(const Input& input);
        MainMenuChoice Update(const MenuInput& input);

        // Call between BeginDrawing() and EndDrawing().
        void Draw() const;

        // The buttons shown now, and where (for the tests).
        std::vector<std::string> Labels() const;
        static Rectangle ButtonBounds(int index, Vector2 screen);
        bool Confirming() const { return confirming; }

    private:
        struct Button
        {
            const char* label;
            MainMenuChoice choice;
        };

        std::vector<Button> Buttons() const;

        std::string title;
        bool inProgress = false;
        bool hasSave = false;
        bool confirming = false; // A new game was asked for over a save: sure?
        int selected = 0;
        int style = 0;
        Texture2D background{};        // id 0: none
        mutable double shownAt = -1.0; // When it was first drawn (it comes up out of black)
    };
}
