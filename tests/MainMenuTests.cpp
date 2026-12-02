#include "TestFramework.h"

#include <cmath>

#include "ui/Hud.h"
#include "ui/MainMenu.h"

#include <string>
#include <vector>

namespace game
{
    namespace
    {
        MenuInput ClickOn(int button)
        {
            MenuInput input;
            const Rectangle bounds = MainMenu::ButtonBounds(button, input.screen);
            input.mouse = { bounds.x + bounds.width * 0.5f, bounds.y + bounds.height * 0.5f };
            input.clicked = true;
            return input;
        }
    }

    TEST_CASE(MainMenuOffersWhatThereIsToGoBackTo)
    {
        MainMenu menu("Test");
        menu.SetOptions(false, false);
        CHECK((menu.Labels() == std::vector<std::string>{ "New game", "Quit" }));
        menu.SetOptions(false, true);
        CHECK((menu.Labels() == std::vector<std::string>{ "Continue", "New game", "Quit" }));
        menu.SetOptions(true, true);
        CHECK((menu.Labels() == std::vector<std::string>{ "Resume", "Load save", "New game", "Quit" }));

        // Chosen with the mouse, or the keys.
        CHECK(menu.Update(ClickOn(0)) == MainMenuChoice::Resume);
        CHECK(menu.Update(ClickOn(1)) == MainMenuChoice::Continue);
        MenuInput down;
        down.down = true;
        menu.Update(down); // From Load save (just clicked) down to Quit
        menu.Update(down);
        MenuInput enter;
        enter.confirm = true;
        CHECK(menu.Update(enter) == MainMenuChoice::Quit);

        // Esc: back into the game under way, or out of the game.
        MenuInput back;
        back.back = true;
        CHECK(menu.Update(back) == MainMenuChoice::Resume);
        menu.SetOptions(false, true);
        CHECK(menu.Update(back) == MainMenuChoice::Quit);
    }

    TEST_CASE(NewGameOverASaveAsksFirst)
    {
        MainMenu menu("Test");
        menu.SetOptions(false, true);
        CHECK(menu.Update(ClickOn(1)) == MainMenuChoice::None); // New game: are you sure?
        CHECK(menu.Confirming() && (menu.Labels() == std::vector<std::string>{ "Start a new game", "Back" }));
        MenuInput enter;
        enter.confirm = true;
        CHECK(menu.Update(enter) == MainMenuChoice::None && !menu.Confirming()); // "Back" is chosen to begin with
        CHECK(menu.Update(ClickOn(1)) == MainMenuChoice::None && menu.Confirming());
        MenuInput back;
        back.back = true;
        CHECK(menu.Update(back) == MainMenuChoice::None && !menu.Confirming()); // Esc leaves the question
        menu.Update(ClickOn(1));
        CHECK(menu.Update(ClickOn(0)) == MainMenuChoice::NewGame && !menu.Confirming());

        // With no save, nothing to lose: straight in.
        menu.SetOptions(false, false);
        CHECK(menu.Update(ClickOn(0)) == MainMenuChoice::NewGame);
    }

    TEST_CASE(MainMenuButtonsAreDownTheLeftAtAnySize)
    {
        // Four buttons at most, one under the other in the left half, all on the screen, growing with the window.
        for (const Vector2 screen : { Vector2{ 960.0f, 540.0f }, Vector2{ 1280.0f, 720.0f }, Vector2{ 1920.0f, 1080.0f }, Vector2{ 2560.0f, 1080.0f } })
        {
            for (int button = 0; button < 4; ++button)
            {
                const Rectangle bounds = MainMenu::ButtonBounds(button, screen);
                CHECK(bounds.x >= 0.0f && bounds.x + bounds.width <= screen.x * 0.5f);
                CHECK(bounds.y >= screen.y * 0.4f && bounds.y + bounds.height <= screen.y);
                CHECK(button == 0 || bounds.y >= MainMenu::ButtonBounds(button - 1, screen).y + MainMenu::ButtonBounds(button - 1, screen).height);
            }
        }
        CHECK(MainMenu::ButtonBounds(0, { 1920.0f, 1080.0f }).width > MainMenu::ButtonBounds(0, { 1280.0f, 720.0f }).width);
    }

    TEST_CASE(DeathScreenButtonsAreSideBySide)
    {
        const Vector2 screen{ 1280.0f, 720.0f };
        const Rectangle again = Hud::DeathButton(0, screen);
        const Rectangle menu = Hud::DeathButton(1, screen);
        CHECK(again.x + again.width < menu.x && again.y == menu.y && menu.y + menu.height < screen.y);
        CHECK(Hud::DeathButtonAt({ again.x + 5.0f, again.y + 5.0f }, screen) == DeathChoice::TryAgain);
        CHECK(Hud::DeathButtonAt({ menu.x + 5.0f, menu.y + 5.0f }, screen) == DeathChoice::MainMenu);
        CHECK(Hud::DeathButtonAt({ 5.0f, 5.0f }, screen) == DeathChoice::None);
    }

    TEST_CASE(CompassShowsWhatLiesEitherSideOfTheWayFaced)
    {
        // Facing north: north in the middle, east off to the right, west to the left, south not on the strip.
        CHECK(std::fabs(*CompassOffset(0.0f, 0.0f, 70.0f, 190.0f)) < 0.01f);
        CHECK(!CompassOffset(0.0f, 90.0f, 70.0f, 190.0f) && !CompassOffset(0.0f, 180.0f, 70.0f, 190.0f));
        CHECK(*CompassOffset(0.0f, 45.0f, 70.0f, 190.0f) > 100.0f && *CompassOffset(0.0f, 315.0f, 70.0f, 190.0f) < -100.0f);
        // Across north: facing 350, 15 degrees is 25 to the right; facing 10, 345 is 25 to the left.
        CHECK(std::fabs(*CompassOffset(350.0f, 15.0f, 70.0f, 190.0f) - 25.0f / 70.0f * 190.0f) < 0.01f);
        CHECK(std::fabs(*CompassOffset(10.0f, 345.0f, 70.0f, 190.0f) + 25.0f / 70.0f * 190.0f) < 0.01f);
    }
}
