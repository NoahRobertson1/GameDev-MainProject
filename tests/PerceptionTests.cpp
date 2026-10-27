#include "TestFramework.h"
#include "SampleRegion.h"

#include "ai/EnemyLoader.h"
#include "ai/Perception.h"
#include "health/BodyHealth.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
#include "world/World.h"

#include <raymath.h>

#include <cmath>
#include <optional>

namespace game
{
    namespace
    {
        constexpr float Step = 1.0f / 60.0f;
        constexpr float Pi = 3.14159265f;

        // The game's own data/enemies.json.
        const PerceptionDefinition& Senses()
        {
            static const PerceptionDefinition senses = [] {
                LoadMessages messages;
                const auto loaded = LoadEnemyDefinitions(testdata::SampleRegion().dataRoot, "enemies.json", messages);
                return loaded ? loaded->perception : PerceptionDefinition{};
            }();
            return senses;
        }

        // A scavenger at `feet` facing along `yaw` (0 = +Z), with its senses.
        EntityID AddScavenger(World& world, Vector3 feet, float yaw)
        {
            const EntityID scavenger = world.CreateEntity();
            world.Transforms().Set(scavenger, Transform{ feet });
            CharacterBody body;
            body.yaw = yaw;
            world.Characters().Set(scavenger, body);
            Perception perception;
            perception.definition = Senses();
            world.Perceptions().Set(scavenger, perception);
            return scavenger;
        }

        // Runs perception for up to `seconds`, until `done`; returns the time taken.
        template <typename Done>
        float Watch(World& world, const CollisionWorld& collision, float seconds, Done done)
        {
            float time = 0.0f;
            while (time < seconds && !done())
            {
                world.Update(Step);
                UpdatePerception(world, collision, Step);
                time += Step;
            }
            return time;
        }

        const Perception& Of(const World& world, EntityID scavenger)
        {
            return *world.Perceptions().Get(scavenger);
        }
    }

    TEST_CASE(SpotRateFavoursTheNearTheMovingAndTheStanding)
    {
        const PerceptionDefinition& senses = Senses();
        const float base = SpotRate(senses, 20.0f, 0.0f, 1.0f, 2.0f, 0.0f);
        CHECK(base > 0.0f);
        CHECK(SpotRate(senses, 5.0f, 0.0f, 1.0f, 2.0f, 0.0f) > base * 2.0f); // Near: much quicker
        CHECK(SpotRate(senses, 80.0f, 0.0f, 1.0f, 2.0f, 0.0f) < base * 0.3f);
        CHECK(SpotRate(senses, senses.sightRange + 1.0f, 0.0f, 1.0f, 2.0f, 0.0f) == 0.0f); // Out of sight
        CHECK(SpotRate(senses, 20.0f, 0.0f, 1.0f, 0.0f, 0.0f) < base);       // Standing still
        CHECK(SpotRate(senses, 20.0f, 0.0f, 1.0f, 5.0f, 0.0f) > base);       // Running
        CHECK(SpotRate(senses, 20.0f, 0.0f, 1.0f, 2.0f, 1.0f) < base * 0.7f); // Crouched
        CHECK(SpotRate(senses, 20.0f, 0.0f, 0.5f, 2.0f, 0.0f) < base * 0.6f); // Half hidden
        CHECK(SpotRate(senses, 20.0f, senses.viewAngle + 0.1f, 1.0f, 2.0f, 0.0f) < base * 0.5f); // At the edge of its sight
        CHECK(SpotRate(senses, 20.0f, senses.peripheralAngle + 0.1f, 1.0f, 2.0f, 0.0f) == 0.0f); // Behind it
    }

