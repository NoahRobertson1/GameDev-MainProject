#pragma once

// The save: a snapshot of everything in the world that can change, taken at
// a safe location and put back on death (see docs and Application). It is
// laid over the world as it was built (World::ResetTo), so what it does not
// mention is as the region's data makes it. Things are named by their
// StableId and items by their keys, never by entity numbers or hashes, so a
// save still fits the world after the game is rebuilt.

#include "animation/Skeleton.h"
#include "data/HealthData.h"
#include "data/ItemData.h"
#include "world/Components.h"
#include "world/Entity.h"
#include "world/Events.h"

#include <raylib.h>

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace game
{
    class World;

    inline constexpr int SaveVersion = 1;

    struct SavedStack
    {
        std::string item; // Its key (empty: an empty slot)
        int quantity = 0;
        int loaded = 0;   // A weapon: the rounds in it...
        int fitted = 0;   // ...and what is fitted to it (bits: see AttachmentBit)
    };

    struct SavedBody
    {
        struct Part
        {
            float current = 0.0f;
            Bleeding bleeding = Bleeding::None;
            float bleedingTime = 0.0f;
            bool fractured = false;
        };
        std::array<Part, BodyPartCount> parts{};
        bool dead = false;
        DamageKind causeOfDeath = DamageKind::Bullet;
        BodyPart fatalPart = BodyPart::Thorax;
        std::uint32_t hits = 0;
        BodyPart lastHitPart = BodyPart::Thorax;
        std::uint32_t randomState = 0;
    };

    struct SavedInventory
    {
        std::vector<SavedStack> slots;
        std::string weapon; // In the hands (an item key; empty: none)
    };

    struct SavedFirearm
    {
        bool held = false;
        int magazine = 0;
        bool chambered = false;
        int fitted = 0;   // What is fitted to it (bits: see AttachmentBit)
    };

    // A body gone limp, as it lies.
    struct SavedRagdoll
    {
        std::vector<Vector3> points;
        std::vector<BoneTransform> pose;
        Matrix modelToWorld{};
    };

    struct SavedPlayer
    {
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        float yaw = 0.0f;
        float pitch = 0.0f;
        bool crouched = false;
        SavedBody body;
        Needs needs;
        SavedInventory inventory;
        SavedFirearm firearm;
    };

    // What a scavenger had noticed: how alarmed it was, where it thought
    // the player was (if anywhere) and which of its dead it knew of. Times
    // are kept as how long ago, since the clock runs on through a load.
    struct SavedKnowledge
    {
        Awareness level = Awareness::Unaware;
        float awareness = 0.0f;
        bool knowsWhere = false;
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        Vector3 velocity{ 0.0f, 0.0f, 0.0f };
        float error = 0.0f;
        double age = 0.0;                  // Seconds before the save it was learned
        bool seen = false;
        InformationSource kind = InformationSource::Heard;
        std::vector<std::string> bodies;   // By StableId
    };

    struct SavedCharacter
    {
        std::string id;
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        float yaw = 0.0f;
        SavedBody body;
        std::optional<SavedInventory> inventory; // What they carry (the scavengers)
        SavedFirearm firearm;
        std::optional<SavedRagdoll> ragdoll;     // Dead, as they lie
        std::optional<SavedKnowledge> knowledge; // What they had noticed (the scavengers)
    };

    // A group: where on its round it was, who led, and its losses.
    struct SavedGroup
    {
        std::string id;
        GroupState state = GroupState::Patrolling; // Patrolling, travelling or regrouping (saves are made while all is calm)
        std::size_t routeIndex = 0;
        float waitLeft = 0.0f;
        float regrouping = 0.0f;
        bool fallenBack = false;
        std::string leader;                // By StableId
        std::vector<std::string> fallen;
    };

    // Something the Director had on record ("player" names the player).
    struct SavedEvent
    {
        WorldEventType type = WorldEventType::Gunshot;
        Vector3 location{ 0.0f, 0.0f, 0.0f };
        std::string source;
        std::string subject;
        double age = 0.0;                  // Seconds before the save
        float radius = 0.0f;
    };

    struct SavedDoor
    {
        std::string id;
        bool open = false;
        float angle = 0.0f;
    };

    struct SavedContainer
    {
        std::string id;
        bool searched = false;
        std::vector<SavedStack> contents;
    };

    // Something lying about: placed there by the region, or dropped since.
    struct SavedPickup
    {
        SavedStack stack;
        int loadedRounds = 0;
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        Vector3 rotation{ 0.0f, 0.0f, 0.0f };
    };

    // The Stalker between visits: what it remembers of the player, and when
    // it is next due. (Saves are made resting; whatever it was in the middle
    // of, it is away again when the game is loaded, and turns up in its own
    // time. Where it stood and its wounds are saved as any character's.)
    struct SavedStalker
    {
        float pause = 0.0f;              // Seconds until it turns up
        int sightings = 0;               // Times seen and left since its last attack
        int visits = 0;                  // Times it has come and gone since then
        bool hurt = false;
        bool attacked = false;
        bool held = false;               // Not yet let loose (the player has not been inside a building)
        double sinceLastSeen = 1.0e6;    // Seconds before the save (a great many: never)
        double sinceLastEncounter = 1.0e6;
        double sinceLastAttack = 1.0e6;
        std::uint32_t randomState = 0;
    };

    struct SaveGame
    {
        int version = SaveVersion;
        std::string region;      // The region file it was made in
        std::string place;       // Where it was made (the safe location's StableId, if any)
        double playedSeconds = 0.0;
        SavedPlayer player;
        std::vector<SavedCharacter> characters;
        std::vector<SavedDoor> doors;
        std::vector<SavedContainer> containers;
        std::vector<SavedPickup> pickups;
        std::vector<SavedGroup> groups;
        std::vector<SavedEvent> events;
        std::optional<SavedStalker> stalker;
    };

    // Takes the snapshot.
    SaveGame CaptureSave(const World& world, EntityID player, const ItemDefinitions& items);

    // Lays a save over the world, which should be as it was built (see
    // World::ResetTo). Returns what could not be put back (things the save
    // names that the world no longer has), for the log.
    std::vector<std::string> ApplySave(World& world, EntityID player, const SaveGame& save, const ItemDefinitions& items);

    // As JSON, and back (std::nullopt with `error` set if it is not a save
    // this version of the game can read).
    std::string SaveToJson(const SaveGame& save);
    std::optional<SaveGame> SaveFromJson(std::string_view json, std::string& error);

    // On disk. Written to a temporary file first and then moved over the old
    // save, so a crash part way never leaves a broken one.
    bool WriteSaveFile(const std::filesystem::path& file, const SaveGame& save, std::string& error);
    std::optional<SaveGame> ReadSaveFile(const std::filesystem::path& file, std::string& error);
}
