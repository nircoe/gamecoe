layout (location = 0) in vec3 aPos;
layout (location = 1) in vec4 modelRow0;
layout (location = 2) in vec4 modelRow1;
layout (location = 3) in vec4 modelRow2;
layout (location = 4) in vec4 instanceColor;
layout (location = 5) in uint instanceShape;

layout (std140) uniform CameraMatrices
{
    mat4 projection;
    mat4 view;
    vec3 cameraPosition;
    vec3 cameraForward;
};

out vec2 localPos;
flat out vec4 color;
flat out uint shape;

const uint TRIANGLE = 1u;

void main()
{
    vec4 position = vec4(aPos, 1.0);
    if (instanceShape == TRIANGLE && aPos.y > 0.0) position.x = 0.0;

    vec4 worldPos = vec4(dot(modelRow0, position), dot(modelRow1, position), dot(modelRow2, position), 1.0);

    localPos = position.xy;
    color = instanceColor;
    shape = instanceShape;
    gl_Position = projection * view * worldPos;
}
