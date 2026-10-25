#pragma once

#include "data/AudioData.h"

#include <raylib.h>

namespace game
{
    // Where the sound is heard from: the camera.
    struct AudioListener
    {
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        Vector3 forward{ 0.0f, 0.0f, -1.0f }; // Unit
        Vector3 right{ 1.0f, 0.0f, 0.0f };    // Unit
    };

    // How one sound should be played for a listener.
    struct SoundMix
    {
        float gain = 1.0f;  // 0 = inaudible
        float pan = 0.0f;   // -1 = left, 0 = centre, 1 = right (raylib's convention)
        float delay = 0.0f; // Seconds until it arrives
    };

    // Volume from distance alone (1 within minDistance, 0 beyond maxDistance).
    float DistanceGain(const SoundDefinition& sound, float distance);

    // A layer's distance band (1 when the sound has none).
    float FadeGain(const SoundDefinition& sound, float distance);

    // Left/right placement of a source, and how much quieter it is for being
    // behind the listener. Sounds very close to the listener are centred.
    float Pan(const AudioListener& listener, Vector3 source);
    float DirectionGain(const AudioListener& listener, Vector3 source, float behindAttenuation);

    // How far the ambience is dipped after a sound with `duckAmbience` plays
    // at `gain`: quieter sounds dip it less, and a smaller dip never cuts
    // short a deeper one still recovering.
    float AmbienceDip(float current, float duckAmbience, float gain);

    // Everything together. `attached` sounds come from the listener itself
    // (the player's own footsteps and rifle): full volume, centred, no delay.
    SoundMix MixSound(const SoundBankDefinition& bank, const SoundDefinition& sound, const AudioListener& listener,
                      Vector3 source, bool attached);
}
