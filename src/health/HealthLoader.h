#pragma once

#include "core/LoadMessages.h"
#include "data/HealthData.h"

#include <filesystem>
#include <optional>
#include <string_view>

namespace game
{
    // Reads data/health.json into HealthDefinitions. Every body part must be
    // given; other missing values keep the defaults in data/HealthData.h.
    std::optional<HealthDefinitions> ParseHealthDefinitions(std::string_view json, std::string_view fileName,
                                                            LoadMessages& messages);
    std::optional<HealthDefinitions> LoadHealthDefinitions(const std::filesystem::path& dataRoot, std::string_view file,
                                                           LoadMessages& messages);
}
