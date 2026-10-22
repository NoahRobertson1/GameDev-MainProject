#pragma once

#include "core/AssetPaths.h"
#include "data/RegionData.h"
#include "world/RegionLoader.h"
#include "world/Terrain.h"

#include <array>
#include <filesystem>
#include <string>

// The real data files (data/assets.json and the sample region), loaded once
// and shared by the tests that check them. Found by searching up from the
// working directory, like the game does.
namespace game::testdata
{
    struct LoadedRegion
    {
        bool loaded = false;
        std::string error;
        std::filesystem::path dataRoot;
        AssetCatalogue catalogue;
        RegionDefinition region;
        Terrain terrain;
    };

    inline const LoadedRegion& SampleRegion()
    {
        static const LoadedRegion loaded = [] {
            LoadedRegion result;
            const std::array<std::filesystem::path, 1> starts{ std::filesystem::current_path() };
            const auto assets = FindAssetRoot(starts);
            if (!assets)
            {
                result.error = "assets/ not found";
                return result;
            }
            result.dataRoot = assets->parent_path() / "data";

            LoadMessages messages;
            auto catalogue = LoadAssetCatalogue(result.dataRoot, "assets.json", messages);
            auto region = LoadRegion(result.dataRoot, "regions/sample_region/region.json", messages);
            if (!catalogue || !region)
            {
                result.error = messages.error;
                return result;
            }
            const std::filesystem::path directory = result.dataRoot / region->directory;
            auto terrain = LoadTerrain(directory / region->terrain.heightmap, directory / region->terrain.splatmap,
                                       region->terrain.size, region->terrain.minHeight, region->terrain.maxHeight, &result.error);
            if (!terrain)
            {
                return result;
            }
            result.catalogue = std::move(*catalogue);
            result.region = std::move(*region);
            result.terrain = std::move(*terrain);
            result.loaded = true;
            return result;
        }();
        return loaded;
    }
}
