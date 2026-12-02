#include "TestFramework.h"

#include "interaction/Interaction.h"
#include "items/Inventory.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
#include "world/World.h"

#include <raymath.h>

#include <cmath>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        // A 1.2 m door hinged at (hingeX, 1.1, z), closed across the X axis.
        EntityID AddDoor(World& world, float hingeX, float z)
        {
            const Vector3 size{ 1.2f, 2.2f, 0.08f };
            const Vector3 offset{ 0.6f, 0.0f, 0.0f };
            const EntityID door = world.CreateEntity();
            world.Transforms().Set(door, Transform{ { hingeX, 1.1f, z } });
            world.Colliders().Set(door, Collider{ ColliderShape::Box, size, offset });
            world.Interactables().Set(door, Interactable{ InteractionKind::Door, 2.2f });
            world.Doors().Set(door, Door{ 0.0f, 1.75f });
            return door;
        }

        EntityID AddCrate(World& world, Vector3 centre, std::vector<ItemStack> contents)
        {
            const EntityID lid = world.CreateEntity();
            world.Transforms().Set(lid, Transform{ { centre.x, centre.y + 0.5f, centre.z - 0.5f } });

            const EntityID crate = world.CreateEntity();
            world.Transforms().Set(crate, Transform{ centre });
            world.Colliders().Set(crate, Collider{ ColliderShape::Box, { 1.0f, 1.0f, 1.0f } });
            world.Interactables().Set(crate, Interactable{ InteractionKind::Container, 2.2f });
            Container container;
            container.lid = lid;
            container.contents = std::move(contents);
            world.Containers().Set(crate, std::move(container));
            return crate;
        }

        void Simulate(World& world, float seconds)
        {
            for (int i = 0; i < static_cast<int>(seconds * 60.0f); ++i)
            {
                UpdateInteractables(world, 1.0f / 60.0f);
            }
        }

        const Vector3 Forward{ 0.0f, 0.0f, -1.0f };
    }

    TEST_CASE(InteractionFindsDoorInRange)
    {
        World world;
        const EntityID door = AddDoor(world, -0.6f, -1.5f);
        CollisionWorld collision;
        collision.Rebuild(world);

        CHECK(FindInteractionTarget(world, collision, { 0.0f, 1.6f, 0.0f }, Forward) == door);
        CHECK(InteractionPrompt(world, door) == "Open door");
    }

    TEST_CASE(InteractionIgnoresDoorOutOfRange)
    {
        World world;
        AddDoor(world, -0.6f, -2.8f); // ~2.8 m away; the door allows 2.2 m
        CollisionWorld collision;
        collision.Rebuild(world);

        CHECK(FindInteractionTarget(world, collision, { 0.0f, 1.6f, 0.0f }, Forward) == InvalidEntity);
    }

    TEST_CASE(InteractionIsBlockedByWalls)
    {
        World world;
        AddDoor(world, -0.6f, -2.0f);
        const EntityID wall = world.CreateEntity();
        world.Transforms().Set(wall, Transform{ { 0.0f, 1.5f, -1.0f } });
        world.Colliders().Set(wall, Collider{ ColliderShape::Box, { 4.0f, 3.0f, 0.2f } });
        CollisionWorld collision;
        collision.Rebuild(world);

        CHECK(FindInteractionTarget(world, collision, { 0.0f, 1.6f, 0.0f }, Forward) == InvalidEntity);
    }

    TEST_CASE(DoorSwingsOpenAndClosed)
    {
        World world;
        const EntityID door = AddDoor(world, -0.6f, -1.5f);

        CHECK(Interact(world, door).empty());
        CHECK(world.Doors().Get(door)->open);
        CHECK(InteractionPrompt(world, door) == "Close door");

        Simulate(world, 0.2f);
        const float partway = world.Doors().Get(door)->angle;
        CHECK(partway > 0.0f && partway < 1.75f); // Swings over time, not instantly

        Simulate(world, 2.0f);
        CHECK(Near(world.Doors().Get(door)->angle, 1.75f));
        CHECK(Near(world.Transforms().Get(door)->rotation.y, 1.75f));

        Interact(world, door);
        Simulate(world, 2.0f);
        CHECK(Near(world.Doors().Get(door)->angle, 0.0f));
    }

    TEST_CASE(LockedDoorOpensOnlyForWhoeverCarriesItsKey)
    {
        World world;
        const EntityID door = AddDoor(world, -0.6f, -1.5f);
        const ItemID key = 77;
        world.Doors().Get(door)->key = key;
        const EntityID user = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        world.Inventories().Set(user, Inventory{ { ItemStack{ InvalidItem, 0 }, ItemStack{ InvalidItem, 0 } } });

        // Without it: it rattles and holds, however often.
        CHECK(InteractionPrompt(world, door) == "Locked");
        CHECK(Interact(world, door, user) == "It is locked." && !world.Doors().Get(door)->open);
        CHECK(Interact(world, door, user) == "It is locked." && !world.Doors().Get(door)->open);

        // Carrying it: it opens (the key is kept), and shuts again as any door.
        world.Inventories().Get(user)->slots[1] = ItemStack{ key, 1 };
        CHECK(InteractionPrompt(world, door) == "Unlock");
        CHECK(Interact(world, door, user).empty() && world.Doors().Get(door)->open);
        CHECK(CountItem(*world.Inventories().Get(user), key) == 1);
        CHECK(InteractionPrompt(world, door) == "Close door");
        CHECK(Interact(world, door, user).empty() && !world.Doors().Get(door)->open);
    }

    TEST_CASE(OpenDoorNoLongerBlocksTheDoorway)
    {
        World world;
        const EntityID door = AddDoor(world, -0.6f, -1.5f);
        CollisionWorld collision;
        collision.Rebuild(world);
        const auto closed = collision.Raycast({ 0.0f, 1.0f, 0.0f }, Forward, 5.0f);
        CHECK(closed && closed->entity == door);

        Interact(world, door);
        Simulate(world, 2.0f);
        collision.Rebuild(world);
        const auto open = collision.Raycast({ 0.0f, 1.0f, 0.0f }, Forward, 5.0f);
        CHECK(!open || open->entity != door);
    }

    TEST_CASE(ContainerOpensToBeSearched)
    {
        World world;
        const EntityID crate = AddCrate(world, { 0.0f, 0.5f, -1.5f }, { ItemStack{ 1, 2 }, ItemStack{ 2, 1 } });

        CHECK(InteractionPrompt(world, crate) == "Search");
        CHECK(Interact(world, crate).empty()); // The game shows what is in it
        CHECK(world.Containers().Get(crate)->searched && world.Containers().Get(crate)->open);
        CHECK(SearchedSlots(world, crate) == &world.Containers().Get(crate)->contents);
        CHECK(InteractionPrompt(world, crate) == "Open");
        Interact(world, crate); // Still open: searched again
        CHECK(world.Containers().Get(crate)->open);
        StopSearching(world, crate);
        CHECK(!world.Containers().Get(crate)->open);
        CHECK(SearchedSlots(world, AddDoor(world, 0.0f, -1.0f)) == nullptr); // Nothing to search in a door
    }

    TEST_CASE(TheDeadCanBeSearched)
    {
        World world;
        const EntityID body = world.CreateEntity();
        world.Transforms().Set(body, Transform{ { 0.0f, 0.0f, -1.2f } });
        world.Inventories().Set(body, Inventory{ { ItemStack{ 1, 3 }, ItemStack{} } });
        BodyHealth health;
        world.BodyHealths().Set(body, health);
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        world.Inventories().Set(player, Inventory{ { ItemStack{} } });
        world.BodyHealths().Set(player, health);
        CollisionWorld collision;
        collision.Rebuild(world);
        const Vector3 eye{ 0.0f, 1.6f, 0.0f };
        const Vector3 atBody = Vector3Normalize(Vector3Subtract({ 0.0f, 0.3f, -1.2f }, eye));

        // Alive: nothing to search.
        MakeBodiesSearchable(world);
        CHECK(!world.Interactables().Has(body));
        CHECK(FindInteractionTarget(world, collision, eye, atBody) == InvalidEntity);

        // Dead: searched as it lies (the player's own body never is).
        world.BodyHealths().Get(body)->dead = true;
        world.BodyHealths().Get(player)->dead = true;
        MakeBodiesSearchable(world);
        CHECK(world.Interactables().Has(body) && !world.Interactables().Has(player));
        CHECK(FindInteractionTarget(world, collision, eye, atBody) == body);
        CHECK(InteractionPrompt(world, body) == "Search");
        CHECK(Interact(world, body).empty());
        CHECK(SearchedSlots(world, body) == &world.Inventories().Get(body)->slots);
        CHECK(FindInteractionTarget(world, collision, eye, { 0.0f, 0.0f, 1.0f }) == InvalidEntity); // Looking away
    }

    TEST_CASE(ContainerLidOpens)
    {
        World world;
        const EntityID crate = AddCrate(world, { 0.0f, 0.5f, -1.5f }, {});
        const EntityID lid = world.Containers().Get(crate)->lid;

        Interact(world, crate);
        Simulate(world, 2.0f);
        CHECK(Near(world.Transforms().Get(lid)->rotation.x, -world.Containers().Get(crate)->openAngle));
    }

    TEST_CASE(InteractionDoorsAndLidsAreHeard)
    {
        World world;
        const EntityID door = AddDoor(world, 0.0f, -1.0f);
        const SoundId opened = SoundIdFromName("door_open");
        const SoundId shut = SoundIdFromName("door_close");

        Interact(world, door);
        CHECK(world.PendingSoundCues().size() == 1 && world.PendingSoundCues().front().sound == opened);
        CHECK(world.Noises().size() == 1 && world.Noises().front().kind == NoiseKind::Door);
        world.TakeSoundCues();

        Simulate(world, 2.0f);
        CHECK(world.PendingSoundCues().empty()); // Nothing while it swings or stands open

        // Shutting is heard when the door reaches its frame, not when it starts to move.
        Interact(world, door);
        CHECK(world.PendingSoundCues().empty());
        Simulate(world, 2.0f);
        CHECK(world.PendingSoundCues().size() == 1 && world.PendingSoundCues().front().sound == shut);
        world.TakeSoundCues();

        const EntityID crate = AddCrate(world, { 3.0f, 0.5f, -1.0f }, {});
        Interact(world, crate);
        CHECK(world.TakeSoundCues().front().sound == SoundIdFromName("lid_open"));
        Simulate(world, 2.0f);
        StopSearching(world, crate);
        Simulate(world, 2.0f);
        CHECK(world.PendingSoundCues().size() == 1 && world.PendingSoundCues().front().sound == SoundIdFromName("lid_close"));
    }
}
