#include "TestFramework.h"
#include "SampleRegion.h"

#include "ai/EnemyLoader.h"
#include "ai/Groups.h"
#include "ai/Perception.h"
#include "health/BodyHealth.h"
#include "world/RegionBuilder.h"
#include "world/RegionLoader.h"
#include "world/Events.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

namespace game
{
    namespace
    {
        constexpr float Step = 1.0f / 60.0f;

        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        // A scavenger standing at `at`, with senses and a brain.
        EntityID AddMember(World& world, Vector3 at, GroupRole role = GroupRole::Rifleman)
        {
            const EntityID member = world.CreateEntity();
            world.Transforms().Set(member, Transform{ at });
            world.Perceptions().Set(member, Perception{});
            world.Brains().Set(member, Brain{});
            world.BodyHealths().Set(member, MakeBodyHealth(HealthDefinitions{}));
            world.GroupMembers().Set(member, GroupMember{ InvalidEntity, role });
            return member;
        }

        // It has just seen the player at `where`.
        void Sees(World& world, EntityID member, Vector3 where)
        {
            Perception& perception = *world.Perceptions().Get(member);
            perception.level = Awareness::Alert;
            perception.awareness = 1.0f;
            AIInformation sight;
            sight.position = where;
            sight.time = world.GetSimulationTime();
            sight.seen = true;
            sight.kind = InformationSource::Seen;
            Learn(perception, sight, sight.time);
        }
    }

    TEST_CASE(GroupsAreLedByTheLeaderThenTheNextStillLiving)
    {
        World world;
        const EntityID first = AddMember(world, { 0.0f, 0.0f, 0.0f });
        const EntityID named = AddMember(world, { 2.0f, 0.0f, 0.0f }, GroupRole::Leader);
        const EntityID third = AddMember(world, { 4.0f, 0.0f, 0.0f });
        const EntityID members[]{ first, named, third };
        const EntityID entity = MakeGroup(world, "three", members);
        const Group& group = *world.Groups().Get(entity);
        CHECK(group.leader == named && group.members.size() == 3 && GroupOf(world, third) == &group);
        CHECK(world.GroupMembers().Get(named)->role == GroupRole::Leader && world.GroupMembers().Get(first)->group == entity);

        world.BodyHealths().Get(named)->dead = true;
        UpdateGroups(world, Step);
        CHECK(group.leader == first && !IsLiving(world, named)); // The next still living
        world.BodyHealths().Get(third)->dead = true;
        UpdateGroups(world, Step);
        CHECK(group.leader == first); // Whoever took over keeps it
        world.BodyHealths().Get(first)->dead = true;
        UpdateGroups(world, Step);
        CHECK(group.leader == InvalidEntity && group.knownThreats.empty());

        // With no leader named, the first placed leads.
        const EntityID a = AddMember(world, { 0.0f, 0.0f, 50.0f });
        const EntityID b = AddMember(world, { 2.0f, 0.0f, 50.0f });
        const EntityID pair[]{ a, b };
        CHECK(world.Groups().Get(MakeGroup(world, "pair", pair))->leader == a);
    }

