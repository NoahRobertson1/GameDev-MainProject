#version 330

// Shadow-map depth pass for characters (GPU skinning, as lit_skinned.vs).
#define MAX_BONES 128

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexBoneIndices;
in vec4 vertexBoneWeights;

uniform mat4 mvp; // Light view-projection with the model transform (DrawMesh)
uniform mat4 boneMatrices[MAX_BONES];

out vec2 fragTexCoord;

void main()
{
    mat4 skin = vertexBoneWeights.x * boneMatrices[int(vertexBoneIndices.x)]
              + vertexBoneWeights.y * boneMatrices[int(vertexBoneIndices.y)]
              + vertexBoneWeights.z * boneMatrices[int(vertexBoneIndices.z)]
              + vertexBoneWeights.w * boneMatrices[int(vertexBoneIndices.w)];
    fragTexCoord = vertexTexCoord;
    gl_Position = mvp * skin * vec4(vertexPosition, 1.0);
}
