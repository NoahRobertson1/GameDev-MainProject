#include "navigation/NavGrid.h"

#include "world/CollisionWorld.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <queue>

namespace game
{
    namespace
    {
        constexpr int Neighbours[8][2]{ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
        constexpr float Diagonal = 1.41421356f;
        constexpr int ClearanceCap = 250; // Tenths of a cell

        // Distance (XZ) from a point to a shape's footprint; negative inside.
        float FootprintDistance(const CollisionWorld::SolidShape& shape, float x, float z)
        {
            const float dx = x - shape.centre.x;
            const float dz = z - shape.centre.z;
            if (shape.cylinder)
            {
                return std::sqrt(dx * dx + dz * dz) - shape.half.x;
            }
            // Into the box's own axes (the inverse of local -> world: x' = c*x + s*z, z' = -s*x + c*z).
            const float lx = shape.cosYaw * dx - shape.sinYaw * dz;
            const float lz = shape.sinYaw * dx + shape.cosYaw * dz;
            const float qx = std::fabs(lx) - shape.half.x;
            const float qz = std::fabs(lz) - shape.half.z;
            const float outside = std::sqrt(std::max(qx, 0.0f) * std::max(qx, 0.0f) + std::max(qz, 0.0f) * std::max(qz, 0.0f));
            return outside + std::min(std::max(qx, qz), 0.0f);
        }

        // The shape's footprint's bounding rectangle in XZ.
        void FootprintBounds(const CollisionWorld::SolidShape& shape, float& minX, float& minZ, float& maxX, float& maxZ)
        {
            float rx = shape.half.x;
            float rz = shape.half.z;
            if (!shape.cylinder)
            {
                rx = std::fabs(shape.cosYaw) * shape.half.x + std::fabs(shape.sinYaw) * shape.half.z;
                rz = std::fabs(shape.sinYaw) * shape.half.x + std::fabs(shape.cosYaw) * shape.half.z;
            }
            minX = shape.centre.x - rx;
            maxX = shape.centre.x + rx;
            minZ = shape.centre.z - rz;
            maxZ = shape.centre.z + rz;
        }
    }

