#include "TestFramework.h"
#include "SampleRegion.h"

#include "interaction/Interaction.h"
#include "navigation/NavAgent.h"
#include "navigation/NavGrid.h"
#include "world/CollisionWorld.h"
#include "world/RegionBuilder.h"
#include "world/World.h"

#include <raymath.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

namespace game
{
    namespace
    {
        constexpr float Step = 1.0f / 60.0f;

        EntityID AddBox(World& world, Vector3 centre, Vector3 size)
        {
            const EntityID box = world.CreateEntity();
            world.Transforms().Set(box, Transform{ centre });
            world.Colliders().Set(box, Collider{ ColliderShape::Box, size });
            return box;
        }

        // A closed door 1.2 m wide across the gap from (x, z) along +X.
        EntityID AddDoor(World& world, Vector3 hinge)
        {
            const Vector3 size{ 1.2f, 2.2f, 0.08f };
            const EntityID door = world.CreateEntity();
            world.Transforms().Set(door, Transform{ { hinge.x, hinge.y + size.y * 0.5f, hinge.z } });
            Collider collider{ ColliderShape::Box, size, { size.x * 0.5f, 0.0f, 0.0f } };
            collider.movable = true;
            world.Colliders().Set(door, collider);
            world.Interactables().Set(door, Interactable{ InteractionKind::Door });
            world.Doors().Set(door, Door{});
            return door;
        }

        // A person who finds their own way, standing at `feet`.
        EntityID AddWalker(World& world, Vector3 feet)
        {
            const EntityID person = world.CreateEntity();
            world.Transforms().Set(person, Transform{ feet });
            world.Characters().Set(person, CharacterBody{});
            world.NavAgents().Set(person, NavAgent{});
            return person;
        }

        float PathLength(const std::vector<Vector3>& path)
        {
            float length = 0.0f;
            for (std::size_t i = 1; i < path.size(); ++i)
            {
                length += Vector2Distance({ path[i - 1].x, path[i - 1].z }, { path[i].x, path[i].z });
            }
            return length;
        }

        // Runs the walkers (and doors) for up to `seconds`, until `done` says so.
        template <typename Done>
        float Walk(World& world, const NavGrid& grid, const CollisionWorld& collision, float seconds, Done done)
        {
            const NavigationSettings settings;
            float time = 0.0f;
            while (time < seconds && !done())
            {
                UpdateInteractables(world, Step);
                const_cast<CollisionWorld&>(collision).UpdateMovable(world);
                UpdateNavAgents(world, grid, collision, settings, Step);
                time += Step;
            }
            return time;
        }
    }

    TEST_CASE(NavGridMarksWallsAndPathsGoRoundThem)
    {
        World world;
        AddBox(world, { 0.0f, 1.0f, 0.0f }, { 10.0f, 2.0f, 0.3f }); // A wall across the way, 10 m long
        CollisionWorld collision;
        collision.Rebuild(world);
        NavGrid grid;
        grid.Build(world, collision, { -10.0f, -10.0f }, { 10.0f, 10.0f }, NavigationSettings{});
        CHECK(grid.Width() == 50 && grid.Depth() == 50);
        CHECK(!grid.Walkable(grid.CellAt(0.0f, 0.0f)));
        CHECK(!grid.Walkable(grid.CellAt(2.0f, 0.3f)));   // Too close to it to stand
        CHECK(grid.Walkable(grid.CellAt(2.0f, 1.0f)));
        CHECK(grid.Walkable(grid.CellAt(6.0f, 0.0f)));    // Past its end

        const std::optional<std::vector<Vector3>> path = grid.FindPath({ 0.0f, 0.0f, -4.0f }, { 0.0f, 0.0f, 4.0f });
        CHECK(path.has_value());
        if (!path)
        {
            return;
        }
        CHECK(Vector2Distance({ path->back().x, path->back().z }, { 0.0f, 4.0f }) < 0.01f);
        const float length = PathLength(*path);
        CHECK(length > 2.0f * std::sqrt(25.0f + 16.0f) - 0.5f && length < 15.0f); // Round the end (a little wide of it), not through
        CHECK(path->size() <= 5); // Straightened: a few corners, not a cell-by-cell staircase
        for (std::size_t i = 1; i < path->size(); ++i)
        {
            CHECK(grid.StraightWalk(grid.CellAt((*path)[i - 1].x, (*path)[i - 1].z), grid.CellAt((*path)[i].x, (*path)[i].z)));
        }

        // Shut in: no way at all.
        World boxed;
        AddBox(boxed, { 0.0f, 1.0f, 3.0f }, { 6.0f, 2.0f, 0.3f });
        AddBox(boxed, { 0.0f, 1.0f, -3.0f }, { 6.0f, 2.0f, 0.3f });
        AddBox(boxed, { 3.0f, 1.0f, 0.0f }, { 0.3f, 2.0f, 6.0f });
        AddBox(boxed, { -3.0f, 1.0f, 0.0f }, { 0.3f, 2.0f, 6.0f });
        CollisionWorld walls;
        walls.Rebuild(boxed);
        NavGrid shut;
        shut.Build(boxed, walls, { -10.0f, -10.0f }, { 10.0f, 10.0f }, NavigationSettings{});
        CHECK(!shut.FindPath({ 0.0f, 0.0f, 0.0f }, { 8.0f, 0.0f, 8.0f }).has_value());
    }

