// Shared outdoor lighting: sun with shadows, hemispheric ambient, height fog,
// ground mist and tone mapping. Included (see render/ShaderLoader) by lit.fs, terrain.fs,
// water.fs and impostor.fs so every surface is lit the same way. The
// uniforms are set by render/LightingUniforms.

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

// Ground mist: a thicker layer lying low (in valleys and over wetlands),
// thinning quickly with height, in slowly drifting patches.
uniform float mistDensity;    // Per metre at mistHeight
uniform float mistHeight;     // World height where the mist is thickest
uniform float mistFalloff;    // Per metre above mistHeight
uniform float mistPatchSize;  // Metres across a patch
uniform vec2 mistDrift;       // Metres the patches have drifted (x, z)

// Lamps: the nearest few to the camera (see LocalLights).
#define MAX_LOCAL_LIGHTS 12
uniform int localLightCount;
uniform vec4 localLightPosition[MAX_LOCAL_LIGHTS];  // xyz, and how far it reaches
uniform vec4 localLightColor[MAX_LOCAL_LIGHTS];     // Linear colour * strength, and the cosine of its cone's edge
uniform vec4 localLightDirection[MAX_LOCAL_LIGHTS]; // The way a spotlight points, and the cosine of its full-strength cone

// Sun shadow map
uniform int shadowEnabled;
uniform sampler2D shadowMap;
uniform mat4 lightViewProjection;
uniform float shadowTexelSize;     // 1 / shadow map resolution
uniform float shadowNormalOffset;  // Metres to push the lookup out along the normal (stops self-shadowing acne)
uniform float shadowDepthBias;     // In shadow-map depth units

const float PI = 3.14159265;

// Cheap smooth value noise in [0, 1].
float Hash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float ValueNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hash(i), Hash(i + vec2(1.0, 0.0)), u.x), mix(Hash(i + vec2(0.0, 1.0)), Hash(i + vec2(1.0, 1.0)), u.x), u.y);
}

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
float SunVisibility(vec3 position, vec3 geometryNormal)
{
    if (shadowEnabled == 0) return 1.0;

    vec3 offsetPosition = position + geometryNormal * shadowNormalOffset;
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

// How much of the light reflected from the surroundings a surface sends to
// the eye, given its specular colour (the split-sum approximation, after
// Karis 2014).
vec3 EnvironmentSpecular(vec3 F0, float roughness, float NdotV)
{
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    vec2 AB = vec2(-1.04, 1.04) * a004 + r.zw;
    return F0 * AB.x + AB.y;
}

// The light the lamps shed on a point: no shadows, falling away with distance
// to nothing at each one's range, and a little on surfaces turned away (so
// grass and leaves, whose normals point anywhere, are lit evenly).
vec3 LocalLights(vec3 position, vec3 N)
{
    vec3 light = vec3(0.0);
    for (int i = 0; i < localLightCount; ++i)
    {
        vec3 toLight = localLightPosition[i].xyz - position;
        float range = localLightPosition[i].w;
        float d2 = dot(toLight, toLight);
        if (d2 >= range * range) continue;
        vec3 L = toLight * inversesqrt(max(d2, 1e-4));
        float window = 1.0 - (d2 * d2) / (range * range * range * range);
        float falloff = window * window / (1.0 + 0.12 * d2);
        float cone = smoothstep(localLightColor[i].w, localLightDirection[i].w, dot(-L, localLightDirection[i].xyz));
        light += localLightColor[i].rgb * (falloff * cone * (max(dot(N, L), 0.0) * 0.8 + 0.2));
    }
    return light;
}

// Sun (Cook-Torrance GGX) plus hemispheric ambient, before fog, with `sun` =
// how much sunlight reaches the point. Metals (metalness 1) tint their
// reflections with `albedo` and have no diffuse light; dielectrics reflect
// 4 percent head-on. `reflections` (0-1) adds the sky and ground mirrored in
// the surface, blurred by its roughness.
vec3 ShadeSurfacePbr(vec3 position, vec3 albedo, vec3 N, float roughness, float metalness, float occlusion, float sun,
                     float reflections)
{
    vec3 V = normalize(viewPos - position);
    vec3 L = normalize(sunDirection);
    vec3 H = normalize(L + V);
    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 1e-3);
    float NdotH = max(dot(N, H), 0.0);

    float a = roughness * roughness;
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / (PI * d * d);
    float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    float G = (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k));
    vec3 F0 = mix(vec3(0.04), albedo, metalness);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 1e-3);

    vec3 diffuse = albedo * (1.0 - metalness);
    vec3 direct = ((1.0 - F) * diffuse / PI + specular) * sunColor * NdotL * sun;
    direct += mix(diffuse, albedo * 0.5, metalness) * LocalLights(position, N);
    vec3 ambient = mix(groundAmbient, skyAmbient, N.y * 0.5 + 0.5) * diffuse * occlusion;

    // Above the horizon the sky is seen as the fog colour (what it is drawn
    // in), usually brighter than the light it sheds; below, the ground.
    vec3 R = reflect(-V, N);
    float blur = 0.15 + roughness;
    vec3 surroundings = mix(groundAmbient, max(fogColor, skyAmbient), smoothstep(-blur, blur, R.y));
    vec3 reflection = surroundings * EnvironmentSpecular(F0, roughness, NdotV) * occlusion * reflections;
    return (direct + ambient + reflection) * exposure;
}

