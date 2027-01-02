layout (location = 0) in vec3 aPos;
layout (location = 1) in vec4 modelRow0;
layout (location = 2) in vec4 modelRow1;
layout (location = 3) in vec4 modelRow2;
layout (location = 4) in vec4 instanceColor;

layout (std140) uniform CameraMatrices
{
    mat4 projection;
    mat4 view;
    vec3 cameraForward;
};

out vec3 localPos;
out vec3 worldPos;
flat out mat3 normalMatrix;
flat out vec4 color;
flat out uint mirrored;

void main()
{
    vec4 position = vec4(aPos, 1.0);
    mat3 modelRows = mat3(modelRow0.xyz, modelRow1.xyz, modelRow2.xyz);

    localPos = aPos;
    worldPos = vec3(dot(modelRow0, position), dot(modelRow1, position), dot(modelRow2, position));
    normalMatrix = inverse(modelRows);
    color = instanceColor;
    bool isCameraMirrored = (determinant(mat2(projection)) < 0.0) != (determinant(mat3(view)) < 0.0);
    mirrored = isCameraMirrored != (determinant(modelRows) < 0.0) ? 1u : 0u;
    gl_Position = projection * view * vec4(worldPos, 1.0);
    // Keeps the far plane from clipping the back faces. The fragment shader writes the real depth.
    gl_Position.z = 0.0;
}
