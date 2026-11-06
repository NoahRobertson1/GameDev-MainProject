#pragma once

#include "data/RenderTuning.h"

#include <raylib.h>

namespace game
{
    // How much of something at `to` shows through the fog to an eye at
    // `from` (1: all of it, clear; 0: lost in the fog). The same haze and
    // ground mist the lit shader draws (FogAmount in assets/shaders/
    // lighting.glsl), with the mist's drifting patches taken at their
    // average, so what a scavenger can make out is what the player sees.
    float FogClarity(const Lighting& lighting, Vector3 from, Vector3 to);
}
