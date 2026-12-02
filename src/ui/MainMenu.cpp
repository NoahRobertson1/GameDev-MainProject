#include "ui/MainMenu.h"

#include "core/Input.h"
#include "ui/UiFont.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <utility>

namespace game
{
    namespace
    {
        // Sizes at 720 lines; everything grows with the window.
        constexpr float NoteFontSize = 16.0f;

        // How the words look. The typefaces are the system's (see DrawFaceText); sizes are at 720 lines, and
        // the spacing is extra room between letters, as a share of the size.
        struct MenuStyle
        {
            const char* titleFace;
            float titleSize;
            float titleSpacing;
            const char* buttonFace;
            float buttonSize;
            float buttonSpacing;
            bool capitals; // The title and the buttons in capital letters
        };
        constexpr std::array<MenuStyle, 5> Styles{ {
            { "pala.ttf", 38.0f, 0.34f, "pala.ttf", 19.0f, 0.08f, true },             // 0: Palatino, spaced capitals
            { "segoeuil.ttf", 40.0f, 0.36f, "segoeuil.ttf", 19.0f, 0.1f, true },      // 1: Segoe UI Light, spaced capitals
            { "bahnschrift.ttf", 36.0f, 0.3f, "bahnschrift.ttf", 18.0f, 0.1f, true }, // 2: Bahnschrift (road-sign letters)
            { "constan.ttf", 42.0f, 0.04f, "constan.ttf", 20.0f, 0.02f, false },      // 3: Constantia, as written
            { "times.ttf", 38.0f, 0.34f, "times.ttf", 19.0f, 0.1f, true },            // 4: Times, spaced capitals
        } };

