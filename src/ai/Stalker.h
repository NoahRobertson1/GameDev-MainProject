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

    // Development: the Stalker comes at the player now, from where it stands.
    void StalkerAttacksNow(World& world);
    // Development: the Stalker, if it is away, turns up now (to watch, or to lie in wait if things favour
    // that), held back or not and wherever the player is. False if it is already about (or there is none).
    bool StalkerComesNow(World& world);

    // Gives the Stalker its knife: the weapon's model in its right hand, held
    // as the weapon's own grip has it (after PrepareStalker).
    void ArmStalker(World& world, const FirearmDefinition& knife);

    // Whether the player could see someone standing at `feet` right now: the
    // place is within their view (viewAngle either side of where they face),
    // enough of a figure there would show through the fog (`fog`; none:
    // clear air), and nothing solid hides all of it. Erring towards "yes":
    // leaves and branches hide nothing.
    bool VisibleToPlayer(const World& world, const WorldQuery& query, const Lighting* fog, const StalkerDefinition& definition, Vector3 feet);

    // Somewhere for it to turn up and watch the player from: at its
    // watching distance, walkable, with a clear line to them and showing
    // through the fog, but where they cannot see it right now (outside
    // their view: it is there when they turn). `nearer`: metres closer than
    // its usual distance (never as near as tooClose). std::nullopt if
    // nowhere will do.
    std::optional<Vector3> FindWatchSpot(const World& world, const NavGrid& grid, const WorldQuery& query, const Lighting* fog,
                                         const StalkerDefinition& definition, std::uint32_t& random, float nearer = 0.0f);

    // Whether a fight is on: a scavenger has had the player in sight, or
    // fired, within the last `quiet` seconds (the Director's record).
    bool FightGoingOn(const World& world, float quiet);

    // How far the birdsong should sink right now (0: not at all), and how
    // many seconds it takes to: the Stalker's `hush` while it is about.
    struct StalkerHush
    {
        float amount = 0.0f;
        float fade = 6.0f;
    };
    StalkerHush HushForStalker(const World& world);

    // The region's places, each (x, z, radius): the Stalker turns up while
    // the player is on the way between them. At one, its time to turn up
    // does not run and it does not arrive (what it has begun, it goes on with).
    void SetStalkerSites(World& world, const std::vector<Vector3>& sites);

    // Holds the Stalker back (after PrepareStalker): it stays away, its time
    // to turn up not counting down, until WakeStalker. Whether it is held.
    void HoldStalker(World& world);
    void WakeStalker(World& world);
    bool StalkerHeld(const World& world);

    // What the player feels of it, for their own heartbeat: `stalked` while
    // it stands watching, goes (seen, or hit), or waits in ambush; `attacked`
    // while it comes at them. Nothing while it is away, even for a moment
    // between two places.
    struct StalkerPresence
    {
        bool stalked = false;
        bool attacked = false;
    };
    StalkerPresence PresenceOfStalker(const World& world);

    // An ambush it could set right now: where it would wait, whether
    // hidden there (behind something) or merely behind the player, and how
    // it scores (see StalkerDefinition: concealment and the player's
    // distraction; at ambushThreshold or more it goes ahead).
    struct AmbushPlan
    {
        Vector3 spot{ 0.0f, 0.0f, 0.0f };
        bool hidden = false;
        float score = 0.0f;
    };

    // Weighs an ambush: std::nullopt unless its history allows one (seen
    // often enough since its last attack, and long enough ago), no
    // scavenger is near the player, and there is somewhere close that they
    // cannot see and it can reach them from. The best such place, scored.
    std::optional<AmbushPlan> EvaluateAmbush(const World& world, const NavGrid& grid, const WorldQuery& query, const Lighting* fog,
                                             const Stalker& stalker, std::uint32_t& random);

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
    //  - Ambush: when it would turn up, and EvaluateAmbush scores well
    //    enough, it turns up close and unseen instead (preparing ambush),
    //    waits a moment (or for a walking player to come past), then runs at
    //    them and stabs (attacking); after a couple of stabs, or when it
    //    goes badly, it breaks off, runs, and is gone for a long while.
    //  - Rhythm: while it is away the player's shots and kills bring it
    //    sooner, a fight going on keeps it away until it is over, and an
    //    attack keeps it away longer; each sighting brings it nearer the
    //    next time. Turning up, a twig may snap where it stands
    //    ("twig_snap").
    // `fog` is the region's (none: clear air). Not `active` (the player is
    // being left alone), it stays away.
    void UpdateStalker(World& world, const NavGrid& grid, const WorldQuery& query, float deltaSeconds, const Lighting* fog = nullptr,
                       bool active = true);
}