    void NavGrid::Build(const World& world, const CollisionWorld& collision, Vector2 min, Vector2 max, const NavigationSettings& tuning)
    {
        settings = tuning;
        cellSize = tuning.cellSize;
        minX = min.x;
        minZ = min.y;
        width = std::max(0, static_cast<int>(std::ceil((max.x - min.x) / cellSize)));
        depth = std::max(0, static_cast<int>(std::ceil((max.y - min.y) / cellSize)));
        const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(depth);
        heights.assign(count, 0.0f);
        flags.assign(count, WalkableBit);
        clearance.assign(count, 0);
        doors.clear();
        costs.assign(count, 0.0f);
        parents.assign(count, -1);
        visited.assign(count, 0);
        searchStamp = 0;
        if (count == 0)
        {
            return;
        }

        // The ground, and where it is too steep.
        std::vector<float> ground(count);
        const float half = cellSize * 0.5f;
        for (int row = 0; row < depth; ++row)
        {
            for (int column = 0; column < width; ++column)
            {
                const std::size_t cell = static_cast<std::size_t>(row * width + column);
                const float x = minX + (static_cast<float>(column) + 0.5f) * cellSize;
                const float z = minZ + (static_cast<float>(row) + 0.5f) * cellSize;
                ground[cell] = collision.GroundHeight(x, z);
                heights[cell] = ground[cell];
                const float dx = (collision.GroundHeight(x + half, z) - collision.GroundHeight(x - half, z)) / cellSize;
                const float dz = (collision.GroundHeight(x, z + half) - collision.GroundHeight(x, z - half)) / cellSize;
                if (std::sqrt(dx * dx + dz * dz) > tuning.maxSlope)
                {
                    flags[cell] = 0;
                }
            }
        }

        const std::vector<CollisionWorld::SolidShape> shapes = collision.SolidShapes();
        // Visits the cells within `reach` of a shape's footprint: each(cell, distance).
        const auto forCellsNear = [&](const CollisionWorld::SolidShape& shape, float reach, auto each) {
            float x0 = 0.0f, z0 = 0.0f, x1 = 0.0f, z1 = 0.0f;
            FootprintBounds(shape, x0, z0, x1, z1);
            const int c0 = std::max(0, static_cast<int>(std::floor((x0 - reach - minX) / cellSize)));
            const int c1 = std::min(width - 1, static_cast<int>(std::floor((x1 + reach - minX) / cellSize)));
            const int r0 = std::max(0, static_cast<int>(std::floor((z0 - reach - minZ) / cellSize)));
            const int r1 = std::min(depth - 1, static_cast<int>(std::floor((z1 + reach - minZ) / cellSize)));
            for (int row = r0; row <= r1; ++row)
            {
                for (int column = c0; column <= c1; ++column)
                {
                    const float x = minX + (static_cast<float>(column) + 0.5f) * cellSize;
                    const float z = minZ + (static_cast<float>(row) + 0.5f) * cellSize;
                    const float distance = FootprintDistance(shape, x, z);
                    if (distance < reach)
                    {
                        each(row * width + column, distance);
                    }
                }
            }
        };

        // Floors: the top of anything low enough to stand on, under the middle of a person.
        for (const CollisionWorld::SolidShape& shape : shapes)
        {
            if (shape.movable)
            {
                continue;
            }
            const float top = shape.centre.y + shape.half.y;
            forCellsNear(shape, tuning.agentRadius * 0.5f, [&](int cell, float) {
                const std::size_t c = static_cast<std::size_t>(cell);
                if (top > heights[c] && top <= ground[c] + tuning.maxStandHeight)
                {
                    heights[c] = top;
                    flags[c] |= FloorBit;
                }
            });
        }

        // Obstacles: anything a person standing in the cell would walk into.
        for (const CollisionWorld::SolidShape& shape : shapes)
        {
            const float bottom = shape.centre.y - shape.half.y;
            const float top = shape.centre.y + shape.half.y;
            const Door* door = shape.movable ? world.Doors().Get(shape.entity) : nullptr;
            if (shape.movable && (door == nullptr || door->key == InvalidItem))
            {
                // A door is a way through (opened on the way); anything else that moves is walked round as it goes.
                // (A locked door is a wall: nobody but the one with its key goes through.)
                if (door != nullptr)
                {
                    forCellsNear(shape, tuning.agentRadius, [&](int cell, float) { doors[cell] = shape.entity; });
                }
                continue;
            }
            forCellsNear(shape, tuning.agentRadius, [&](int cell, float) {
                const std::size_t c = static_cast<std::size_t>(cell);
                if (bottom < heights[c] + tuning.agentHeight && top > heights[c] + tuning.stepHeight)
                {
                    flags[c] = 0;
                }
            });
        }
        for (auto it = doors.begin(); it != doors.end();)
        {
            it = (flags[static_cast<std::size_t>(it->first)] & WalkableBit) != 0 ? std::next(it) : doors.erase(it);
        }

        // How far each cell is from the nearest blocked one (two-pass chamfer distance, in tenths of a cell).
        for (std::size_t c = 0; c < count; ++c)
        {
            clearance[c] = (flags[c] & WalkableBit) != 0 ? ClearanceCap : 0;
        }
        const auto relax = [&](int row, int column, int dr, int dc, int step) {
            const int r = row + dr;
            const int cc = column + dc;
            if (r < 0 || r >= depth || cc < 0 || cc >= width)
            {
                return;
            }
            const std::size_t here = static_cast<std::size_t>(row * width + column);
            const int through = clearance[static_cast<std::size_t>(r * width + cc)] + step;
            if (through < clearance[here])
            {
                clearance[here] = static_cast<std::uint8_t>(through);
            }
        };
        for (int row = 0; row < depth; ++row)
        {
            for (int column = 0; column < width; ++column)
            {
                relax(row, column, -1, 0, 10);
                relax(row, column, 0, -1, 10);
                relax(row, column, -1, -1, 14);
                relax(row, column, -1, 1, 14);
            }
        }
        for (int row = depth - 1; row >= 0; --row)
        {
            for (int column = width - 1; column >= 0; --column)
            {
                relax(row, column, 1, 0, 10);
                relax(row, column, 0, 1, 10);
                relax(row, column, 1, 1, 14);
                relax(row, column, 1, -1, 14);
            }
        }
    }

    std::size_t NavGrid::WalkableCount() const
    {
        return static_cast<std::size_t>(std::count_if(flags.begin(), flags.end(), [](std::uint8_t f) { return (f & WalkableBit) != 0; }));
    }

