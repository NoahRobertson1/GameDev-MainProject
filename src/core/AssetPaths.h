#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string_view>

namespace game
{
    // Looks for an "assets" directory in each start directory and up to
    // maxParentLevels of its parents, returning the first one found.
    std::optional<std::filesystem::path> FindAssetRoot(std::span<const std::filesystem::path> searchStarts,
                                                       int maxParentLevels = 4);

    // Resolves asset paths relative to the project's assets/ directory.
    // Initialise once at startup; works whether the game is launched from the
    // repository root, the build directory or next to the executable.
    namespace Assets
    {
        // Searches from the working directory and the executable's directory.
        // Returns false (and logs an error) if no assets directory is found.
        bool Init(const std::filesystem::path& executableDirectory);

        const std::filesystem::path& Root();

        // e.g. Path("models/fir_tree_01/fir_tree_01_a_lod1.gltf")
        std::filesystem::path Path(std::string_view relative);

        // The data/ directory next to assets/ (regions, locations, the asset catalogue).
        const std::filesystem::path& DataRoot();
        std::filesystem::path DataPath(std::string_view relative);
    }
}