    TEST_CASE(MembersNearOneAnotherPassOnWhatTheyKnow)
    {
        World world;
        const EntityID leader = AddMember(world, { 0.0f, 0.0f, 0.0f }, GroupRole::Leader);
        const EntityID seer = AddMember(world, { 20.0f, 0.0f, 0.0f });
        const EntityID far = AddMember(world, { 60.0f, 0.0f, 0.0f });
        const EntityID members[]{ leader, seer, far };
        const EntityID entity = MakeGroup(world, "three", members);
        const EntityID stranger = AddMember(world, { 21.0f, 0.0f, 0.0f });
        const EntityID alone[]{ stranger };
        MakeGroup(world, "other", alone);
        world.Update(10.0f);

        UpdateGroups(world, Step);
        CHECK(world.Perceptions().Get(leader)->level == Awareness::Unaware && world.Groups().Get(entity)->knownThreats.empty());

        // One sees the player: the leader, 20 m off, is told; nearly as well as it knows.
        Sees(world, seer, { 30.0f, 0.0f, 40.0f });
        UpdateGroups(world, Step);
        const Perception& told = *world.Perceptions().Get(leader);
        CHECK(told.level == Awareness::Alert && told.knowsWhere && !told.known.seen);
        CHECK(told.known.kind == InformationSource::Told && told.known.source == seer);
        CHECK(Near(told.known.position.x, 30.0f) && Near(told.known.error, told.definition.toldError));
        CHECK(Near(Uncertainty(told.known, told.definition, world.GetSimulationTime()), told.definition.toldError));

        // The one 40 m from anyone who knows is not, nor the stranger standing right there.
        CHECK(world.Perceptions().Get(far)->level == Awareness::Unaware);
        CHECK(world.Perceptions().Get(stranger)->level == Awareness::Unaware);

        // The group's blackboard is what its leader knows.
        const Group& group = *world.Groups().Get(entity);
        CHECK(group.knownThreats.size() == 1 && Near(group.knownThreats[0].position.z, 40.0f));

        // Passed on, it is no fresher than it was, and what one knows better is not overwritten.
        world.Update(20.0f);
        UpdateGroups(world, Step);
        CHECK(Near(static_cast<float>(told.known.time), 10.0f)); // Still as old as when it was seen
        Sees(world, leader, { -5.0f, 0.0f, -5.0f });
        UpdateGroups(world, Step);
        CHECK(told.known.seen && Near(told.known.position.x, -5.0f));
        CHECK(Near(world.Perceptions().Get(seer)->known.position.x, -5.0f)); // And now the leader tells the other

        // Walking within reach, the far one hears it too (from whoever is near).
        world.Transforms().Get(far)->position = { 40.0f, 0.0f, 0.0f };
        UpdateGroups(world, Step);
        CHECK(world.Perceptions().Get(far)->level == Awareness::Alert && world.Perceptions().Get(far)->known.kind == InformationSource::Told);

        // Being only suspicious is passed on as suspicion, with nothing known of where yet.
        World quiet;
        const EntityID uneasy = AddMember(quiet, { 0.0f, 0.0f, 0.0f });
        const EntityID calm = AddMember(quiet, { 5.0f, 0.0f, 0.0f });
        const EntityID two[]{ uneasy, calm };
        MakeGroup(quiet, "two", two);
        quiet.Perceptions().Get(uneasy)->level = Awareness::Suspicious;
        quiet.Perceptions().Get(uneasy)->awareness = 0.5f;
        UpdateGroups(quiet, Step);
        CHECK(quiet.Perceptions().Get(calm)->level == Awareness::Suspicious && !quiet.Perceptions().Get(calm)->knowsWhere);

        // The dead tell no one what they knew (though one dying beside you is alarming enough).
        World grave;
        const EntityID gone = AddMember(grave, { 0.0f, 0.0f, 0.0f });
        const EntityID left = AddMember(grave, { 5.0f, 0.0f, 0.0f });
        const EntityID last[]{ gone, left };
        MakeGroup(grave, "two", last);
        Sees(grave, gone, { 9.0f, 0.0f, 9.0f });
        grave.BodyHealths().Get(gone)->dead = true;
        UpdateGroups(grave, Step);
        CHECK(grave.Perceptions().Get(left)->known.kind != InformationSource::Told);
    }

    TEST_CASE(ThoseNearADyingMemberKnowOfItAndTellTheOthers)
    {
        World world;
        const EntityID leader = AddMember(world, { 0.0f, 0.0f, 0.0f }, GroupRole::Leader);
        const EntityID victim = AddMember(world, { 10.0f, 0.0f, 0.0f });
        const EntityID near = AddMember(world, { 20.0f, 0.0f, 0.0f });
        const EntityID far = AddMember(world, { 80.0f, 0.0f, 0.0f });
        const EntityID members[]{ leader, victim, near, far };
        Group& group = *world.Groups().Get(MakeGroup(world, "four", members));
        world.Update(5.0f);
        world.BodyHealths().Get(victim)->dead = true;
        UpdateGroups(world, Step);

        // Those within reach of where it fell know, and are alarmed: the player is somewhere about.
        const Perception& knows = *world.Perceptions().Get(near);
        CHECK(knows.bodies.size() == 1 && knows.bodies[0] == victim);
        CHECK(knows.level == Awareness::Alert && knows.knowsWhere && knows.known.kind == InformationSource::Found);
        CHECK(Near(knows.known.error, knows.definition.bodyError) && knows.known.source == victim);
        CHECK(Vector3Distance(knows.known.position, { 10.0f, 0.0f, 0.0f }) <= knows.definition.bodyError + 0.5f);
        CHECK(world.Perceptions().Get(leader)->bodies.size() == 1);
        CHECK(group.fallen.size() == 1 && !group.fallenBack); // One of four: not enough to fall back

        // The Director has it down as a body discovered, once for each who found out for themselves.
        int found = 0;
        for (const WorldEvent& event : world.WorldEvents())
        {
            found += event.type == WorldEventType::BodyDiscovered && event.subject == victim ? 1 : 0;
        }
        CHECK(found == 2);

        // The one far off knows nothing of it till it is near someone who does.
        CHECK(world.Perceptions().Get(far)->bodies.empty() && world.Perceptions().Get(far)->level == Awareness::Unaware);
        world.Transforms().Get(far)->position = { 40.0f, 0.0f, 0.0f };
        UpdateGroups(world, Step);
        CHECK(world.Perceptions().Get(far)->bodies.size() == 1 && world.Perceptions().Get(far)->level == Awareness::Alert);
        CHECK(world.Perceptions().Get(far)->known.kind == InformationSource::Told);

        // Known once: nobody is alarmed by the same body again.
        world.Perceptions().Get(near)->level = Awareness::Unaware;
        world.Perceptions().Get(near)->knowsWhere = false;
        CHECK(!NoticeBody(world, near, victim));
        CHECK(world.Perceptions().Get(near)->level == Awareness::Unaware);
    }

