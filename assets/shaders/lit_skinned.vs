#version 330

// Characters: each vertex is moved by up to four bones of the character's
// current pose (GPU skinning), then placed in the world.
#define MAX_BONES 128

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexTangent;
in vec4 vertexBoneIndices; // Names bound by raylib
in vec4 vertexBoneWeights;

uniform mat4 mvp;      // Model-view-projection (DrawMesh)
uniform mat4 matModel; // Model to world (DrawMesh)
uniform mat4 boneMatrices[MAX_BONES]; // Rest pose to current pose, per bone
// Per bone (four to a vec4): 1 = not drawn, e.g. the player's own head seen
// from inside. Skin weighted mostly to hidden bones is cut away (lit.fs
// discards it by its alpha).
uniform vec4 boneHidden[MAX_BONES / 4];

out vec3 fragPosition;
out vec2 fragTexCoord;
out vec3 fragNormal;
out vec4 fragTangent;
out vec4 fragColor;

void main()
{
    mat4 skin = vertexBoneWeights.x * boneMatrices[int(vertexBoneIndices.x)]
              + vertexBoneWeights.y * boneMatrices[int(vertexBoneIndices.y)]
              + vertexBoneWeights.z * boneMatrices[int(vertexBoneIndices.z)]
              + vertexBoneWeights.w * boneMatrices[int(vertexBoneIndices.w)];
    vec4 posed = skin * vec4(vertexPosition, 1.0);

    // Bones only turn and move (no squashing), so the upper 3x3 is fine for directions.
    mat3 normalMatrix = mat3(matModel) * mat3(skin);

    fragPosition = (matModel * posed).xyz;
    fragTexCoord = vertexTexCoord;
    fragNormal = normalMatrix * vertexNormal;
    fragTangent = vec4(normalMatrix * vertexTangent.xyz, vertexTangent.w);
    ivec4 bones = ivec4(vertexBoneIndices);
    float hidden = vertexBoneWeights.x * boneHidden[bones.x / 4][bones.x % 4]
                 + vertexBoneWeights.y * boneHidden[bones.y / 4][bones.y % 4]
                 + vertexBoneWeights.z * boneHidden[bones.z / 4][bones.z % 4]
                 + vertexBoneWeights.w * boneHidden[bones.w / 4][bones.w % 4];
    fragColor = vec4(1.0, 1.0, 1.0, 1.0 - hidden);

    gl_Position = mvp * posed;
}
