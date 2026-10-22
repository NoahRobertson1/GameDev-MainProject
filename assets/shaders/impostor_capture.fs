#version 330

// Impostor baking. Mode 0 stores the unlit colour (sRGB, as in the texture);
// mode 1 stores the surface normal in the view's own axes (right, up,
// towards the viewer), so the cards can be lit like the real model.
in vec2 fragTexCoord;
in vec3 fragNormal;

uniform sampler2D albedoMap;
uniform vec4 colDiffuse;
uniform float alphaCutoff;
uniform int captureMode;
uniform vec3 captureRight;
uniform vec3 captureTowards;

out vec4 finalColor;

void main()
{
    vec4 albedo = texture(albedoMap, fragTexCoord) * colDiffuse;
    if (albedo.a < alphaCutoff) discard;

    if (captureMode == 0)
    {
        finalColor = vec4(albedo.rgb, 1.0);
        return;
    }

    vec3 n = normalize(fragNormal);
    if (!gl_FrontFacing) n = -n; // Double-sided foliage faces the viewer
    vec3 local = vec3(dot(n, captureRight), n.y, dot(n, captureTowards));
    finalColor = vec4(local * 0.5 + 0.5, 1.0);
}
