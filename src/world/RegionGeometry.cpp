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
}
