#include "TestFramework.h"
#include "SampleRegion.h"

#include "ai/EnemyLoader.h"
#include "ai/Perception.h"
#include "health/BodyHealth.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
#include "world/Events.h"
#include "world/Fog.h"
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
        CHECK(Vector3Distance(Of(world, scavenger).known.position, world.Transforms().Get(player)->position) < 0.01f);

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

    TEST_CASE(ScavengersNoticeTheirDeadLyingInView)
    {
        // One lying dead 15 m in front of one, behind another, past a wall from a third, and too far from a fourth.
        World world;
        CreatePlayer(world, { 0.0f, 0.0f, -500.0f }, 0.0f);
        const EntityID corpse = AddScavenger(world, { 0.0f, 0.0f, 15.0f }, 0.0f);
        world.Brains().Set(corpse, Brain{});
        BodyHealth dead = MakeBodyHealth(HealthDefinitions{});
        dead.dead = true;
        world.BodyHealths().Set(corpse, dead);
        const EntityID finder = AddScavenger(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        const EntityID turned = AddScavenger(world, { 3.0f, 0.0f, 0.0f }, Pi);
        const EntityID blind = AddScavenger(world, { 0.0f, 0.0f, 30.0f }, Pi);
        const EntityID distant = AddScavenger(world, { 0.0f, 0.0f, 15.0f - Senses().bodySightRange - 5.0f }, 0.0f);
        const EntityID wall = world.CreateEntity();
        world.Transforms().Set(wall, Transform{ { 0.0f, 1.5f, 22.0f } });
        world.Colliders().Set(wall, Collider{ ColliderShape::Box, { 6.0f, 3.0f, 0.3f } });
        CollisionWorld collision;
        collision.Rebuild(world);
        Watch(world, collision, 1.0f, [] { return false; });

        const Perception& found = Of(world, finder);
        CHECK(found.bodies.size() == 1 && found.bodies[0] == corpse);
        CHECK(found.level == Awareness::Alert && found.knowsWhere && !found.seesTarget);
        CHECK(found.known.kind == InformationSource::Found && found.known.error == Senses().bodyError);
        CHECK(Vector3Distance(found.known.position, { 0.0f, 0.3f, 15.0f }) <= Senses().bodyError + 0.5f); // Somewhere about the body
        CHECK(Of(world, turned).bodies.empty() && Of(world, turned).level == Awareness::Unaware);
        CHECK(Of(world, blind).bodies.empty() && Of(world, distant).bodies.empty());
        CHECK(Of(world, corpse).bodies.empty()); // The dead notice nothing

        // Recorded once, by the one who found it.
        int events = 0;
        for (const WorldEvent& event : world.WorldEvents())
        {
            if (event.type == WorldEventType::BodyDiscovered)
            {
                ++events;
                CHECK(event.source == finder && event.subject == corpse);
            }
        }
        CHECK(events == 1);

        // Calm again after a while, the same body does not alarm it twice.
        Watch(world, collision, Senses().memory + 5.0f, [&] { return Of(world, finder).level == Awareness::Unaware; });
        CHECK(Of(world, finder).level == Awareness::Unaware);
        Watch(world, collision, 3.0f, [] { return false; });
        CHECK(Of(world, finder).level == Awareness::Unaware && found.bodies.size() == 1);

        // One already alerted takes note of it without more ado.
        world.Characters().Get(turned)->yaw = 0.0f;
        world.Perceptions().Get(turned)->level = Awareness::Alert;
        Watch(world, collision, 0.5f, [] { return false; });
        CHECK(Of(world, turned).bodies.size() == 1 && !Of(world, turned).knowsWhere);

        // Got back up (a practice character): no longer one of the dead.
        world.BodyHealths().Get(corpse)->dead = false;
        Watch(world, collision, 0.5f, [] { return false; });
        CHECK(found.bodies.empty());
    }

    TEST_CASE(FogHidesWhatIsFarAsTheShaderDrawsIt)
    {
        const Lighting& fog = testdata::SampleRegion().region.lighting;
        const Vector3 eye{ 0.0f, 9.6f, 0.0f };
        const auto at = [&](float distance) { return FogClarity(fog, eye, { 0.0f, 9.3f, distance }); };
        CHECK(at(0.0f) > 0.999f);
        CHECK(at(10.0f) > at(50.0f) && at(50.0f) > at(100.0f)); // Less and less shows
        CHECK(at(50.0f) > 0.25f && at(50.0f) < 0.6f);           // Half lost by 50 m, as drawn
        CHECK(at(100.0f) < 0.08f);
        // Thinner higher up (the haze thins with height, the mist lies low).
        CHECK(FogClarity(fog, { 0.0f, 30.0f, 0.0f }, { 0.0f, 30.0f, 100.0f }) > at(100.0f) * 3.0f);
        Lighting clear = fog;
        clear.fogDensity = 0.0f;
        clear.mistDensity = 0.0f;
        CHECK(FogClarity(clear, eye, { 0.0f, 9.0f, 300.0f }) > 0.999f);
    }

    TEST_CASE(ScavengersLoseThePlayerInTheFog)
    {
        const Lighting& fog = testdata::SampleRegion().region.lighting;
        const auto sees = [&](float distance) {
            World world;
            const EntityID scavenger = AddScavenger(world, { 0.0f, 5.0f, 0.0f }, 0.0f);
            CreatePlayer(world, { 0.0f, 5.0f, distance }, 0.0f);
            Perception& perception = *world.Perceptions().Get(scavenger);
            perception.level = Awareness::Alert; // Already hunting them
            perception.awareness = 1.0f;
            CollisionWorld collision;
            collision.Rebuild(world);
            bool seen = false;
            for (int i = 0; i < 30; ++i)
            {
                world.Update(Step);
                UpdatePerception(world, collision, Step, &fog);
                seen = seen || Of(world, scavenger).seesTarget;
            }
            return seen;
        };
        CHECK(sees(30.0f));
        CHECK(!sees(110.0f)); // In plain view, but lost in the fog
        CHECK(SpotRate(Senses(), 40.0f, 0.0f, 1.0f, 2.0f, 0.0f, 0.5f) < SpotRate(Senses(), 40.0f, 0.0f, 1.0f, 2.0f, 0.0f) * 0.6f);
        CHECK(SpotRate(Senses(), 40.0f, 0.0f, 1.0f, 2.0f, 0.0f, Senses().minClarity * 0.9f) == 0.0f);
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
        CHECK(Vector3Distance(Of(world, scavenger).known.position, { 0.0f, 0.0f, 1.0f }) < 1.0f);

        // Nothing more: it calms down.
        Watch(world, collision, 15.0f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Unaware && !Of(world, scavenger).knowsWhere);

        // Somebody else's noise (another scavenger's door): ignored.
        world.EmitNoise(NoiseKind::Door, { 0.0f, 0.0f, 1.0f }, 15.0f, world.CreateEntity());
        Watch(world, collision, 0.2f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Unaware);

        // A gunshot 300 m off is heard, and no more: uneasy, not knowing where to go.
        world.EmitNoise(NoiseKind::Gunshot, { 0.0f, 1.6f, 300.0f }, 700.0f, player);
        Watch(world, collision, 0.2f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Suspicious && !Of(world, scavenger).knowsWhere);

        // One 150 m off: alerted, knowing roughly where.
        world.EmitNoise(NoiseKind::Gunshot, { 0.0f, 1.6f, 150.0f }, 700.0f, player);
        Watch(world, collision, 0.2f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Alert && Of(world, scavenger).knowsWhere);
        CHECK(Vector3Distance(Of(world, scavenger).known.position, { 0.0f, 1.6f, 150.0f }) <= Senses().heardError * 150.0f + 1.0f);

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
        CHECK(Vector3Distance(Of(world, scavenger).known.position, { 20.0f, 0.0f, 0.0f }) < Senses().heardError * 20.0f);
    }
}

namespace game
{
    TEST_CASE(ScavengersCanBeMadeToForgetThePlayer)
    {
        World world;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 150.0f }, 0.0f);
        const EntityID scavenger = AddScavenger(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        CollisionWorld collision;
        collision.Rebuild(world);
        world.EmitNoise(NoiseKind::Gunshot, { 0.0f, 1.6f, 150.0f }, 700.0f, player);
        Watch(world, collision, 0.2f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Alert);

        ForgetPlayer(world);
        Watch(world, collision, 0.2f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Unaware && !Of(world, scavenger).knowsWhere);

        // It still hears what comes after.
        world.EmitNoise(NoiseKind::Gunshot, { 0.0f, 1.6f, 150.0f }, 700.0f, player);
        Watch(world, collision, 0.2f, [] { return false; });
        CHECK(Of(world, scavenger).level == Awareness::Alert);
    }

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