    TEST_CASE(AGroupThatLosesHalfFallsBackHomeAndStaysThere)
    {
        World world;
        const EntityID leader = AddMember(world, { 100.0f, 0.0f, 0.0f }, GroupRole::Leader);
        const EntityID second = AddMember(world, { 104.0f, 0.0f, 0.0f });
        const EntityID third = AddMember(world, { 108.0f, 0.0f, 0.0f });
        const EntityID fourth = AddMember(world, { 200.0f, 0.0f, 0.0f }); // Off on its own
        const EntityID members[]{ leader, second, third, fourth };
        Group& group = *world.Groups().Get(MakeGroup(world, "four", members));
        group.home = { 0.0f, 0.0f, 0.0f };
        group.route = { { 0.0f, 0.0f, 0.0f }, { 100.0f, 0.0f, 0.0f } };
        group.routeIndex = 1;
        group.waitLeft = 1000.0f;

        // One lost: it carries on. One more that the leader does not know of: still.
        world.BodyHealths().Get(second)->dead = true;
        UpdateGroups(world, Step);
        CHECK(!group.fallenBack);
        world.BodyHealths().Get(fourth)->dead = true;
        UpdateGroups(world, Step);
        CHECK(group.fallen.size() == 2 && !group.fallenBack); // Half are dead, but he only knows of one

        // A second he does know of: half the group. It falls back.
        world.BodyHealths().Get(third)->dead = true;
        world.Brains().Get(leader)->state = BrainState::InCover;
        UpdateGroups(world, Step);
        CHECK(group.fallenBack && group.routeIndex == 0 && group.state == GroupState::FallingBack);

        // Calm again, it goes home and stays: no more rounds.
        world.Brains().Get(leader)->state = BrainState::Calm;
        world.Perceptions().Get(leader)->level = Awareness::Unaware;
        UpdateGroups(world, Step);
        UpdateGroups(world, Step);
        CHECK(group.state == GroupState::Traveling && Near(group.objective.x, 0.0f));
        world.Transforms().Get(leader)->position = { 1.0f, 0.0f, 0.0f };
        for (int i = 0; i < static_cast<int>((group.definition.homeWait + 30.0f) * 60.0f); ++i)
        {
            UpdateGroups(world, Step);
        }
        CHECK(group.state == GroupState::Patrolling && group.routeIndex == 0);

        CHECK(group.leader == leader && group.fallenBack); // Once fallen back, it stays so
    }

