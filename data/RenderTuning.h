#pragma once

// Rendering tuning values. Data only: the behaviour lives in src/render/.

#include <raylib.h>

namespace game
{
    // Outdoor lighting. Colours are in sRGB (as picked by eye) and converted
    // to linear before reaching the shader.
    struct Lighting
    {
        Vector3 sunDirection{ -0.5f, 0.45f, -0.4f }; // Towards the sun; ~35 degrees up, afternoon
        Color sunColor{ 255, 232, 196, 255 };
        float sunIntensity = 3.4f;
        Color skyAmbient{ 150, 170, 190, 255 };
        Color groundAmbient{ 70, 66, 52, 255 };
        float ambientIntensity = 0.5f;
        Color fogColor{ 150, 160, 166, 255 };
        float fogDensity = 0.011f;       // Per metre, at ground level
        float fogHeightFalloff = 0.035f; // Fog thins by e every ~29 m of height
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
}
