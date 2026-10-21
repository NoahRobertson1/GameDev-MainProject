#include "debug/DebugCamera.h"

#include "core/Input.h"

#include <cmath>

namespace game
{
    DebugCamera::DebugCamera(Vector3 position, Vector3 target)
    {
        camera.position = position;
        camera.target = target;
        camera.up = { 0.0f, 1.0f, 0.0f };
        camera.fovy = 70.0f;
        camera.projection = CAMERA_PERSPECTIVE;
    }

    void DebugCamera::Update(const Input& input, float frameSeconds)
    {
        const Vector2 mouseDelta = input.GetMouseDelta();
        const Vector3 rotation{ mouseDelta.x * lookSensitivity, mouseDelta.y * lookSensitivity, 0.0f };

        // x = forward, y = right, z = up (the order UpdateCameraPro expects).
        Vector3 direction{
            input.Axis(InputAction::MoveBackward, InputAction::MoveForward),
            input.Axis(InputAction::MoveLeft, InputAction::MoveRight),
            input.Axis(InputAction::MoveDown, InputAction::MoveUp),
        };

        // Moving diagonally should not be faster than moving straight.
        const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
        if (length > 1.0f)
        {
            direction = { direction.x / length, direction.y / length, direction.z / length };
        }

        const float speed = moveSpeed * (input.IsDown(InputAction::MoveFast) ? fastMultiplier : 1.0f) * frameSeconds;
        const Vector3 movement{ direction.x * speed, direction.y * speed, direction.z * speed };

        UpdateCameraPro(&camera, movement, rotation, 0.0f);
    }

    void DebugCamera::SetPose(Vector3 position, Vector3 target)
    {
        camera.position = position;
        camera.target = target;
    }

    const Camera3D& DebugCamera::GetCamera() const
    {
        return camera;
    }
}
