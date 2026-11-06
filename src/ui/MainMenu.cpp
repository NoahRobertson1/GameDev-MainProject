#include "ui/MainMenu.h"

#include "core/Input.h"
#include "ui/UiFont.h"

#include <algorithm>
#include <utility>

namespace game
{
    namespace
    {
        constexpr int TitleFontSize = 48;
        constexpr int ButtonFontSize = 26;
        constexpr int NoteFontSize = 18;
        constexpr float ButtonWidth = 280.0f;
        constexpr float ButtonHeight = 52.0f;
        constexpr float ButtonSpacing = 16.0f;

        constexpr Color BackgroundColor{ 22, 26, 24, 255 };
        constexpr Color TitleColor{ 210, 206, 192, 255 };
        constexpr Color NoteColor{ 200, 170, 120, 255 };
        constexpr Color ButtonColor{ 44, 52, 46, 255 };
        constexpr Color ButtonSelectedColor{ 78, 96, 70, 255 };
        constexpr Color ButtonBorderColor{ 120, 130, 110, 255 };
        constexpr Color ButtonTextColor{ 220, 220, 210, 255 };

        // A choice inside the menu itself: leave the "are you sure?" question.
        constexpr MainMenuChoice Back = static_cast<MainMenuChoice>(-1);

        void DrawCentredText(const char* text, int centreX, int y, int fontSize, Color color)
        {
            DrawUiText(text, centreX - MeasureUiText(text, fontSize) / 2, y, fontSize, color);
        }
    }

    MainMenu::MainMenu(std::string title)
        : title(std::move(title))
    {
    }

    void MainMenu::SetOptions(bool inProgress_, bool hasSave_)
    {
        if (inProgress_ != inProgress || hasSave_ != hasSave)
        {
            selected = 0;
            confirming = false;
        }
        inProgress = inProgress_;
        hasSave = hasSave_;
    }

    std::vector<MainMenu::Button> MainMenu::Buttons() const
    {
        if (confirming)
        {
            return { { "Start a new game", MainMenuChoice::NewGame }, { "Back", Back } };
        }
        std::vector<Button> buttons;
        if (inProgress)
        {
            buttons.push_back({ "Resume", MainMenuChoice::Resume });
        }
        if (hasSave)
        {
            buttons.push_back({ inProgress ? "Load save" : "Continue", MainMenuChoice::Continue });
        }
        buttons.push_back({ "New game", MainMenuChoice::NewGame });
        buttons.push_back({ "Quit", MainMenuChoice::Quit });
        return buttons;
    }

    std::vector<std::string> MainMenu::Labels() const
    {
        std::vector<std::string> labels;
        for (const Button& button : Buttons())
        {
            labels.emplace_back(button.label);
        }
        return labels;
    }

    MainMenuChoice MainMenu::Update(const Input& input)
    {
        MenuInput menu;
        menu.up = input.IsPressed(InputAction::MenuUp);
        menu.down = input.IsPressed(InputAction::MenuDown);
        menu.confirm = input.IsPressed(InputAction::MenuConfirm);
        menu.back = input.IsPressed(InputAction::Quit);
        menu.mouse = input.GetMousePosition();
        const Vector2 delta = input.GetMouseDelta();
        menu.mouseMoved = delta.x != 0.0f || delta.y != 0.0f;
        menu.clicked = input.IsPressed(InputAction::UiClick);
        menu.screen = { static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()) };
        return Update(menu);
    }

    MainMenuChoice MainMenu::Update(const MenuInput& input)
    {
        const std::vector<Button> buttons = Buttons();
        const int count = static_cast<int>(buttons.size());
        selected = std::clamp(selected, 0, count - 1);

        MainMenuChoice choice = MainMenuChoice::None;
        if (input.back)
        {
            // Esc: out of the question, back to the game, or out of the game.
            choice = confirming ? Back : inProgress ? MainMenuChoice::Resume : MainMenuChoice::Quit;
        }
        else
        {
            if (input.up)
            {
                selected = (selected + count - 1) % count;
            }
            if (input.down)
            {
                selected = (selected + 1) % count;
            }
            // Only let the mouse change the selection when it actually moves, so a
            // resting cursor does not fight keyboard navigation.
            for (int i = 0; i < count; ++i)
            {
                if (!CheckCollisionPointRec(input.mouse, ButtonBounds(i, input.screen)))
                {
                    continue;
                }
                if (input.mouseMoved || input.clicked)
                {
                    selected = i;
                }
                if (input.clicked)
                {
                    choice = buttons[static_cast<std::size_t>(i)].choice;
                }
            }
            if (choice == MainMenuChoice::None && input.confirm)
            {
                choice = buttons[static_cast<std::size_t>(selected)].choice;
            }
        }

        if (choice == Back)
        {
            confirming = false;
            selected = 0;
            return MainMenuChoice::None;
        }
        if (choice == MainMenuChoice::NewGame && hasSave && !confirming)
        {
            confirming = true; // Sure? The save will be lost
            selected = 1;      // "Back" to begin with
            return MainMenuChoice::None;
        }
        if (choice != MainMenuChoice::None)
        {
            confirming = false;
        }
        return choice;
    }

    void MainMenu::Draw() const
    {
        ClearBackground(BackgroundColor);
        const Vector2 screen{ static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()) };
        const int centreX = GetScreenWidth() / 2;
        const int top = static_cast<int>(ButtonBounds(0, screen).y);
        DrawCentredText(title.c_str(), centreX, top - 140, TitleFontSize, TitleColor);
        if (confirming)
        {
            DrawCentredText("Your saved game will be lost.", centreX, top - 50, NoteFontSize, NoteColor);
        }

        const std::vector<Button> buttons = Buttons();
        for (std::size_t i = 0; i < buttons.size(); ++i)
        {
            const Rectangle bounds = ButtonBounds(static_cast<int>(i), screen);
            const bool isSelected = static_cast<int>(i) == selected;

            DrawRectangleRec(bounds, isSelected ? ButtonSelectedColor : ButtonColor);
            DrawRectangleLinesEx(bounds, isSelected ? 2.0f : 1.0f, ButtonBorderColor);

            const int textY = static_cast<int>(bounds.y + (bounds.height - ButtonFontSize) / 2.0f);
            DrawCentredText(buttons[i].label, centreX, textY, ButtonFontSize, ButtonTextColor);
        }
    }

    Rectangle MainMenu::ButtonBounds(int index, Vector2 screen)
    {
        const float centreX = screen.x / 2.0f;
        const float firstY = screen.y / 2.0f - ButtonHeight;
        return Rectangle{
            centreX - ButtonWidth / 2.0f,
            firstY + static_cast<float>(index) * (ButtonHeight + ButtonSpacing),
            ButtonWidth,
            ButtonHeight,
        };
    }
}
