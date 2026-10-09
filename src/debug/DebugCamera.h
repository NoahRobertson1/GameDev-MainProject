#pragma once

#include <raylib.h>

namespace game
{
    class Input;

    // Free-flying camera for inspecting the scene during development.
    // Hold the Look action (right mouse button) to capture the mouse and look
    // around. Replaced by the first-person player controller in Milestone 2.
    class DebugCamera
    {
    public:
        DebugCamera(Vector3 position, Vector3 target);

        // Uses the real frame time, not the fixed simulation step, so the
        // camera stays smooth regardless of the simulation rate.
        void Update(const Input& input, float frameSeconds);

        // Gives the mouse cursor back if it is captured, e.g. when leaving the game for a menu.
        void ReleaseCursor();

        const Camera3D& GetCamera() const;

        float moveSpeed = 8.0f;        // Metres per second
        float fastMultiplier = 4.0f;   // Applied while MoveFast is held
        float lookSensitivity = 0.12f; // Degrees per pixel of mouse movement

    private:
        Camera3D camera{};
        bool looking = false;
    };
}
