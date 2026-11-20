#pragma once

#include "data/EnemyData.h"
#include "data/RenderTuning.h"
#include "world/Components.h"
#include "world/Entity.h"

#include <raylib.h>

#include <optional>
#include <string_view>

namespace game
{
    class NavGrid;
    class World;
    class WorldQuery;

    std::string_view ToString(StalkerState state);

    // Makes the region's Stalker (the character given a Stalker component)
    // ready to go: its definition, and how long until it first turns up.
    void PrepareStalker(World& world, const StalkerDefinition& definition);

    // The Stalker, or InvalidEntity if the region has none.
    EntityID FindStalker(const World& world);

    // Whether the player could see someone standing at `feet` right now: the
    // place is within their view (viewAngle either side of where they face),
    // enough of a figure there would show through the fog (`fog`; none:
    // clear air), and nothing solid hides all of it. Erring towards "yes":
    // leaves and branches hide nothing.
    bool VisibleToPlayer(const World& world, const WorldQuery& query, const Lighting* fog, const StalkerDefinition& definition, Vector3 feet);

    // Somewhere for it to turn up and watch the player from: at its
    // watching distance, walkable, with a clear line to them and showing
    // through the fog, but where they cannot see it right now (outside
    // their view: it is there when they turn). std::nullopt if nowhere will do.
    std::optional<Vector3> FindWatchSpot(const World& world, const NavGrid& grid, const WorldQuery& query, const Lighting* fog,
                                         const StalkerDefinition& definition, std::uint32_t& random);

    // One simulation step of the Stalker (call after UpdatePerception and
    // before UpdateNavAgents). It always knows where the player is, and it
    // moves from place to place unseen: only ever while the player cannot
    // see where it is nor where it is going (VisibleToPlayer). What the
    // player does see is real: it stands, walks and runs like anyone.
    //  - Dormant: away, far off, for minutes at a time.
    //  - Then it turns up at a watch spot and stands there facing the
    //    player (observing). If they move on without having seen it, it
    //    turns up somewhere new (repositioning: a short while away first).
    //  - Looked at for stareTime, or come nearer than tooClose, it leaves
    //    (concealing): on foot to whatever will hide it, or straight off
    //    into the fog; the moment it is out of their sight it is gone. Hit,
    //    it runs (retreating), and stays away a long time.
    //  - After a few such sightings, or visitTime, the visit is over and it
    //    is away again.
    // `fog` is the region's (none: clear air). Not `active` (the player is
    // being left alone), it stays away.
    void UpdateStalker(World& world, const NavGrid& grid, const WorldQuery& query, float deltaSeconds, const Lighting* fog = nullptr,
                       bool active = true);
}
