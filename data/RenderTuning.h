#pragma once

// Rendering tuning values. Data only: the behaviour lives in src/render/.

#include <raylib.h>

#include <array>

namespace game
{
    // A lamp as the shaders see it: the nearest few to the camera are lit by each frame.
    struct LocalLight
    {
        Vector3 position{};
        float range = 0.0f;     // Metres; nothing beyond it
        Vector3 colour{};       // Linear, times its strength
        float cosOuter = -2.0f; // A spotlight: the cosine of the edge of its cone (-2: shines all round)...
        Vector3 direction{ 0.0f, -1.0f, 0.0f }; // ...the way it points...
        float cosInner = -1.5f; // ...and of where the cone is at full strength
    };
    inline constexpr int MaxLocalLights = 12;

    // Outdoor lighting. Colours are in sRGB (as picked by eye) and converted
    // to linear before reaching the shader.
    struct Lighting
    {
        // The lamps near the camera this frame (set by the renderer; not from a file).
        std::array<LocalLight, MaxLocalLights> localLights{};
        int localLightCount = 0;

        Vector3 sunDirection{ -0.5f, 0.45f, -0.4f }; // Towards the sun; ~35 degrees up, afternoon
        Color sunColor{ 255, 232, 196, 255 };
        float sunIntensity = 3.4f;
        Color skyAmbient{ 150, 170, 190, 255 };
        Color groundAmbient{ 70, 66, 52, 255 };
        float ambientIntensity = 0.5f;
        Color fogColor{ 150, 160, 166, 255 };
        float fogDensity = 0.011f;       // Per metre, at ground level
        float fogHeightFalloff = 0.035f; // Fog thins by e every ~29 m of height

        // Ground mist: a thicker, low-lying layer in drifting patches.
        float mistDensity = 0.012f;    // Per metre at mistHeight (0 = no mist)
        float mistHeight = 3.0f;       // World height where it is thickest (valley floors, wetlands)
        float mistFalloff = 0.3f;      // Thins by e every ~3.3 m above mistHeight
        float mistPatchSize = 45.0f;   // Metres across a patch
        float mistWindSpeed = 0.6f;    // Metres per second the patches drift
        float mistWindDirection = 40.0f; // Degrees; 0 = drifting north (-Z)

        float exposure = 1.0f;
    };

    struct ShadowSettings
    {
        int resolution = 4096;        // Shadow map is resolution x resolution texels
        float coverage = 120.0f;      // Metres covered by the shadow map, side to side
        float forwardShift = 0.35f;   // Fraction of the coverage to centre ahead of the camera
        float lightDistance = 250.0f; // How far back along the sun direction the light camera sits
        float normalOffsetTexels = 1.5f;
        float depthBiasMetres = 0.03f;
    };

    struct MaterialSettings
    {
        float alphaCutoff = 0.5f;      // Foliage cards are alpha-tested, not blended
        float shapeRoughness = 0.85f;  // Placeholder shapes are matte
        int anisotropicFiltering = 8;  // Keeps ground and foliage sharp at grazing angles
    };

    inline constexpr MaterialSettings DefaultMaterialSettings{};

    // How far the world is drawn, and how detail drops off with distance.
    // At ground level fog hides the far end (things 200 m away are about 99%
    // fogged), but fog thins with height, so from a hilltop you see further.
    struct ViewSettings
    {
        float viewDistance = 400.0f;       // Models and terrain beyond this are not drawn
        float nearPlane = 0.08f;           // Close enough for walls in front of the face
        float shadowDetailDistance = 35.0f; // Beyond this, shadows are cast by impostor cards instead of meshes
    };

    struct TerrainRenderSettings
    {
        int chunkCells = 64;                    // Heightmap cells per chunk side (65 x 65 vertices per mesh)
        int anisotropicFiltering = 8;
        Color waterColor{ 26, 32, 28, 255 };    // Murky, peaty water
    };

    // One kind of grass tuft: a clump of curved, tapering blades (built in code,
    // no texture), optionally with a few small flowers.
    struct GrassKind
    {
        int blades = 12;
        float height = 0.35f;       // Metres, average blade
        float width = 0.02f;        // Metres, at the base of a blade
        float spread = 0.12f;       // Radius of the clump
        Color baseColor{ 52, 68, 24, 255 };
        Color tipColor{ 118, 138, 52, 255 };
        int flowers = 0;
        Color flowerColor{ 230, 220, 150, 255 };
    };

    // Grass drawn around the camera over the terrain texture. The amount and
    // mix of kinds on each terrain layer is set per region ("grass" section).
    struct GrassSettings
    {
        float radius = 45.0f;        // Tufts beyond this are not drawn...
        float fadeStart = 30.0f;     // ...shrinking away from here so they never pop
        float cellSize = 8.0f;       // Tufts are made in square cells as the camera moves
        int cellsPerFrame = 8;       // Cells made per frame at most (spreads the work)
        Vector2 windDirection{ 0.6f, 0.8f }; // x, z
        float windStrength = 0.1f;   // Metres the tips of the tallest blades sway

        // Short, tall, dry, flowering.
        std::array<GrassKind, 4> kinds{ {
            { 12, 0.3f, 0.018f, 0.12f, { 50, 66, 22, 255 }, { 112, 132, 48, 255 }, 0, {} },
            { 9, 0.65f, 0.022f, 0.14f, { 46, 62, 22, 255 }, { 120, 136, 58, 255 }, 0, {} },
            { 10, 0.45f, 0.016f, 0.13f, { 84, 72, 40, 255 }, { 168, 150, 96, 255 }, 0, {} },
            { 8, 0.3f, 0.02f, 0.1f, { 48, 66, 24, 255 }, { 104, 128, 44, 255 }, 4, { 232, 214, 120, 255 } },
        } };
    };

    // Impostors: pictures of a model taken from several directions at load
    // time, drawn as flat cards facing the camera in place of distant copies.
    struct ImpostorSettings
    {
        int views = 8;            // Directions around the model
        int cellWidth = 256;      // Pixels per picture (height follows the model's shape)
        int maxCellHeight = 512;
        float alphaCutoff = 0.35f; // Lower than for meshes: thin twigs fade out in the small pictures
    };
}
