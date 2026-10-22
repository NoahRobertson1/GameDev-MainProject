#version 330

// raylib's immediate-mode batch (DrawCube etc.). Inside BeginMode3D, raylib
// has already transformed positions and normals into world space on the CPU.
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;

uniform mat4 mvp; // View-projection when drawing the batch

out vec3 fragPosition;
out vec2 fragTexCoord;
out vec3 fragNormal;
out vec4 fragTangent;
out vec4 fragColor;

void main()
{
    fragPosition = vertexPosition;
    fragTexCoord = vertexTexCoord;
    fragNormal = vertexNormal;
    fragTangent = vec4(0.0); // No normal maps on placeholder shapes
    fragColor = vertexColor;

    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
