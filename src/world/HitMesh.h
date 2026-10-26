#pragma once

#include "world/Components.h"

#include <raylib.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace game
{
    struct AssetCatalogue;
    struct ModelDefinition;
    class World;

    // The triangles of a model, for rays that must hit what is drawn rather
    // than its simple collision shape: a bullet should strike the rock's
    // surface, not the box around it. Sorted into a bounding volume
    // hierarchy, so a ray only tests the few triangles near its path.
    //
    // Everything is in the model's own space; CollisionWorld moves rays into
    // it for each placed copy.
    class HitMesh
    {
    public:
        // Three vertices per triangle.
        explicit HitMesh(std::vector<Vector3> triangleVertices);

        struct Hit
        {
            float distance = 0.0f; // In multiples of the ray's direction (which need not be unit length)
            Vector3 normal{ 0.0f, 1.0f, 0.0f }; // Unit, facing back along the ray
        };

        // Nearest triangle along origin + t * direction for 0 <= t <= maxDistance.
        // Triangles are two-sided: open meshes (branches) are hit from either side.
        std::optional<Hit> Raycast(Vector3 origin, Vector3 direction, float maxDistance) const;

        BoundingBox Bounds() const { return bounds; }
        std::size_t TriangleCount() const { return vertices.size() / 3; }

    private:
        // Leaves hold `count` triangles from `first` in `order`; inner nodes
        // (count 0) have their first child next and their second at `first`.
        struct Node
        {
            Vector3 min;
            Vector3 max;
            std::uint32_t first = 0;
            std::uint32_t count = 0;
        };

        std::uint32_t Build(std::uint32_t begin, std::uint32_t end, const std::vector<Vector3>& centroids);

        std::vector<Vector3> vertices;
        std::vector<std::uint32_t> order; // Triangle indices, grouped by leaf
        std::vector<Node> nodes;
        BoundingBox bounds{};
    };

    // The opaque triangles of a glTF file written by the asset pipeline.
    // Alpha-blended and alpha-masked primitives (needles, leaves, fern fronds)
    // are left out, so bullets pass through foliage but hit trunks and branches.
    // Returns nullptr and sets `error` if the file cannot be read.
    std::shared_ptr<const HitMesh> LoadHitMesh(const std::filesystem::path& file, std::string& error);

    // One HitMesh per catalogue model, loaded on first use from the model's
    // most detailed level: what is drawn up close, where bullet holes are seen,
    // so a hole never ends up hidden under the drawn surface.
    class HitMeshLibrary
    {
    public:
        HitMeshLibrary(const AssetCatalogue& catalogue, std::filesystem::path assetRoot);

        // nullptr if the model is unknown or its file could not be read (see Warnings()).
        std::shared_ptr<const HitMesh> Find(ModelId model);

        std::size_t Count() const; // Loaded successfully
        std::size_t TriangleCount() const;
        const std::vector<std::string>& Warnings() const { return warnings; }

    private:
        std::unordered_map<ModelId, const ModelDefinition*> definitions;
        std::filesystem::path assetRoot;
        std::unordered_map<ModelId, std::shared_ptr<const HitMesh>> meshes; // Failed loads are kept as nullptr
        std::vector<std::string> warnings;
    };

    // Gives every static, model-drawn collider in the world its model's
    // triangles (Collider::hitMesh), so bullets strike what is drawn. Call
    // after building the world and before CollisionWorld::Rebuild. Returns
    // how many colliders got one.
    std::size_t AttachHitMeshes(World& world, HitMeshLibrary& library);
}
