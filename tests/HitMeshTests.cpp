#include "TestFramework.h"
#include "SampleRegion.h"

#include "world/CollisionWorld.h"
#include "world/HitMesh.h"
#include "world/RegionBuilder.h"
#include "world/World.h"

#include <raymath.h>

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <numbers>
#include <vector>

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

        // The 12 triangles of an axis-aligned box.
        std::vector<Vector3> BoxTriangles(Vector3 min, Vector3 max)
        {
            const Vector3 c[8]{ { min.x, min.y, min.z }, { max.x, min.y, min.z }, { max.x, max.y, min.z }, { min.x, max.y, min.z },
                                { min.x, min.y, max.z }, { max.x, min.y, max.z }, { max.x, max.y, max.z }, { min.x, max.y, max.z } };
            const int faces[6][4]{ { 0, 1, 2, 3 }, { 5, 4, 7, 6 }, { 4, 0, 3, 7 }, { 1, 5, 6, 2 }, { 3, 2, 6, 7 }, { 4, 5, 1, 0 } };
            std::vector<Vector3> triangles;
            for (const auto& face : faces)
            {
                for (const int corner : { face[0], face[1], face[2], face[0], face[2], face[3] })
                {
                    triangles.push_back(c[corner]);
                }
            }
            return triangles;
        }

        std::optional<float> BruteForce(const std::vector<Vector3>& v, Vector3 origin, Vector3 dir)
        {
            std::optional<float> best;
            for (std::size_t i = 0; i < v.size(); i += 3)
            {
                const HitMesh single({ v[i], v[i + 1], v[i + 2] });
                if (const auto hit = single.Raycast(origin, dir, 1000.0f); hit && (!best || hit->distance < *best))
                {
                    best = hit->distance;
                }
            }
            return best;
        }
    }

    TEST_CASE(HitMeshRayFindsNearestFace)
    {
        const HitMesh cube(BoxTriangles({ -1.0f, -1.0f, -1.0f }, { 1.0f, 1.0f, 1.0f }));
        CHECK(cube.TriangleCount() == 12);

        const auto hit = cube.Raycast({ 0.2f, 0.3f, -5.0f }, { 0.0f, 0.0f, 1.0f }, 100.0f);
        CHECK(hit.has_value() && Near(hit->distance, 4.0f));
        CHECK(hit && Near(hit->normal.z, -1.0f)); // Facing back along the ray
        CHECK(!cube.Raycast({ 1.5f, 0.0f, -5.0f }, { 0.0f, 0.0f, 1.0f }, 100.0f));  // Passes beside it
        CHECK(!cube.Raycast({ 0.0f, 0.0f, -5.0f }, { 0.0f, 0.0f, 1.0f }, 3.0f));    // Too short
        CHECK(!cube.Raycast({ 0.0f, 0.0f, -5.0f }, { 0.0f, 0.0f, -1.0f }, 100.0f)); // Pointing away

        // Distances are in multiples of the direction, which need not be unit length.
        const auto scaled = cube.Raycast({ 0.0f, 0.0f, -5.0f }, { 0.0f, 0.0f, 2.0f }, 100.0f);
        CHECK(scaled && Near(scaled->distance, 2.0f));
    }

    TEST_CASE(HitMeshHierarchyMatchesTestingEveryTriangle)
    {
        // A scattered soup of small triangles: the hierarchy must find exactly
        // what testing them one by one finds.
        std::uint32_t state = 12345u;
        auto random = [&] {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
        };
        std::vector<Vector3> soup;
        for (int i = 0; i < 600; ++i)
        {
            const Vector3 centre{ random() * 10.0f - 5.0f, random() * 10.0f - 5.0f, random() * 10.0f - 5.0f };
            for (int corner = 0; corner < 3; ++corner)
            {
                soup.push_back({ centre.x + random() - 0.5f, centre.y + random() - 0.5f, centre.z + random() - 0.5f });
            }
        }
        const HitMesh mesh(soup);
        int hits = 0;
        for (int ray = 0; ray < 200; ++ray)
        {
            const Vector3 origin{ random() * 30.0f - 15.0f, random() * 30.0f - 15.0f, -20.0f };
            const Vector3 dir{ -origin.x * 0.05f + random() * 0.2f - 0.1f, -origin.y * 0.05f + random() * 0.2f - 0.1f, 1.0f };
            const auto expected = BruteForce(soup, origin, dir);
            const auto found = mesh.Raycast(origin, dir, 1000.0f);
            CHECK(expected.has_value() == found.has_value());
            if (expected && found)
            {
                CHECK(Near(*expected, found->distance, 1e-4f));
                ++hits;
            }
        }
        CHECK(hits > 20); // The rays really go through the soup
    }

    TEST_CASE(CollisionRaysHitTheMeshNotTheShape)
    {
        // A long, thin slab (4 m along its own X) turned 90 degrees, so it runs
        // along world Z. Its collider is a much bigger box.
        World world;
        const EntityID entity = world.CreateEntity();
        world.Transforms().Set(entity, Transform{ { 0.0f, 0.0f, 0.0f }, { 0.0f, std::numbers::pi_v<float> * 0.5f, 0.0f } });
        Collider collider{ ColliderShape::Box, { 5.0f, 1.0f, 5.0f }, { 0.0f, 0.5f, 0.0f }, SurfaceMaterial::Rock };
        collider.hitMesh = std::make_shared<const HitMesh>(BoxTriangles({ -2.0f, 0.0f, -0.25f }, { 2.0f, 1.0f, 0.25f }));
        world.Colliders().Set(entity, collider);

        CollisionWorld collision;
        collision.Rebuild(world);
        CHECK(collision.MeshCount() == 1);

        const auto hit = collision.Raycast({ -10.0f, 0.5f, 1.5f }, { 1.0f, 0.0f, 0.0f }, 50.0f);
        CHECK(hit.has_value() && Near(hit->distance, 9.75f)); // The slab's face, not the box's at 7.5 m
        CHECK(hit && hit->entity == entity && hit->material == SurfaceMaterial::Rock && !hit->movable);
        CHECK(hit && Near(hit->normal.x, -1.0f));
        // Beyond the slab's end (it is 4 m long), the ray passes through the big box.
        CHECK(!collision.Raycast({ -10.0f, 0.5f, 2.3f }, { 1.0f, 0.0f, 0.0f }, 50.0f));

        // Characters still collide with the simple box.
        const Vector3 resolved = collision.ResolveCharacter({ -2.6f, 0.0f, 2.3f }, 0.35f, 1.8f, 0.35f);
        CHECK(Near(resolved.x, -2.5f - 0.35f));
    }

    TEST_CASE(HitMeshesLoadFromTheModelsAndLeaveOutFoliage)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        const std::filesystem::path assets = data.dataRoot.parent_path() / "assets";
        std::string error;

        const auto rock = LoadHitMesh(assets / "models/rock_moss_set_01/rock_moss_01_lod0.gltf", error);
        CHECK(rock && rock->TriangleCount() == 11000);

        // The fir's trunk, branches and dead branches, but none of its needles.
        const auto fir = LoadHitMesh(assets / "models/fir_tree_01/fir_tree_01_a_lod1.gltf", error);
        CHECK(fir && fir->TriangleCount() == 110700);

        CHECK(!LoadHitMesh(assets / "models/missing.gltf", error));
        CHECK(!error.empty());
    }

    TEST_CASE(SampleRegionModelsGetHitMeshes)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        World world;
        BuildRegion(world, data.region, data.catalogue, data.terrain);
        HitMeshLibrary library(data.catalogue, data.dataRoot.parent_path() / "assets");
        const std::size_t attached = AttachHitMeshes(world, library);
        CHECK(library.Warnings().empty());
        for (const std::string& warning : library.Warnings())
        {
            std::cerr << "    " << warning << "\n";
        }
        CHECK(attached > 1000);

        // A scattered rock's collider is a box around it; a bullet fired
        // straight down at the box's corner misses the rounded rock and
        // reaches the ground. (Not the boulders the locations place.)
        CollisionWorld collision;
        collision.SetGround([&](float x, float z) { return data.terrain.Height(x, z); });
        collision.Rebuild(world);
        int rocksTested = 0;
        int cornersMissed = 0;
        world.Colliders().ForEach([&](EntityID entity, const Collider& collider) {
            if (rocksTested >= 20 || collider.material != SurfaceMaterial::Rock || !collider.hitMesh ||
                collider.shape != ColliderShape::Box)
            {
                return;
            }
            // The rounded mossy rocks (the blockier ones, and the rock faces, fill their boxes).
            const ModelRenderable* renderable = world.ModelRenderables().Get(entity);
            bool rounded = false;
            for (const char* name : { "rock_moss_01", "rock_moss_02", "rock_moss_03", "rock_moss_04", "rock_moss_05", "rock_moss_06" })
            {
                rounded = rounded || (renderable != nullptr && renderable->model == ModelIdFromName(name));
            }
            if (!rounded)
            {
                return;
            }
            const Transform& transform = *world.Transforms().Get(entity);
            for (const LocationPlacement& placement : data.region.locations)
            {
                if (Vector2Distance(placement.position, { transform.position.x, transform.position.z }) < 30.0f)
                {
                    return;
                }
            }
            const float c = std::cos(transform.rotation.y);
            const float s = std::sin(transform.rotation.y);
            const float hx = collider.size.x * 0.5f * transform.scale.x * 0.97f;
            const float hz = collider.size.z * 0.5f * transform.scale.z * 0.97f;
            // Corner of the box, turned with the rock (same convention as the collision world).
            const Vector3 corner{ transform.position.x + hx * c + hz * s, 0.0f, transform.position.z - hx * s + hz * c };
            const float top = transform.position.y + collider.size.y * transform.scale.y + 5.0f;
            const auto hit = collision.Raycast({ corner.x, top, corner.z }, { 0.0f, -1.0f, 0.0f }, 50.0f);
            ++rocksTested;
            cornersMissed += hit && hit->entity != entity ? 1 : 0;
        });
        CHECK(rocksTested == 20);
        CHECK(cornersMissed >= 10); // Box corners are mostly empty air around a rounded rock (one of the six fills its own)
    }
}
