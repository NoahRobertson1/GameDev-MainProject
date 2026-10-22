#version 330

// Grass tufts, instanced. Vertex colour alpha is the height up the blade
// (0 at the root, 1 at the tip): it drives the wind sway and the shading.
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexColor;
in mat4 instanceTransform; // Position, yaw and size of the tuft

uniform mat4 mvp;          // View-projection
uniform vec3 viewPos;
uniform float time;
uniform vec2 windDirection; // x, z, unit length
uniform float windStrength;
uniform float fadeStart;    // Tufts shrink into the ground between these distances
uniform float fadeEnd;

out vec3 fragPosition;
out vec3 fragNormal;
out vec4 fragColor;

void main()
{
    vec3 origin = instanceTransform[3].xyz;
    float fade = 1.0 - smoothstep(fadeStart, fadeEnd, length(origin.xz - viewPos.xz));
    vec4 world = instanceTransform * vec4(vertexPosition * fade, 1.0);

    // Wind: a steady lean with slow gusts rolling across the field, plus a
    // little flutter; only the upper part of each blade moves.
    float height = vertexColor.a;
    float gust = 0.55 + 0.45 * sin(time * 0.7 - dot(origin.xz, windDirection) * 0.08);
    float flutter = sin(time * 2.3 + dot(origin.xz, vec2(0.37, 0.23)) * 3.0);
    vec2 sway = windDirection * windStrength * (gust + 0.25 * flutter);
    world.xz += sway * height * height * fade;

    fragPosition = world.xyz;
    fragNormal = mat3(instanceTransform) * vertexNormal;
    fragColor = vertexColor;
    gl_Position = mvp * world;
}
