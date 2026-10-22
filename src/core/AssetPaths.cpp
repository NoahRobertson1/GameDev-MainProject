#include "core/AssetPaths.h"

#include "core/Log.h"

#include <array>
#include <system_error>

namespace game
{
    std::optional<std::filesystem::path> FindAssetRoot(std::span<const std::filesystem::path> searchStarts,
                                                       int maxParentLevels)
    {
        for (const std::filesystem::path& start : searchStarts)
        {
            std::error_code error;
            std::filesystem::path directory = std::filesystem::weakly_canonical(start, error);
            if (error)
            {
                continue;
            }

            for (int level = 0; level <= maxParentLevels; ++level)
            {
                const std::filesystem::path candidate = directory / "assets";
                if (std::filesystem::is_directory(candidate, error))
                {
                    return candidate;
                }
                if (!directory.has_parent_path() || directory.parent_path() == directory)
                {
                    break;
                }
                directory = directory.parent_path();
            }
        }
        return std::nullopt;
    }

    namespace Assets
    {
        namespace
        {
            std::filesystem::path root;
            std::filesystem::path dataRoot;
        }

        bool Init(const std::filesystem::path& executableDirectory)
        {
            std::error_code error;
            const std::array<std::filesystem::path, 2> starts{ std::filesystem::current_path(error), executableDirectory };

            if (const std::optional<std::filesystem::path> found = FindAssetRoot(starts))
            {
                root = *found;
                dataRoot = root.parent_path() / "data";
                Log::Info("Asset directory: '{}'", root.string());
                if (!std::filesystem::is_directory(dataRoot, error))
                {
                    Log::Error("Data directory '{}' is missing", dataRoot.string());
                    return false;
                }
                return true;
            }

            Log::Error("Could not find the assets directory (searched from '{}' and '{}')",
                       starts[0].string(), starts[1].string());
            return false;
        }

        const std::filesystem::path& Root()
        {
            return root;
        }

        std::filesystem::path Path(std::string_view relative)
        {
            return root / std::filesystem::path(relative);
        }

        const std::filesystem::path& DataRoot()
        {
            return dataRoot;
        }

        std::filesystem::path DataPath(std::string_view relative)
        {
            return dataRoot / std::filesystem::path(relative);
        }
    }
}
