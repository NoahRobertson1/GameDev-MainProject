#include "ai/Groups.h"

#include "ai/Perception.h"
#include "core/Log.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <utility>
#include <vector>

namespace game
{
    namespace
    {
        // Told something only when it is this much surer than what they have
        // (metres), so two who know about as much don't keep correcting each other.
        constexpr float WorthTelling = 1.0f;

        GroupState StateFor(BrainState state)
        {
            switch (state)
            {
            case BrainState::Investigate: return GroupState::Investigating;
            case BrainState::Search: return GroupState::Searching;
            case BrainState::Engage:
            case BrainState::ToCover:
            case BrainState::FallBack:
            case BrainState::InCover: return GroupState::Combat;
            case BrainState::Calm:
            case BrainState::Dead: break;
            }
            return GroupState::Patrolling;
        }

        // `from` tells `to` what it knows, if that is worth telling.
        void Tell(const Perception& from, EntityID teller, Perception& to, double now)
        {
            // How alarmed it is.
            if (from.level == Awareness::Alert && from.knowsWhere && to.level != Awareness::Alert)
            {
                to.level = Awareness::Alert;
                to.awareness = 1.0f;
            }
            else if (from.level == Awareness::Suspicious && to.level == Awareness::Unaware)
            {
                to.level = Awareness::Suspicious;
                to.awareness = std::max(to.awareness, from.awareness);
            }
            // Where the player is: as it knows it, a little less exactly, and as old as it was.
            if (!from.knowsWhere || to.level == Awareness::Unaware)
            {
                return;
            }
            AIInformation told = from.known;
            told.error += to.definition.toldError;
            told.seen = false;
            told.kind = InformationSource::Told;
            told.source = teller;
            if (!to.knowsWhere || Uncertainty(told, to.definition, now) + WorthTelling <= Uncertainty(to.known, to.definition, now))
            {
                to.knowsWhere = true;
                to.known = told;
            }
        }
    }

    EntityID MakeGroup(World& world, std::string name, std::span<const EntityID> members)
    {
        const EntityID entity = world.CreateEntity();
        Group group;
        group.name = std::move(name);
        for (const EntityID member : members)
        {
            const GroupMember* already = world.GroupMembers().Get(member);
            const GroupRole role = already != nullptr ? already->role : GroupRole::Rifleman;
            world.GroupMembers().Set(member, GroupMember{ entity, role });
            group.members.push_back(member);
            if (role == GroupRole::Leader && (group.leader == InvalidEntity || world.GroupMembers().Get(group.leader)->role != GroupRole::Leader))
            {
                group.leader = member;
            }
            else if (group.leader == InvalidEntity)
            {
                group.leader = member;
            }
        }
        if (!group.members.empty())
        {
            if (const Transform* transform = world.Transforms().Get(group.members.front()))
            {
                group.home = transform->position;
                group.objective = transform->position;
                group.route.push_back(group.home);
            }
        }
        world.Groups().Set(entity, std::move(group));
        return entity;
    }

    const Group* GroupOf(const World& world, EntityID member)
    {
        const GroupMember* membership = world.GroupMembers().Get(member);
        return membership != nullptr ? world.Groups().Get(membership->group) : nullptr;
    }

    bool IsLiving(const World& world, EntityID member)
    {
        const BodyHealth* health = world.BodyHealths().Get(member);
        return world.IsAlive(member) && (health == nullptr || !health->dead) && !world.Ragdolls().Has(member);
    }

    Vector3 PlaceInGroup(const World& world, EntityID member, bool& wait)
    {
        wait = false;
        const Transform* own = world.Transforms().Get(member);
        const Group* group = GroupOf(world, member);
        const Transform* lead = group != nullptr ? world.Transforms().Get(group->leader) : nullptr;
        if (own == nullptr || group == nullptr || lead == nullptr)
        {
            return own != nullptr ? own->position : Vector3{ 0.0f, 0.0f, 0.0f };
        }
        const GroupDefinition& rules = group->definition;
        if (member == group->leader)
        {
            // Not leaving anyone behind.
            for (const EntityID other : group->members)
            {
                const Transform* at = world.Transforms().Get(other);
                if (other != member && at != nullptr && IsLiving(world, other) &&
                    Vector3Distance(at->position, lead->position) > rules.waitForDistance)
                {
                    wait = true;
                }
            }
            wait = wait || group->state == GroupState::Regrouping;
            return group->state == GroupState::Regrouping ? lead->position : group->objective;
        }
        // Its place: the living followers two abreast, row on row behind the leader, facing the way the group is going.
        int place = 0;
        for (const EntityID other : group->members)
        {
            if (other == member)
            {
                break;
            }
            place += other != group->leader && IsLiving(world, other) && RoleOf(world, other) != GroupRole::Scout ? 1 : 0;
        }
        Vector3 forward = Vector3Subtract(group->objective, lead->position);
        forward.y = 0.0f;
        if (RoleOf(world, member) == GroupRole::Scout && group->state == GroupState::Traveling)
        {
            // The scout: ahead of the leader, on the way to where they are going (no further than that).
            const float left = Vector3Length(forward);
            if (left < 1e-3f)
            {
                return group->objective;
            }
            return Vector3Add(lead->position, Vector3Scale(forward, std::min(rules.scoutLead, left) / left));
        }
        if (Vector3Length(forward) < 1.0f)
        {
            forward = Vector3Subtract(lead->position, own->position); // Nearly there: gathered round the leader
            forward.y = 0.0f;
        }
        forward = Vector3Length(forward) > 1e-3f ? Vector3Normalize(forward) : Vector3{ 0.0f, 0.0f, 1.0f };
        const Vector3 right{ -forward.z, 0.0f, forward.x };
        const float back = rules.formationSpacing * static_cast<float>(place / 2 + 1);
        const float aside = (place % 2 == 0 ? -2.0f : 2.0f);
        return Vector3Add(lead->position, Vector3Add(Vector3Scale(forward, -back), Vector3Scale(right, aside)));
    }

