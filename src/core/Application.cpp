#include "core/Application.h"

#include "core/Log.h"
#include "interaction/Interaction.h"
#include "world/TestScene.h"

#include <raylib.h>

#include <algorithm>
#include <cmath>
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
                unsigned int flags = FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT;
                if (!config.uncappedFrameRate)
                {
                    flags |= FLAG_VSYNC_HINT;
                }
                SetConfigFlags(flags);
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

        if (config.uncappedFrameRate)
        {
            SetTargetFPS(0);
            Log::Info("Benchmark mode: V-Sync and frame cap disabled");
        }
        else
        {
            const int refreshRate = GetMonitorRefreshRate(GetCurrentMonitor());
            SetTargetFPS(refreshRate > 0 ? refreshRate : FallbackTargetFps);
        }

        // GPU resources must be released while the window still exists, so the
        // renderer is destroyed when this guard leaves scope (before `window`).
        renderer.emplace(TestSceneGroundHeight);
        struct RendererScope
        {
            std::optional<Renderer>& renderer;
            ~RendererScope() { renderer.reset(); }
        } rendererScope{ renderer };

        Log::Info("Entering state {}", ToString(state));
        if (config.skipMainMenu)
        {
            ChangeState(GameState::Playing);
        }

        std::uint64_t frame = 0;
        while (!WindowShouldClose() && !quitRequested)
        {
            const float unclampedFrameSeconds = GetFrameTime();
            const float frameSeconds = std::min(unclampedFrameSeconds, MaxFrameSeconds);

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
            if (state == GameState::Playing && frame > 0)
            {
                RecordFrameTime(unclampedFrameSeconds);
            }

            ++frame;
            if (config.quitAfterFrames > 0 && frame >= config.quitAfterFrames)
            {
                Log::Info("Reached the requested {} frames; exiting", config.quitAfterFrames);
                break;
            }
        }

        if (sessionFrameTimes.frames > 0)
        {
            const double average = sessionFrameTimes.totalSeconds / static_cast<double>(sessionFrameTimes.frames);
            Log::Info("Frame times while playing: average {:.2f} ms ({:.0f} fps), worst {:.2f} ms, over {} frames",
                      average * 1000.0, 1.0 / average, sessionFrameTimes.worstSeconds * 1000.0f, sessionFrameTimes.frames);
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

        if (input.IsPressed(InputAction::CycleLodMode))
        {
            renderer->CycleLodMode();
        }

        if (input.IsPressed(InputAction::ToggleShadows))
        {
            renderer->ToggleShadows();
        }

        if (input.IsPressed(InputAction::ToggleFlyCamera))
        {
            flyCamera = !flyCamera;
            if (flyCamera)
            {
                const Camera3D eye = PlayerCamera(world, player, playerSettings, 1.0f);
                camera.SetPose(eye.position, eye.target);
            }
            Log::Info("Camera: {}", flyCamera ? "fly (debug)" : "player");
        }

        Vector2 mouseDelta = input.GetMouseDelta();
        if (skipNextMouseLook)
        {
            mouseDelta = { 0.0f, 0.0f };
            skipNextMouseLook = false;
        }

        playerCommand = {};
        if (flyCamera)
        {
            camera.Update(input, frameSeconds);
        }
        else if (PlayerController* controller = world.Players().Get(player))
        {
            ApplyLook(*controller, mouseDelta, playerSettings);
            playerCommand.forward = input.Axis(InputAction::MoveBackward, InputAction::MoveForward);
            playerCommand.right = input.Axis(InputAction::MoveLeft, InputAction::MoveRight);
            playerCommand.run = input.IsDown(InputAction::MoveFast);
            playerCommand.crouch = input.IsDown(InputAction::Crouch);
            if (input.IsPressed(InputAction::Interact))
            {
                interactRequested = true;
            }
        }

        Simulate(frameSeconds);

        // What is the player looking at right now? (For the on-screen prompt.)
        interactionPrompt.clear();
        if (!flyCamera)
        {
            if (const PlayerController* controller = world.Players().Get(player))
            {
                const EntityID target = FindInteractionTarget(world, collision, EyePosition(world, player, playerSettings),
                                                              LookDirection(*controller));
                interactionPrompt = InteractionPrompt(world, target);
            }
        }
        hud.Update(frameSeconds);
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
            EnableCursor();
        }

        if (next == GameState::Playing)
        {
            if (!sceneBuilt)
            {
                BuildTestScene(world);
                sceneBuilt = true;
                player = world.FindPlayer();
                collision.SetGround(TestSceneGroundHeight);
                collision.Rebuild(world);
                Log::Info("Test scene built with {} entities ({} collision shapes)", world.EntityCount(),
                          collision.ShapeCount());
            }

            // Time spent in the menu must not be caught up on when play resumes.
            accumulator = 0.0;
            interactRequested = false;
            DisableCursor(); // Mouse-look
            skipNextMouseLook = true;
        }

        state = next;
    }

    void Application::RecordFrameTime(float unclampedFrameSeconds)
    {
        constexpr double ReportIntervalSeconds = 3.0;

        for (FrameTimes* times : { &periodFrameTimes, &sessionFrameTimes })
        {
            ++times->frames;
            times->totalSeconds += unclampedFrameSeconds;
            times->worstSeconds = std::max(times->worstSeconds, unclampedFrameSeconds);
        }

        if (config.uncappedFrameRate && periodFrameTimes.totalSeconds >= ReportIntervalSeconds)
        {
            const double average = periodFrameTimes.totalSeconds / static_cast<double>(periodFrameTimes.frames);
            Log::Info("Perf: average {:.2f} ms ({:.0f} fps), worst {:.2f} ms, {:.2f} M triangles (incl. shadows), LOD {}, shadows {}",
                      average * 1000.0, 1.0 / average, periodFrameTimes.worstSeconds * 1000.0f,
                      static_cast<double>(lastFrameTriangles) / 1e6, ToString(renderer->GetLodMode()),
                      renderer->ShadowsEnabled() ? "on" : "off");
            periodFrameTimes = {};
        }
    }

    void Application::Simulate(float frameSeconds)
    {
        accumulator += frameSeconds;
        while (accumulator >= config.fixedTimeStep)
        {
            SimulateStep(static_cast<float>(config.fixedTimeStep));
            accumulator -= config.fixedTimeStep;
            ++simulationTicks;
        }
    }

    void Application::SimulateStep(float stepSeconds)
    {
        world.Update(stepSeconds);
        UpdateInteractables(world, stepSeconds);
        collision.Rebuild(world); // Doors may have moved

        if (player == InvalidEntity)
        {
            return;
        }

        UpdatePlayer(world, player, collision, playerCommand, playerSettings, stepSeconds);

        if (interactRequested)
        {
            interactRequested = false;
            if (const PlayerController* controller = world.Players().Get(player))
            {
                const EntityID target = FindInteractionTarget(world, collision, EyePosition(world, player, playerSettings),
                                                              LookDirection(*controller));
                if (target != InvalidEntity)
                {
                    const std::string feedback = Interact(world, target);
                    if (!feedback.empty())
                    {
                        hud.ShowMessage(feedback);
                    }
                }
            }
        }
    }

    Camera3D Application::ActiveCamera() const
    {
        if (flyCamera || player == InvalidEntity)
        {
            return camera.GetCamera();
        }
        // Blend between the last two simulation steps so movement looks smooth at any frame rate.
        const float alpha = static_cast<float>(accumulator / config.fixedTimeStep);
        return PlayerCamera(world, player, playerSettings, alpha);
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
        {
            const Camera3D view = ActiveCamera();
            const RenderStats renderStats = renderer->Render(world, view);

            if (!flyCamera)
            {
                hud.Draw(interactionPrompt, "E");
            }
            lastFrameTriangles = renderStats.triangles + renderStats.shadowTriangles;

            if (overlay.IsVisible())
            {
                DebugStats stats;
                stats.fps = GetFPS();
                stats.frameMilliseconds = frameSeconds * 1000.0f;
                stats.simulationTicks = simulationTicks;
                stats.simulationSeconds = world.GetSimulationTime();
                stats.entityCount = world.EntityCount();
                stats.renderableCount = world.Renderables().Size() + world.ModelRenderables().Size();
                stats.cameraPosition = view.position;
                stats.flyCamera = flyCamera;
                if (const PlayerController* controller = world.Players().Get(player))
                {
                    stats.playerSpeed = std::sqrt(controller->velocity.x * controller->velocity.x +
                                                  controller->velocity.z * controller->velocity.z);
                    stats.playerGrounded = controller->grounded;
                    stats.playerCrouched = controller->crouchBlend > 0.5f;
                    stats.playerFootsteps = controller->footsteps;
                }
                stats.modelInstances = renderStats.modelInstances;
                stats.instancesPerLod = renderStats.instancesPerLod;
                stats.triangles = renderStats.triangles;
                stats.drawCalls = renderStats.drawCalls;
                stats.lodMode = ToString(renderer->GetLodMode());
                stats.shadows = renderStats.shadows;
                stats.shadowCasters = renderStats.shadowCasters;
                stats.shadowTriangles = renderStats.shadowTriangles;
                stats.shadowDrawCalls = renderStats.shadowDrawCalls;
                overlay.Draw(stats);
            }
            break;
        }
        }

        EndDrawing();
    }
}