    int NavGrid::CellAt(float x, float z) const
    {
        const int column = static_cast<int>(std::floor((x - minX) / cellSize));
        const int row = static_cast<int>(std::floor((z - minZ) / cellSize));
        if (column < 0 || row < 0 || column >= width || row >= depth)
        {
            return -1;
        }
        return row * width + column;
    }

    Vector3 NavGrid::CellCentre(int cell) const
    {
        const int column = cell % width;
        const int row = cell / width;
        return { minX + (static_cast<float>(column) + 0.5f) * cellSize, heights[static_cast<std::size_t>(cell)],
                 minZ + (static_cast<float>(row) + 0.5f) * cellSize };
    }

    bool NavGrid::Walkable(int cell) const
    {
        return cell >= 0 && cell < width * depth && (flags[static_cast<std::size_t>(cell)] & WalkableBit) != 0;
    }

    float NavGrid::Height(int cell) const
    {
        return heights[static_cast<std::size_t>(cell)];
    }

    EntityID NavGrid::DoorAt(int cell) const
    {
        const auto found = doors.find(cell);
        return found != doors.end() ? found->second : InvalidEntity;
    }

    int NavGrid::NearestWalkable(Vector3 point, float radius) const
    {
        const int centre = CellAt(point.x, point.z);
        if (Walkable(centre) && std::fabs(Height(centre) - point.y) < settings.agentHeight)
        {
            return centre;
        }
        const int reach = static_cast<int>(std::ceil(radius / cellSize));
        const int column0 = static_cast<int>(std::floor((point.x - minX) / cellSize));
        const int row0 = static_cast<int>(std::floor((point.z - minZ) / cellSize));
        int best = -1;
        float bestDistance = 1e30f;
        for (int row = row0 - reach; row <= row0 + reach; ++row)
        {
            for (int column = column0 - reach; column <= column0 + reach; ++column)
            {
                if (row < 0 || column < 0 || row >= depth || column >= width)
                {
                    continue;
                }
                const int cell = row * width + column;
                if (!Walkable(cell))
                {
                    continue;
                }
                const Vector3 at = CellCentre(cell);
                const float distance = Vector2Distance({ at.x, at.z }, { point.x, point.z }) + 2.0f * std::fabs(at.y - point.y);
                if (distance < bestDistance && Vector2Distance({ at.x, at.z }, { point.x, point.z }) <= radius)
                {
                    bestDistance = distance;
                    best = cell;
                }
            }
        }
        return best;
    }

    bool NavGrid::CanStep(int from, int to) const
    {
        if (!Walkable(from) || !Walkable(to))
        {
            return false;
        }
        const Vector3 a = CellCentre(from);
        const Vector3 b = CellCentre(to);
        const float rise = std::fabs(b.y - a.y);
        const float step = settings.stepHeight * settings.stepAllowance;
        if (((flags[static_cast<std::size_t>(from)] | flags[static_cast<std::size_t>(to)]) & FloorBit) != 0)
        {
            return rise <= step; // A step up or down: a ledge is never a slope
        }
        const float run = Vector2Distance({ a.x, a.z }, { b.x, b.z });
        return rise <= std::max(step, run * settings.maxSlope * 1.1f);
    }

    float NavGrid::StepCost(int from, int to) const
    {
        const float distance = (from % width != to % width && from / width != to / width) ? Diagonal : 1.0f;
        const float near = static_cast<float>(clearance[static_cast<std::size_t>(to)]) * 0.1f * cellSize; // Metres to the nearest obstacle
        const float crowding = std::max(0.0f, 1.0f - near / std::max(settings.nearWallDistance, 1e-3f));
        return distance * (1.0f + settings.nearWallCost * crowding);
    }

    bool NavGrid::StraightWalk(int from, int to) const
    {
        if (!Walkable(from) || !Walkable(to))
        {
            return false;
        }
        const Vector3 a = CellCentre(from);
        const Vector3 b = CellCentre(to);
        const float length = Vector2Distance({ a.x, a.z }, { b.x, b.z });
        const int samples = std::max(1, static_cast<int>(std::ceil(length / (cellSize * 0.25f))));
        int previous = from;
        for (int i = 1; i <= samples; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(samples);
            const int cell = CellAt(a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t);
            if (cell == previous)
            {
                continue;
            }
            if (!CanStep(previous, cell))
            {
                return false;
            }
            // Passing diagonally between two cells: both of the cells beside the corner must be open too.
            const int pc = previous % width;
            const int pr = previous / width;
            const int cc = cell % width;
            const int cr = cell / width;
            if (pc != cc && pr != cr && (!Walkable(pr * width + cc) || !Walkable(cr * width + pc)))
            {
                return false;
            }
            previous = cell;
        }
        return true;
    }

