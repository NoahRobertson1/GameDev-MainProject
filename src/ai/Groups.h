#pragma once

#include "data/EnemyData.h"
#include "world/Components.h"
#include "world/Entity.h"

#include <span>
#include <string>

namespace game
{
    class World;

    // Makes a group of these scavengers (the region builder does the same
    // for a location's): the first leads unless one has the leader's role
    // already. Returns the group's entity.
    EntityID MakeGroup(World& world, std::string name, std::span<const EntityID> members);

    // The group a scavenger belongs to (nullptr: none).
    const Group* GroupOf(const World& world, EntityID member);
    // Whether a member is still alive.
    bool IsLiving(const World& world, EntityID member);

    // One simulation step of every group (call after UpdatePerception):
    //  - who leads: the one given the role while alive, then the next
    //    still living;
    //  - passing it on: a member within the group's shareRadius of
    //    another tells them what it knows of where the player is, when it
    //    knows better (they get it a little less exactly, and no fresher
    //    than it was), and they become as alarmed as it is;
    //  - the blackboard: what the group knows and is doing are the
    //    leader's.
    //  - what it is doing: while any member is looking into something,
    //    fighting or searching, that (the worst of them); once all are calm
    //    again, regrouping on the leader; then back to its round: staying
    //    a while where it is, and travelling on to the next stop.
    // Nothing here reads where the player really is. What each member does
    // about the group's state is ai/Behaviour's.
    void UpdateGroups(World& world, float deltaSeconds);

    // Where a member walks while its group travels or regroups: the leader
    // to the objective (travelling; regrouping, it waits where it is), the
    // others to their places in a column behind the leader. `wait` is set
    // when the leader should stand until the others have caught up.
    // The scout walks ahead of the leader instead.
    Vector3 PlaceInGroup(const World& world, EntityID member, bool& wait);

    // A member's role (rifleman if it is in no group).
    GroupRole RoleOf(const World& world, EntityID member);

    // Whether a member that has only been told of something suspicious
    // leaves it to the group's scout to look into: it is not the scout, and
    // a living scout of its group has been told too.
    bool LeavesItToTheScout(const World& world, EntityID member);

    // Where a flanker goes in a fight: off to one side of where the player
    // is thought to be (`threat`), flankDistance from them, on whichever
    // side is nearer to it. Sideways is across the line from the rest of
    // the group (its leader) to the threat.
    Vector3 FlankPoint(const World& world, EntityID member, Vector3 threat);
}
