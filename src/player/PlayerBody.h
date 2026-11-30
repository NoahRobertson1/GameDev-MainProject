#pragma once

#include "animation/CharacterAnimation.h"
#include "animation/CharacterRig.h"
#include "data/CombatData.h"
#include "data/PlayerTuning.h"
#include "world/Entity.h"

#include <raylib.h>

#include <optional>

namespace game
{
    class World;

    // The player's own body (true first person, with a CharacterBody on the
    // player's entity). One simulation step: the legs turn towards the way
    // the player moves (stepping backwards when going back, and round on the
    // spot when the view turns too far), the walking follows the player's
    // speed and crouch, and the right hand goes to the bolt while it is
    // worked. Call after the player and their firearm have moved.
    void UpdatePlayerBody(World& world, EntityID player, const CharacterRigLibrary& rigs, const PlayerSettings& settings,
                          float deltaSeconds);

    // What the body is drawn for this frame.
    struct PlayerBodyView
    {
        Vector3 eye{ 0.0f, 0.0f, 0.0f }; // Where the player's camera is (the body's eye is put there)
        float alpha = 1.0f;              // Between the last simulation step and the next (0..1)
        float stepSeconds = 1.0f / 60.0f;
        bool firstPerson = true;         // Seen from its own eyes: no head, and the arms are drawn with the rifle
        const Matrix* rifle = nullptr;   // The held rifle's frame in the world (nullptr = empty-handed)
        const Matrix* bolt = nullptr;    // Its bolt's
        const FirearmHands* hands = nullptr;
        bool twoHanded = true;           // The left hand holds it too (a knife: only the right)
        const Matrix* viewFrame = nullptr; // The eye's frame in the world (camera to world): where a free hand is kept
        // Running with the rifle lowered (0..1): the body carries it as its
        // run does, instead of holding it where the view does; where it ends
        // up (model to world) is written to `carried`.
        float lowered = 0.0f;
        Matrix* carried = nullptr;
    };

    // Poses the player's body for drawing: the walking and crouching, the
    // upper body turned to the view and bent with it, the eye at the camera
    // and the hands on the rifle. False if the player has no body.
    bool PosePlayerBody(const World& world, EntityID player, const CharacterRigLibrary& rigs, const PlayerSettings& settings,
                        const PlayerBodyView& view, CharacterDraw& out);

    // Once the player is dead: out of the fallen body's eyes, wherever the
    // death leaves its head (`alpha` and `stepSeconds` as for PlayerBodyView).
    // The field of view is left to the caller. std::nullopt while alive.
    std::optional<Camera3D> DeadPlayerView(const World& world, EntityID player, const CharacterRigLibrary& rigs, float alpha,
                                           float stepSeconds);
}
