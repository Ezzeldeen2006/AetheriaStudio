#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData;

struct AnimAgent {
    vec4 posYaw;
    vec4 scaleAnim;
    vec4 tintParam;
};

layout(std430, binding = SSBO_ANIM_AGENTS) readonly buffer AnimAgentBuffer {
    AnimAgent uAgents[];
};

layout(binding = TEX_BEDROCK_H) uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)    uniform sampler2D uSandH;
layout(binding = TEX_WATER_H)   uniform sampler2D uWaterH;

mat3 RotY(float a) {
    float c = cos(a), s = sin(a);
    return mat3(c, 0.0, -s,  0.0, 1.0, 0.0,  s, 0.0, c);
}

void main() {
    uint agentIdx = uEntityFlags.z + uint(gl_InstanceID);
    if (agentIdx >= uAgents.length()) {
        gl_Position = vec4(0.0, 0.0, -2.0, 1.0);
        return;
    }
    AnimAgent ag = uAgents[agentIdx];
    int animState = int(ag.scaleAnim.z + 0.5);

    vec3 basePos = ag.posYaw.xyz;
    if (animState <= 3) {
        vec2 simUv = clamp((basePos.xz + vec2(uFluidGrid.y * 0.5)) / max(uFluidGrid.y, 1.0), vec2(0.002), vec2(0.998));
        float gY = texture(uBedrockH, simUv).r + texture(uSandH, simUv).r;
        float wH = texture(uWaterH, simUv).r;
        bool frozenWalk = (uFluidTsunamiWave.y > 0.10) && (wH > 0.04);
        basePos.y = frozenWalk ? (gY + wH + 0.04) : max(gY, uFluidGrid.w - 0.15);
    } else if (animState == 4) {
        vec2 simUv = clamp((basePos.xz + vec2(uFluidGrid.y * 0.5)) / max(uFluidGrid.y, 1.0), vec2(0.002), vec2(0.998));
        float gY = texture(uBedrockH, simUv).r + texture(uSandH, simUv).r;
        float wH = texture(uWaterH, simUv).r;
        basePos.y = max(gY + wH, uFluidGrid.w) + 0.12;
    }
    vec3 worldPos = basePos + RotY(ag.posYaw.w) * (aPosition * ag.scaleAnim.x);
    int cIdx = clamp(int(uPostParams.w + 0.5), 0, CSM_CASCADE_COUNT - 1);
    gl_Position = uLightSpaceMatrices[cIdx] * vec4(worldPos, 1.0);
}
