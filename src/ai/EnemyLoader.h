#pragma once

#include "core/LoadMessages.h"
#include "data/EnemyData.h"

#include <filesystem>
#include <optional>
#include <string_view>

namespace game
{
    // Reads data/enemies.json into EnemyDefinitions. Angles are in degrees in
    // the file and radians in the structs; missing values keep the defaults
    // in data/EnemyData.h.
    std::optional<EnemyDefinitions> ParseEnemyDefinitions(std::string_view json, std::string_view fileName, LoadMessages& messages);
    std::optional<EnemyDefinitions> LoadEnemyDefinitions(const std::filesystem::path& dataRoot, std::string_view file,
                                                         LoadMessages& messages);
}
