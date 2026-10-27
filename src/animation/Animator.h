#pragma once

#include "animation/AnimatorState.h"
#include "animation/CharacterRig.h"

#include <string_view>

namespace game
{
    // Advances the clips: `speed` (m/s) and `crouch` (0..1) are what the
    // character is doing now.
    void UpdateAnimator(const CharacterRig& rig, AnimatorState& state, float speed, float crouch, float seconds);

    // Plays a one-off clip over the walking and standing, blending in and
    // (unless held) back out at its end. Unknown clips are ignored.
    void PlayAction(const CharacterRig& rig, AnimatorState& state, std::string_view clip, bool hold);

    // The pose for the state: the walking clips for its speed and crouch,
    // blended, with any one-off clip over them, and the upper body leaning
    // with a limp.
    void EvaluateAnimator(const CharacterRig& rig, const AnimatorState& state, Pose& out);

    // Eases the limp in or out: `side` is the injured leg (+1 left, -1
    // right) or 0 for none (or both, which shuffle rather than limp).
    void SetLimp(AnimatorState& state, float side, float seconds);

    // How far a limp leans the upper body this moment (radians about the
    // character's forward axis, +Z; negative leans to its left, +X): over
    // the bad leg while it takes the weight when walking, and off it onto
    // the good leg when standing.
    float LimpLean(const AnimatorState& state);

    // The bones a character's feet are measured by.
    struct FootBones
    {
        std::string_view leftAnkle;
        std::string_view leftToe;
        std::string_view rightAnkle;
        std::string_view rightToe;
    };

    // Measures each walking clip's ground speed and stride from its feet and
    // finds where in each the left foot is furthest forward (phase 0), so
    // that clips made at different speeds and starting on different feet
    // blend in step (the "rifle_" set too, for carrying a rifle). Characters
    // face +Z in their files.
    void PrepareLocomotion(CharacterRig& rig, const FootBones& feet);
}
