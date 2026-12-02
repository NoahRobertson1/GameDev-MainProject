#include "core/Input.h"

namespace game
{
    namespace
    {
        std::size_t IndexOf(InputAction action)
        {
            return static_cast<std::size_t>(action);
        }

        bool IsBindingDown(const InputBinding& binding)
        {
            switch (binding.device)
            {
            case InputDevice::Keyboard:
                return IsKeyDown(binding.code);
            case InputDevice::Mouse:
                return IsMouseButtonDown(binding.code);
            }
            return false;
        }

        bool IsBindingPressed(const InputBinding& binding)
        {
            switch (binding.device)
            {
            case InputDevice::Keyboard:
                return IsKeyPressed(binding.code);
            case InputDevice::Mouse:
                return IsMouseButtonPressed(binding.code);
            }
            return false;
        }

        bool IsBindingReleased(const InputBinding& binding)
        {
            switch (binding.device)
            {
            case InputDevice::Keyboard:
                return IsKeyReleased(binding.code);
            case InputDevice::Mouse:
                return IsMouseButtonReleased(binding.code);
            }
            return false;
        }
    }

    Input::Input()
    {
        Bind(InputAction::MoveForward, InputBinding::FromKey(KEY_W));
        Bind(InputAction::MoveBackward, InputBinding::FromKey(KEY_S));
        Bind(InputAction::MoveLeft, InputBinding::FromKey(KEY_A));
        Bind(InputAction::MoveRight, InputBinding::FromKey(KEY_D));
        Bind(InputAction::MoveUp, InputBinding::FromKey(KEY_E));
        Bind(InputAction::MoveUp, InputBinding::FromKey(KEY_SPACE));
        Bind(InputAction::MoveDown, InputBinding::FromKey(KEY_Q));
        Bind(InputAction::MoveDown, InputBinding::FromKey(KEY_LEFT_CONTROL));
        Bind(InputAction::MoveFast, InputBinding::FromKey(KEY_LEFT_SHIFT));
        Bind(InputAction::Crouch, InputBinding::FromKey(KEY_LEFT_CONTROL));
        Bind(InputAction::Crouch, InputBinding::FromKey(KEY_C));
        Bind(InputAction::Interact, InputBinding::FromKey(KEY_E));
        Bind(InputAction::Fire, InputBinding::FromMouseButton(MOUSE_BUTTON_LEFT));
        Bind(InputAction::Aim, InputBinding::FromMouseButton(MOUSE_BUTTON_RIGHT));
        Bind(InputAction::Reload, InputBinding::FromKey(KEY_R));
        Bind(InputAction::Weapon1, InputBinding::FromKey(KEY_ONE));
        Bind(InputAction::Weapon2, InputBinding::FromKey(KEY_TWO));
        Bind(InputAction::Weapon3, InputBinding::FromKey(KEY_THREE));
        Bind(InputAction::ShowHealth, InputBinding::FromKey(KEY_H));
        Bind(InputAction::ToggleInventory, InputBinding::FromKey(KEY_TAB));
        Bind(InputAction::ToggleInventory, InputBinding::FromKey(KEY_I));
        Bind(InputAction::TogglePeaceful, InputBinding::FromKey(KEY_F6));
        Bind(InputAction::DebugHurt, InputBinding::FromKey(KEY_F7));
        Bind(InputAction::DebugSprint, InputBinding::FromKey(KEY_LEFT_ALT));
        Bind(InputAction::DebugStalker, InputBinding::FromKey(KEY_F1));
        Bind(InputAction::DebugLoadSave, InputBinding::FromKey(KEY_F12));
        Bind(InputAction::DebugSendHere, InputBinding::FromKey(KEY_F8));
        Bind(InputAction::ToggleNavDebug, InputBinding::FromKey(KEY_F9));
        Bind(InputAction::TogglePerceptionDebug, InputBinding::FromKey(KEY_F10));
        Bind(InputAction::ToggleFlyCamera, InputBinding::FromKey(KEY_F2));
        Bind(InputAction::ToggleDebugOverlay, InputBinding::FromKey(KEY_F3));
        Bind(InputAction::CycleLodMode, InputBinding::FromKey(KEY_F4));
        Bind(InputAction::ToggleShadows, InputBinding::FromKey(KEY_F5));
        Bind(InputAction::ToggleFullscreen, InputBinding::FromKey(KEY_F11));
        Bind(InputAction::Quit, InputBinding::FromKey(KEY_ESCAPE));

        Bind(InputAction::MenuUp, InputBinding::FromKey(KEY_UP));
        Bind(InputAction::MenuUp, InputBinding::FromKey(KEY_W));
        Bind(InputAction::MenuDown, InputBinding::FromKey(KEY_DOWN));
        Bind(InputAction::MenuDown, InputBinding::FromKey(KEY_S));
        Bind(InputAction::MenuConfirm, InputBinding::FromKey(KEY_ENTER));
        Bind(InputAction::MenuConfirm, InputBinding::FromKey(KEY_KP_ENTER));
        Bind(InputAction::MenuConfirm, InputBinding::FromKey(KEY_SPACE));
        Bind(InputAction::UiClick, InputBinding::FromMouseButton(MOUSE_BUTTON_LEFT));
    }

    void Input::Bind(InputAction action, InputBinding binding)
    {
        bindings[IndexOf(action)].push_back(binding);
    }

    void Input::ClearBindings(InputAction action)
    {
        bindings[IndexOf(action)].clear();
    }

    const std::vector<InputBinding>& Input::GetBindings(InputAction action) const
    {
        return bindings[IndexOf(action)];
    }

    bool Input::IsDown(InputAction action) const
    {
        for (const InputBinding& binding : bindings[IndexOf(action)])
        {
            if (IsBindingDown(binding))
            {
                return true;
            }
        }
        return false;
    }

    bool Input::IsPressed(InputAction action) const
    {
        for (const InputBinding& binding : bindings[IndexOf(action)])
        {
            if (IsBindingPressed(binding))
            {
                return true;
            }
        }
        return false;
    }

    bool Input::IsReleased(InputAction action) const
    {
        for (const InputBinding& binding : bindings[IndexOf(action)])
        {
            if (IsBindingReleased(binding))
            {
                return true;
            }
        }
        return false;
    }

    float Input::Axis(InputAction negative, InputAction positive) const
    {
        return (IsDown(positive) ? 1.0f : 0.0f) - (IsDown(negative) ? 1.0f : 0.0f);
    }

    Vector2 Input::GetMouseDelta() const
    {
        return ::GetMouseDelta();
    }

    Vector2 Input::GetMousePosition() const
    {
        return ::GetMousePosition();
    }
}
