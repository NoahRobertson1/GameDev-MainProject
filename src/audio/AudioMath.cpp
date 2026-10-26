#include "audio/AudioMath.h"

#include <algorithm>
#include <cmath>

namespace game
{
    namespace
    {
        // Within this distance a source is effectively at the listener's head: no panning.
        constexpr float CentreDistance = 0.5f;

        float Ramp(float value, float from, float to)
        {
            if (to <= from)
            {
                return value >= to ? 1.0f : 0.0f;
            }
            return std::clamp((value - from) / (to - from), 0.0f, 1.0f);
        }
    }

    float DistanceGain(const SoundDefinition& sound, float distance)
    {
        if (distance >= sound.maxDistance)
        {
            return 0.0f;
        }
        const float law = distance <= sound.minDistance ? 1.0f : std::pow(sound.minDistance / distance, sound.rolloff);
        // Fade the last 10% to silence so nothing cuts off abruptly.
        const float edge = sound.maxDistance * 0.9f;
        const float tail = distance > edge ? 1.0f - (distance - edge) / (sound.maxDistance - edge) : 1.0f;
        return law * tail;
    }

    float FadeGain(const SoundDefinition& sound, float distance)
    {
        if (!sound.fade)
        {
            return 1.0f;
        }
        const auto& band = *sound.fade;
        return Ramp(distance, band[0], band[1]) * (1.0f - Ramp(distance, band[2], band[3]));
    }

    float Pan(const AudioListener& listener, Vector3 source)
    {
        const Vector3 d{ source.x - listener.position.x, source.y - listener.position.y, source.z - listener.position.z };
        const float distance = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (distance < 1e-4f)
        {
            return 0.0f;
        }
        const float sideways = (d.x * listener.right.x + d.y * listener.right.y + d.z * listener.right.z) / distance;
        // Never fully in one ear: real ears both hear everything, just not equally.
        const float closeness = std::clamp(distance / CentreDistance, 0.0f, 1.0f);
        return std::clamp(sideways * 0.85f * closeness, -1.0f, 1.0f);
    }

    float DirectionGain(const AudioListener& listener, Vector3 source, float behindAttenuation)
    {
        const Vector3 d{ source.x - listener.position.x, source.y - listener.position.y, source.z - listener.position.z };
        const float distance = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (distance < CentreDistance)
        {
            return 1.0f;
        }
        const float ahead = (d.x * listener.forward.x + d.y * listener.forward.y + d.z * listener.forward.z) / distance;
        // 1 in front and to the sides, easing down to behindAttenuation straight behind.
        const float behind = std::clamp(-ahead, 0.0f, 1.0f);
        return 1.0f - (1.0f - behindAttenuation) * behind * behind;
    }

    float AmbienceDip(float current, float duckAmbience, float gain)
    {
        return std::max(current, std::clamp(duckAmbience * gain, 0.0f, 1.0f));
    }

    SoundMix MixSound(const SoundBankDefinition& bank, const SoundDefinition& sound, const AudioListener& listener,
                      Vector3 source, bool attached)
    {
        SoundMix mix;
        if (attached)
        {
            mix.gain = sound.volume * bank.masterVolume * FadeGain(sound, 0.0f);
            return mix;
        }
        const float dx = source.x - listener.position.x;
        const float dy = source.y - listener.position.y;
        const float dz = source.z - listener.position.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        mix.gain = sound.volume * bank.masterVolume * DistanceGain(sound, distance) * FadeGain(sound, distance) *
                   DirectionGain(listener, source, bank.behindAttenuation);
        mix.pan = Pan(listener, source);
        mix.delay = sound.delayed && bank.speedOfSound > 0.0f ? distance / bank.speedOfSound : 0.0f;
        return mix;
    }
}
