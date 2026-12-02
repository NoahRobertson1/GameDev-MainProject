#include "world/RegionGeometry.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace game
{
    namespace
    {
        Vector2 CatmullRom(Vector2 p0, Vector2 p1, Vector2 p2, Vector2 p3, float t)
        {
            const float t2 = t * t;
            const float t3 = t2 * t;
            auto blend = [&](float a, float b, float c, float d) {
                return 0.5f * (2.0f * b + (-a + c) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t2 + (-a + 3.0f * b - 3.0f * c + d) * t3);
            };
            return { blend(p0.x, p1.x, p2.x, p3.x), blend(p0.y, p1.y, p2.y, p3.y) };
        }

        float Length(Vector2 a, Vector2 b)
        {
            return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
        }

        std::uint32_t Hash(std::int32_t x, std::int32_t z, std::uint32_t seed)
        {
            std::uint32_t h = seed * 0x9E3779B9u;
            h ^= static_cast<std::uint32_t>(x) * 0x85EBCA6Bu;
            h = (h << 13) | (h >> 19);
            h ^= static_cast<std::uint32_t>(z) * 0xC2B2AE35u;
            h ^= h >> 16;
            h *= 0x7FEB352Du;
            h ^= h >> 15;
            h *= 0x846CA68Bu;
            h ^= h >> 16;
            return h;
        }

        // Dot product of the corner's pseudo-random gradient with the offset to it.
        float CornerContribution(std::int32_t cx, std::int32_t cz, float dx, float dz, std::uint32_t seed)
        {
            const float angle = static_cast<float>(Hash(cx, cz, seed) & 0xFFFFu) * (6.2831853f / 65536.0f);
            return std::cos(angle) * dx + std::sin(angle) * dz;
        }
    }

    bool AtExit(const RegionDefinition& region, Vector3 position)
    {
        const float dx = position.x - region.exitPosition.x;
        const float dz = position.z - region.exitPosition.y;
        return region.hasExit && dx * dx + dz * dz <= region.exitRadius * region.exitRadius;
    }

    std::vector<Vector2> RoadCentreLine(const RoadDefinition& road, float step)
    {
        const std::vector<Vector2>& p = road.points;
        if (p.size() < 2)
        {
            return p;
        }

        std::vector<Vector2> line{ p.front() };
        for (std::size_t i = 0; i + 1 < p.size(); ++i)
        {
            // The ends are repeated so the curve passes through the first and last points.
            const Vector2 p0 = i == 0 ? p[i] : p[i - 1];
            const Vector2 p3 = i + 2 < p.size() ? p[i + 2] : p[i + 1];
            const int pieces = std::max(1, static_cast<int>(std::ceil(Length(p[i], p[i + 1]) / step)));
            for (int piece = 1; piece <= pieces; ++piece)
            {
                line.push_back(CatmullRom(p0, p[i], p[i + 1], p3, static_cast<float>(piece) / static_cast<float>(pieces)));
            }
        }
        return line;
    }

    PolylineDistance DistanceToPolyline(Vector2 point, std::span<const Vector2> line)
    {
        PolylineDistance best{ std::numeric_limits<float>::infinity(), 0.0f };
        if (line.size() == 1)
        {
            return { Length(point, line[0]), 0.0f };
        }

        float travelled = 0.0f;
        for (std::size_t i = 0; i + 1 < line.size(); ++i)
        {
            const Vector2 a = line[i];
            const Vector2 b = line[i + 1];
            const float abx = b.x - a.x;
            const float abz = b.y - a.y;
            const float lengthSq = abx * abx + abz * abz;
            const float t = lengthSq > 0.0f ? std::clamp(((point.x - a.x) * abx + (point.y - a.y) * abz) / lengthSq, 0.0f, 1.0f) : 0.0f;
            const Vector2 closest{ a.x + abx * t, a.y + abz * t };
            const float distance = Length(point, closest);
            const float segment = std::sqrt(lengthSq);
            if (distance < best.distance)
            {
                best = { distance, travelled + t * segment };
            }
            travelled += segment;
        }
        return best;
    }

    float SignedDistanceOutside(Vector2 point, Vector2 min, Vector2 max)
    {
        const float dx = std::max(min.x - point.x, point.x - max.x);
        const float dz = std::max(min.y - point.y, point.y - max.y);
        if (dx <= 0.0f && dz <= 0.0f)
        {
            return std::max(dx, dz); // Inside: minus the distance to the nearest edge
        }
        const float ox = std::max(dx, 0.0f);
        const float oz = std::max(dz, 0.0f);
        return std::sqrt(ox * ox + oz * oz);
    }

    float GradientNoise(float x, float z, std::uint32_t seed)
    {
        const float fx = std::floor(x);
        const float fz = std::floor(z);
        const auto cx = static_cast<std::int32_t>(fx);
        const auto cz = static_cast<std::int32_t>(fz);
        const float dx = x - fx;
        const float dz = z - fz;

        // Quintic fade, so the noise has no visible creases at cell edges.
        const float ux = dx * dx * dx * (dx * (dx * 6.0f - 15.0f) + 10.0f);
        const float uz = dz * dz * dz * (dz * (dz * 6.0f - 15.0f) + 10.0f);

        const float n00 = CornerContribution(cx, cz, dx, dz, seed);
        const float n10 = CornerContribution(cx + 1, cz, dx - 1.0f, dz, seed);
        const float n01 = CornerContribution(cx, cz + 1, dx, dz - 1.0f, seed);
        const float n11 = CornerContribution(cx + 1, cz + 1, dx - 1.0f, dz - 1.0f, seed);
        const float value = std::lerp(std::lerp(n00, n10, ux), std::lerp(n01, n11, ux), uz);
        return std::clamp(value * 1.414f, -1.0f, 1.0f);
    }

    float FractalNoise(float x, float z, float wavelength, int octaves, float persistence, std::uint32_t seed)
    {
        float total = 0.0f;
        float amplitude = 1.0f;
        float normaliser = 0.0f;
        float frequency = 1.0f / std::max(wavelength, 1e-3f);
        for (int octave = 0; octave < octaves; ++octave)
        {
            total += amplitude * GradientNoise(x * frequency, z * frequency, seed + static_cast<std::uint32_t>(octave) * 7919u);
            normaliser += amplitude;
            amplitude *= persistence;
            frequency *= 2.0f;
        }
        return normaliser > 0.0f ? total / normaliser : 0.0f;
    }

    float SmoothStep(float edge0, float edge1, float x)
    {
        if (edge0 == edge1)
        {
            return x < edge0 ? 0.0f : 1.0f;
        }
        const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    float WetlandDistance(const WetlandDefinition& wetland, Vector2 point)
    {
        const float radius = std::max(wetland.radius, 1.0f);
        const auto seed = static_cast<std::uint32_t>(static_cast<std::int32_t>(wetland.centre.x * 13.0f + wetland.centre.y * 7.0f));
        const float wobble = FractalNoise(point.x, point.y, std::max(radius * 0.7f, 8.0f), 2, 0.5f, seed);
        const float dx = point.x - wetland.centre.x;
        const float dz = point.y - wetland.centre.y;
        return std::sqrt(dx * dx + dz * dz) / (radius * (1.0f + 0.45f * wobble));
    }

    RiverLine RiverCentreLine(const RiverDefinition& river, float step)
    {
        RiverLine line;
        line.halfWidth = river.width * 0.5f;
        if (river.points.size() < 2)
        {
            return line;
        }
        // The same smooth curve as roads, except that where two points are
        // close together between long stretches (a waterfall's lip and foot)
        // the curve's speed through them is held to the short stretch's
        // length: left alone it overshoots there and doubles back on itself.
        const std::vector<RiverPoint>& given = river.points;
        auto tangent = [&](std::size_t at, float span) {
            const Vector2 before = given[at > 0 ? at - 1 : at].position;
            const Vector2 after = given[at + 1 < given.size() ? at + 1 : at].position;
            Vector2 m{ (after.x - before.x) * 0.5f, (after.y - before.y) * 0.5f };
            const float length = std::sqrt(m.x * m.x + m.y * m.y);
            const float most = span * 1.5f;
            if (length > most)
            {
                m = { m.x / length * most, m.y / length * most };
            }
            return m;
        };
        line.points.push_back(given.front().position);
        for (std::size_t i = 0; i + 1 < given.size(); ++i)
        {
            const Vector2 a = given[i].position;
            const Vector2 b = given[i + 1].position;
            const float span = Length(a, b);
            const Vector2 ma = tangent(i, span);
            const Vector2 mb = tangent(i + 1, span);
            const int pieces = std::max(1, static_cast<int>(std::ceil(span / step)));
            for (int piece = 1; piece <= pieces; ++piece)
            {
                const float t = static_cast<float>(piece) / static_cast<float>(pieces);
                const float t2 = t * t;
                const float t3 = t2 * t;
                const float h00 = 2.0f * t3 - 3.0f * t2 + 1.0f;
                const float h10 = t3 - 2.0f * t2 + t;
                const float h01 = -2.0f * t3 + 3.0f * t2;
                const float h11 = t3 - t2;
                line.points.push_back({ h00 * a.x + h10 * ma.x + h01 * b.x + h11 * mb.x, h00 * a.y + h10 * ma.y + h01 * b.y + h11 * mb.y });
            }
        }
        line.along.assign(line.points.size(), 0.0f);
        for (std::size_t i = 1; i < line.points.size(); ++i)
        {
            const Vector2 a = line.points[i - 1];
            const Vector2 b = line.points[i];
            line.along[i] = line.along[i - 1] + std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
        }
        // Where along the curve each of the river's own points lies (in order).
        std::vector<float> at(river.points.size(), 0.0f);
        std::size_t from = 0;
        for (std::size_t p = 0; p < river.points.size(); ++p)
        {
            float best = std::numeric_limits<float>::max();
            std::size_t nearest = from;
            for (std::size_t i = from; i < line.points.size(); ++i)
            {
                const float dx = line.points[i].x - river.points[p].position.x;
                const float dz = line.points[i].y - river.points[p].position.y;
                if (dx * dx + dz * dz < best)
                {
                    best = dx * dx + dz * dz;
                    nearest = i;
                }
            }
            at[p] = line.along[nearest];
            from = nearest;
        }
        at.back() = line.along.back();
        line.levels.resize(line.points.size());
        std::size_t segment = 0;
        for (std::size_t i = 0; i < line.points.size(); ++i)
        {
            while (segment + 2 < at.size() && line.along[i] > at[segment + 1])
            {
                ++segment;
            }
            const float span = std::max(at[segment + 1] - at[segment], 1e-3f);
            const float t = std::clamp((line.along[i] - at[segment]) / span, 0.0f, 1.0f);
            line.levels[i] = river.points[segment].level + (river.points[segment + 1].level - river.points[segment].level) * t;
        }
        line.min = line.max = line.points.front();
        for (const Vector2 point : line.points)
        {
            line.min = { std::min(line.min.x, point.x), std::min(line.min.y, point.y) };
            line.max = { std::max(line.max.x, point.x), std::max(line.max.y, point.y) };
        }
        return line;
    }

    std::vector<RiverFall> RiverFalls(const RiverLine& river, float steepness, float leastDrop)
    {
        std::vector<RiverFall> falls;
        for (std::size_t i = 0; i + 1 < river.points.size(); ++i)
        {
            auto steep = [&](std::size_t at) {
                return river.levels[at] - river.levels[at + 1] > steepness * std::max(river.along[at + 1] - river.along[at], 1e-3f);
            };
            if (!steep(i))
            {
                continue;
            }
            std::size_t foot = i + 1;
            while (foot + 1 < river.points.size() && steep(foot))
            {
                ++foot;
            }
            if (river.levels[i] - river.levels[foot] >= leastDrop)
            {
                falls.push_back({ i, foot });
            }
            i = foot - 1;
        }
        return falls;
    }

    RiverNearest NearestOnRiver(const RiverLine& river, Vector2 point)
    {
        RiverNearest nearest;
        nearest.distance = std::numeric_limits<float>::max();
        for (std::size_t i = 0; i + 1 < river.points.size(); ++i)
        {
            const Vector2 a = river.points[i];
            const Vector2 b = river.points[i + 1];
            const float abx = b.x - a.x;
            const float abz = b.y - a.y;
            const float lengthSq = abx * abx + abz * abz;
            const float t = lengthSq > 1e-8f ? std::clamp(((point.x - a.x) * abx + (point.y - a.y) * abz) / lengthSq, 0.0f, 1.0f) : 0.0f;
            const float dx = point.x - (a.x + abx * t);
            const float dz = point.y - (a.y + abz * t);
            const float distance = std::sqrt(dx * dx + dz * dz);
            if (distance < nearest.distance)
            {
                nearest.distance = distance;
                nearest.along = river.along[i] + (river.along[i + 1] - river.along[i]) * t;
                nearest.level = river.levels[i] + (river.levels[i + 1] - river.levels[i]) * t;
            }
        }
        return nearest;
    }

    RegionWaters::RegionWaters(const std::vector<WetlandDefinition>& wetlands, const std::vector<RiverDefinition>& riverDefinitions)
        : wetlands(wetlands)
    {
        for (const RiverDefinition& river : riverDefinitions)
        {
            rivers.push_back(RiverCentreLine(river));
        }
    }

    std::optional<float> RegionWaters::LevelAt(Vector2 point, float margin) const
    {
        std::optional<float> level;
        for (const WetlandDefinition& wetland : wetlands)
        {
            if (WetlandDistance(wetland, point) < WetlandWaterReach)
            {
                level = std::max(level.value_or(wetland.waterLevel), wetland.waterLevel);
            }
        }
        for (const RiverLine& river : rivers)
        {
            const float reach = river.halfWidth + margin;
            if (river.points.size() < 2 || point.x < river.min.x - reach || point.x > river.max.x + reach ||
                point.y < river.min.y - reach || point.y > river.max.y + reach)
            {
                continue;
            }
            const RiverNearest nearest = NearestOnRiver(river, point);
            if (nearest.distance < reach)
            {
                level = std::max(level.value_or(nearest.level), nearest.level);
            }
        }
        return level;
    }

    bool RegionWaters::Covers(Vector2 point, float ground, float above) const
    {
        const std::optional<float> level = LevelAt(point);
        return level && ground < *level + above;
    }
}
