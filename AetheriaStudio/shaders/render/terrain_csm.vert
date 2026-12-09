#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData;

layout(binding = TEX_BEDROCK_H) uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)    uniform sampler2D uSandH;

void main() {
    float worldSize = uFluidGrid.y;
    float halfSize  = worldSize * 0.5;
    vec2 uv = (aPosition.xz + vec2(halfSize)) / max(worldSize, 1.0);
    float h = texture(uBedrockH, uv).r + texture(uSandH, uv).r;

    int cascadeIdx = clamp(int(uPostParams.w + 0.5), 0, CSM_CASCADE_COUNT - 1);
    gl_Position = uLightSpaceMatrices[cascadeIdx] * vec4(aPosition.x, h, aPosition.z, 1.0);
}
