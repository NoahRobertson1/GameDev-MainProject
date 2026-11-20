#include "TestFramework.h"

#include "ai/Director.h"
#include "ai/Perception.h"
#include "health/BodyHealth.h"
#include "world/EntityFactory.h"
#include "world/World.h"

#include <raymath.h>

#include <cmath>
#include <cstddef>

namespace game
{
    namespace
    {
        constexpr float Step = 1.0f / 60.0f;

        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        // One step of the world with the Director looking on.
        void Tick(World& world)
        {
            world.Update(Step);
            UpdateDirector(world);
        }

        std::size_t Count(const World& world, WorldEventType type)
        {
            std::size_t count = 0;
            for (const WorldEvent& event : world.WorldEvents())
            {
                count += event.type == type ? 1 : 0;
            }
            return count;
        }
    }

    TEST_CASE(DirectorRecordsWhatIsHeardOnce)
    {
        World world;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        Tick(world);
        CHECK(world.WorldEvents().empty());

        world.EmitNoise(NoiseKind::Gunshot, { 1.0f, 1.6f, 2.0f }, 700.0f, player);
        world.EmitNoise(NoiseKind::BulletImpact, { 50.0f, 0.0f, 2.0f }, 20.0f, player); // Part of the shot
        world.EmitNoise(NoiseKind::Door, { 5.0f, 0.0f, 5.0f }, 15.0f, player);
        world.EmitNoise(NoiseKind::Gunshot, { 9.0f, 0.0f, 9.0f }, 700.0f); // Nobody's: not recorded
        Tick(world);
        Tick(world); // Looked at again: nothing new
        CHECK(world.WorldEvents().size() == 2);
        const WorldEvent* shot = LatestEvent(world, WorldEventType::Gunshot);
        CHECK(shot != nullptr && shot->source == player && Near(shot->radius, 700.0f) && Near(shot->location.x, 1.0f));
        CHECK(LatestEvent(world, WorldEventType::DoorOpened) != nullptr && LatestEvent(world, WorldEventType::PlayerSighted) == nullptr);
        CHECK(ToString(WorldEventType::Gunshot) == "gunshot");
    }

    TEST_CASE(DirectorFollowsAWalkAsOneEvent)
    {
        World world;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        for (int step = 0; step < 20; ++step)
        {
            world.EmitNoise(NoiseKind::Footstep, { static_cast<float>(step) * 0.8f, 0.0f, 0.0f }, step == 10 ? 30.0f : 12.0f, player);
            for (int i = 0; i < 30; ++i)
            {
                Tick(world);
            }
        }
        CHECK(Count(world, WorldEventType::Footstep) == 1);
        const WorldEvent* walk = LatestEvent(world, WorldEventType::Footstep);
        CHECK(walk != nullptr && Near(walk->location.x, 19.0f * 0.8f) && Near(walk->radius, 30.0f)); // Where they got to; as loud as it got

        // After standing a while, or from somewhere else altogether, it is another walk.
        for (int i = 0; i < 400; ++i)
        {
            Tick(world);
        }
        world.EmitNoise(NoiseKind::Footstep, { 16.0f, 0.0f, 0.0f }, 12.0f, player);
        Tick(world);
        CHECK(Count(world, WorldEventType::Footstep) == 2);
        world.EmitNoise(NoiseKind::Footstep, { 100.0f, 0.0f, 0.0f }, 12.0f, player);
        Tick(world);
        Tick(world);
        CHECK(Count(world, WorldEventType::Footstep) == 3);
    }

