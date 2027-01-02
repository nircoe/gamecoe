in vec3 localPos;
in vec3 worldPos;
flat in mat3 normalMatrix;
flat in vec4 color;
flat in uint mirrored;
out vec4 FragColor;

layout (std140) uniform CameraMatrices
{
    mat4 projection;
    mat4 view;
    vec3 cameraForward;
};

const float RADIUS = 0.5;

bool isOutsideDepthRange(vec4 clipPos)
{
    return abs(clipPos.z) > clipPos.w;
}

vec3 calculateShadedColor(vec3 normal, vec3 viewDirection)
{
    vec3 lightDirection = normalize(vec3(1.0, 2.0, 3.0));

    const float AMBIENT = 0.2;
    float diffuse = max(dot(normal, lightDirection), AMBIENT);

    vec3 reflectDirection = reflect(-lightDirection, normal);
    float specular = pow(max(dot(viewDirection, reflectDirection), 0.0), 32.0) * 0.5;

    return color.rgb * diffuse + specular;
}

void main()
{
    bool isFrontFace = gl_FrontFacing != (mirrored == 1u);
    if (isFrontFace) discard;

    bool isOrthographic = projection[2][3] == 0.0;
    vec3 worldRay = isOrthographic ? cameraForward : worldPos;
    vec3 localRay = worldRay * normalMatrix;
    float rayLength = length(localRay);
    vec3 direction = localRay / rayLength;

    float middle = -dot(localPos, direction);
    vec3 closest = localPos + middle * direction;
    float halfChordSquared = RADIUS * RADIUS - dot(closest, closest);
    if (halfChordSquared < 0.0) discard;
    float halfChord = sqrt(halfChordSquared);

    float hit = middle - halfChord;
    float normalSign = 1.0;
    vec4 clipPos = projection * view * vec4(worldPos + worldRay * (hit / rayLength), 1.0);
    // gl_FragDepth is clamped, not clipped, so a hit past the near or far plane would still be drawn
    if (isOutsideDepthRange(clipPos))
    {
        hit = middle + halfChord;
        normalSign = -1.0;
        clipPos = projection * view * vec4(worldPos + worldRay * (hit / rayLength), 1.0);
        if (isOutsideDepthRange(clipPos)) discard;
    }

    vec3 normal = normalSign * normalize(normalMatrix * (localPos + hit * direction));

    gl_FragDepth = 0.5 * (gl_DepthRange.diff * clipPos.z / clipPos.w + gl_DepthRange.near + gl_DepthRange.far);
    FragColor = vec4(calculateShadedColor(normal, -normalize(worldRay)), color.a);
}
