#include "TestFramework.h"
#include "SampleRegion.h"

#include "interaction/Interaction.h"
#include "navigation/NavAgent.h"
#include "navigation/NavGrid.h"
#include "world/CollisionWorld.h"
#include "world/RegionBuilder.h"
#include "world/RegionGeometry.h"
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

    namespace
    {
        // Where the sample region puts a location ("farmhouse" for locations/farmhouse.json).
        Vector2 PlaceOf(const testdata::LoadedRegion& data, const std::string& name)
        {
            for (const LocationPlacement& placement : data.region.locations)
            {
                if (placement.file == "locations/" + name + ".json")
                {
                    return placement.position;
                }
            }
            CHECK(false);
            return {};
        }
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

        // From the road by the farm into the farmhouse (through its door), and across the region. (Where the player
        // begins is the other end of the map from the way out: further than one search goes.)
        const Vector2 farm = PlaceOf(data, "farmhouse");
        const Vector2 checkpoint = PlaceOf(data, "checkpoint");
        const Vector3 inside{ farm.x - 0.5f, data.terrain.Height(farm.x, farm.y) + 0.54f, farm.y };
        const Vector3 spawn{ farm.x - 60.0f, data.terrain.Height(farm.x - 60.0f, farm.y + 60.0f), farm.y + 60.0f };
        const Vector3 begins{ data.region.spawnPosition.x, 0.0f, data.region.spawnPosition.y };
        const auto searchStart = std::chrono::steady_clock::now();
        const std::optional<std::vector<Vector3>> path = grid.FindPath(spawn, inside);
        const std::optional<std::vector<Vector3>> far = grid.FindPath({ -380.0f, 0.0f, -380.0f }, { 280.0f, 0.0f, 340.0f });
        const double searchSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - searchStart).count();
        CHECK(path.has_value() && far.has_value());
        // The way out: down the road beyond the checkpoint, and there is a way to it on foot from where the player begins.
        CHECK(data.region.hasExit);
        const Vector3 out{ data.region.exitPosition.x, data.terrain.Height(data.region.exitPosition.x, data.region.exitPosition.y), data.region.exitPosition.y };
        CHECK(AtExit(data.region, out) && !AtExit(data.region, begins));
        CHECK(!AtExit(data.region, { checkpoint.x, 0.0f, checkpoint.y }) &&
              !AtExit(data.region, { checkpoint.x, 0.0f, checkpoint.y + 15.0f })); // Not at the checkpoint itself
        CHECK(out.z < data.region.playableMax.y && out.z - data.region.exitRadius < data.region.playableMax.y - 20.0f);
        // ...but not on foot from this side of it: the army's fence is in the way, and its two gates are locked (a
        // wall to anyone without the key). There is a way to each gate, and from beyond it to the way out.
        CHECK(!grid.FindPath(spawn, out).has_value());
        int gates = 0;
        world.Doors().ForEach([&](EntityID entity, const Door& door) {
            if (door.key == InvalidItem)
            {
                return;
            }
            ++gates;
            const Vector3 hinge = world.Transforms().Get(entity)->position;
            const float along = std::cos(door.closedYaw) * 1.5f; // The middle of the leaf (it lies east or west of its hinge)
            bool reached = false;
            bool left = false;
            for (const float d : { 2.0f, 3.0f, 5.0f, 8.0f })
            {
                const Vector3 before{ hinge.x + along, 0.0f, hinge.z - d };
                const Vector3 beyond{ hinge.x + along, 0.0f, hinge.z + d };
                reached = reached || grid.FindPath(spawn, before).has_value();
                left = left || grid.FindPath(beyond, out).has_value();
                CHECK(!grid.FindPath(before, beyond).has_value());
            }
            CHECK(reached && left);
        });
        CHECK(gates == 3); // Two leaves on the road, one on the cutting
        CHECK(searchSeconds < 2.0); // (A debug build, through a forest of some hundred and forty thousand things)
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

    // The slice's clues lead somewhere real: the notes lie where they should, the loggers' cutting runs from their camp
    // to the road beyond the checkpoint, and whoever walks it is hidden from the checkpoint by the hill until its end.
    TEST_CASE(SampleRegionsCluesLeadRoundTheCheckpoint)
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

        // Each note, and where it lies: the hut, the farmhouse, the logging camp, the tent on the cutting.
        const auto lies = [&](const char* key, Vector2 near, float within) {
            bool found = false;
            world.ItemPickups().ForEach([&](EntityID entity, const ItemPickup& pickup) {
                const Vector3 at = world.Transforms().Get(entity)->position;
                found = found || (pickup.stack.item == ItemIdFromName(key) && std::hypot(at.x - near.x, at.z - near.y) <= within);
            });
            return found;
        };
        const Vector2 loggers = PlaceOf(data, "logging_camp");
        const Vector2 hunter = PlaceOf(data, "hunters_end");
        const Vector2 checkpoint = PlaceOf(data, "checkpoint");
        CHECK(lies("note_hut", PlaceOf(data, "hunters_hut"), 4.0f));
        CHECK(lies("note_farmhouse", PlaceOf(data, "farmhouse"), 12.0f));
        CHECK(lies("note_cutting", loggers, 20.0f));
        CHECK(lies("note_logging", loggers, 20.0f));
        CHECK(lies("note_tent", PlaceOf(data, "tent_camp"), 3.0f));
        // The small places: the hunter's last page by his body north of the bridge, the anglers' diary in their tent,
        // and what was left at the places between the guarded ones.
        CHECK(lies("note_hunter", hunter, 4.0f));
        CHECK(lies("note_river", PlaceOf(data, "river_camp"), 4.0f));
        // The keys to the two gates: the loggers' in their cabin, the road gate's spare at the petrol station.
        CHECK(lies("key_loggers_gate", loggers, 20.0f));
        CHECK(lies("key_post_gate", PlaceOf(data, "forest_camp"), 10.0f));
        // What is worth going east for: the hunter's notebook at his stand, the soldiers' log on the cliff.
        CHECK(lies("note_stand", PlaceOf(data, "hunters_stand"), 4.0f));
        // The scope is in the farmhouse's chest.
        bool scopeAtFarm = false;
        world.Containers().ForEach([&](EntityID entity, const Container& container) {
            const Vector3 at = world.Transforms().Get(entity)->position;
            const Vector2 farm = PlaceOf(data, "farmhouse");
            for (const ItemStack& stack : container.contents)
            {
                scopeAtFarm = scopeAtFarm || (stack.item == ItemIdFromName("scope_4x") && std::hypot(at.x - farm.x, at.z - farm.y) <= 5.0f);
            }
        });
        CHECK(scopeAtFarm);
        CHECK(lies("note_post", PlaceOf(data, "observation_post"), 6.0f));
        CHECK(lies("note_bus", PlaceOf(data, "bus_shelter"), 3.0f));
        CHECK(lies("note_grave", PlaceOf(data, "graves"), 4.0f));
        CHECK(lies("note_survey", PlaceOf(data, "survey_camp"), 5.0f));
        int bodies = 0;
        world.Characters().ForEach([&](EntityID entity, const CharacterBody& body) {
            const Vector3 at = world.Transforms().Get(entity)->position;
            bodies += body.corpse && std::hypot(at.x - hunter.x, at.z - hunter.y) < 1.0f && !world.Brains().Has(entity) ? 1 : 0;
        });
        CHECK(bodies == 1);

        // The cutting: the third road. It starts by the logging camp and ends at the way out.
        CHECK(data.region.roads.size() >= 3);
        if (data.region.roads.size() < 3)
        {
            return;
        }
        const std::vector<Vector2> cutting = RoadCentreLine(data.region.roads[2]);
        CHECK(std::hypot(cutting.front().x - loggers.x, cutting.front().y - loggers.y) < 30.0f);
        CHECK(AtExit(data.region, { cutting.back().x, 0.0f, cutting.back().y }));
        // Seen from the checkpoint (a standing man's eyes there), someone walking it is out of sight all the way down
        // the hill; only the last of it, behind the men at the barrier, is open.
        const Vector3 post{ checkpoint.x, data.terrain.Height(checkpoint.x, checkpoint.y) + 1.6f, checkpoint.y };
        int walked = 0;
        int hidden = 0;
        float firstSeen = -1.0f; // How far from the post the walker is when first in the open
        for (const Vector2& point : cutting)
        {
            if (AtExit(data.region, { point.x, 0.0f, point.y }))
            {
                break;
            }
            const Vector3 head{ point.x, data.terrain.Height(point.x, point.y) + 1.6f, point.y };
            const Vector3 ray = Vector3Subtract(head, post);
            const bool unseen = collision.Raycast(post, ray, Vector3Length(ray) - 0.1f).has_value() || collision.Screened(post, head);
            ++walked;
            hidden += unseen ? 1 : 0;
            if (!unseen && firstSeen < 0.0f)
            {
                firstSeen = Vector3Length(ray);
            }
        }
        std::printf("the cutting: hidden from the checkpoint for %d of %d steps, first in the open %.0f m from it\n", hidden, walked, firstSeen);
        CHECK(walked > 100 && hidden * 10 >= walked * 8);
        CHECK(firstSeen < 0.0f || firstSeen > 45.0f);
    }
}
