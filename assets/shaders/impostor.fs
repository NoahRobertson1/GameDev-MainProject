#version 330

// Impostor cards, lit with the normals baked alongside the colours.
in vec2 fragTexCoord;
in vec3 fragPosition;
in vec3 fragRight;
in vec3 fragTowards;
in float fragHalfWidth;

uniform sampler2D albedoAtlas;
uniform sampler2D normalAtlas;
uniform float alphaCutoff;
uniform float roughness;

out vec4 finalColor;

#include "lighting.glsl"

void main()
{
    vec4 albedo = texture(albedoAtlas, fragTexCoord);
    if (albedo.a < alphaCutoff) discard;

    vec3 local = texture(normalAtlas, fragTexCoord).xyz * 2.0 - 1.0;
    vec3 N = normalize(fragRight * local.x + vec3(0.0, local.y, 0.0) + fragTowards * local.z);
    // The card runs through the middle of the tree, which its own shadow card
    // covers; look the shadow up from the tree's sunny side instead.
    vec3 L = normalize(sunDirection);
    float sun = SunVisibility(fragPosition + L * fragHalfWidth, L);
    vec3 color = ShadeSurfaceLit(fragPosition, SrgbToLinear(albedo.rgb), N, roughness, 1.0, sun);
    finalColor = FinishColor(color, fragPosition, 1.0);
}
