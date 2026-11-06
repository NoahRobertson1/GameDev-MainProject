#pragma once

#include "core/LoadMessages.h"
#include "data/ItemData.h"

#include <filesystem>
#include <optional>
#include <string_view>

namespace game
{
    // Reads data/items.json into ItemDefinitions: every key unique, every
    // item a known kind with a positive stack size, a weapon's ammunition
    // one of the items, and the player's starting kit made of them and
    // fitting their inventory. Missing values keep the defaults in
    // data/ItemData.h.
    std::optional<ItemDefinitions> ParseItemDefinitions(std::string_view json, std::string_view fileName, LoadMessages& messages);
    std::optional<ItemDefinitions> LoadItemDefinitions(const std::filesystem::path& dataRoot, std::string_view file,
                                                       LoadMessages& messages);
}
