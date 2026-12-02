#pragma once

#include "animation/CharacterAnimation.h"
#include "animation/CharacterRig.h"
#include "audio/AudioSystem.h"
#include "core/Input.h"
#include "data/CombatData.h"
#include "data/EnemyData.h"
#include "data/HealthData.h"
#include "data/ItemData.h"
#include "data/NavigationTuning.h"
#include "navigation/NavGrid.h"
#include "debug/DebugCamera.h"
#include "debug/DebugOverlay.h"
#include "player/PlayerController.h"
#include "player/PlayerSounds.h"
#include "render/Renderer.h"
#include "ui/HandEditor.h"
#include "ui/Hud.h"
#include "ui/InventoryScreen.h"
#include "ui/MainMenu.h"
#include "data/RegionData.h"
#include "world/CollisionWorld.h"
#include "world/Terrain.h"
#include "world/RegionBuilder.h"
#include "world/World.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace game
{
    // Development: a wound the player starts with (--hurt).
    struct ScriptedInjury
    {
        BodyPart part = BodyPart::Thorax;
        float damage = 0.0f;
        Bleeding bleeding = Bleeding::None;
        bool fracture = false;
    };

    struct ApplicationConfig
    {
        int windowWidth = 1280;
        int windowHeight = 720;
        std::string windowTitle = "Checkpoint"; // The game's name: the window's title, and the title screen's
        int menuStyle = -1; // Development: the title screen's lettering (see MainMenu::SetStyle; -1: its own)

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
        // ...and also on these frames, as FILE with the frame number added ("shot_120.png").
        std::vector<std::uint64_t> screenshotFrames;
        // Every frame counts as one simulation step, however long it took,
        // so recorded frames are evenly spaced in game time.
        bool fixedFrames = false;

        // Development: put the player at x, z (on the ground) looking along
        // yaw / pitch (degrees) instead of at the region's spawn point.
        std::optional<Vector3> startPlayer; // x, z, yaw
        std::optional<Vector2> startStalker; // x, z
        // Development, for staging a picture (the title screen's): the Stalker stays where --stalker put it,
        // standing, turned to the --view camera; and the region is lit as this file says (its "light" and
        // "fog", as a region's; relative to data/).
        bool poseStalker = false;
        std::string lightingFile;
        float startPlayerPitch = 0.0f;

        // Development: act without input, to check the rifle in a recorded
        // run: hold the sights up, and fire or reload on these frames.
        bool scriptedAim = false;
        std::vector<std::uint64_t> scriptedFireFrames;
        std::vector<std::uint64_t> scriptedReloadFrames;
        // ...and to check the body: hold the movement keys (forward, right),
        // the run and crouch keys, and keep turning (degrees per second,
        // positive left).
        std::optional<Vector2> scriptedMove;
        bool scriptedRun = false;
        bool scriptedCrouch = false;
        float scriptedTurn = 0.0f;
        bool followPlayer = false; // The --view camera keeps its place relative to the player
        // ...and to check health: wounds to start with, and the people's hit zones drawn.
        std::vector<ScriptedInjury> scriptedInjuries;
        std::uint64_t scriptedInjuryFrame = 0; // ...given on this frame (0 = from the start)
        bool showHitZones = false;
        bool showNavigation = false; // ...and the navigation grid and paths (F9 toggles it)
        bool showPerception = false; // ...and what the scavengers have noticed (F10 toggles it)
        bool peaceful = false;       // The scavengers never notice the player
        std::vector<std::pair<std::string, int>> givenItems; // ...carrying these too (item keys and how many)
        int stalkerAttackFrame = -1; // Development: the Stalker comes at the player on this frame
        bool handEditor = false; // Development: the hand editor (see ui/HandEditor.h), on the weapon held
        std::optional<Vector3> inspectHands; // ...and look at the hands on it from round the side (degrees right, degrees up, metres)
        std::vector<std::string> heldWeapon; // ...holding this weapon (an item key), loaded, with these fitted (attachment item keys)
        std::optional<int> openInventory; // ...and to look at the inventory screen: open, this slot chosen (+100: read)
        std::optional<Vector2> startNeeds; // ...and hunger and thirst: start with this much energy and water

        // Where the game is saved (empty: saves/save.json beside data/).
        std::string saveFile;
        bool continueSave = false; // Development: start from the save (as Continue does)
        std::uint64_t restAtFrame = 0; // Development: rest at the nearest safe location on this frame (0 = never)
        // ...and to watch a character (the Nth, not counting the player): the
        // fly camera follows it, at this angle round from its front (degrees,
        // positive to its left) and distance (metres).
        std::optional<Vector3> watchCharacter; // N, angle, distance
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
        void TryAgain();            // After dying: back to the save, or (with none) the start
        void StartOver();           // The region from the start: the world as it was built
        void ResetPlay();           // Forgets what was under way (inputs, the death, the last shot)
        void GiveStartingKit();     // The starting inventory, and the starting weapon in the hands
        void SetInventoryOpen(bool open, EntityID searching = InvalidEntity); // Searching: a container or body beside it
        void GiveStartingNeeds(); // Energy and water as a person starts (or as --needs says)
        void RestAt(EntityID place); // Saves there, unless the scavengers are hunting the player
        bool SaveNow(const std::string& place); // Writes the save (made at `place`); false if it could not be written
        int InteriorAt(Vector3 feet) const;     // Which of `interiors` that is inside (-1: none)
        void UpdateInteriors(float stepSeconds); // Coming into a main building: the game is saved, the Stalker let loose
        bool LoadSave();             // Back to the last save (false: there is none, or it can't be read)
        std::filesystem::path SavePath() const;
        bool HasSave() const;
        InventoryView PlayerInventoryView() const;
        void CarryOut(const InventoryRequest& request); // What was asked for on the inventory screen
        std::pair<Vector3, float> DropPlace() const;     // Where the player lays something down, and turned how
        bool PlayerDead() const;
        bool Escaped() const { return escapeTime >= 0.0; }
        std::string CauseOfDeath() const;
        void HurtPlayer(const ScriptedInjury& injury);
        void DrawHitZones(const Camera3D& view) const; // Development: --hit-zones
        void DrawNavigation(const Camera3D& view) const; // Development: --nav / F9
        void SendAgentsWhereLooking(bool running);     // Development: F8
        void DrawPerception(const Camera3D& view) const; // Development: --perception / F10

        void Simulate(float frameSeconds);
        void SimulateStep(float stepSeconds);
        void Render(float frameSeconds);
        Camera3D ActiveCamera() const; // The fly camera or the player's view
        Camera3D PlayerView() const;   // Out of the player's eyes (even while the fly camera looks)
        Vector3 LookDownShift() const; // How far the player's camera is drawn back from the eye looking down
        std::optional<ViewModelPose> PlayerViewModel(const Camera3D& view) const;
        // The player's field of view right now (degrees): narrower aiming, and through a scope.
        float PlayerFieldOfView() const;
        // Through a magnifying sight: the dark tube round the picture and its reticle; a red dot's dot.
        void DrawSightPicture(const Camera3D& view, const ViewModelPose* held) const;
        // Asks for the first weapon of `kind` carried to be taken in hand.
        void WantWeapon(FirearmKind kind);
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
        InventoryScreen inventoryScreen;
        HandEditor handEditor;
        int handEditorWait = 45; // Frames before it takes over (the weapon is brought up first)
        World builtWorld; // The world as the region built it: saves are laid over a copy of it
        EntityID searching = InvalidEntity; // The container or body shown beside the inventory

        AssetCatalogue catalogue;
        RegionDefinition region;
        Terrain terrain;
        CollisionWorld collision;
        CombatDefinitions combat;
        HealthDefinitions health;
        EnemyDefinitions enemies;
        ItemDefinitions items;
        NavigationSettings navigationSettings;
        NavGrid navGrid;
        bool sendRequested = false;       // Debug: pressed since the last simulation step
        bool sendRunning = false;
        CharacterRigLibrary characterRigs;
        std::vector<CharacterDraw> characterDraws; // Per-frame scratch
        PlayerSettings playerSettings;
        PlayerSoundState playerSounds;
        EntityID player = InvalidEntity;
        PlayerCommand playerCommand;      // Latest input, applied on each simulation step
        bool interactRequested = false;   // Pressed since the last simulation step
        bool fireRequested = false;       // Pressed since the last simulation step
        RegionWaters waters;              // The region's wetlands and rivers...
        std::vector<Vector3> waterfalls;  // ...and where its rivers fall (the middle of each drop)
        int weaponWanted = -1;            // The inventory slot of the weapon being taken in hand (-1: none): the one held comes down first
        bool reloadRequested = false;     // Pressed since the last simulation step
        bool aimHeld = false;
        bool hurtRequested = false;       // Debug: pressed since the last simulation step
        double spawnTime = 0.0;           // Simulation time the player last started
        std::vector<InteriorVolume> interiors; // The insides of the region's main buildings
        int insideInterior = -1;          // The one the player is in (-1: outdoors)
        int startInterior = -1;           // The one they begin in: coming back into it lets nothing loose
        bool autosavePending = false;     // Came in while hunted: saved once that is over, if still inside
        float autosaveCheck = 0.0f;       // Seconds until that is looked at again
        double escapeTime = -1.0;         // Simulation time the player got out (negative until then): the world stops there
        float escapedFor = 0.0f;          // Seconds since, as the clock on the wall has them
        double deathTime = -1.0;          // Simulation time the player died (negative while alive)

        // For the rifle held in first person (visual only).
        Vector2 turnRate{ 0.0f, 0.0f };  // Smoothed view turning, radians per second
        std::uint32_t lastShotsFired = 0;
        double lastShotTime = -100.0;    // Simulation time of the latest shot
        std::string interactionPrompt;    // What the player is looking at, for the HUD
        bool flyCamera = false;
        bool skipNextMouseLook = false;   // Capturing the cursor can produce one large mouse jump
        Vector3 followOffset{ 0.0f, 0.0f, 0.0f };    // Development: the fly camera following the player
        Vector3 followDirection{ 0.0f, 0.0f, -1.0f };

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
