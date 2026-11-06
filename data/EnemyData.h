#pragma once

// The scavengers: how they notice the player and how they behave. Data
// only: data/enemies.json is read into these structs by src/ai/EnemyLoader,
// and the behaviour lives in src/ai/. Distances are metres, times seconds,
// angles radians.

#include "data/ItemData.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace game
{
    // What a scavenger says (or cries out) as it goes: a shouted line when
    // something happens. Each is a sound "voice_<voice>_<line>" in
    // data/sounds.json (the line's name as below).
    enum class VoiceLine : std::uint8_t
    {
        Suspicious, // Heard or glimpsed something: "Hello?", "Who's there?"
        Spotted,    // Sees the player: "Contact!", "Over there!"
        Reloading,
        Moving,     // Leaving cover for other cover
        Searching,  // Lost the player, going to look: "Where'd he go?"
        GivingUp,   // Calming down again: "Must have been nothing."
        Hurt,       // Hit: a cry of pain
        Dying,      // Killed (unless shot in the head): a last groan
        Killed,     // Has killed the player: "Got him."
        Count
    };

    inline constexpr std::size_t VoiceLineCount = static_cast<std::size_t>(VoiceLine::Count);
    inline constexpr std::array<std::string_view, VoiceLineCount> VoiceLineNames{
        "suspicious", "spotted", "reloading", "moving", "searching", "giving_up", "hurt", "dying", "killed"
    };

    struct VoiceDefinition
    {
        std::vector<std::string> voices; // Each scavenger speaks with one of these (in turn); none: they are silent
        float quietTime = 3.0f;          // Seconds at least between two lines (except seeing the player, pain and a kill)
        std::array<float, VoiceLineCount> chance{ 0.6f, 0.9f, 0.7f, 0.5f, 0.7f, 0.6f, 1.0f, 1.0f, 0.8f }; // Of saying each, when it happens
    };

    // How a scavenger notices the player: by sight, gradually, and by
    // hearing the noises the player makes; and how long it remembers.
    struct PerceptionDefinition
    {
        // Sight
        float eyeHeight = 1.6f;         // Standing (crouched: crouchedEyeHeight)
        float crouchedEyeHeight = 1.0f;
        float viewAngle = 1.05f;        // Half the width of its sharp central view (~60 degrees each side)...
        float peripheralAngle = 1.75f;  // ...and of the edge of its sight (~100 degrees), where it notices less
        float peripheralRate = 0.3f;    // How much slower it notices at the edge of its sight
        float sightRange = 140.0f;      // It never sees further than this
        // Fog: noticing slows as the fog hides the player (by how much of them
        // shows through it, as the player sees things: see world/Fog), and
        // with less than this showing it cannot make them out at all, even
        // alerted (it loses them, and searches where they were).
        float minClarity = 0.12f;
        // Seconds it takes to spot a fully visible, standing, walking
        // person dead ahead: spotTime + spotTimePerMetre * distance.
        float spotTime = 0.4f;
        float spotTimePerMetre = 0.08f;
        float stillRate = 0.6f;         // Noticing someone standing still is this much slower...
        float runningRate = 1.7f;       // ...and someone running this much faster (walking is 1)
        float crouchedRate = 0.55f;     // Someone crouched is this much harder to make out
        float suspiciousAt = 0.3f;      // Awareness (0..1) at which it is suspicious: it stops and looks...
        float forgetRate = 0.12f;       // ...and per second it loses this much while seeing nothing (before it is alerted)

        // Hearing: a noise is heard within its radius times hearingScale;
        // how much it raises suspicion falls off with distance.
        float hearingScale = 1.0f;
        float footstepSuspicion = 0.6f; // A footstep right beside it (less further off)
        float doorSuspicion = 0.7f;     // A door opened or shut nearby
        float heardError = 0.12f;       // Where a sound came from is only known to within this share of its distance
        // Fighting together: one that can see the player calls out where
        // they are to the others within this many metres. Further off, the
        // others hear its shots and come towards it.
        float callRadius = 50.0f;

        // Memory: once alerted (it has seen the player clearly, been shot at,
        // or heard a shot), it knows something is up for this long after it
        // last saw or heard them, then calms down again.
        float memory = 45.0f;
        float updateInterval = 0.1f;    // Seconds between looks (spread over the scavengers)
        float turnSpeed = 3.0f;         // Radians per second it turns to face what it noticed
    };

    // What a scavenger does about it.
    struct BehaviourDefinition
    {
        // Calm
        float wanderRadius = 25.0f;     // Without a patrol, it wanders this far from where it started...
        float wanderPause = 6.0f;       // ...pausing this long at each place
        float investigateLook = 6.0f;   // Suspicious: it goes to look, then looks round this long

        // Fighting
        float engageRange = 150.0f;     // It shoots at the player no further away than this
        float reactionTime = 0.6f;      // Seconds from seeing the player to raising the rifle and starting to aim
        float aimTime = 1.4f;           // Seconds for its aim to settle...
        float aimErrorStart = 0.026f;   // ...from this far off (radians; ~1.5 degrees)...
        float aimErrorEnd = 0.005f;     // ...to this (~0.3 degrees)
        float fogAimError = 0.03f;      // Shooting at someone half lost in the fog: up to this much more (radians,
                                        // ~1.7 degrees), as less of them shows (none in clear air)
        float trackingLag = 0.25f;      // It leads a moving target, but its aim may trail by up to this many seconds of its movement
        int shotsBeforeCover = 2;       // Shots fired in the open, while being shot at, before it takes cover
        float underFireTime = 4.0f;     // Seconds after the player last shot (at it or near it) that it counts as being shot at
        float coverRadius = 20.0f;      // How far it looks for cover
        float coverMinDistance = 8.0f;  // Cover closer than this to the player is no good
        float hideTime = 2.5f;          // In cover: seconds hidden between peeks...
        float peekTime = 3.0f;          // ...and up, looking and shooting
        int peeksBeforeMoving = 3;      // Then it moves to other cover
        float lostSightTime = 8.0f;     // Not seeing the player for this long, it goes looking for them...
        float searchRadius = 10.0f;     // ...round where they were last seen...
        int searchPoints = 4;           // ...at this many places...
        float searchLook = 3.0f;        // ...looking round this long at each
        float retreatHealth = 0.45f;    // Hurt below this share of its health, it falls back to cover further off
        int reserveRounds = 20;         // Loose rounds it carries

        VoiceDefinition voice;          // The file's own "voice" section
    };

    // What each carries besides its rifle, found on the body once it is
    // dead: its spare rounds (BehaviourDefinition::reserveRounds) and each
    // of `items` by chance, in this many slots.
    struct CarriedDefinition
    {
        int slots = 6;
        std::vector<CarriedItem> items;
    };

    struct EnemyDefinitions
    {
        PerceptionDefinition perception;
        BehaviourDefinition behaviour;
        CarriedDefinition carried;
    };
}
