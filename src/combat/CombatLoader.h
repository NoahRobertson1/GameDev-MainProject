#pragma once

#include "core/LoadMessages.h"
#include "data/CombatData.h"

#include <filesystem>
#include <optional>
#include <string_view>

namespace game
{
    // Reads data/weapons.json into CombatDefinitions. Angles are in degrees
    // in the file and radians in the structs; missing values keep the
    // defaults in data/CombatData.h.
    std::optional<CombatDefinitions> ParseCombatDefinitions(std::string_view json, std::string_view fileName,
                                                            LoadMessages& messages);
    std::optional<CombatDefinitions> LoadCombatDefinitions(const std::filesystem::path& dataRoot, std::string_view file,
                                                           LoadMessages& messages);
}
