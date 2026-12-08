#include "core/Application.h"

#include "audio/SoundBank.h"
#include "ai/Behaviour.h"
#include "ai/CharacterSounds.h"
#include "ai/Director.h"
#include "ai/Groups.h"
#include "ai/EnemyLoader.h"
#include "ai/Perception.h"
#include "ai/Stalker.h"
#include "animation/Animator.h"
#include "animation/CharacterAnimation.h"
#include "animation/HitZones.h"
#include "animation/Humanoid.h"
#include "animation/Ragdoll.h"
#include "combat/Ballistics.h"
#include "combat/CombatLoader.h"
#include "combat/Firearms.h"
#include "combat/PracticeTargets.h"
#include "combat/SpentCases.h"
#include "core/AssetPaths.h"
#include "core/Log.h"
#include "data/InteractionTuning.h"
#include "health/BodyHealth.h"
#include "health/HealthLoader.h"
#include "health/Needs.h"
#include "interaction/Interaction.h"
#include "items/Inventory.h"
#include "items/ItemLoader.h"
#include "items/ItemUse.h"
#include "items/Items.h"
#include "save/SaveGame.h"
#include "navigation/NavAgent.h"
#include "player/PlayerBody.h"
#include "ui/UiFont.h"
#include "world/HitMesh.h"
#include "world/RegionBuilder.h"
#include "world/RegionGeometry.h"
#include "world/RegionLoader.h"

