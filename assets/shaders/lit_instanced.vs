#version 330

// Per-vertex attributes (names bound automatically by raylib)
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexTangent;

// Per-instance model matrix, supplied by DrawMeshInstanced()
in mat4 instanceTransform;

// View-projection (raylib passes the model part through instanceTransform)
uniform mat4 mvp;

out vec3 fragPosition;
out vec2 fragTexCoord;
out vec3 fragNormal;
out vec4 fragTangent;
out vec4 fragColor;

void main()
{
    vec4 worldPosition = instanceTransform * vec4(vertexPosition, 1.0);

    // Instances use uniform scale, so the upper 3x3 is fine for directions.
    mat3 normalMatrix = mat3(instanceTransform);

    fragPosition = worldPosition.xyz;
    fragTexCoord = vertexTexCoord;
    fragNormal = normalMatrix * vertexNormal;
    fragTangent = vec4(normalMatrix * vertexTangent.xyz, vertexTangent.w);
    fragColor = vec4(1.0);

    gl_Position = mvp * worldPosition;
}