    TEST_CASE(GroupsRegroupOnTheLeaderBeforeCarryingOn)
    {
        World world;
        const EntityID leader = AddMember(world, { 0.0f, 0.0f, 0.0f }, GroupRole::Leader);
        const EntityID strayed = AddMember(world, { 30.0f, 0.0f, 0.0f });
        const EntityID members[]{ leader, strayed };
        Group& group = *world.Groups().Get(MakeGroup(world, "two", members));
        group.route = { { 0.0f, 0.0f, 0.0f }, { 100.0f, 0.0f, 0.0f } };
        group.routeIndex = 1;
        group.state = GroupState::Traveling;
        group.objective = group.route[1];

        // One of them fighting: so is the group, whatever its leader is doing.
        world.Brains().Get(strayed)->state = BrainState::InCover;
        UpdateGroups(world, Step);
        CHECK(group.state == GroupState::Combat && group.disturbed);
        world.Brains().Get(leader)->state = BrainState::Search;
        UpdateGroups(world, Step);
        CHECK(group.state == GroupState::Combat); // The worst of them

        // All calm again, but apart: regrouping, the leader waiting where he is, the other coming to him.
        world.Brains().Get(strayed)->state = BrainState::Calm;
        world.Brains().Get(leader)->state = BrainState::Calm;
        UpdateGroups(world, Step);
        CHECK(group.state == GroupState::Regrouping && !group.disturbed);
        bool wait = false;
        CHECK(Near(PlaceInGroup(world, leader, wait).x, 0.0f) && wait);
        const Vector3 place = PlaceInGroup(world, strayed, wait);
        CHECK(!wait && Vector3Distance(place, { 0.0f, 0.0f, 0.0f }) < 5.0f);

        // Together: on to where it was going, the leader ahead and the other behind him.
        world.Transforms().Get(strayed)->position = { 6.0f, 0.0f, 0.0f };
        UpdateGroups(world, Step);
        CHECK(group.state == GroupState::Traveling && group.routeIndex == 1 && Near(group.objective.x, 100.0f));
        CHECK(Near(PlaceInGroup(world, leader, wait).x, 100.0f) && !wait);
        CHECK(PlaceInGroup(world, strayed, wait).x < -1.0f); // Behind him, away from the objective

        // Left too far behind, the leader waits.
        world.Transforms().Get(strayed)->position = { -40.0f, 0.0f, 0.0f };
        PlaceInGroup(world, leader, wait);
        CHECK(wait);

        // If they never do come together, it carries on after a while regardless.
        group.state = GroupState::Regrouping;
        group.regrouping = 0.0f;
        world.Transforms().Get(strayed)->position = { 30.0f, 0.0f, 0.0f };
        for (int i = 0; i < static_cast<int>(group.definition.regroupTime * 60.0f) + 2 && group.state == GroupState::Regrouping; ++i)
        {
            UpdateGroups(world, Step);
        }
        CHECK(group.state == GroupState::Traveling);

        // A group with nowhere to go stays home.
        const EntityID one = AddMember(world, { 0.0f, 0.0f, 200.0f });
        const EntityID alone[]{ one };
        Group& stays = *world.Groups().Get(MakeGroup(world, "one", alone));
        for (int i = 0; i < 600; ++i)
        {
            UpdateGroups(world, Step);
        }
        CHECK(stays.state == GroupState::Patrolling && stays.routeIndex == 0);
    }

    TEST_CASE(ScoutsGoAheadAndLookIntoThingsAndFlankersGoRoundTheSide)
    {
        World world;
        const EntityID leader = AddMember(world, { 0.0f, 0.0f, 0.0f }, GroupRole::Leader);
        const EntityID scout = AddMember(world, { 2.0f, 0.0f, 0.0f }, GroupRole::Scout);
        const EntityID rifleman = AddMember(world, { -2.0f, 0.0f, 0.0f });
        const EntityID flanker = AddMember(world, { 0.0f, 0.0f, -3.0f }, GroupRole::Flanker);
        const EntityID members[]{ leader, scout, rifleman, flanker };
        Group& group = *world.Groups().Get(MakeGroup(world, "four", members));
        CHECK(RoleOf(world, scout) == GroupRole::Scout && RoleOf(world, rifleman) == GroupRole::Rifleman);
        CHECK(RoleOf(world, world.CreateEntity()) == GroupRole::Rifleman);

        // Travelling north: the scout ahead of the leader, the other two side by side behind him.
        group.state = GroupState::Traveling;
        group.objective = { 0.0f, 0.0f, 100.0f };
        bool wait = false;
        const Vector3 ahead = PlaceInGroup(world, scout, wait);
        CHECK(Near(ahead.z, group.definition.scoutLead) && Near(ahead.x, 0.0f));
        const Vector3 one = PlaceInGroup(world, rifleman, wait);
        const Vector3 other = PlaceInGroup(world, flanker, wait);
        CHECK(Near(one.z, -group.definition.formationSpacing) && Near(other.z, -group.definition.formationSpacing));
        CHECK(one.x * other.x < 0.0f); // Either side
        // Nearly there, the scout goes no further than where they are going.
        group.objective = { 0.0f, 0.0f, 5.0f };
        CHECK(Near(PlaceInGroup(world, scout, wait).z, 5.0f));

        // Told of something: the others leave it to the scout, once he has been told too.
        CHECK(!LeavesItToTheScout(world, rifleman)); // He knows nothing yet
        Perception& told = *world.Perceptions().Get(scout);
        told.level = Awareness::Suspicious;
        told.knowsWhere = true;
        CHECK(LeavesItToTheScout(world, rifleman) && LeavesItToTheScout(world, leader));
        CHECK(!LeavesItToTheScout(world, scout)); // It is his to look into
        world.BodyHealths().Get(scout)->dead = true;
        CHECK(!LeavesItToTheScout(world, rifleman)); // With no scout, they go themselves

        // The flanker's way round: off to the side of where the player is thought to be, across
        // the line from the leader to them, on the side nearer to him.
        const Vector3 threat{ 0.0f, 0.0f, 60.0f };
        world.Transforms().Get(flanker)->position = { 8.0f, 0.0f, 0.0f };
        const Vector3 right = FlankPoint(world, flanker, threat);
        CHECK(Near(right.z, 60.0f) && Near(std::fabs(right.x), group.definition.flankDistance));
        world.Transforms().Get(flanker)->position = { -8.0f, 0.0f, 0.0f };
        const Vector3 left = FlankPoint(world, flanker, threat);
        CHECK(Near(left.x, -right.x) && Near(left.z, 60.0f)); // The other side, from over there
    }

