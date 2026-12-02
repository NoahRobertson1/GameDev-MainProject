#include "audio/AudioSystem.h"

#include "audio/SoundBank.h"
#include "core/Log.h"

#include <algorithm>
#include <chrono>

namespace game
{
    namespace
    {
        constexpr float InaudibleGain = 0.002f; // About -54 dB: not worth a voice
        constexpr float HushingDip = 0.3f;      // A sound dipping the ambience this much also hushes the birds
    }

    AudioSystem::~AudioSystem()
    {
        Unload();
        if (deviceOpen)
        {
            CloseAudioDevice();
        }
    }

    bool AudioSystem::Open()
    {
        if (!deviceOpen)
        {
            InitAudioDevice();
            deviceOpen = IsAudioDeviceReady();
            if (!deviceOpen)
            {
                Log::Warning("No audio device: the game will be silent");
            }
        }
        return deviceOpen;
    }

    void AudioSystem::Unload()
    {
        for (LoadedSound& sound : sounds)
        {
            for (Clip& clip : sound.clips)
            {
                for (Sound& alias : clip.aliases)
                {
                    UnloadSoundAlias(alias);
                }
                UnloadSound(clip.source);
            }
        }
        sounds.clear();
        byId.clear();
        pending.clear();
        for (Music& music : ambience)
        {
            UnloadMusicStream(music);
        }
        ambience.clear();
        ambienceVolumes.clear();
        ambienceEmitterGain.clear();
        ambienceStarted = false;
        ambientEvents = {};
    }

    void AudioSystem::Load(const SoundBankDefinition& definitions, const std::filesystem::path& assetRoot)
    {
        const auto start = std::chrono::steady_clock::now();
        Unload();
        bank = definitions;

        int clipCount = 0;
        for (const SoundDefinition& definition : bank.sounds)
        {
            LoadedSound loaded;
            loaded.definition = definition;
            if (deviceOpen)
            {
                for (const std::filesystem::path& file : ListSoundClips(definition, assetRoot))
                {
                    Clip clip;
                    clip.source = LoadSound((assetRoot / file).string().c_str());
                    if (!IsSoundValid(clip.source))
                    {
                        Log::Warning("Sound '{}': could not load {}", definition.name, file.generic_string());
                        continue;
                    }
                    for (int voice = 1; voice < definition.voices; ++voice)
                    {
                        clip.aliases.push_back(LoadSoundAlias(clip.source));
                    }
                    loaded.clips.push_back(std::move(clip));
                    ++clipCount;
                }
                if (loaded.clips.empty() && !definition.folders.empty())
                {
                    Log::Warning("Sound '{}' has no clips (looked in {})", definition.name, definition.folders.front());
                }
            }
            byId[SoundIdFromName(definition.name)] = sounds.size();
            sounds.push_back(std::move(loaded));
        }
        for (LoadedSound& sound : sounds)
        {
            for (const std::string& layer : sound.definition.layers)
            {
                if (const auto found = byId.find(SoundIdFromName(layer)); found != byId.end())
                {
                    sound.layers.push_back(found->second);
                }
            }
        }

        if (deviceOpen)
        {
            for (const AmbienceDefinition& definition : bank.ambience)
            {
                Music music = LoadMusicStream((assetRoot / definition.file).string().c_str());
                if (!IsMusicValid(music))
                {
                    Log::Warning("Ambience: could not load {}", definition.file);
                    continue;
                }
                music.looping = true;
                ambience.push_back(music);
                ambienceVolumes.push_back(definition.volume);
                ambienceEmitterGain.push_back(0.0f);
            }
        }

        ambientEvents = AmbientEvents(bank.ambientEvents, random);

        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        Log::Info("Audio ready: {} sounds, {} clips, {} ambience loops, {} ambient events ({:.2f} s){}", sounds.size(),
                  clipCount, ambience.size(), ambientEvents.Count(), seconds, deviceOpen ? "" : " - no device, silent");
    }

