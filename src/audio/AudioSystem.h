#pragma once

#include "audio/AmbientEvents.h"
#include "audio/AudioMath.h"
#include "data/AudioData.h"
#include "world/Events.h"

#include <raylib.h>

#include <cstdint>
#include <filesystem>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace game
{
    // Plays the sounds gameplay queues (SoundCue) through raylib's audio
    // device: picks a variation, places it left/right and by distance, delays
    // it by the time sound takes to travel, keeps the ambience looping and
    // plays the occasional ambient sounds (birds, gusts of wind).
    //
    // raylib has no 3D audio of its own; volume, panning and delay are
    // worked out here (see AudioMath). Without an audio device (e.g. on a
    // build machine) everything is accepted and nothing is heard.
    class AudioSystem
    {
    public:
        AudioSystem() = default;
        ~AudioSystem();

        AudioSystem(const AudioSystem&) = delete;
        AudioSystem& operator=(const AudioSystem&) = delete;

        // Opens the audio device. Returns false (and stays silent) if there is none.
        bool Open();
        bool IsOpen() const { return deviceOpen; }

        // Loads every clip and ambience file of the bank (paths relative to `assetRoot`).
        void Load(const SoundBankDefinition& bank, const std::filesystem::path& assetRoot);

        void Play(const SoundCue& cue, const AudioListener& listener);

        // Call every frame: starts sounds whose delay has passed, keeps the
        // ambience streaming and plays ambient events that fall due.
        void Update(float frameSeconds, const AudioListener& listener);

        // Ambience plays while in the world and pauses on the menu.
        void SetAmbienceActive(bool active);

        // The ambience sinks by `amount` (0: not at all, 1: to silence),
        // getting there and back over `fadeSeconds` (the forest going quiet).
        void SetAmbienceHush(float amount, float fadeSeconds);

        // Where an emitter of the ambience is right now (see
        // AmbienceDefinition::emitter), or that there is none about.
        void SetEmitter(std::string_view name, Vector3 position);
        void ClearEmitter(std::string_view name);

        int ClipCount() const;
        int PendingCount() const { return static_cast<int>(pending.size()); }
        const AmbientEvents& Events() const { return ambientEvents; }

    private:
        struct Clip
        {
            Sound source{};
            std::vector<Sound> aliases; // Extra voices sharing the source's samples
            int nextVoice = 0;
        };

        struct LoadedSound
        {
            SoundDefinition definition;
            std::vector<Clip> clips;
            std::vector<std::size_t> layers; // Indices into `sounds`
            int lastClip = -1;
        };

        struct PendingVoice
        {
            std::size_t sound = 0;
            float gain = 1.0f;
            float pan = 0.0f;
            float pitch = 1.0f;
            float delay = 0.0f;
        };

        void Schedule(std::size_t index, const SoundCue& cue, const AudioListener& listener);
        void Start(const PendingVoice& voice);
        float Random(float low, float high);
        void Unload();

        bool deviceOpen = false;
        SoundBankDefinition bank;
        std::vector<LoadedSound> sounds;
        std::unordered_map<SoundId, std::size_t> byId;
        std::vector<PendingVoice> pending;
        std::vector<Music> ambience;
        std::vector<float> ambienceVolumes;
        std::vector<float> ambienceEmitterGain; // What each emitter-bound loop is at now (eased, so it never jumps)
        std::unordered_map<std::string, Vector3> emitters;
        bool ambienceActive = false;
        bool ambienceStarted = false; // Played once: after that, pausing and resuming keeps its place
        float ambienceHush = 0.0f;    // 0 = full volume; moving towards hushTarget
        float hushTarget = 0.0f;
        float hushFade = 0.0f;
        float ambienceDip = 0.0f;     // 0 = full volume; set by loud sounds (duckAmbience), recovering
        AmbientEvents ambientEvents;
        std::unordered_set<SoundId> reportedUnknown;
        std::mt19937 random{ 12345u };
    };
}
