#version 330

// Grass blades: lit like the terrain they grow from, darker towards the roots
// (where the clump shades itself), with sunlight showing through when backlit.
in vec3 fragPosition;
in vec3 fragNormal;
in vec4 fragColor;

out vec4 finalColor;

#include "lighting.glsl"

void main()
{
    vec3 albedo = SrgbToLinear(fragColor.rgb);
    vec3 N = normalize(fragNormal);
    if (!gl_FrontFacing) N = vec3(-N.x, N.y, -N.z); // Blades are double-sided; keep the upward lean

    float height = fragColor.a;
    float sun = SunVisibility(fragPosition, vec3(0.0, 1.0, 0.0));
    vec3 color = ShadeSurfaceLit(fragPosition, albedo, N, 0.85, mix(0.4, 1.0, height), sun);

    // Thin blades glow when the sun is behind them.
    vec3 L = normalize(sunDirection);
    vec3 V = normalize(viewPos - fragPosition);
    float backlight = pow(max(dot(-V, L), 0.0), 3.0) * 0.4 * height;
    color += albedo * sunColor * backlight * sun * exposure;

    finalColor = FinishColor(color, fragPosition, 1.0);
}