    TEST_CASE(NavGridClimbsStepsButNotLedgesOrCliffs)
    {
        // A floor 0.54 m up, reached by two 18 cm steps at its front (+Z) and nowhere else.
        World world;
        AddBox(world, { 0.0f, 0.27f, 0.0f }, { 6.0f, 0.54f, 4.0f });
        AddBox(world, { 0.0f, 0.18f, 2.15f }, { 1.6f, 0.36f, 0.3f });
        AddBox(world, { 0.0f, 0.09f, 2.45f }, { 1.6f, 0.18f, 0.3f });
        CollisionWorld collision;
        collision.Rebuild(world);
        NavGrid grid;
        grid.Build(world, collision, { -10.0f, -10.0f }, { 10.0f, 10.0f }, NavigationSettings{});
        CHECK(std::fabs(grid.Height(grid.CellAt(0.0f, 0.0f)) - 0.54f) < 1e-3f); // Standing on the floor

        // From behind the floor to on top of it: round to the steps.
        const std::optional<std::vector<Vector3>> path = grid.FindPath({ 0.0f, 0.0f, -5.0f }, { 0.0f, 0.54f, 0.0f });
        CHECK(path.has_value());
        if (path)
        {
            bool viaSteps = false;
            for (const Vector3& point : *path)
            {
                viaSteps = viaSteps || (point.z > 1.9f && std::fabs(point.x) < 1.2f);
            }
            CHECK(viaSteps);
            CHECK(std::fabs(path->back().y - 0.54f) < 1e-3f);
        }

        // A cliff in the ground: never walked down, only round.
        World empty;
        CollisionWorld cliff;
        cliff.SetGround([](float x, float) { return x > 0.0f ? 3.0f : 0.0f; });
        cliff.Rebuild(empty);
        NavGrid steep;
        steep.Build(empty, cliff, { -5.0f, -5.0f }, { 5.0f, 5.0f }, NavigationSettings{});
        CHECK(!steep.FindPath({ -3.0f, 0.0f, 0.0f }, { 3.0f, 3.0f, 0.0f }).has_value());
    }

    TEST_CASE(WalkersFollowTheirPathOpenDoorsAndArrive)
    {
        // A room 6 x 6 m with one closed door in its south wall (z = -3), and a walker inside.
        World world;
        AddBox(world, { 0.0f, 1.0f, 3.0f }, { 6.3f, 2.0f, 0.3f });
        AddBox(world, { 3.0f, 1.0f, 0.0f }, { 0.3f, 2.0f, 6.0f });
        AddBox(world, { -3.0f, 1.0f, 0.0f }, { 0.3f, 2.0f, 6.0f });
        AddBox(world, { -1.95f, 1.0f, -3.0f }, { 2.1f, 2.0f, 0.3f });
        AddBox(world, { 1.95f, 1.0f, -3.0f }, { 2.1f, 2.0f, 0.3f });
        const EntityID door = AddDoor(world, { -0.6f, 0.0f, -3.0f });
        const EntityID walker = AddWalker(world, { 0.0f, 0.0f, 1.5f });
        CollisionWorld collision;
        collision.Rebuild(world);
        NavGrid grid;
        grid.Build(world, collision, { -12.0f, -12.0f }, { 12.0f, 12.0f }, NavigationSettings{});
        CHECK(grid.DoorAt(grid.CellAt(0.0f, -3.0f)) == door);
        CHECK(grid.Walkable(grid.CellAt(0.0f, -3.0f)));

        const Vector3 outside{ 0.0f, 0.0f, -8.0f };
        SendTo(world, walker, outside, false);
        const float time = Walk(world, grid, collision, 30.0f, [&] { return !world.NavAgents().Get(walker)->hasDestination; });
        const Vector3 at = world.Transforms().Get(walker)->position;
        CHECK(Vector2Distance({ at.x, at.z }, { outside.x, outside.z }) < NavigationSettings{}.arriveRadius + 0.1f);
        CHECK(world.Doors().Get(door)->open);                 // It opened the door on its way
        CHECK(time > 9.5f / NavigationSettings{}.walkSpeed && time < 20.0f); // At a walk, with a wait at the door
        CHECK(std::fabs(std::remainder(world.Characters().Get(walker)->yaw - 3.14159f, 6.28318f)) < 0.5f); // Facing the way it went (-Z)

        // Run back in, faster.
        SendTo(world, walker, { 0.0f, 0.0f, 1.5f }, true);
        const float back = Walk(world, grid, collision, 30.0f, [&] { return !world.NavAgents().Get(walker)->hasDestination; });
        CHECK(back < time * 0.6f);

        // Crouched, it creeps there; sent running, it stands up first.
        SendTo(world, walker, { 0.0f, 0.0f, -1.0f }, false, true);
        const float creep = Walk(world, grid, collision, 30.0f, [&] { return !world.NavAgents().Get(walker)->hasDestination; });
        CHECK(world.Characters().Get(walker)->crouch == 1.0f);
        CHECK(creep > 2.5f / NavigationSettings{}.walkSpeed);
        SendTo(world, walker, { 0.0f, 0.0f, 1.5f }, true);
        Walk(world, grid, collision, 1.0f, [] { return false; });
        CHECK(world.Characters().Get(walker)->crouch == 0.0f);
    }

