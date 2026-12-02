#pragma once

#include "world/Components.h"
#include "world/Entity.h"

#include <raylib.h>

#include <functional>
#include <optional>
#include <vector>

namespace game
{
    // Height of the ground surface at (x, z). Gameplay (collision) and
    // rendering (the ground mesh) use the same function so they always agree.
    using GroundHeightFunction = std::function<float(float x, float z)>;

    // What the ground is made of at (x, z) (from the terrain layers).
    using GroundMaterialFunction = std::function<SurfaceMaterial(float x, float z)>;

    struct RayHit
    {
        EntityID entity = InvalidEntity; // InvalidEntity when the ground was hit
        float distance = 0.0f;
        Vector3 point{ 0.0f, 0.0f, 0.0f };
        Vector3 normal{ 0.0f, 1.0f, 0.0f };
        SurfaceMaterial material = SurfaceMaterial::Dirt;
        bool movable = false; // The shape hit moves (a door, a target)
    };

    // The questions gameplay asks about the physical world: where the ground
    // is, what is solid, and what a line of sight hits. Movement, interaction,
    // combat and AI use only this interface, so the world behind it can change
    // (e.g. flat ground now, heightmap terrain in Milestone 3) without
    // rewriting them.
    //
    // Characters are upright cylinders described by their feet position,
    // radius and height.
    class WorldQuery
    {
    public:
        virtual ~WorldQuery() = default;

        // Height of the ground (terrain) at a point.
        virtual float GroundHeight(float x, float z) const = 0;

        // Highest surface a character standing at `feet` can stand on: the
        // ground, or the top of any solid shape no more than stepHeight above
        // the feet (kerbs, steps, low platforms).
        virtual float SupportHeight(Vector3 feet, float radius, float stepHeight) const = 0;

        // Pushes a character out of solid shapes and returns its corrected feet
        // position. Shapes low enough to step onto are not treated as walls.
        // The horizontal direction of each push is appended to contactNormals.
        virtual Vector3 ResolveCharacter(Vector3 feet, float radius, float height, float stepHeight,
                                         std::vector<Vector3>* contactNormals = nullptr) const = 0;

        // Whether a character-sized cylinder would overlap anything solid,
        // ignoring shapes that end below feet.y + ignoreBelow.
        virtual bool OverlapsCharacter(Vector3 feet, float radius, float height, float ignoreBelow) const = 0;

        // Nearest solid shape or ground hit along a ray, within maxDistance.
        // Shapes that only stop characters (the edge of the map) are ignored.
        virtual std::optional<RayHit> Raycast(Vector3 origin, Vector3 direction, float maxDistance) const = 0;

        // Whether something that hides without being solid (a bush, a
        // thicket: see SightScreen) stands between two points. Nothing a
        // ray hits: ask both to know whether one place is seen from another.
        virtual bool Screened(Vector3 /*from*/, Vector3 /*to*/) const { return false; }
    };
}
