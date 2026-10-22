#version 330

// Standing water in wetlands: dark, slightly see-through, reflecting the
// (foggy) sky at grazing angles, with small moving ripples.
in vec3 fragPosition;
in vec3 fragNormal;

uniform float time;
uniform vec3 waterColor; // Linear

out vec4 finalColor;

#include "lighting.glsl"

// Small irregular ripples: two layers of noise drifting in different
// directions; returns the surface slope.
vec2 RippleSlope(vec2 p)
{
    const float e = 0.05;
    vec2 a = p * 0.9 + vec2(time * 0.13, time * 0.05);
    vec2 b = p * 2.3 - vec2(time * 0.07, time * 0.17);
    float h = ValueNoise(a) + 0.5 * ValueNoise(b);
    float hx = ValueNoise(a + vec2(e, 0.0)) + 0.5 * ValueNoise(b + vec2(e, 0.0));
    float hz = ValueNoise(a + vec2(0.0, e)) + 0.5 * ValueNoise(b + vec2(0.0, e));
    return vec2(hx - h, hz - h) / e * 0.025;
}

void main()
{
    vec2 slope = RippleSlope(fragPosition.xz);
    vec3 N = normalize(vec3(-slope.x, 1.0, -slope.y));
    vec3 V = normalize(viewPos - fragPosition);

    float fresnel = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 reflection = mix(groundAmbient, fogColor, 0.6) * 0.65 * exposure; // A murky reflection of the foggy sky

    // The body of the water is lit like a very smooth dark surface (sun glints included).
    vec3 body = ShadeSurface(fragPosition, waterColor, N, vec3(0.0, 1.0, 0.0), 0.08, 1.0);
    vec3 color = mix(body, reflection, fresnel);
    finalColor = FinishColor(color, fragPosition, mix(0.82, 0.97, fresnel));
}
