in vec3 localPos;
in vec3 worldPos;
flat in mat3 faceNormals;
flat in float volume;
flat in vec4 color;
flat in uint shape;
flat in uint mirrored;
out vec4 FragColor;

layout (std140) uniform CameraMatrices
{
    mat4 projection;
    mat4 view;
    vec3 cameraForward;
};

const uint BOX = 3u;
const uint CIRCLE = 4u;
const float RADIUS = 0.5;

bool isBoxEntryCutByNearPlane()
{
    bool isOrthographic = projection[2][3] == 0.0;
    vec3 worldRay = isOrthographic ? cameraForward : worldPos;
    vec3 facing = worldRay * faceNormals;
    vec3 depthInside = 0.5 + localPos * sign(facing) * sign(volume);
    vec3 steps = depthInside * abs(volume) / max(abs(facing), 1e-30);
    float stepBack = min(steps.x, min(steps.y, steps.z));

    vec4 clipPos = projection * view * vec4(worldPos - worldRay * stepBack, 1.0);
    return clipPos.z < -clipPos.w;
}

void main()
{
    float dist = length(localPos.xy);
    float edgeWidth = max(fwidth(dist), 1e-6);
    float alpha = 1.0;

    if (shape == CIRCLE)
    {
        alpha = 1.0 - smoothstep(RADIUS - edgeWidth, RADIUS, dist);
        if (alpha <= 0.0) discard;
    }

    // The near plane clips the front face there, so the back face is the only one left to draw
    bool isBackFace = gl_FrontFacing == (mirrored == 1u);
    if (shape == BOX && isBackFace && !isBoxEntryCutByNearPlane()) discard;

    FragColor = vec4(color.rgb, color.a * alpha);
}
