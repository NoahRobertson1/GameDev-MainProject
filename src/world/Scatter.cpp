#include "world/Scatter.h"

#include "world/RegionGeometry.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <unordered_map>

namespace game
{
    namespace
    {
        // std::mt19937 is the same on every platform; the standard
        // distributions are not, so random numbers are converted by hand.
        class Random
        {
        public:
            explicit Random(std::uint32_t seed) : engine(seed) {}

            float Uniform() { return static_cast<float>(engine() >> 8) * (1.0f / 16777216.0f); } // [0, 1)
            float Range(float low, float high) { return low + (high - low) * Uniform(); }
            std::size_t Index(std::size_t count) { return std::min(static_cast<std::size_t>(Uniform() * static_cast<float>(count)), count - 1); }

        private:
            std::mt19937 engine;
        };

        struct Placed
        {
            Vector2 position;
            std::size_t rule;
            float footprint;
        };

        // Placed objects, bucketed by position for fast "anything too close?" checks.
        class SpatialHash
        {
        public:
            explicit SpatialHash(float cellSize) : cellSize(cellSize) {}

            void Add(const Placed& placed)
            {
                items.push_back(placed);
                buckets[Key(Cell(placed.position.x), Cell(placed.position.y))].push_back(items.size() - 1);
            }

            template <typename Predicate>
            bool AnyWithin(Vector2 p, float radius, Predicate tooClose) const
            {
                const int reach = static_cast<int>(std::ceil(radius / cellSize));
                const int cx = Cell(p.x);
                const int cz = Cell(p.y);
                for (int dz = -reach; dz <= reach; ++dz)
                {
                    for (int dx = -reach; dx <= reach; ++dx)
                    {
                        const auto bucket = buckets.find(Key(cx + dx, cz + dz));
                        if (bucket == buckets.end())
                        {
                            continue;
                        }
                        for (const std::size_t index : bucket->second)
                        {
                            if (tooClose(items[index]))
                            {
                                return true;
                            }
                        }
                    }
                }
                return false;
            }

        private:
            int Cell(float v) const { return static_cast<int>(std::floor(v / cellSize)); }
            static std::int64_t Key(int x, int z) { return (static_cast<std::int64_t>(x) << 32) | static_cast<std::uint32_t>(z); }

            float cellSize;
            std::vector<Placed> items;
            std::unordered_map<std::int64_t, std::vector<std::size_t>> buckets;
        };

        float DistanceSquared(Vector2 a, Vector2 b)
        {
            return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
        }

        // Pitch and roll that make an object's local up follow the ground
        // normal, given its yaw (small-angle approximation, fine for slopes
        // that can be walked on).
        Vector3 AlignToGround(const Terrain& terrain, Vector2 p, float yaw)
        {
            const Vector3 normal = terrain.Normal(p.x, p.y);
            const float gx = -normal.x / normal.y; // Height gradient
            const float gz = -normal.z / normal.y;
            const float c = std::cos(yaw);
            const float s = std::sin(yaw);
            const float slopeAlongX = gx * c - gz * s; // Local +X in world is (c, -s)
            const float slopeAlongZ = gx * s + gz * c; // Local +Z in world is (s, c)
            return { -std::atan(slopeAlongZ), yaw, std::atan(slopeAlongX) };
        }
    }

