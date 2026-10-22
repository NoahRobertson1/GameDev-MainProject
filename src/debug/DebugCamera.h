#pragma once

#include <raylib.h>

namespace game
{
    class Input;

    // Free-flying camera for inspecting the scene during development
    // (toggled with the ToggleFlyCamera action). The mouse must already be
    // captured; every mouse movement turns the view.
    class DebugCamera
    {
    public:
        DebugCamera(Vector3 position, Vector3 target);

        // Uses the real frame time, not the fixed simulation step, so the
        // camera stays smooth regardless of the simulation rate.
        void Update(const Input& input, float frameSeconds);

        // Jumps the camera to a new position and view direction.
        void SetPose(Vector3 position, Vector3 target);

        const Camera3D& GetCamera() const;

        float moveSpeed = 8.0f;        // Metres per second
        float fastMultiplier = 4.0f;   // Applied while MoveFast is held
        float lookSensitivity = 0.12f; // Degrees per pixel of mouse movement

    private:
        Camera3D camera{};
    };
}
