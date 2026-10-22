#version 330

// Depth only. Alpha-tested so foliage casts leafy shadows, not solid cards.
in vec2 fragTexCoord;

uniform sampler2D albedoMap;
uniform float alphaCutoff;

out vec4 finalColor;

void main()
{
    if (textureLod(albedoMap, fragTexCoord, 0.0).a < alphaCutoff) discard;
    finalColor = vec4(1.0);
}