    int AudioSystem::ClipCount() const
    {
        int count = 0;
        for (const LoadedSound& sound : sounds)
        {
            count += static_cast<int>(sound.clips.size());
        }
        return count;
    }

    float AudioSystem::Random(float low, float high)
    {
        if (high <= low)
        {
            return low;
        }
        return std::uniform_real_distribution<float>(low, high)(random);
    }

    void AudioSystem::Play(const SoundCue& cue, const AudioListener& listener)
    {
        const auto found = byId.find(cue.sound);
        if (found == byId.end())
        {
            if (reportedUnknown.insert(cue.sound).second)
            {
                Log::Warning("Unknown sound id {:#010x} (not in sounds.json)", cue.sound);
            }
            return;
        }
        const LoadedSound& sound = sounds[found->second];
        if (sound.layers.empty())
        {
            Schedule(found->second, cue, listener);
            return;
        }
        for (const std::size_t layer : sound.layers)
        {
            SoundCue layered = cue;
            layered.volume *= sound.definition.volume;
            Schedule(layer, layered, listener);
        }
    }

    void AudioSystem::Schedule(std::size_t index, const SoundCue& cue, const AudioListener& listener)
    {
        const LoadedSound& sound = sounds[index];
        if (!deviceOpen || sound.clips.empty())
        {
            return;
        }
        const SoundMix mix = MixSound(bank, sound.definition, listener, cue.position, cue.attached);
        PendingVoice voice;
        voice.sound = index;
        voice.gain = mix.gain * cue.volume * Random(sound.definition.volumeVariation[0], sound.definition.volumeVariation[1]);
        voice.pan = mix.pan;
        voice.pitch = cue.pitch * Random(sound.definition.pitch[0], sound.definition.pitch[1]);
        voice.delay = mix.delay;
        if (voice.gain < InaudibleGain)
        {
            return;
        }
        if (voice.delay <= 0.0f)
        {
            Start(voice);
        }
        else
        {
            pending.push_back(voice);
        }
    }

    void AudioSystem::Start(const PendingVoice& voice)
    {
        LoadedSound& sound = sounds[voice.sound];
        const int count = static_cast<int>(sound.clips.size());

        // A different variation from last time, when there is a choice.
        int choice = static_cast<int>(Random(0.0f, static_cast<float>(count)));
        choice = std::clamp(choice, 0, count - 1);
        if (count > 1 && choice == sound.lastClip)
        {
            choice = (choice + 1 + static_cast<int>(Random(0.0f, static_cast<float>(count - 1)))) % count;
        }
        sound.lastClip = choice;

        // A free voice of that clip, or else the one started longest ago.
        Clip& clip = sound.clips[static_cast<std::size_t>(choice)];
        const int voices = 1 + static_cast<int>(clip.aliases.size());
        Sound* chosen = nullptr;
        for (int i = 0; i < voices && chosen == nullptr; ++i)
        {
            const int candidate = (clip.nextVoice + i) % voices;
            Sound& s = candidate == 0 ? clip.source : clip.aliases[static_cast<std::size_t>(candidate - 1)];
            if (!IsSoundPlaying(s))
            {
                chosen = &s;
                clip.nextVoice = (candidate + 1) % voices;
            }
        }
        if (chosen == nullptr)
        {
            const int candidate = clip.nextVoice;
            chosen = candidate == 0 ? &clip.source : &clip.aliases[static_cast<std::size_t>(candidate - 1)];
            clip.nextVoice = (candidate + 1) % voices;
        }

        ambienceDip = AmbienceDip(ambienceDip, sound.definition.duckAmbience, voice.gain);
        if (sound.definition.duckAmbience * voice.gain >= HushingDip)
        {
            ambientEvents.Hush();
        }
        SetSoundVolume(*chosen, voice.gain);
        SetSoundPitch(*chosen, voice.pitch);
        SetSoundPan(*chosen, voice.pan);
        PlaySound(*chosen);
    }

