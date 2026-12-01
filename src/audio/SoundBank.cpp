#include "audio/SoundBank.h"

#include "core/JsonReader.h"

#include <algorithm>
#include <set>
#include <string>
#include <system_error>

namespace game
{
    namespace
    {
        using namespace datafile;

        SoundDefinition ReadSound(const std::string& name, const Json& value, const std::string& path, Context& context)
        {
            ObjectReader reader(value, path, context);
            SoundDefinition sound;
            sound.name = name;
            if (const Json* folder = reader.Find("folder"))
            {
                if (!folder->is_string())
                {
                    context.Fail(Join(path, "folder"), "expected a string");
                }
                else
                {
                    sound.folders.push_back(folder->get<std::string>());
                }
            }
            for (std::string& folder : reader.Strings("folders"))
            {
                sound.folders.push_back(std::move(folder));
            }
            sound.layers = reader.Strings("layers");
            sound.volume = reader.Number("volume", sound.volume);
            sound.pitch = reader.Numbers<2>("pitch", sound.pitch);
            sound.volumeVariation = reader.Numbers<2>("volumeVariation", sound.volumeVariation);
            sound.minDistance = reader.Number("minDistance", sound.minDistance);
            sound.maxDistance = reader.Number("maxDistance", sound.maxDistance);
            sound.rolloff = reader.Number("rolloff", sound.rolloff);
            if (reader.Find("fade") != nullptr)
            {
                sound.fade = reader.Numbers<4>("fade", {});
            }
            sound.delayed = reader.Boolean("delayed", sound.delayed);
            sound.voices = reader.Integer("voices", sound.voices);
            sound.duckAmbience = reader.Number("duckAmbience", sound.duckAmbience);

            if (context.Failed())
            {
                return sound;
            }
            if (sound.folders.empty() == sound.layers.empty())
            {
                context.Fail(path, "needs either \"folder\"/\"folders\" or \"layers\"");
            }
            else if (sound.minDistance <= 0.0f || sound.maxDistance <= sound.minDistance)
            {
                context.Fail(path, "needs 0 < minDistance < maxDistance");
            }
            else if (sound.pitch[0] <= 0.0f || sound.pitch[1] < sound.pitch[0])
            {
                context.Fail(Join(path, "pitch"), "expected [lowest, highest] above zero");
            }
            else if (sound.voices < 1)
            {
                context.Fail(Join(path, "voices"), "must be at least 1");
            }
            else if (sound.fade && !std::is_sorted(sound.fade->begin(), sound.fade->end()))
            {
                context.Fail(Join(path, "fade"), "distances must not decrease");
            }
            else if (sound.duckAmbience < 0.0f || sound.duckAmbience > 1.0f)
            {
                context.Fail(Join(path, "duckAmbience"), "must be between 0 and 1");
            }
            return sound;
        }
    }

