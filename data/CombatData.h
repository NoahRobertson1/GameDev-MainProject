#pragma once

// Firearms and practice targets. Data only: data/weapons.json is read into
// these structs by src/combat/WeaponLoader, and the behaviour lives in
// src/combat/. Distances are metres, times seconds, angles radians.

#include <string>

namespace game
{
    // A bolt-action rifle. Field names match the keys in data/weapons.json.
    struct FirearmDefinition
    {
        std::string name;
        std::string viewModel;        // Asset catalogue model held in first person ("" = none)
        std::string caseModel;        // Asset catalogue model of the spent case it throws out ("" = none)

        // Ammunition
        int magazineCapacity = 5;     // Rounds the magazine holds (a sixth can sit in the chamber)

        // Ballistics: the bullet is simulated in flight, so it takes time to
        // arrive and drops over distance.
        float damage = 70.0f;         // Health removed by a body hit (hit zones scale it)
        float muzzleVelocity = 760.0f; // Metres per second
        float velocityDecay = 0.35f;  // Air drag: speed falls by this fraction per second (exponential)
        float maxRange = 800.0f;      // The bullet is dropped after travelling this far

        // Accuracy: shots leave within a cone this wide (half-angle).
        float hipSpread = 0.035f;     // Firing from the hip (~2 degrees)
        float aimSpread = 0.0015f;    // Aiming down the sights (~0.1 degrees)
        float moveSpread = 0.025f;    // Added at walking speed (scaled by speed)
        float swayAmplitude = 0.004f; // Aiming: slow drift of the sights from breathing and muscle tremor
        float swayRate = 0.35f;       // Cycles per second

        // Recoil: the muzzle kicks up and a little sideways, and the shooter
        // pulls most of it back down.
        float recoilPitch = 0.05f;    // ~3 degrees up per shot
        float recoilYaw = 0.012f;     // Random sideways, up to this much either way
        float recoilRecovery = 0.9f;  // Fraction of the kick pulled back down
        float recoilRecoverySpeed = 7.0f; // Per second

        // Handling times
        float fireRecovery = 0.3f;    // After a shot, before the bolt is worked
        float boltOpenTime = 0.35f;   // Lift and pull back (throws out the spent case)
        float boltCloseTime = 0.4f;   // Push forward and turn down (chambers the next round)
        float loadRoundTime = 0.55f;  // Pressing one round into the magazine
        float caseEjectSpeed = 2.5f;  // Metres per second the spent case is thrown out at (up and to the right)
        float aimTime = 0.25f;        // Raising the sights to the eye
        float aimFieldOfView = 42.0f; // Vertical field of view while aiming (degrees)
        float aimMoveSpeedScale = 0.6f; // Walking speed while aiming

        // Noise heard by others (Milestone 5): how far away a shot can be heard.
        float shotNoiseRadius = 700.0f;
    };

    // A straw training dummy on a post that falls over when defeated and
    // stands back up after a while.
    struct PracticeTargetDefinition
    {
        float health = 100.0f;
        float headDamageScale = 2.5f; // Head hits: one rifle round is enough
        float resetTime = 8.0f;       // Seconds lying down before standing back up
        float fallSpeed = 3.0f;       // Radians per second
    };

    struct CombatDefinitions
    {
        FirearmDefinition rifle;      // The player's firearm
        int startingReserve = 15;     // Loose rounds the player carries at the start
        PracticeTargetDefinition target;
    };
}
