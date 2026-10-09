#pragma once

#include "core/Input.h"
#include "debug/DebugCamera.h"
#include "debug/DebugOverlay.h"
#include "render/Renderer.h"
#include "ui/MainMenu.h"
#include "world/World.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace game
{
    struct ApplicationConfig
    {
        int windowWidth = 1280;
        int windowHeight = 720;
        std::string windowTitle = "GameDev-MainProject";

        // Simulation always advances in steps of this size, independent of the
        // frame rate, so gameplay and AI behave the same on every machine.
        double fixedTimeStep = 1.0 / 60.0;

        // Exit automatically after this many frames (0 = run until closed).
        // Used by the automated smoke tests.
        std::uint64_t quitAfterFrames = 0;

        // Start directly in the world instead of on the main menu.
        bool skipMainMenu = false;
    };

    // Top-level screens. Only one is active at a time.
    enum class GameState
    {
        MainMenu, // Title screen; the world is not simulated
        Playing   // In the world
    };

    std::string_view ToString(GameState state);

    // Owns the window and the main loop: input, the active game state,
    // fixed-step simulation and rendering.
    class Application
    {
    public:
        explicit Application(ApplicationConfig config);

        // Runs until the window is closed or Quit is chosen from the main
        // menu. Returns the process exit code.
        int Run();

    private:
        void HandleGlobalInput();
        void UpdateMainMenu();
        void UpdatePlaying(float frameSeconds);
        void ChangeState(GameState next);

        void Simulate(float frameSeconds);
        void Render(float frameSeconds);

        ApplicationConfig config;

        Input input;
        World world;
        Renderer renderer;
        DebugCamera camera;
        DebugOverlay overlay;
        MainMenu mainMenu;

        GameState state = GameState::MainMenu;
        bool sceneBuilt = false; // The world is built the first time Play is chosen

        double accumulator = 0.0;
        std::uint64_t simulationTicks = 0;
        bool quitRequested = false;
    };
}