    TEST_CASE(PatrolsGoRoundTheirPointsAndTheDeadStayPut)
    {
        World world;
        const EntityID walker = AddWalker(world, { 0.0f, 0.0f, 0.0f });
        NavAgent& agent = *world.NavAgents().Get(walker);
        agent.route = { { 0.0f, 0.0f, 0.0f }, { 4.0f, 0.0f, 0.0f }, { 4.0f, 0.0f, 4.0f } };
        agent.routeIndex = 1;
        CollisionWorld collision;
        collision.Rebuild(world);
        NavGrid grid;
        grid.Build(world, collision, { -8.0f, -8.0f }, { 8.0f, 8.0f }, NavigationSettings{});

        // To each point in turn, waiting at each, then round again.
        std::vector<std::size_t> reached;
        Walk(world, grid, collision, 40.0f, [&] {
            const std::size_t index = world.NavAgents().Get(walker)->routeIndex;
            if (reached.empty() || reached.back() != index)
            {
                reached.push_back(index);
            }
            return reached.size() >= 5;
        });
        CHECK(reached.size() >= 5);
        CHECK(reached.size() >= 4 && reached[1] == 2 && reached[2] == 0 && reached[3] == 1);

        // Killed: stops where it is.
        BodyHealth dead;
        dead.dead = true;
        world.BodyHealths().Set(walker, dead);
        const Vector3 before = world.Transforms().Get(walker)->position;
        Walk(world, grid, collision, 2.0f, [] { return false; });
        CHECK(Vector3Distance(before, world.Transforms().Get(walker)->position) < 1e-4f);
    }

    TEST_CASE(SampleRegionPathsReachTheFarmhouseQuickly)
    {
        const auto& data = testdata::SampleRegion();
        CHECK(data.loaded);
        if (!data.loaded)
        {
            return;
        }
        World world;
        BuildRegion(world, data.region, data.catalogue, data.terrain, PracticeTargetDefinition{});
        CollisionWorld collision;
        collision.SetGround([&](float x, float z) { return data.terrain.Height(x, z); });
        collision.Rebuild(world);
        NavGrid grid;
        const auto buildStart = std::chrono::steady_clock::now();
        grid.Build(world, collision, data.region.playableMin, data.region.playableMax, NavigationSettings{});
        const double buildSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - buildStart).count();
        CHECK(buildSeconds < 2.0);
        CHECK(grid.WalkableCount() > grid.Width() * grid.Depth() / 2);

        // From the spawn point into the farmhouse (through its door), and across the region.
        const Vector3 spawn{ data.region.spawnPosition.x, data.terrain.Height(data.region.spawnPosition.x, data.region.spawnPosition.y),
                             data.region.spawnPosition.y };
        const Vector3 inside{ 23.5f, data.terrain.Height(24.0f, 20.0f) + 0.54f, 20.0f };
        const auto searchStart = std::chrono::steady_clock::now();
        const std::optional<std::vector<Vector3>> path = grid.FindPath(spawn, inside);
        const std::optional<std::vector<Vector3>> far = grid.FindPath({ -200.0f, 0.0f, -200.0f }, { 200.0f, 0.0f, 200.0f });
        const double searchSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - searchStart).count();
        CHECK(path.has_value() && far.has_value());
        CHECK(searchSeconds < 1.0); // (A debug build, through a forest of some fifty thousand things)
        if (path)
        {
            bool throughDoor = false;
            for (std::size_t i = 1; i < path->size(); ++i)
            {
                throughDoor = throughDoor || !grid.DoorsBetween((*path)[i - 1], (*path)[i]).empty();
            }
            CHECK(throughDoor);
            CHECK(std::fabs(path->back().y - inside.y) < 0.05f); // On the floor
        }
    }
}