#include <raylib.h>

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace game
{
    namespace
    {
        constexpr float DebugSprintSpeed = 30.0f; // Metres per second while the debug sprint key is held (a run is about 5)
        // Longest frame the simulation will try to catch up on. Prevents a
        // long stall (breakpoint, window drag) from triggering hundreds of ticks.
        constexpr float MaxFrameSeconds = 0.25f;

        constexpr int MinWindowWidth = 640;
        constexpr int MinWindowHeight = 360;
        constexpr int FallbackTargetFps = 60;

        // Limping: how far above the lean's pivot the eyes are (metres, for
        // the swaying camera) and how much of the lean tilts the view.
        constexpr float LimpSwayHeight = 0.6f;
        constexpr float LimpRoll = 0.3f;

        // The terrain layers' materials: 0 forest floor, 1 grass, 2 mud, 3 rock.
        constexpr SurfaceMaterial TerrainLayerMaterials[4]{ SurfaceMaterial::Forest, SurfaceMaterial::Grass,
                                                            SurfaceMaterial::Mud, SurfaceMaterial::Rock };

        // The player and another person are kept at least this far apart (metres, both bodies' radii).
        constexpr float PeopleApart = 0.7f;

        // Walking while using something (a bandage, a tin): this much slower.
        constexpr float UseMoveSpeedScale = 0.6f;

        // The player cannot walk through the living: they are pushed back out
        // of anyone they walk into (and the walls kept out of again).
        void KeepOutOfPeople(World& world, EntityID player, const WorldQuery& query, const PlayerSettings& settings)
        {
            Transform* transform = world.Transforms().Get(player);
            if (transform == nullptr)
            {
                return;
            }
            Vector3 position = transform->position;
            bool pushed = false;
            world.Characters().ForEach([&](EntityID entity, const CharacterBody&) {
                const Transform* other = world.Transforms().Get(entity);
                const BodyHealth* health = world.BodyHealths().Get(entity);
                if (entity == player || other == nullptr || world.Ragdolls().Has(entity) || (health != nullptr && health->dead) ||
                    std::fabs(other->position.y - position.y) > settings.standingHeight)
                {
                    return;
                }
                const Vector2 apart{ position.x - other->position.x, position.z - other->position.z };
                const float gap = Vector2Length(apart);
                if (gap >= PeopleApart || gap < 1e-4f)
                {
                    return;
                }
                position.x += apart.x / gap * (PeopleApart - gap);
                position.z += apart.y / gap * (PeopleApart - gap);
                pushed = true;
            });
            if (pushed)
            {
                transform->position = query.ResolveCharacter(position, settings.radius, settings.standingHeight, settings.stepHeight);
            }
        }

        float SmoothStep(float t)
        {
            t = std::clamp(t, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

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
        renderer.emplace();
        mainMenu.LoadBackground(Assets::Path("textures/title/title.png").string());
        if (config.menuStyle >= 0)
        {
            mainMenu.SetStyle(config.menuStyle);
        }
        struct RendererScope
        {
            std::optional<Renderer>& renderer;
            MainMenu& menu;
            ~RendererScope()
            {
                menu.UnloadBackground();
                renderer.reset();
                UnloadUiFonts();
            }
        } rendererScope{ renderer, mainMenu };

        audio.Open();

        Log::Info("Entering state {}", ToString(state));
        if (config.skipMainMenu)
        {
            ChangeState(GameState::Playing);
        }

        std::uint64_t frame = 0;
        while (!WindowShouldClose() && !quitRequested)
        {
            const float unclampedFrameSeconds = GetFrameTime();
            const float frameSeconds = config.fixedFrames ? static_cast<float>(config.fixedTimeStep)
                                                          : std::min(unclampedFrameSeconds, MaxFrameSeconds);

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
            currentFrame = frame;
            UpdateAudio(frameSeconds);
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
        return exitCode;
    }

    void Application::HandleGlobalInput()
    {
        if (input.IsPressed(InputAction::ToggleFullscreen))
        {
            if (input.IsDown(InputAction::MoveFast))
            {
                // Shift+F11: an ordinary window made as large as the desktop allows (title bar kept). Unlike the
                // borderless one, the graphics driver never takes it for a fullscreen game, so screen recorders
                // that capture a window can see it.
                if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE))
                {
                    ToggleBorderlessWindowed();
                }
                if (IsWindowMaximized())
                {
                    RestoreWindow();
                }
                else
                {
                    MaximizeWindow();
                }
            }
            else
            {
                ToggleBorderlessWindowed();
            }
        }
    }

    void Application::UpdateMainMenu()
    {
        mainMenu.SetOptions(worldBuilt && !PlayerDead() && !Escaped(), HasSave());
        switch (mainMenu.Update(input))
        {
        case MainMenuChoice::Resume:
            ChangeState(GameState::Playing);
            break;
        case MainMenuChoice::Continue:
            ChangeState(GameState::Playing);
            if (state == GameState::Playing && !LoadSave())
            {
                StartOver();
                hud.ShowMessage("Your save couldn't be read.", 3.0f);
            }
            break;
        case MainMenuChoice::NewGame:
        {
            // A new game leaves the old save behind (the menu has asked).
            std::error_code ignored;
            std::filesystem::remove(SavePath(), ignored);
            ChangeState(GameState::Playing);
            if (state == GameState::Playing)
            {
                StartOver();
            }
            break;
        }
        case MainMenuChoice::Quit:
            quitRequested = true;
            break;
        case MainMenuChoice::None:
            break;
        }
    }

    void Application::UpdatePlaying(float frameSeconds)
    {
        // Out of the region: the world has stopped; the screen for it, and its one button.
        if (Escaped())
        {
            SetInventoryOpen(false);
            escapedFor += frameSeconds;
            if (escapedFor >= Hud::DeathButtonsAfter)
            {
                if (IsCursorHidden())
                {
                    EnableCursor();
                }
                const Vector2 screen{ static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()) };
                if (input.IsPressed(InputAction::MenuConfirm) ||
                    (input.IsPressed(InputAction::UiClick) && CheckCollisionPointRec(input.GetMousePosition(), Hud::EscapeButton(screen))))
                {
                    ChangeState(GameState::MainMenu);
                }
            }
            return;
        }
        // Development: the hand editor stops the world and takes the mouse.
        if (config.handEditor && !PlayerDead())
        {
            if (handEditorWait > 0)
            {
                if (--handEditorWait == 0)
                {
                    EnableCursor();
                }
            }
            else if (Firearm* firearm = world.Firearms().Get(player))
            {
                const Camera3D eyes = PlayerView();
                if (const std::optional<ViewModelPose> held = PlayerViewModel(eyes))
                {
                    handEditor.Update(firearm->definition, eyes, held->rifle);
                    renderer->InspectHands(handEditor.Orbit());
                }
                return;
            }
        }
        // The inventory screen takes the mouse and Esc while it is open. It
        // closes on dying, and searching stops on walking away.
        if (inventoryScreen.IsOpen() && (PlayerDead() || flyCamera))
        {
            SetInventoryOpen(false);
        }
        if (searching != InvalidEntity)
        {
            const Interactable* interactable = world.Interactables().Get(searching);
            const float reach = interactable != nullptr ? interactable->range + DefaultInteractionTuning.lootWalkAway : 0.0f;
            if (interactable == nullptr ||
                Vector3Distance(EyePosition(world, player, playerSettings), SearchPoint(world, searching)) > reach)
            {
                SetInventoryOpen(false);
            }
        }
        if (inventoryScreen.IsOpen())
        {
            InventoryInput pointer;
            pointer.mouse = input.GetMousePosition();
            pointer.clicked = input.IsPressed(InputAction::UiClick);
            pointer.held = input.IsDown(InputAction::UiClick);
            pointer.released = input.IsReleased(InputAction::UiClick);
            pointer.toggle = input.IsPressed(InputAction::ToggleInventory);
            pointer.back = input.IsPressed(InputAction::Quit);
            pointer.wheel = GetMouseWheelMove();
            const InventoryRequest request = inventoryScreen.Update(
                pointer, PlayerInventoryView(), { static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()) });
            CarryOut(request);
        }
        else if (input.IsPressed(InputAction::Quit))
        {
            ChangeState(GameState::MainMenu);
            return;
        }
        else if (input.IsPressed(InputAction::ToggleInventory) && !PlayerDead() && !flyCamera && world.Inventories().Has(player))
        {
            SetInventoryOpen(true);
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

        // The death screen: once its buttons are up, the mouse is free to click them.
        if (PlayerDead() && !flyCamera && deathTime >= 0.0)
        {
            const float since = static_cast<float>(world.GetSimulationTime() - deathTime);
            if (since >= Hud::DeathButtonsAfter)
            {
                if (IsCursorHidden())
                {
                    EnableCursor();
                }
                const Vector2 screen{ static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()) };
                const DeathChoice choice = input.IsPressed(InputAction::UiClick) ? Hud::DeathButtonAt(input.GetMousePosition(), screen)
                                                                                  : DeathChoice::None;
                if (choice == DeathChoice::MainMenu)
                {
                    ChangeState(GameState::MainMenu);
                    return;
                }
                if (choice == DeathChoice::TryAgain || input.IsPressed(InputAction::MenuConfirm))
                {
                    TryAgain();
                }
            }
        }
        if (input.IsPressed(InputAction::DebugHurt))
        {
            hurtRequested = true;
        }
        if (input.IsPressed(InputAction::DebugStalker) && FindStalker(world) != InvalidEntity)
        {
            // Development: F1 sends for the Stalker; Shift+F1 has it come at you.
            if (input.IsDown(InputAction::MoveFast))
            {
                StalkerAttacksNow(world);
                hud.ShowMessage("The Stalker comes at you (Shift+F1)", 2.5f);
            }
            else
            {
                hud.ShowMessage(StalkerComesNow(world) ? "The Stalker turns up (F1)" : "The Stalker is already about (F1; Shift+F1: it attacks)", 2.5f);
            }
        }
        if (input.IsPressed(InputAction::DebugLoadSave) && !LoadSave())
        {
            hud.ShowMessage("No save to go back to.", 2.0f);
        }
        if (input.IsPressed(InputAction::DebugSendHere))
        {
            sendRequested = true;
            sendRunning = input.IsDown(InputAction::MoveFast);
        }
        if (input.IsPressed(InputAction::ToggleNavDebug))
        {
            config.showNavigation = !config.showNavigation;
        }
        if (input.IsPressed(InputAction::TogglePerceptionDebug))
        {
            config.showPerception = !config.showPerception;
        }
        if (input.IsPressed(InputAction::TogglePeaceful))
        {
            config.peaceful = !config.peaceful;
            if (config.peaceful)
            {
                ForgetPlayer(world);
            }
            hud.ShowMessage(config.peaceful ? "Peaceful: the scavengers ignore you (F6)" : "The scavengers can notice you again (F6)", 2.5f);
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
        aimHeld = false;
        if (flyCamera)
        {
            camera.Update(input, frameSeconds);
        }
        else if (inventoryScreen.IsOpen()) // (Only while alive: see above)
        {
            // Looking through the inventory: the mouse is on the screen, the
            // hands busy; walking still works, but not running.
            turnRate = { 0.0f, 0.0f };
            playerCommand.forward = input.Axis(InputAction::MoveBackward, InputAction::MoveForward);
            playerCommand.right = input.Axis(InputAction::MoveLeft, InputAction::MoveRight);
            playerCommand.crouch = input.IsDown(InputAction::Crouch);
        }
        else if (PlayerController* controller = world.Players().Get(player); controller != nullptr && !PlayerDead())
        {
            // Aiming narrows the view, so the mouse turns it less to match.
            PlayerSettings look = playerSettings;
            const Firearm* firearm = world.Firearms().Get(player);
            if (firearm != nullptr)
            {
                const float aim = SmoothStep(firearm->aimBlend);
                const float fov = playerSettings.camera.fieldOfView;
                look.lookSensitivity *= PlayerFieldOfView() / fov;
                playerCommand.speedScale = 1.0f + (firearm->definition.aimMoveSpeedScale - 1.0f) * aim;
            }
            ApplyLook(*controller, mouseDelta, look);
            if (frameSeconds > 0.0f)
            {
                // How fast the view is turning, smoothed, so the held rifle can lag behind it.
                const Vector2 rate{ -mouseDelta.x * look.lookSensitivity / frameSeconds,
                                    -mouseDelta.y * look.lookSensitivity / frameSeconds };
                const float blend = 1.0f - std::exp(-12.0f * frameSeconds);
                turnRate.x += (rate.x - turnRate.x) * blend;
                turnRate.y += (rate.y - turnRate.y) * blend;
            }
            playerCommand.forward = input.Axis(InputAction::MoveBackward, InputAction::MoveForward);
            playerCommand.right = input.Axis(InputAction::MoveLeft, InputAction::MoveRight);
            playerCommand.run = input.IsDown(InputAction::MoveFast);
            playerCommand.crouch = input.IsDown(InputAction::Crouch);
            if (input.IsPressed(InputAction::Interact))
            {
                interactRequested = true;
            }
            if (input.IsPressed(InputAction::Fire))
            {
                fireRequested = true;
            }
            if (input.IsPressed(InputAction::Reload))
            {
                reloadRequested = true;
            }
            for (const auto& [action, kind] : { std::pair{ InputAction::Weapon1, FirearmKind::BoltAction },
                                                std::pair{ InputAction::Weapon2, FirearmKind::SemiAuto },
                                                std::pair{ InputAction::Weapon3, FirearmKind::Melee } })
            {
                if (input.IsPressed(action))
                {
                    WantWeapon(kind);
                }
            }
            aimHeld = input.IsDown(InputAction::Aim);
        }

        // Development: a scripted run (see ApplicationConfig), also while the fly camera watches.
        if (PlayerController* controller = world.Players().Get(player); controller != nullptr && !PlayerDead())
        {
            const auto scripted = [&](const std::vector<std::uint64_t>& frames) {
                return std::find(frames.begin(), frames.end(), currentFrame) != frames.end();
            };
            if (config.scriptedInjuryFrame > 0 && currentFrame == config.scriptedInjuryFrame)
            {
                for (const ScriptedInjury& injury : config.scriptedInjuries)
                {
                    HurtPlayer(injury);
                }
            }
            if (config.restAtFrame > 0 && currentFrame == config.restAtFrame)
            {
                // As if E were pressed on the nearest safe location.
                EntityID nearest = InvalidEntity;
                float nearestDistance = 0.0f;
                const Vector3 at = world.Transforms().Get(player)->position;
                world.SafeLocations().ForEach([&](EntityID entity, const SafeLocation&) {
                    const float distance = Vector3Distance(at, world.Transforms().Get(entity)->position);
                    if (nearest == InvalidEntity || distance < nearestDistance)
                    {
                        nearest = entity;
                        nearestDistance = distance;
                    }
                });
                if (nearest != InvalidEntity)
                {
                    RestAt(nearest);
                }
            }
            fireRequested = fireRequested || scripted(config.scriptedFireFrames);
            reloadRequested = reloadRequested || scripted(config.scriptedReloadFrames);
            aimHeld = aimHeld || config.scriptedAim;
            if (config.scriptedMove)
            {
                playerCommand.forward = config.scriptedMove->x;
                playerCommand.right = config.scriptedMove->y;
            }
            playerCommand.run = playerCommand.run || config.scriptedRun;
            playerCommand.crouch = playerCommand.crouch || config.scriptedCrouch;
            controller->yaw += config.scriptedTurn * DEG2RAD * frameSeconds;
        }

        if (config.stalkerAttackFrame >= 0 && currentFrame == config.stalkerAttackFrame)
        {
            StalkerAttacksNow(world);
        }
        Simulate(frameSeconds);
        if (config.watchCharacter)
        {
            // Development: the fly camera follows a character, from the side asked, at chest height.
            const int wanted = static_cast<int>(config.watchCharacter->x);
            int index = 0;
            world.Characters().ForEach([&](EntityID entity, const CharacterBody& body) {
                // (-1: the Stalker, whichever it is.)
                if (entity == player || (wanted < 0 ? !world.Stalkers().Has(entity) : index++ != wanted))
                {
                    return;
                }
                const Vector3 feet = world.Transforms().Get(entity)->position;
                const float around = body.yaw + config.watchCharacter->y * DEG2RAD;
                const Vector3 target{ feet.x, feet.y + 1.0f, feet.z };
                const Vector3 eye{ feet.x + std::sin(around) * config.watchCharacter->z, feet.y + 1.25f,
                                   feet.z + std::cos(around) * config.watchCharacter->z };
                flyCamera = true;
                camera.SetPose(eye, target);
            });
        }
        if (flyCamera && config.followPlayer && player != InvalidEntity)
        {
            const Vector3 position = Vector3Add(world.Transforms().Get(player)->position, followOffset);
            camera.SetPose(position, Vector3Add(position, followDirection));
        }
        if (const Firearm* firearm = world.Firearms().Get(player); firearm != nullptr && firearm->shotsFired != lastShotsFired)
        {
            lastShotsFired = firearm->shotsFired;
            lastShotTime = world.GetSimulationTime();
        }

        // What is the player looking at right now? (For the on-screen prompt.)
        interactionPrompt.clear();
        if (!flyCamera && !PlayerDead() && !inventoryScreen.IsOpen())
        {
            if (const PlayerController* controller = world.Players().Get(player))
            {
                const EntityID target = FindInteractionTarget(world, collision, EyePosition(world, player, playerSettings),
                                                              LookDirection(*controller));
                interactionPrompt = InteractionPrompt(world, target, &items);
            }
        }
        hud.Update(frameSeconds, PlayerHudStatus());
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
            inventoryScreen.Close();
            EnableCursor();
            audio.SetAmbienceActive(false);
        }

        if (next == GameState::Playing)
        {
            if (!worldBuilt)
            {
                if (!BuildWorld())
                {
                    Log::Error("The world could not be built; quitting");
                    exitCode = 1;
                    quitRequested = true;
                    return;
                }
                worldBuilt = true;
            }

            if (config.startViewPosition)
            {
                const float yaw = config.startViewYaw * DEG2RAD;
                const float pitch = config.startViewPitch * DEG2RAD;
                const Vector3 position = *config.startViewPosition;
                const Vector3 direction{ -std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch) };
                camera.SetPose(position, { position.x + direction.x, position.y + direction.y, position.z + direction.z });
                flyCamera = true;
                if (config.followPlayer && player != InvalidEntity)
                {
                    followOffset = Vector3Subtract(position, world.Transforms().Get(player)->position);
                    followDirection = direction;
                }
                config.startViewPosition.reset(); // Only the first time
            }

            // Time spent in the menu must not be caught up on when play resumes.
            accumulator = 0.0;
            interactRequested = false;
            fireRequested = false;
            reloadRequested = false;
            audio.SetAmbienceActive(true);
            DisableCursor(); // Mouse-look
            skipNextMouseLook = true;
        }

        state = next;
        if (next == GameState::Playing && std::exchange(config.continueSave, false) && !LoadSave())
        {
            Log::Warning("--continue: no save to start from; starting at the beginning");
        }
        if (next == GameState::Playing && config.openInventory)
        {
            SetInventoryOpen(true); // Development: --inventory
            inventoryScreen.Choose(*config.openInventory % 100, *config.openInventory >= 100);
            config.openInventory.reset();
        }
    }

    bool Application::BuildWorld()
    {
        const auto start = std::chrono::steady_clock::now();
        LoadMessages messages;
        std::optional<AssetCatalogue> loadedCatalogue = LoadAssetCatalogue(Assets::DataRoot(), "assets.json", messages);
        std::optional<RegionDefinition> loadedRegion =
            loadedCatalogue ? LoadRegion(Assets::DataRoot(), config.regionFile, messages) : std::nullopt;
        std::optional<CombatDefinitions> loadedCombat =
            loadedRegion ? LoadCombatDefinitions(Assets::DataRoot(), "weapons.json", messages) : std::nullopt;
        std::optional<HealthDefinitions> loadedHealth =
            loadedCombat ? LoadHealthDefinitions(Assets::DataRoot(), "health.json", messages) : std::nullopt;
        std::optional<EnemyDefinitions> loadedEnemies =
            loadedHealth ? LoadEnemyDefinitions(Assets::DataRoot(), "enemies.json", messages) : std::nullopt;
        std::optional<ItemDefinitions> loadedItems =
            loadedEnemies ? LoadItemDefinitions(Assets::DataRoot(), "items.json", messages) : std::nullopt;
        std::optional<SoundBankDefinition> loadedSounds =
            loadedItems ? LoadSoundBank(Assets::DataRoot(), "sounds.json", messages) : std::nullopt;
        for (const std::string& warning : messages.warnings)
        {
            Log::Warning("{}", warning);
        }
        if (!loadedCatalogue || !loadedRegion || !loadedCombat || !loadedHealth || !loadedEnemies || !loadedItems || !loadedSounds)
        {
            Log::Error("{}", messages.error);
            return false;
        }
        catalogue = std::move(*loadedCatalogue);
        region = std::move(*loadedRegion);
        combat = std::move(*loadedCombat);
        health = *loadedHealth;
        enemies = *loadedEnemies;
        items = std::move(*loadedItems);
        for (const std::string& unlinked : LinkCombat(items, combat))
        {
            Log::Warning("items.json: nothing in weapons.json is \"{}\" (its \"item\"); it cannot be used", unlinked);
        }
        audio.Load(*loadedSounds, Assets::Root());
        // Where the water is, for its sound: the rivers, and wherever one drops more than a couple of metres in a few.
        waters = RegionWaters(region.wetlands, region.rivers);
        waterfalls.clear();
        for (const RiverLine& line : waters.Rivers())
        {
            for (std::size_t i = 0; i + 1 < line.points.size(); ++i)
            {
                std::size_t end = i + 1;
                while (end + 1 < line.points.size() && line.along[end + 1] - line.along[i] <= 8.0f)
                {
                    ++end;
                }
                if (line.levels[i] - line.levels[end] > 2.5f)
                {
                    const std::size_t middle = (i + end) / 2;
                    waterfalls.push_back({ line.points[middle].x, (line.levels[i] + line.levels[end]) * 0.5f, line.points[middle].y });
                    i = end; // One fall, not one per sample of it
                }
            }
        }

        const std::filesystem::path directory = Assets::DataPath(region.directory);
        std::string error;
        std::optional<Terrain> loadedTerrain =
            LoadTerrain(directory / region.terrain.heightmap,
                        region.terrain.splatmap.empty() ? std::filesystem::path{} : directory / region.terrain.splatmap,
                        region.terrain.size, region.terrain.minHeight, region.terrain.maxHeight, &error);
        if (!loadedTerrain)
        {
            Log::Error("Region '{}': {}", region.name, error);
            return false;
        }
        terrain = std::move(*loadedTerrain);

        if (!config.lightingFile.empty())
        {
            // Development: --lighting, another time of day.
            LoadMessages lightMessages;
            if (!LoadLighting(Assets::DataRoot(), config.lightingFile, region.lighting, lightMessages))
            {
                Log::Warning("--lighting: {}", lightMessages.error);
            }
        }
        if (!renderer->LoadRegion(catalogue, region, terrain))
        {
            return false;
        }

        const RegionBuildStats stats = BuildRegion(world, region, catalogue, terrain, combat.target);
        player = world.FindPlayer();
        if (config.startPlayer && player != InvalidEntity)
        {
            const Vector3 placement = *config.startPlayer;
            const Vector3 feet{ placement.x, terrain.Height(placement.x, placement.y), placement.y };
            world.Transforms().Get(player)->position = feet;
            PlayerController* controller = world.Players().Get(player);
            controller->previousPosition = feet;
            controller->yaw = placement.z * DEG2RAD;
            controller->pitch = std::clamp(config.startPlayerPitch * DEG2RAD, -playerSettings.maxPitchDown, playerSettings.maxPitch);
            Log::Info("Player placed at ({:.2f}, {:.2f}, {:.2f})", feet.x, feet.y, feet.z);
        }
        if (const EntityID stalker = FindStalker(world); config.startStalker && stalker != InvalidEntity)
        {
            const Vector3 feet{ config.startStalker->x, terrain.Height(config.startStalker->x, config.startStalker->y), config.startStalker->y };
            world.Transforms().Get(stalker)->position = feet;
            world.Characters().Get(stalker)->previousPosition = feet;
            if (config.poseStalker)
            {
                // Standing there, turned to the camera (see --pose-stalker); nothing moves it after this.
                CharacterBody& body = *world.Characters().Get(stalker);
                const Vector3 eye = config.startViewPosition.value_or(Vector3{ feet.x, feet.y, feet.z + 1.0f });
                body.yaw = std::atan2(eye.x - feet.x, eye.z - feet.z);
                body.previousYaw = body.yaw;
                world.Stalkers().Get(stalker)->state = StalkerState::Observing;
            }
            Log::Info("Stalker placed at ({:.2f}, {:.2f}, {:.2f})", feet.x, feet.y, feet.z);
        }
        if (player != InvalidEntity)
        {
            GiveStartingKit();
            for (const auto& [key, quantity] : config.givenItems) // Development: --give
            {
                if (items.Find(ItemIdFromName(key)) == nullptr)
                {
                    Log::Warning("--give: no item \"{}\" in items.json", key);
                }
                else if (const int left = AddToInventory(*world.Inventories().Get(player), items, { ItemIdFromName(key), quantity }); left > 0)
                {
                    Log::Warning("--give: no room for {} of the {}", left, key);
                }
            }
            if (!config.heldWeapon.empty()) // Development: --hold
            {
                const ItemDefinition* weapon = items.Find(ItemIdFromName(config.heldWeapon.front()));
                Inventory& inventory = *world.Inventories().Get(player);
                if (weapon == nullptr || !weapon->firearm)
                {
                    Log::Warning("--hold: no weapon \"{}\"", config.heldWeapon.front());
                }
                else
                {
                    if (inventory.weapon != weapon->id)
                    {
                        // Out of the pack if it is there, else a new one; the one held goes into the pack.
                        int slot = FindWeaponSlot(inventory, items, weapon->firearm->kind);
                        if (slot < 0 && AddToInventory(inventory, items, { weapon->id, 1 }) == 0)
                        {
                            slot = FindWeaponSlot(inventory, items, weapon->firearm->kind);
                        }
                        if (slot >= 0)
                        {
                            TakeToWeapon(world, player, slot, items);
                        }
                    }
                    if (Firearm* firearm = world.Firearms().Get(player); firearm != nullptr && inventory.weapon == weapon->id)
                    {
                        Attachments fitted = 0;
                        for (std::size_t i = 1; i < config.heldWeapon.size(); ++i)
                        {
                            const ItemDefinition* attachment = items.Find(ItemIdFromName(config.heldWeapon[i]));
                            if (attachment != nullptr && attachment->attachment)
                            {
                                fitted |= AttachmentBit(*attachment->attachment);
                            }
                            else
                            {
                                Log::Warning("--hold: no attachment \"{}\"", config.heldWeapon[i]);
                            }
                        }
                        Firearm loaded = MakeFirearm(*weapon->firearm, 0);
                        FitAttachments(loaded, fitted, items.attachments);
                        *firearm = loaded;
                        if (const ItemID rounds = AmmunitionFor(inventory, items); rounds != InvalidItem && CountItem(inventory, rounds) == 0)
                        {
                            AddToInventory(inventory, items, { rounds, 24 });
                        }
                    }
                }
            }
        }
        for (const CharacterDefinition& definition : catalogue.characters)
        {
            std::optional<CharacterRig> rig = LoadCharacterRig(Assets::Path(definition.file).string(), definition.name);
            if (!rig)
            {
                return false;
            }
            PrepareLocomotion(*rig, { definition.leftAnkle, definition.leftToe, definition.rightAnkle, definition.rightToe });
            const Locomotion& steps = rig->locomotion;
            Log::Info("Character '{}': {} bones, {} clips; walks at {:.2f} m/s, jogs at {:.2f}, sprints at {:.2f}, crouch-walks at {:.2f}",
                      definition.name, rig->skeleton.Count(), rig->clips.size(), steps.walk.speed, steps.jog.speed,
                      steps.sprint.speed, steps.crouchWalk.speed);
            if (const Locomotion& armed = rig->armed; armed.idle >= 0)
            {
                Log::Info("  carrying a rifle: walks at {:.2f} m/s, runs at {:.2f}, crouch-walks at {:.2f}", armed.walk.speed,
                          armed.jog.speed, armed.crouchWalk.speed);
            }
            if (!definition.spine.empty())
            {
                if (PrepareHumanoid(*rig, { definition.spine, definition.neck, definition.head, definition.leftArm,
                                            definition.rightArm, definition.eye }))
                {
                    Log::Info("  eyes {:.2f} m up standing, {:.2f} m crouched", rig->humanoid.standingEyeHeight,
                              rig->humanoid.crouchingEyeHeight);
                    const FootBones feet{ definition.leftAnkle, definition.leftToe, definition.rightAnkle, definition.rightToe };
                    if (PrepareHitZones(*rig, feet, health) && PrepareRagdoll(*rig, feet))
                    {
                        Log::Info("  {} hit zones; a ragdoll of {} links", rig->hitZones.size(), rig->ragdoll.links.size());
                    }
                    else
                    {
                        Log::Warning("Character '{}': its legs could not be found from its ankles; bullets will pass through it "
                                     "and it will not go limp when killed",
                                     definition.name);
                    }
                }
                else
                {
                    Log::Warning("Character '{}': its spine, arm or head bones are not all in its skeleton; it cannot hold a rifle",
                                 definition.name);
                }
            }
            characterRigs.Add(std::move(*rig));
        }

        // The player's own body, sized so its eyes are at the player's eye height.
        if (player != InvalidEntity)
        {
            const ModelId id = ModelIdFromName(playerSettings.body.character);
            if (const CharacterRig* rig = characterRigs.Find(id); rig != nullptr && rig->humanoid.valid)
            {
                CharacterBody body;
                body.character = id;
                body.yaw = world.Players().Get(player)->yaw + PI;
                body.previousYaw = body.yaw;
                body.scale = playerSettings.standingEyeHeight / rig->humanoid.standingEyeHeight;
                world.Characters().Set(player, body);
                Log::Info("Player body: '{}' at {:.2f} scale (eyes {:.2f} m up crouched; the player's are {:.2f})",
                          playerSettings.body.character, body.scale, rig->humanoid.crouchingEyeHeight * body.scale,
                          playerSettings.crouchingEyeHeight);
            }
            else
            {
                Log::Warning("No character '{}' to be the player's body", playerSettings.body.character);
            }
        }

        // Everyone's health is kept per body part. The scavengers notice the
        // player (their looks spread over the interval) and fight with the
        // rifle they carry; the other characters are test fixtures that get
        // back up when killed.
        std::uint32_t seed = 0x9E3779B9u;
        world.Characters().ForEach([&](EntityID entity, const CharacterBody&) {
            BodyHealth body = MakeBodyHealth(health);
            seed = seed * 1664525u + 1013904223u;
            body.randomState = seed | 1u;
            const bool corpse = world.Characters().Get(entity)->corpse;
            body.dead = corpse; // A body the region placed: it goes limp where it stands as the game begins
            world.BodyHealths().Set(entity, body);
            if (entity != player && !corpse && !world.Brains().Has(entity) && !world.Stalkers().Has(entity))
            {
                world.Revivals().Set(entity, Revives{});
                if (world.Characters().Get(entity)->animator.armed)
                {
                    world.Firearms().Set(entity, MakeFirearm(combat.rifle, 0));
                }
            }
        });
        PrepareScavengers(world, enemies, combat.rifle);
        PrepareStalker(world, enemies.stalker);
        // Where there are buildings to come into, the Stalker waits until the player has been inside one
        // other than where they begin.
        interiors = RegionInteriors(region, terrain);
        startInterior = InteriorAt({ region.spawnPosition.x, terrain.Height(region.spawnPosition.x, region.spawnPosition.y) + 0.2f,
                                     region.spawnPosition.y });
        insideInterior = startInterior; // Nothing is saved for beginning there
        // It comes on the walk between places, not at them: each place that is one (not a fence or a thing by the
        // road), and some way round it.
        std::vector<Vector3> sites;
        for (const LocationPlacement& placement : region.locations)
        {
            if (placement.location.clearRadius >= 3.0f)
            {
                sites.push_back({ placement.position.x, placement.position.y, placement.location.clearRadius + 25.0f });
            }
        }
        SetStalkerSites(world, sites);
        if (static_cast<int>(interiors.size()) > (startInterior >= 0 ? 1 : 0))
        {
            HoldStalker(world);
        }
        ArmStalker(world, combat.knife);
        // What each scavenger carries: its spare rounds, and things by chance.
        for (const CarriedItem& carried : enemies.carried.items)
        {
            if (items.Find(ItemIdFromName(carried.item)) == nullptr)
            {
                Log::Warning("enemies.json: no item \"{}\" in items.json (left out)", carried.item);
            }
        }
        std::uint32_t carriedRandom = 0x2545F491u;
        world.Brains().ForEach([&](EntityID entity, const Brain&) {
            const Firearm* firearm = world.Firearms().Get(entity);
            const ItemID weapon = firearm != nullptr ? ItemIdFromName(firearm->definition.item) : InvalidItem;
            world.Inventories().Set(entity, MakeCarried(items, enemies.carried.slots, weapon, firearm != nullptr ? firearm->reserve : 0,
                                                        enemies.carried.items, carriedRandom));
        });
        if (player != InvalidEntity)
        {
            spawnTime = world.GetSimulationTime();
            if (!world.BodyHealths().Has(player))
            {
                world.BodyHealths().Set(player, MakeBodyHealth(health));
            }
            GiveStartingNeeds();
            if (config.scriptedInjuryFrame == 0)
            {
                for (const ScriptedInjury& injury : config.scriptedInjuries)
                {
                    HurtPlayer(injury);
                }
            }
        }
        // Bullets hit the models themselves (rock surfaces, trunks and branches), not their simple colliders.
        const auto hitMeshStart = std::chrono::steady_clock::now();
        HitMeshLibrary hitMeshes(catalogue, Assets::Root());
        const std::size_t withHitMeshes = AttachHitMeshes(world, hitMeshes);
        // Items the locations name that items.json does not have: reported, and left out.
        for (const LocationPlacement& placement : region.locations)
        {
            for (const LocationObject& object : placement.location.objects)
            {
                std::vector<std::string> keys;
                for (const auto& [key, quantity] : object.contents)
                {
                    keys.push_back(key);
                }
                if (object.type == LocationObjectType::Item)
                {
                    keys.push_back(object.item);
                }
                for (const std::string& key : keys)
                {
                    if (items.Find(ItemIdFromName(key)) == nullptr)
                    {
                        Log::Warning("{}: no item \"{}\" in items.json (left out)", placement.file, key);
                    }
                }
            }
        }
        MeasureItems(items, hitMeshes);
        PrepareItems(world, items);
        renderer->MakeItemIcons(items);
        const double hitMeshSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - hitMeshStart).count();
        for (const std::string& warning : hitMeshes.Warnings())
        {
            Log::Warning("{}", warning);
        }

        collision.SetGround([this](float x, float z) { return terrain.Height(x, z); });
        collision.SetGroundMaterial([this](float x, float z) {
            const Terrain::LayerWeights layers = terrain.Layers(x, z);
            const auto strongest = std::max_element(layers.begin(), layers.end()) - layers.begin();
            return TerrainLayerMaterials[strongest];
        });
        collision.Rebuild(world);

        // Where people can walk, for the characters that find their own way.
        const auto navStart = std::chrono::steady_clock::now();
        navGrid.Build(world, collision, region.playableMin, region.playableMax, navigationSettings);
        Log::Info("Navigation grid: {} x {} cells of {:.1f} m, {} walkable ({:.2f} s)", navGrid.Width(), navGrid.Depth(),
                  navGrid.CellSize(), navGrid.WalkableCount(),
                  std::chrono::duration<double>(std::chrono::steady_clock::now() - navStart).count());

        // No grass under anything solid near the ground (floors, rocks, logs, trunks).
        if (config.inspectHands)
        {
            renderer->InspectHands(*config.inspectHands);
        }
        renderer->SetGrassBlocker([this](float x, float z) {
            return collision.OverlapsCharacter({ x, terrain.Height(x, z), z }, 0.12f, 0.6f, -0.6f);
        });

        const auto copyStart = std::chrono::steady_clock::now();
        builtWorld.ResetTo(world); // Saves are laid over this
        Log::Info("  kept a copy of the world as built, for loading saves onto ({:.1f} ms)",
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - copyStart).count());

        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        Log::Info("Region '{}' built in {:.2f} s: {} entities, {} location objects, {} scattered objects, {} collision shapes",
                  region.name, seconds, world.EntityCount(), stats.locationObjects, stats.scatteredObjects, collision.ShapeCount());
        Log::Info("  bullet hit meshes: {} models ({} triangles) on {} objects ({:.2f} s)", hitMeshes.Count(),
                  hitMeshes.TriangleCount(), withHitMeshes, hitMeshSeconds);
        for (std::size_t i = 0; i < stats.scatteredPerRule.size(); ++i)
        {
            Log::Info("  scatter '{}': {}", region.scatter.rules[i].name, stats.scatteredPerRule[i]);
        }
        return true;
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
        UpdateDirector(world); // What happened last step, on record
        UpdateBodyHealths(world, stepSeconds); // Bleeding
        UpdateCharacters(world, characterRigs, collision, stepSeconds);
        if (std::exchange(sendRequested, false))
        {
            SendAgentsWhereLooking(sendRunning);
        }
        if (!config.peaceful)
        {
            UpdatePerception(world, collision, stepSeconds, &region.lighting); // Seeing through the same fog as the player
        }
        UpdateGroups(world, stepSeconds); // Those near one another pass it on; the groups go about their rounds
        // The scavengers' spare rounds are those in their inventories.
        std::vector<EntityID> holders;
        world.Inventories().ForEach([&](EntityID entity, const Inventory&) {
            if (entity != player)
            {
                holders.push_back(entity);
            }
        });
        for (const EntityID holder : holders)
        {
            LoadReserve(world, holder, items);
        }
        UpdateBehaviour(world, navGrid, collision, stepSeconds);
        if (!config.poseStalker)
        {
            UpdateStalker(world, navGrid, collision, stepSeconds, &region.lighting, !config.peaceful);
        }
        UpdateInteriors(stepSeconds);
        for (const EntityID holder : holders)
        {
            SpendReserve(world, holder, items);
        }
        MakeBodiesSearchable(world); // The newly dead
        PrepareItems(world, items); // Rifles the dead let fall
        UpdateNavAgents(world, navGrid, collision, navigationSettings, stepSeconds);
        UpdateInteractables(world, stepSeconds);
        UpdatePracticeTargets(world, stepSeconds);
        collision.UpdateMovable(world); // Doors and targets may have moved

        // Bullets hit people where their bones are this step.
        const CharacterRaycast people = [this](Vector3 origin, Vector3 direction, float maxDistance, EntityID ignore) {
            return RaycastCharacters(world, characterRigs, origin, direction, maxDistance, ignore);
        };
        if (player == InvalidEntity)
        {
            UpdateRagdolls(world, characterRigs, collision, stepSeconds);
            EmitCharacterSounds(world, collision, stepSeconds);
            UpdateProjectiles(world, collision, stepSeconds, people);
            UpdateSpentCases(world, collision, stepSeconds);
            return;
        }

        // Injuries: limping on a hurt leg, and nothing at all once dead;
        // hunger and thirst make the hands slow and the aim shaky.
        BodyHealth* body = world.BodyHealths().Get(player);
        Needs* needs = world.NeedsStore().Get(player);
        InjuryEffects injuries = body != nullptr ? Effects(*body) : InjuryEffects{};
        if (body != nullptr && needs != nullptr)
        {
            injuries = Combine(injuries, NeedsEffects(*needs, body->definition.needs));
        }
        PlayerCommand command = playerCommand;
        if (PlayerDead())
        {
            command = {};
        }
        command.speedScale *= injuries.moveSpeedScale;
        command.run = command.run && injuries.canRun;

        // Using something (a bandage, a tin): the hands are busy and the
        // walk slow. Running, or going for the rifle, stops it.
        if (world.ItemUses().Has(player))
        {
            if (command.run || fireRequested || reloadRequested || aimHeld)
            {
                StopUsing(world, player);
            }
            else
            {
                command.speedScale *= UseMoveSpeedScale;
            }
        }
        if (const ItemUseStep use = UpdateItemUse(world, player, items, stepSeconds); use.finished != InvalidItem)
        {
            world.EmitSound("item_pickup", Vector3Add(world.Transforms().Get(player)->position, { 0.0f, 1.0f, 0.0f }), 0.5f, true);
        }
        if (input.IsDown(InputAction::DebugSprint) && !PlayerDead())
        {
            // Development: hold Left Alt to cross the map in a hurry, whatever shape the body is in.
            PlayerSettings hurry = playerSettings;
            hurry.walkSpeed = hurry.runSpeed = DebugSprintSpeed;
            hurry.backwardSpeedScale = 1.0f;
            command.speedScale = 1.0f;
            UpdatePlayer(world, player, collision, command, hurry, stepSeconds);
        }
        else
        {
            UpdatePlayer(world, player, collision, command, playerSettings, stepSeconds);
        }
        if (const PlayerController* moved = world.Players().Get(player); moved != nullptr && body != nullptr && needs != nullptr)
        {
            const float speed = std::hypot(moved->velocity.x, moved->velocity.z);
            UpdateNeeds(*needs, *body, stepSeconds, speed > (playerSettings.walkSpeed + playerSettings.runSpeed) * 0.5f);
        }
        KeepOutOfPeople(world, player, collision, playerSettings);
        EmitPlayerSounds(world, player, collision, playerSettings, playerSounds);

        // A long drop hurts the legs.
        if (const PlayerController* controller = world.Players().Get(player);
            controller != nullptr && body != nullptr && controller->landingSpeed > 0.0f)
        {
            const float height = controller->landingSpeed * controller->landingSpeed / (2.0f * playerSettings.gravity);
            if (const WoundResult fall = Fall(*body, height); fall.damage > 0.0f)
            {
                world.EmitSound("impact_flesh", EyePosition(world, player, playerSettings), 0.7f, true);
                Log::Info("Player fell {:.1f} m: {:.0f} health lost{}{}", height, fall.damage, fall.fracture ? ", a leg broken" : "",
                          fall.killed ? " - killed" : "");
            }
        }
        if (std::exchange(hurtRequested, false) && body != nullptr && !body->dead)
        {
            // Debug: as if shot by a weak round somewhere random.
            ScriptedInjury injury;
            injury.part = static_cast<BodyPart>(GetRandomValue(0, static_cast<int>(BodyPartCount) - 1));
            injury.damage = 25.0f;
            HurtPlayer(injury);
        }

        // Taking another weapon in hand: at once into empty hands; otherwise once the one held is down.
        if (weaponWanted >= 0 && !PlayerDead())
        {
            const Firearm* held = world.Firearms().Get(player);
            if (held == nullptr || (held->lowered >= 0.98f && held->action == FirearmAction::Ready))
            {
                if (const std::string why = TakeToWeapon(world, player, weaponWanted, items); !why.empty())
                {
                    hud.ShowMessage(why, 2.0f);
                }
                else
                {
                    world.EmitSound("item_pickup", Vector3Add(world.Transforms().Get(player)->position, { 0.0f, 1.0f, 0.0f }), 0.6f, true);
                }
                weaponWanted = -1;
            }
        }
        if (PlayerController* controller = world.Players().Get(player);
            controller != nullptr && world.Firearms().Has(player) && !PlayerDead())
        {
            FirearmCommand fire;
            // Only set by the player's own input while the fly camera is off (or by a scripted run).
            fire.fire = std::exchange(fireRequested, false);
            fire.reload = std::exchange(reloadRequested, false);
            fire.aim = aimHeld;
            // Running (faster than a walk), the rifle is carried low.
            const float speed = std::hypot(controller->velocity.x, controller->velocity.z);
            fire.lower = (command.run && command.forward > 0.0f && controller->grounded &&
                          speed > (playerSettings.walkSpeed + playerSettings.runSpeed) * 0.5f) ||
                         inventoryScreen.IsOpen() || // Carried low while rummaging...
                         world.ItemUses().Has(player) || // ...or using something...
                         weaponWanted >= 0;            // ...or putting it away for another

            FirearmHolder pose;
            pose.eye = EyePosition(world, player, playerSettings);
            pose.look = LookDirection(*controller);
            pose.right = RightFromYaw(controller->yaw);
            pose.feet = world.Transforms().Get(player)->position;
            pose.velocity = controller->velocity;
            pose.movement = std::sqrt(controller->velocity.x * controller->velocity.x +
                                      controller->velocity.z * controller->velocity.z) / playerSettings.walkSpeed;
            // The case leaves from the rifle's port as drawn, kept at the same
            // place relative to the eye as the eye moves on with this step.
            const Camera3D drawn = PlayerView();
            if (const std::optional<ViewModelPose> held = PlayerViewModel(drawn))
            {
                const Vector3 drawnEye = Vector3Add(drawn.position, LookDownShift());
                pose.caseExit = Vector3Add(pose.eye, Vector3Subtract(held->caseExit, drawnEye));
            }

            Firearm& firearm = *world.Firearms().Get(player);
            firearm.swayScale = injuries.swayScale;
            firearm.handlingScale = injuries.handlingScale;
            // Rounds to load come out of the inventory.
            LoadReserve(world, player, items);
            const FirearmStep step = UpdateFirearm(world, player, fire, pose, stepSeconds);
            SpendReserve(world, player, items);
            controller->pitch = std::clamp(controller->pitch + step.pitch, -playerSettings.maxPitchDown, playerSettings.maxPitch);
            controller->yaw += step.yaw;
        }
        UpdatePlayerBody(world, player, characterRigs, playerSettings, stepSeconds);
        UpdateRagdolls(world, characterRigs, collision, stepSeconds); // The bodies of the dead
        EmitCharacterSounds(world, collision, stepSeconds);             // Others' footsteps, bodies falling
        UpdateProjectiles(world, collision, stepSeconds, people);
        UpdateSpentCases(world, collision, stepSeconds);

        if (!PlayerDead() && !Escaped() && !flyCamera)
        {
            if (const Transform* me = world.Transforms().Get(player); me != nullptr && AtExit(region, me->position))
            {
                escapeTime = world.GetSimulationTime();
                escapedFor = 0.0f;
                Log::Info("Player got out of the region (after {:.0f} s)", escapeTime - spawnTime);
            }
        }
        if (PlayerDead() && deathTime < 0.0)
        {
            deathTime = world.GetSimulationTime();
            Log::Info("Player died: {} (survived {:.0f} s)", CauseOfDeath(), deathTime - spawnTime);
        }

        if (interactRequested)
        {
            interactRequested = false;
            if (const PlayerController* controller = world.Players().Get(player))
            {
                const EntityID target = FindInteractionTarget(world, collision, EyePosition(world, player, playerSettings),
                                                              LookDirection(*controller));
                if (target != InvalidEntity)
                {
                    const std::string feedback = Interact(world, target, player, &items);
                    if (!feedback.empty())
                    {
                        hud.ShowMessage(feedback);
                    }
                    if (SearchedSlots(world, target) != nullptr)
                    {
                        SetInventoryOpen(true, target); // Searched beside the inventory
                    }
                    if (const Interactable* interactable = world.Interactables().Get(target);
                        interactable != nullptr && interactable->kind == InteractionKind::Rest)
                    {
                        RestAt(target);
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
        return PlayerView();
    }

    Camera3D Application::PlayerView() const
    {
        if (player == InvalidEntity)
        {
            return camera.GetCamera();
        }
        // Blend between the last two simulation steps so movement looks smooth at any frame rate.
        const float alpha = static_cast<float>(accumulator / config.fixedTimeStep);
        if (std::optional<Camera3D> dead = DeadPlayerView(world, player, characterRigs, alpha, static_cast<float>(config.fixedTimeStep)))
        {
            dead->fovy = playerSettings.camera.fieldOfView; // Out of the fallen body's eyes
            return *dead;
        }
        Camera3D view = PlayerCamera(world, player, playerSettings, alpha);

        // Limping, the head sways with the upper body as it leans over the bad leg.
        const CharacterBody* body = world.Characters().Get(player);
        if (const CharacterRig* rig = body != nullptr ? characterRigs.Find(body->character) : nullptr;
            rig != nullptr && body->animator.limp > 0.0f)
        {
            AnimatorState animator = body->animator;
            UpdateAnimator(*rig, animator, animator.speed, animator.crouch, alpha * static_cast<float>(config.fixedTimeStep));
            const float lean = LimpLean(animator);
            const float height = LimpSwayHeight * body->scale; // From the bottom of the spine to the eyes
            const Vector3 left{ std::cos(body->yaw), 0.0f, -std::sin(body->yaw) }; // The body's own left (+X)
            const Vector3 sway = Vector3Scale(left, -height * std::sin(lean));
            view.position = Vector3Add(view.position, sway);
            view.target = Vector3Add(view.target, sway);
            view.up = Vector3Normalize(Vector3Add(view.up, Vector3Scale(sway, LimpRoll / height)));
        }
        // Aiming down the sights narrows the view a little, as the eye focuses on the target; a scope, much more.
        view.fovy = PlayerFieldOfView();
        // Looking down, drawn back over the chest (see PlayerBodySettings::lookDownShift).
        const Vector3 back = Vector3Scale(LookDownShift(), -1.0f);
        view.position = Vector3Add(view.position, back);
        view.target = Vector3Add(view.target, back);
        return view;
    }

    Vector3 Application::LookDownShift() const
    {
        const PlayerController* controller = world.Players().Get(player);
        if (controller == nullptr || controller->pitch >= 0.0f)
        {
            return { 0.0f, 0.0f, 0.0f };
        }
        const Firearm* firearm = world.Firearms().Get(player);
        const float aim = firearm != nullptr ? SmoothStep(firearm->aimBlend) : 0.0f;
        const float shift = playerSettings.body.lookDownShift * -std::sin(controller->pitch) * (1.0f - aim);
        return Vector3Scale(ForwardFromYaw(controller->yaw), shift);
    }

    namespace
    {
        // How far the picture through a magnifying sight has taken over (0: the weapon is seen coming up; 1: looking through it).
        float ScopeBlend(const Firearm& firearm)
        {
            return firearm.zoom > 1.0f ? std::clamp((SmoothStep(firearm.aimBlend) - 0.8f) / 0.15f, 0.0f, 1.0f) : 0.0f;
        }

        const AttachmentDefinition* FittedSight(const Firearm& firearm, const CombatDefinitions& combat)
        {
            return IsFitted(firearm, AttachmentKind::Scope)    ? &combat.Attachment(AttachmentKind::Scope)
                   : IsFitted(firearm, AttachmentKind::RedDot) ? &combat.Attachment(AttachmentKind::RedDot) : nullptr;
        }
    }

    float Application::PlayerFieldOfView() const
    {
        const float base = playerSettings.camera.fieldOfView;
        const Firearm* firearm = world.Firearms().Get(player);
        if (firearm == nullptr || PlayerDead())
        {
            return base;
        }
        const float aim = SmoothStep(firearm->aimBlend);
        if (firearm->zoom > 1.0f)
        {
            // The weapon comes up as any does; once the eye is at the scope, its picture.
            return ScopeBlend(*firearm) >= 0.5f ? AimFieldOfView(*firearm, base)
                                                : base + (std::min(firearm->definition.aimFieldOfView, base) - base) * aim;
        }
        return base + (AimFieldOfView(*firearm, base) - base) * aim;
    }

    void Application::WantWeapon(FirearmKind kind)
    {
        const Inventory* inventory = world.Inventories().Get(player);
        const Firearm* held = world.Firearms().Get(player);
        if (inventory == nullptr || (held != nullptr && held->definition.kind == kind))
        {
            return;
        }
        if (const int slot = FindWeaponSlot(*inventory, items, kind); slot >= 0)
        {
            weaponWanted = slot;
        }
    }

    void Application::DrawSightPicture(const Camera3D& view, const ViewModelPose* held) const
    {
        const Firearm* firearm = world.Firearms().Get(player);
        if (firearm == nullptr || flyCamera || PlayerDead())
        {
            return;
        }
        const float width = static_cast<float>(GetScreenWidth());
        const float height = static_cast<float>(GetScreenHeight());
        const Vector2 middle{ width * 0.5f, height * 0.5f };

        if (firearm->zoom > 1.0f)
        {
            const float blend = ScopeBlend(*firearm);
            if (blend <= 0.0f)
            {
                return;
            }
            if (blend < 0.5f)
            {
                // The eye comes to the glass: dark for a moment.
                DrawRectangle(0, 0, static_cast<int>(width), static_cast<int>(height), Fade(BLACK, blend * 2.0f));
                return;
            }
            // The reticle shows where the shot will go: off the middle by the sway.
            const Vector2 sway = AimSway(*firearm);
            const float pixelsPerRadian = (height * 0.5f) / std::tan(view.fovy * DEG2RAD * 0.5f);
            const Vector2 centre{ middle.x + sway.y * pixelsPerRadian, middle.y - sway.x * pixelsPerRadian };
            const float radius = height * 0.44f;
            // The tube: black outside the picture, its edge soft.
            DrawRing(centre, radius, width + height, 0.0f, 360.0f, 96, BLACK);
            for (int ring = 0; ring < 8; ++ring)
            {
                const float inner = radius * (1.0f - 0.012f * static_cast<float>(ring + 1));
                DrawRing(centre, inner, radius, 0.0f, 360.0f, 96, Fade(BLACK, 0.16f));
            }
            // A plain post reticle: a fine cross, heavy bars from the sides and below stopping short of the middle.
            const float fine = std::max(1.0f, height / 900.0f);
            const float heavy = fine * 4.0f;
            const float gap = radius * 0.16f;
            const Color ink{ 8, 8, 8, 235 };
            DrawLineEx({ centre.x - radius, centre.y }, { centre.x + radius, centre.y }, fine, ink);
            DrawLineEx({ centre.x, centre.y - radius }, { centre.x, centre.y + radius }, fine, ink);
            DrawLineEx({ centre.x - radius, centre.y }, { centre.x - gap, centre.y }, heavy, ink);
            DrawLineEx({ centre.x + gap, centre.y }, { centre.x + radius, centre.y }, heavy, ink);
            DrawLineEx({ centre.x, centre.y + gap }, { centre.x, centre.y + radius }, heavy, ink);
            if (blend < 1.0f)
            {
                DrawRectangle(0, 0, static_cast<int>(width), static_cast<int>(height), Fade(BLACK, (1.0f - blend) * 2.0f));
            }
            return;
        }

        // A red dot: a point of light on the sight's own line, wherever the weapon points.
        if (held != nullptr && held->hasSight && IsFitted(*firearm, AttachmentKind::RedDot) && !inventoryScreen.IsOpen())
        {
            const float shown = std::clamp((SmoothStep(firearm->aimBlend) - 0.55f) / 0.3f, 0.0f, 1.0f) * (1.0f - SmoothStep(firearm->lowered));
            if (shown <= 0.0f)
            {
                return;
            }
            const Vector3 far = Vector3Add(held->sightEye, Vector3Scale(held->sightAhead, 80.0f));
            if (Vector3DotProduct(Vector3Subtract(far, view.position), Vector3Subtract(view.target, view.position)) <= 0.0f)
            {
                return;
            }
            const Vector2 dot = GetWorldToScreen(far, view);
            const float size = std::max(1.5f, height / 420.0f);
            DrawCircleV(dot, size * 2.4f, Fade(Color{ 255, 40, 30, 255 }, 0.18f * shown));
            DrawCircleV(dot, size, Fade(Color{ 255, 60, 45, 255 }, 0.95f * shown));
        }
    }

    std::optional<ViewModelPose> Application::PlayerViewModel(const Camera3D& view) const
    {
        const Firearm* firearm = world.Firearms().Get(player);
        const PlayerController* controller = world.Players().Get(player);
        if (firearm == nullptr || controller == nullptr || firearm->definition.viewModel.empty() || PlayerDead())
        {
            return std::nullopt; // Dropped when the player dies
        }

        ViewModelInput motion;
        motion.camera = view;
        motion.aim = firearm->aimBlend;
        motion.lowered = flyCamera ? 0.0f : firearm->lowered; // Seen from outside, the body's run carries it
        motion.action = firearm->action;
        motion.actionProgress = ActionProgress(*firearm);
        motion.timeSinceShot = static_cast<float>(world.GetSimulationTime() + accumulator - lastShotTime);
        motion.sway = AimSway(*firearm);
        motion.stridePhase = controller->feel.stridePhase;
        motion.bobStrength = controller->feel.bobStrength;
        motion.turnRate = turnRate;
        if (const CharacterBody* body = world.Characters().Get(player))
        {
            const float alpha = static_cast<float>(accumulator / config.fixedTimeStep);
            motion.handOnBolt = body->previousHandOnBolt + (body->handOnBolt - body->previousHandOnBolt) * alpha;
        }

        motion.weapon = &firearm->definition;
        motion.sight = FittedSight(*firearm, combat);
        motion.suppressor = IsFitted(*firearm, AttachmentKind::Suppressor) ? &combat.Attachment(AttachmentKind::Suppressor) : nullptr;
        // A pistol's slide stays back once the last round has gone.
        motion.slideLocked = firearm->definition.kind == FirearmKind::SemiAuto && !firearm->chambered && firearm->magazine == 0 &&
                             firearm->shotsFired > 0 && firearm->action != FirearmAction::MagazineIn;
        return ComputeViewModelPose(motion);
    }

    void Application::UpdateAudio(float frameSeconds)
    {
        AudioListener listener;
        if (state == GameState::Playing && worldBuilt)
        {
            const Camera3D view = ActiveCamera();
            const Vector3 forward{ view.target.x - view.position.x, view.target.y - view.position.y, view.target.z - view.position.z };
            const float length = std::sqrt(forward.x * forward.x + forward.y * forward.y + forward.z * forward.z);
            listener.position = view.position;
            if (length > 1e-5f)
            {
                listener.forward = { forward.x / length, forward.y / length, forward.z / length };
                // Horizontal right: forward x up.
                const float rx = -listener.forward.z;
                const float rz = listener.forward.x;
                const float rl = std::sqrt(rx * rx + rz * rz);
                if (rl > 1e-5f)
                {
                    listener.right = { rx / rl, 0.0f, rz / rl };
                }
            }
        }
        for (const SoundCue& cue : world.TakeSoundCues())
        {
            audio.Play(cue, listener);
        }
        // The river is heard from the nearest of it, a waterfall from where it falls.
        {
            const Vector2 here{ listener.position.x, listener.position.z };
            bool river = false;
            Vector3 nearestRiver{ 0.0f, 0.0f, 0.0f };
            float nearestDistance = 1.0e9f;
            for (const RiverLine& line : waters.Rivers())
            {
                if (line.points.size() < 2)
                {
                    continue;
                }
                // The nearest sample of its course will do.
                for (std::size_t i = 0; i < line.points.size(); ++i)
                {
                    const float dx = line.points[i].x - here.x;
                    const float dz = line.points[i].y - here.y;
                    const float dy = line.levels[i] - listener.position.y;
                    const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (distance < nearestDistance)
                    {
                        nearestDistance = distance;
                        nearestRiver = { line.points[i].x, line.levels[i], line.points[i].y };
                        river = true;
                    }
                }
            }
            if (river)
            {
                audio.SetEmitter("river", nearestRiver);
            }
            else
            {
                audio.ClearEmitter("river");
            }
            const Vector3* fall = nullptr;
            for (const Vector3& candidate : waterfalls)
            {
                if (fall == nullptr || Vector3Distance(candidate, listener.position) < Vector3Distance(*fall, listener.position))
                {
                    fall = &candidate;
                }
            }
            if (fall != nullptr)
            {
                audio.SetEmitter("waterfall", *fall);
            }
            else
            {
                audio.ClearEmitter("waterfall");
            }
        }
        // The player's own heartbeat: faint while the Stalker is about, loud as it comes (loops bound to these
        // "emitters", which are wherever the listener is: all round, at full strength).
        const StalkerPresence presence = PresenceOfStalker(world);
        for (const auto& [name, on] : { std::pair{ "stalked", presence.stalked }, std::pair{ "attacked", presence.attacked } })
        {
            if (on && state == GameState::Playing)
            {
                audio.SetEmitter(name, listener.position);
            }
            else
            {
                audio.ClearEmitter(name);
            }
        }
        const StalkerHush hush = HushForStalker(world);
        audio.SetAmbienceHush(hush.amount, hush.fade);
        audio.Update(frameSeconds, listener);
    }

    HudStatus Application::PlayerHudStatus() const
    {
        HudStatus status;
        if (const Firearm* firearm = world.Firearms().Get(player))
        {
            status.firearm = firearm->definition.kind != FirearmKind::Melee; // A knife has no rounds to count
            status.magazine = firearm->magazine;
            status.chambered = firearm->chambered;
            const Inventory* carried = world.Inventories().Get(player);
            status.reserve = carried != nullptr ? CountItem(*carried, AmmunitionFor(*carried, items)) : firearm->reserve; // What is carried
            status.crosshair = firearm->aimBlend < 0.5f && firearm->definition.kind != FirearmKind::Melee;
        }
        if (const BodyHealth* body = world.BodyHealths().Get(player))
        {
            status.hasBody = true;
            for (std::size_t i = 0; i < BodyPartCount; ++i)
            {
                const BodyPart part = static_cast<BodyPart>(i);
                status.body[i].health = CurrentHealth(*body, part);
                status.body[i].maxHealth = MaximumHealth(*body, part);
                status.body[i].fraction = status.body[i].health / status.body[i].maxHealth;
                status.body[i].bleeding = body->parts[i].bleeding;
                status.body[i].fractured = body->parts[i].fractured;
            }
            status.health = TotalHealth(*body);
            status.maxHealth = TotalMaximumHealth(*body);
            status.hits = body->hits;
            if (const Needs* needs = world.NeedsStore().Get(player))
            {
                status.needs.shown = true;
                status.needs.energy = needs->energy;
                status.needs.hydration = needs->hydration;
                status.needs.hungry = Hungry(*needs, body->definition.needs);
                status.needs.starving = Starving(*needs);
                status.needs.thirsty = Thirsty(*needs, body->definition.needs);
                status.needs.dehydrated = Dehydrated(*needs);
            }
        }
        status.useProgress = UseProgress(world, player).value_or(-1.0f);
        status.showHealth = input.IsDown(InputAction::ShowHealth);
        return status;
    }

    bool Application::PlayerDead() const
    {
        const BodyHealth* body = world.BodyHealths().Get(player);
        return body != nullptr && body->dead;
    }

    std::string Application::CauseOfDeath() const
    {
        const BodyHealth* body = world.BodyHealths().Get(player);
        if (body == nullptr || !body->dead)
        {
            return {};
        }
        switch (body->causeOfDeath)
        {
        case DamageKind::Bullet:
            return body->lastHitPart == body->fatalPart
                       ? std::format("Shot in the {}", DisplayName(body->lastHitPart))
                       : std::format("Shot in the {}; the {} gave out", DisplayName(body->lastHitPart), DisplayName(body->fatalPart));
        case DamageKind::Bleeding:
            return "Bled out";
        case DamageKind::Fall:
            return "Killed by a fall";
        case DamageKind::Hunger:
            return "Starved";
        case DamageKind::Thirst:
            return "Died of thirst";
        case DamageKind::Blade:
            return body->lastHitPart == body->fatalPart
                       ? std::format("Stabbed in the {}", DisplayName(body->lastHitPart))
                       : std::format("Stabbed in the {}; the {} gave out", DisplayName(body->lastHitPart), DisplayName(body->fatalPart));
        }
        return "Killed";
    }

    void Application::HurtPlayer(const ScriptedInjury& injury)
    {
        BodyHealth* body = world.BodyHealths().Get(player);
        if (body == nullptr)
        {
            return;
        }
        // A wound as the rifle's bullets give, unless it says what it does.
        const Firearm* firearm = world.Firearms().Get(player);
        const WoundChances chances = injury.bleeding != Bleeding::None || injury.fracture || firearm == nullptr
                                         ? WoundChances{} : firearm->definition.wounds;
        // As if shot from in front.
        const PlayerController* controller = world.Players().Get(player);
        const Vector3 direction = controller != nullptr ? Vector3Negate(ForwardFromYaw(controller->yaw)) : Vector3{ 0.0f, 0.0f, 1.0f };
        const WoundResult wound = Wound(*body, injury.part, injury.damage, chances, DamageKind::Bullet, direction);
        BodyHealth::Part& part = body->parts[static_cast<std::size_t>(injury.part)];
        if (!body->dead && injury.bleeding != Bleeding::None && part.bleeding != Bleeding::Heavy)
        {
            part.bleeding = injury.bleeding;
            part.bleedingTime = 0.0f;
        }
        part.fractured = part.fractured || (injury.fracture && (IsArm(injury.part) || IsLeg(injury.part)));
        world.EmitSound("impact_flesh", EyePosition(world, player, playerSettings), 0.7f, true);
        Log::Info("Player hurt in the {}: {:.0f} health lost{}{}{}", DisplayName(injury.part), wound.damage,
                  part.bleeding == Bleeding::Heavy ? ", heavy bleeding" : (part.bleeding == Bleeding::Light ? ", bleeding" : ""),
                  part.fractured ? ", bone broken" : "", body->dead ? " - killed" : "");
    }

    void Application::GiveStartingKit()
    {
        world.Inventories().Set(player, MakeStartingInventory(items));
        const ItemDefinition* weapon = items.Find(world.Inventories().Get(player)->weapon);
        if (weapon != nullptr && weapon->firearm)
        {
            world.Firearms().Set(player, MakeFirearm(*weapon->firearm, 0)); // Its spare rounds are in the inventory
        }
        else
        {
            world.Firearms().Remove(player);
            world.Inventories().Get(player)->weapon = InvalidItem;
        }
    }

    std::filesystem::path Application::SavePath() const
    {
        return config.saveFile.empty() ? Assets::Root() / "saves" / "save.json" : std::filesystem::path(config.saveFile);
    }

    void Application::RestAt(EntityID place)
    {
        if (PlayerDead())
        {
            return;
        }
        // Not while they are hunting: a save in the middle of a fight could be one there is no getting out of.
        if (PlayerHunted(world))
        {
            hud.ShowMessage("You can't rest with them hunting you.", 2.5f);
            return;
        }
        StopUsing(world, player);
        const StableId* name = world.StableIds().Get(place);
        SaveNow(name != nullptr ? name->id : std::string());
    }

    int Application::InteriorAt(Vector3 feet) const
    {
        for (std::size_t i = 0; i < interiors.size(); ++i)
        {
            if (Inside(interiors[i], feet))
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    void Application::UpdateInteriors(float stepSeconds)
    {
        const Transform* transform = world.Transforms().Get(player);
        if (transform == nullptr || PlayerDead() || interiors.empty())
        {
            return;
        }
        const int now = InteriorAt(transform->position);
        if (now != insideInterior)
        {
            insideInterior = now;
            autosavePending = now >= 0;
            autosaveCheck = 0.0f;
            if (now >= 0 && now != startInterior)
            {
                WakeStalker(world); // They have got somewhere: from now on it comes
            }
        }
        if (!autosavePending)
        {
            return;
        }
        // Saved on coming in; if they are being hunted (or it is coming at them), once that is over.
        autosaveCheck -= stepSeconds;
        if (autosaveCheck > 0.0f)
        {
            return;
        }
        autosaveCheck = 1.0f;
        if (PlayerHunted(world) || PresenceOfStalker(world).attacked)
        {
            return;
        }
        autosavePending = false;
        SaveNow(interiors[static_cast<std::size_t>(now)].name);
    }

    bool Application::SaveNow(const std::string& place)
    {
        const auto start = std::chrono::steady_clock::now();
        SaveGame save = CaptureSave(world, player, items);
        save.region = config.regionFile;
        save.place = place;
        std::string error;
        if (!WriteSaveFile(SavePath(), save, error))
        {
            Log::Error("Saving: {}", error);
            hud.ShowMessage("Couldn't save.", 2.5f);
            return false;
        }
        Log::Info("Saved to {} ({} characters, {} containers, {} doors, {} things lying about; {:.1f} ms)", SavePath().string(),
                  save.characters.size(), save.containers.size(), save.doors.size(), save.pickups.size(),
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        hud.ShowMessage("Saved.", 2.0f);
        return true;
    }

    bool Application::LoadSave()
    {
        const auto start = std::chrono::steady_clock::now();
        std::string error;
        const std::optional<SaveGame> save = ReadSaveFile(SavePath(), error);
        if (!save)
        {
            Log::Warning("Loading: {}", error);
            return false;
        }
        if (save->region != config.regionFile)
        {
            Log::Warning("Loading: the save was made in {}, not {}", save->region, config.regionFile);
            return false;
        }
        SetInventoryOpen(false);
        world.ResetTo(builtWorld);
        for (const std::string& warning : ApplySave(world, player, *save, items))
        {
            Log::Warning("Loading: {}", warning);
        }
        PrepareItems(world, items);
        MakeBodiesSearchable(world);
        collision.UpdateMovable(world);
        ResetPlay();
        Log::Info("Loaded the save from {} (made at {}; {:.1f} ms)", SavePath().string(), save->place.empty() ? "?" : save->place,
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        return true;
    }

    bool Application::HasSave() const
    {
        std::error_code ignored;
        return std::filesystem::is_regular_file(SavePath(), ignored);
    }

    void Application::TryAgain()
    {
        if (HasSave() && LoadSave())
        {
            return;
        }
        StartOver();
    }

    void Application::StartOver()
    {
        // Everything as the region built it: the player back at the start
        // with what they start with, the dead alive again, the loot back.
        SetInventoryOpen(false);
        world.ResetTo(builtWorld);
        collision.UpdateMovable(world);
        ResetPlay();
        const Vector3 at = world.Transforms().Get(player)->position;
        Log::Info("Starting over at ({:.2f}, {:.2f}, {:.2f})", at.x, at.y, at.z);
    }

    void Application::ResetPlay()
    {
        fireRequested = false;
        reloadRequested = false;
        interactRequested = false;
        hurtRequested = false;
        aimHeld = false;
        lastShotsFired = 0;
        lastShotTime = -100.0;
        turnRate = { 0.0f, 0.0f };
        spawnTime = world.GetSimulationTime();
        // Wherever they now are (a save made indoors is loaded indoors): nothing is saved or let loose for being there.
        if (const Transform* transform = world.Transforms().Get(player))
        {
            insideInterior = InteriorAt(transform->position);
        }
        autosavePending = false;
        deathTime = -1.0;
        escapeTime = -1.0;
        hud.Reset();
        if (state == GameState::Playing)
        {
            DisableCursor(); // Mouse-look again (the death screen had freed it)
        }
        skipNextMouseLook = true;
    }

    void Application::GiveStartingNeeds()
    {
        Needs needs = MakeNeeds(health.needs);
        if (config.startNeeds) // Development: --needs
        {
            needs.energy = std::clamp(config.startNeeds->x, 0.0f, 100.0f);
            needs.hydration = std::clamp(config.startNeeds->y, 0.0f, 100.0f);
        }
        world.NeedsStore().Set(player, needs);
    }

    void Application::SetInventoryOpen(bool open, EntityID target)
    {
        if (open == inventoryScreen.IsOpen())
        {
            return;
        }
        if (searching != InvalidEntity)
        {
            StopSearching(world, searching);
        }
        searching = open ? target : InvalidEntity;
        if (open)
        {
            inventoryScreen.Open();
            EnableCursor();
            interactRequested = false;
            fireRequested = false;
            reloadRequested = false;
        }
        else
        {
            inventoryScreen.Close();
            if (state == GameState::Playing)
            {
                DisableCursor(); // Mouse-look again
                skipNextMouseLook = true;
            }
        }
    }

    InventoryView Application::PlayerInventoryView() const
    {
        InventoryView view;
        view.inventory = world.Inventories().Get(player);
        view.items = &items;
        if (const Firearm* firearm = world.Firearms().Get(player))
        {
            view.magazine = firearm->magazine;
            view.chambered = firearm->chambered;
            view.fitted = firearm->fitted;
        }
        for (std::size_t i = 0; i < AttachmentKindCount; ++i)
        {
            view.attachmentItems[i] = ItemIdFromName(combat.attachments[i].item);
        }
        view.icon = [this](ItemID item) { return renderer ? renderer->ItemIcon(item) : nullptr; };
        view.loot = searching != InvalidEntity ? SearchedSlots(world, searching) : nullptr;
        const HudStatus status = PlayerHudStatus();
        view.hasBody = status.hasBody;
        view.body = status.body;
        view.health = status.health;
        view.maxHealth = status.maxHealth;
        view.needs = status.needs;
        if (const ItemUse* use = world.ItemUses().Get(player))
        {
            view.usingSlot = use->slot;
            view.useProgress = status.useProgress;
        }
        return view;
    }

    std::pair<Vector3, float> Application::DropPlace() const
    {
        // Just in front of the feet (a little to one side or the other, so
        // things dropped together don't lie in one another), on whatever is
        // there (the floor, the ground), unless a wall is in the way: then
        // nearer the feet.
        constexpr float Waist = 0.5f;
        const Vector3 feet = world.Transforms().Get(player)->position;
        const float yaw = world.Players().Get(player)->yaw;
        const float aside = static_cast<float>(GetRandomValue(-35, 35)) * DEG2RAD;
        const Vector3 forward = ForwardFromYaw(yaw + aside);
        const Vector3 waist{ feet.x, feet.y + Waist, feet.z };
        const float most = static_cast<float>(GetRandomValue(45, 70)) * 0.01f;
        float reach = most;
        if (const std::optional<RayHit> wall = collision.Raycast(waist, forward, most + 0.15f))
        {
            reach = std::max(0.0f, wall->distance - 0.15f);
        }
        const Vector3 above = Vector3Add(waist, Vector3Scale(forward, reach));
        float ground = feet.y;
        if (const std::optional<RayHit> below = collision.Raycast(above, { 0.0f, -1.0f, 0.0f }, Waist + 1.0f))
        {
            ground = below->point.y;
        }
        return { { above.x, ground, above.z }, yaw + static_cast<float>(GetRandomValue(-40, 40)) * DEG2RAD };
    }

    void Application::CarryOut(const InventoryRequest& request)
    {
        using Kind = InventoryRequest::Kind;
        Inventory* inventory = world.Inventories().Get(player);
        if (inventory == nullptr)
        {
            return;
        }
        // The screen numbers the inventory's slots from 0 and what is searched from LootSlot.
        const auto slotsOf = [&](int slot) -> std::vector<ItemStack>* {
            if (InventoryScreen::IsLoot(slot))
            {
                return searching != InvalidEntity ? SearchedSlots(world, searching) : nullptr;
            }
            return slot >= 0 ? &inventory->slots : nullptr;
        };
        const auto indexOf = [](int slot) { return InventoryScreen::IsLoot(slot) ? slot - InventoryScreen::LootSlot : slot; };
        switch (request.kind)
        {
        case Kind::None:
            break;
        case Kind::Close:
            SetInventoryOpen(false);
            break;
        case Kind::Move:
            if (std::vector<ItemStack>* from = slotsOf(request.from), *to = slotsOf(request.to); from != nullptr && to != nullptr)
            {
                MoveStack(*from, indexOf(request.from), *to, indexOf(request.to), items);
                if (from != to)
                {
                    world.EmitSound("item_pickup", Vector3Add(world.Transforms().Get(player)->position, { 0.0f, 1.0f, 0.0f }), 0.7f, true);
                }
            }
            break;
        case Kind::Transfer:
            if (std::vector<ItemStack>* from = slotsOf(request.from), *to = slotsOf(InventoryScreen::IsLoot(request.from) ? 0 : InventoryScreen::LootSlot);
                from != nullptr && to != nullptr)
            {
                const ItemStack before = (*from)[static_cast<std::size_t>(indexOf(request.from))];
                if (TransferStack(*from, indexOf(request.from), *to, items) > 0)
                {
                    world.EmitSound("item_pickup", Vector3Add(world.Transforms().Get(player)->position, { 0.0f, 1.0f, 0.0f }), 0.7f, true);
                }
                else
                {
                    hud.ShowMessage(std::format("No room for the {}.", StackName(items, { before.item, 1 })), 2.0f);
                }
            }
            break;
        case Kind::Drop:
        {
            const auto [at, yaw] = DropPlace();
            std::vector<ItemStack>* from = slotsOf(request.from);
            const ItemStack dropped = from != nullptr ? DropFromSlots(world, *from, indexOf(request.from), at, yaw) : ItemStack{};
            if (dropped.item != InvalidItem)
            {
                world.EmitSound("item_pickup", at);
                hud.ShowMessage("Dropped " + StackName(items, dropped) + ".");
            }
            break;
        }
        case Kind::Use:
        {
            const std::optional<BodyPart> part =
                request.to >= 0 && request.to < static_cast<int>(BodyPartCount) ? std::optional{ static_cast<BodyPart>(request.to) } : std::nullopt;
            if (const std::string why = StartUsing(world, player, items, request.from, part); !why.empty())
            {
                hud.ShowMessage(why, 2.0f);
            }
            else
            {
                world.EmitSound("item_pickup", Vector3Add(world.Transforms().Get(player)->position, { 0.0f, 1.0f, 0.0f }), 0.5f, true);
            }
            break;
        }
        case Kind::ToWeapon:
        case Kind::Stow:
        case Kind::Detach:
        {
            const std::string why = request.kind == Kind::ToWeapon ? TakeToWeapon(world, player, request.from, items)
                                    : request.kind == Kind::Stow   ? PutAwayWeapon(world, player, request.to, items)
                                    : request.to >= 0 && request.to < static_cast<int>(AttachmentKindCount)
                                          ? TakeOffWeapon(world, player, static_cast<AttachmentKind>(request.to), items)
                                          : std::string("Nothing to take off.");
            if (!why.empty())
            {
                hud.ShowMessage(why, 2.0f);
            }
            else
            {
                world.EmitSound("item_pickup", Vector3Add(world.Transforms().Get(player)->position, { 0.0f, 1.0f, 0.0f }), 0.6f, true);
                inventoryScreen.Choose(InventoryScreen::NoSlot);
            }
            break;
        }
        case Kind::DropWeapon:
        {
            const ItemDefinition* weapon = items.Find(inventory->weapon);
            const auto [at, yaw] = DropPlace();
            if (LayDownWeapon(world, player, at, yaw + 1.3f) != InvalidEntity) // Across in front
            {
                world.EmitSound("rifle_drop", at, 0.6f);
                hud.ShowMessage(std::format("Put down the {}.", weapon != nullptr ? weapon->name : "weapon"));
            }
            break;
        }
        }
    }

    void Application::SendAgentsWhereLooking(bool running)
    {
        const PlayerController* controller = world.Players().Get(player);
        if (controller == nullptr)
        {
            return;
        }
        const std::optional<RayHit> hit = collision.Raycast(EyePosition(world, player, playerSettings), LookDirection(*controller), 300.0f);
        if (!hit)
        {
            hud.ShowMessage("Look at the ground to send them there", 2.0f);
            return;
        }
        std::vector<EntityID> agents;
        world.NavAgents().ForEach([&](EntityID entity, const NavAgent&) { agents.push_back(entity); });
        for (const EntityID entity : agents)
        {
            SendTo(world, entity, hit->point, running);
        }
        hud.ShowMessage(std::format("{} sent {} there", agents.size(), running ? "running" : "walking"), 2.0f);
    }

    void Application::DrawPerception(const Camera3D& view) const
    {
        // In the world: each scavenger's view (sharp and peripheral edges) on
        // the ground, and a line to where it thinks the player is.
        BeginMode3D(view);
        rlDrawRenderBatchActive();
        rlDisableDepthTest();
        world.Perceptions().ForEach([&](EntityID entity, const Perception& perception) {
            const Vector3 eye = EyeOf(world, entity);
            const Vector3 facing = FacingOf(world, entity);
            const Vector3 feet = world.Transforms().Get(entity)->position;
            const Vector3 base{ feet.x, feet.y + 0.1f, feet.z };
            for (const auto& [angle, colour] : { std::pair{ perception.definition.viewAngle, Color{ 255, 255, 255, 150 } },
                                                 std::pair{ perception.definition.peripheralAngle, Color{ 255, 255, 255, 60 } } })
            {
                for (const float side : { -1.0f, 1.0f })
                {
                    const Vector3 edge = Vector3RotateByAxisAngle(facing, { 0.0f, 1.0f, 0.0f }, angle * side);
                    DrawLine3D(base, Vector3Add(base, Vector3Scale(edge, 12.0f)), colour);
                }
            }
            if (perception.knowsWhere)
            {
                const Color colour = perception.level == Awareness::Alert ? RED : YELLOW;
                const Vector3 at = perception.known.position;
                DrawLine3D(eye, { at.x, at.y + 0.1f, at.z }, colour);
                DrawLine3D({ at.x - 0.4f, at.y + 0.1f, at.z - 0.4f }, { at.x + 0.4f, at.y + 0.1f, at.z + 0.4f }, colour);
                DrawLine3D({ at.x - 0.4f, at.y + 0.1f, at.z + 0.4f }, { at.x + 0.4f, at.y + 0.1f, at.z - 0.4f }, colour);
                // How unsure of it by now (the ring), and where it expects them to have got to.
                const double now = world.GetSimulationTime();
                const float unsure = Uncertainty(perception.known, perception.definition, now);
                if (unsure > 0.3f)
                {
                    DrawCircle3D({ at.x, at.y + 0.1f, at.z }, unsure, { 1.0f, 0.0f, 0.0f }, 90.0f, Fade(colour, 0.6f));
                }
                const Vector3 expected = Expected(perception.known, perception.definition, now);
                DrawLine3D({ at.x, at.y + 0.1f, at.z }, { expected.x, expected.y + 0.1f, expected.z }, Fade(colour, 0.6f));
            }
        });
        // The Stalker (violet): a line from it to the player (it always knows), and a pillar over it to find it by.
        world.Stalkers().ForEach([&](EntityID entity, const Stalker& stalker) {
            const Color colour{ 200, 110, 255, 255 };
            const Vector3 eye = EyeOf(world, entity);
            DrawLine3D(eye, { eye.x, eye.y + 30.0f, eye.z }, colour);
            if (stalker.memory.knows)
            {
                const Vector3 at = stalker.memory.known.position;
                DrawLine3D(eye, { at.x, at.y + 0.2f, at.z }, Fade(colour, 0.6f));
            }
        });
        // Members of a group near enough to pass things on: joined by a line. Its round, and where it is going now.
        world.Groups().ForEach([&](EntityID, const Group& group) {
            for (std::size_t i = 0; group.route.size() > 1 && i < group.route.size(); ++i)
            {
                const Vector3 from = group.route[i];
                const Vector3 to = group.route[(i + 1) % group.route.size()];
                DrawLine3D({ from.x, from.y + 0.3f, from.z }, { to.x, to.y + 0.3f, to.z }, Color{ 90, 200, 255, 90 });
            }
            DrawCircle3D({ group.objective.x, group.objective.y + 0.3f, group.objective.z }, group.definition.arriveRadius, { 1.0f, 0.0f, 0.0f },
                         90.0f, Color{ 90, 200, 255, 200 });
            for (std::size_t i = 0; i < group.members.size(); ++i)
            {
                for (std::size_t j = i + 1; j < group.members.size(); ++j)
                {
                    if (!IsLiving(world, group.members[i]) || !IsLiving(world, group.members[j]))
                    {
                        continue;
                    }
                    const Vector3 a = EyeOf(world, group.members[i]);
                    const Vector3 b = EyeOf(world, group.members[j]);
                    if (Vector3Distance(a, b) <= enemies.group.shareRadius)
                    {
                        DrawLine3D(a, b, Color{ 90, 200, 255, 150 });
                    }
                }
            }
        });
        rlDrawRenderBatchActive();
        rlEnableDepthTest();
        EndMode3D();

        // Over each head: how aware it is (grey unaware, amber suspicious, red alerted) and whether it sees you.
        world.Perceptions().ForEach([&](EntityID entity, const Perception& perception) {
            const Vector3 eye = EyeOf(world, entity);
            const Vector3 above{ eye.x, eye.y + 0.45f, eye.z };
            if (Vector3DotProduct(Vector3Subtract(above, view.position), Vector3Subtract(view.target, view.position)) <= 0.0f)
            {
                return; // Behind the camera
            }
            const Vector2 at = GetWorldToScreen(above, view);
            const Color colour = perception.level == Awareness::Alert ? Color{ 230, 50, 40, 255 }
                                 : perception.level == Awareness::Suspicious ? Color{ 240, 180, 40, 255 }
                                                                             : Color{ 200, 200, 200, 255 };
            constexpr int Width = 60;
            const int x = static_cast<int>(at.x) - Width / 2;
            const int y = static_cast<int>(at.y);
            DrawRectangle(x - 1, y - 1, Width + 2, 8, Color{ 0, 0, 0, 160 });
            DrawRectangle(x, y, static_cast<int>(Width * std::clamp(perception.awareness, 0.0f, 1.0f)), 6, colour);
            const char* state = perception.level == Awareness::Alert ? "!" : perception.level == Awareness::Suspicious ? "?" : "";
            // Its place in its group: L leads (whoever does now), S scout, F flanker, R rifleman.
            std::string role;
            if (const GroupMember* member = world.GroupMembers().Get(entity))
            {
                const Group* group = world.Groups().Get(member->group);
                role = group != nullptr && group->leader == entity ? "L " : member->role == GroupRole::Scout ? "S "
                       : member->role == GroupRole::Flanker ? "F " : "R ";
            }
            if (const Group* group = GroupOf(world, entity); group != nullptr && group->leader == entity)
            {
                role = std::format("L {} ", ToString(group->state)); // The leader's says what the group is doing
            }
            if (const Stalker* stalker = world.Stalkers().Get(entity))
            {
                // The Stalker's says what it is doing, and how sure it is of where the player is.
                const bool waiting = stalker->state == StalkerState::Dormant || stalker->state == StalkerState::Repositioning;
                role = waiting ? std::format("STALKER {} {:.0f} s ", ToString(stalker->state), std::max(stalker->pause, 0.0f))
                               : std::format("STALKER {} ", ToString(stalker->state));
            }
            const std::string label = std::format("{}{}{}", role, state,
                                                  perception.seesTarget ? std::format(" sees {:.0f}%", perception.visible * 100.0f) : "");
            DrawUiText(label.c_str(), x, y - 16, 14, colour);
        });

        // What the Director has on record: the latest events, newest first (down the right).
        const std::vector<WorldEvent>& events = world.WorldEvents();
        const double now = world.GetSimulationTime();
        int line = 0;
        for (auto event = events.rbegin(); event != events.rend() && line < 10; ++event, ++line)
        {
            const std::string text = std::format("{:.0f} s ago  {}  ({:.0f}, {:.0f})", now - event->time, ToString(event->type),
                                                 event->location.x, event->location.z);
            const int width = MeasureUiText(text.c_str(), 14);
            DrawRectangle(GetScreenWidth() - width - 20, 12 + line * 18, width + 12, 18, Color{ 0, 0, 0, 140 });
            DrawUiText(text.c_str(), GetScreenWidth() - width - 14, 14 + line * 18, 14, Color{ 225, 225, 215, 255 });
        }
    }

    void Application::DrawNavigation(const Camera3D& view) const
    {
        // Within 12 m of the camera: blocked cells red, doorways blue, open
        // ground faint green (every other cell); every path as a yellow line.
        BeginMode3D(view);
        rlDrawRenderBatchActive();
        constexpr float Reach = 12.0f;
        const float cell = navGrid.CellSize();
        const int middle = navGrid.CellAt(view.position.x, view.position.z);
        const int span = static_cast<int>(Reach / cell);
        const int column0 = middle >= 0 ? middle % navGrid.Width() : 0;
        const int row0 = middle >= 0 ? middle / navGrid.Width() : 0;
        for (int row = row0 - span; middle >= 0 && row <= row0 + span; ++row)
        {
            for (int column = column0 - span; column <= column0 + span; ++column)
            {
                if (row < 0 || column < 0 || row >= navGrid.Depth() || column >= navGrid.Width())
                {
                    continue;
                }
                const int index = row * navGrid.Width() + column;
                const bool walkable = navGrid.Walkable(index);
                const bool door = navGrid.DoorAt(index) != InvalidEntity;
                if (walkable && !door && (row + column) % 2 != 0)
                {
                    continue;
                }
                const Color colour = !walkable ? Color{ 230, 40, 30, 150 } : door ? Color{ 40, 120, 255, 170 } : Color{ 60, 220, 90, 80 };
                const Vector3 at = navGrid.CellCentre(index);
                DrawCube({ at.x, at.y + 0.03f, at.z }, cell * 0.8f, 0.02f, cell * 0.8f, colour);
            }
        }
        rlDrawRenderBatchActive();
        rlDisableDepthTest();
        world.NavAgents().ForEach([&](EntityID, const NavAgent& agent) {
            for (std::size_t i = std::max<std::size_t>(agent.next, 1); i < agent.path.size(); ++i)
            {
                const Vector3 a = agent.path[i - 1];
                const Vector3 b = agent.path[i];
                DrawLine3D({ a.x, a.y + 0.1f, a.z }, { b.x, b.y + 0.1f, b.z }, YELLOW);
                DrawSphere({ b.x, b.y + 0.1f, b.z }, 0.08f, YELLOW);
            }
        });
        rlDrawRenderBatchActive();
        rlEnableDepthTest();
        EndMode3D();
    }

    void Application::DrawHitZones(const Camera3D& view) const
    {
        static constexpr std::array<Color, BodyPartCount> Colours{ RED, ORANGE, YELLOW, SKYBLUE, BLUE, LIME, GREEN };
        std::vector<HitCapsule> capsules;
        BeginMode3D(view);
        rlDrawRenderBatchActive();
        rlDisableDepthTest(); // Seen through the body, to compare with its outline
        world.Characters().ForEach([&](EntityID entity, const CharacterBody&) {
            if (entity == player && !flyCamera)
            {
                return; // Seen from inside
            }
            CharacterHitZones(world, characterRigs, entity, capsules);
            for (const HitCapsule& capsule : capsules)
            {
                DrawCapsuleWires(capsule.from, capsule.to, capsule.radius, 6, 3, Colours[static_cast<std::size_t>(capsule.part)]);
            }
        });
        rlDrawRenderBatchActive();
        rlEnableDepthTest();
        EndMode3D();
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
            renderer->AddImpacts(world.TakeImpacts());
            renderer->UpdateEffects(frameSeconds);
            // The rifle is where the player holds it, whichever camera is looking.
            const Camera3D eyes = flyCamera ? PlayerView() : view;
            std::optional<ViewModelPose> viewModel = player != InvalidEntity ? PlayerViewModel(eyes) : std::nullopt;
            const float alpha = static_cast<float>(accumulator / config.fixedTimeStep);
            CollectCharacterDraws(world, characterRigs, alpha, static_cast<float>(config.fixedTimeStep), characterDraws);
            if (player != InvalidEntity)
            {
                PlayerBodyView body;
                body.eye = Vector3Add(eyes.position, LookDownShift()); // The body's eye, not where the camera is drawn back to
                body.alpha = alpha;
                body.stepSeconds = static_cast<float>(config.fixedTimeStep);
                body.firstPerson = !flyCamera;
                Matrix carried{};
                const Matrix eyeFrame = MatrixInvert(GetCameraMatrix(eyes));
                body.viewFrame = &eyeFrame;
                if (viewModel)
                {
                    const Firearm& firearm = *world.Firearms().Get(player);
                    body.rifle = &viewModel->rifle;
                    body.bolt = &viewModel->bolt;
                    body.hands = &firearm.definition.hands;
                    body.twoHanded = firearm.definition.twoHanded;
                    body.lowered = flyCamera && firearm.definition.kind == FirearmKind::BoltAction
                                       ? SmoothStep(firearm.lowered) : 0.0f; // From the eye, the view holds it low
                    body.carried = &carried;
                }
                characterDraws.emplace_back();
                if (!PosePlayerBody(world, player, characterRigs, playerSettings, body, characterDraws.back()))
                {
                    characterDraws.pop_back();
                }
                else if (viewModel && body.lowered > 0.0f)
                {
                    MoveViewModel(*viewModel, carried); // Running: where the body carries it
                }
            }
            // Looking through a scope there is no weapon to see, only its picture.
            const Firearm* inHand = world.Firearms().Get(player);
            const bool scoped = !flyCamera && inHand != nullptr && ScopeBlend(*inHand) >= 0.5f;
            const RenderStats renderStats = renderer->Render(world, view, static_cast<float>(world.GetSimulationTime()),
                                                             viewModel && !scoped ? &*viewModel : nullptr, characterDraws, flyCamera);
            DrawSightPicture(view, viewModel ? &*viewModel : nullptr);

            if (config.showHitZones)
            {
                DrawHitZones(view);
            }
            if (config.showNavigation)
            {
                DrawNavigation(view);
            }
            if (config.showPerception)
            {
                DrawPerception(view);
            }
            if (Escaped())
            {
                EscapeScreen escape;
                escape.secondsSince = escapedFor;
                escape.secondsTaken = static_cast<float>(escapeTime - spawnTime);
                escape.mouse = input.GetMousePosition();
                hud.DrawEscapeScreen(escape);
            }
            else if (PlayerDead() && !flyCamera)
            {
                DeathScreen death;
                death.cause = CauseOfDeath();
                const double now = world.GetSimulationTime() + accumulator;
                death.secondsSinceDeath = static_cast<float>(now - deathTime);
                death.secondsSurvived = static_cast<float>(deathTime - spawnTime);
                death.mouse = input.GetMousePosition();
                hud.DrawDeathScreen(death, PlayerHudStatus());
            }
            else if (!flyCamera && !PlayerDead())
            {
                HudStatus status = PlayerHudStatus();
                status.crosshair = status.crosshair && !inventoryScreen.IsOpen();
                if (const PlayerController* controller = world.Players().Get(player); controller != nullptr && !inventoryScreen.IsOpen())
                {
                    // Yaw 0 looks north (-Z) and turns left as it grows: the heading is its opposite, 0 to 360.
                    const float heading = std::fmod(-controller->yaw * RAD2DEG, 360.0f);
                    status.heading = heading < 0.0f ? heading + 360.0f : heading;
                }
                status.hasBody = status.hasBody && !inventoryScreen.IsOpen(); // The inventory shows it
                hud.Draw(interactionPrompt, "E", status);
                inventoryScreen.Draw(PlayerInventoryView());
            }
            if (config.handEditor && handEditorWait == 0)
            {
                if (const Firearm* firearm = world.Firearms().Get(player))
                {
                    handEditor.Draw(firearm->definition);
                }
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
                stats.culledInstances = renderStats.culledInstances;
                stats.instancesPerLod = renderStats.instancesPerLod;
                stats.impostors = renderStats.impostors;
                stats.terrainChunks = renderStats.terrainChunks;
                stats.terrainChunkCount = renderStats.terrainChunkCount;
                stats.grassTufts = renderStats.grassTufts;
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

        const bool lastFrame = config.quitAfterFrames > 0 && currentFrame + 1 >= config.quitAfterFrames;
        const bool sequenceFrame = std::find(config.screenshotFrames.begin(), config.screenshotFrames.end(), currentFrame) !=
                                   config.screenshotFrames.end();
        if (sequenceFrame && !config.screenshotFile.empty())
        {
            std::string file = config.screenshotFile;
            const std::size_t dot = file.rfind('.');
            file.insert(dot == std::string::npos ? file.size() : dot, "_" + std::to_string(currentFrame));
            rlDrawRenderBatchActive();
            TakeScreenshot(file.c_str());
        }
        if (lastFrame && !config.screenshotFile.empty())
        {
            rlDrawRenderBatchActive(); // The HUD's drawing is still batched
            TakeScreenshot(config.screenshotFile.c_str()); // Before the buffers swap
        }
        EndDrawing();
    }
}