    GroupRole RoleOf(const World& world, EntityID member)
    {
        const GroupMember* membership = world.GroupMembers().Get(member);
        return membership != nullptr ? membership->role : GroupRole::Rifleman;
    }

    bool LeavesItToTheScout(const World& world, EntityID member)
    {
        const Group* group = GroupOf(world, member);
        if (group == nullptr || RoleOf(world, member) == GroupRole::Scout)
        {
            return false;
        }
        for (const EntityID other : group->members)
        {
            const Perception* perception = world.Perceptions().Get(other);
            if (other != member && RoleOf(world, other) == GroupRole::Scout && IsLiving(world, other) && perception != nullptr &&
                perception->level != Awareness::Unaware && perception->knowsWhere)
            {
                return true;
            }
        }
        return false;
    }

    Vector3 FlankPoint(const World& world, EntityID member, Vector3 threat)
    {
        const Transform* own = world.Transforms().Get(member);
        const Group* group = GroupOf(world, member);
        if (own == nullptr)
        {
            return threat;
        }
        const Transform* lead = group != nullptr && group->leader != member ? world.Transforms().Get(group->leader) : nullptr;
        Vector3 line = Vector3Subtract(threat, lead != nullptr ? lead->position : own->position);
        line.y = 0.0f;
        line = Vector3Length(line) > 1e-3f ? Vector3Normalize(line) : Vector3{ 0.0f, 0.0f, 1.0f };
        const Vector3 across{ -line.z, 0.0f, line.x };
        const float distance = group != nullptr ? group->definition.flankDistance : GroupDefinition{}.flankDistance;
        const Vector3 one = Vector3Add(threat, Vector3Scale(across, distance));
        const Vector3 other = Vector3Add(threat, Vector3Scale(across, -distance));
        return Vector3Distance(one, own->position) <= Vector3Distance(other, own->position) ? one : other;
    }

