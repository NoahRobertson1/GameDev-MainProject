#include "player/PlayerController.h"

#include "world/World.h"
#include "world/WorldQuery.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace game
{
    namespace
    {
        float Lerp(float a, float b, float t)
        {
            return a + (b - a) * t;
        }

        float MoveTowards(float current, float target, float maxDelta)
        {
            if (std::fabs(target - current) <= maxDelta)
            {
                return target;
            }
            return current + (target > current ? maxDelta : -maxDelta);
        }

        constexpr float Pi = 3.14159265359f;
        constexpr float TwoPi = 2.0f * Pi;

        // Frame-rate independent exponential approach.
        float Approach(float current, float target, float rate, float deltaSeconds)
        {
            return current + (target - current) * (1.0f - std::exp(-rate * deltaSeconds));
        }

        // Advances the visual camera feel from what the body just did this step.
        void UpdateCameraFeel(PlayerController& controller, const PlayerSettings& settings, float distanceMoved,
                              bool wasGrounded, float fallSpeed, float heightChange, float deltaSeconds)
        {
            const CameraFeelSettings& camera = settings.camera;
            CameraFeelState& feel = controller.feel;

            // Stride: advance by distance actually covered on the ground, so
            // pushing against a wall neither bobs nor counts footsteps.
            if (controller.grounded && distanceMoved > 0.0f)
            {
                const float speed = distanceMoved / deltaSeconds;
                const float advance = distanceMoved / StepLength(speed, settings) * Pi;
                const int stepsBefore = static_cast<int>(std::floor(feel.stridePhase / Pi));
                const float unwrapped = feel.stridePhase + advance;
                const int stepsAfter = static_cast<int>(std::floor(unwrapped / Pi));
                controller.footsteps += static_cast<std::uint32_t>(std::max(0, stepsAfter - stepsBefore));
                feel.stridePhase = std::fmod(unwrapped, TwoPi);
            }

            const float velocity = std::sqrt(controller.velocity.x * controller.velocity.x +
                                             controller.velocity.z * controller.velocity.z);
            const float targetBob = controller.grounded ? std::min(velocity / settings.walkSpeed, camera.bobMaxScale) : 0.0f;
            feel.bobStrength = Approach(feel.bobStrength, targetBob, camera.bobFadeSpeed, deltaSeconds);

            // Lean into sideways movement.
            const Vector3 right = RightFromYaw(controller.yaw);
            const float sideways = controller.velocity.x * right.x + controller.velocity.z * right.z;
            const float targetRoll = std::clamp(sideways / settings.walkSpeed, -1.5f, 1.5f) * camera.strafeRoll;
            feel.roll = Approach(feel.roll, targetRoll, camera.rollSmoothing, deltaSeconds);

            // Landing: a critically damped spring pushed down by the impact,
            // so the camera dips smoothly and settles back without bouncing.
            const float stiffness = camera.landingRecovery;
            if (!wasGrounded && controller.grounded && fallSpeed > 1.0f)
            {
                // Peak dip of a critically damped spring kicked with speed v is v / (stiffness * e).
                const float targetDip = std::min(fallSpeed * camera.landingDipPerSpeed, camera.maxLandingDip);
                feel.landingDipSpeed += targetDip * stiffness * 2.71828f;
            }
            const float acceleration = -stiffness * stiffness * feel.landingDip - 2.0f * stiffness * feel.landingDipSpeed;
            feel.landingDipSpeed += acceleration * deltaSeconds;
            feel.landingDip += feel.landingDipSpeed * deltaSeconds;

            // Steps: keep the camera where it was and let it catch up. Only a
            // sudden rise or drop counts; walking up or down a slope (height
            // changing gradually with distance) is followed directly, otherwise
            // the camera would lag and seem to sink into hills.
            constexpr float StepSteepness = 1.2f; // Rise per metre moved (~50 degrees)
            constexpr float MinStep = 0.03f;      // Metres in one simulation step
            const bool isStep = std::fabs(heightChange) > std::max(MinStep, distanceMoved * StepSteepness);
            if (wasGrounded && controller.grounded && isStep)
            {
                feel.stepOffset = std::clamp(feel.stepOffset - heightChange, -camera.maxStepSmoothing, camera.maxStepSmoothing);
            }
            feel.stepOffset = Approach(feel.stepOffset, 0.0f, camera.stepSmoothing, deltaSeconds);
        }

        // Rotates `v` around the unit axis `axis` by `angle` (Rodrigues' formula).
        Vector3 RotateAround(Vector3 v, Vector3 axis, float angle)
        {
            const float c = std::cos(angle);
            const float s = std::sin(angle);
            const Vector3 cross{ axis.y * v.z - axis.z * v.y, axis.z * v.x - axis.x * v.z, axis.x * v.y - axis.y * v.x };
            const float dot = axis.x * v.x + axis.y * v.y + axis.z * v.z;
            return { v.x * c + cross.x * s + axis.x * dot * (1.0f - c),
                     v.y * c + cross.y * s + axis.y * dot * (1.0f - c),
                     v.z * c + cross.z * s + axis.z * dot * (1.0f - c) };
        }
    }

    Vector3 ForwardFromYaw(float yaw)
    {
        return { -std::sin(yaw), 0.0f, -std::cos(yaw) };
    }

    Vector3 RightFromYaw(float yaw)
    {
        return { std::cos(yaw), 0.0f, -std::sin(yaw) };
    }

    Vector3 LookDirection(const PlayerController& player)
    {
        const Vector3 forward = ForwardFromYaw(player.yaw);
        const float cosPitch = std::cos(player.pitch);
        return { forward.x * cosPitch, std::sin(player.pitch), forward.z * cosPitch };
    }

    void ApplyLook(PlayerController& player, Vector2 mouseDelta, const PlayerSettings& settings)
    {
        player.yaw = std::remainder(player.yaw - mouseDelta.x * settings.lookSensitivity, TwoPi);
        player.pitch = std::clamp(player.pitch - mouseDelta.y * settings.lookSensitivity, -settings.maxPitchDown, settings.maxPitch);
    }

    float CurrentHeight(const PlayerController& player, const PlayerSettings& settings)
    {
        return Lerp(settings.standingHeight, settings.crouchingHeight, player.crouchBlend);
    }

    float Cadence(float speed, const PlayerSettings& settings)
    {
        // Piecewise-linear through (0, slow), (crouch, crouch), (walk, walk), (run, run).
        const float speeds[]{ 0.0f, settings.crouchSpeed, settings.walkSpeed, settings.runSpeed };
        const float cadences[]{ settings.slowCadence, settings.crouchCadence, settings.walkCadence, settings.runCadence };
        if (speed >= speeds[3])
        {
            return cadences[3];
        }
        for (int i = 1; i < 4; ++i)
        {
            if (speed <= speeds[i])
            {
                const float t = (speed - speeds[i - 1]) / std::max(speeds[i] - speeds[i - 1], 1e-4f);
                return Lerp(cadences[i - 1], cadences[i], t);
            }
        }
        return cadences[3];
    }

    float SlopeSpeedScale(float slope, const PlayerSettings& settings)
    {
        if (slope <= 0.0f)
        {
            return 1.0f;
        }
        return std::max(std::exp(-settings.uphillSlowdown * slope), settings.minSlopeSpeedScale);
    }

    float StepLength(float speed, const PlayerSettings& settings)
    {
        constexpr float MinStepLength = 0.5f; // Shuffling slowly takes small steps, not rapid ones
        return std::max(speed / Cadence(speed, settings), MinStepLength);
    }

    void UpdatePlayer(World& world, EntityID player, const WorldQuery& query, const PlayerCommand& command,
                      const PlayerSettings& settings, float deltaSeconds)
    {
        PlayerController* controller = world.Players().Get(player);
        Transform* transform = world.Transforms().Get(player);
        if (controller == nullptr || transform == nullptr)
        {
            return;
        }

        Vector3 position = transform->position;
        controller->previousPosition = position;
        controller->previousCrouchBlend = controller->crouchBlend;
        controller->previousFeel = controller->feel;
        const bool wasGrounded = controller->grounded;

        // Crouching. Standing back up is refused while something is overhead.
        bool wantsCrouch = command.crouch;
        if (!wantsCrouch && controller->crouchBlend > 0.0f &&
            query.OverlapsCharacter(position, settings.radius * 0.95f, settings.standingHeight, settings.stepHeight))
        {
            wantsCrouch = true;
        }
        controller->crouchBlend = MoveTowards(controller->crouchBlend, wantsCrouch ? 1.0f : 0.0f,
                                              settings.crouchTransitionSpeed * deltaSeconds);
        const float height = CurrentHeight(*controller, settings);
        const bool crouching = controller->crouchBlend > 0.5f;

        // Desired horizontal velocity from input, relative to where the player faces.
        float inputForward = std::clamp(command.forward, -1.0f, 1.0f);
        float inputRight = std::clamp(command.right, -1.0f, 1.0f);
        const float inputLength = std::sqrt(inputForward * inputForward + inputRight * inputRight);
        if (inputLength > 1.0f)
        {
            inputForward /= inputLength;
            inputRight /= inputLength;
        }

        float speed = settings.walkSpeed;
        if (crouching)
        {
            speed = settings.crouchSpeed;
        }
        else if (command.run && inputForward > 0.0f)
        {
            speed = settings.runSpeed;
        }
        if (inputForward < 0.0f)
        {
            speed *= settings.backwardSpeedScale;
        }
        speed *= std::clamp(command.speedScale, 0.0f, 1.0f);

        const Vector3 forward = ForwardFromYaw(controller->yaw);
        const Vector3 right = RightFromYaw(controller->yaw);
        float directionX = forward.x * inputForward + right.x * inputRight;
        float directionZ = forward.z * inputForward + right.z * inputRight;

        // Climbing a slope slows the player down. Measured on the terrain
        // only, in the direction the player is trying to go.
        const float directionLength = std::sqrt(directionX * directionX + directionZ * directionZ);
        if (directionLength > 1e-4f)
        {
            const float d = settings.slopeSampleDistance;
            const float ux = directionX / directionLength;
            const float uz = directionZ / directionLength;
            const float ahead = query.GroundHeight(position.x + ux * d, position.z + uz * d);
            const float behind = query.GroundHeight(position.x - ux * d, position.z - uz * d);
            speed *= SlopeSpeedScale((ahead - behind) / (2.0f * d), settings);
        }

        const float desiredX = directionX * speed;
        const float desiredZ = directionZ * speed;

        // Ease towards the desired velocity (frame-rate independent).
        const float rate = controller->grounded ? settings.groundAcceleration : settings.airAcceleration;
        const float blend = 1.0f - std::exp(-rate * deltaSeconds);
        Vector3& velocity = controller->velocity;
        velocity.x += (desiredX - velocity.x) * blend;
        velocity.z += (desiredZ - velocity.z) * blend;
        if (!controller->grounded)
        {
            velocity.y -= settings.gravity * deltaSeconds;
        }

        // Move horizontally in small steps so fast movement cannot tunnel
        // through thin walls, sliding along anything hit.
        const float moveX = velocity.x * deltaSeconds;
        const float moveZ = velocity.z * deltaSeconds;
        const float moveLength = std::sqrt(moveX * moveX + moveZ * moveZ);
        const int steps = std::max(1, static_cast<int>(std::ceil(moveLength / (settings.radius * 0.5f))));
        std::vector<Vector3> normals;
        for (int step = 0; step < steps; ++step)
        {
            position.x += moveX / static_cast<float>(steps);
            position.z += moveZ / static_cast<float>(steps);

            normals.clear();
            position = query.ResolveCharacter(position, settings.radius, height, settings.stepHeight, &normals);
            for (const Vector3& normal : normals)
            {
                const float into = velocity.x * normal.x + velocity.z * normal.z;
                if (into < 0.0f)
                {
                    velocity.x -= normal.x * into;
                    velocity.z -= normal.z * into;
                }
            }
        }

        const float movedX = position.x - controller->previousPosition.x;
        const float movedZ = position.z - controller->previousPosition.z;
        const float distanceMoved = std::sqrt(movedX * movedX + movedZ * movedZ);
        const float heightBefore = position.y;
        const float fallSpeed = -velocity.y;

        // Vertical: land on, step up onto, or stick to whatever supports the player.
        const float support = query.SupportHeight(position, settings.radius, settings.stepHeight);
        const float nextY = position.y + velocity.y * deltaSeconds;
        controller->landingSpeed = 0.0f;
        if (nextY <= support)
        {
            if (!wasGrounded)
            {
                controller->landingSpeed = std::max(fallSpeed, 0.0f);
            }
            position.y = support;
            velocity.y = 0.0f;
            controller->grounded = true;
        }
        else if (controller->grounded && velocity.y <= 0.0f && position.y - support <= settings.groundSnap)
        {
            position.y = support;
            velocity.y = 0.0f;
        }
        else
        {
            position.y = nextY;
            controller->grounded = false;
        }

        transform->position = position;
        UpdateCameraFeel(*controller, settings, distanceMoved, wasGrounded, fallSpeed, position.y - heightBefore, deltaSeconds);
    }

    Vector3 EyePosition(const World& world, EntityID player, const PlayerSettings& settings, float alpha)
    {
        const PlayerController* controller = world.Players().Get(player);
        const Transform* transform = world.Transforms().Get(player);
        if (controller == nullptr || transform == nullptr)
        {
            return { 0.0f, 0.0f, 0.0f };
        }

        const Vector3& from = controller->previousPosition;
        const Vector3& to = transform->position;
        const float crouch = Lerp(controller->previousCrouchBlend, controller->crouchBlend, alpha);
        const float eyeHeight = Lerp(settings.standingEyeHeight, settings.crouchingEyeHeight, crouch);
        return { Lerp(from.x, to.x, alpha), Lerp(from.y, to.y, alpha) + eyeHeight, Lerp(from.z, to.z, alpha) };
    }

    Camera3D PlayerCamera(const World& world, EntityID player, const PlayerSettings& settings, float alpha)
    {
        Camera3D camera{};
        camera.position = EyePosition(world, player, settings, alpha);
        camera.up = { 0.0f, 1.0f, 0.0f };
        camera.fovy = settings.camera.fieldOfView;
        camera.projection = CAMERA_PERSPECTIVE;

        const PlayerController* controller = world.Players().Get(player);
        if (controller == nullptr)
        {
            camera.target = { camera.position.x, camera.position.y, camera.position.z - 1.0f };
            return camera;
        }

        // Interpolate the body's motion between simulation steps, like the eye position.
        const CameraFeelState& from = controller->previousFeel;
        const CameraFeelState& to = controller->feel;
        float toPhase = to.stridePhase;
        if (toPhase < from.stridePhase)
        {
            toPhase += TwoPi; // Wrapped around during this step
        }
        const float phase = Lerp(from.stridePhase, toPhase, alpha);
        const float bob = Lerp(from.bobStrength, to.bobStrength, alpha);
        const float roll = Lerp(from.roll, to.roll, alpha);
        const float dip = Lerp(from.landingDip, to.landingDip, alpha);
        const float step = Lerp(from.stepOffset, to.stepOffset, alpha);

        // One dip per footstep, one slow side-to-side sway per stride.
        const CameraFeelSettings& feel = settings.camera;
        const float vertical = -feel.bobHeight * bob * (0.5f - 0.5f * std::cos(2.0f * phase)) - dip + step;
        const float sideways = feel.bobSway * bob * std::sin(phase);
        const Vector3 right = RightFromYaw(controller->yaw);
        camera.position = { camera.position.x + right.x * sideways, camera.position.y + vertical,
                            camera.position.z + right.z * sideways };

        const Vector3 look = LookDirection(*controller);
        camera.target = { camera.position.x + look.x, camera.position.y + look.y, camera.position.z + look.z };
        camera.up = RotateAround({ 0.0f, 1.0f, 0.0f }, look, roll);
        return camera;
    }
}