    TEST_CASE(ScavengersSeeThePlayerGraduallyAndNotThroughWalls)
    {
        // Open ground, the player 15 m in front, standing still: suspicious first, then alerted.
        World world;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 15.0f }, 0.0f);
        const EntityID scavenger = AddScavenger(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        CollisionWorld collision;
        collision.Rebuild(world);
        const float suspicious = Watch(world, collision, 20.0f, [&] { return Of(world, scavenger).level != Awareness::Unaware; });
        const float alert = Watch(world, collision, 20.0f, [&] { return Of(world, scavenger).level == Awareness::Alert; }) + suspicious;
        CHECK(suspicious > 0.3f && suspicious < alert);
        CHECK(alert > 1.5f && alert < 6.0f);
        CHECK(Of(world, scavenger).seesTarget && Of(world, scavenger).visible == 1.0f);
        CHECK(Vector3Distance(Of(world, scavenger).lastKnown, world.Transforms().Get(player)->position) < 0.01f);

        // Crouched it takes longer.
        World crouching;
        const EntityID low = CreatePlayer(crouching, { 0.0f, 0.0f, 15.0f }, 0.0f);
        crouching.Players().Get(low)->crouchBlend = 1.0f;
        const EntityID watcher = AddScavenger(crouching, { 0.0f, 0.0f, 0.0f }, 0.0f);
        CollisionWorld open;
        open.Rebuild(crouching);
        const float crouched = Watch(crouching, open, 30.0f, [&] { return Of(crouching, watcher).level == Awareness::Alert; });
        CHECK(crouched > alert * 1.4f);

        // Facing away, or behind a wall: never.
        World away;
        CreatePlayer(away, { 0.0f, 0.0f, 15.0f }, 0.0f);
        const EntityID turned = AddScavenger(away, { 0.0f, 0.0f, 0.0f }, Pi);
        CollisionWorld nothing;
        nothing.Rebuild(away);
        Watch(away, nothing, 15.0f, [] { return false; });
        CHECK(Of(away, turned).level == Awareness::Unaware && Of(away, turned).awareness == 0.0f);

        World walled;
        CreatePlayer(walled, { 0.0f, 0.0f, 15.0f }, 0.0f);
        const EntityID blind = AddScavenger(walled, { 0.0f, 0.0f, 0.0f }, 0.0f);
        const EntityID wall = walled.CreateEntity();
        walled.Transforms().Set(wall, Transform{ { 0.0f, 1.5f, 7.0f } });
        walled.Colliders().Set(wall, Collider{ ColliderShape::Box, { 6.0f, 3.0f, 0.3f } });
        CollisionWorld blocked;
        blocked.Rebuild(walled);
        Watch(walled, blocked, 15.0f, [] { return false; });
        CHECK(Of(walled, blind).level == Awareness::Unaware && !Of(walled, blind).seesTarget);
    }

    TEST_CASE(ScavengersHearThePlayersNoises)
    {
        World world;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 300.0f }, 0.0f);
        const EntityID scavenger = AddScavenger(world, { 0.0f, 0.0f, 0.0f }, Pi); // Facing away
        CollisionWorld collision;
        collision.Rebuild(world);

        // A footstep beyond its reach: nothing. Close by: suspicious, with a rough idea where.
        world.EmitNoise(NoiseKind::Footstep, { 0.0f, 0.0f, 10.0f }, 8.0f, player);
        Watch(world, collision, 0.5f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Unaware);
        world.EmitNoise(NoiseKind::Footstep, { 0.0f, 0.0f, 1.0f }, 8.0f, player);
        Watch(world, collision, 0.2f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Suspicious && Of(world, scavenger).knowsWhere);
        CHECK(Vector3Distance(Of(world, scavenger).lastKnown, { 0.0f, 0.0f, 1.0f }) < 1.0f);

        // Nothing more: it calms down.
        Watch(world, collision, 15.0f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Unaware && !Of(world, scavenger).knowsWhere);

        // Somebody else's noise (another scavenger's door): ignored.
        world.EmitNoise(NoiseKind::Door, { 0.0f, 0.0f, 1.0f }, 15.0f, world.CreateEntity());
        Watch(world, collision, 0.2f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Unaware);

        // A gunshot 300 m off: alerted, knowing roughly where.
        world.EmitNoise(NoiseKind::Gunshot, { 0.0f, 1.6f, 300.0f }, 700.0f, player);
        Watch(world, collision, 0.2f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Alert && Of(world, scavenger).knowsWhere);
        CHECK(Vector3Distance(Of(world, scavenger).lastKnown, { 0.0f, 1.6f, 300.0f }) <= Senses().heardError * 300.0f + 1.0f);

        // It remembers for a while, then calms down.
        Watch(world, collision, Senses().memory * 0.5f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Alert);
        Watch(world, collision, Senses().memory, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Unaware);
    }

    TEST_CASE(ScavengersShotByThePlayerAreAlertedTowardsThem)
    {
        World world;
        const EntityID player = CreatePlayer(world, { 20.0f, 0.0f, 0.0f }, 0.0f);
        const EntityID scavenger = AddScavenger(world, { 0.0f, 0.0f, 0.0f }, Pi);
        world.NavAgents().Set(scavenger, NavAgent{});
        BodyHealth health = MakeBodyHealth(HealthDefinitions{});
        world.BodyHealths().Set(scavenger, health);
        CollisionWorld collision;
        collision.Rebuild(world);

        Wound(*world.BodyHealths().Get(scavenger), BodyPart::LeftArm, 10.0f, {}, DamageKind::Bullet, { -1.0f, 0.0f, 0.0f }, player);
        Watch(world, collision, Step, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Alert && Of(world, scavenger).knowsWhere);
        CHECK(Vector3Distance(Of(world, scavenger).lastKnown, { 20.0f, 0.0f, 0.0f }) < Senses().heardError * 20.0f);
    }
}

namespace game
{
    TEST_CASE(EnemyFileIsCheckedWhenRead)
    {
        LoadMessages good;
        const auto loaded = LoadEnemyDefinitions(testdata::SampleRegion().dataRoot, "enemies.json", good);
        CHECK(loaded.has_value());
        CHECK(loaded && std::fabs(loaded->perception.viewAngle - 60.0f * 3.14159265f / 180.0f) < 1e-3f); // Degrees in the file

        LoadMessages missing;
        CHECK(!ParseEnemyDefinitions("{}", "enemies.json", missing));
        LoadMessages defaults;
        CHECK(ParseEnemyDefinitions(R"({ "perception": {}, "behaviour": {} })", "enemies.json", defaults).has_value());
        LoadMessages narrow;
        CHECK(!ParseEnemyDefinitions(R"({ "perception": { "viewAngle": 90, "peripheralAngle": 60 }, "behaviour": {} })", "enemies.json", narrow));
        LoadMessages negative;
        CHECK(!ParseEnemyDefinitions(R"({ "perception": { "memory": -5 }, "behaviour": {} })", "enemies.json", negative));
        LoadMessages noShots;
        CHECK(!ParseEnemyDefinitions(R"({ "perception": {}, "behaviour": { "shotsBeforeCover": 0 } })", "enemies.json", noShots));
        LoadMessages retreat;
        CHECK(!ParseEnemyDefinitions(R"({ "perception": {}, "behaviour": { "retreatHealth": 1.5 } })", "enemies.json", retreat));
        CHECK(loaded && std::fabs(loaded->behaviour.aimErrorStart - 1.5f * 3.14159265f / 180.0f) < 1e-4f);
    }
}
