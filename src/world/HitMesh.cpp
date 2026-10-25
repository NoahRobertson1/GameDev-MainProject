#include "world/HitMesh.h"

#include "data/RegionData.h"
#include "world/World.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>

namespace game
{
    namespace
    {
        constexpr std::uint32_t LeafTriangles = 4;
        constexpr float Epsilon = 1e-9f;

        Vector3 Sub(Vector3 a, Vector3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
        Vector3 Cross(Vector3 a, Vector3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
        float Dot(Vector3 a, Vector3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
        float Axis(Vector3 v, int axis) { return axis == 0 ? v.x : (axis == 1 ? v.y : v.z); }

        // Entry distance of the ray into the box, if it reaches it within [0, maxDistance].
        bool RayHitsBox(Vector3 origin, Vector3 inverse, Vector3 min, Vector3 max, float maxDistance, float& entry)
        {
            float tNear = 0.0f;
            float tFar = maxDistance;
            for (int axis = 0; axis < 3; ++axis)
            {
                const float o = Axis(origin, axis);
                const float inv = Axis(inverse, axis);
                float t1 = (Axis(min, axis) - o) * inv;
                float t2 = (Axis(max, axis) - o) * inv;
                if (std::isnan(t1) || std::isnan(t2))
                {
                    // Parallel to this axis and exactly on a face: treat as inside the slab.
                    continue;
                }
                if (t1 > t2)
                {
                    std::swap(t1, t2);
                }
                tNear = std::max(tNear, t1);
                tFar = std::min(tFar, t2);
                if (tNear > tFar)
                {
                    return false;
                }
            }
            entry = tNear;
            return true;
        }
    }

    HitMesh::HitMesh(std::vector<Vector3> triangleVertices)
        : vertices(std::move(triangleVertices))
    {
        vertices.resize(vertices.size() / 3 * 3);
        const auto triangles = static_cast<std::uint32_t>(vertices.size() / 3);
        if (triangles == 0)
        {
            return;
        }
        std::vector<Vector3> centroids(triangles);
        order.resize(triangles);
        for (std::uint32_t i = 0; i < triangles; ++i)
        {
            const Vector3 a = vertices[i * 3];
            const Vector3 b = vertices[i * 3 + 1];
            const Vector3 c = vertices[i * 3 + 2];
            centroids[i] = { (a.x + b.x + c.x) / 3.0f, (a.y + b.y + c.y) / 3.0f, (a.z + b.z + c.z) / 3.0f };
            order[i] = i;
        }
        nodes.reserve(2 * triangles / LeafTriangles + 1);
        Build(0, triangles, centroids);
        bounds = { nodes[0].min, nodes[0].max };
    }

    std::uint32_t HitMesh::Build(std::uint32_t begin, std::uint32_t end, const std::vector<Vector3>& centroids)
    {
        const auto index = static_cast<std::uint32_t>(nodes.size());
        nodes.push_back({});

        const float infinity = std::numeric_limits<float>::infinity();
        Vector3 min{ infinity, infinity, infinity };
        Vector3 max{ -infinity, -infinity, -infinity };
        Vector3 centreMin = min;
        Vector3 centreMax = max;
        for (std::uint32_t i = begin; i < end; ++i)
        {
            for (int corner = 0; corner < 3; ++corner)
            {
                const Vector3 v = vertices[order[i] * 3 + corner];
                min = { std::min(min.x, v.x), std::min(min.y, v.y), std::min(min.z, v.z) };
                max = { std::max(max.x, v.x), std::max(max.y, v.y), std::max(max.z, v.z) };
            }
            const Vector3 c = centroids[order[i]];
            centreMin = { std::min(centreMin.x, c.x), std::min(centreMin.y, c.y), std::min(centreMin.z, c.z) };
            centreMax = { std::max(centreMax.x, c.x), std::max(centreMax.y, c.y), std::max(centreMax.z, c.z) };
        }
        nodes[index].min = min;
        nodes[index].max = max;

        if (end - begin <= LeafTriangles)
        {
            nodes[index].first = begin;
            nodes[index].count = end - begin;
            return index;
        }

        // Split at the median along the axis where the triangles spread furthest.
        const Vector3 spread = Sub(centreMax, centreMin);
        const int axis = spread.x >= spread.y && spread.x >= spread.z ? 0 : (spread.y >= spread.z ? 1 : 2);
        const std::uint32_t middle = begin + (end - begin) / 2;
        std::nth_element(order.begin() + begin, order.begin() + middle, order.begin() + end,
                         [&](std::uint32_t a, std::uint32_t b) { return Axis(centroids[a], axis) < Axis(centroids[b], axis); });

        Build(begin, middle, centroids); // First child: right after this node
        const std::uint32_t second = Build(middle, end, centroids);
        nodes[index].first = second;
        nodes[index].count = 0;
        return index;
    }

    std::optional<HitMesh::Hit> HitMesh::Raycast(Vector3 origin, Vector3 direction, float maxDistance) const
    {
        if (nodes.empty())
        {
            return std::nullopt;
        }
        const Vector3 inverse{ 1.0f / direction.x, 1.0f / direction.y, 1.0f / direction.z };

        float best = maxDistance;
        std::optional<std::uint32_t> bestTriangle;
        std::uint32_t stack[64];
        int depth = 0;
        stack[depth++] = 0;
        while (depth > 0)
        {
            const Node& node = nodes[stack[--depth]];
            float entry = 0.0f;
            if (!RayHitsBox(origin, inverse, node.min, node.max, best, entry))
            {
                continue;
            }
            if (node.count == 0)
            {
                const auto self = static_cast<std::uint32_t>(&node - nodes.data());
                if (depth + 2 <= static_cast<int>(std::size(stack)))
                {
                    stack[depth++] = node.first; // Second child
                    stack[depth++] = self + 1;   // First child, tested next
                }
                continue;
            }
            for (std::uint32_t i = node.first; i < node.first + node.count; ++i)
            {
                // Moller-Trumbore, two-sided.
                const std::uint32_t triangle = order[i];
                const Vector3 a = vertices[triangle * 3];
                const Vector3 edge1 = Sub(vertices[triangle * 3 + 1], a);
                const Vector3 edge2 = Sub(vertices[triangle * 3 + 2], a);
                const Vector3 p = Cross(direction, edge2);
                const float determinant = Dot(edge1, p);
                if (std::fabs(determinant) < Epsilon)
                {
                    continue;
                }
                const float inverseDeterminant = 1.0f / determinant;
                const Vector3 s = Sub(origin, a);
                const float u = Dot(s, p) * inverseDeterminant;
                if (u < 0.0f || u > 1.0f)
                {
                    continue;
                }
                const Vector3 q = Cross(s, edge1);
                const float v = Dot(direction, q) * inverseDeterminant;
                if (v < 0.0f || u + v > 1.0f)
                {
                    continue;
                }
                const float t = Dot(edge2, q) * inverseDeterminant;
                if (t >= 0.0f && t <= best)
                {
                    best = t;
                    bestTriangle = triangle;
                }
            }
        }
        if (!bestTriangle)
        {
            return std::nullopt;
        }

        const Vector3 a = vertices[*bestTriangle * 3];
        Vector3 normal = Cross(Sub(vertices[*bestTriangle * 3 + 1], a), Sub(vertices[*bestTriangle * 3 + 2], a));
        const float length = std::sqrt(Dot(normal, normal));
        normal = length > 0.0f ? Vector3{ normal.x / length, normal.y / length, normal.z / length } : Vector3{ 0.0f, 1.0f, 0.0f };
        if (Dot(normal, direction) > 0.0f)
        {
            normal = { -normal.x, -normal.y, -normal.z };
        }
        return Hit{ best, normal };
    }

    std::shared_ptr<const HitMesh> LoadHitMesh(const std::filesystem::path& file, std::string& error)
    {
        using Json = nlohmann::json;
        std::ifstream stream(file);
        if (!stream)
        {
            error = "cannot open " + file.generic_string();
            return nullptr;
        }
        const Json gltf = Json::parse(stream, nullptr, false);
        if (gltf.is_discarded() || !gltf.contains("buffers") || !gltf.contains("accessors") || !gltf.contains("meshes"))
        {
            error = file.generic_string() + ": not a glTF file";
            return nullptr;
        }

        try
        {
            std::vector<std::vector<char>> buffers;
            for (const Json& buffer : gltf.at("buffers"))
            {
                const std::string uri = buffer.value("uri", "");
                if (uri.empty() || uri.starts_with("data:"))
                {
                    error = file.generic_string() + ": only external .bin buffers are supported";
                    return nullptr;
                }
                std::ifstream binary(file.parent_path() / uri, std::ios::binary);
                buffers.emplace_back(std::istreambuf_iterator<char>(binary), std::istreambuf_iterator<char>());
                if (buffers.back().size() < buffer.at("byteLength").get<std::size_t>())
                {
                    error = file.generic_string() + ": " + uri + " is missing or short";
                    return nullptr;
                }
            }

            // Pointer to element `index` of an accessor, with its stride.
            auto element = [&](const Json& accessor, std::size_t elementSize, std::size_t& count, std::size_t& stride) {
                const Json& view = gltf.at("bufferViews").at(accessor.at("bufferView").get<std::size_t>());
                const std::vector<char>& data = buffers.at(view.at("buffer").get<std::size_t>());
                const std::size_t offset = view.value("byteOffset", std::size_t{ 0 }) + accessor.value("byteOffset", std::size_t{ 0 });
                count = accessor.at("count").get<std::size_t>();
                stride = view.value("byteStride", elementSize);
                if (count > 0 && offset + (count - 1) * stride + elementSize > data.size())
                {
                    throw std::out_of_range("accessor runs past its buffer");
                }
                return data.data() + offset;
            };

            // The pipeline's files have no node transforms; a file that does would be misplaced.
            for (const Json& node : gltf.value("nodes", Json::array()))
            {
                if (node.contains("mesh") && (node.contains("matrix") || node.contains("translation") ||
                                              node.contains("rotation") || node.contains("scale")))
                {
                    error = file.generic_string() + ": meshes with node transforms are not supported";
                    return nullptr;
                }
            }

            const Json materials = gltf.value("materials", Json::array());
            std::vector<Vector3> vertices;
            for (const Json& mesh : gltf.at("meshes"))
            {
                for (const Json& primitive : mesh.at("primitives"))
                {
                    if (primitive.value("mode", 4) != 4 || !primitive.contains("indices"))
                    {
                        continue; // Triangle lists only
                    }
                    if (primitive.contains("material") &&
                        materials.at(primitive.at("material").get<std::size_t>()).value("alphaMode", "OPAQUE") != "OPAQUE")
                    {
                        continue; // Foliage
                    }
                    const Json& positionAccessor = gltf.at("accessors").at(primitive.at("attributes").at("POSITION").get<std::size_t>());
                    if (positionAccessor.at("componentType").get<int>() != 5126)
                    {
                        continue; // Not plain floats
                    }
                    std::size_t positionCount = 0;
                    std::size_t positionStride = 0;
                    const char* positions = element(positionAccessor, sizeof(float) * 3, positionCount, positionStride);

                    const Json& indexAccessor = gltf.at("accessors").at(primitive.at("indices").get<std::size_t>());
                    const int indexType = indexAccessor.at("componentType").get<int>();
                    const std::size_t indexSize = indexType == 5125 ? 4 : (indexType == 5123 ? 2 : (indexType == 5121 ? 1 : 0));
                    if (indexSize == 0)
                    {
                        continue;
                    }
                    std::size_t indexCount = 0;
                    std::size_t indexStride = 0;
                    const char* indices = element(indexAccessor, indexSize, indexCount, indexStride);

                    vertices.reserve(vertices.size() + indexCount);
                    for (std::size_t i = 0; i < indexCount / 3 * 3; ++i)
                    {
                        std::uint32_t index = 0;
                        std::memcpy(&index, indices + i * indexStride, indexSize); // Little-endian
                        if (index >= positionCount)
                        {
                            throw std::out_of_range("index past the vertex count");
                        }
                        float xyz[3];
                        std::memcpy(xyz, positions + index * positionStride, sizeof(xyz));
                        vertices.push_back({ xyz[0], xyz[1], xyz[2] });
                    }
                }
            }
            if (vertices.empty())
            {
                error = file.generic_string() + ": no opaque triangles";
                return nullptr;
            }
            return std::make_shared<const HitMesh>(std::move(vertices));
        }
        catch (const std::exception& exception)
        {
            error = file.generic_string() + ": " + exception.what();
            return nullptr;
        }
    }

    HitMeshLibrary::HitMeshLibrary(const AssetCatalogue& catalogue, std::filesystem::path assetRoot)
        : assetRoot(std::move(assetRoot))
    {
        for (const ModelDefinition& model : catalogue.models)
        {
            definitions[ModelIdFromName(model.name)] = &model;
        }
    }

    std::shared_ptr<const HitMesh> HitMeshLibrary::Find(ModelId model)
    {
        if (const auto found = meshes.find(model); found != meshes.end())
        {
            return found->second;
        }
        std::shared_ptr<const HitMesh> mesh;
        if (const auto definition = definitions.find(model); definition != definitions.end() && !definition->second->levels.empty())
        {
            std::string error;
            mesh = LoadHitMesh(assetRoot / definition->second->levels.front(), error);
            if (!mesh)
            {
                warnings.push_back("Model '" + definition->second->name + "': no bullet hit mesh (" + error +
                                   "); its collider is used instead");
            }
        }
        meshes[model] = mesh;
        return mesh;
    }

    std::size_t HitMeshLibrary::Count() const
    {
        return static_cast<std::size_t>(std::count_if(meshes.begin(), meshes.end(), [](const auto& entry) { return entry.second != nullptr; }));
    }

    std::size_t HitMeshLibrary::TriangleCount() const
    {
        std::size_t triangles = 0;
        for (const auto& [name, mesh] : meshes)
        {
            triangles += mesh ? mesh->TriangleCount() : 0;
        }
        return triangles;
    }

    std::size_t AttachHitMeshes(World& world, HitMeshLibrary& library)
    {
        std::size_t attached = 0;
        world.Colliders().ForEach([&](EntityID entity, Collider& collider) {
            const ModelRenderable* renderable = world.ModelRenderables().Get(entity);
            if (renderable == nullptr || collider.movable || collider.playerOnly)
            {
                return;
            }
            collider.hitMesh = library.Find(renderable->model);
            attached += collider.hitMesh ? 1 : 0;
        });
        return attached;
    }
}
