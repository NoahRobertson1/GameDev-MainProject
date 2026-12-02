#version 330

// A river's surface: a ribbon along its course, already in world space.
// The texture coordinate is (metres from mid-stream, metres downstream).
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec2 vertexTexCoord;
in vec4 vertexColor; // Red: churn (white water). Green: a falling sheet.

uniform mat4 mvp;

out vec3 fragPosition;
out vec3 fragNormal;
out vec2 fragStream;
out vec4 fragColor;

void main()
{
    fragPosition = vertexPosition;
    fragNormal = vertexNormal;
    fragStream = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
