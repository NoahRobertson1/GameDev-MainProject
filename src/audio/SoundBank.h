#pragma once

#include "core/LoadMessages.h"
#include "data/AudioData.h"

#include <filesystem>
#include <optional>
#include <string_view>

namespace game
{
    // Reads data/sounds.json. Every layer must name another sound in the file
    // (a sound cannot be its own layer), and a sound needs folders or layers.
    std::optional<SoundBankDefinition> ParseSoundBank(std::string_view json, std::string_view fileName, LoadMessages& messages);
    std::optional<SoundBankDefinition> LoadSoundBank(const std::filesystem::path& dataRoot, std::string_view file,
                                                     LoadMessages& messages);

    const SoundDefinition* FindSound(const SoundBankDefinition& bank, std::string_view name);

    // The clip files of a sound (relative to assets/, sorted), found by
    // listing its folders under `assetRoot`.
    std::vector<std::filesystem::path> ListSoundClips(const SoundDefinition& sound, const std::filesystem::path& assetRoot);
}
