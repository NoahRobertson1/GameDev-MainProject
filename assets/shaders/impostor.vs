#version 330

// Impostor cards: a unit quad per instance, turned about the vertical to
// face the viewer (or the sun, in the shadow pass), showing the baked
// picture taken from the nearest direction.
in vec3 vertexPosition; // x in [-0.5, 0.5], y in [0, 1]
in vec2 vertexTexCoord;
in mat4 instanceTransform; // Position, yaw and uniform scale of the copy

uniform mat4 mvp;           // View-projection
uniform vec3 facePosition;  // Main pass: the camera. Unused when faceDirection is set.
uniform vec3 faceDirection; // Shadow pass: horizontal direction towards the sun (zero in the main pass)
uniform vec2 impostorSize;  // Card width and height in metres, before scaling
uniform float impostorBottom; // Height of the card's bottom edge above the origin, before scaling
uniform float viewCount;

out vec2 fragTexCoord;
out vec3 fragPosition;
out vec3 fragRight;
out vec3 fragTowards;
out float fragHalfWidth;

void main()
{
    vec3 origin = instanceTransform[3].xyz;
    vec3 xAxis = instanceTransform[0].xyz;
    float scale = length(xAxis);
    float yaw = atan(-xAxis.z, xAxis.x);

    vec3 towards = dot(faceDirection, faceDirection) > 0.0 ? faceDirection : facePosition - origin;
    towards.y = 0.0;
    towards = length(towards) > 1e-4 ? normalize(towards) : vec3(0.0, 0.0, 1.0);
    vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), towards));

    // Which baked view: the viewer's direction around the model, in the model's own frame.
    float azimuth = atan(towards.x, towards.z) - yaw;
    float view = floor(fract(azimuth / 6.2831853 + 0.5 / viewCount) * viewCount);
    fragTexCoord = vec2((view + vertexTexCoord.x) / viewCount, vertexTexCoord.y);

    vec3 world = origin + right * (vertexPosition.x * impostorSize.x * scale)
                        + vec3(0.0, (impostorBottom + vertexPosition.y * impostorSize.y) * scale, 0.0);
    fragPosition = world;
    fragRight = right;
    fragTowards = towards;
    fragHalfWidth = 0.5 * impostorSize.x * scale;
    gl_Position = mvp * vec4(world, 1.0);
}
