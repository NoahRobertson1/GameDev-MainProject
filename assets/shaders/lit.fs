#version 330

in vec3 fragPosition;
in vec2 fragTexCoord;
in vec3 fragNormal;
in vec4 fragTangent;
in vec4 fragColor;

// Material maps (texture units assigned by raylib per material)
uniform sampler2D albedoMap;
uniform sampler2D normalMap;
uniform sampler2D roughnessMap;
uniform sampler2D occlusionMap;
uniform sampler2D metalnessMap;
uniform vec4 colDiffuse;

uniform int useNormalMap;
uniform int useRoughnessMap;
uniform int useOcclusionMap;
uniform int useMetalnessMap;
uniform float roughnessFactor;
uniform float metalnessFactor;
uniform float alphaCutoff;

out vec4 finalColor;

#include "lighting.glsl"

void main()
{
    vec4 albedoSample = texture(albedoMap, fragTexCoord) * colDiffuse * fragColor;
    if (albedoSample.a < alphaCutoff) discard;
    vec3 albedo = SrgbToLinear(albedoSample.rgb);

    // Foliage cards are double-sided: light the back face with a flipped normal.
    vec3 geometryNormal = (dot(fragNormal, fragNormal) > 1e-8) ? normalize(fragNormal) : vec3(0.0, 1.0, 0.0);
    if (!gl_FrontFacing) geometryNormal = -geometryNormal;
    vec3 N = geometryNormal;

    if (useNormalMap == 1 && dot(fragTangent.xyz, fragTangent.xyz) > 1e-6)
    {
        vec3 T = normalize(fragTangent.xyz - N * dot(N, fragTangent.xyz));
        vec3 B = cross(N, T) * fragTangent.w;
        vec3 tangentNormal = texture(normalMap, fragTexCoord).xyz * 2.0 - 1.0;
        N = normalize(mat3(T, B, N) * tangentNormal);
    }

    float roughness = roughnessFactor;
    if (useRoughnessMap == 1) roughness *= texture(roughnessMap, fragTexCoord).r;
    roughness = clamp(roughness, 0.05, 1.0);
    float occlusion = (useOcclusionMap == 1) ? texture(occlusionMap, fragTexCoord).r : 1.0;
    float metalness = metalnessFactor;
    if (useMetalnessMap == 1) metalness *= texture(metalnessMap, fragTexCoord).r;

    vec3 color = ShadeSurfaceMetal(fragPosition, albedo, N, geometryNormal, roughness, metalness, occlusion);
    finalColor = FinishColor(color, fragPosition, 1.0);
}