    std::optional<SoundBankDefinition> ParseSoundBank(std::string_view json, std::string_view fileName, LoadMessages& messages)
    {
        Context context{ messages, std::string(fileName) };
        const std::optional<Json> document = Parse(json, context);
        if (!document)
        {
            return std::nullopt;
        }

        SoundBankDefinition bank;
        {
            ObjectReader reader(*document, "", context);
            bank.speedOfSound = reader.Number("speedOfSound", bank.speedOfSound);
            bank.masterVolume = reader.Number("masterVolume", bank.masterVolume);
            bank.behindAttenuation = reader.Number("behindAttenuation", bank.behindAttenuation);
            bank.duckRecovery = reader.Number("duckRecovery", bank.duckRecovery);
            if (const Json* sounds = reader.Find("sounds", true))
            {
                if (!sounds->is_object())
                {
                    context.Fail("sounds", "expected an object of named sounds");
                }
                else
                {
                    for (const auto& [name, value] : sounds->items())
                    {
                        if (context.Failed())
                        {
                            break;
                        }
                        bank.sounds.push_back(ReadSound(name, value, Join("sounds", name), context));
                    }
                }
            }
            reader.ForEach("ambience", [&](const Json& element, const std::string& elementPath) {
                ObjectReader ambienceReader(element, elementPath, context);
                AmbienceDefinition ambience;
                ambience.file = ambienceReader.String("file", {}, true);
                ambience.volume = ambienceReader.Number("volume", ambience.volume);
                ambience.emitter = ambienceReader.String("emitter");
                ambience.fade = ambienceReader.Number("fade", ambience.fade);
                ambience.nearDistance = ambienceReader.Number("nearDistance", ambience.nearDistance);
                ambience.range = ambienceReader.Number("range", ambience.range);
                if (!context.Failed() && (ambience.nearDistance < 0.0f || ambience.range <= 0.0f))
                {
                    context.Fail(elementPath, "nearDistance must not be negative, and range positive");
                }
                bank.ambience.push_back(std::move(ambience));
            });
            reader.ForEach("ambientEvents", [&](const Json& element, const std::string& elementPath) {
                ObjectReader eventReader(element, elementPath, context);
                AmbientEventDefinition event;
                event.sound = eventReader.String("sound", {}, true);
                event.interval = eventReader.Numbers<2>("interval", event.interval);
                event.distance = eventReader.Numbers<2>("distance", event.distance);
                event.height = eventReader.Numbers<2>("height", event.height);
                if (eventReader.Find("repeat") != nullptr)
                {
                    const std::array<float, 2> repeat = eventReader.Numbers<2>("repeat", { 1.0f, 1.0f });
                    event.repeat = { static_cast<int>(repeat[0]), static_cast<int>(repeat[1]) };
                }
                event.repeatGap = eventReader.Numbers<2>("repeatGap", event.repeatGap);
                event.pitch = eventReader.Numbers<2>("pitch", event.pitch);
                event.hush = eventReader.Number("hush", event.hush);
                if (context.Failed())
                {
                    return;
                }
                if (event.interval[0] <= 0.0f || event.interval[1] < event.interval[0])
                {
                    context.Fail(Join(elementPath, "interval"), "expected [shortest, longest] above zero");
                }
                else if (event.distance[0] < 0.0f || event.distance[1] < event.distance[0])
                {
                    context.Fail(Join(elementPath, "distance"), "expected [nearest, farthest], not negative");
                }
                else if (event.height[1] < event.height[0])
                {
                    context.Fail(Join(elementPath, "height"), "expected [lowest, highest]");
                }
                else if (event.repeat[0] < 1 || event.repeat[1] < event.repeat[0])
                {
                    context.Fail(Join(elementPath, "repeat"), "expected [fewest, most] phrases, at least 1");
                }
                else if (event.repeatGap[0] <= 0.0f || event.repeatGap[1] < event.repeatGap[0])
                {
                    context.Fail(Join(elementPath, "repeatGap"), "expected [shortest, longest] above zero");
                }
                else if (event.pitch[0] <= 0.0f || event.pitch[1] < event.pitch[0])
                {
                    context.Fail(Join(elementPath, "pitch"), "expected [lowest, highest] above zero");
                }
                else if (event.hush < 0.0f)
                {
                    context.Fail(Join(elementPath, "hush"), "must not be negative");
                }
                bank.ambientEvents.push_back(std::move(event));
            });
        }

        // Every layer must be another sound, and layers cannot nest in a loop.
        std::set<std::string, std::less<>> names;
        for (const SoundDefinition& sound : bank.sounds)
        {
            names.insert(sound.name);
        }
        for (const SoundDefinition& sound : bank.sounds)
        {
            for (const std::string& layer : sound.layers)
            {
                if (context.Failed())
                {
                    break;
                }
                const SoundDefinition* layered = FindSound(bank, layer);
                if (layered == nullptr)
                {
                    context.Fail(Join("sounds", sound.name) + ".layers", "unknown sound '" + layer + "'");
                }
                else if (!layered->layers.empty())
                {
                    context.Fail(Join("sounds", sound.name) + ".layers", "'" + layer + "' is itself a group (layers cannot nest)");
                }
            }
        }

        for (std::size_t i = 0; i < bank.ambientEvents.size() && !context.Failed(); ++i)
        {
            if (FindSound(bank, bank.ambientEvents[i].sound) == nullptr)
            {
                context.Fail(Join(Index("ambientEvents", i), "sound"), "unknown sound '" + bank.ambientEvents[i].sound + "'");
            }
        }

        if (context.Failed())
        {
            return std::nullopt;
        }
        return bank;
    }

    std::optional<SoundBankDefinition> LoadSoundBank(const std::filesystem::path& dataRoot, std::string_view file,
                                                     LoadMessages& messages)
    {
        const std::optional<std::string> text = ReadFile(dataRoot / file);
        if (!text)
        {
            messages.error = std::string(file) + ": could not be read";
            return std::nullopt;
        }
        return ParseSoundBank(*text, file, messages);
    }

    const SoundDefinition* FindSound(const SoundBankDefinition& bank, std::string_view name)
    {
        const auto found = std::find_if(bank.sounds.begin(), bank.sounds.end(),
                                        [&](const SoundDefinition& sound) { return sound.name == name; });
        return found != bank.sounds.end() ? &*found : nullptr;
    }

    std::vector<std::filesystem::path> ListSoundClips(const SoundDefinition& sound, const std::filesystem::path& assetRoot)
    {
        std::vector<std::filesystem::path> clips;
        for (const std::string& folder : sound.folders)
        {
            std::error_code error;
            for (const auto& entry : std::filesystem::directory_iterator(assetRoot / folder, error))
            {
                const std::filesystem::path extension = entry.path().extension();
                if (entry.is_regular_file() && (extension == ".ogg" || extension == ".wav"))
                {
                    clips.push_back(std::filesystem::path(folder) / entry.path().filename());
                }
            }
        }
        std::sort(clips.begin(), clips.end());
        return clips;
    }
}
