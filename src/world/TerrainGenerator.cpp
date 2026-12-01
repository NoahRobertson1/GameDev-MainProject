#include "world/TerrainGenerator.h"

#include "world/RegionGeometry.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace game
{
    namespace
    {
        // Height and painting inputs worked out per heightmap sample.
        struct SampleGrid
        {
            int samples = 0;
            float spacing = 1.0f;
            float half = 0.0f;
            std::vector<float> heights;
            std::vector<float> crest;        // 0-1: how close to a ridge crest
            std::vector<float> roadDistance; // Metres from the nearest road's edge (negative on the road)
            std::vector<float> riverBank;    // From the nearest river's edge, in bank widths (negative in the water; 1 and more: clear of it)

            std::size_t Index(int column, int row) const
            {
                return static_cast<std::size_t>(row) * static_cast<std::size_t>(samples) + static_cast<std::size_t>(column);
            }

            Vector2 Position(int column, int row) const
            {
                return { -half + static_cast<float>(column) * spacing, -half + static_cast<float>(row) * spacing };
            }

            // Bilinear, for sampling at arbitrary points while generating.
            float Bilinear(const std::vector<float>& values, float x, float z) const
            {
                const float gx = std::clamp((x + half) / spacing, 0.0f, static_cast<float>(samples - 1));
                const float gz = std::clamp((z + half) / spacing, 0.0f, static_cast<float>(samples - 1));
                const int c = std::min(static_cast<int>(gx), samples - 2);
                const int r = std::min(static_cast<int>(gz), samples - 2);
                const float fx = gx - static_cast<float>(c);
                const float fz = gz - static_cast<float>(r);
                const float top = std::lerp(values[Index(c, r)], values[Index(c + 1, r)], fx);
                const float bottom = std::lerp(values[Index(c, r + 1)], values[Index(c + 1, r + 1)], fx);
                return std::lerp(top, bottom, fz);
            }
        };

        float Distance(Vector2 a, Vector2 b)
        {
            return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
        }

        void ShapeNaturalTerrain(SampleGrid& grid, const RegionDefinition& region, const TerrainGeneratorDefinition& generator)
        {
            std::vector<std::vector<Vector2>> ridgeLines;
            for (const TerrainRidge& ridge : generator.ridges)
            {
                RoadDefinition asLine;
                asLine.points = ridge.points;
                ridgeLines.push_back(RoadCentreLine(asLine, 4.0f)); // Same smooth curve as roads
            }

            std::vector<std::vector<Vector2>> cliffLines;
            for (const TerrainCliff& cliff : generator.cliffs)
            {
                RoadDefinition asLine;
                asLine.points = cliff.points;
                cliffLines.push_back(RoadCentreLine(asLine, 4.0f));
            }

            for (int row = 0; row < grid.samples; ++row)
            {
                for (int column = 0; column < grid.samples; ++column)
                {
                    const Vector2 p = grid.Position(column, row);
                    float h = generator.baseHeight;

                    std::uint32_t octaveSeed = generator.seed;
                    for (const TerrainNoise& noise : generator.noise)
                    {
                        h += noise.amplitude * FractalNoise(p.x, p.y, noise.wavelength, noise.octaves, noise.persistence, octaveSeed);
                        octaveSeed += 104729u;
                    }

                    for (const TerrainHill& hill : generator.hills)
                    {
                        const float d = Distance(p, hill.centre);
                        h += hill.height * std::exp(-(d * d) / (2.0f * hill.radius * hill.radius));
                    }

                    float crest = 0.0f;
                    for (std::size_t i = 0; i < generator.ridges.size(); ++i)
                    {
                        const TerrainRidge& ridge = generator.ridges[i];
                        const PolylineDistance d = DistanceToPolyline(p, ridgeLines[i]);
                        // Height varies along the ridge so the crest is not a perfectly even wall.
                        const float variation = 1.0f + ridge.roughness * GradientNoise(d.along / 45.0f, static_cast<float>(i) * 13.7f, generator.seed + 31u);
                        const float profile = std::exp(-3.0f * std::pow(d.distance / std::max(ridge.width, 1.0f), 1.5f));
                        h += ridge.height * variation * profile;
                        crest = std::max(crest, profile);
                    }

                    // Escarpments: the ground to the left of the line stands higher.
                    for (std::size_t i = 0; i < generator.cliffs.size(); ++i)
                    {
                        const TerrainCliff& cliff = generator.cliffs[i];
                        const std::vector<Vector2>& line = cliffLines[i];
                        if (line.size() < 2)
                        {
                            continue;
                        }
                        // Nearest piece of the line, and which side of it.
                        float best = std::numeric_limits<float>::max();
                        float side = 0.0f;
                        float along = 0.0f;
                        float walked = 0.0f;
                        for (std::size_t s = 0; s + 1 < line.size(); ++s)
                        {
                            const Vector2 a = line[s];
                            const Vector2 b = line[s + 1];
                            const float abx = b.x - a.x;
                            const float abz = b.y - a.y;
                            const float length = std::sqrt(abx * abx + abz * abz);
                            const float t = length > 1e-4f ? std::clamp(((p.x - a.x) * abx + (p.y - a.y) * abz) / (length * length), 0.0f, 1.0f) : 0.0f;
                            const float dx = p.x - (a.x + abx * t);
                            const float dz = p.y - (a.y + abz * t);
                            const float d = std::sqrt(dx * dx + dz * dz);
                            if (d < best)
                            {
                                best = d;
                                // Left of the way it runs (x right, z towards the viewer of a map): positive.
                                side = (abz * (p.x - a.x) - abx * (p.y - a.y)) >= 0.0f ? 1.0f : -1.0f;
                                along = walked + length * t;
                            }
                            walked += length;
                        }
                        const float wander = cliff.roughness * FractalNoise(p.x, p.y, 28.0f, 2, 0.5f, generator.seed + 211u + static_cast<std::uint32_t>(i));
                        const float signedDistance = best * side + wander;
                        const float ends = SmoothStep(0.0f, cliff.taper, along) * SmoothStep(0.0f, cliff.taper, walked - along);
                        const float step = SmoothStep(-cliff.width * 0.5f, cliff.width * 0.5f, signedDistance);
                        h += cliff.height * step * ends;
                    }

                    // Hills rise beyond the playable area, so its edge looks natural.
                    const float outside = SignedDistanceOutside(p, region.playableMin, region.playableMax);
                    const float edgeVariation = 0.6f + 0.4f * GradientNoise(p.x / 70.0f, p.y / 70.0f, generator.seed + 57u);
                    h += generator.edgeHeight * edgeVariation * SmoothStep(-generator.edgeWidth * 0.25f, generator.edgeWidth, outside);

                    grid.heights[grid.Index(column, row)] = h;
                    grid.crest[grid.Index(column, row)] = crest;
                }
            }
        }

        // Wetlands: a shallow basin below the water level with a few hummocks
        // poking out, and a low bank around it so the water stays inside even
        // where the land around is lower.
        void SinkWetlands(SampleGrid& grid, const RegionDefinition& region, std::uint32_t seed)
        {
            constexpr float BankEnd = 1.9f; // The bank fades out this many radii from the centre
            for (const WetlandDefinition& wetland : region.wetlands)
            {
                for (int row = 0; row < grid.samples; ++row)
                {
                    for (int column = 0; column < grid.samples; ++column)
                    {
                        const Vector2 p = grid.Position(column, row);
                        const float t = WetlandDistance(wetland, p);
                        if (t >= BankEnd)
                        {
                            continue;
                        }

                        // Sink towards the basin inside, and towards a gently rising bank outside.
                        const float bank = wetland.waterLevel + 0.25f + (t - 1.0f) * 1.2f;
                        float target = bank;
                        if (t < 1.0f)
                        {
                            const float hummocks = 0.7f * wetland.depth * std::max(GradientNoise(p.x / 7.0f, p.y / 7.0f, seed + 71u), 0.0f);
                            target = wetland.waterLevel - wetland.depth * (1.0f - t * t) + hummocks * (1.0f - t);
                        }
                        float& h = grid.heights[grid.Index(column, row)];
                        h = std::lerp(h, target, 1.0f - SmoothStep(1.0f, 1.7f, t));

                        // Never lower than the bank around the water (where water is drawn: t < 1.5).
                        if (h < bank)
                        {
                            h = std::lerp(h, bank, SmoothStep(0.9f, 1.05f, t) * (1.0f - SmoothStep(1.5f, BankEnd, t)));
                        }
                    }
                }
            }
        }

        // Rivers: a channel along each, its bed below the water, and the
        // ground either side brought down (or, where the land is lower than
        // the water, up) to the water's edge. `river` records how far each
        // sample is from the nearest river's bank, in bank widths (0 at the
        // water's edge, negative in the water), for painting.
        void CarveRivers(SampleGrid& grid, const RegionDefinition& region, std::vector<float>& riverBank)
        {
            for (const RiverDefinition& definition : region.rivers)
            {
                const RiverLine line = RiverCentreLine(definition);
                if (line.points.size() < 2)
                {
                    continue;
                }
                const float halfWidth = line.halfWidth;
                const float reach = halfWidth + definition.bank;
                auto toIndex = [&](float x) { return std::clamp(static_cast<int>((x + grid.half) / grid.spacing), 0, grid.samples - 1); };
                const int c0 = toIndex(line.min.x - reach);
                const int c1 = toIndex(line.max.x + reach + grid.spacing);
                const int r0 = toIndex(line.min.y - reach);
                const int r1 = toIndex(line.max.y + reach + grid.spacing);
                for (int row = r0; row <= r1; ++row)
                {
                    for (int column = c0; column <= c1; ++column)
                    {
                        const Vector2 p = grid.Position(column, row);
                        const RiverNearest nearest = NearestOnRiver(line, p);
                        if (nearest.distance >= reach)
                        {
                            continue;
                        }
                        const std::size_t index = grid.Index(column, row);
                        float& h = grid.heights[index];
                        if (nearest.distance < halfWidth)
                        {
                            const float across = nearest.distance / halfWidth;
                            h = nearest.level - definition.depth * (1.0f - across * across);
                            riverBank[index] = std::min(riverBank[index], across - 1.0f);
                            continue;
                        }
                        const float t = (nearest.distance - halfWidth) / definition.bank;
                        const float shore = nearest.level + 0.12f + 1.4f * t; // A bank rising gently from the water
                        float shaped = std::lerp(h, shore, 1.0f - SmoothStep(0.0f, 1.0f, t));
                        if (shaped < nearest.level + 0.3f)
                        {
                            // Lower land: a levee keeps the water in.
                            shaped = std::lerp(shaped, nearest.level + 0.3f, 1.0f - SmoothStep(0.65f, 1.0f, t));
                        }
                        // A road keeps its height right up to the water: it crosses by a bridge.
                        const float onRoad = 1.0f - SmoothStep(0.0f, 3.0f, grid.roadDistance[index]);
                        h = std::lerp(shaped, h, onRoad);
                        riverBank[index] = std::min(riverBank[index], t);
                    }
                }
            }
        }

        // Level the ground under each location to the height at its origin.
        void FlattenLocations(SampleGrid& grid, const RegionDefinition& region)
        {
            for (const LocationPlacement& placement : region.locations)
            {
                const LocationDefinition& location = placement.location;
                if (location.flattenRadius <= 0.0f)
                {
                    continue;
                }
                const float pad = grid.Bilinear(grid.heights, placement.position.x, placement.position.y);
                for (int row = 0; row < grid.samples; ++row)
                {
                    for (int column = 0; column < grid.samples; ++column)
                    {
                        const float d = Distance(grid.Position(column, row), placement.position);
                        const float blend = 1.0f - SmoothStep(location.flattenRadius, location.flattenRadius + location.flattenBlend, d);
                        if (blend > 0.0f)
                        {
                            float& h = grid.heights[grid.Index(column, row)];
                            h = std::lerp(h, pad, blend);
                        }
                    }
                }
            }
        }

        // Roads follow a smoothed version of the ground along their centre
        // line and are level from side to side; the shoulders blend back.
        void LevelRoads(SampleGrid& grid, const RegionDefinition& region, float vergeWidth)
        {
            for (const RoadDefinition& road : region.roads)
            {
                const std::vector<Vector2> line = RoadCentreLine(road, 2.0f);
                if (line.size() < 2)
                {
                    continue;
                }

                // Height profile along the road, smoothed so it has no bumps.
                std::vector<float> profile(line.size());
                std::vector<float> along(line.size(), 0.0f);
                for (std::size_t i = 0; i < line.size(); ++i)
                {
                    profile[i] = grid.Bilinear(grid.heights, line[i].x, line[i].y);
                    along[i] = i == 0 ? 0.0f : along[i - 1] + Distance(line[i - 1], line[i]);
                }
                for (int pass = 0; pass < 3; ++pass)
                {
                    constexpr int Window = 6; // Points either side (about 12 m)
                    std::vector<float> smoothed(profile.size());
                    for (std::size_t i = 0; i < profile.size(); ++i)
                    {
                        float sum = 0.0f;
                        int count = 0;
                        for (int offset = -Window; offset <= Window; ++offset)
                        {
                            const auto j = static_cast<std::ptrdiff_t>(i) + offset;
                            if (j >= 0 && j < static_cast<std::ptrdiff_t>(profile.size()))
                            {
                                sum += profile[static_cast<std::size_t>(j)];
                                ++count;
                            }
                        }
                        smoothed[i] = sum / static_cast<float>(count);
                    }
                    profile = std::move(smoothed);
                }
                auto profileAt = [&](float s) {
                    const auto upper = std::upper_bound(along.begin(), along.end(), s);
                    if (upper == along.begin())
                    {
                        return profile.front();
                    }
                    if (upper == along.end())
                    {
                        return profile.back();
                    }
                    const std::size_t i = static_cast<std::size_t>(upper - along.begin());
                    const float t = (s - along[i - 1]) / std::max(along[i] - along[i - 1], 1e-4f);
                    return std::lerp(profile[i - 1], profile[i], t);
                };

                // Distance from each nearby sample to this road's edge, and how
                // far along the road its nearest point is. Only samples within
                // reach of a segment are visited.
                const float halfWidth = road.width * 0.5f;
                const float reach = halfWidth + std::max(road.shoulder, vergeWidth) + 2.0f * grid.spacing;
                constexpr float Far = std::numeric_limits<float>::max() * 0.5f;
                std::vector<float> edgeDistance(grid.heights.size(), Far);
                std::vector<float> nearestAlong(grid.heights.size(), 0.0f);
                auto toIndex = [&](float x) { return std::clamp(static_cast<int>((x + grid.half) / grid.spacing), 0, grid.samples - 1); };

                for (std::size_t segment = 0; segment + 1 < line.size(); ++segment)
                {
                    const Vector2 piece[2]{ line[segment], line[segment + 1] };
                    const int c0 = toIndex(std::min(piece[0].x, piece[1].x) - reach);
                    const int c1 = std::min(toIndex(std::max(piece[0].x, piece[1].x) + reach) + 1, grid.samples - 1);
                    const int r0 = toIndex(std::min(piece[0].y, piece[1].y) - reach);
                    const int r1 = std::min(toIndex(std::max(piece[0].y, piece[1].y) + reach) + 1, grid.samples - 1);
                    for (int row = r0; row <= r1; ++row)
                    {
                        for (int column = c0; column <= c1; ++column)
                        {
                            const std::size_t index = grid.Index(column, row);
                            const PolylineDistance d = DistanceToPolyline(grid.Position(column, row), piece);
                            if (d.distance - halfWidth < edgeDistance[index])
                            {
                                edgeDistance[index] = d.distance - halfWidth;
                                nearestAlong[index] = along[segment] + d.along;
                            }
                        }
                    }
                }

                for (std::size_t index = 0; index < edgeDistance.size(); ++index)
                {
                    if (edgeDistance[index] >= Far)
                    {
                        continue;
                    }
                    grid.roadDistance[index] = std::min(grid.roadDistance[index], edgeDistance[index]);
                    const float blend = 1.0f - SmoothStep(0.5f, road.shoulder, edgeDistance[index]);
                    if (blend > 0.0f)
                    {
                        grid.heights[index] = std::lerp(grid.heights[index], profileAt(nearestAlong[index]), blend);
                    }
                }
            }
        }

        std::array<std::uint8_t, 3> Paint(const SampleGrid& grid, const Terrain& terrain, const RegionDefinition& region,
                                          const TerrainGeneratorDefinition& generator, Vector2 p)
        {
            const TerrainPainting& painting = generator.painting;

            // Rock on steep slopes and along ridge crests.
            float rock = SmoothStep(painting.rockSlopeStart, painting.rockSlopeFull, terrain.Slope(p.x, p.y));
            const float crest = grid.Bilinear(grid.crest, p.x, p.y);
            const float crestNoise = 0.5f + 0.5f * GradientNoise(p.x / 9.0f, p.y / 9.0f, generator.seed + 83u);
            rock = std::max(rock, SmoothStep(0.75f, 0.95f, crest) * 0.8f * crestNoise);

            // Grassy meadows, road verges and clearings around locations.
            const float meadowNoise = FractalNoise(p.x, p.y, painting.meadowWavelength, 3, 0.5f, generator.seed + 101u);
            const float meadowThreshold = (0.5f - painting.meadowCoverage) * 0.8f;
            float grass = SmoothStep(meadowThreshold, meadowThreshold + 0.12f, meadowNoise);
            for (const Vector3& wood : painting.woods)
            {
                // Deep woods: the trees stand too close for a meadow.
                grass *= SmoothStep(wood.z - std::max(painting.woodsBlend, 0.01f), wood.z, Distance(p, { wood.x, wood.y }));
            }
            const float roadDistance = grid.Bilinear(grid.roadDistance, p.x, p.y);
            grass = std::max(grass, 1.0f - SmoothStep(0.0f, painting.roadVergeWidth, roadDistance));
            for (const LocationPlacement& placement : region.locations)
            {
                // A clearing with an uneven edge.
                const float wobble = 1.0f + 0.25f * GradientNoise(p.x / 9.0f, p.y / 9.0f, generator.seed + 113u);
                const float radius = std::max(placement.location.flattenRadius, placement.location.clearRadius * 0.6f) * wobble;
                grass = std::max(grass, 1.0f - SmoothStep(radius, radius + painting.locationGrassBlend, Distance(p, placement.position)));
            }

            // A river's bed is stones, its banks a strip of mud.
            const float riverBank = grid.Bilinear(grid.riverBank, p.x, p.y);
            const float riverBed = 1.0f - SmoothStep(-0.25f, 0.05f, riverBank);
            // (No mud where the bank is steep: beside a fall it is rock like the rest of the face.)
            const float riverMud = (1.0f - SmoothStep(0.05f, 0.3f, riverBank)) * (1.0f - riverBed) * (1.0f - rock);

            // Mud in wetlands and on the road surface.
            float wetlandMud = 0.0f;
            for (const WetlandDefinition& wetland : region.wetlands)
            {
                wetlandMud = std::max(wetlandMud, 1.0f - SmoothStep(0.95f, 1.3f, WetlandDistance(wetland, p)));
            }
            const float roadSurface = 1.0f - SmoothStep(-0.5f, 0.5f, roadDistance);

            // Layer weights (forest floor, grass, mud, rock), each overriding the ones before.
            std::array<float, 4> w{ 1.0f, 0.0f, 0.0f, 0.0f };
            auto apply = [&](std::size_t layer, float amount) {
                for (std::size_t i = 0; i < w.size(); ++i)
                {
                    w[i] = std::lerp(w[i], i == layer ? 1.0f : 0.0f, std::clamp(amount, 0.0f, 1.0f));
                }
            };
            apply(1, grass);
            apply(3, rock);
            apply(2, wetlandMud);
            apply(2, roadSurface);
            apply(2, riverMud * 0.85f);
            apply(3, riverBed * 0.8f);

            return { static_cast<std::uint8_t>(std::lround(w[1] * 255.0f)), static_cast<std::uint8_t>(std::lround(w[2] * 255.0f)),
                     static_cast<std::uint8_t>(std::lround(w[3] * 255.0f)) };
        }
    }

    GeneratedTerrain GenerateTerrain(const RegionDefinition& region, const TerrainGeneratorDefinition& generator)
    {
        const float size = region.terrain.size;
        SampleGrid grid;
        grid.samples = std::max(2, static_cast<int>(std::lround(size / std::max(generator.sampleSpacing, 0.1f))) + 1);
        grid.spacing = size / static_cast<float>(grid.samples - 1);
        grid.half = size * 0.5f;
        const std::size_t count = static_cast<std::size_t>(grid.samples) * static_cast<std::size_t>(grid.samples);
        grid.heights.assign(count, 0.0f);
        grid.crest.assign(count, 0.0f);
        grid.roadDistance.assign(count, std::numeric_limits<float>::max() * 0.5f);
        grid.riverBank.assign(count, 4.0f);

        ShapeNaturalTerrain(grid, region, generator);
        SinkWetlands(grid, region, generator.seed);
        FlattenLocations(grid, region);
        LevelRoads(grid, region, generator.painting.roadVergeWidth);
        CarveRivers(grid, region, grid.riverBank); // Last: a river cuts through a road (which needs a bridge there)

        GeneratedTerrain result;
        for (float& h : grid.heights)
        {
            if (h < region.terrain.minHeight || h > region.terrain.maxHeight)
            {
                ++result.clampedSamples;
                h = std::clamp(h, region.terrain.minHeight, region.terrain.maxHeight);
            }
        }
        result.terrain = Terrain(size, grid.samples, grid.heights);

        // One splat pixel per heightmap cell.
        result.splatSize = grid.samples - 1;
        result.splat.resize(static_cast<std::size_t>(result.splatSize) * static_cast<std::size_t>(result.splatSize));
        const float pixel = size / static_cast<float>(result.splatSize);
        for (int row = 0; row < result.splatSize; ++row)
        {
            for (int column = 0; column < result.splatSize; ++column)
            {
                const Vector2 centre{ -grid.half + (static_cast<float>(column) + 0.5f) * pixel,
                                      -grid.half + (static_cast<float>(row) + 0.5f) * pixel };
                result.splat[static_cast<std::size_t>(row) * static_cast<std::size_t>(result.splatSize) + static_cast<std::size_t>(column)] =
                    Paint(grid, result.terrain, region, generator, centre);
            }
        }
        result.terrain.SetSplat(result.splatSize, result.splatSize, result.splat);
        return result;
    }
}
