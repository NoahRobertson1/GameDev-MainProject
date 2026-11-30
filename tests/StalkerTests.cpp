#include "TestFramework.h"
#include "SampleRegion.h"

#include "ai/EnemyLoader.h"
#include "ai/Perception.h"
#include "ai/Stalker.h"
#include "health/BodyHealth.h"
#include "health/HealthLoader.h"
#include "navigation/NavAgent.h"
#include "navigation/NavGrid.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace game
{
    namespace
    {
        constexpr float Step = 1.0f / 60.0f;
        constexpr float Pi = 3.14159265f;

        // The game's own data/enemies.json, with shorter waits and a nearer "away" so the tests stay small.
        StalkerDefinition Definition()
        {
            static const StalkerDefinition loaded = [] {
                LoadMessages messages;
                const auto enemies = LoadEnemyDefinitions(testdata::SampleRegion().dataRoot, "enemies.json", messages);
                return enemies ? enemies->stalker : StalkerDefinition{};
            }();
            StalkerDefinition definition = loaded;
            definition.firstAppearance = 2.0f;
            definition.repositionPause = 4.0f;
            definition.absenceMin = 30.0f;
            definition.absenceMax = 60.0f;
            definition.awayDistance = 90.0f;
            return definition;
        }

        const HealthDefinitions& HealthData()
        {
            static const HealthDefinitions health = [] {
                LoadMessages messages;
                const auto loaded = LoadHealthDefinitions(testdata::SampleRegion().dataRoot, "health.json", messages);
                return loaded ? *loaded : HealthDefinitions{};
            }();
            return health;
        }

        float Flat(Vector3 a, Vector3 b)
        {
            return Vector2Distance({ a.x, a.z }, { b.x, b.z });
        }

        // Level ground (with whatever is added before Build) with the player at the middle, facing -Z, and the Stalker far off.
        struct Arena
        {
            World world;
            CollisionWorld collision;
            NavGrid grid;
            EntityID player = InvalidEntity;
            EntityID stalker = InvalidEntity;
            bool active = true;
            int movedInSight = 0;   // Times it went from one place to another where the player could see it go or arrive
            float nearest = 1.0e9f; // The nearest it has come to the player

            Arena()
            {
                player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
                world.BodyHealths().Set(player, MakeBodyHealth(HealthData()));
                stalker = world.CreateEntity();
                world.Transforms().Set(stalker, Transform{ { 100.0f, 0.0f, 100.0f } });
                world.Characters().Set(stalker, CharacterBody{});
                world.NavAgents().Set(stalker, NavAgent{});
                world.BodyHealths().Set(stalker, MakeBodyHealth(HealthData()));
                world.Stalkers().Set(stalker, Stalker{});
                PrepareStalker(world, Definition());
            }

            void AddWall(Vector3 centre, Vector3 size)
            {
                const EntityID wall = world.CreateEntity();
                world.Transforms().Set(wall, Transform{ centre });
                world.Colliders().Set(wall, Collider{ ColliderShape::Box, size });
            }

            void Build()
            {
                collision.Rebuild(world);
                grid.Build(world, collision, { -140.0f, -140.0f }, { 140.0f, 140.0f }, NavigationSettings{});
            }

            Stalker& It() { return *world.Stalkers().Get(stalker); }
            Vector3 At(EntityID entity) const { return world.Transforms().Get(entity)->position; }
            float Apart() const { return Flat(At(player), At(stalker)); }
            bool Seen() const { return VisibleToPlayer(world, collision, nullptr, world.Stalkers().Get(stalker)->definition, At(stalker)); }

            // The Stalker standing somewhere, watching (as if it had just turned up there).
            void Watching(Vector3 from)
            {
                world.Transforms().Get(stalker)->position = from;
                It().state = StalkerState::Observing;
                It().stateTime = 0.0f;
            }

            void LookAt(Vector3 point)
            {
                const Vector3 from = At(player);
                world.Players().Get(player)->yaw = std::atan2(-(point.x - from.x), -(point.z - from.z));
            }

            void LookAwayFrom(Vector3 point)
            {
                const Vector3 from = At(player);
                world.Players().Get(player)->yaw = std::atan2(point.x - from.x, point.z - from.z);
            }

            void MovePlayer(Vector3 velocity)
            {
                Transform& transform = *world.Transforms().Get(player);
                transform.position = Vector3Add(transform.position, Vector3Scale(velocity, Step));
                world.Players().Get(player)->velocity = velocity;
            }

            // Runs for up to `seconds`, until `done`; `each` is called before every step. Returns the time taken.
            template <typename Done, typename Each>
            float Run(float seconds, Done done, Each each)
            {
                const NavigationSettings settings;
                float time = 0.0f;
                while (time < seconds && !done())
                {
                    each();
                    const Vector3 before = At(stalker);
                    const bool seenBefore = Seen();
                    world.Update(Step);
                    UpdateStalker(world, grid, collision, Step, nullptr, active);
                    UpdateNavAgents(world, grid, collision, settings, Step);
                    if (Flat(before, At(stalker)) > 1.0f && (seenBefore || Seen()))
                    {
                        ++movedInSight; // No one covers a metre in a sixtieth of a second
                    }
                    nearest = std::min(nearest, Apart());
                    time += Step;
                }
                return time;
            }

            template <typename Done>
            float Run(float seconds, Done done)
            {
                return Run(seconds, done, [] {});
            }

            bool Is(StalkerState state) { return It().state == state; }
        };
    }

    TEST_CASE(WhatThePlayerCanSeeIsWhatIsInViewAndNotHidden)
    {
        Arena arena;
        arena.AddWall({ 20.0f, 1.5f, -30.0f }, { 6.0f, 3.0f, 0.5f });
        arena.Build();
        const StalkerDefinition definition = Definition();
        const auto visible = [&](Vector3 feet) { return VisibleToPlayer(arena.world, arena.collision, nullptr, definition, feet); };
        CHECK(visible({ 0.0f, 0.0f, -45.0f }));     // Dead ahead
        CHECK(visible({ -30.0f, 0.0f, -30.0f }));   // Off to one side, still in view
        CHECK(!visible({ 0.0f, 0.0f, 45.0f }));     // Behind them
        CHECK(!visible({ 45.0f, 0.0f, 10.0f }));    // Beside and a little behind
        CHECK(!visible({ 26.0f, 0.0f, -40.0f }));   // Behind the wall
        CHECK(visible({ 36.0f, 0.0f, -40.0f }));    // Past its end
        // In thick fog a figure that far off does not show.
        Lighting fog;
        fog.fogDensity = 0.1f;
        CHECK(!VisibleToPlayer(arena.world, arena.collision, &fog, definition, { 0.0f, 0.0f, -80.0f }));
        CHECK(VisibleToPlayer(arena.world, arena.collision, &fog, definition, { 0.0f, 0.0f, -8.0f }));
    }

    TEST_CASE(TheStalkerTurnsUpUnseenAndWatches)
    {
        Arena arena;
        arena.Build();
        const StalkerDefinition definition = Definition();
        const float took = arena.Run(20.0f, [&] { return arena.Is(StalkerState::Observing); });
        CHECK(arena.Is(StalkerState::Observing));
        CHECK(took >= definition.firstAppearance - 0.1f);
        CHECK(arena.movedInSight == 0 && !arena.Seen()); // Outside their view: there when they turn
        CHECK(arena.Apart() >= definition.watchDistanceMin - 1.0f && arena.Apart() <= definition.watchDistanceMax + 1.0f);
        arena.Run(1.0f, [] { return false; });
        const Vector3 towards = Vector3Normalize(Vector3Subtract(arena.At(arena.player), arena.At(arena.stalker)));
        CHECK(Vector3DotProduct(FacingOf(arena.world, arena.stalker), { towards.x, 0.0f, towards.z }) > 0.98f); // Facing them
        CHECK(arena.It().memory.knows && Flat(arena.It().memory.lastKnownPosition, arena.At(arena.player)) < 0.01f);
        // Unnoticed, it stays where it is.
        const Vector3 stood = arena.At(arena.stalker);
        arena.Run(20.0f, [] { return false; });
        CHECK(arena.Is(StalkerState::Observing) && Flat(stood, arena.At(arena.stalker)) < 0.1f);

        // Left alone (the player dead, or peaceful), it never comes at all.
        Arena quiet;
        quiet.Build();
        quiet.active = false;
        quiet.Run(30.0f, [] { return false; });
        CHECK(quiet.Is(StalkerState::Dormant) && quiet.Apart() > 100.0f);
    }

    TEST_CASE(LookedAtTheStalkerLeavesOnFootAndIsGoneOnceOutOfSight)
    {
        // Open ground: nothing to step behind, so it makes off away from them.
        Arena arena;
        arena.Build();
        const StalkerDefinition definition = Definition();
        arena.Run(20.0f, [&] { return arena.Is(StalkerState::Observing); });
        CHECK(arena.Is(StalkerState::Observing));

        // The player turns and looks at it: it lets them look, then goes.
        const Vector3 stood = arena.At(arena.stalker);
        arena.LookAt(stood);
        CHECK(arena.Seen());
        const float stared = arena.Run(10.0f, [&] { return arena.Is(StalkerState::Concealing); });
        CHECK(arena.Is(StalkerState::Concealing) && std::fabs(stared - definition.stareTime) < 0.3f);
        // Watched, it is still there, going away on its own two feet.
        arena.Run(6.0f, [] { return false; });
        CHECK(arena.Is(StalkerState::Concealing) && arena.Seen() && arena.movedInSight == 0);
        CHECK(arena.Apart() > Flat(stood, arena.At(arena.player)) + 8.0f && arena.Apart() < 100.0f);

        // They look away: gone, to turn up somewhere else a little later.
        arena.LookAwayFrom(arena.At(arena.stalker));
        arena.Run(1.5f, [&] { return arena.Is(StalkerState::Repositioning); });
        CHECK(arena.Is(StalkerState::Repositioning) && arena.It().departures == 1);
        CHECK(arena.Apart() >= definition.awayDistance - 1.0f && !arena.Seen());
        arena.Run(12.0f, [&] { return arena.Is(StalkerState::Observing); });
        CHECK(arena.Is(StalkerState::Observing) && !arena.Seen());
        CHECK(arena.Apart() <= definition.watchDistanceMax + 1.0f);

        // Seen a second time, the visit is over: away for a good while.
        arena.LookAt(arena.At(arena.stalker));
        arena.Run(10.0f, [&] { return arena.Is(StalkerState::Concealing); });
        arena.Run(2.0f, [] { return false; });
        arena.LookAwayFrom(arena.At(arena.stalker));
        arena.Run(1.5f, [&] { return arena.Is(StalkerState::Dormant); });
        CHECK(arena.Is(StalkerState::Dormant) && arena.It().pause >= definition.absenceMin - 1.0f);
        arena.Run(definition.absenceMin - 5.0f, [] { return false; });
        CHECK(arena.Is(StalkerState::Dormant) && arena.Apart() >= definition.awayDistance * 0.7f);
        CHECK(arena.movedInSight == 0);
        CHECK(arena.nearest >= definition.tooClose);
    }

    TEST_CASE(TheStalkerStepsBehindWhatHidesItAndIsGone)
    {
        // Watching from 45 m ahead, a wall a few steps from it: the player never looks away.
        Arena arena;
        arena.AddWall({ 8.0f, 1.5f, -49.0f }, { 5.0f, 3.0f, 0.5f });
        arena.Build();
        arena.Watching({ 0.0f, 0.0f, -45.0f });
        arena.Run(0.5f, [] { return false; });
        CHECK(arena.Is(StalkerState::Observing) && arena.Seen());
        arena.Run(10.0f, [&] { return arena.Is(StalkerState::Concealing); });
        CHECK(arena.Is(StalkerState::Concealing));
        bool hidBehindIt = false;
        arena.Run(25.0f, [&] { return arena.Is(StalkerState::Repositioning); }, [&] {
            const Vector3 at = arena.At(arena.stalker);
            hidBehindIt = hidBehindIt || (at.z < -49.3f && std::fabs(at.x - 8.0f) < 2.6f && !arena.Seen());
        });
        CHECK(arena.Is(StalkerState::Repositioning));
        CHECK(hidBehindIt);
        CHECK(arena.movedInSight == 0);
    }

    TEST_CASE(TheStalkerKeepsUpWithAPlayerWhoHasNotSeenIt)
    {
        // Watching from behind them as they walk away: left out of range, it turns up again further on.
        Arena arena;
        arena.Build();
        const StalkerDefinition definition = Definition();
        arena.Watching({ 0.0f, 0.0f, 45.0f });
        bool moved = false;
        arena.Run(45.0f, [] { return false; }, [&] {
            arena.MovePlayer({ 0.0f, 0.0f, -2.0f });
            moved = moved || arena.Is(StalkerState::Repositioning);
        });
        CHECK(moved);
        CHECK(arena.At(arena.player).z < -85.0f);
        arena.Run(15.0f, [&] { return arena.Is(StalkerState::Observing); }, [&] { arena.MovePlayer({ 0.0f, 0.0f, 0.0f }); });
        CHECK(arena.Is(StalkerState::Observing));
        CHECK(arena.Apart() <= definition.observeMax && !arena.Seen());
        CHECK(arena.It().departures == 0); // Not seen: the visit goes on
        CHECK(arena.movedInSight == 0);

        // Backed into without being looked at, it is not there to be bumped into.
        arena.Watching(Vector3Add(arena.At(arena.player), { 0.0f, 0.0f, 45.0f }));
        arena.nearest = 1.0e9f;
        arena.Run(15.0f, [] { return false; }, [&] { arena.MovePlayer({ 0.0f, 0.0f, 2.0f }); });
        CHECK(arena.nearest >= definition.tooClose - 1.0f);
        CHECK(arena.movedInSight == 0);
    }

    TEST_CASE(TheStalkerRunsWhenHitAndStaysAwayLong)
    {
        Arena arena;
        arena.Build();
        const StalkerDefinition definition = Definition();
        arena.Watching({ 0.0f, 0.0f, -45.0f });
        arena.Run(0.5f, [] { return false; });
        BodyHealth& health = *arena.world.BodyHealths().Get(arena.stalker);
        ++health.hits;
        health.lastAttacker = arena.player;
        arena.Run(1.0f, [&] { return arena.Is(StalkerState::Retreating); });
        CHECK(arena.Is(StalkerState::Retreating));
        arena.Run(4.0f, [] { return false; });
        CHECK(arena.Is(StalkerState::Retreating) && arena.world.NavAgents().Get(arena.stalker)->running);
        CHECK(arena.Apart() > 55.0f && arena.movedInSight == 0);
        arena.LookAwayFrom(arena.At(arena.stalker));
        arena.Run(1.5f, [&] { return arena.Is(StalkerState::Dormant); });
        CHECK(arena.Is(StalkerState::Dormant) && arena.It().pause > definition.absenceMax * 1.9f);
    }

    TEST_CASE(AnAmbushNeedsHistoryAndCoverOrADistractedPlayer)
    {
        // Open ground, the player standing: only right behind them, and that is not enough by itself.
        Arena open;
        open.Build();
        const StalkerDefinition definition = Definition();
        std::uint32_t random = 12345u;
        const auto weigh = [&](Arena& arena) { return EvaluateAmbush(arena.world, arena.grid, arena.collision, nullptr, arena.It(), random); };
        CHECK(!weigh(open)); // Never yet seen: not yet
        open.It().sightings = definition.ambushAfterSightings;
        const std::optional<AmbushPlan> behind = weigh(open);
        CHECK(behind && !behind->hidden && behind->score < definition.ambushThreshold);
        if (behind)
        {
            CHECK(behind->spot.z > 2.0f); // Behind them (they face -Z)
            CHECK(Flat(behind->spot, { 0.0f, 0.0f, 0.0f }) >= definition.ambushDistanceMin - 1.0f);
            CHECK(Flat(behind->spot, { 0.0f, 0.0f, 0.0f }) <= definition.ambushDistanceMax + 1.0f);
            CHECK(!VisibleToPlayer(open.world, open.collision, nullptr, definition, behind->spot));
        }
        // Busy shooting, or running: now it is.
        open.world.RecordEvent(WorldEventType::Gunshot, { 0.0f, 1.5f, 0.0f }, open.player, InvalidEntity, 700.0f);
        const std::optional<AmbushPlan> busy = weigh(open);
        CHECK(busy && busy->score >= definition.ambushThreshold);
        open.world.WorldEvents().clear();
        open.world.Players().Get(open.player)->velocity = { 0.0f, 0.0f, -4.5f };
        const std::optional<AmbushPlan> running = weigh(open);
        CHECK(running && !running->hidden && running->score >= definition.ambushThreshold && running->spot.z > 2.0f);
        // Too soon after the last attack; or with a scavenger about.
        open.It().memory.timeSinceLastAttack = definition.attackCooldown * 0.5f;
        CHECK(!weigh(open));
        open.It().memory.timeSinceLastAttack = 1.0e6f;
        const EntityID scavenger = open.world.CreateEntity();
        open.world.Transforms().Set(scavenger, Transform{ { 20.0f, 0.0f, 10.0f } });
        open.world.Brains().Set(scavenger, Brain{});
        CHECK(!weigh(open));

        // A wall ahead of them: behind it is hidden even as they look that way, and that is enough.
        Arena walled;
        walled.AddWall({ 0.0f, 1.5f, -12.0f }, { 8.0f, 3.0f, 0.5f });
        walled.Build();
        walled.It().sightings = definition.ambushAfterSightings;
        const std::optional<AmbushPlan> hidden = weigh(walled);
        CHECK(hidden && hidden->hidden && hidden->score >= definition.ambushThreshold);
        if (hidden)
        {
            CHECK(hidden->spot.z < -12.3f && std::fabs(hidden->spot.x) < 5.0f);
        }
    }

    TEST_CASE(TheStalkerAmbushesFromHidingStabsAndBreaksOff)
    {
        Arena arena;
        arena.AddWall({ 0.0f, 1.5f, -12.0f }, { 8.0f, 3.0f, 0.5f });
        arena.Build();
        const StalkerDefinition definition = Definition();
        arena.It().sightings = definition.ambushAfterSightings;
        const float whole = TotalHealth(*arena.world.BodyHealths().Get(arena.player));
        arena.Run(10.0f, [&] { return arena.Is(StalkerState::PreparingAmbush); });
        CHECK(arena.Is(StalkerState::PreparingAmbush) && arena.It().lyingInWait && !arena.Seen());
        CHECK(arena.Apart() <= definition.ambushDistanceMax + 4.0f);
        const float waited = arena.Run(10.0f, [&] { return arena.Is(StalkerState::Attacking); });
        CHECK(arena.Is(StalkerState::Attacking) && waited >= definition.ambushWait - 0.1f);
        // Round the wall and at them: two stabs, then it breaks off.
        arena.Run(20.0f, [&] { return arena.Is(StalkerState::Retreating); });
        CHECK(arena.Is(StalkerState::Retreating) && arena.It().strikes == definition.strikes);
        const BodyHealth& hurt = *arena.world.BodyHealths().Get(arena.player);
        CHECK(TotalHealth(hurt) < whole - definition.strikeDamage * 1.5f && !hurt.dead);
        CHECK(hurt.lastAttacker == arena.stalker && hurt.hits == 2);
        CHECK(arena.nearest <= definition.strikeRange + 0.1f);
        // It runs; out of sight, it is gone for a long while, and will not ambush again soon.
        arena.Run(3.0f, [] { return false; });
        arena.LookAwayFrom(arena.At(arena.stalker));
        arena.Run(3.0f, [&] { return arena.Is(StalkerState::Dormant); });
        CHECK(arena.Is(StalkerState::Dormant) && arena.It().pause >= definition.absenceMin - 1.0f);
        CHECK(arena.It().sightings == 0 && arena.It().memory.timeSinceLastAttack < 60.0f);
        CHECK(arena.movedInSight == 0);
        arena.It().sightings = definition.ambushAfterSightings;
        arena.It().pause = 0.5f;
        arena.Run(10.0f, [&] { return !arena.Is(StalkerState::Dormant); });
        CHECK(arena.Is(StalkerState::Observing)); // Only watching, this time
    }

    TEST_CASE(TheStalkerWaitsForAWalkerToComePastAndBreaksOffWhenShot)
    {
        // The player walking north; a wall beside the way ahead.
        Arena arena;
        arena.AddWall({ 4.0f, 1.5f, -9.0f }, { 4.0f, 3.0f, 0.5f });
        arena.Build();
        const StalkerDefinition definition = Definition();
        arena.It().sightings = definition.ambushAfterSightings;
        arena.It().pause = 0.0f;
        const auto walk = [&] { arena.MovePlayer({ 0.0f, 0.0f, -1.2f }); };
        arena.Run(3.0f, [&] { return arena.Is(StalkerState::PreparingAmbush); }, walk);
        CHECK(arena.Is(StalkerState::PreparingAmbush) && arena.It().lyingInWait);
        const float began = arena.Apart();
        arena.Run(20.0f, [&] { return arena.Is(StalkerState::Attacking); }, walk);
        CHECK(arena.Is(StalkerState::Attacking));
        CHECK(arena.Apart() < began - 1.0f); // It let them come on
        CHECK(arena.Apart() <= definition.lungeDistance + 0.5f || arena.Seen());
        // Shot as it comes: it breaks off without having touched them.
        BodyHealth& health = *arena.world.BodyHealths().Get(arena.stalker);
        ++health.hits;
        health.lastAttacker = arena.player;
        arena.Run(0.2f, [] { return false; }, walk);
        CHECK(arena.Is(StalkerState::Retreating) && arena.It().strikes == 0);
        arena.Run(4.0f, [] { return false; });
        CHECK(arena.world.BodyHealths().Get(arena.player)->hits == 0);
        CHECK(arena.movedInSight == 0);
    }

    TEST_CASE(ShotsAndKillsDrawTheStalkerAndAFightKeepsItAway)
    {
        Arena arena;
        arena.Build();
        const StalkerDefinition definition = Definition();
        const EntityID scavenger = arena.world.CreateEntity();
        arena.world.Transforms().Set(scavenger, Transform{ { 60.0f, 0.0f, 60.0f } });
        arena.world.Brains().Set(scavenger, Brain{});
        arena.It().pause = 200.0f;
        arena.Run(1.0f, [] { return false; });
        // (The Director records things at the start of a step, the clock having moved on.)
        const auto record = [&](WorldEventType type, Vector3 where, EntityID source, EntityID subject = InvalidEntity) {
            arena.world.Update(Step);
            arena.world.RecordEvent(type, where, source, subject, 700.0f);
        };
        // A shot of the player's: sooner by that much. Someone else's: no sooner.
        record(WorldEventType::Gunshot, { 0.0f, 1.5f, 0.0f }, arena.player);
        record(WorldEventType::Gunshot, { 60.0f, 1.5f, 60.0f }, scavenger);
        arena.Run(0.1f, [] { return false; });
        CHECK(std::fabs(arena.It().pause - (199.0f - definition.shotDraws)) < 0.5f);
        // A kill, and more shots: sooner still, but never at once.
        record(WorldEventType::EnemyKilled, { 30.0f, 0.0f, 0.0f }, arena.player, scavenger);
        arena.Run(0.1f, [] { return false; });
        CHECK(std::fabs(arena.It().pause - (199.0f - definition.shotDraws - definition.killDraws)) < 0.5f);
        for (int shot = 0; shot < 10; ++shot)
        {
            record(WorldEventType::Gunshot, { 0.0f, 1.5f, 0.0f }, arena.player);
        }
        arena.Run(0.1f, [] { return false; });
        CHECK(std::fabs(arena.It().pause - definition.arriveAfter) < 0.5f);
        // While the scavenger keeps firing it does not come; once it has been quiet a while, it does.
        CHECK(FightGoingOn(arena.world, definition.fightQuiet));
        float sinceShot = 0.0f;
        arena.Run(definition.arriveAfter + 15.0f, [] { return false; }, [&] {
            sinceShot += Step;
            if (sinceShot > 5.0f)
            {
                sinceShot = 0.0f;
                record(WorldEventType::Gunshot, { 60.0f, 1.5f, 60.0f }, scavenger);
            }
        });
        CHECK(arena.Is(StalkerState::Dormant));
        arena.Run(definition.fightQuiet + definition.arriveAfter + 12.0f, [&] { return !arena.Is(StalkerState::Dormant); });
        CHECK(!FightGoingOn(arena.world, definition.fightQuiet));
        CHECK(arena.Is(StalkerState::Observing));
        // One that has them in sight counts as a fight too.
        arena.world.Director().lastSaw.emplace_back(scavenger, arena.world.GetSimulationTime());
        CHECK(FightGoingOn(arena.world, definition.fightQuiet));
    }

    TEST_CASE(TheStalkerComesNearerEachTimeSnapsATwigAndHushesTheBirds)
    {
        Arena arena;
        arena.Build();
        StalkerDefinition definition = Definition();
        definition.snapChance = 1.0f;
        arena.It().definition = definition;
        CHECK(HushForStalker(arena.world).amount == 0.0f);
        arena.Run(10.0f, [&] { return arena.Is(StalkerState::Observing); });
        CHECK(arena.Is(StalkerState::Observing));
        CHECK(arena.Apart() >= definition.watchDistanceMin - 2.5f);
        // A twig snapped where it stands; and the forest goes quiet while it is about.
        const std::vector<SoundCue> cues = arena.world.TakeSoundCues();
        const auto snap = std::find_if(cues.begin(), cues.end(), [](const SoundCue& cue) { return cue.sound == SoundIdFromName("twig_snap"); });
        CHECK(snap != cues.end());
        if (snap != cues.end())
        {
            CHECK(Flat(snap->position, arena.At(arena.stalker)) < 0.5f);
        }
        CHECK(HushForStalker(arena.world).amount == definition.hush);
        CHECK(HushForStalker(arena.world).fade == definition.hushFade);

        // Seen twice before: that much nearer, though never near enough to leave at once.
        std::uint32_t random = 99u;
        for (int tries = 0; tries < 8; ++tries)
        {
            const std::optional<Vector3> usual = FindWatchSpot(arena.world, arena.grid, arena.collision, nullptr, definition, random);
            const std::optional<Vector3> bolder =
                FindWatchSpot(arena.world, arena.grid, arena.collision, nullptr, definition, random, 2.0f * definition.bolderBy);
            const std::optional<Vector3> boldest = FindWatchSpot(arena.world, arena.grid, arena.collision, nullptr, definition, random, 500.0f);
            CHECK(usual && bolder && boldest);
            if (usual && bolder && boldest)
            {
                const Vector3 player{ 0.0f, 0.0f, 0.0f };
                CHECK(Flat(*usual, player) >= definition.watchDistanceMin - 2.5f);
                CHECK(Flat(*bolder, player) >= definition.watchDistanceMin - 2.0f * definition.bolderBy - 2.5f);
                CHECK(Flat(*bolder, player) <= definition.watchDistanceMax - 2.0f * definition.bolderBy + 2.5f);
                CHECK(Flat(*boldest, player) > definition.tooClose);
            }
        }

        // Never a snap when there is no chance of one.
        Arena silent;
        silent.Build();
        definition.snapChance = 0.0f;
        silent.It().definition = definition;
        silent.Run(10.0f, [&] { return silent.Is(StalkerState::Observing); });
        const std::vector<SoundCue> none = silent.world.TakeSoundCues();
        CHECK(silent.Is(StalkerState::Observing));
        CHECK(std::none_of(none.begin(), none.end(), [](const SoundCue& cue) { return cue.sound == SoundIdFromName("twig_snap"); }));
    }

    TEST_CASE(TheStalkersSectionIsReadAndChecked)
    {
        LoadMessages messages;
        const auto loaded = LoadEnemyDefinitions(testdata::SampleRegion().dataRoot, "enemies.json", messages);
        CHECK(loaded.has_value());
        if (loaded)
        {
            CHECK(loaded->stalker.tooClose == 25.0f && loaded->stalker.visitSightings == 2);
            CHECK(std::fabs(loaded->stalker.viewAngle - 70.0f * Pi / 180.0f) < 1e-3f); // Degrees in the file
            CHECK(loaded->stalker.perception.viewAngle == loaded->perception.viewAngle); // Not given: the scavengers'
        }
        LoadMessages close;
        CHECK(!ParseEnemyDefinitions(R"({ "perception": {}, "behaviour": {}, "stalker": { "tooClose": 50 } })", "enemies.json", close));
        LoadMessages none;
        CHECK(!ParseEnemyDefinitions(R"({ "perception": {}, "behaviour": {}, "stalker": { "visitSightings": 0 } })", "enemies.json", none));
        LoadMessages reach;
        CHECK(!ParseEnemyDefinitions(R"({ "perception": {}, "behaviour": {}, "stalker": { "strikeRange": 8 } })", "enemies.json", reach));
        CHECK(loaded && loaded->stalker.strikes == 2 && loaded->stalker.knifeWounds.heavyBleeding == 0.35f);
        LoadMessages chance;
        CHECK(!ParseEnemyDefinitions(R"({ "perception": {}, "behaviour": {}, "stalker": { "snapChance": 1.5 } })", "enemies.json", chance));
        CHECK(loaded && loaded->stalker.shotDraws == 30.0f && loaded->stalker.hush == 0.6f);
        LoadMessages backwards;
        CHECK(!ParseEnemyDefinitions(R"({ "perception": {}, "behaviour": {}, "stalker": { "absenceMin": 90, "absenceMax": 30 } })",
                                     "enemies.json", backwards));
        CHECK(testdata::SampleRegion().region.hasStalker && !testdata::SampleRegion().region.stalkerModel.empty());
    }
}
