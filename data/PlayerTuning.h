#pragma once

// Player tuning values. Data only: the behaviour lives in src/player/.

namespace game
{
    // How the first-person camera moves with the body. Purely visual: aiming
    // and interaction always use the steady eye position.
    struct CameraFeelSettings
    {
        float fieldOfView = 60.0f; // Vertical, degrees (~90 horizontal at 16:9), close to human vision

        // Head bob: one dip per footstep and a slow side-to-side sway per stride.
        float bobHeight = 0.022f;    // Metres of dip per step at walking speed
        float bobSway = 0.015f;      // Metres of sideways sway at walking speed
        float bobMaxScale = 1.4f;    // Cap on bob strength when running (relative to walking)
        float bobFadeSpeed = 6.0f;   // How quickly the bob fades in and out (per second)

        // Leaning slightly into sideways movement gives a sense of body weight.
        float strafeRoll = 0.018f;   // Radians of lean at walking speed sideways (~1 degree)
        float rollSmoothing = 8.0f;  // Per second

        // Landing: the camera dips on impact, then recovers.
        float landingDipPerSpeed = 0.02f; // Metres of dip per m/s of landing speed
        float maxLandingDip = 0.12f;
        float landingRecovery = 7.0f;     // Per second

        // Stepping up or down (kerbs, floors) eases the camera instead of snapping it.
        float stepSmoothing = 12.0f;      // Per second
        float maxStepSmoothing = 0.4f;    // Metres
    };

    // First-person movement. Speeds are deliberately unhurried
    // (design document 7.1: "deliberate rather than excessively fast").
    struct PlayerSettings
    {
        float radius = 0.35f;
        float standingHeight = 1.8f;
        float crouchingHeight = 1.2f;
        float standingEyeHeight = 1.65f;
        float crouchingEyeHeight = 1.05f;

        float walkSpeed = 2.6f;    // Metres per second
        float runSpeed = 5.2f;     // Forward only
        float crouchSpeed = 1.4f;
        float backwardSpeedScale = 0.7f;

        float groundAcceleration = 10.0f; // How quickly velocity approaches the target (per second)
        float airAcceleration = 1.5f;
        float gravity = 18.0f;            // Metres per second squared
        float stepHeight = 0.35f;         // Kerbs and low steps are walked over
        float groundSnap = 0.3f;          // Stay on the ground when walking down small drops
        float crouchTransitionSpeed = 6.0f;

        // Walking uphill is slower: speed is scaled by exp(-uphillSlowdown * slope),
        // where slope is the terrain's rise per metre in the direction of travel
        // (0.18 = 10 degrees -> ~76%, 0.36 = 20 degrees -> ~58%). Downhill is unaffected.
        float uphillSlowdown = 1.5f;
        float minSlopeSpeedScale = 0.4f;
        float slopeSampleDistance = 0.5f; // Metres ahead and behind the feet used to measure the slope

        // Gait: footsteps per second (drives head bob and footstep events).
        // People mostly lengthen their stride to go faster and only quicken
        // their steps a little, so cadence rises gently with speed; the step
        // length follows from speed / cadence. Speeds in between are blended.
        float slowCadence = 1.5f;  // Barely moving
        float crouchCadence = 1.6f; // At crouchSpeed
        float walkCadence = 1.9f;  // At walkSpeed
        float runCadence = 2.7f;   // At runSpeed

        float lookSensitivity = 0.0022f; // Radians per pixel of mouse movement
        float maxPitch = 1.5f;           // ~86 degrees up or down

        CameraFeelSettings camera;
    };
}
