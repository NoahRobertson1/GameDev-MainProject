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
#include "world/RegionBuilder.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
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
            definition.strikeKills = false; // (Most tests are about what it does after a stab that leaves them standing.)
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

    TEST_CASE(ComeUponWhileAwayTheStalkerLeaves)
    {
        // The player walks into where it was keeping away, and sees it: it goes, on foot, and is gone once out of sight.
        Arena arena;
        arena.Build();
        arena.world.Transforms().Get(arena.stalker)->position = { 0.0f, 0.0f, -35.0f }; // In front of them, still "away"
        CHECK(arena.Is(StalkerState::Dormant) && arena.Seen());
        arena.Run(0.5f, [&] { return arena.Is(StalkerState::Concealing); });
        CHECK(arena.Is(StalkerState::Concealing));
        arena.Run(3.0f, [] { return false; });
        CHECK(arena.Apart() > 36.0f && arena.movedInSight == 0);
        arena.LookAwayFrom(arena.At(arena.stalker));
        arena.Run(2.0f, [&] { return arena.Apart() > 80.0f; });
        CHECK(arena.Apart() > 80.0f && arena.movedInSight == 0);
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

    TEST_CASE(AThicketHidesWithoutBeingSolid)
    {
        // A bush ahead of the eye: it stops no ray, but nothing behind it is seen through it.
        World world;
        const EntityID bush = world.CreateEntity();
        world.Transforms().Set(bush, Transform{ { 0.0f, 0.0f, -5.0f }, { 0.0f, 0.0f, 0.0f }, { 2.0f, 2.0f, 2.0f } });
        world.SightScreens().Set(bush, SightScreen{ 0.5f, 1.0f }); // Scaled with it: a metre round, two high
        CollisionWorld collision;
        collision.Rebuild(world);
        CHECK(collision.ScreenCount() == 1);
        const Vector3 eye{ 0.0f, 1.6f, 0.0f };
        CHECK(!collision.Raycast(eye, { 0.0f, 0.0f, -1.0f }, 20.0f)); // Bullets pass
        CHECK(collision.Screened(eye, { 0.0f, 0.7f, -9.0f }));       // Crouched behind it: hidden
        CHECK(collision.Screened({ 0.0f, 0.7f, -9.0f }, eye));       // ...from either end
        CHECK(!collision.Screened(eye, { 3.0f, 0.7f, -9.0f }));      // Beside it: seen
        CHECK(!collision.Screened(eye, { 0.0f, 1.6f, -3.0f }));      // In front of it
        CHECK(!collision.Screened(eye, { 0.0f, 6.0f, -9.0f }));      // Over the top of it
        CHECK(!collision.Screened(eye, { 0.0f, 0.7f, -5.3f }));      // Standing in it is not behind it
        CHECK(!collision.Screened({ 0.0f, 1.6f, -4.6f }, { 0.0f, 0.7f, -9.0f }));

        // The Stalker counts it as hiding: with bushes ahead of a standing player there is somewhere to lie in wait.
        Arena thicket;
        for (const float x : { -3.6f, -2.4f, -1.2f, 0.0f, 1.2f, 2.4f, 3.6f })
        {
            const EntityID shrub = thicket.world.CreateEntity();
            thicket.world.Transforms().Set(shrub, Transform{ { x, 0.0f, -11.0f } });
            thicket.world.SightScreens().Set(shrub, SightScreen{ 0.9f, 2.2f }); // Taller than someone standing: nothing shows over them
        }
        thicket.Build();
        const StalkerDefinition definition = Definition();
        thicket.It().sightings = definition.ambushAfterSightings;
        std::uint32_t random = 777u;
        const std::optional<AmbushPlan> plan = EvaluateAmbush(thicket.world, thicket.grid, thicket.collision, nullptr, thicket.It(), random);
        CHECK(plan && plan->hidden && plan->score >= definition.ambushThreshold);
        if (plan)
        {
            CHECK(plan->spot.z < -11.5f && std::fabs(plan->spot.x) < 5.0f);
        }
    }

    // The milestone's own test, in the real region: half an hour of a player walking a round through the woods, who
    // notices the Stalker a few seconds after it turns up and looks at it. It follows without attacking at once, is
    // lost and turns up again, and attacks only after it has been seen often enough, and never moves while it can be seen.
    TEST_CASE(HalfAnHourOfBeingStalkedInTheSampleRegion)
    {
        const auto& data = testdata::SampleRegion();
        CHECK(data.loaded);
        if (!data.loaded)
        {
            return;
        }
        World world;
        BuildRegion(world, data.region, data.catalogue, data.terrain, PracticeTargetDefinition{});
        // The woods to themselves: no scavengers (theirs is another test).
        std::vector<EntityID> scavengers;
        world.Brains().ForEach([&](EntityID entity, const Brain&) { scavengers.push_back(entity); });
        for (const EntityID entity : scavengers)
        {
            world.DestroyEntity(entity);
        }
        CollisionWorld collision;
        collision.SetGround([&](float x, float z) { return data.terrain.Height(x, z); });
        collision.Rebuild(world);
        NavGrid grid;
        grid.Build(world, collision, data.region.playableMin, data.region.playableMax, NavigationSettings{});
        const EntityID player = world.FindPlayer();
        world.BodyHealths().Set(player, MakeBodyHealth(HealthData()));
        EntityID stalker = InvalidEntity;
        world.Stalkers().ForEach([&](EntityID entity, const Stalker&) { stalker = entity; });
        CHECK(stalker != InvalidEntity);
        if (stalker == InvalidEntity)
        {
            return;
        }
        world.BodyHealths().Set(stalker, MakeBodyHealth(HealthData()));
        LoadMessages messages;
        const auto enemies = LoadEnemyDefinitions(data.dataRoot, "enemies.json", messages);
        CHECK(enemies.has_value());
        if (!enemies)
        {
            return;
        }
        const StalkerDefinition definition = enemies->stalker; // As the game has it: nothing shortened
        PrepareStalker(world, definition);

        // The player's round: from the spawn through the old wood and back by the road.
        const std::vector<Vector2> round{ { -27.0f, 112.0f }, { -108.0f, 36.0f }, { -153.0f, -54.0f }, { -99.0f, -126.0f }, { -18.0f, -72.0f }, { 0.0f, 36.0f } };
        std::size_t leg = 1;
        const NavigationSettings settings;
        const auto at = [&](EntityID entity) { return world.Transforms().Get(entity)->position; };
        const auto seen = [&] { return VisibleToPlayer(world, collision, &data.region.lighting, definition, at(stalker)); };

        constexpr float Minutes = 30.0f;
        int visits = 0;        // Times it turned up to watch
        int left = 0;          // Times it was seen and went
        int ambushes = 0;
        int stabs = 0;
        int movedInSight = 0;
        int sightingsAtFirstAmbush = -1;
        float firstVisit = -1.0f;
        float firstAmbush = -1.0f;
        float nearestWatching = 1.0e9f;
        float watchedFor = 0.0f;   // Seconds it has stood there this time
        float healing = 0.0f;
        StalkerState before = StalkerState::Dormant;
        for (float time = 0.0f; time < Minutes * 60.0f; time += Step)
        {
            // Walking the round, at a walk, looking where they go...
            Transform& me = *world.Transforms().Get(player);
            PlayerController& controller = *world.Players().Get(player);
            const Vector2 goal = round[leg];
            Vector2 way{ goal.x - me.position.x, goal.y - me.position.z };
            const float togo = std::sqrt(way.x * way.x + way.y * way.y);
            if (togo < 2.0f)
            {
                leg = (leg + 1) % round.size();
            }
            way = togo > 0.01f ? Vector2{ way.x / togo, way.y / togo } : Vector2{ 0.0f, 0.0f };
            const Stalker& it = *world.Stalkers().Get(stalker);
            const bool watching = it.state == StalkerState::Observing;
            watchedFor = watching ? watchedFor + Step : 0.0f;
            // ...until, a few seconds after it has turned up, they feel it there: stop, and turn to look at it.
            const bool looking = (watching && watchedFor > 6.0f) || it.state == StalkerState::Concealing;
            if (looking)
            {
                const Vector3 there = at(stalker);
                controller.yaw = std::atan2(-(there.x - me.position.x), -(there.z - me.position.z));
                controller.velocity = { 0.0f, 0.0f, 0.0f };
            }
            else
            {
                const float pace = 1.4f;
                me.position.x += way.x * pace * Step;
                me.position.z += way.y * pace * Step;
                me.position.y = data.terrain.Height(me.position.x, me.position.z);
                controller.yaw = std::atan2(-way.x, -way.y);
                controller.velocity = { way.x * pace, 0.0f, way.y * pace };
            }
            // (They patch themselves up between times: this is about what it does, not whether they live.)
            healing += Step;
            if (healing > 30.0f)
            {
                healing = 0.0f;
                world.BodyHealths().Set(player, MakeBodyHealth(HealthData()));
            }

            const Vector3 was = at(stalker);
            const bool seenBefore = seen();
            const int strikesBefore = it.strikes;
            world.Update(Step);
            UpdateStalker(world, grid, collision, Step, &data.region.lighting, true);
            UpdateNavAgents(world, grid, collision, settings, Step);
            const Stalker& now = *world.Stalkers().Get(stalker);
            if (Flat(was, at(stalker)) > 1.0f && (seenBefore || seen()))
            {
                ++movedInSight;
            }
            stabs += now.strikes > strikesBefore ? 1 : 0;
            if (now.state != before)
            {
                if (now.state == StalkerState::Observing && (before == StalkerState::Dormant || before == StalkerState::Repositioning))
                {
                    ++visits;
                    firstVisit = firstVisit < 0.0f ? time : firstVisit;
                }
                left += now.state == StalkerState::Concealing ? 1 : 0;
                if (now.state == StalkerState::PreparingAmbush)
                {
                    ++ambushes;
                    if (firstAmbush < 0.0f)
                    {
                        firstAmbush = time;
                        sightingsAtFirstAmbush = left;
                    }
                }
                before = now.state;
            }
            if (now.state == StalkerState::Observing)
            {
                nearestWatching = std::min(nearestWatching, Flat(at(stalker), at(player)));
            }
        }
        std::printf("stalked for %.0f min: turned up %d times (first after %.0f s), seen and left %d, ambushes %d (first after %.0f s, "
                    "seen %d times by then), stabs %d, nearest it watched from %.0f m, moved in sight %d\n",
                    Minutes, visits, firstVisit, left, ambushes, firstAmbush, sightingsAtFirstAmbush, stabs, nearestWatching, movedInSight);
        CHECK(movedInSight == 0);                                    // What is seen of it is real
        CHECK(visits >= 6 && left >= 4);                             // It follows, is lost, and turns up again
        CHECK(firstVisit >= definition.firstAppearance - 1.0f);      // ...in its own time
        CHECK(nearestWatching > definition.tooClose);                // ...keeping its distance
        CHECK(ambushes >= 1 && stabs >= 1);                          // In the end it comes
        CHECK(sightingsAtFirstAmbush >= definition.ambushAfterSightings); // ...but not before it has been seen often enough
        CHECK(firstAmbush > 180.0f); // (However the visits fall: minutes in, not at once)
        // ...and not all the time (an attack is two stabs). Most of the times it lies in wait in the old wood's cover it
        // gives up again; how often it tries there is for the slice's balancing to settle.
        CHECK(ambushes <= 16 && stabs <= 8);
    }

    TEST_CASE(SampleRegionsOldWoodHidesTheStalker)
    {
        const auto& data = testdata::SampleRegion();
        CHECK(data.loaded);
        if (!data.loaded)
        {
            return;
        }
        World world;
        BuildRegion(world, data.region, data.catalogue, data.terrain, PracticeTargetDefinition{});
        CHECK(world.SightScreens().Size() > 500);
        CollisionWorld collision;
        collision.SetGround([&](float x, float z) { return data.terrain.Height(x, z); });
        collision.Rebuild(world);
        NavGrid grid;
        grid.Build(world, collision, data.region.playableMin, data.region.playableMax, NavigationSettings{});
        const EntityID stalker = world.CreateEntity();
        world.Transforms().Set(stalker, Transform{ { 250.0f, data.terrain.Height(250.0f, 250.0f), 250.0f } });
        world.Characters().Set(stalker, CharacterBody{});
        world.NavAgents().Set(stalker, NavAgent{});
        world.Stalkers().Set(stalker, Stalker{});
        const StalkerDefinition definition = Definition();
        PrepareStalker(world, definition);
        world.Stalkers().Get(stalker)->sightings = definition.ambushAfterSightings;

        // A player standing still, doing nothing, at places about the old wood (the Stalker's haunt), looking this way
        // and that: in most of them there is somewhere within reach to lie in wait unseen. (In the open there never is.)
        const Vector2 haunt = data.region.stalkerPosition;
        EntityID player = world.FindPlayer(); // The region's own (replaced by one at each place)
        int stood = 0;
        int hidden = 0;
        int watched = 0;
        std::uint32_t random = 4242u;
        for (int i = 0; i < 12; ++i)
        {
            const float angle = static_cast<float>(i) * 2.0f * Pi / 12.0f;
            const float out = 15.0f + 12.0f * static_cast<float>(i % 3);
            const Vector3 wanted{ haunt.x + std::cos(angle) * out, 0.0f, haunt.y + std::sin(angle) * out };
            const int cell = grid.NearestWalkable({ wanted.x, data.terrain.Height(wanted.x, wanted.z), wanted.z }, 4.0f);
            if (cell < 0)
            {
                continue;
            }
            if (player != InvalidEntity)
            {
                world.DestroyEntity(player);
            }
            player = CreatePlayer(world, grid.CellCentre(cell), angle * 1.7f);
            ++stood;
            // Thick as it is, there is still somewhere to watch them from: a clear line, out of their view, not too near.
            if (const std::optional<Vector3> watch = FindWatchSpot(world, grid, collision, nullptr, definition, random, 0.0f))
            {
                ++watched;
                CHECK(!VisibleToPlayer(world, collision, nullptr, definition, *watch));
                CHECK(Flat(*watch, grid.CellCentre(cell)) > definition.tooClose + 2.0f);
            }
            if (const std::optional<AmbushPlan> plan = EvaluateAmbush(world, grid, collision, nullptr, *world.Stalkers().Get(stalker), random);
                plan && plan->hidden && plan->score >= definition.ambushThreshold)
            {
                ++hidden;
                CHECK(!VisibleToPlayer(world, collision, nullptr, definition, plan->spot));
            }
        }
        std::printf("old wood: somewhere to lie in wait at %d of %d places, to watch from at %d\n", hidden, stood, watched);
        CHECK(stood >= 10 && hidden * 3 >= stood * 2);
        CHECK(watched * 4 >= stood * 3);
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

    TEST_CASE(TheStalkersStabKillsAndItIsFasterThanAnyoneRuns)
    {
        // As the game has it: one stab is the end, and it comes faster than the player can run.
        LoadMessages messages;
        const auto enemies = LoadEnemyDefinitions(testdata::SampleRegion().dataRoot, "enemies.json", messages);
        CHECK(enemies && enemies->stalker.strikeKills);
        CHECK(enemies && enemies->stalker.attackSpeed > 5.2f * 1.5f && enemies->stalker.runSpeed > 5.2f && enemies->stalker.walkSpeed > 1.3f);

        Arena arena;
        arena.Build();
        arena.It().definition.strikeKills = true;
        arena.It().definition.attackSpeed = 9.5f;
        arena.world.Transforms().Get(arena.stalker)->position = { 0.0f, 0.0f, 20.0f }; // Behind them
        StalkerAttacksNow(arena.world);
        CHECK(PresenceOfStalker(arena.world).attacked && !PresenceOfStalker(arena.world).stalked);
        // They run for it, flat out: it still closes twenty metres in a few seconds.
        const float took = arena.Run(12.0f, [&] { return arena.world.BodyHealths().Get(arena.player)->dead; },
                                     [&] { arena.MovePlayer({ 0.0f, 0.0f, -5.2f }); });
        const BodyHealth& body = *arena.world.BodyHealths().Get(arena.player);
        CHECK(body.dead && body.causeOfDeath == DamageKind::Blade && body.fatalPart == BodyPart::Thorax && body.hits == 1);
        CHECK(took < 6.0f && arena.It().strikes == 1);
        // Nothing beats after that.
        CHECK(!PresenceOfStalker(arena.world).attacked && !PresenceOfStalker(arena.world).stalked);

        // Told to attack from far off, held back as it is (development: Shift+F1), it is first brought
        // within reach, and then comes: it does not give up for being too far away.
        Arena far;
        far.Build();
        far.It().definition.strikeKills = true;
        HoldStalker(far.world);
        far.world.Transforms().Get(far.stalker)->position = { 0.0f, 0.0f, 45.0f };
        StalkerAttacksNow(far.world);
        far.Run(0.2f, [] { return false; });
        const Vector3 broughtTo = far.world.Transforms().Get(far.stalker)->position;
        CHECK(far.Is(StalkerState::Attacking) && std::hypot(broughtTo.x - far.At(far.player).x, broughtTo.z - far.At(far.player).z) < far.It().definition.breakOffDistance);
        far.Run(12.0f, [&] { return far.world.BodyHealths().Get(far.player)->dead; });
        CHECK(far.world.BodyHealths().Get(far.player)->dead);

        // While it only watches: stalked, not attacked. Away: neither.
        Arena watched;
        watched.Build();
        CHECK(!PresenceOfStalker(watched.world).stalked);
        watched.Watching({ 0.0f, 0.0f, 45.0f });
        CHECK(PresenceOfStalker(watched.world).stalked && !PresenceOfStalker(watched.world).attacked);
        // Felt while it stands watching, goes, or lies in wait; not while it is between two places or away.
        for (const StalkerState state : { StalkerState::Concealing, StalkerState::Retreating, StalkerState::PreparingAmbush })
        {
            watched.It().state = state;
            CHECK(PresenceOfStalker(watched.world).stalked);
        }
        for (const StalkerState state : { StalkerState::Repositioning, StalkerState::Dormant, StalkerState::Following,
                                          StalkerState::Searching, StalkerState::LostContact })
        {
            watched.It().state = state;
            CHECK(!PresenceOfStalker(watched.world).stalked && !PresenceOfStalker(watched.world).attacked);
        }
    }

    TEST_CASE(TheStalkerWaitsUntilLetLooseAndCannotBeShotWhileItWatches)
    {
        // Held back, its time to turn up does not run; let loose, it does.
        Arena arena;
        arena.Build();
        const float due = arena.It().pause;
        HoldStalker(arena.world);
        CHECK(StalkerHeld(arena.world));
        arena.Run(5.0f, [] { return false; });
        CHECK(arena.Is(StalkerState::Dormant) && arena.It().pause == due);
        WakeStalker(arena.world);
        CHECK(!StalkerHeld(arena.world));
        arena.Run(1.0f, [] { return false; });
        CHECK(arena.It().pause < due || !arena.Is(StalkerState::Dormant));

        // At one of the region's places it waits; on the way between them its time runs again.
        Arena place;
        place.Build();
        const float owed = place.It().pause;
        SetStalkerSites(place.world, { { place.At(place.player).x, place.At(place.player).z, 30.0f } });
        place.Run(5.0f, [] { return false; });
        CHECK(place.Is(StalkerState::Dormant) && place.It().pause == owed);
        SetStalkerSites(place.world, { { place.At(place.player).x + 100.0f, place.At(place.player).z, 30.0f } });
        place.Run(1.0f, [] { return false; });
        CHECK(place.It().pause < owed || !place.Is(StalkerState::Dormant));

        // Sent for (development): held back and at a place as it is, it turns up within moments. Once about, it cannot be sent for.
        Arena sent;
        sent.Build();
        HoldStalker(sent.world);
        SetStalkerSites(sent.world, { { sent.At(sent.player).x, sent.At(sent.player).z, 30.0f } });
        CHECK(StalkerComesNow(sent.world) && !StalkerHeld(sent.world));
        sent.Run(10.0f, [&] { return !sent.Is(StalkerState::Dormant) && !sent.Is(StalkerState::Repositioning); });
        CHECK(!sent.Is(StalkerState::Dormant) && !sent.Is(StalkerState::Repositioning));
        CHECK(!StalkerComesNow(sent.world));

        // A shot that finds it while it watches does nothing to it: it goes, as if seen.
        Arena watched;
        watched.Build();
        watched.Watching({ 0.0f, 0.0f, -45.0f });
        watched.Run(0.5f, [] { return false; });
        CHECK(watched.Is(StalkerState::Observing));
        watched.It().shotAt = true;
        watched.Run(0.1f, [] { return false; });
        CHECK(watched.Is(StalkerState::Concealing) && !watched.It().shotAt && !watched.It().hurt);
    }

    TEST_CASE(TheStalkerBringsItsKnifeUpToStabAndPutsItDownAfter)
    {
        Arena arena;
        arena.Build();
        FirearmDefinition knife;
        knife.viewModel = "knife";
        knife.hands.right.wrist = { 0.02f, 0.08f, 0.03f };
        ArmStalker(arena.world, knife);
        CHECK(arena.It().blade == "knife" && std::fabs(arena.It().bladeGrip.wrist.y - 0.08f) < 1e-5f && arena.It().bladeUp == 0.0f);
        arena.world.Transforms().Get(arena.stalker)->position = { 0.0f, 0.0f, 12.0f }; // Behind them
        StalkerAttacksNow(arena.world);
        // Coming at them the knife is up before it gets there; the stab starts the thrust.
        arena.Run(6.0f, [&] { return arena.It().strikes > 0; });
        CHECK(arena.It().strikes == 1 && arena.It().bladeUp > 0.95f && arena.It().strikeAge < 0.05f);
        // Done and gone: down at its side again.
        arena.Run(20.0f, [&] { return !arena.Is(StalkerState::Attacking) && arena.It().bladeUp == 0.0f; });
        CHECK(!arena.Is(StalkerState::Attacking) && arena.It().bladeUp == 0.0f && arena.It().strikeAge > 0.5f);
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
