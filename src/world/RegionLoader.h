#pragma once

#include "data/RegionData.h"
#include "data/TerrainGeneratorData.h"
#include "core/LoadMessages.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace game
{
    // Reads the JSON data files into the structs in data/RegionData.h.
    //
    // Angles in the files are in degrees (easier to write by hand) and are
    // converted to radians. Missing optional values keep the structs'
    // defaults. Wrong types, missing required values and unknown names are
    // errors (see LoadMessages).

    std::optional<AssetCatalogue> ParseAssetCatalogue(std::string_view json, std::string_view fileName, LoadMessages& messages);
    std::optional<LocationDefinition> ParseLocation(std::string_view json, std::string_view fileName, LoadMessages& messages);

    // Location placements are listed, but their files are not loaded.
    std::optional<RegionDefinition> ParseRegion(std::string_view json, std::string_view fileName, LoadMessages& messages);
    // The region file's "generator" section (defaults if there is none).
    std::optional<TerrainGeneratorDefinition> ParseTerrainGenerator(std::string_view json, std::string_view fileName,
                                                                    LoadMessages& messages);

    // From files. Region and location paths in messages are relative to `dataRoot`.
    std::optional<AssetCatalogue> LoadAssetCatalogue(const std::filesystem::path& dataRoot, std::string_view file,
                                                     LoadMessages& messages);
    // Also loads every placed location's file.
    std::optional<RegionDefinition> LoadRegion(const std::filesystem::path& dataRoot, std::string_view file,
                                               LoadMessages& messages);
    std::optional<TerrainGeneratorDefinition> LoadTerrainGenerator(const std::filesystem::path& dataRoot, std::string_view file,
                                                                   LoadMessages& messages);

    // A file of only a region's "light" and "fog" sections, over `lighting` (false, and nothing changed, if it
    // cannot be read): another time of day for the same region.
    bool LoadLighting(const std::filesystem::path& dataRoot, std::string_view file, Lighting& lighting, LoadMessages& messages);

    const ModelDefinition* FindModel(const AssetCatalogue& catalogue, std::string_view name);
    const CharacterDefinition* FindCharacter(const AssetCatalogue& catalogue, std::string_view name);
    const TerrainMaterialDefinition* FindTerrainMaterial(const AssetCatalogue& catalogue, std::string_view name);
}
