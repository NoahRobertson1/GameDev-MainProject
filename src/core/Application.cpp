#include "core/Application.h"

#include "core/Log.h"
#include "world/TestScene.h"

#include <raylib.h>

#include <algorithm>
#include <utility>

namespace game
{
    namespace
    {
        // Longest frame the simulation will try to catch up on. Prevents a
        // long stall (breakpoint, window drag) from triggering hundreds of ticks.
        constexpr float MaxFrameSeconds = 0.25f;

        constexpr int MinWindowWidth = 640;
        constexpr int MinWindowHeight = 360;
        constexpr int FallbackTargetFps = 60;

        // Opens the raylib window and guarantees it is closed again, even if an
        // exception escapes the main loop.
        class WindowScope
        {
        public:
            explicit WindowScope(const ApplicationConfig& config)
            {
                SetConfigFlags(static_cast<unsigned int>(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT));
                InitWindow(config.windowWidth, config.windowHeight, config.windowTitle.c_str());
            }

            ~WindowScope()
            {
                if (IsWindowReady())
                {
                    CloseWindow();
                }
            }

            WindowScope(const WindowScope&) = delete;
            WindowScope& operator=(const WindowScope&) = delete;
        };
    }

    std::string_view ToString(GameState state)
    {
        switch (state)
        {
        case GameState::MainMenu:
            return "MainMenu";
        case GameState::Playing:
            return "Playing";
        }
        return "Unknown";
    }

    Application::Application(ApplicationConfig config)
        : config(std::move(config)),
          camera({ 0.0f, 2.0f, 16.0f }, { 4.0f, 1.5f, -6.0f }),
          mainMenu(this->config.windowTitle)
    {
    }

    int Application::Run()
    {
        Log::Info("Starting {} (raylib {})", config.windowTitle, RAYLIB_VERSION);

        WindowScope window(config);
        if (!IsWindowReady())
        {
            Log::Error("Failed to create the game window");
            return 1;
        }

        SetWindowMinSize(MinWindowWidth, MinWindowHeight);
        SetExitKey(KEY_NULL); // Quitting goes through the input map instead

        const int refreshRate = GetMonitorRefreshRate(GetCurrentMonitor());
        SetTargetFPS(refreshRate > 0 ? refreshRate : FallbackTargetFps);

        Log::Info("Entering state {}", ToString(state));
        if (config.skipMainMenu)
        {
            ChangeState(GameState::Playing);
        }

        std::uint64_t frame = 0;
        while (!WindowShouldClose() && !quitRequested)
        {
            const float frameSeconds = std::min(GetFrameTime(), MaxFrameSeconds);

            HandleGlobalInput();
            switch (state)
            {
            case GameState::MainMenu:
                UpdateMainMenu();
                break;
            case GameState::Playing:
                UpdatePlaying(frameSeconds);
                break;
            }
            Render(frameSeconds);

            ++frame;
            if (config.quitAfterFrames > 0 && frame >= config.quitAfterFrames)
            {
                Log::Info("Reached the requested {} frames; exiting", config.quitAfterFrames);
                break;
            }
        }

        Log::Info("Shutting down in state {} after {} frames and {} simulation ticks ({:.2f} s simulated)",
                  ToString(state), frame, simulationTicks, world.GetSimulationTime());
        return 0;
    }

    void Application::HandleGlobalInput()
    {
        if (input.IsPressed(InputAction::ToggleFullscreen))
        {
            ToggleBorderlessWindowed();
        }
    }

    void Application::UpdateMainMenu()
    {
        switch (mainMenu.Update(input))
        {
        case MainMenuChoice::Play:
            ChangeState(GameState::Playing);
            break;
        case MainMenuChoice::Quit:
            quitRequested = true;
            break;
        case MainMenuChoice::None:
            break;
        }
    }

    void Application::UpdatePlaying(float frameSeconds)
    {
        if (input.IsPressed(InputAction::Quit))
        {
            ChangeState(GameState::MainMenu);
            return;
        }

        if (input.IsPressed(InputAction::ToggleDebugOverlay))
        {
            overlay.Toggle();
        }

        camera.Update(input, frameSeconds);
        Simulate(frameSeconds);
    }

    void Application::ChangeState(GameState next)
    {
        if (next == state)
        {
            return;
        }

        Log::Info("State {} -> {}", ToString(state), ToString(next));

        if (state == GameState::Playing)
        {
            camera.ReleaseCursor();
        }

        if (next == GameState::Playing)
        {
            if (!sceneBuilt)
            {
                BuildTestScene(world);
                sceneBuilt = true;
                Log::Info("Test scene built with {} entities", world.EntityCount());
            }

            // Time spent in the menu must not be caught up on when play resumes.
            accumulator = 0.0;
        }

        state = next;
    }

    void Application::Simulate(float frameSeconds)
    {
        accumulator += frameSeconds;
        while (accumulator >= config.fixedTimeStep)
        {
            world.Update(static_cast<float>(config.fixedTimeStep));
            accumulator -= config.fixedTimeStep;
            ++simulationTicks;
        }
    }

    void Application::Render(float frameSeconds)
    {
        BeginDrawing();

        switch (state)
        {
        case GameState::MainMenu:
            mainMenu.Draw();
            break;

        case GameState::Playing:
            renderer.Render(world, camera.GetCamera());

            if (overlay.IsVisible())
            {
                DebugStats stats;
                stats.fps = GetFPS();
                stats.frameMilliseconds = frameSeconds * 1000.0f;
                stats.simulationTicks = simulationTicks;
                stats.simulationSeconds = world.GetSimulationTime();
                stats.entityCount = world.EntityCount();
                stats.renderableCount = world.Renderables().Size();
                stats.cameraPosition = camera.GetCamera().position;
                overlay.Draw(stats);
            }
            break;
        }

        EndDrawing();
    }
}
