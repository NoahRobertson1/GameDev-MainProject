#pragma once

// Which models and textures the game loads. Data only: loading lives in
// src/render/ModelLibrary. Paths are relative to assets/.

#include <array>
#include <string_view>

namespace game::AssetManifest
{
    // A model exported at two levels of detail (the most detailed first).
    struct LodModelAsset
    {
        std::string_view name;
        std::array<std::string_view, 2> levelFiles;
        float switchDistance; // Metres from the camera where the second level takes over
    };

    // A flat, tiled ground material.
    struct GroundAsset
    {
        std::string_view name;
        float size;       // Metres, side to side
        float tileSize;   // Metres covered by one repeat of the textures
        std::string_view colorTexture;
        std::string_view normalTexture;
        std::string_view roughnessTexture;
        std::string_view occlusionTexture;
    };

    // Poly Haven fir_tree_01, variants a/b/c (see ATTRIBUTION.md). Their LOD1
    // (~70k-180k triangles) switches to LOD2 (~30k-70k) at 40 m.
    inline constexpr std::array<LodModelAsset, 3> FirTrees{ {
        { "fir_tree_01_a", { "models/fir_tree_01/fir_tree_01_a_lod1.gltf", "models/fir_tree_01/fir_tree_01_a_lod2.gltf" }, 40.0f },
        { "fir_tree_01_b", { "models/fir_tree_01/fir_tree_01_b_lod1.gltf", "models/fir_tree_01/fir_tree_01_b_lod2.gltf" }, 40.0f },
        { "fir_tree_01_c", { "models/fir_tree_01/fir_tree_01_c_lod1.gltf", "models/fir_tree_01/fir_tree_01_c_lod2.gltf" }, 40.0f },
    } };

    // AmbientCG Ground037 (see ATTRIBUTION.md).
    inline constexpr GroundAsset ForestGround{
        "forest_ground",
        160.0f,
        4.0f,
        "textures/ground037/ground037_color.jpg",
        "textures/ground037/ground037_normal_gl.jpg",
        "textures/ground037/ground037_roughness.jpg",
        "textures/ground037/ground037_ao.jpg",
    };
}
