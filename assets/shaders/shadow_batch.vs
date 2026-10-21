#version 330

// Shadow-map depth pass for raylib's immediate-mode batch (world-space vertices).
in vec3 vertexPosition;
in vec2 vertexTexCoord;

uniform mat4 mvp; // Light view-projection

out vec2 fragTexCoord;

void main()
{
    fragTexCoord = vertexTexCoord;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