    TEST_CASE(SampleRegionHasACampGroupOfFourAndAFarmhousePair)
    {
        const auto& data = testdata::SampleRegion();
        World world;
        BuildRegion(world, data.region, data.catalogue, data.terrain);
        CHECK(world.Groups().Size() == 5); // The camp, the farmhouse, the petrol station, the checkpoint, the logging camp
        world.Groups().ForEach([&](EntityID entity, const Group& group) {
            CHECK(world.StableIds().Has(entity));
            CHECK(group.leader != InvalidEntity && world.Brains().Has(group.leader));
            for (const EntityID member : group.members)
            {
                CHECK(world.GroupMembers().Get(member)->group == entity);
            }
            if (group.name == "forest_camp")
            {
                CHECK(group.members.size() == 4);
                int leaders = 0;
                int scouts = 0;
                int flankers = 0;
                for (const EntityID member : group.members)
                {
                    const GroupRole role = world.GroupMembers().Get(member)->role;
                    leaders += role == GroupRole::Leader ? 1 : 0;
                    scouts += role == GroupRole::Scout ? 1 : 0;
                    flankers += role == GroupRole::Flanker ? 1 : 0;
                }
                CHECK(leaders == 1 && scouts == 1 && flankers == 1);
                CHECK(world.GroupMembers().Get(group.leader)->role == GroupRole::Leader);
            }
            else if (group.name == "farmhouse" || group.name == "gas_station")
            {
                CHECK(group.members.size() == 2);
            }
            else if (group.name == "checkpoint")
            {
                CHECK(group.members.size() == 6);
            }
            else
            {
                CHECK(group.name == "logging_camp" && group.members.size() == 3);
            }
        });

        // The file says how near they must be, and a role must be one there is.
        LoadMessages messages;
        const auto enemies = LoadEnemyDefinitions(data.dataRoot, "enemies.json", messages);
        CHECK(enemies && enemies->group.shareRadius > 5.0f && messages.warnings.empty());

        // The groups keep far enough apart that shooting at one does not bring the next: nobody of one group stands
        // within a gunshot's alerting range (and some to spare, for a fight that moves about) of anybody of another.
        if (enemies)
        {
            float nearest = 1.0e9f;
            world.GroupMembers().ForEach([&](EntityID one, const GroupMember& first) {
                world.GroupMembers().ForEach([&](EntityID other, const GroupMember& second) {
                    if (first.group != second.group)
                    {
                        nearest = std::min(nearest, Vector3Distance(world.Transforms().Get(one)->position,
                                                                    world.Transforms().Get(other)->position));
                    }
                });
            });
            std::printf("groups: the nearest two of different groups stand %.0f m apart (a shot alerts within %.0f m)\n", nearest,
                        enemies->perception.gunshotAlertRange);
            CHECK(nearest > enemies->perception.gunshotAlertRange + 30.0f);
        }
        LoadMessages bad;
        CHECK(!ParseLocation(R"({ "name": "Camp", "objects": [
            { "type": "character", "model": "scavenger_a", "position": [ 0, 0, 0 ], "enemy": true, "role": "cook" } ] })", "camp.json", bad));
        GroupRole role = GroupRole::Rifleman;
        CHECK(GroupRoleFromString("flanker", role) && role == GroupRole::Flanker && ToString(GroupRole::Scout) == "scout");
        CHECK(ToString(GroupState::Combat) == "fighting");
    }
}
