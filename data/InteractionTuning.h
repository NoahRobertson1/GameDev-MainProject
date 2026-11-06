#pragma once

// Interaction tuning values. Data only: the behaviour lives in src/interaction/.

namespace game
{
    // Reach is measured from the eye along the view ray, so things that sit
    // lower need a little more to feel the same: both values work out to
    // roughly arm's length plus a step.
    struct InteractionTuning
    {
        float doorReach = 1.3f;      // Door handles are ~0.6 m below the eye
        float containerReach = 1.6f; // Chest and crate lids are ~1.1 m below the eye
        float pickupReach = 1.9f;    // Things lying on the ground are ~1.6 m below the eye: a crouch or a bend
        float maxRayLength = 2.0f;   // Nothing further away is ever considered
        float bodyReach = 1.9f;      // A body on the ground, from its middle (as things lying there)
        float lootWalkAway = 0.8f;   // Searching something closes once the eye is this much beyond reach of it
        float restReach = 1.9f;      // A cot, ~1.2 m below the eye (as things lying about)
        int containerSlots = 8;      // A container's slots, unless its data says otherwise

        float doorOpenAngle = 1.75f; // Radians (~100 degrees)
        float doorSwingSpeed = 2.5f; // Radians per second
        float lidOpenAngle = 1.9f;   // Radians (~110 degrees)
        float lidSwingSpeed = 3.0f;  // Radians per second
    };

    inline constexpr InteractionTuning DefaultInteractionTuning{};
}
