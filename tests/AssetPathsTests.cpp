#include "TestFramework.h"

#include "core/AssetPaths.h"

#include <array>
#include <filesystem>
#include <random>
#include <string>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        // A unique, empty directory under the system temp folder, removed on destruction.
        struct TempDirectory
        {
            std::filesystem::path path;

            TempDirectory()
            {
                std::random_device device;
                path = std::filesystem::temp_directory_path() / ("game_tests_" + std::to_string(device()));
                std::filesystem::create_directories(path);
            }

            ~TempDirectory()
            {
                std::error_code error;
                std::filesystem::remove_all(path, error);
            }
        };
    }

    TEST_CASE(AssetRootFoundInStartDirectory)
    {
        TempDirectory temp;
        std::filesystem::create_directories(temp.path / "assets");

        const std::array<std::filesystem::path, 1> starts{ temp.path };
        const auto found = FindAssetRoot(starts);
        CHECK(found.has_value() && std::filesystem::equivalent(*found, temp.path / "assets"));
    }

    TEST_CASE(AssetRootFoundInParentDirectory)
    {
        // Mirrors running build/src/Debug/game.exe from inside the repository.
        TempDirectory temp;
        std::filesystem::create_directories(temp.path / "assets");
        std::filesystem::create_directories(temp.path / "build" / "src" / "Debug");

        const std::array<std::filesystem::path, 1> starts{ temp.path / "build" / "src" / "Debug" };
        const auto found = FindAssetRoot(starts);
        CHECK(found.has_value() && std::filesystem::equivalent(*found, temp.path / "assets"));
    }

    TEST_CASE(AssetRootRespectsParentLimit)
    {
        TempDirectory temp;
        std::filesystem::create_directories(temp.path / "assets");
        std::filesystem::create_directories(temp.path / "a" / "b" / "c");

        const std::array<std::filesystem::path, 1> starts{ temp.path / "a" / "b" / "c" };
        CHECK(!FindAssetRoot(starts, 2).has_value());
        CHECK(FindAssetRoot(starts, 3).has_value());
    }

    TEST_CASE(AssetRootTriesStartsInOrder)
    {
        TempDirectory first;
        TempDirectory second;
        std::filesystem::create_directories(second.path / "assets");

        const std::array<std::filesystem::path, 2> starts{ first.path, second.path };
        const auto found = FindAssetRoot(starts, 0);
        CHECK(found.has_value() && std::filesystem::equivalent(*found, second.path / "assets"));
    }
}
