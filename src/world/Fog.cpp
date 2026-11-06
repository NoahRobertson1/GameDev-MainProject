#include "world/Fog.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>

namespace game
{
    float FogClarity(const Lighting& lighting, Vector3 from, Vector3 to)
    {
        // As FogAmount in lighting.glsl: keep the two in step.
        const float distance = Vector3Distance(from, to);
        const float averageHeight = std::max(0.5f * (from.y + to.y), 0.0f);
        const float density = lighting.fogDensity * std::exp(-lighting.fogHeightFalloff * averageHeight);
        const float haze = 1.0f - std::exp(-std::pow(distance * density, 2.0f));

        const float rise = (to.y - from.y) * lighting.mistFalloff;
        const float alongRay = std::fabs(rise) > 1e-3f ? (1.0f - std::exp(-rise)) / rise : 1.0f;
        // The patches vary it between 0.35 and 1.65 times this; on average, 1.
        const float mistDepth = lighting.mistDensity * std::exp(-lighting.mistFalloff * (from.y - lighting.mistHeight)) * distance * alongRay;

        return std::clamp((1.0f - haze) * std::exp(-mistDepth), 0.0f, 1.0f);
    }
}
