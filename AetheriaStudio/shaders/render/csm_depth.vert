#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData;

void main() {
    int cascadeIdx = clamp(int(uPostParams.w + 0.5), 0, CSM_CASCADE_COUNT - 1);
    vec4 worldPos = uModel * vec4(aPosition, 1.0);
    gl_Position = uLightSpaceMatrices[cascadeIdx] * worldPos;
}
