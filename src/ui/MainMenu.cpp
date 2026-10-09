#include "ui/MainMenu.h"

#include "core/Input.h"

#include <utility>

namespace game
{
    namespace
    {
        constexpr int TitleFontSize = 48;
        constexpr int ButtonFontSize = 26;
        constexpr int HintFontSize = 16;
        constexpr float ButtonWidth = 280.0f;
        constexpr float ButtonHeight = 52.0f;
        constexpr float ButtonSpacing = 16.0f;

        constexpr Color BackgroundColor{ 22, 26, 24, 255 };
        constexpr Color TitleColor{ 210, 206, 192, 255 };
        constexpr Color ButtonColor{ 44, 52, 46, 255 };
        constexpr Color ButtonSelectedColor{ 78, 96, 70, 255 };
        constexpr Color ButtonBorderColor{ 120, 130, 110, 255 };
        constexpr Color ButtonTextColor{ 220, 220, 210, 255 };
        constexpr Color HintColor{ 130, 134, 126, 255 };

        void DrawCentredText(const char* text, int centreX, int y, int fontSize, Color color)
        {
            DrawText(text, centreX - MeasureText(text, fontSize) / 2, y, fontSize, color);
        }
    }

    MainMenu::MainMenu(std::string title)
        : title(std::move(title))
    {
    }

    MainMenuChoice MainMenu::Update(const Input& input)
    {
        constexpr int ButtonCount = static_cast<int>(Buttons.size());

        if (input.IsPressed(InputAction::Quit))
        {
            return MainMenuChoice::Quit;
        }

        if (input.IsPressed(InputAction::MenuUp))
        {
            selected = (selected + ButtonCount - 1) % ButtonCount;
        }
        if (input.IsPressed(InputAction::MenuDown))
        {
            selected = (selected + 1) % ButtonCount;
        }

        // Only let the mouse change the selection when it actually moves, so a
        // resting cursor does not fight keyboard navigation.
        const Vector2 mouse = input.GetMousePosition();
        const Vector2 mouseDelta = input.GetMouseDelta();
        const bool mouseMoved = mouseDelta.x != 0.0f || mouseDelta.y != 0.0f;
        const bool clicked = input.IsPressed(InputAction::UiClick);

        for (int i = 0; i < ButtonCount; ++i)
        {
            if (!CheckCollisionPointRec(mouse, ButtonBounds(i)))
            {
                continue;
            }
            if (mouseMoved || clicked)
            {
                selected = i;
            }
            if (clicked)
            {
                return Buttons[static_cast<std::size_t>(i)].choice;
            }
        }

        if (input.IsPressed(InputAction::MenuConfirm))
        {
            return Buttons[static_cast<std::size_t>(selected)].choice;
        }

        return MainMenuChoice::None;
    }

    void MainMenu::Draw() const
    {
        ClearBackground(BackgroundColor);

        const int centreX = GetScreenWidth() / 2;
        DrawCentredText(title.c_str(), centreX, static_cast<int>(ButtonBounds(0).y) - 140, TitleFontSize, TitleColor);

        for (std::size_t i = 0; i < Buttons.size(); ++i)
        {
            const Rectangle bounds = ButtonBounds(static_cast<int>(i));
            const bool isSelected = static_cast<int>(i) == selected;

            DrawRectangleRec(bounds, isSelected ? ButtonSelectedColor : ButtonColor);
            DrawRectangleLinesEx(bounds, isSelected ? 2.0f : 1.0f, ButtonBorderColor);

            const int textY = static_cast<int>(bounds.y + (bounds.height - ButtonFontSize) / 2.0f);
            DrawCentredText(Buttons[i].label, centreX, textY, ButtonFontSize, ButtonTextColor);
        }

        DrawCentredText("Arrow keys or mouse to choose, Enter or click to select, Esc to quit", centreX,
                        GetScreenHeight() - 40, HintFontSize, HintColor);
    }

    Rectangle MainMenu::ButtonBounds(int index)
    {
        const float centreX = static_cast<float>(GetScreenWidth()) / 2.0f;
        const float firstY = static_cast<float>(GetScreenHeight()) / 2.0f;
        return Rectangle{
            centreX - ButtonWidth / 2.0f,
            firstY + static_cast<float>(index) * (ButtonHeight + ButtonSpacing),
            ButtonWidth,
            ButtonHeight,
        };
    }
}
