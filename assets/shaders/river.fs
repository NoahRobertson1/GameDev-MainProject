#version 330

// Running water: ripples and flecks of foam carried downstream (faster in
// mid-stream than by the banks), the bed showing through the shallows, white
// water where it falls and where the fall lands.
in vec3 fragPosition;
in vec3 fragNormal;
in vec2 fragStream; // Metres from mid-stream, metres downstream
in vec4 fragColor;  // Red: how churned the water is. Green: a falling sheet.

uniform float time;
uniform vec3 waterColor; // Linear
uniform float halfWidth;

out vec4 finalColor;

#include "lighting.glsl"

// The surface's height: ripples drawn out along the flow.
float StreamHeight(vec2 q)
{
    return ValueNoise(q * vec2(1.5, 0.5)) + 0.5 * ValueNoise(q * vec2(3.9, 1.2) + vec2(3.1, 0.0)) +
           0.25 * ValueNoise(q * vec2(9.0, 2.9) + vec2(0.0, 7.7));
}

// Lines of foam and bubbles strung out along the flow.
float Flecks(vec2 q)
{
    return ValueNoise(q * vec2(4.6, 0.6)) * 0.55 + ValueNoise(q * vec2(12.0, 1.7) + vec2(5.2, 1.3)) * 0.45;
}

void main()
{
    vec3 surface = normalize(fragNormal);
    float churn = fragColor.r;
    float sheet = fragColor.g;
    float edge = clamp(abs(fragStream.x) / max(halfWidth, 0.1), 0.0, 1.3);
    float midstream = 1.0 - min(edge, 1.0);

    // The water moves: quickest mid-stream, slow along the banks, hurried where it has just
    // fallen. Each place has its own speed, which would smear a pattern out for ever, so the
    // pattern is carried a few metres, faded out and started again, in two turns that cover
    // for each other.
    float speed = mix(0.45, 1.9, smoothstep(0.0, 0.7, midstream)) + 1.2 * churn * (1.0 - sheet);
    const float Turn = 5.0; // Seconds
    const float e = 0.07;
    float height = 0.0;
    vec2 slope = vec2(0.0);
    float flecks = 0.0;
    for (int k = 0; k < 2; ++k)
    {
        float phase = fract(time / Turn + 0.5 * float(k));
        float weight = 1.0 - abs(2.0 * phase - 1.0);
        vec2 q = vec2(fragStream.x, fragStream.y - speed * Turn * (phase - 0.5)) + float(k) * vec2(17.3, 41.9);
        float h = StreamHeight(q);
        height += weight * h;
        slope += weight * vec2(StreamHeight(q + vec2(e, 0.0)) - h, StreamHeight(q + vec2(0.0, e)) - h) / e;
        flecks += weight * Flecks(q);
    }

    vec3 V = normalize(viewPos - fragPosition);
    vec3 N = normalize(surface + vec3(-slope.x, 0.0, -slope.y) * 0.11 * (1.0 - sheet));
    float fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(N, V), 0.0), 4.0);

    // Shallow by the banks (clear, the stones of the bed showing), deep and dark in the middle.
    float shallow = smoothstep(0.45, 1.0, edge);
    vec3 deep = waterColor * vec3(0.32, 0.55, 0.47);
    vec3 thin = waterColor * vec3(0.75, 0.8, 0.55);
    vec3 body = ShadeSurface(fragPosition, mix(deep, thin, shallow), N, vec3(0.0, 1.0, 0.0), 0.05, 1.0);
    // What it mirrors: the bright sky high up, the dark of the trees lower down; the ripples
    // tilt the mirror, so light and dark slide downstream with them.
    vec3 R = reflect(-V, N);
    float sky = smoothstep(0.0, 0.5, R.y + (height - 0.9) * 0.3);
    vec3 reflection = fogColor * exposure * mix(vec3(0.13, 0.17, 0.12), vec3(0.9), sky);
    vec3 color = mix(body, reflection, fresnel);
    float alpha = mix(mix(0.97, 0.8, shallow), 0.99, fresnel);

    // Foam: flecks riding the current, a broken line of it along each bank, and a boil of white
    // water where a fall comes down, thinning as it is carried off.
    float riding = smoothstep(0.68, 0.8, flecks) * 0.3;
    float banks = smoothstep(0.85, 1.05, edge) * smoothstep(0.52, 0.7, flecks) * 0.5;
    vec2 boilAt = fragPosition.xz * 1.1;
    float boil = ValueNoise(boilAt + time * vec2(0.5, -0.9)) * 0.6 + ValueNoise(boilAt * 2.7 - time * vec2(1.3, 0.4)) * 0.4;
    float white = smoothstep(1.05 - churn * 1.15, 1.25 - churn * 0.95, boil + flecks * 0.35) * (1.0 - sheet);
    float foam = clamp(max(max(riding, banks), white), 0.0, 1.0);

    // The fall itself: strands of white water racing down the sheet, the dark behind showing
    // between them; glassy where it bends over the lip, broken up by the time it lands.
    if (sheet > 0.5)
    {
        vec2 q = vec2(fragStream.x, fragStream.y - time * 9.0);
        float strands = ValueNoise(vec2(q.x * 1.3, q.y * 0.07)) * 0.45 + ValueNoise(vec2(q.x * 4.5, q.y * 0.22)) * 0.3 +
                        ValueNoise(vec2(q.x * 15.0, q.y * 0.7)) * 0.25;
        float broken = smoothstep(0.03, 0.5, churn);
        // Where the water is thick it comes down white; between, thin veils the rock shows through.
        foam = smoothstep(0.3, 0.6, strands) * mix(0.35, 1.0, broken);
        color = mix(color, color * 0.7, broken);
        alpha = mix(mix(0.92, 0.66, broken), 1.0, foam);
        // The stream is not the same width all the way across the lip, and frays as it falls.
        float lipShape = ValueNoise(vec2(fragStream.x * 0.9, 3.7)) - 0.5;
        float ragged = edge + lipShape * 0.2 + (ValueNoise(vec2(q.x * 3.0, q.y * 0.25)) - 0.5) * 0.35 * broken + 0.05 * churn;
        alpha *= 1.0 - smoothstep(0.8, 1.0, ragged);
    }

    vec3 froth = ShadeSurface(fragPosition, vec3(0.74, 0.8, 0.84) * mix(0.7, 1.0, flecks), surface, vec3(0.0, 1.0, 0.0), 0.9, 1.0);
    color = mix(color, froth, foam);
    alpha = mix(alpha, max(alpha, 0.95), foam * (1.0 - sheet));
    // The river's own edge lies under its banks; where a low bank leaves it bare it thins away.
    alpha *= mix(1.0 - smoothstep(1.12, 1.3, edge), 1.0, sheet);
    finalColor = FinishColor(color, fragPosition, alpha);
}
