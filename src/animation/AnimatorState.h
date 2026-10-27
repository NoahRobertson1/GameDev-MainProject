#pragma once

namespace game
{
    // What drives a character's animation, kept with the character in the
    // world. Updated each simulation step; the pose itself is worked out
    // from it when needed (drawing, hit zones).
    struct AnimatorState
    {
        float speed = 0.0f;   // Ground speed the steps follow (metres per second)
        float crouch = 0.0f;  // 0 standing .. 1 crouched
        float phase = 0.0f;   // How far through a stride (0..1). The walking clips share it, so the feet stay in step as they blend.
        float idleTime = 0.0f;
        bool backwards = false; // The walking clips play in reverse (stepping backwards)
        bool armed = false;     // Carrying a rifle: its own clips (the rig's `armed` set), if it has them...
        bool armedCrouch = true; // ...crouched too (the player's body keeps the plain, deeper crouch)
        bool aiming = false;    // Standing with the rifle raised to aim (its "rifle_aim" clip)
        float limp = 0.0f;      // 0..1: limping on an injured leg...
        float limpSide = 1.0f;  // ...the left (+1) or the right (-1)

        int action = -1;      // A one-off clip playing over the rest (a hit, a death): index into the rig's clips, -1 = none
        float actionTime = 0.0f;
        float actionWeight = 0.0f;
        bool actionHold = false; // Stays on the clip's last frame (a death)
    };
}