    void AudioSystem::Update(float frameSeconds, const AudioListener& listener)
    {
        if (ambienceActive)
        {
            for (const SoundCue& cue : ambientEvents.Update(frameSeconds, listener, random))
            {
                Play(cue, listener);
            }
        }

        for (std::size_t i = 0; i < pending.size();)
        {
            pending[i].delay -= frameSeconds;
            if (pending[i].delay <= 0.0f)
            {
                Start(pending[i]);
                pending[i] = pending.back();
                pending.pop_back();
            }
            else
            {
                ++i;
            }
        }

        const float most = hushFade > 0.0f ? frameSeconds / hushFade : 1.0f;
        ambienceHush += std::clamp(hushTarget - ambienceHush, -most, most);
        if (bank.duckRecovery > 0.0f)
        {
            ambienceDip = std::max(0.0f, ambienceDip - frameSeconds / bank.duckRecovery);
        }
        else
        {
            ambienceDip = 0.0f;
        }
        for (std::size_t i = 0; i < ambience.size(); ++i)
        {
            if (!ambienceActive)
            {
                continue;
            }
            const AmbienceDefinition* definition = i < bank.ambience.size() ? &bank.ambience[i] : nullptr;
            if (definition != nullptr && !definition->emitter.empty())
            {
                // Heard from where its emitter is: louder nearer, from its side; not hushed (the water runs on).
                float wanted = 0.0f;
                float pan = 0.0f; // -1 left, 0 centre, 1 right
                if (const auto found = emitters.find(definition->emitter); found != emitters.end())
                {
                    const Vector3 away{ found->second.x - listener.position.x, found->second.y - listener.position.y,
                                        found->second.z - listener.position.z };
                    const float distance = std::sqrt(away.x * away.x + away.y * away.y + away.z * away.z);
                    const float fade = 1.0f - std::clamp((distance - definition->nearDistance) / definition->range, 0.0f, 1.0f);
                    wanted = fade * fade;
                    pan = Pan(listener, found->second);
                    // Right beside it, it is all round.
                    const float beside = std::clamp(distance / std::max(definition->nearDistance * 2.0f, 0.5f), 0.0f, 1.0f);
                    pan *= beside;
                }
                float& gain = ambienceEmitterGain[i];
                const float change = frameSeconds * std::max(definition->fade, 0.01f);
                gain += std::clamp(wanted - gain, -change, change);
                SetMusicVolume(ambience[i], ambienceVolumes[i] * bank.masterVolume * (1.0f - 0.5f * ambienceDip) * gain);
                SetMusicPan(ambience[i], pan);
            }
            else
            {
                SetMusicVolume(ambience[i], ambienceVolumes[i] * bank.masterVolume * (1.0f - ambienceDip) * (1.0f - ambienceHush));
            }
            UpdateMusicStream(ambience[i]);
        }
    }

    void AudioSystem::SetEmitter(std::string_view name, Vector3 position)
    {
        emitters[std::string(name)] = position;
    }

    void AudioSystem::ClearEmitter(std::string_view name)
    {
        emitters.erase(std::string(name));
    }

    void AudioSystem::SetAmbienceHush(float amount, float fadeSeconds)
    {
        hushTarget = std::clamp(amount, 0.0f, 1.0f);
        hushFade = fadeSeconds;
    }

    void AudioSystem::SetAmbienceActive(bool active)
    {
        if (active == ambienceActive)
        {
            return;
        }
        ambienceActive = active;
        for (Music& music : ambience)
        {
            if (active)
            {
                if (ambienceStarted)
                {
                    ResumeMusicStream(music);
                }
                else
                {
                    PlayMusicStream(music);
                }
            }
            else
            {
                PauseMusicStream(music);
            }
        }
        ambienceStarted = ambienceStarted || active;
    }
}
