#pragma once

#include <raylib.h>

#include <array>
#include <cstddef>
#include <vector>

namespace game
{
    // Game-level actions. Gameplay code asks about actions, never about
    // physical keys, so bindings can change without touching gameplay code.
    enum class InputAction
    {
        MoveForward,
        MoveBackward,
        MoveLeft,
        MoveRight,
        MoveUp,   // Fly camera only
        MoveDown, // Fly camera only
        MoveFast, // Run (player) or fly faster (fly camera)
        Crouch,   // Hold
        Interact,
        Fire,   // Press
        Aim,    // Hold: raise the sights
        Reload, // Press: load rounds one at a time
        Weapon1, // Press: take the rifle in hand (from the inventory)...
        Weapon2, // ...the pistol...
        Weapon3, // ...the knife
        ShowHealth, // Hold: show the body's health even when unhurt
        ToggleInventory, // Press: open or close the inventory screen
        DebugSprint, // Debug: hold to move many times faster than a run (for getting about the map)
        DebugStalker, // Debug: the Stalker turns up now (with MoveFast: it comes at the player now)
        DebugHurt,  // Debug: wound the player in a random body part, as a bullet would
        DebugSendHere, // Debug: send the characters that find their own way to where the player looks (with MoveFast: running)
        ToggleNavDebug, // Debug: show the navigation grid and the characters' paths
        TogglePerceptionDebug, // Debug: show what the scavengers have noticed
        TogglePeaceful, // Debug: the scavengers ignore the player (and forget them)
        DebugLoadSave,  // Debug: go back to the last save
        ToggleFlyCamera, // Debug: detach the camera and fly around
        ToggleDebugOverlay,
        CycleLodMode, // Debug: auto / highest / lowest level of detail
        ToggleShadows,
        ToggleFullscreen,
        Quit, // Leaves the current screen: in game it opens the main menu, in the menu it exits

        MenuUp,
        MenuDown,
        MenuConfirm,
        UiClick,

        Count
    };

    enum class InputDevice
    {
        Keyboard,
        Mouse
    };

    struct InputBinding
    {
        InputDevice device;
        int code; // raylib KeyboardKey or MouseButton value

        static InputBinding FromKey(int key)
        {
            return { InputDevice::Keyboard, key };
        }

        static InputBinding FromMouseButton(int button)
        {
            return { InputDevice::Mouse, button };
        }
    };

    // Maps actions to keyboard and mouse bindings and answers queries by
    // polling raylib. Pressed/released state is per rendered frame.
    class Input
    {
    public:
        Input(); // Installs the default bindings

        void Bind(InputAction action, InputBinding binding);
        void ClearBindings(InputAction action);
        const std::vector<InputBinding>& GetBindings(InputAction action) const;

        bool IsDown(InputAction action) const;
        bool IsPressed(InputAction action) const;
        bool IsReleased(InputAction action) const;

        // -1, 0 or +1 depending on which of the two actions is held.
        float Axis(InputAction negative, InputAction positive) const;

        Vector2 GetMouseDelta() const;
        Vector2 GetMousePosition() const;

    private:
        static constexpr std::size_t ActionCount = static_cast<std::size_t>(InputAction::Count);

        std::array<std::vector<InputBinding>, ActionCount> bindings;
    };
}
