#pragma once

#include "audio/AudioSystem.h"
#include "core/Input.h"
#include "data/CombatData.h"
#include "debug/DebugCamera.h"
#include "debug/DebugOverlay.h"
#include "player/PlayerController.h"
#include "player/PlayerSounds.h"
#include "render/Renderer.h"
#include "ui/Hud.h"
#include "ui/MainMenu.h"
#include "data/RegionData.h"
#include "world/CollisionWorld.h"
#include "world/Terrain.h"
#include "world/World.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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

        // Benchmark mode: no V-Sync or frame cap, and frame times are logged
        // every few seconds while playing.
        bool uncappedFrameRate = false;

        // The region to play, relative to data/.
        std::string regionFile = "regions/sample_region/region.json";

        // Development: start with the fly camera at this position, looking
        // along yaw / pitch (degrees; yaw 0 looks along -Z), e.g. to compare
        // performance or screenshots from the same spot.
        std::optional<Vector3> startViewPosition;
        float startViewYaw = 0.0f;
        float startViewPitch = 0.0f;

        // Development: save the last frame (with --quit-after-frames) as this
        // PNG file in the working directory.
        std::string screenshotFile;

        // Development: put the player at x, z (on the ground) looking along
        // yaw / pitch (degrees) instead of at the region's spawn point.
        std::optional<Vector3> startPlayer; // x, z, yaw
        float startPlayerPitch = 0.0f;

        // Development: act without input, to check the rifle in a recorded
        // run: hold the sights up, and fire or reload on these frames.
        bool scriptedAim = false;
        std::vector<std::uint64_t> scriptedFireFrames;
        std::vector<std::uint64_t> scriptedReloadFrames;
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
        bool BuildWorld();

        void Simulate(float frameSeconds);
        void SimulateStep(float stepSeconds);
        void Render(float frameSeconds);
        Camera3D ActiveCamera() const;
        std::optional<ViewModelPose> PlayerViewModel(const Camera3D& view) const;
        void UpdateAudio(float frameSeconds);
        HudStatus PlayerHudStatus() const;
        void RecordFrameTime(float unclampedFrameSeconds);

        ApplicationConfig config;

        Input input;
        World world;
        std::optional<Renderer> renderer; // Created once the window (GPU context) exists
        AudioSystem audio;
        DebugCamera camera;               // Fly camera (debug)
        DebugOverlay overlay;
        MainMenu mainMenu;
        Hud hud;

        AssetCatalogue catalogue;
        RegionDefinition region;
        Terrain terrain;
        CollisionWorld collision;
        CombatDefinitions combat;
        PlayerSettings playerSettings;
        PlayerSoundState playerSounds;
        EntityID player = InvalidEntity;
        PlayerCommand playerCommand;      // Latest input, applied on each simulation step
        bool interactRequested = false;   // Pressed since the last simulation step
        bool fireRequested = false;       // Pressed since the last simulation step
        bool reloadRequested = false;     // Pressed since the last simulation step
        bool aimHeld = false;

        // For the rifle held in first person (visual only).
        Vector2 turnRate{ 0.0f, 0.0f };  // Smoothed view turning, radians per second
        std::uint32_t lastShotsFired = 0;
        double lastShotTime = -100.0;    // Simulation time of the latest shot
        std::string interactionPrompt;    // What the player is looking at, for the HUD
        bool flyCamera = false;
        bool skipNextMouseLook = false;   // Capturing the cursor can produce one large mouse jump

        GameState state = GameState::MainMenu;
        bool worldBuilt = false; // The world is built the first time Play is chosen

        double accumulator = 0.0;
        std::uint64_t currentFrame = 0;
        std::uint64_t simulationTicks = 0;

        // Frame-time statistics while playing (for performance testing).
        struct FrameTimes
        {
            std::uint64_t frames = 0;
            double totalSeconds = 0.0;
            float worstSeconds = 0.0f;
        };
        FrameTimes periodFrameTimes;  // Since the last periodic report
        FrameTimes sessionFrameTimes; // Whole session
        std::int64_t lastFrameTriangles = 0;
        bool quitRequested = false;
        int exitCode = 0;
    };
}