    void UpdateGroups(World& world, float deltaSeconds)
    {
        const double now = world.GetSimulationTime();
        world.Groups().ForEach([&](EntityID, Group& group) {
            const GroupDefinition& rules = group.definition;
            // Says what the group has turned to, when it leaves this step.
            struct Tell_
            {
                Group& group;
                GroupState before;
                std::size_t stop;
                ~Tell_()
                {
                    if (group.state != before || group.routeIndex != stop)
                    {
                        Log::Info("Group {}: {} (stop {} of {})", group.name, ToString(group.state), group.routeIndex, group.route.size());
                    }
                }
            } telling{ group, group.state, group.routeIndex };
            std::vector<EntityID> living;
            for (const EntityID member : group.members)
            {
                if (IsLiving(world, member) && world.Perceptions().Has(member))
                {
                    living.push_back(member);
                }
            }

            // Its dead: those near one when it died know of it.
            std::erase_if(group.fallen, [&](EntityID member) {
                const BodyHealth* health = world.BodyHealths().Get(member);
                return health == nullptr || !health->dead; // Got back up (a practice character)
            });
            for (const EntityID member : group.members)
            {
                const BodyHealth* health = world.BodyHealths().Get(member);
                if (health == nullptr || !health->dead || std::find(group.fallen.begin(), group.fallen.end(), member) != group.fallen.end())
                {
                    continue;
                }
                group.fallen.push_back(member);
                const Vector3 lies = BodyPosition(world, member);
                for (const EntityID other : living)
                {
                    const Transform* at = world.Transforms().Get(other);
                    if (at != nullptr && Vector3Distance(at->position, lies) <= rules.shareRadius)
                    {
                        NoticeBody(world, other, member);
                    }
                }
            }

            // Who leads: the one given the role while alive, then the next still living.
            EntityID leader = InvalidEntity;
            for (const EntityID member : living)
            {
                const GroupMember* membership = world.GroupMembers().Get(member);
                if (membership != nullptr && membership->role == GroupRole::Leader)
                {
                    leader = member;
                    break;
                }
            }
            if (leader == InvalidEntity)
            {
                // Whoever took over keeps it.
                const bool still = std::find(living.begin(), living.end(), group.leader) != living.end();
                leader = still ? group.leader : (living.empty() ? InvalidEntity : living.front());
            }
            group.leader = leader;

            // Passing it on, between those near enough to one another.
            for (const EntityID teller : living)
            {
                const Transform* at = world.Transforms().Get(teller);
                const Perception told = *world.Perceptions().Get(teller); // As it was before this round of telling
                if (at == nullptr || (told.level == Awareness::Unaware && told.bodies.empty()))
                {
                    continue;
                }
                for (const EntityID listener : living)
                {
                    const Transform* there = world.Transforms().Get(listener);
                    if (listener == teller || there == nullptr || Vector3Distance(at->position, there->position) > rules.shareRadius)
                    {
                        continue;
                    }
                    Perception& hears = *world.Perceptions().Get(listener);
                    // Who is dead (the alarm at it comes with the rest).
                    for (const EntityID body : told.bodies)
                    {
                        if (body != listener && std::find(hears.bodies.begin(), hears.bodies.end(), body) == hears.bodies.end())
                        {
                            hears.bodies.push_back(body);
                        }
                    }
                    if (told.level != Awareness::Unaware)
                    {
                        Tell(told, teller, hears, now);
                    }
                }
            }

            // The blackboard: the leader's.
            group.knownThreats.clear();
            if (leader == InvalidEntity)
            {
                return;
            }
            const Perception& knows = *world.Perceptions().Get(leader);
            if (knows.knowsWhere)
            {
                group.knownThreats.push_back(knows.known);
            }

            // Losses: once the leader knows of enough of them dead, the group falls back home, and stays.
            if (!group.fallenBack)
            {
                const auto lost = std::count_if(group.members.begin(), group.members.end(), [&](EntityID member) {
                    return std::find(knows.bodies.begin(), knows.bodies.end(), member) != knows.bodies.end();
                });
                if (lost > 0 && static_cast<float>(lost) >= static_cast<float>(group.members.size()) * rules.fallBackLosses)
                {
                    group.fallenBack = true;
                    group.routeIndex = 0;
                    Log::Info("Group {}: falls back ({} of {} lost)", group.name, lost, group.members.size());
                }
            }

            // What it is doing. Disturbed: whatever the worst off of them is doing.
            GroupState worst = GroupState::Patrolling;
            for (const EntityID member : living)
            {
                const Brain* brain = world.Brains().Get(member);
                const GroupState doing = brain != nullptr ? StateFor(brain->state) : GroupState::Patrolling;
                const auto rank = [](GroupState state) {
                    return state == GroupState::Combat ? 3 : state == GroupState::Searching ? 2 : state == GroupState::Investigating ? 1 : 0;
                };
                worst = rank(doing) > rank(worst) ? doing : worst;
            }
            if (worst != GroupState::Patrolling)
            {
                group.state = group.fallenBack ? GroupState::FallingBack : worst;
                group.disturbed = true;
                return;
            }
            const Transform* lead = world.Transforms().Get(leader);
            if (lead == nullptr)
            {
                return;
            }
            if (std::exchange(group.disturbed, false))
            {
                // All calm again: back together first (a group of one is already).
                group.state = GroupState::Regrouping;
                group.regrouping = 0.0f;
            }
            if (group.route.empty())
            {
                group.route.push_back(group.home);
            }
            group.routeIndex = std::min(group.routeIndex, group.route.size() - 1);
            switch (group.state)
            {
            case GroupState::Regrouping:
            {
                group.regrouping += deltaSeconds;
                bool together = true;
                for (const EntityID member : living)
                {
                    together = together && Vector3Distance(world.Transforms().Get(member)->position, lead->position) <= rules.regroupRadius;
                }
                if (together || group.regrouping >= rules.regroupTime)
                {
                    // Back to what it was doing: on to where it was going, or staying where it had stopped.
                    group.objective = group.route[group.routeIndex];
                    const bool there = Vector3Distance(lead->position, group.objective) <= rules.arriveRadius + rules.stopRadius;
                    group.state = there ? GroupState::Patrolling : GroupState::Traveling;
                }
                break;
            }
            case GroupState::Traveling:
                group.objective = group.route[group.routeIndex];
                if (Vector3Distance(lead->position, group.objective) <= rules.arriveRadius)
                {
                    group.state = GroupState::Patrolling;
                    group.waitLeft = group.routeIndex == 0 ? rules.homeWait : (group.stopWait >= 0.0f ? group.stopWait : rules.stopWait);
                }
                break;
            default:
                // Staying a while where it is, then on to the next stop.
                group.state = GroupState::Patrolling;
                group.objective = group.route[group.routeIndex];
                if (group.route.size() > 1 && !group.fallenBack)
                {
                    group.waitLeft -= deltaSeconds;
                    if (group.waitLeft <= 0.0f)
                    {
                        group.routeIndex = (group.routeIndex + 1) % group.route.size();
                        group.objective = group.route[group.routeIndex];
                        group.state = GroupState::Traveling;
                    }
                }
                break;
            }
        });
    }
}
