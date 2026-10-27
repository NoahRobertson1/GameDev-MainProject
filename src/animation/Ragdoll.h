#pragma once

#include "animation/Animator.h"
#include "animation/CharacterRig.h"
#include "world/Components.h"
#include "world/Entity.h"

#include <raylib.h>

#include <vector>

namespace game
{
    class World;
    class WorldQuery;

    // Ragdolls: when a person dies their body goes limp. A point at each
    // main joint falls under gravity (Verlet integration); links between the
    // points keep the bones their length and stand in for joint limits (a
    // knee or elbow folds only so far, the trunk bends only a little, the
    // head stays on the shoulders), and the points rest on the ground and
    // anything solid. The bones are then turned to follow the points.

    // Finds the ragdoll's points and links from the rest pose. Needs
    // PrepareHumanoid() first and the feet's bones. False (leaving it
    // invalid) if a bone is missing.
    bool PrepareRagdoll(CharacterRig& rig, const FootBones& feet);

    // The body going limp as it is now: posed by `animator`, placed by
    // `modelToWorld`, moving at `velocity` (metres per second). A bullet's
    // push (`push`: direction and speed, metres per second) knocks the part
    // hit (`hit`) hardest, and the knees give way.
    Ragdoll StartRagdoll(const CharacterRig& rig, const AnimatorState& animator, const Matrix& modelToWorld, Vector3 velocity,
                         Vector3 push, BodyPart hit, float stepSeconds);

    // As StartRagdoll(), for a character in the world that has just been
    // killed: pushed by the bullet that killed it (or, dying another way,
    // sagging backwards).
    void StartCharacterRagdoll(World& world, const CharacterRig& rig, EntityID character, float stepSeconds);

    // One simulation step of every ragdoll that has not settled.
    void UpdateRagdolls(World& world, const CharacterRigLibrary& rigs, const WorldQuery& query, float deltaSeconds);

    // The bones (model space, as for drawing) following the points, `alpha`
    // of the way from the last step to this one.
    void RagdollModelSpace(const CharacterRig& rig, const Ragdoll& ragdoll, float alpha, std::vector<Matrix>& out);
}
