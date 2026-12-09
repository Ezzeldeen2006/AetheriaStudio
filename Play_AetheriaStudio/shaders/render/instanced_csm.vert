#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData;

struct InstanceData {
    mat4 model;
    vec4 boundsSphere;
    vec4 colorParams;
    uvec4 meta;
};

layout(std430, binding = SSBO_INSTANCES) readonly buffer InstanceBuffer {
    InstanceData uInstances[];
};

layout(std430, binding = SSBO_VISIBLE_INDICES) readonly buffer VisibleBuffer {
    uint uVisibleIndices[];
};

layout(binding = TEX_BEDROCK_H) uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)    uniform sampler2D uSandH;

void main() {
    uint instIdx = uVisibleIndices[gl_BaseInstance + gl_InstanceID];
    InstanceData inst = uInstances[instIdx];

    vec2 baseXZ = inst.model[3].xz;
    vec2 simUv = (baseXZ + vec2(uFluidGrid.y * 0.5)) / max(uFluidGrid.y, 1.0);
    float liveGroundY = texture(uBedrockH, simUv).r + texture(uSandH, simUv).r;

    float scaleMod = 1.0;
    if (inst.meta.z == 1u) {
        scaleMod = smoothstep(uFluidGrid.w - 0.05, uFluidGrid.w + 0.45, liveGroundY);
    }

    mat4 model = inst.model;
    model[3].y = liveGroundY - ((inst.meta.x == 2u) ? 0.55 : 0.16);

    int cascadeIdx = clamp(int(uPostParams.w + 0.5), 0, CSM_CASCADE_COUNT - 1);
    gl_Position = uLightSpaceMatrices[cascadeIdx] * (model * vec4(aPosition * scaleMod, 1.0));
}