// A dielectric lit by sun and ambient only (nothing mirrored in it).
vec3 ShadeSurfaceLit(vec3 position, vec3 albedo, vec3 N, float roughness, float occlusion, float sun)
{
    return ShadeSurfacePbr(position, albedo, N, roughness, 0.0, occlusion, sun, 0.0);
}

// As above, with shadows looked up at the point. N is the shading normal
// (normal-mapped), geometryNormal the surface's own normal (for the lookup).
vec3 ShadeSurface(vec3 position, vec3 albedo, vec3 N, vec3 geometryNormal, float roughness, float occlusion)
{
    return ShadeSurfaceLit(position, albedo, N, roughness, occlusion, SunVisibility(position, geometryNormal));
}

// Any surface, metal or not, with the surroundings mirrored in it. Rough
// dielectrics barely show them (their share is already in the tuned ambient
// light); smooth ones and metals fully.
vec3 ShadeSurfaceMetal(vec3 position, vec3 albedo, vec3 N, vec3 geometryNormal, float roughness, float metalness,
                       float occlusion)
{
    float reflections = mix((1.0 - roughness) * (1.0 - roughness), 1.0, metalness);
    return ShadeSurfacePbr(position, albedo, N, roughness, metalness, occlusion, SunVisibility(position, geometryNormal),
                           reflections);
}

// How much of the view to a point is hidden by fog: the overall haze (using
// its density at the average height between eye and surface, so looking down
// from high up is clearer) and the ground mist (summed exactly along the line
// of sight through its exponential height profile).
float FogAmount(vec3 position)
{
    float distance = length(viewPos - position);
    float averageHeight = max(0.5 * (viewPos.y + position.y), 0.0);
    float density = fogDensity * exp(-fogHeightFalloff * averageHeight);
    float haze = 1.0 - exp(-pow(distance * density, 2.0));

    float rise = (position.y - viewPos.y) * mistFalloff;
    float alongRay = abs(rise) > 1e-3 ? (1.0 - exp(-rise)) / rise : 1.0;
    float mistDepth = mistDensity * exp(-mistFalloff * (viewPos.y - mistHeight)) * distance * alongRay;

    // Patchy: thicker and thinner areas, sampled at the point and halfway there.
    vec2 middle = 0.5 * (viewPos.xz + position.xz);
    float patches = 0.5 * (ValueNoise((position.xz - mistDrift) / mistPatchSize)
                         + ValueNoise((middle - mistDrift) / mistPatchSize));
    mistDepth *= mix(0.35, 1.65, patches);

    return 1.0 - (1.0 - haze) * exp(-mistDepth);
}

// Fogged, tone-mapped, sRGB-encoded output colour.
vec4 FinishColor(vec3 color, vec3 position, float alpha)
{
    color = mix(color, fogColor * exposure, FogAmount(position));
    return vec4(LinearToSrgb(ToneMap(color)), alpha);
}