    std::optional<std::vector<Vector3>> NavGrid::FindPath(Vector3 from, Vector3 to) const
    {
        if (Empty())
        {
            return std::nullopt;
        }
        const int start = NearestWalkable(from, 2.0f);
        const int goal = NearestWalkable(to, 3.0f);
        if (start < 0 || goal < 0)
        {
            return std::nullopt;
        }

        // A* over the cells, 8 ways round, not cutting corners.
        if (++searchStamp == 0)
        {
            std::fill(visited.begin(), visited.end(), 0u);
            searchStamp = 1;
        }
        const Vector3 goalAt = CellCentre(goal);
        const auto estimate = [&](int cell) {
            const float dx = std::fabs(static_cast<float>(cell % width - goal % width));
            const float dz = std::fabs(static_cast<float>(cell / width - goal / width));
            return std::max(dx, dz) + (Diagonal - 1.0f) * std::min(dx, dz);
        };
        using Entry = std::pair<float, int>; // Estimated total, cell
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
        const std::size_t s = static_cast<std::size_t>(start);
        visited[s] = searchStamp;
        costs[s] = 0.0f;
        parents[s] = -1;
        open.push({ estimate(start), start });
        int expanded = 0;
        bool found = false;
        while (!open.empty())
        {
            const auto [total, cell] = open.top();
            open.pop();
            const float cost = costs[static_cast<std::size_t>(cell)];
            if (total > cost + estimate(cell) + 1e-4f)
            {
                continue; // A cheaper way here was found after this was queued
            }
            if (cell == goal)
            {
                found = true;
                break;
            }
            if (++expanded > settings.maxSearchNodes)
            {
                break;
            }
            const int column = cell % width;
            const int row = cell / width;
            for (const auto& [dc, dr] : Neighbours)
            {
                const int nc = column + dc;
                const int nr = row + dr;
                if (nc < 0 || nr < 0 || nc >= width || nr >= depth)
                {
                    continue;
                }
                const int next = nr * width + nc;
                if (!CanStep(cell, next))
                {
                    continue;
                }
                if (dc != 0 && dr != 0 && (!Walkable(row * width + nc) || !Walkable(nr * width + column)))
                {
                    continue;
                }
                const float through = cost + StepCost(cell, next);
                const std::size_t n = static_cast<std::size_t>(next);
                if (visited[n] != searchStamp || through < costs[n])
                {
                    visited[n] = searchStamp;
                    costs[n] = through;
                    parents[n] = cell;
                    open.push({ through + estimate(next), next });
                }
            }
        }
        if (!found)
        {
            return std::nullopt;
        }

        std::vector<int> cells;
        for (int cell = goal; cell != -1; cell = parents[static_cast<std::size_t>(cell)])
        {
            cells.push_back(cell);
        }
        std::reverse(cells.begin(), cells.end());

        // Straightened: from each corner, on to the furthest cell still in a straight walk.
        std::vector<Vector3> path{ { from.x, Height(start), from.z } };
        std::size_t anchor = 0;
        while (anchor + 1 < cells.size())
        {
            std::size_t next = anchor + 1;
            while (next + 1 < cells.size() && StraightWalk(cells[anchor], cells[next + 1]))
            {
                ++next;
            }
            path.push_back(CellCentre(cells[next]));
            anchor = next;
        }
        // End where asked if that is where the goal cell is.
        if (CellAt(to.x, to.z) == goal)
        {
            path.back() = { to.x, goalAt.y, to.z };
        }
        if (path.size() == 1)
        {
            path.push_back(path.back());
        }
        return path;
    }

    std::vector<EntityID> NavGrid::DoorsBetween(Vector3 from, Vector3 to) const
    {
        std::vector<EntityID> found;
        const float length = Vector2Distance({ from.x, from.z }, { to.x, to.z });
        const int samples = std::max(1, static_cast<int>(std::ceil(length / (cellSize * 0.5f))));
        for (int i = 0; i <= samples; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(samples);
            const EntityID door = DoorAt(CellAt(from.x + (to.x - from.x) * t, from.z + (to.z - from.z) * t));
            if (door != InvalidEntity && std::find(found.begin(), found.end(), door) == found.end())
            {
                found.push_back(door);
            }
        }
        return found;
    }
}