        std::string Shown(const std::string& text, bool capitals)
        {
            std::string shown = text;
            if (capitals)
            {
                std::transform(shown.begin(), shown.end(), shown.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            }
            return shown;
        }
        constexpr float ButtonWidth = 300.0f;
        constexpr float ButtonHeight = 40.0f;
        constexpr float ButtonSpacing = 4.0f;
        constexpr float LeftMargin = 96.0f;   // Where the title and the buttons start
        constexpr float ButtonsTop = 0.5f;    // The first button's top, as a share of the screen's height
        constexpr float FadeInSeconds = 1.6f; // Up out of black, the first time

        constexpr Color BackgroundColor{ 14, 17, 20, 255 };
        constexpr Color TitleColor{ 222, 220, 210, 255 };
        constexpr Color RuleColor{ 222, 220, 210, 90 };
        constexpr Color NoteColor{ 214, 170, 120, 255 };
        constexpr Color ButtonSelectedColor{ 255, 255, 255, 22 };
        constexpr Color MarkerColor{ 200, 96, 62, 255 }; // The bar beside the chosen button
        constexpr Color ButtonTextColor{ 172, 178, 180, 255 };
        constexpr Color ButtonSelectedTextColor{ 240, 238, 228, 255 };
        constexpr Color Shade{ 6, 8, 11, 255 };

        float ScaleOf(Vector2 screen)
        {
            return std::clamp(std::min(screen.y / 720.0f, screen.x / 1280.0f), 0.6f, 3.0f);
        }

        int FontSize(float size, float scale)
        {
            return std::max(10, static_cast<int>(std::lround(size * scale)));
        }

        // A choice inside the menu itself: leave the "are you sure?" question.
        constexpr MainMenuChoice Back = static_cast<MainMenuChoice>(-1);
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

    void MainMenu::LoadBackground(const std::string& file)
    {
        UnloadBackground();
        background = LoadTexture(file.c_str());
        if (background.id != 0)
        {
            SetTextureFilter(background, TEXTURE_FILTER_BILINEAR);
        }
    }

    void MainMenu::SetStyle(int index)
    {
        style = std::clamp(index, 0, StyleCount() - 1);
    }

    int MainMenu::StyleCount()
    {
        return static_cast<int>(Styles.size());
    }

    void MainMenu::UnloadBackground()
    {
        if (background.id != 0)
        {
            UnloadTexture(background);
        }
        background = {};
    }

    void MainMenu::Draw() const
    {
        ClearBackground(BackgroundColor);
        const Vector2 screen{ static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()) };
        const float scale = ScaleOf(screen);
        const double now = GetTime();
        if (shownAt < 0.0)
        {
            shownAt = now;
        }

        if (background.id != 0)
        {
            // The picture fills the screen (cropped, never stretched), a little larger than it needs to be,
            // and drifts very slowly: in and out, and from side to side.
            const float time = static_cast<float>(now);
            const float zoom = 1.05f + 0.02f * std::sin(time * 0.07f);
            const float fit = std::max(screen.x / static_cast<float>(background.width), screen.y / static_cast<float>(background.height)) * zoom;
            const float width = static_cast<float>(background.width) * fit;
            const float height = static_cast<float>(background.height) * fit;
            const float slackX = (width - screen.x) * 0.5f;
            const float slackY = (height - screen.y) * 0.5f;
            const Rectangle to{ -slackX + slackX * 0.6f * std::sin(time * 0.045f), -slackY + slackY * 0.5f * std::sin(time * 0.06f + 1.3f),
                                width, height };
            DrawTexturePro(background, { 0.0f, 0.0f, static_cast<float>(background.width), static_cast<float>(background.height) }, to,
                           { 0.0f, 0.0f }, 0.0f, WHITE);

            // Dark down the left, where the words are, and along the top and bottom edges.
            const int w = static_cast<int>(screen.x);
            const int h = static_cast<int>(screen.y);
            DrawRectangleGradientH(0, 0, static_cast<int>(screen.x * 0.6f), h, Fade(Shade, 0.82f), Fade(Shade, 0.0f));
            DrawRectangleGradientV(0, 0, w, static_cast<int>(screen.y * 0.22f), Fade(Shade, 0.6f), Fade(Shade, 0.0f));
            DrawRectangleGradientV(0, h - static_cast<int>(screen.y * 0.3f), w, static_cast<int>(screen.y * 0.3f), Fade(Shade, 0.0f),
                                   Fade(Shade, 0.75f));
        }

        const int left = static_cast<int>(LeftMargin * scale);
        const int top = static_cast<int>(ButtonBounds(0, screen).y);
        const MenuStyle& look = Styles[static_cast<std::size_t>(style)];
        const int titleSize = FontSize(look.titleSize, scale);
        const float titleSpacing = look.titleSpacing * static_cast<float>(titleSize);
        const int titleY = top - static_cast<int>(64.0f * scale) - titleSize;
        const std::string shownTitle = Shown(title, look.capitals);
        DrawFaceText(look.titleFace, shownTitle.c_str(), left + 2, titleY + 2, titleSize, titleSpacing, Fade(BLACK, 0.6f));
        DrawFaceText(look.titleFace, shownTitle.c_str(), left, titleY, titleSize, titleSpacing, TitleColor);
        DrawRectangle(left, titleY + titleSize + static_cast<int>(16.0f * scale), static_cast<int>(48.0f * scale),
                      std::max(1, static_cast<int>(1.5f * scale)), RuleColor);
        if (confirming)
        {
            DrawUiText("Your saved game will be lost.", left, top - static_cast<int>(34.0f * scale), FontSize(NoteFontSize, scale), NoteColor);
        }

        const std::vector<Button> buttons = Buttons();
        const int buttonSize = FontSize(look.buttonSize, scale);
        const float buttonSpacing = look.buttonSpacing * static_cast<float>(buttonSize);
        for (std::size_t i = 0; i < buttons.size(); ++i)
        {
            const Rectangle bounds = ButtonBounds(static_cast<int>(i), screen);
            const bool isSelected = static_cast<int>(i) == selected;
            if (isSelected)
            {
                DrawRectangleGradientH(static_cast<int>(bounds.x), static_cast<int>(bounds.y), static_cast<int>(bounds.width),
                                       static_cast<int>(bounds.height), ButtonSelectedColor, Fade(ButtonSelectedColor, 0.0f));
                DrawRectangleRec({ bounds.x, bounds.y, std::max(2.0f, 3.0f * scale), bounds.height }, MarkerColor);
            }
            const int textX = static_cast<int>(bounds.x + (isSelected ? 22.0f : 16.0f) * scale);
            const int textY = static_cast<int>(bounds.y + (bounds.height - static_cast<float>(buttonSize)) / 2.0f);
            const std::string label = Shown(buttons[i].label, look.capitals);
            DrawFaceText(look.buttonFace, label.c_str(), textX + 1, textY + 1, buttonSize, buttonSpacing, Fade(BLACK, 0.6f));
            DrawFaceText(look.buttonFace, label.c_str(), textX, textY, buttonSize, buttonSpacing,
                         isSelected ? ButtonSelectedTextColor : ButtonTextColor);
        }

        // Up out of black, the first time it is shown.
        const float shown = static_cast<float>(now - shownAt);
        if (shown < FadeInSeconds)
        {
            const float left01 = 1.0f - shown / FadeInSeconds;
            DrawRectangle(0, 0, static_cast<int>(screen.x), static_cast<int>(screen.y), Fade(BLACK, left01 * left01));
        }
    }

    Rectangle MainMenu::ButtonBounds(int index, Vector2 screen)
    {
        const float scale = ScaleOf(screen);
        return Rectangle{
            (LeftMargin - 16.0f) * scale,
            std::round(screen.y * ButtonsTop) + static_cast<float>(index) * (ButtonHeight + ButtonSpacing) * scale,
            ButtonWidth * scale,
            ButtonHeight * scale,
        };
    }
}
