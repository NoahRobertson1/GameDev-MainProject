#include "core/Application.h"

#include "audio/SoundBank.h"
#include "ai/Behaviour.h"
#include "ai/CharacterSounds.h"
#include "ai/EnemyLoader.h"
#include "ai/Perception.h"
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
#include "health/BodyHealth.h"
#include "health/HealthLoader.h"
#include "interaction/Interaction.h"
#include "navigation/NavAgent.h"
#include "player/PlayerBody.h"
#include "world/HitMesh.h"
#include "world/RegionBuilder.h"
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
#include <string>
#include <utility>
#include <vector>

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

        // Limping: how far above the lean's pivot the eyes are (metres, for
        // the swaying camera) and how much of the lean tilts the view.
        constexpr float LimpSwayHeight = 0.6f;
        constexpr float LimpRoll = 0.3f;

        // The terrain layers' materials: 0 forest floor, 1 grass, 2 mud, 3 rock.
        constexpr SurfaceMaterial TerrainLayerMaterials[4]{ SurfaceMaterial::Forest, SurfaceMaterial::Grass,
                                                            SurfaceMaterial::Mud, SurfaceMaterial::Rock };

        // The player and another person are kept at least this far apart (metres, both bodies' radii).
        constexpr float PeopleApart = 0.7f;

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
        struct RendererScope
        {
            std::optional<Renderer>& renderer;
            ~RendererScope() { renderer.reset(); }
        } rendererScope{ renderer };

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

        if (PlayerDead() && input.IsPressed(InputAction::MenuConfirm))
        {
            RespawnPlayer(); // From the death screen
        }
        if (input.IsPressed(InputAction::DebugHurt))
        {
            hurtRequested = true;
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
        else if (PlayerController* controller = world.Players().Get(player); controller != nullptr && !PlayerDead())
        {
            // Aiming narrows the view, so the mouse turns it less to match.
            PlayerSettings look = playerSettings;
            const Firearm* firearm = world.Firearms().Get(player);
            if (firearm != nullptr)
            {
                const float aim = SmoothStep(firearm->aimBlend);
                const float fov = playerSettings.camera.fieldOfView;
                look.lookSensitivity *= (fov + (firearm->definition.aimFieldOfView - fov) * aim) / fov;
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

        Simulate(frameSeconds);
        if (config.watchCharacter)
        {
            // Development: the fly camera follows a character, from the side asked, at chest height.
            const int wanted = static_cast<int>(config.watchCharacter->x);
            int index = 0;
            world.Characters().ForEach([&](EntityID entity, const CharacterBody& body) {
                if (entity == player || index++ != wanted)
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
        if (!flyCamera && !PlayerDead())
        {
            if (const PlayerController* controller = world.Players().Get(player))
            {
                const EntityID target = FindInteractionTarget(world, collision, EyePosition(world, player, playerSettings),
                                                              LookDirection(*controller));
                interactionPrompt = InteractionPrompt(world, target);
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
        std::optional<SoundBankDefinition> loadedSounds =
            loadedEnemies ? LoadSoundBank(Assets::DataRoot(), "sounds.json", messages) : std::nullopt;
        for (const std::string& warning : messages.warnings)
        {
            Log::Warning("{}", warning);
        }
        if (!loadedCatalogue || !loadedRegion || !loadedCombat || !loadedHealth || !loadedEnemies || !loadedSounds)
        {
            Log::Error("{}", messages.error);
            return false;
        }
        catalogue = std::move(*loadedCatalogue);
        region = std::move(*loadedRegion);
        combat = std::move(*loadedCombat);
        health = *loadedHealth;
        enemies = *loadedEnemies;
        audio.Load(*loadedSounds, Assets::Root());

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
        if (player != InvalidEntity)
        {
            world.Firearms().Set(player, MakeFirearm(combat.rifle, combat.startingReserve));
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
            world.BodyHealths().Set(entity, body);
            if (entity != player && !world.Brains().Has(entity))
            {
                world.Revivals().Set(entity, Revives{});
                if (world.Characters().Get(entity)->animator.armed)
                {
                    world.Firearms().Set(entity, MakeFirearm(combat.rifle, 0));
                }
            }
        });
        PrepareScavengers(world, enemies, combat.rifle);
        if (player != InvalidEntity)
        {
            const Transform* transform = world.Transforms().Get(player);
            spawnPosition = transform->position;
            spawnYaw = world.Players().Get(player)->yaw;
            spawnTime = world.GetSimulationTime();
            if (!world.BodyHealths().Has(player))
            {
                world.BodyHealths().Set(player, MakeBodyHealth(health));
            }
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
        renderer->SetGrassBlocker([this](float x, float z) {
            return collision.OverlapsCharacter({ x, terrain.Height(x, z), z }, 0.12f, 0.6f, -0.6f);
        });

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
        UpdateBodyHealths(world, stepSeconds); // Bleeding
        UpdateCharacters(world, characterRigs, collision, stepSeconds);
        if (std::exchange(sendRequested, false))
        {
            SendAgentsWhereLooking(sendRunning);
        }
        if (!config.peaceful)
        {
            UpdatePerception(world, collision, stepSeconds);
        }
        UpdateBehaviour(world, navGrid, collision, stepSeconds);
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

        // Injuries: limping on a hurt leg, and nothing at all once dead.
        BodyHealth* body = world.BodyHealths().Get(player);
        const InjuryEffects injuries = body != nullptr ? Effects(*body) : InjuryEffects{};
        PlayerCommand command = playerCommand;
        if (PlayerDead())
        {
            command = {};
        }
        command.speedScale *= injuries.moveSpeedScale;
        command.run = command.run && injuries.canRun;
        UpdatePlayer(world, player, collision, command, playerSettings, stepSeconds);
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
            fire.lower = command.run && command.forward > 0.0f && controller->grounded &&
                         speed > (playerSettings.walkSpeed + playerSettings.runSpeed) * 0.5f;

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
            const FirearmStep step = UpdateFirearm(world, player, fire, pose, stepSeconds);
            controller->pitch = std::clamp(controller->pitch + step.pitch, -playerSettings.maxPitchDown, playerSettings.maxPitch);
            controller->yaw += step.yaw;
        }
        UpdatePlayerBody(world, player, characterRigs, playerSettings, stepSeconds);
        UpdateRagdolls(world, characterRigs, collision, stepSeconds); // The bodies of the dead
        EmitCharacterSounds(world, collision, stepSeconds);             // Others' footsteps, bodies falling
        UpdateProjectiles(world, collision, stepSeconds, people);
        UpdateSpentCases(world, collision, stepSeconds);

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
                    const std::string feedback = Interact(world, target, player);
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
        if (const Firearm* firearm = world.Firearms().Get(player))
        {
            // Aiming down the sights narrows the view a little, as the eye focuses on the target.
            const float aim = SmoothStep(firearm->aimBlend);
            view.fovy += (firearm->definition.aimFieldOfView - view.fovy) * aim;
        }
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

        ViewModelPose pose = ComputeViewModelPose(motion);
        pose.model = ModelIdFromName(firearm->definition.viewModel);
        pose.boltModel = ModelIdFromName(firearm->definition.viewModel + "_bolt");
        pose.sleeveModel = ModelIdFromName(firearm->definition.viewModel + "_sleeve");
        return pose;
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
        audio.Update(frameSeconds, listener);
    }

    HudStatus Application::PlayerHudStatus() const
    {
        HudStatus status;
        if (const Firearm* firearm = world.Firearms().Get(player))
        {
            status.firearm = true;
            status.magazine = firearm->magazine;
            status.chambered = firearm->chambered;
            status.reserve = firearm->reserve;
            status.crosshair = firearm->aimBlend < 0.5f;
        }
        if (const BodyHealth* body = world.BodyHealths().Get(player))
        {
            status.hasBody = true;
            for (std::size_t i = 0; i < BodyPartCount; ++i)
            {
                const BodyPart part = static_cast<BodyPart>(i);
                status.body[i].fraction = CurrentHealth(*body, part) / MaximumHealth(*body, part);
                status.body[i].bleeding = body->parts[i].bleeding;
                status.body[i].fractured = body->parts[i].fractured;
            }
            status.health = TotalHealth(*body);
            status.maxHealth = TotalMaximumHealth(*body);
            status.hits = body->hits;
        }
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

    void Application::RespawnPlayer()
    {
        PlayerController* controller = world.Players().Get(player);
        Transform* transform = world.Transforms().Get(player);
        if (controller == nullptr || transform == nullptr)
        {
            return;
        }
        transform->position = spawnPosition;
        PlayerController fresh;
        fresh.yaw = spawnYaw;
        fresh.previousPosition = spawnPosition;
        *controller = fresh;

        if (BodyHealth* body = world.BodyHealths().Get(player))
        {
            const std::uint32_t random = body->randomState;
            *body = MakeBodyHealth(health);
            body->randomState = random;
        }
        if (world.Firearms().Has(player))
        {
            world.Firearms().Set(player, MakeFirearm(combat.rifle, combat.startingReserve));
        }
        world.Ragdolls().Remove(player);
        if (CharacterBody* character = world.Characters().Get(player))
        {
            const CharacterBody old = *character;
            *character = CharacterBody{};
            character->character = old.character;
            character->scale = old.scale;
            character->yaw = spawnYaw + PI;
            character->previousYaw = character->yaw;
            character->previousPosition = spawnPosition;
        }
        fireRequested = false;
        reloadRequested = false;
        interactRequested = false;
        hurtRequested = false;
        lastShotsFired = 0;
        lastShotTime = -100.0;
        turnRate = { 0.0f, 0.0f };
        spawnTime = world.GetSimulationTime();
        deathTime = -1.0;
        Log::Info("Player starts again at ({:.2f}, {:.2f}, {:.2f})", spawnPosition.x, spawnPosition.y, spawnPosition.z);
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
                const Vector3 at = perception.lastKnown;
                DrawLine3D(eye, { at.x, at.y + 0.1f, at.z }, colour);
                DrawLine3D({ at.x - 0.4f, at.y + 0.1f, at.z - 0.4f }, { at.x + 0.4f, at.y + 0.1f, at.z + 0.4f }, colour);
                DrawLine3D({ at.x - 0.4f, at.y + 0.1f, at.z + 0.4f }, { at.x + 0.4f, at.y + 0.1f, at.z - 0.4f }, colour);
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
            const std::string label = std::format("{}{}", state, perception.seesTarget ? std::format(" sees {:.0f}%", perception.visible * 100.0f) : "");
            DrawText(label.c_str(), x, y - 16, 14, colour);
        });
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
                if (viewModel)
                {
                    const Firearm& firearm = *world.Firearms().Get(player);
                    body.rifle = &viewModel->rifle;
                    body.bolt = &viewModel->bolt;
                    body.hands = &firearm.definition.hands;
                    body.lowered = flyCamera ? SmoothStep(firearm.lowered) : 0.0f; // From the eye, the view holds it low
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
            const RenderStats renderStats = renderer->Render(world, view, static_cast<float>(world.GetSimulationTime()),
                                                             viewModel ? &*viewModel : nullptr, characterDraws, flyCamera);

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
            if (PlayerDead() && !flyCamera)
            {
                DeathScreen death;
                death.cause = CauseOfDeath();
                const double now = world.GetSimulationTime() + accumulator;
                death.secondsSinceDeath = static_cast<float>(now - deathTime);
                death.secondsSurvived = static_cast<float>(deathTime - spawnTime);
                hud.DrawDeathScreen(death, PlayerHudStatus());
            }
            else if (!flyCamera && !PlayerDead())
            {
                hud.Draw(interactionPrompt, "E", PlayerHudStatus());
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
