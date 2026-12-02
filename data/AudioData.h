#pragma once

// Sounds and ambience. Data only: data/sounds.json is read into these structs
// by src/audio/SoundBank and played by src/audio/AudioSystem. Distances are
// metres. Field names match the JSON keys.

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace game
{
    // One named sound gameplay can ask for ("rifle_shot", "footstep_grass").
    // Either it plays one of the clips in its folders (picked at random, never
    // the same one twice running), or it is a group of other sounds played
    // together, e.g. a gunshot made of close, middle-distance and far layers
    // that fade into one another with distance.
    struct SoundDefinition
    {
        std::string name;
        std::vector<std::string> folders; // Every .ogg/.wav in these (relative to assets/) is a variation
        std::vector<std::string> layers;  // Or: other sounds played at the same moment

        float volume = 1.0f;
        std::array<float, 2> pitch{ 1.0f, 1.0f };  // Random range per play
        std::array<float, 2> volumeVariation{ 1.0f, 1.0f }; // Random range per play

        // Falling off with distance: full volume within minDistance, then
        // proportional to (minDistance / distance)^rolloff (rolloff 1 is the
        // inverse distance law of sound in open air: -6 dB per doubling),
        // fading to silence over the last 10% before maxDistance.
        float minDistance = 1.0f;
        float maxDistance = 60.0f;
        float rolloff = 1.0f;

        // Optional distance band for layers: silent before fade[0], rising to
        // full volume at fade[1], falling from fade[2] to silence at fade[3].
        std::optional<std::array<float, 4>> fade;

        bool delayed = true; // Arrives after distance / speed of sound (false for the listener's own sounds)
        int voices = 3;      // Copies of each clip that can play at once

        // How far the ambience dips (0-1) when this is heard at full volume,
        // as the ears do after a gunshot; it comes back over duckRecovery.
        float duckAmbience = 0.0f;
    };

    // A looping background sound (wind in the trees, birds).
    struct AmbienceDefinition
    {
        std::string file;   // Relative to assets/
        float volume = 0.5f;
        // With an `emitter` it is not heard everywhere but from wherever the
        // game says that emitter is right now ("river": the nearest of the
        // river; "waterfall": the nearest fall): at full volume within
        // `nearDistance` of it, fading to nothing `range` further off, from
        // its side of the listener.
        std::string emitter;
        float fade = 1.5f; // With an emitter: how fast it comes up and dies away (its volume, 0..1, per second)
        float nearDistance = 3.0f;
        float range = 50.0f;
    };

    // A sound that happens now and then to build atmosphere (a bird singing
    // somewhere in the trees, a gust of wind) rather than playing constantly.
    struct AmbientEventDefinition
    {
        std::string sound;                             // One of the bank's sounds
        std::array<float, 2> interval{ 10.0f, 30.0f }; // Seconds from one to the next (random in this range)
        std::array<float, 2> distance{ 0.0f, 0.0f };   // Metres from the listener in a random direction; 0 = all around (not placed)
        std::array<float, 2> height{ 0.0f, 0.0f };     // Metres above the listener
        // A bird sings several phrases from the same tree at its own pitch
        // before falling silent: how many (random in this range), and the
        // seconds between them.
        std::array<int, 2> repeat{ 1, 1 };
        std::array<float, 2> repeatGap{ 3.0f, 8.0f };
        std::array<float, 2> pitch{ 1.0f, 1.0f }; // Each singer's pitch, kept for all its phrases
        float hush = 0.0f; // Seconds it stays quiet after a loud sound (a gunshot silences the birds)
    };

    struct SoundBankDefinition
    {
        float speedOfSound = 343.0f; // Metres per second
        float masterVolume = 1.0f;
        float behindAttenuation = 0.8f; // Volume of sounds directly behind the listener (a hint of front and back)
        float duckRecovery = 2.5f;      // Seconds for the ambience to come back from a full dip
        std::vector<SoundDefinition> sounds;
        std::vector<AmbienceDefinition> ambience;
        std::vector<AmbientEventDefinition> ambientEvents;
    };
}
