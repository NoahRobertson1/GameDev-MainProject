#pragma once

#include "data/NavigationTuning.h"
#include "world/Entity.h"

#include <raylib.h>

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace game
{
    class CollisionWorld;
    class World;

    // Where people can walk, as a grid of square cells over an area (the
    // playable part of a region). Each cell knows the height a person stands
    // at there (the ground, or a floor on top of it), whether a person fits
    // there, and how close the nearest obstacle is. Neighbouring cells are
    // joined if one can step from one to the other (a stair, not a wall; a
    // slope, not a cliff). Doors are walkable: a closed one is opened on the way.
    class NavGrid
    {
    public:
        // Builds the grid over [minX, maxX] x [minZ, maxZ] from the collision
        // world's ground and solid shapes (at that moment: doors closed).
        void Build(const World& world, const CollisionWorld& collision, Vector2 min, Vector2 max, const NavigationSettings& settings);

        bool Empty() const { return width == 0; }
        int Width() const { return width; }
        int Depth() const { return depth; }
        float CellSize() const { return cellSize; }
        std::size_t WalkableCount() const;

        // The cell a point is in (-1 outside the grid), and a cell's middle at standing height.
        int CellAt(float x, float z) const;
        Vector3 CellCentre(int cell) const;
        bool Walkable(int cell) const;
        float Height(int cell) const;
        EntityID DoorAt(int cell) const; // InvalidEntity if the cell is not in a doorway

        // The walkable cell nearest to `point` within `radius` metres (-1 if none).
        int NearestWalkable(Vector3 point, float radius) const;

        // A path from `from` to `to`: the points to walk through, the first
        // where the walking starts, the last at (or nearest the walkable cell
        // to) `to`. Straightened where a straight line stays walkable.
        // std::nullopt if there is no way there.
        std::optional<std::vector<Vector3>> FindPath(Vector3 from, Vector3 to) const;

        // Whether a person can walk straight from one cell to the other,
        // every cell on the way walkable and stepped between.
        bool StraightWalk(int from, int to) const;

        // The doors a path's segment passes through, in order.
        std::vector<EntityID> DoorsBetween(Vector3 from, Vector3 to) const;

    private:
        static constexpr std::uint8_t WalkableBit = 1;
        static constexpr std::uint8_t FloorBit = 2; // Standing on something (a floor, a step), not the ground

        bool CanStep(int from, int to) const;
        float StepCost(int from, int to) const;

        float minX = 0.0f;
        float minZ = 0.0f;
        float cellSize = 0.5f;
        int width = 0;
        int depth = 0;
        NavigationSettings settings;
        std::vector<float> heights;
        std::vector<std::uint8_t> flags;
        std::vector<std::uint8_t> clearance; // Distance to the nearest obstacle, in tenths of a cell (capped)
        std::unordered_map<int, EntityID> doors;

        // Search scratch, reused between searches.
        mutable std::vector<float> costs;
        mutable std::vector<int> parents;
        mutable std::vector<std::uint32_t> visited;
        mutable std::uint32_t searchStamp = 0;
    };
}