    std::vector<ScatterPlacement> ScatterObjects(const RegionDefinition& region, const Terrain& terrain)
    {
        std::vector<ScatterPlacement> placements;
        if (terrain.IsEmpty())
        {
            return placements;
        }

        float largestReach = 1.0f;
        float largestFootprint = 0.0f;
        for (const ScatterRule& rule : region.scatter.rules)
        {
            largestFootprint = std::max(largestFootprint, rule.footprint);
        }
        for (const ScatterRule& rule : region.scatter.rules)
        {
            largestReach = std::max({ largestReach, rule.spacing, rule.footprint + largestFootprint });
        }
        SpatialHash placed(largestReach);

        std::vector<std::vector<Vector2>> roadLines;
        for (const RoadDefinition& road : region.roads)
        {
            roadLines.push_back(RoadCentreLine(road));
        }

        const RegionWaters waters(region.wetlands, region.rivers);
        // Where the rivers fall: nothing stands in or beside a waterfall (the
        // ground there is cut steep by the water, and whatever was set into
        // it would hang over the drop).
        struct FallZone
        {
            Vector2 lip;
            Vector2 foot;
            float reach;
        };
        std::vector<FallZone> fallZones;
        for (const RiverDefinition& river : region.rivers)
        {
            const RiverLine line = RiverCentreLine(river);
            for (const RiverFall& fall : RiverFalls(line))
            {
                const Vector2 lip = line.points[fall.lip];
                Vector2 foot = line.points[fall.foot];
                const float run = std::max(std::sqrt(DistanceSquared(lip, foot)), 1e-3f);
                // On past the foot: the pool the water lands in.
                foot = { foot.x + (foot.x - lip.x) / run * 5.0f, foot.y + (foot.y - lip.y) / run * 5.0f };
                fallZones.push_back({ lip, foot, line.halfWidth + river.bank });
            }
        }

        const float margin = 2.0f;
        const float extent = terrain.HalfSize() - margin;
        const float area = (2.0f * extent) * (2.0f * extent);

        // Rules marked `first` go before the rest. (Each rule draws its numbers by its place in
        // the list, not by when it runs, so adding one does not reshuffle the others.)
        std::vector<std::size_t> order;
        for (const bool first : { true, false })
        {
            for (std::size_t i = 0; i < region.scatter.rules.size(); ++i)
            {
                if (region.scatter.rules[i].first == first)
                {
                    order.push_back(i);
                }
            }
        }
        for (const std::size_t ruleIndex : order)
        {
            const ScatterRule& rule = region.scatter.rules[ruleIndex];
            Random random(region.scatter.seed * 2654435761u + static_cast<std::uint32_t>(ruleIndex) * 40503u + 1u);
            const auto attempts = static_cast<long long>(area / 100.0f * rule.density);

            for (long long attempt = 0; attempt < attempts; ++attempt)
            {
                const Vector2 p{ random.Range(-extent, extent), random.Range(-extent, extent) };
                // Always draw the same numbers per attempt, so changing one
                // condition does not reshuffle the whole forest.
                const float chance = random.Uniform();
                const std::size_t modelIndex = random.Index(rule.models.size());
                const float scale = random.Range(rule.minScale, rule.maxScale);
                const float yaw = random.Range(0.0f, 2.0f * std::numbers::pi_v<float>);

                // How well the ground suits this rule.
                const Terrain::LayerWeights layers = terrain.Layers(p.x, p.y);
                float suitability = 0.0f;
                for (std::size_t i = 0; i < layers.size(); ++i)
                {
                    suitability += layers[i] * rule.layerWeights[i];
                }
                const float slope = terrain.Slope(p.x, p.y);
                suitability *= 1.0f - SmoothStep(rule.maxSlope * 0.6f, rule.maxSlope, slope);
                if (rule.minSlope > 0.0f)
                {
                    suitability *= SmoothStep(rule.minSlope * 0.8f, rule.minSlope, slope);
                }
                if (rule.areaRadius > 0.0f)
                {
                    const float out = std::sqrt(DistanceSquared(p, rule.areaCentre));
                    suitability *= 1.0f - SmoothStep(rule.areaRadius - std::max(rule.areaBlend, 0.01f), rule.areaRadius, out);
                }
                if (chance >= suitability)
                {
                    continue;
                }

                // Keep out of locations, off roads and out of water.
                bool excluded = false;
                for (const LocationPlacement& location : region.locations)
                {
                    const float clear = location.location.clearRadius + rule.footprint;
                    excluded = excluded || DistanceSquared(p, location.position) < clear * clear;
                }
                for (std::size_t road = 0; road < region.roads.size() && !excluded; ++road)
                {
                    const float clear = region.roads[road].width * 0.5f + rule.footprint + 1.0f;
                    excluded = DistanceToPolyline(p, roadLines[road]).distance < clear;
                }
                const float ground = terrain.Height(p.x, p.y);
                excluded = excluded || waters.Covers(p, ground, 0.15f);
                for (const FallZone& zone : fallZones)
                {
                    const std::vector<Vector2> drop{ zone.lip, zone.foot };
                    excluded = excluded || DistanceToPolyline(p, drop).distance < zone.reach + rule.footprint;
                }
                if (excluded)
                {
                    continue;
                }

                const float sameRuleSq = rule.spacing * rule.spacing;
                const bool crowded = placed.AnyWithin(p, std::max(rule.spacing, rule.footprint + largestFootprint), [&](const Placed& other) {
                    const float limit = other.rule == ruleIndex ? sameRuleSq
                                                                 : (rule.footprint + other.footprint) * (rule.footprint + other.footprint);
                    return DistanceSquared(p, other.position) < limit;
                });
                if (crowded)
                {
                    continue;
                }

                placed.Add({ p, ruleIndex, rule.footprint });
                ScatterPlacement placement;
                placement.rule = ruleIndex;
                placement.model = rule.models[modelIndex];
                // Rest on the lowest ground under the base, so roots never float on the downhill side.
                float lowest = ground;
                const float baseRadius = rule.baseRadius * scale;
                if (baseRadius > 0.0f)
                {
                    for (int i = 0; i < 8; ++i)
                    {
                        const float angle = static_cast<float>(i) * std::numbers::pi_v<float> * 0.25f;
                        lowest = std::min(lowest, terrain.Height(p.x + std::cos(angle) * baseRadius, p.y + std::sin(angle) * baseRadius));
                    }
                }
                float facing = yaw;
                if (rule.faceDownhill)
                {
                    // The ground's normal leans downhill: the model's front (+Z) is turned that way.
                    const Vector3 normal = terrain.Normal(p.x, p.y);
                    const float lean = std::sqrt(normal.x * normal.x + normal.z * normal.z);
                    if (lean > 1e-3f)
                    {
                        facing = std::atan2(normal.x, normal.z);
                        // Set into the slope, not perched on it: its foot stands on the ground under
                        // its front (and no higher than a little above the ground under either end),
                        // so on a steep face most of it is inside the hill and only its front shows.
                        const Vector2 downhill{ normal.x / lean, normal.z / lean };
                        const Vector2 along{ -downhill.y, downhill.x };
                        const float half = rule.footprint * scale;
                        lowest = std::min(lowest, terrain.Height(p.x + downhill.x * half * 0.5f, p.y + downhill.y * half * 0.5f));
                        for (const float end : { -half, half })
                        {
                            lowest = std::min(lowest, terrain.Height(p.x + along.x * end, p.y + along.y * end) + 0.8f);
                        }
                    }
                }
                placement.position = { p.x, lowest - rule.sink * (1.0f + std::min(slope, 2.0f)), p.y };
                placement.rotation = rule.alignToGround ? AlignToGround(terrain, p, facing) : Vector3{ 0.0f, facing, 0.0f };
                placement.scale = scale;
                placements.push_back(std::move(placement));
            }
        }
        return placements;
    }
}