    TEST_CASE(DirectorRecordsDeathsAndSightings)
    {
        World world;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 10.0f }, 0.0f);
        const EntityID scavenger = world.CreateEntity();
        world.Transforms().Set(scavenger, Transform{ { 3.0f, 0.0f, 0.0f } });
        world.BodyHealths().Set(scavenger, MakeBodyHealth(HealthDefinitions{}));
        world.BodyHealths().Set(player, MakeBodyHealth(HealthDefinitions{}));
        world.Perceptions().Set(scavenger, Perception{});
        Tick(world);
        CHECK(world.WorldEvents().empty());

        // Making the player out: once each time it does, not every step it still can.
        Perception& perception = *world.Perceptions().Get(scavenger);
        perception.seesTarget = true;
        Tick(world);
        CHECK(Count(world, WorldEventType::PlayerSighted) == 0); // Seeing something, not yet sure what
        perception.level = Awareness::Alert;
        Tick(world);
        Tick(world);
        CHECK(Count(world, WorldEventType::PlayerSighted) == 1);
        const WorldEvent* sighting = LatestEvent(world, WorldEventType::PlayerSighted);
        CHECK(sighting != nullptr && sighting->source == scavenger && sighting->subject == player && Near(sighting->location.z, 10.0f));
        perception.seesTarget = false; // Lost for a moment and found again: the same sighting
        Tick(world);
        perception.seesTarget = true;
        Tick(world);
        CHECK(Count(world, WorldEventType::PlayerSighted) == 1);
        perception.seesTarget = false; // Lost for a good while: another
        world.Update(15.0f);
        Tick(world);
        perception.seesTarget = true;
        Tick(world);
        CHECK(Count(world, WorldEventType::PlayerSighted) == 2);

        // Killed: by whom, where, once.
        world.BodyHealths().Get(scavenger)->dead = true;
        world.BodyHealths().Get(scavenger)->lastAttacker = player;
        Tick(world);
        Tick(world);
        CHECK(Count(world, WorldEventType::EnemyKilled) == 1);
        const WorldEvent* kill = LatestEvent(world, WorldEventType::EnemyKilled);
        CHECK(kill != nullptr && kill->source == player && kill->subject == scavenger && Near(kill->location.x, 3.0f));
        world.BodyHealths().Get(player)->dead = true;
        Tick(world);
        CHECK(Count(world, WorldEventType::PlayerKilled) == 1);

        // One that gets back up can be killed again (the practice range's).
        world.BodyHealths().Get(scavenger)->dead = false;
        Tick(world);
        world.BodyHealths().Get(scavenger)->dead = true;
        Tick(world);
        CHECK(Count(world, WorldEventType::EnemyKilled) == 2);
    }

    TEST_CASE(DirectorForgetsWhatIsOld)
    {
        World world;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        world.EmitNoise(NoiseKind::Gunshot, { 0.0f, 0.0f, 0.0f }, 700.0f, player);
        Tick(world);
        CHECK(world.WorldEvents().size() == 1);
        world.Update(static_cast<float>(World::EventMemorySeconds) + 1.0f);
        CHECK(world.WorldEvents().empty());
    }

    TEST_CASE(WhatIsKnownGetsLessSureAndTheSurerIsBelieved)
    {
        Perception perception;
        const PerceptionDefinition& rules = perception.definition;

        // Seen at 10 s, walking east: exact then, less sure by the second.
        AIInformation sight;
        sight.position = { 5.0f, 0.0f, 0.0f };
        sight.velocity = { 2.0f, 0.0f, 0.0f };
        sight.time = 10.0;
        sight.seen = true;
        sight.kind = InformationSource::Seen;
        CHECK(Learn(perception, sight, 10.0) && perception.knowsWhere);
        CHECK(Near(Uncertainty(perception.known, rules, 10.0), 0.0f) && Near(Confidence(perception.known, rules, 10.0), 1.0f));
        CHECK(Near(Uncertainty(perception.known, rules, 14.0), rules.driftSpeed * 4.0f));
        CHECK(Confidence(perception.known, rules, 14.0) < Confidence(perception.known, rules, 11.0));
        CHECK(Near(Uncertainty(perception.known, rules, 1000.0), rules.maxUncertainty)); // No worse than that

        // Expected to have kept going that way, for a few seconds.
        CHECK(Near(Expected(perception.known, rules, 11.0).x, 7.0f));
        CHECK(Near(Expected(perception.known, rules, 100.0).x, 5.0f + 2.0f * rules.leadTime));

        // Something heard a second later, 20 m unsure: what was seen is still surer.
        AIInformation heard;
        heard.position = { 40.0f, 0.0f, 0.0f };
        heard.error = 20.0f;
        heard.time = 11.0;
        CHECK(!Learn(perception, heard, 11.0) && Near(perception.known.position.x, 5.0f));
        // Half a minute on it is not: the sound is believed.
        heard.time = 40.0;
        CHECK(Learn(perception, heard, 40.0) && Near(perception.known.position.x, 40.0f) && !perception.known.seen);
        // Seeing them again always is.
        sight.time = 41.0;
        CHECK(Learn(perception, sight, 41.0) && perception.known.seen);
    }
}
