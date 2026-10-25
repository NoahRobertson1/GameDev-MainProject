#pragma once

#include "audio/AudioMath.h"
#include "data/AudioData.h"
#include "world/Events.h"

#include <random>
#include <vector>

namespace game
{
    // Decides when the occasional ambient sounds happen (a bird singing in the
    // trees, a gust of wind) and where they are heard from. Each event waits
    // a random time within its interval, then plays and waits again; one with
    // a distance is placed in a random direction around the listener, one
    // without is heard all around. A singer can repeat itself: the same spot
    // and pitch for a few phrases, a short gap apart, before the next one
    // comes from somewhere else. Knows nothing of the audio device: the cues
    // it returns are played like any others.
    class AmbientEvents
    {
    public:
        AmbientEvents() = default;

        // The first of each happens somewhere within its first interval.
        AmbientEvents(std::vector<AmbientEventDefinition> definitions, std::mt19937& random);

        // Advances the clock; returns the sounds that fall due.
        std::vector<SoundCue> Update(float seconds, const AudioListener& listener, std::mt19937& random);

        // A loud sound (a gunshot): events with a `hush` wait at least that
        // long, and their singers stop mid-song.
        void Hush();

        std::size_t Count() const { return definitions.size(); }
        float TimeUntil(std::size_t event) const { return remaining[event]; }

    private:
        struct Singer
        {
            int phrasesLeft = 0; // Still to come from the same place
            Vector3 position{ 0.0f, 0.0f, 0.0f };
            float pitch = 1.0f;
        };

        std::vector<AmbientEventDefinition> definitions;
        std::vector<SoundId> ids;
        std::vector<float> remaining; // Seconds until each plays
        std::vector<Singer> singers;
    };
}
