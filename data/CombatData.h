#pragma once

// Firearms and practice targets. Data only: data/weapons.json is read into
// these structs by src/combat/WeaponLoader, and the behaviour lives in
// src/combat/. Distances are metres, times seconds, angles radians.

#include "data/HealthData.h"

#include <raylib.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace game
{
    // Where a hand holds the rifle, in the rifle's own frame (x right, y up,
    // -z ahead; the origin is the rear sight) or, on the bolt, the bolt's.
    struct HandGrip
    {
        Vector3 wrist{ 0.0f, 0.0f, 0.0f };
        Vector3 fingers{ 0.0f, 0.0f, -1.0f }; // Direction from the wrist to the knuckles
        Vector3 palm{ 0.0f, 1.0f, 0.0f };     // Direction the palm faces
        Vector3 elbow{ 0.0f, -1.0f, 0.0f };   // Direction the elbow points
        std::array<float, 3> curl{};          // Finger joints, knuckle to tip (radians, towards the palm)
        std::array<float, 3> index{};         // The index finger's own (on the trigger, say)...
        std::array<float, 3> ring{};          // ...and the ring and little fingers' (a grip that is deeper at the back)
        std::array<float, 3> pinky{};
        std::array<float, 3> thumb{};
        // Where the thumb's first bone points, in the hand's own frame (along
        // the fingers, across towards the index finger, the way the palm
        // faces). Zero: left as the skeleton has it, and `thumb` bends every
        // joint towards the palm. Given (a fist): the first bone points there
        // and `thumb`'s second and third angles close the rest of it over the
        // fingers (round the same line the fingers bend about, the other way).
        Vector3 thumbAim{ 0.0f, 0.0f, 0.0f };
        // With thumbAim: where the rest of the thumb points (same frame), for
        // a thumb laid against the fingers instead of closed round a grip.
        Vector3 thumbTip{ 0.0f, 0.0f, 0.0f };
        // How far the fingers fan apart: 1 as the skeleton has them at rest,
        // 0 side by side (each pointing straight along the hand before it bends).
        float spread = 1.0f;
    };

    // How the rifle is held: both hands on it, and where the right hand goes
    // to work the bolt and to load.
    struct FirearmHands
    {
        HandGrip right;   // On the grip, finger on the trigger
        HandGrip left;    // Under the fore-end
        HandGrip bolt;    // The right hand on the bolt knob (in the bolt's frame; its elbow in the rifle's)
        HandGrip loading; // The right hand pressing a round into the magazine
        // The left hand when it holds nothing (a knife in the right): where it
        // is kept, in the view's frame (x right, y up, -z ahead of the eye).
        HandGrip free;
        bool hasFree = false;
        float moveTime = 0.2f; // Seconds for the right hand to go from the grip to the bolt and back
    };

    // How a weapon works.
    enum class FirearmKind : std::uint8_t
    {
        BoltAction, // Worked by hand after every shot, loaded a round at a time (the Karabiner 98k)
        SemiAuto,   // Fires each time the trigger is pulled, fed from a magazine that is changed (the Makarov)
        Melee       // No rounds at all: it strikes whoever is within reach (the knife)
    };

    // What can be fitted to a weapon. A weapon has one place for a sight
    // (the red dot or the scope) and one at the muzzle (the suppressor).
    enum class AttachmentKind : std::uint8_t
    {
        RedDot,
        Scope,
        Suppressor
    };
    inline constexpr std::size_t AttachmentKindCount = 3;

    // What is fitted to a weapon, as bits (see AttachmentBit).
    using Attachments = std::uint8_t;
    constexpr Attachments AttachmentBit(AttachmentKind kind)
    {
        return static_cast<Attachments>(1u << static_cast<unsigned>(kind));
    }
    constexpr bool IsSight(AttachmentKind kind)
    {
        return kind != AttachmentKind::Suppressor;
    }

    // Something fitted to a weapon ("attachments" in data/weapons.json).
    struct AttachmentDefinition
    {
        AttachmentKind kind = AttachmentKind::RedDot;
        std::string key;   // "red_dot", "scope_4x", "suppressor"
        std::string name;
        std::string item;  // Its key in data/items.json
        std::string model; // Asset catalogue model, drawn on the weapon

        // Sights. The model's origin is the middle of the underside of its
        // mount; it looks along -Z.
        float zoom = 1.0f;         // How many times nearer things look through it
        float axisHeight = 0.03f;  // Its line of sight above its origin
        float eyepieceZ = 0.04f;   // Where its rear lens is (towards the eye is +Z)
        float eyeRelief = 0.09f;   // The eye sits this far behind that, aiming
        float aimTimeScale = 1.0f; // Raising it to the eye takes this much longer
        float swayScale = 1.0f;    // The sights drift this much more (a scope shows every tremor)

        // The suppressor. Its origin is the middle of its rear face.
        float length = 0.19f;
        float noiseScale = 0.15f;    // A shot is heard from this much of the distance
        float velocityScale = 1.0f;  // The bullet leaves this much as fast
        float recoilScale = 0.85f;   // The weight at the muzzle tames the kick
    };

    // A weapon held in the hands: a rifle, a pistol, or a knife. Field names
    // match the keys in data/weapons.json.
    struct FirearmDefinition
    {
        FirearmKind kind = FirearmKind::BoltAction;
        // Its sounds are "<sounds>_shot", "<sounds>_shot_suppressed",
        // "<sounds>_dry_fire" (and for a pistol "<sounds>_slide",
        // "<sounds>_magazine_out", "<sounds>_magazine_in"; for a knife
        // "<sounds>_swing") in data/sounds.json.
        std::string sounds = "rifle";

        // Its model's own layout (x right, y up, -z ahead; the origin is the
        // rear sight, the sight line runs along -Z): the bore this far below
        // the sights, the muzzle, where a spent case leaves it, and how far
        // the bolt (or slide) travels back.
        float boreHeight = -0.032f;
        float muzzleZ = -0.52f;
        Vector3 caseExit{ 0.0f, -0.026f, 0.129f };
        float boltTravel = 0.10f;
        // Where the rear sight sits from the eye (x right, y up, -z ahead)
        // aiming, and held at the hip; and the point it turns about when it
        // is lowered to run with (the right hand's grip).
        Vector3 aimOffset{ 0.0f, 0.0f, -0.43f };
        Vector3 hipOffset{ 0.12f, -0.10f, -0.42f };
        Vector3 gripPivot{ 0.0f, -0.09f, 0.33f };
        // What can be fitted to it (bits: see AttachmentBit), where a sight's
        // mount sits, and the model of the rail it is fitted on (drawn only
        // with a sight; "" = none).
        Attachments allowedAttachments = 0;
        Vector3 opticMount{ 0.0f, 0.01f, 0.10f };
        std::string opticRail;
        bool twoHanded = true;        // The left hand holds it too

        // A pistol's magazine: seconds to draw the old one, seat the new and
        // (the chamber empty) rack the slide; and how far and which way it
        // is drawn out.
        float magazineOutTime = 0.5f;
        float magazineInTime = 0.6f;
        float rackTime = 0.35f;
        Vector3 magazineDraw{ 0.0f, -0.12f, 0.03f };

        // A knife: seconds a strike takes, how far through it the blade
        // lands (0..1), and how far it reaches from the eye.
        float strikeTime = 0.5f;
        float strikeAt = 0.4f;
        float reach = 1.3f;

        std::string name;
        std::string item;             // Its key in data/items.json (as carried, dropped and looted)
        std::string viewModel;        // Asset catalogue model held in first person ("" = none)
        std::string caseModel;        // Asset catalogue model of the spent case it throws out ("" = none)

        // Ammunition
        int magazineCapacity = 5;     // Rounds the magazine holds (a sixth can sit in the chamber)

        // Ballistics: the bullet is simulated in flight, so it takes time to
        // arrive and drops over distance.
        float damage = 70.0f;         // Health taken from the body part hit (practice targets' zones scale it)
        WoundChances wounds;          // How likely a person hit bleeds, or a limb hit breaks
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
        float lowerTime = 0.3f;       // Bringing it down to run with, or back up ready to fire
        float aimFieldOfView = 42.0f; // Vertical field of view while aiming (degrees)
        float aimMoveSpeedScale = 0.6f; // Walking speed while aiming

        // Noise heard by others (Milestone 5): how far away a shot can be heard.
        float shotNoiseRadius = 700.0f;

        FirearmHands hands;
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

    // Every attachment there is, by AttachmentKind.
    using AttachmentSet = std::array<AttachmentDefinition, AttachmentKindCount>;

    struct CombatDefinitions
    {
        FirearmDefinition rifle;      // The Karabiner 98k (the scavengers' too)
        FirearmDefinition pistol;     // The Makarov
        FirearmDefinition knife;
        AttachmentSet attachments;
        PracticeTargetDefinition target;

        const AttachmentDefinition& Attachment(AttachmentKind kind) const { return attachments[static_cast<std::size_t>(kind)]; }
    };
}
