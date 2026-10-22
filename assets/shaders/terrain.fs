#version 330

// Heightmap terrain: four tiling ground materials blended by the splatmap.
// Red, green and blue in the splatmap are layers 1-3; what is left is layer 0.
in vec3 fragPosition;
in vec3 fragNormal;

uniform sampler2D splatMap;
uniform vec2 terrainOrigin;  // World x, z of the splatmap's top-left corner
uniform float terrainSize;   // Metres covered by the splatmap

// Per layer: albedo (RGB) + roughness (A), and normal X/Y (RG) + ambient occlusion (B).
uniform sampler2D layer0Albedo;
uniform sampler2D layer1Albedo;
uniform sampler2D layer2Albedo;
uniform sampler2D layer3Albedo;
uniform sampler2D layer0Normal;
uniform sampler2D layer1Normal;
uniform sampler2D layer2Normal;
uniform sampler2D layer3Normal;
uniform vec4 layerTiling;    // 1 / tile size in metres, per layer

out vec4 finalColor;

#include "lighting.glsl"

void main()
{
    vec2 splatUV = (fragPosition.xz - terrainOrigin) / terrainSize;
    vec3 painted = texture(splatMap, splatUV).rgb;
    float total = painted.r + painted.g + painted.b;
    vec4 weights = total > 1.0 ? vec4(0.0, painted / total) : vec4(1.0 - total, painted);

    vec2 xz = fragPosition.xz;
    vec3 geometryNormal = normalize(fragNormal);
    vec4 albedo0 = texture(layer0Albedo, xz * layerTiling.x);
    vec4 albedo1 = texture(layer1Albedo, xz * layerTiling.y);
    vec4 albedo2 = texture(layer2Albedo, xz * layerTiling.z);
    vec3 normal0 = texture(layer0Normal, xz * layerTiling.x).rgb;
    vec3 normal1 = texture(layer1Normal, xz * layerTiling.y).rgb;
    vec3 normal2 = texture(layer2Normal, xz * layerTiling.z).rgb;

    // Rock covers cliffs and steep slopes, where projecting it straight down
    // would smear it: it is projected along all three axes and blended by
    // which way the surface faces (triplanar mapping).
    vec3 axisBlend = pow(abs(geometryNormal), vec3(4.0));
    axisBlend /= dot(axisBlend, vec3(1.0));
    vec3 rockPosition = fragPosition * layerTiling.w;
    vec4 albedo3 = texture(layer3Albedo, rockPosition.zy) * axisBlend.x
                 + texture(layer3Albedo, rockPosition.xz) * axisBlend.y
                 + texture(layer3Albedo, rockPosition.xy) * axisBlend.z;
    vec3 rockX = texture(layer3Normal, rockPosition.zy).rgb;
    vec3 rockY = texture(layer3Normal, rockPosition.xz).rgb;
    vec3 rockZ = texture(layer3Normal, rockPosition.xy).rgb;
    float rockOcclusion = rockX.b * axisBlend.x + rockY.b * axisBlend.y + rockZ.b * axisBlend.z;

    // Height-based blending: where layers meet, the "higher" texels of each
    // (lit, unoccluded: the ambient occlusion map stands in for height) win,
    // so stones and grass tufts poke through instead of a soft cross-fade.
    vec4 heights = vec4(normal0.b, normal1.b, normal2.b, rockOcclusion);
    vec4 sharpened = pow(weights * (0.35 + heights), vec4(4.0));
    weights = sharpened / max(dot(sharpened, vec4(1.0)), 1e-5);

    vec4 albedoRoughness = albedo0 * weights.x + albedo1 * weights.y + albedo2 * weights.z + albedo3 * weights.w;
    float occlusion = dot(heights, weights);

    // Large, soft brightness variation so tiling is not obvious from afar.
    float variation = 0.6 * ValueNoise(xz / 23.0) + 0.4 * ValueNoise(xz / 7.0);
    vec3 albedo = SrgbToLinear(albedoRoughness.rgb) * mix(0.8, 1.15, variation);

    // Layers 0-2: blended tangent-space normals in the heightfield's tangent
    // frame (tangent along +X, bitangent from the normal).
    float groundWeight = weights.x + weights.y + weights.z;
    vec2 groundXY = ((normal0.rg * weights.x + normal1.rg * weights.y + normal2.rg * weights.z) / max(groundWeight, 1e-4)) * 2.0 - 1.0;
    vec3 T = normalize(vec3(1.0, 0.0, 0.0) - geometryNormal * geometryNormal.x);
    vec3 B = cross(geometryNormal, T);
    vec3 groundNormal = normalize(mat3(T, B, geometryNormal) * vec3(groundXY, sqrt(max(1.0 - dot(groundXY, groundXY), 0.0))));

    // Rock: each projection's normal turned into world space ("UDN" blend).
    vec3 axisSign = sign(geometryNormal);
    vec2 nx = rockX.rg * 2.0 - 1.0;
    vec2 ny = rockY.rg * 2.0 - 1.0;
    vec2 nz = rockZ.rg * 2.0 - 1.0;
    nx.x *= axisSign.x;
    ny.x *= axisSign.y;
    nz.x *= -axisSign.z;
    vec3 rockNormal = normalize(vec3(geometryNormal.x, nx.y + geometryNormal.y, nx.x + geometryNormal.z) * axisBlend.x
                              + vec3(ny.x + geometryNormal.x, geometryNormal.y, ny.y + geometryNormal.z) * axisBlend.y
                              + vec3(nz.x + geometryNormal.x, nz.y + geometryNormal.y, geometryNormal.z) * axisBlend.z);

    vec3 N = normalize(mix(groundNormal, rockNormal, weights.w));

    float roughness = clamp(albedoRoughness.a, 0.05, 1.0);
    vec3 color = ShadeSurface(fragPosition, albedo, N, geometryNormal, roughness, occlusion);
    finalColor = FinishColor(color, fragPosition, 1.0);
}
