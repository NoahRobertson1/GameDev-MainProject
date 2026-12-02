#pragma once

#include "world/Components.h"
#include "world/Entity.h"

#include <raylib.h>

#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace game
{
    // Identifies a sound in data/sounds.json by name, like ModelId for models.
    using SoundId = std::uint32_t;

    constexpr SoundId SoundIdFromName(std::string_view name)
    {
        return NameHash(name);
    }

    // A sound gameplay wants played. The simulation only queues these; the
    // audio system (src/audio/) plays them each frame, so gameplay never
    // touches the sound device and can be tested without one.
    struct SoundCue
    {
        SoundId sound = 0;
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        float volume = 1.0f; // Multiplies the sound's own volume
        float pitch = 1.0f;  // Multiplies its pitch
        bool attached = false; // Heard from the listener's own position (the player's footsteps and rifle)
    };

    enum class NoiseKind
    {
        Footstep,
        Gunshot,
        BulletImpact,
        Door
    };

    // Something others could hear: what, where, and how far away it carries.
    // Enemies (Milestone 5) listen for these; the AI Director and the Stalker
    // use them too. Kept for a few seconds after they happen.
    struct NoiseEvent
    {
        NoiseKind kind = NoiseKind::Footstep;
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        float radius = 10.0f; // Metres at which it can just be heard
        EntityID source = InvalidEntity;
        double time = 0.0;    // Simulation time it happened
    };

    // Something that happened in the world, as the AI Director records it
    // (see ai/Director): the truth, kept for some minutes. Nobody acts on
    // these directly; each person acts on what they saw, heard or were told.
    enum class WorldEventType
    {
        Gunshot,
        Footstep,       // Someone walking about: one event per walker, moved along as they go
        DoorOpened,     // A door or a lid, opened or shut
        PlayerSighted,  // A scavenger made out the player
        EnemyKilled,
        PlayerKilled,
        BodyDiscovered  // Someone found one of the dead
    };

    std::string_view ToString(WorldEventType type);

    struct WorldEvent
    {
        WorldEventType type = WorldEventType::Gunshot;
        Vector3 location{ 0.0f, 0.0f, 0.0f };
        EntityID source = InvalidEntity;  // Who did it (fired, walked, saw, killed, found)
        EntityID subject = InvalidEntity; // Who it was done to (seen, killed, found), if anyone
        double time = 0.0;                // Simulation time it happened (a footstep event: was last heard)
        float radius = 0.0f;              // Metres it could be heard from (0: silent)
    };

    // What the Director has taken note of so far, so each thing is recorded once.
    struct DirectorState
    {
        double noisesUpTo = -1.0;       // Noises up to this time are recorded
        std::vector<EntityID> dead;     // Whose deaths are
        std::vector<std::pair<EntityID, double>> lastSaw; // When each scavenger last had the player in sight
    };

    // A bullet striking something, for effects (dust, splinters, holes).
    struct ImpactEvent
    {
        Vector3 point{ 0.0f, 0.0f, 0.0f };
        Vector3 normal{ 0.0f, 1.0f, 0.0f };
        SurfaceMaterial material = SurfaceMaterial::Dirt;
        EntityID entity = InvalidEntity; // InvalidEntity for the ground
        bool movable = false;            // Hit something that moves (no bullet hole is left on it)
        bool blood = false;              // Hit a person
        double time = 0.0;
    };

    // A bullet in flight. Simulated in steps (with gravity and drag) so it
    // takes time to arrive and drops over distance.
    struct Projectile
    {
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        Vector3 velocity{ 0.0f, 0.0f, 0.0f };
        float damage = 0.0f;
        float decay = 0.0f;         // Fraction of speed lost per second
        float rangeLeft = 0.0f;     // Metres it may still travel
        WoundChances wounds;        // Hitting a person: how likely they bleed or a bone breaks
        EntityID shooter = InvalidEntity;
        bool blade = false;         // A knife's thrust, not a bullet: no hole, no crack
    };

    // A spent case thrown out of a rifle: it tumbles through the air,
    // bounces and rolls where it lands, and stays there.
    struct SpentCase
    {
        ModelId model = 0;          // What it looks like (0 = not drawn)
        Vector3 position{ 0.0f, 0.0f, 0.0f }; // Its middle
        Quaternion rotation{ 0.0f, 0.0f, 0.0f, 1.0f }; // Model to world (the model lies along -Z, mouth first)
        Vector3 velocity{ 0.0f, 0.0f, 0.0f };
        Vector3 spin{ 0.0f, 0.0f, 0.0f };     // Angular velocity in the world (radians per second, about this axis)
        Vector3 groundNormal{ 0.0f, 1.0f, 0.0f };
        float age = 0.0f;           // Seconds since it was thrown out
        float quietTime = 0.0f;     // Seconds until it can be heard again
        bool rolling = false;       // On the ground, sliding and settling
        bool resting = false;       // Still: no longer simulated
        std::uint32_t randomState = 1u;
    };
}
