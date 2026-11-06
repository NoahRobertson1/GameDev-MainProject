#pragma once

#include "data/CombatData.h"
#include "data/EnemyData.h"

#include <raylib.h>

#include <optional>

namespace game
{
    class NavGrid;
    class World;
    class WorldQuery;

    // Cover: where to hide, and where to stand up to look out from.
    struct CoverSpot
    {
        Vector3 hide{ 0.0f, 0.0f, 0.0f };
        Vector3 peek{ 0.0f, 0.0f, 0.0f }; // The hiding place itself, or a step or two aside (round a corner)...
        bool canPeek = false;             // ...if anywhere close by has a view of the threat
    };

    // Somewhere within `radius` metres of `from` that hides a crouched person
    // from `threat` (it could not see their head), preferably with somewhere
    // to look out from (standing up there, or a step aside); walkable and
    // reachable, not within `coverMinDistance` of the threat, and not
    // `avoid` (the last cover). `preferFar`: as far from the threat as can be
    // (falling back), rather than as close to `from`.
    std::optional<CoverSpot> FindCover(const NavGrid& grid, const WorldQuery& query, Vector3 from, Vector3 threat, float radius,
                                       float coverMinDistance, std::optional<Vector3> avoid, bool preferFar);

    // Where someone hiding at `hide` can stand to see `threat`: there, or the
    // nearest walkable place within two metres (std::nullopt if nowhere).
    std::optional<Vector3> FindPeekSpot(const NavGrid& grid, const WorldQuery& query, Vector3 hide, Vector3 threat);

    // Makes the region's scavengers (the characters given a Brain) ready to
    // go: their behaviour, senses (their looks spread over the interval),
    // a rifle with their rounds, and a voice each in turn, so neighbours
    // sound different.
    void PrepareScavengers(World& world, const EnemyDefinitions& enemies, const FirearmDefinition& rifle);

    // One simulation step of every scavenger's behaviour (call after
    // UpdatePerception and before UpdateNavAgents). Calm, it patrols or wanders
    // round where it started; suspicious, it goes to look and looks round.
    // Alerted, seeing the player within range, it stops, raises its rifle and
    // aims (its aim settling over aimTime, leading a moving target), fires
    // and works the bolt. It keeps shooting until the player shoots back;
    // then after a few shots, when hit or when it loses sight of them, it
    // runs to cover (with none, it fights on), where it hides crouched,
    // reloads and stands up to peek and shoot (already aimed),
    // moving to other cover after a few peeks or once it is seen there. Not
    // seeing the player for a while, it runs to where they were last seen
    // and searches round about, and calms down when its memory of them runs out. Badly hurt, it
    // falls back to cover further off and stops peeking. Killed, it drops its
    // rifle.
    void UpdateBehaviour(World& world, const NavGrid& grid, const WorldQuery& query, float deltaSeconds);

    // Whether any scavenger still alive is after the player: alerted, or
    // doing anything but going about its own business (looking into
    // something, fighting, hiding, searching). Resting is refused then.
    bool PlayerHunted(const World& world);
}
