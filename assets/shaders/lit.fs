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
uniform vec4 colDiffuse;

uniform int useNormalMap;
uniform int useRoughnessMap;
uniform int useOcclusionMap;
uniform float roughnessFactor;
uniform float alphaCutoff;

// Lighting
uniform vec3 viewPos;
uniform vec3 sunDirection;   // Direction towards the sun
uniform vec3 sunColor;       // Linear colour * intensity
uniform vec3 skyAmbient;     // Linear ambient from above
uniform vec3 groundAmbient;  // Linear ambient from below
uniform float exposure;

// Height fog: density falls off exponentially with altitude
uniform vec3 fogColor;       // Linear
uniform float fogDensity;    // Per metre at ground level
uniform float fogHeightFalloff;

// Sun shadow map
uniform int shadowEnabled;
uniform sampler2D shadowMap;
uniform mat4 lightViewProjection;
uniform float shadowTexelSize;     // 1 / shadow map resolution
uniform float shadowNormalOffset;  // Metres to push the lookup out along the normal (stops self-shadowing acne)
uniform float shadowDepthBias;     // In shadow-map depth units

out vec4 finalColor;

const float PI = 3.14159265;

vec3 SrgbToLinear(vec3 c) { return pow(c, vec3(2.2)); }
vec3 LinearToSrgb(vec3 c) { return pow(c, vec3(1.0 / 2.2)); }

// Narkowicz ACES filmic approximation
vec3 ToneMap(vec3 x)
{
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

float ShadowTest(vec2 texel, float depth)
{
    float closest = texture(shadowMap, (texel + 0.5) * shadowTexelSize).r;
    return (depth - shadowDepthBias > closest) ? 0.0 : 1.0;
}

// 1 = fully lit, 0 = fully in shadow. Percentage-closer filtering equivalent to
// 3x3 bilinear lookups (a tent filter over 4x4 texels): smooth instead of
// blocky when a shadow texel covers several screen pixels.
float SunVisibility(vec3 geometryNormal)
{
    if (shadowEnabled == 0) return 1.0;

    vec3 offsetPosition = fragPosition + geometryNormal * shadowNormalOffset;
    vec4 lightSpace = lightViewProjection * vec4(offsetPosition, 1.0);
    vec3 coords = lightSpace.xyz / lightSpace.w * 0.5 + 0.5;

    // Outside the shadow map: lit, fading out near the edge to hide the boundary.
    vec2 edge = min(coords.xy, 1.0 - coords.xy);
    float edgeFade = clamp(min(edge.x, edge.y) * 20.0, 0.0, 1.0);
    if (edgeFade <= 0.0 || coords.z > 1.0) return 1.0;

    vec2 texelPosition = coords.xy / shadowTexelSize - 0.5;
    vec2 base = floor(texelPosition);
    vec2 f = texelPosition - base;
    vec4 weightsX = vec4(1.0 - f.x, 1.0, 1.0, f.x);
    vec4 weightsY = vec4(1.0 - f.y, 1.0, 1.0, f.y);

    float lit = 0.0;
    for (int y = 0; y < 4; ++y)
    {
        for (int x = 0; x < 4; ++x)
        {
            lit += weightsX[x] * weightsY[y] * ShadowTest(base + vec2(x - 1, y - 1), coords.z);
        }
    }
    return mix(1.0, lit / 9.0, edgeFade);
}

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

    vec3 V = normalize(viewPos - fragPosition);
    vec3 L = normalize(sunDirection);
    vec3 H = normalize(L + V);
    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 1e-3);
    float NdotH = max(dot(N, H), 0.0);

    // Cook-Torrance GGX specular for a dielectric (F0 = 0.04)
    float a = roughness * roughness;
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / (PI * d * d);
    float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    float G = (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k));
    float F = 0.04 + 0.96 * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    float specular = (D * G * F) / max(4.0 * NdotV * NdotL, 1e-3);

    float sun = SunVisibility(geometryNormal);
    vec3 direct = ((1.0 - F) * albedo / PI + specular) * sunColor * NdotL * sun;
    vec3 ambient = mix(groundAmbient, skyAmbient, N.y * 0.5 + 0.5) * albedo * occlusion;
    vec3 color = (direct + ambient) * exposure;

    // Height fog: use the density at the average height between eye and surface,
    // so looking down from high up is clearer than looking across the ground.
    float distance = length(viewPos - fragPosition);
    float averageHeight = max(0.5 * (viewPos.y + fragPosition.y), 0.0);
    float density = fogDensity * exp(-fogHeightFalloff * averageHeight);
    float fog = 1.0 - exp(-pow(distance * density, 2.0));
    color = mix(color, fogColor * exposure, fog);

    finalColor = vec4(LinearToSrgb(ToneMap(color)), 1.0);
}
