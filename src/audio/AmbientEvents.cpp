#include "audio/AmbientEvents.h"

#include <algorithm>
#include <cmath>

namespace game
{
    namespace
    {
        float Between(const std::array<float, 2>& range, std::mt19937& random)
        {
            if (range[1] <= range[0])
            {
                return range[0];
            }
            return std::uniform_real_distribution<float>(range[0], range[1])(random);
        }
    }

    AmbientEvents::AmbientEvents(std::vector<AmbientEventDefinition> eventDefinitions, std::mt19937& random)
        : definitions(std::move(eventDefinitions))
    {
        for (const AmbientEventDefinition& definition : definitions)
        {
            ids.push_back(SoundIdFromName(definition.sound));
            remaining.push_back(Between({ 0.0f, definition.interval[1] }, random));
            singers.emplace_back();
        }
    }

    std::vector<SoundCue> AmbientEvents::Update(float seconds, const AudioListener& listener, std::mt19937& random)
    {
        std::vector<SoundCue> due;
        for (std::size_t i = 0; i < definitions.size(); ++i)
        {
            remaining[i] -= seconds;
            if (remaining[i] > 0.0f)
            {
                continue;
            }
            const AmbientEventDefinition& definition = definitions[i];
            Singer& singer = singers[i];
            if (singer.phrasesLeft <= 0)
            {
                // A new singer somewhere else, at its own pitch.
                const int phrases = std::uniform_int_distribution<int>(definition.repeat[0], definition.repeat[1])(random);
                singer.phrasesLeft = phrases;
                singer.pitch = Between(definition.pitch, random);
                singer.position = listener.position;
                if (definition.distance[1] > 0.0f)
                {
                    const float angle = std::uniform_real_distribution<float>(0.0f, 6.2831853f)(random);
                    const float distance = Between(definition.distance, random);
                    singer.position.x += std::cos(angle) * distance;
                    singer.position.z += std::sin(angle) * distance;
                    singer.position.y += Between(definition.height, random);
                }
            }
            --singer.phrasesLeft;
            remaining[i] = Between(singer.phrasesLeft > 0 ? definition.repeatGap : definition.interval, random);

            SoundCue cue;
            cue.sound = ids[i];
            cue.pitch = singer.pitch;
            if (definition.distance[1] > 0.0f)
            {
                cue.position = singer.position; // Stays in its tree as the listener walks on
            }
            else
            {
                cue.position = listener.position;
                cue.attached = true; // Heard all around, like the wind
            }
            due.push_back(cue);
        }
        return due;
    }

    void AmbientEvents::Hush()
    {
        for (std::size_t i = 0; i < definitions.size(); ++i)
        {
            if (definitions[i].hush > 0.0f)
            {
                remaining[i] = std::max(remaining[i], definitions[i].hush);
                singers[i].phrasesLeft = 0;
            }
        }
    }
}
