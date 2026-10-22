#version 330

// Impostor baking: draws a model once per view into the impostor atlas.
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;

uniform mat4 mvp;

out vec2 fragTexCoord;
out vec3 fragNormal;

void main()
{
    fragTexCoord = vertexTexCoord;
    fragNormal = vertexNormal; // The model is drawn untransformed
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
