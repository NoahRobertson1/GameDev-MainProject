#version 330

// Shadow-map depth for impostor cards: alpha-tested so trees cast tree-shaped shadows.
in vec2 fragTexCoord;
in vec3 fragPosition;
in vec3 fragRight;
in vec3 fragTowards;
in float fragHalfWidth;

uniform sampler2D albedoAtlas;
uniform float alphaCutoff;

out vec4 finalColor;

void main()
{
    if (textureLod(albedoAtlas, fragTexCoord, 1.0).a < alphaCutoff) discard;
    finalColor = vec4(1.0);
}
