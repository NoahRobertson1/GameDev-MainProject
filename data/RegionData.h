#pragma once

// What the region, location and asset files (data/*.json) contain once loaded.
// Data only: src/world/RegionLoader reads the files into these structs and
// src/world/RegionBuilder turns them into a World. Positions are in metres,
// y is up and yaw is in radians (0 faces -Z). Field names match the JSON keys.

#include "data/RenderTuning.h"
#include "world/Components.h"

#include <raylib.h>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace game
{
    // ---------------------------------------------------------------- assets.json

    // A tiling ground material used by one terrain layer. Paths are relative to assets/.
    struct TerrainMaterialDefinition
    {
        std::string name;
        std::string color;
        std::string normal;
        std::string roughness;
        std::string occlusion;
        float tileSize = 4.0f; // Metres covered by one repeat of the textures
    };

    // A model with one or more levels of detail (glTF files, most detailed first).
    struct ModelDefinition
    {
        std::string name;
        std::vector<std::string> levels;
        std::vector<float> switchDistances; // One fewer than levels: where each next level takes over
        float impostorDistance = 0.0f;      // Beyond this, a flat camera-facing picture is drawn (0 = never)
        float drawDistance = 0.0f;          // Not drawn beyond this (0 = as far as the view distance)
        bool castsShadows = true;
        std::optional<Collider> collider;   // Solid shape given to every placed copy (scaled with it)
        // Thick enough to hide someone behind it though it stops nobody (a
        // bush, the skirts of a young fir): an upright cylinder of this radius
        // and height that sight does not pass (see SightScreen). 0: hides nothing.
        float screenRadius = 0.0f;
        float screenHeight = 0.0f;
    };

    // An animated character: one glTF file with its mesh, skeleton and
    // animation clips (made by the asset pipeline's export_character.py).
    struct CharacterDefinition
    {
        std::string name;
        std::string file;          // Relative to assets/
        std::string leftAnkle;     // Bones the walking clips are measured by
        std::string leftToe;
        std::string rightAnkle;
        std::string rightToe;
        bool castsShadows = true;

        // Bones for posing a person by hand (holding a rifle, turning the
        // upper body); optional, but a character without them cannot hold one.
        std::vector<std::string> spine;     // From above the hips up to the chest
        std::string neck;
        std::string head;
        std::vector<std::string> leftArm;   // Collarbone, upper arm, forearm, hand
        std::vector<std::string> rightArm;
        Vector3 eye{ 0.0f, 0.0f, 0.0f };    // The right eye, in the head bone's space (metres)
    };

    struct AssetCatalogue
    {
        std::vector<TerrainMaterialDefinition> terrainMaterials;
        std::vector<ModelDefinition> models;
        std::vector<CharacterDefinition> characters;
    };

    // ------------------------------------------------------------- location files

    enum class LocationObjectType
    {
        Box,       // A placeholder box, optionally solid
        Model,     // A model from the asset catalogue
        Door,      // A hinged door; position is the hinge, the panel extends along +X
        Container, // A box with a hinged lid that can be searched
        Target,    // A practice target (training dummy); position is where it stands, facing +Z
        Character, // A character from the asset catalogue, standing where it is placed (a scavenger, or a test fixture)
        Item,      // Something lying there to be picked up (an item from data/items.json); position is where it rests
        Rest,      // Somewhere to rest and save the game (a cot at a safe location): a solid box, or a model
        Interior,  // The inside of a main building (nothing is made of it): the game is saved on coming in,
                   // and the Stalker waits until the player has been inside one. Position: the centre of
                   // its floor; size: the room.
        Light      // A lamp (nothing solid or seen is made of it but its glow): position is where it shines
                   // from, `color` its colour.
    };

    // One object in a location. Positions are relative to the location's
    // origin, which sits on the ground; rotations are relative to its yaw.
    struct LocationObject
    {
        LocationObjectType type = LocationObjectType::Box;
        std::string id;                       // Doors, containers, characters: how saves name it (default: its
                                              // type and number in the location, "container2")
        Vector3 position{ 0.0f, 0.0f, 0.0f }; // Box/door/rest: centre/hinge/centre of the bottom.
                                              // Container: centre of the bottom. Model: origin.
        Vector3 rotation{ 0.0f, 0.0f, 0.0f }; // Euler angles; tilted boxes are never solid (colliders only yaw)
        Vector3 size{ 1.0f, 1.0f, 1.0f };
        float scale = 1.0f;                   // Models only
        Color color{ 130, 130, 130, 255 };
        bool solid = true;
        bool visible = true;                  // Boxes: false = collision only (the look comes from a model)
        std::string model;                    // Models; doors and containers may use one instead of boxes
        float openAngle = 0.0f;               // Doors: radians when fully open (0 = default tuning)
        float lightRange = 12.0f;             // Lights: metres it reaches...
        float lightIntensity = 3.0f;          // ...how strong...
        std::optional<Vector3> lightDirection; // ...the way a spotlight points, in the location's frame (none: all round)...
        float lightCone = 0.7f;               // ...the half-angle of its cone, radians...
        float lightFlicker = 0.0f;            // ...how much it wavers (0 steady .. 1)...
        float lightFire = 0.0f;               // ...a fire: flames this wide (metres) rise from it, and its light wavers (0: a lamp)...
        float lightGlow = 1.0f;               // ...and how big the glow seen round it is (0: none, e.g. indoors)
        std::string lock;                     // Doors: the item (its key in data/items.json) that must be carried
                                              // to open it (none: it is not locked)
        std::vector<std::pair<std::string, int>> contents; // Containers: item keys (data/items.json) and how many...
        int slots = 0;                        // ...in this many slots (0 = the default, or as many as the contents need)
        std::string item;                     // Items: its key in data/items.json...
        int quantity = 1;                     // ...and how many
        std::optional<Vector3> hinge;         // Containers: where the lid turns, relative to `position`
                                              // (default: the middle of the body's top back edge)
        std::optional<SurfaceMaterial> material; // What its collider is made of (boxes, doors, containers:
                                                 // wood by default; models: as in the asset catalogue)
        bool onGround = false;                // Stand on the terrain under the object itself rather than at the
                                              // location's ground height (`position.y` is then above the
                                              // terrain). Always true for targets and characters.
        float walkRadius = 0.0f;              // Characters: walk round a circle this wide (0 = stand still)...
        float walkSpeed = 0.0f;               // ...at this speed (metres per second)
        bool crouched = false;                // Characters: crouch
        bool dead = false;                    // Characters: a body, dead from the start (it falls where it is placed)
        bool armed = false;                   // Characters: carry a rifle (the player's kind)
        std::vector<Vector2> patrol;          // Characters: walk round these points [x, z] (in the location's own
                                              // coordinates), finding their own way between them...
        bool run = false;                     // ...running
        bool enemy = false;                   // Characters: a scavenger (armed): it notices the player and fights
                                              // (data/enemies.json); without a patrol it wanders round where it stands
        std::string group;                    // Characters (enemies): the group it belongs to (default: one group
                                              // per location, named after it)...
        std::string role;                     // ...and what it does for it: "leader", "scout", "flanker" or
                                              // "rifleman" (the default; with no leader named, the first leads)
        float radius = 3.0f;                  // Rest: the safe location's size round it (metres)
    };

    struct LocationDefinition
    {
        std::string name;
        float flattenRadius = 0.0f; // The terrain generator levels the ground this far around the origin...
        float flattenBlend = 8.0f;  // ...blending back to the natural terrain over this distance
        float clearRadius = 0.0f;   // Scattered objects (trees, rocks) keep out of this radius
        std::vector<LocationObject> objects;
    };

    // ---------------------------------------------------------------- region files

    struct LocationPlacement
    {
        std::string file;            // Relative to data/
        Vector2 position{ 0.0f, 0.0f }; // x, z; the location sits on the ground here
        float yaw = 0.0f;
        std::vector<Vector2> route;  // The round its scavengers' group walks from here: stops [x, z] in the
                                     // region's own coordinates, then home again (none: it stays here)
        float routeWait = -1.0f;     // Seconds it stays at each stop (negative: as data/enemies.json says)
        LocationDefinition location; // Loaded from `file`
    };

    // A dirt road through the region: the terrain generator levels and paints
    // it, and scattered objects keep off it.
    struct RoadDefinition
    {
        std::vector<Vector2> points; // x, z, along the centre line
        float width = 5.0f;
        float shoulder = 4.0f;       // Extra width either side blended back into the terrain
    };

    // A low, wet area with standing water at waterLevel.
    struct WetlandDefinition
    {
        Vector2 centre{ 0.0f, 0.0f };
        float radius = 30.0f;
        float waterLevel = 0.0f; // Height of the water surface
        float depth = 1.5f;      // How far below the water the ground sinks at the centre
    };

    // A river: a channel cut along a smooth line through its points, with
    // running water in it. Each point says how high the water stands there;
    // it never rises downstream. Where it drops sharply between two points
    // close together, it falls: a waterfall.
    struct RiverPoint
    {
        Vector2 position{ 0.0f, 0.0f };
        float level = 0.0f; // Height of the water surface here
    };

    struct RiverDefinition
    {
        std::vector<RiverPoint> points; // From its source down
        float width = 7.0f;             // Bank to bank
        float depth = 0.9f;             // How far below the water its bed is, mid-stream
        float bank = 9.0f;              // The ground either side is shaped down (or up) to the water over this distance
    };

    // Objects scattered over the terrain from a fixed seed: the same region
    // always gets the same forest.
    struct ScatterRule
    {
        std::string name;
        std::vector<std::string> models; // Picked at random per object
        float density = 1.0f;            // Objects per 100 square metres where conditions are ideal
        float spacing = 3.0f;            // Minimum distance between objects of this rule
        float footprint = 0.5f;          // Radius other rules' objects keep clear of
        std::array<float, 4> layerWeights{ 1.0f, 1.0f, 1.0f, 1.0f }; // How much each terrain layer suits this rule
        float maxSlope = 1.0f;           // Rise per metre; steeper ground gets nothing
        float minSlope = 0.0f;           // ...and so does flatter ground than this (cliff faces want steep ground)
        bool faceDownhill = false;       // Turned so the model's front (+Z) looks down the slope (a rock face set into a bank)
        float minScale = 1.0f;
        float maxScale = 1.0f;
        float sink = 0.0f;               // Metres pushed into the ground (more on slopes), so nothing floats
        float baseRadius = 0.0f;         // Spread of the object's base (roots), before scaling: it sits at the
                                         // lowest ground under this circle, so no side floats on a slope
        bool alignToGround = false;      // Lean to follow the slope (rocks, logs); colliders still stay upright
        // Only within areaRadius of areaCentre (0: everywhere), thinning out
        // over the last areaBlend metres: a stand of old trees, a thicket.
        Vector2 areaCentre{ 0.0f, 0.0f };
        float areaRadius = 0.0f;
        float areaBlend = 15.0f;
        // Placed before the rules without this, whatever its place in the
        // list: it takes the ground it wants and the others fill in round it.
        bool first = false;
    };

    struct ScatterDefinition
    {
        std::uint32_t seed = 1;
        std::vector<ScatterRule> rules;
    };

    // Grass on one terrain layer: tufts per square metre, and how they divide
    // between the kinds in GrassSettings (short, tall, dry, flowering).
    struct GrassLayer
    {
        float density = 0.0f;
        std::array<float, 4> mix{ 1.0f, 0.0f, 0.0f, 0.0f };
    };

    struct TerrainDefinition
    {
        float size = 512.0f;           // Metres, side to side; centred on the origin
        std::string heightmap;         // 16-bit greyscale PNG, relative to the region file
        std::string splatmap;          // RGB PNG: red, green, blue = layers 1-3; the rest is layer 0
        float minHeight = 0.0f;        // Height of a black heightmap pixel
        float maxHeight = 64.0f;       // Height of a white one
        std::array<std::string, 4> layers; // Terrain material per layer: 0 = unpainted, 1-3 = red, green, blue
    };

    struct RegionDefinition
    {
        std::string name;
        std::string directory; // Folder of the region file (heightmap and splatmap are relative to it)
        TerrainDefinition terrain;
        Vector2 playableMin{ -250.0f, -250.0f }; // x, z: invisible walls keep the player inside
        Vector2 playableMax{ 250.0f, 250.0f };
        Vector2 spawnPosition{ 0.0f, 0.0f };
        float spawnYaw = 0.0f;
        // The way out, if the region has one: the player who comes within
        // `exitRadius` of it has got out, and the game is over (see AtExit).
        bool hasExit = false;
        Vector2 exitPosition{ 0.0f, 0.0f };
        float exitRadius = 20.0f;
        // The Stalker (see ai/Stalker), if the region has one: where it starts, and the character it is.
        bool hasStalker = false;
        Vector2 stalkerPosition{ 0.0f, 0.0f };
        std::string stalkerModel;
        std::vector<LocationPlacement> locations;
        std::vector<RoadDefinition> roads;
        std::vector<WetlandDefinition> wetlands;
        std::vector<RiverDefinition> rivers;
        ScatterDefinition scatter;
        Lighting lighting; // The "fog" section overrides the default fog and mist
        std::array<GrassLayer, 4> grass; // Per terrain layer (no grass unless the region asks for it)
    };
}
