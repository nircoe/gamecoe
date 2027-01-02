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
    vec3 cameraForward;
};

out vec3 localPos;
out vec3 worldPos;
flat out mat3 faceNormals;
flat out float volume;
flat out vec4 color;
flat out uint shape;
flat out uint mirrored;

const uint TRIANGLE = 1u;
const uint BOX = 3u;

void main()
{
    vec4 position = vec4(aPos, 1.0);
    if (instanceShape != BOX) position.z = 0.0;
    if (instanceShape == TRIANGLE && aPos.y > 0.0) position.x = 0.0;

    mat3 model = transpose(mat3(modelRow0.xyz, modelRow1.xyz, modelRow2.xyz));

    localPos = position.xyz;
    worldPos = vec3(dot(modelRow0, position), dot(modelRow1, position), dot(modelRow2, position));
    faceNormals = mat3(cross(model[1], model[2]), cross(model[2], model[0]), cross(model[0], model[1]));
    volume = dot(model[0], faceNormals[0]);
    color = instanceColor;
    shape = instanceShape;
    bool isCameraMirrored = (determinant(mat2(projection)) < 0.0) != (determinant(mat3(view)) < 0.0);
    mirrored = isCameraMirrored != (volume < 0.0) ? 1u : 0u;
    gl_Position = projection * view * vec4(worldPos, 1.0);
}
