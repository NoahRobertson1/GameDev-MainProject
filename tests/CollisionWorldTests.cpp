#include "TestFramework.h"

#include "world/CollisionWorld.h"
#include "world/World.h"

#include <cmath>
#include <numbers>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        constexpr float Radius = 0.35f;
        constexpr float Height = 1.8f;
        constexpr float Step = 0.35f;
        constexpr float HalfPi = std::numbers::pi_v<float> * 0.5f;

        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }
    }

    TEST_CASE(CollisionPushesCharacterOutOfWall)
    {
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 1.0f, 0.0f }, { 2.0f, 2.0f, 2.0f }, 0.0f);

        std::vector<Vector3> normals;
        const Vector3 resolved = collision.ResolveCharacter({ 1.2f, 0.0f, 0.0f }, Radius, Height, Step, &normals);
        CHECK(Near(resolved.x, 1.0f + Radius));
        CHECK(Near(resolved.z, 0.0f));
        CHECK(!normals.empty() && Near(normals[0].x, 1.0f));
    }

    TEST_CASE(CollisionLeavesCharacterInFreeSpaceAlone)
    {
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 1.0f, 0.0f }, { 2.0f, 2.0f, 2.0f }, 0.0f);

        const Vector3 resolved = collision.ResolveCharacter({ 3.0f, 0.0f, 0.0f }, Radius, Height, Step);
        CHECK(Near(resolved.x, 3.0f) && Near(resolved.z, 0.0f));
    }

    TEST_CASE(CollisionRotatedBoxUsesItsYaw)
    {
        // 4 m long along its own X; rotated 90 degrees it runs along world Z and is only 1 m thick in X.
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 1.0f, 0.0f }, { 4.0f, 2.0f, 1.0f }, HalfPi);

        const Vector3 resolved = collision.ResolveCharacter({ 0.6f, 0.0f, 1.5f }, Radius, Height, Step);
        CHECK(Near(resolved.x, 0.5f + Radius));
        CHECK(Near(resolved.z, 1.5f));
    }

    TEST_CASE(CollisionPushesOutOfCylinder)
    {
        CollisionWorld collision;
        collision.AddCylinder(1, { 0.0f, 2.0f, 0.0f }, 0.3f, 4.0f);

        const Vector3 resolved = collision.ResolveCharacter({ 0.5f, 0.0f, 0.0f }, Radius, Height, Step);
        CHECK(Near(resolved.x, 0.3f + Radius));
    }

    TEST_CASE(CollisionLowShapesAreSteppedOnNotWalls)
    {
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 0.1f, 0.0f }, { 2.0f, 0.2f, 2.0f }, 0.0f); // 20 cm platform

        const Vector3 resolved = collision.ResolveCharacter({ 0.9f, 0.0f, 0.0f }, Radius, Height, Step);
        CHECK(Near(resolved.x, 0.9f)); // Not pushed away
        CHECK(Near(collision.SupportHeight({ 0.5f, 0.0f, 0.0f }, Radius, Step), 0.2f));
        CHECK(Near(collision.SupportHeight({ 3.0f, 0.0f, 0.0f }, Radius, Step), 0.0f)); // Off the platform: ground
    }

    TEST_CASE(CollisionTallShapesAreNotSteppedOn)
    {
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 0.5f, 0.0f }, { 1.0f, 1.0f, 1.0f }, 0.0f); // 1 m crate

        CHECK(Near(collision.SupportHeight({ 0.0f, 0.0f, 0.0f }, Radius, Step), 0.0f));
        CHECK(Near(collision.SupportHeight({ 0.0f, 1.0f, 0.0f }, Radius, Step), 1.0f)); // Standing on top of it
    }

    TEST_CASE(CollisionOverlapDetectsLowCeiling)
    {
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 1.5f, 0.0f }, { 3.0f, 0.2f, 3.0f }, 0.0f); // Beam from 1.4 m to 1.6 m

        CHECK(collision.OverlapsCharacter({ 0.0f, 0.0f, 0.0f }, Radius, 1.8f, Step));  // Standing hits it
        CHECK(!collision.OverlapsCharacter({ 0.0f, 0.0f, 0.0f }, Radius, 1.2f, Step)); // Crouching fits
        CHECK(!collision.OverlapsCharacter({ 5.0f, 0.0f, 0.0f }, Radius, 1.8f, Step)); // Elsewhere is free
    }

    TEST_CASE(RaycastHitsNearestShape)
    {
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 1.0f, -10.0f }, { 2.0f, 2.0f, 2.0f }, 0.0f);
        collision.AddBox(2, { 0.0f, 1.0f, -5.0f }, { 2.0f, 2.0f, 2.0f }, 0.0f);

        const auto hit = collision.Raycast({ 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, 100.0f);
        CHECK(hit.has_value());
        CHECK(hit && hit->entity == 2);
        CHECK(hit && Near(hit->distance, 4.0f));
        CHECK(hit && Near(hit->normal.z, 1.0f));
    }

    TEST_CASE(RaycastRespectsMaxDistanceAndDirection)
    {
        CollisionWorld collision;
        collision.AddBox(1, { 0.0f, 1.0f, -5.0f }, { 2.0f, 2.0f, 2.0f }, 0.0f);

        CHECK(!collision.Raycast({ 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, 3.0f).has_value()); // Too far
        CHECK(!collision.Raycast({ 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, 100.0f).has_value()); // Behind
    }

    TEST_CASE(RaycastHitsGround)
    {
        CollisionWorld collision;
        const auto hit = collision.Raycast({ 0.0f, 2.0f, 0.0f }, { 1.0f, -1.0f, 0.0f }, 10.0f);
        CHECK(hit.has_value());
        CHECK(hit && hit->entity == InvalidEntity);
        CHECK(hit && Near(hit->distance, 2.0f * std::sqrt(2.0f)));
        CHECK(hit && Near(hit->point.y, 0.0f));
    }

    TEST_CASE(RaycastHitsCylinderSideAndTop)
    {
        CollisionWorld collision;
        collision.AddCylinder(7, { 0.0f, 2.0f, 0.0f }, 0.5f, 4.0f);

        const auto side = collision.Raycast({ 5.0f, 1.0f, 0.0f }, { -1.0f, 0.0f, 0.0f }, 10.0f);
        CHECK(side && side->entity == 7 && Near(side->distance, 4.5f) && Near(side->normal.x, 1.0f));

        const auto top = collision.Raycast({ 0.0f, 10.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, 20.0f);
        CHECK(top && top->entity == 7 && Near(top->distance, 6.0f) && Near(top->normal.y, 1.0f));
    }

    TEST_CASE(CollisionRebuildUsesTransformYawOffsetAndScale)
    {
        World world;
        const EntityID entity = world.CreateEntity();
        world.Transforms().Set(entity, Transform{ { 0.0f, 0.0f, 0.0f }, { 0.0f, HalfPi, 0.0f }, { 2.0f, 2.0f, 2.0f } });
        // A 1 m cube offset 1 m along local X; yawed 90 degrees and scaled x2 it sits at z = -2, 2 m wide.
        world.Colliders().Set(entity, Collider{ ColliderShape::Box, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.5f, 0.0f } });

        CollisionWorld collision;
        collision.Rebuild(world);
        CHECK(collision.ShapeCount() == 1);

        const auto hit = collision.Raycast({ 0.0f, 1.0f, 5.0f }, { 0.0f, 0.0f, -1.0f }, 20.0f);
        CHECK(hit && hit->entity == entity);
        CHECK(hit && Near(hit->point.z, -1.0f)); // Front face at z = -2 + 1
    }

    TEST_CASE(CollisionGridFindsNearbyShapesAmongThousands)
    {
        // A 100 x 100 grid of trunks, 3 m apart, with one empty row (z = 0) as a corridor.
        CollisionWorld collision;
        EntityID next = 1;
        for (int row = -50; row < 50; ++row)
        {
            for (int column = -50; column < 50; ++column)
            {
                if (row != 0)
                {
                    collision.AddCylinder(next++, { column * 3.0f, 2.0f, row * 3.0f }, 0.3f, 4.0f);
                }
            }
        }
        CHECK(collision.ShapeCount() == 9900);

        // Pushed out of the trunk it walked into, wherever it is.
        const Vector3 resolved = collision.ResolveCharacter({ 30.4f, 0.0f, 60.0f }, Radius, Height, Step);
        CHECK(Near(resolved.x, 30.65f, 0.01f));
        CHECK(!collision.OverlapsCharacter({ 31.5f, 0.0f, 0.0f }, Radius, Height, Step)); // In the corridor

        // A long ray down the corridor hits nothing; one into the forest hits the first trunk.
        CHECK(!collision.Raycast({ -140.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, 280.0f).has_value());
        const auto hit = collision.Raycast({ -140.0f, 1.0f, 3.0f }, { 1.0f, 0.0f, 0.0f }, 280.0f);
        CHECK(hit && Near(hit->point.x, -138.3f, 0.01f)); // The trunk at x = -138, radius 0.3
    }

    TEST_CASE(CollisionGridRaysStopAtTheNearestHit)
    {
        // Two walls in different grid cells, the near one first.
        CollisionWorld collision(8.0f);
        collision.AddBox(1, { 0.0f, 1.0f, -50.0f }, { 4.0f, 2.0f, 1.0f }, 0.0f);
        collision.AddBox(2, { 0.0f, 1.0f, -20.0f }, { 4.0f, 2.0f, 1.0f }, 0.0f);
        const auto hit = collision.Raycast({ 0.3f, 1.0f, 3.0f }, { 0.0f, 0.0f, -1.0f }, 100.0f);
        CHECK(hit && hit->entity == 2 && Near(hit->distance, 22.5f));

        // Diagonal rays cross cells in both directions.
        collision.AddCylinder(3, { -30.0f, 1.0f, 30.0f }, 0.5f, 2.0f);
        const auto diagonal = collision.Raycast({ 0.0f, 1.0f, 0.0f }, { -1.0f, 0.0f, 1.0f }, 100.0f);
        CHECK(diagonal && diagonal->entity == 3 && Near(diagonal->distance, 30.0f * std::sqrt(2.0f) - 0.5f, 0.01f));
    }

    TEST_CASE(MovableCollidersFollowTheirEntity)
    {
        World world;
        const EntityID door = world.CreateEntity();
        world.Transforms().Set(door, Transform{ { 0.0f, 1.0f, -3.0f } });
        Collider collider{ ColliderShape::Box, { 1.2f, 2.0f, 0.1f }, { 0.6f, 0.0f, 0.0f } };
        collider.movable = true;
        world.Colliders().Set(door, collider);
        const EntityID wall = world.CreateEntity();
        world.Transforms().Set(wall, Transform{ { 0.0f, 1.0f, -10.0f } });
        world.Colliders().Set(wall, Collider{ ColliderShape::Box, { 6.0f, 2.0f, 0.2f } });

        CollisionWorld collision;
        collision.Rebuild(world);
        CHECK(collision.ShapeCount() == 2 && collision.MovableShapeCount() == 1);
        const auto closed = collision.Raycast({ 0.6f, 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, 20.0f);
        CHECK(closed && closed->entity == door);

        // Swing the door open: after the update, the ray passes through to the wall.
        world.Transforms().Get(door)->rotation.y = HalfPi;
        collision.UpdateMovable(world);
        CHECK(collision.ShapeCount() == 2);
        const auto open = collision.Raycast({ 0.6f, 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, 20.0f);
        CHECK(open && open->entity == wall);
    }

    TEST_CASE(CollisionRaysReportWhatTheyHit)
    {
        World world;
        const EntityID wall = world.CreateEntity();
        world.Transforms().Set(wall, Transform{ { 0.0f, 1.0f, -5.0f } });
        world.Colliders().Set(wall, Collider{ ColliderShape::Box, { 4.0f, 2.0f, 0.2f }, {}, SurfaceMaterial::Metal });

        CollisionWorld collision;
        collision.SetGroundMaterial([](float, float) { return SurfaceMaterial::Mud; });
        collision.Rebuild(world);

        const auto metal = collision.Raycast({ 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, 20.0f);
        CHECK(metal && metal->entity == wall && metal->material == SurfaceMaterial::Metal && !metal->movable);
        const auto mud = collision.Raycast({ 0.0f, 1.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, 5.0f);
        CHECK(mud && mud->entity == InvalidEntity && mud->material == SurfaceMaterial::Mud);
    }

    TEST_CASE(CollisionEdgeWallsStopCharactersButNotRays)
    {
        World world;
        const EntityID edge = world.CreateEntity();
        world.Transforms().Set(edge, Transform{ { 0.0f, 5.0f, -3.0f } });
        Collider collider{ ColliderShape::Box, { 10.0f, 10.0f, 1.0f } };
        collider.playerOnly = true;
        world.Colliders().Set(edge, collider);

        CollisionWorld collision;
        collision.Rebuild(world);
        CHECK(!collision.Raycast({ 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, 20.0f).has_value());
        const Vector3 pushed = collision.ResolveCharacter({ 0.0f, 0.0f, -2.6f }, Radius, Height, Step);
        CHECK(pushed.z > -2.5f + Radius - 0.01f);
    }

    TEST_CASE(CollisionIgnoresDisabledMovableShapes)
    {
        World world;
        const EntityID target = world.CreateEntity();
        world.Transforms().Set(target, Transform{ { 0.0f, 1.0f, -3.0f } });
        Collider collider{ ColliderShape::Box, { 1.0f, 2.0f, 1.0f } };
        collider.movable = true;
        world.Colliders().Set(target, collider);

        CollisionWorld collision;
        collision.Rebuild(world);
        const auto hit = collision.Raycast({ 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, 20.0f);
        CHECK(hit && hit->entity == target && hit->movable);

        world.Colliders().Get(target)->enabled = false;
        collision.UpdateMovable(world);
        CHECK(!collision.Raycast({ 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, 20.0f).has_value());
    }
}
