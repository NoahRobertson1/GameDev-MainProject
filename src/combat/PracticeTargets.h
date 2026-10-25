#pragma once

namespace game
{
    class World;

    // Lying angle of a defeated practice target (radians from upright).
    inline constexpr float PracticeTargetLyingAngle = 1.45f; // ~83 degrees: resting on its side of the post

    // Defeated targets fall over away from the shot that defeated them, stop
    // blocking bullets, lie still for a while, then stand back up with full
    // health. Moves each target's parts to match.
    void UpdatePracticeTargets(World& world, float deltaSeconds);
}
