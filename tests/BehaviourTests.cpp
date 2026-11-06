#include "TestFramework.h"
#include "SampleRegion.h"

#include "ai/Behaviour.h"
#include "ai/CharacterSounds.h"
#include "ai/EnemyLoader.h"
#include "ai/Perception.h"
#include "animation/CharacterRig.h"
#include "combat/Ballistics.h"
#include "combat/CombatLoader.h"
#include "combat/Firearms.h"
#include "health/BodyHealth.h"
#include "health/HealthLoader.h"
#include "interaction/Interaction.h"
#include "navigation/NavAgent.h"
#include "navigation/NavGrid.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
#include "world/RegionBuilder.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace game
{
    namespace
    {
        constexpr float Step = 1.0f / 60.0f;

        // The game's own data files.
        const EnemyDefinitions& Enemies()
        {
            static const EnemyDefinitions enemies = [] {
                LoadMessages messages;
                const auto loaded = LoadEnemyDefinitions(testdata::SampleRegion().dataRoot, "enemies.json", messages);
                return loaded ? *loaded : EnemyDefinitions{};
            }();
            return enemies;
        }

        const FirearmDefinition& Rifle()
        {
            static const FirearmDefinition rifle = [] {
                LoadMessages messages;
                const auto loaded = LoadCombatDefinitions(testdata::SampleRegion().dataRoot, "weapons.json", messages);
                return loaded ? loaded->rifle : FirearmDefinition{};
            }();
            return rifle;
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

        EntityID AddBox(World& world, Vector3 centre, Vector3 size)
        {
            const EntityID box = world.CreateEntity();
            world.Transforms().Set(box, Transform{ centre });
            world.Colliders().Set(box, Collider{ ColliderShape::Box, size });
            return box;
        }

        // A scavenger at `feet` facing along `yaw` (0 = +Z), armed, on patrol round `route` (or wandering).
        EntityID AddScavenger(World& world, Vector3 feet, float yaw, std::vector<Vector3> route = {})
        {
            const EntityID scavenger = world.CreateEntity();
            world.Transforms().Set(scavenger, Transform{ feet });
            CharacterBody body;
            body.yaw = yaw;
            body.animator.armed = true;
            world.Characters().Set(scavenger, body);
            Perception perception;
            perception.definition = Enemies().perception;
            world.Perceptions().Set(scavenger, perception);
            Brain brain;
            brain.definition = Enemies().behaviour;
            brain.home = feet;
            brain.route = route;
            world.Brains().Set(scavenger, brain);
            NavAgent agent;
            agent.route = route;
            world.NavAgents().Set(scavenger, agent);
            world.Firearms().Set(scavenger, MakeFirearm(Rifle(), Enemies().behaviour.reserveRounds));
            world.BodyHealths().Set(scavenger, MakeBodyHealth(HealthData()));
            return scavenger;
        }

        struct Arena
        {
            World world;
            CollisionWorld collision;
            NavGrid grid;

            void Build(Vector2 min, Vector2 max)
            {
                collision.Rebuild(world);
                grid.Build(world, collision, min, max, NavigationSettings{});
            }

            // Runs the scavengers for up to `seconds`, until `done`; `each` sees every step. Returns the time taken.
            template <typename Done, typename Each>
            float Run(float seconds, Done done, Each each)
            {
                const NavigationSettings settings;
                float time = 0.0f;
                while (time < seconds && !done())
                {
                    world.Update(Step);
                    UpdatePerception(world, collision, Step);
                    UpdateBehaviour(world, grid, collision, Step);
                    UpdateNavAgents(world, grid, collision, settings, Step);
                    each();
                    UpdateProjectiles(world, collision, Step);
                    time += Step;
                }
                return time;
            }

            template <typename Done>
            float Run(float seconds, Done done)
            {
                return Run(seconds, done, [] {});
            }
        };

        bool Blocked(const CollisionWorld& collision, Vector3 from, Vector3 to)
        {
            const Vector3 ray = Vector3Subtract(to, from);
            return collision.Raycast(from, ray, Vector3Length(ray) - 0.05f).has_value();
        }
    }

    TEST_CASE(CoverHidesBehindWallsAndLooksOutOverOrRoundThem)
    {
        // The threat 25 m off to +Z; a waist-high wall and a tall one to hide behind.
        const Vector3 threat{ 0.0f, 0.0f, 25.0f };
        const Vector3 threatEye{ threat.x, 1.5f, threat.z };

        Arena low;
        AddBox(low.world, { 4.0f, 0.6f, 3.0f }, { 4.0f, 1.2f, 0.3f });
        low.Build({ -25.0f, -25.0f }, { 25.0f, 25.0f });
        const std::optional<CoverSpot> crouch = FindCover(low.grid, low.collision, { 0.0f, 0.0f, 0.0f }, threat, 20.0f, 8.0f, std::nullopt, false);
        CHECK(crouch.has_value());
        if (crouch)
        {
            CHECK(crouch->hide.x > 2.0f && crouch->hide.x < 6.0f && crouch->hide.z < 2.85f); // In its shadow
            CHECK(Blocked(low.collision, threatEye, Vector3Add(crouch->hide, { 0.0f, 1.0f, 0.0f })));
            CHECK(crouch->canPeek && Vector3Distance(crouch->peek, crouch->hide) < 0.01f); // Stands up to look over
            CHECK(!Blocked(low.collision, threatEye, Vector3Add(crouch->peek, { 0.0f, 1.6f, 0.0f })));
        }

        Arena tall;
        AddBox(tall.world, { 4.0f, 1.5f, 3.0f }, { 4.0f, 3.0f, 0.3f });
        tall.Build({ -25.0f, -25.0f }, { 25.0f, 25.0f });
        const std::optional<CoverSpot> corner = FindCover(tall.grid, tall.collision, { 0.0f, 0.0f, 0.0f }, threat, 20.0f, 8.0f, std::nullopt, false);
        CHECK(corner.has_value());
        if (corner)
        {
            CHECK(Blocked(tall.collision, threatEye, Vector3Add(corner->hide, { 0.0f, 1.0f, 0.0f })));
            CHECK(corner->canPeek && Vector3Distance(corner->peek, corner->hide) > 0.5f); // A step aside, round the end
            CHECK(Vector3Distance(corner->peek, corner->hide) < 2.2f);
            CHECK(!Blocked(tall.collision, threatEye, Vector3Add(corner->peek, { 0.0f, 1.6f, 0.0f })));
        }

        // Not the cover it has just left, nor anywhere at all on open ground.
        if (crouch)
        {
            const std::optional<CoverSpot> other = FindCover(low.grid, low.collision, { 0.0f, 0.0f, 0.0f }, threat, 20.0f, 8.0f, crouch->hide, false);
            CHECK(!other || Vector3Distance(other->hide, crouch->hide) >= 2.0f);
        }
        Arena open;
        open.Build({ -25.0f, -25.0f }, { 25.0f, 25.0f });
        CHECK(!FindCover(open.grid, open.collision, { 0.0f, 0.0f, 0.0f }, threat, 20.0f, 8.0f, std::nullopt, false).has_value());
    }

    TEST_CASE(ScavengersShootAtThePlayerTheySeeThenTakeCover)
    {
        // The player standing in the open 25 m ahead; a low wall off to one side.
        Arena arena;
        const EntityID player = CreatePlayer(arena.world, { 0.0f, 0.0f, 25.0f }, 0.0f);
        AddBox(arena.world, { 4.0f, 0.6f, 3.0f }, { 4.0f, 1.2f, 0.3f });
        const EntityID scavenger = AddScavenger(arena.world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        arena.Build({ -30.0f, -30.0f }, { 30.0f, 30.0f });
        const Brain& brain = *arena.world.Brains().Get(scavenger);

        // Seen: it stops, raises its rifle and fires, and the first shot goes close to the player's chest.
        std::optional<Vector3> firstShot;
        const auto watchShots = [&] {
            if (!firstShot && !arena.world.Projectiles().empty())
            {
                firstShot = Vector3Normalize(arena.world.Projectiles().front().velocity);
            }
        };
        const float engaged = arena.Run(10.0f, [&] { return brain.state == BrainState::Engage; }, watchShots);
        CHECK(engaged < 8.0f);
        arena.Run(0.1f, [] { return false; }, watchShots);
        CHECK(brain.state == BrainState::Engage && arena.world.NavAgents().Get(scavenger)->hold);
        arena.Run(5.0f, [&] { return firstShot.has_value(); }, watchShots);
        CHECK(firstShot.has_value());
        CHECK(arena.world.Characters().Get(scavenger)->animator.aiming);
        if (firstShot)
        {
            const Vector3 eye = EyeOf(arena.world, scavenger);
            const Vector3 chest{ 0.0f, 1.8f * 0.65f, 25.0f };
            CHECK(Vector3Angle(*firstShot, Vector3Normalize(Vector3Subtract(chest, eye))) < Enemies().behaviour.aimErrorStart + 0.03f);
        }
        CHECK(arena.world.Noises().size() > 0 && arena.world.Noises().back().source != player);

        // Shot back at, after a couple of shots it runs behind the wall and gets down out of sight.
        arena.world.EmitNoise(NoiseKind::Gunshot, { 0.0f, 1.6f, 25.0f }, 700.0f, player);
        arena.Run(20.0f, [&] { return brain.state == BrainState::InCover && !brain.peeking && arena.world.Characters().Get(scavenger)->crouch > 0.99f; });
        CHECK(brain.state == BrainState::InCover);
        CHECK(arena.world.Firearms().Get(scavenger)->shotsFired == static_cast<std::uint32_t>(Enemies().behaviour.shotsBeforeCover));
        const Vector3 hidden = arena.world.Transforms().Get(scavenger)->position;
        CHECK(hidden.x > 1.8f && hidden.x < 6.2f && hidden.z < 2.85f);
        CHECK(Blocked(arena.collision, { 0.0f, 1.5f, 25.0f }, EyeOf(arena.world, scavenger)));

        // Hidden, it reloads; then it stands up to look again.
        arena.Run(10.0f, [&] { return brain.peeking; });
        CHECK(brain.peeking);
        const Firearm& rifle = *arena.world.Firearms().Get(scavenger);
        CHECK(rifle.magazine + (rifle.chambered ? 1 : 0) >= Rifle().magazineCapacity);
    }

    TEST_CASE(ScavengersHitAPlayerStandingInTheOpenAndKeepShootingUntilShotAt)
    {
        // The player stands in the open 30 m off and does not shoot back; nowhere to hide.
        int shots = 0;
        int hits = 0;
        for (int trial = 0; trial < 4; ++trial)
        {
            Arena arena;
            for (int skip = 0; skip < trial; ++skip)
            {
                arena.world.CreateEntity(); // A different scavenger each time (its own luck)
            }
            const EntityID player = CreatePlayer(arena.world, { 0.0f, 0.0f, 30.0f }, 0.0f);
            const EntityID scavenger = AddScavenger(arena.world, { 0.0f, 0.0f, 0.0f }, 0.0f);
            arena.world.Brains().Get(scavenger)->randomState = 0x2545F491u * static_cast<std::uint32_t>(trial + 1) | 1u;
            arena.world.Firearms().Get(scavenger)->randomState = 0x9E3779B9u * static_cast<std::uint32_t>(trial + 3) | 1u;
            arena.Build({ -20.0f, -20.0f }, { 20.0f, 50.0f });
            arena.world.EmitNoise(NoiseKind::Gunshot, { 0.0f, 1.6f, 30.0f }, 700.0f, player); // Long enough ago not to count
            arena.Run(5.0f, [] { return false; });
            int mine = 0;
            arena.Run(12.0f, [&] { return mine >= 4; }, [&] {
                for (const Projectile& bullet : arena.world.Projectiles())
                {
                    if (Vector3Distance(bullet.position, EyeOf(arena.world, scavenger)) > 0.01f)
                    {
                        continue; // Not fired this step
                    }
                    // Through the chest or the head (as capsules round the player's body)?
                    const Vector3 direction = Vector3Normalize(bullet.velocity);
                    const float along = 30.0f / std::max(direction.z, 0.1f);
                    const Vector3 there = Vector3Add(bullet.position, Vector3Scale(direction, along));
                    const bool body = std::fabs(there.x) < 0.2f && there.y > 0.9f && there.y < 1.75f;
                    hits += body ? 1 : 0;
                    ++shots;
                    ++mine;
                }
            });
            const Brain& brain = *arena.world.Brains().Get(scavenger);
            CHECK(mine >= 4); // It kept shooting from the open, not shot at
            CHECK(brain.state == BrainState::Engage);
        }
        CHECK(shots >= 16);
        CHECK(hits * 2 >= shots); // At least half would hit
    }

    TEST_CASE(ScavengersCallOutWhereThePlayerIsAndComeToEachOthersShots)
    {
        // One sees the player; its mate 20 m away faces away behind a wall; a third is 200 m off.
        Arena arena;
        CreatePlayer(arena.world, { 0.0f, 0.0f, 20.0f }, 0.0f);
        const EntityID watcher = AddScavenger(arena.world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        const EntityID mate = AddScavenger(arena.world, { 20.0f, 0.0f, 0.0f }, 3.14159265f);
        const EntityID far = AddScavenger(arena.world, { 0.0f, 0.0f, -200.0f }, 3.14159265f);
        AddBox(arena.world, { 20.0f, 1.5f, 3.0f }, { 6.0f, 3.0f, 0.3f });
        arena.world.Brains().Get(mate)->pause = 100.0f; // Stays put (not wandering off where it could see for itself)
        arena.world.Brains().Get(far)->pause = 100.0f;
        arena.Build({ -30.0f, -220.0f }, { 30.0f, 40.0f });
        arena.Run(10.0f, [&] { return arena.world.Perceptions().Get(mate)->level == Awareness::Alert; });
        const Perception& told = *arena.world.Perceptions().Get(mate);
        CHECK(told.level == Awareness::Alert && !told.seesTarget);
        CHECK(Vector3Distance(told.lastKnown, { 0.0f, 0.0f, 20.0f }) < 0.5f); // Exactly where: it was told

        // The one far off is out of call, but hears the shots and heads that way.
        arena.Run(10.0f, [&] { return arena.world.Firearms().Get(watcher)->shotsFired > 0; });
        arena.Run(0.2f, [] { return false; });
        const Perception& heard = *arena.world.Perceptions().Get(far);
        CHECK(heard.level == Awareness::Alert);
        CHECK(Vector3Distance(heard.lastKnown, { 0.0f, 0.0f, 0.0f }) < 0.12f * 200.0f + 1.0f); // Round the shooter
    }

    TEST_CASE(ScavengersThatHearShotsHideThenGoLookingAndDropTheirRifleWhenKilled)
    {
        // A shot heard from behind a long wall: it cannot see who fired.
        Arena arena;
        const EntityID player = CreatePlayer(arena.world, { 0.0f, 0.0f, 50.0f }, 0.0f);
        AddBox(arena.world, { 0.0f, 1.5f, 30.0f }, { 40.0f, 3.0f, 0.3f });
        AddBox(arena.world, { -6.0f, 0.6f, 4.0f }, { 4.0f, 1.2f, 0.3f });
        const EntityID scavenger = AddScavenger(arena.world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        arena.Build({ -30.0f, -20.0f }, { 30.0f, 60.0f });
        const Brain& brain = *arena.world.Brains().Get(scavenger);
        arena.world.EmitNoise(NoiseKind::Gunshot, { 0.0f, 1.6f, 50.0f }, 400.0f, player);

        arena.Run(2.0f, [&] { return brain.state != BrainState::Calm; });
        CHECK(brain.state == BrainState::ToCover || brain.state == BrainState::InCover);
        const float searching = arena.Run(30.0f, [&] { return brain.state == BrainState::Search; });
        CHECK(brain.state == BrainState::Search);
        CHECK(searching > Enemies().behaviour.lostSightTime - 1.0f);

        // It goes towards where the shot came from.
        const float before = arena.world.Transforms().Get(scavenger)->position.z;
        arena.Run(8.0f, [] { return false; });
        CHECK(arena.world.Transforms().Get(scavenger)->position.z > before + 4.0f);

        // Killed: it stops, and its rifle falls beside it with the rounds still in it, there to be taken.
        const Firearm held = *arena.world.Firearms().Get(scavenger);
        arena.world.BodyHealths().Get(scavenger)->dead = true;
        const Vector3 at = arena.world.Transforms().Get(scavenger)->position;
        arena.Run(0.5f, [] { return false; });
        CHECK(brain.state == BrainState::Dead);
        CHECK(!arena.world.Firearms().Has(scavenger));
        int rifles = 0;
        arena.world.ItemPickups().ForEach([&](EntityID entity, const ItemPickup& pickup) {
            const Vector3 lying = arena.world.Transforms().Get(entity)->position;
            if (pickup.stack.item == ItemIdFromName(Rifle().item) && Vector3Distance(lying, at) < 1.5f)
            {
                ++rifles;
                CHECK(pickup.loadedRounds == held.magazine + (held.chambered ? 1 : 0));
            }
        });
        CHECK(rifles == 1);
    }

    TEST_CASE(CalmScavengersPatrolOrWanderAndGoBackToItAfterAScare)
    {
        Arena arena;
        const EntityID player = CreatePlayer(arena.world, { 0.0f, 0.0f, 80.0f }, 0.0f);
        AddBox(arena.world, { 0.0f, 1.5f, 40.0f }, { 60.0f, 3.0f, 0.3f }); // Out of sight
        const std::vector<Vector3> route{ { -10.0f, 0.0f, 0.0f }, { 10.0f, 0.0f, 0.0f } };
        const EntityID patrol = AddScavenger(arena.world, { -10.0f, 0.0f, 0.0f }, 0.0f, route);
        const EntityID wanderer = AddScavenger(arena.world, { 0.0f, 0.0f, -15.0f }, 0.0f);
        arena.world.Perceptions().Get(patrol)->definition.memory = 4.0f; // Calms down soon
        arena.Build({ -35.0f, -35.0f }, { 35.0f, 90.0f });

        // The wanderer goes off somewhere round where it started.
        arena.Run(3.0f, [] { return false; });
        const NavAgent& wandering = *arena.world.NavAgents().Get(wanderer);
        CHECK(wandering.hasDestination);
        CHECK(Vector2Distance({ wandering.destination.x, wandering.destination.z }, { 0.0f, -15.0f }) <= Enemies().behaviour.wanderRadius + 0.5f);

        // Shot near: it leaves its patrol, then, having forgotten, takes it up again.
        arena.world.EmitNoise(NoiseKind::Gunshot, { 0.0f, 1.6f, 80.0f }, 400.0f, player);
        const Brain& brain = *arena.world.Brains().Get(patrol);
        arena.Run(1.0f, [&] { return brain.state != BrainState::Calm; });
        CHECK(brain.state != BrainState::Calm);
        CHECK(arena.world.NavAgents().Get(patrol)->route.empty());
        arena.Run(30.0f, [&] { return brain.state == BrainState::Calm; });
        CHECK(brain.state == BrainState::Calm);
        CHECK(arena.world.NavAgents().Get(patrol)->route.size() == route.size());
        CHECK(!arena.world.NavAgents().Get(patrol)->crouched);
    }

    TEST_CASE(OtherPeoplesFootstepsAreHeardAsTheirFeetComeDown)
    {
        World world;
        const EntityID walker = world.CreateEntity();
        world.Transforms().Set(walker, Transform{ { 0.0f, 0.0f, 0.0f } });
        world.Characters().Set(walker, CharacterBody{});
        CollisionWorld collision;
        collision.Rebuild(world);
        const auto count = [&](std::string_view name) {
            int n = 0;
            for (const SoundCue& cue : world.PendingSoundCues())
            {
                n += cue.sound == SoundIdFromName(name) ? 1 : 0;
            }
            return n;
        };

        // Two strides walking: four footsteps (on the ground: dirt), none while standing still.
        CharacterBody& body = *world.Characters().Get(walker);
        body.moveSpeed = 1.3f;
        for (int i = 1; i <= 120; ++i)
        {
            body.animator.phase = std::fmod(static_cast<float>(i) / 60.0f, 1.0f);
            EmitCharacterSounds(world, collision, Step);
        }
        CHECK(count("footstep_dirt") == 4);
        CHECK(world.PendingSoundCues().front().volume > 0.4f && world.PendingSoundCues().front().volume < 0.8f);
        world.TakeSoundCues();
        body.moveSpeed = 0.0f;
        for (int i = 1; i <= 60; ++i)
        {
            body.animator.phase = std::fmod(static_cast<float>(i) / 60.0f, 1.0f);
            EmitCharacterSounds(world, collision, Step);
        }
        CHECK(world.PendingSoundCues().empty());

        // Fallen dead: the body thuds once as it hits the ground.
        Ragdoll ragdoll;
        ragdoll.points.assign(RagdollRig::PointCount, { 0.0f, 1.0f, 0.0f });
        ragdoll.previous = ragdoll.points;
        world.Ragdolls().Set(walker, ragdoll);
        for (int i = 0; i < 40; ++i)
        {
            Ragdoll& falling = *world.Ragdolls().Get(walker);
            falling.previous = falling.points;
            const float y = std::max(1.0f - 0.5f * 9.8f * (i * Step) * (i * Step), 0.2f);
            for (Vector3& point : falling.points)
            {
                point.y = y;
            }
            EmitCharacterSounds(world, collision, Step);
        }
        CHECK(count("bodyfall_dirt") == 1);
    }

    TEST_CASE(ScavengersSayWhatTheyAreDoing)
    {
        Arena arena;
        CreatePlayer(arena.world, { 0.0f, 0.0f, 15.0f }, 0.0f);
        const EntityID scavenger = AddScavenger(arena.world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        Brain& brain = *arena.world.Brains().Get(scavenger);
        brain.voice = "a";
        brain.definition.voice.chance.fill(1.0f);
        brain.definition.voice.quietTime = 30.0f;
        arena.Build({ -20.0f, -20.0f }, { 20.0f, 30.0f });
        const auto said = [&](std::string_view line) {
            int n = 0;
            for (const SoundCue& cue : arena.world.PendingSoundCues())
            {
                n += cue.sound == SoundIdFromName("voice_a_" + std::string(line)) ? 1 : 0;
            }
            return n;
        };

        // Seeing the player: "Contact!" (once, then quiet for a while).
        arena.Run(10.0f, [&] { return brain.state == BrainState::Engage; });
        arena.Run(0.5f, [] { return false; });
        CHECK(said("spotted") == 1);

        // Hit, then killed: cries out both times, quiet or not.
        BodyHealth& health = *arena.world.BodyHealths().Get(scavenger);
        ++health.hits;
        arena.Run(0.1f, [] { return false; });
        CHECK(said("hurt") == 1);
        health.dead = true;
        health.fatalPart = BodyPart::Thorax;
        arena.Run(0.1f, [] { return false; });
        CHECK(said("dying") == 1);
        CHECK(said("moving") == 0 && said("reloading") == 0);

        // Silent without a voice; and the file's voices are read.
        LoadMessages messages;
        const auto loaded = ParseEnemyDefinitions(
            R"({ "perception": {}, "behaviour": {}, "voice": { "voices": [ "a", "b" ], "quietTime": 2, "chance": { "spotted": 0.5 } } })",
            "enemies.json", messages);
        CHECK(loaded && loaded->behaviour.voice.voices.size() == 2 && loaded->behaviour.voice.quietTime == 2.0f);
        CHECK(loaded && loaded->behaviour.voice.chance[static_cast<std::size_t>(VoiceLine::Spotted)] == 0.5f);
        LoadMessages bad;
        CHECK(!ParseEnemyDefinitions(R"({ "perception": {}, "behaviour": {}, "voice": { "chance": { "hurt": 2 } } })", "enemies.json", bad));
    }

    TEST_CASE(SampleRegionScavengersFightForMinutesWithoutGettingLostOrStuck)
    {
        // The real region and its scavengers, armed as the game arms them; the
        // player standing in the farmhouse yard, firing now and then.
        const auto& data = testdata::SampleRegion();
        CHECK(data.loaded);
        if (!data.loaded)
        {
            return;
        }
        World world;
        BuildRegion(world, data.region, data.catalogue, data.terrain, PracticeTargetDefinition{});
        const EntityID player = CreatePlayer(world, { 6.0f, data.terrain.Height(6.0f, 14.0f), 14.0f }, 0.0f);
        PrepareScavengers(world, Enemies(), Rifle());
        world.Brains().ForEach([&](EntityID entity, const Brain&) { world.BodyHealths().Set(entity, MakeBodyHealth(HealthData())); });
        CollisionWorld collision;
        collision.SetGround([&](float x, float z) { return data.terrain.Height(x, z); });
        collision.Rebuild(world);
        NavGrid grid;
        grid.Build(world, collision, data.region.playableMin, data.region.playableMax, NavigationSettings{});
        CHECK(world.Brains().Size() == 4);

        struct Watch
        {
            Vector3 last{ 0.0f, 0.0f, 0.0f };
            float stillFor = 0.0f;  // Seconds wanting to go somewhere without moving
            float worstStill = 0.0f;
            float moved = 0.0f;
            bool fought = false;
        };
        std::unordered_map<EntityID, Watch> watches;
        world.Brains().ForEach([&](EntityID entity, const Brain&) { watches[entity].last = world.Transforms().Get(entity)->position; });

        const NavigationSettings settings;
        const auto start = std::chrono::steady_clock::now();
        constexpr int Steps = 120 * 60;
        bool sane = true;
        for (int step = 0; step < Steps; ++step)
        {
            if (step % (20 * 60) == 60)
            {
                world.EmitNoise(NoiseKind::Gunshot, Vector3Add(world.Transforms().Get(player)->position, { 0.0f, 1.6f, 0.0f }), 700.0f, player);
            }
            world.Update(Step);
            UpdatePerception(world, collision, Step);
            UpdateBehaviour(world, grid, collision, Step);
            UpdateNavAgents(world, grid, collision, settings, Step);
            UpdateInteractables(world, Step);
            collision.UpdateMovable(world);
            UpdateProjectiles(world, collision, Step);
            world.TakeSoundCues();
            for (auto& [entity, watch] : watches)
            {
                const Vector3 at = world.Transforms().Get(entity)->position;
                const NavAgent& agent = *world.NavAgents().Get(entity);
                const Brain& brain = *world.Brains().Get(entity);
                sane = sane && std::isfinite(at.x) && std::isfinite(at.y) && std::isfinite(at.z) &&
                       at.y > data.terrain.Height(at.x, at.z) - 0.3f && at.y < data.terrain.Height(at.x, at.z) + 4.0f;
                const float travelled = Vector2Distance({ at.x, at.z }, { watch.last.x, watch.last.z });
                watch.moved += travelled;
                const bool wantsToMove = agent.hasDestination && !agent.hold && agent.pauseLeft <= 0.0f;
                watch.stillFor = wantsToMove && travelled < 0.3f * Step ? watch.stillFor + Step : 0.0f;
                watch.worstStill = std::max(watch.worstStill, watch.stillFor);
                watch.fought = watch.fought || brain.state == BrainState::Engage || brain.state == BrainState::InCover;
                watch.last = at;
            }
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        CHECK(sane); // On the ground, never through it or flung into the air
        int fighters = 0;
        for (const auto& [entity, watch] : watches)
        {
            CHECK(watch.worstStill < 6.0f); // Never stuck for long (doors take a moment)
            CHECK(watch.moved > 10.0f);
            fighters += watch.fought ? 1 : 0;
        }
        CHECK(fighters >= 2); // The farmhouse pair at least
        std::uint32_t shots = 0;
        world.Firearms().ForEach([&](EntityID entity, const Firearm& firearm) { shots += entity == player ? 0 : firearm.shotsFired; });
        CHECK(shots > 0);
        std::printf("    (2 minutes of fighting simulated in %.2f s)\n", seconds);
    }
}
