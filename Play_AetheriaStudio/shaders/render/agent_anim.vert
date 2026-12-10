#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData; // rgb = base color, a = partId (0..8)

struct AnimAgent {
    vec4 posYaw;    // xyz = worldPos, w = yawRad
    vec4 scaleAnim; // x = scale, y = animPhase, z = animState(0=idle,1=walk,2=dance,3=panic,4=canoe,5=bird,6=crystal), w = torchGlow
    vec4 tintParam; // rgb = tribe/element color, w = bankOrPitchRad
};

layout(std430, binding = SSBO_ANIM_AGENTS) readonly buffer AnimAgentBuffer {
    AnimAgent uAgents[];
};

layout(binding = TEX_BEDROCK_H) uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)    uniform sampler2D uSandH;
layout(binding = TEX_WATER_H)   uniform sampler2D uWaterH;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec4 vColorData;
flat out uint vEntityId;
flat out uint vMatMode;

mat3 RotY(float a) {
    float c = cos(a), s = sin(a);
    return mat3(c, 0.0, -s,  0.0, 1.0, 0.0,  s, 0.0, c);
}

vec3 RotateX(vec3 p, float a) {
    float c = cos(a), s = sin(a);
    return vec3(p.x, p.y * c - p.z * s, p.y * s + p.z * c);
}

vec3 RotateZ(vec3 p, float a) {
    float c = cos(a), s = sin(a);
    return vec3(p.x * c - p.y * s, p.x * s + p.y * c, p.z);
}

void main() {
    uint agentIdx = uEntityFlags.z + uint(gl_InstanceID);
    if (agentIdx >= uAgents.length()) {
        gl_Position = vec4(0.0, 0.0, -2.0, 1.0);
        return;
    }
    AnimAgent ag = uAgents[agentIdx];

    int partId    = int(aColorData.a + 0.5);
    int animState = int(ag.scaleAnim.z + 0.5);
    float phase   = ag.scaleAnim.y;
    float scale   = ag.scaleAnim.x;

    vec3 localPos = aPosition;
    vec3 localN   = aNormal;

    // Procedural skeletal-style articulation by partId & animState!
    if (animState <= 3) {
        // Tribal Villager / Shaman
        float stride = 0.0;
        float hop    = 0.0;
        if (animState == 1) { // Walk / March
            stride = sin(phase * 1.4) * 0.58;
            hop    = abs(sin(phase * 1.4)) * 0.09;
        } else if (animState == 2) { // Energetic Totem Ritual Dance!
            stride = sin(phase * 2.2) * 0.48;
            hop    = abs(sin(phase * 2.2)) * 0.34;
        } else if (animState == 3) { // Panic Flee!
            stride = sin(phase * 2.8) * 0.78;
            hop    = abs(sin(phase * 2.8)) * 0.16;
        }

        if (partId == 2) {
            localPos = RotateX(localPos - vec3(0.0, 0.80, 0.0),  stride) + vec3(0.0, 0.80, 0.0);
            localN   = RotateX(localN, stride);
        } else if (partId == 3) {
            localPos = RotateX(localPos - vec3(0.0, 0.80, 0.0), -stride) + vec3(0.0, 0.80, 0.0);
            localN   = RotateX(localN, -stride);
        } else if (partId == 4) {
            float armA = (animState == 2 || animState == 3) ? (-2.2 + sin(phase * 2.2) * 0.4) : (-stride * 0.75);
            localPos = RotateX(localPos - vec3(0.0, 1.50, 0.0), armA) + vec3(0.0, 1.50, 0.0);
            localN   = RotateX(localN, armA);
        } else if (partId == 5 || partId == 6) {
            float armR = (ag.scaleAnim.w > 0.5) ? (-0.75 + sin(phase * 1.4) * 0.15) : (stride * 0.75);
            if (animState == 2) armR = -2.35 + cos(phase * 2.2) * 0.35;
            localPos = RotateX(localPos - vec3(0.0, 1.50, 0.0), armR) + vec3(0.0, 1.50, 0.0);
            localN   = RotateX(localN, armR);
        }
        localPos.y += hop;
    } else if (animState == 4) {
        // Outrigger Canoe rocking on waves
        float pitch = sin(phase * 0.65) * 0.045;
        localPos = RotateX(RotateZ(localPos, ag.tintParam.w), pitch);
        localN   = RotateX(RotateZ(localN, ag.tintParam.w), pitch);
    } else if (animState == 5) {
        // Seabird wing flapping + banking
        float flap = sin(phase * 2.6) * 0.48;
        if (partId == 7) { localPos = RotateZ(localPos,  flap); localN = RotateZ(localN,  flap); }
        if (partId == 8) { localPos = RotateZ(localPos, -flap); localN = RotateZ(localN, -flap); }
        localPos = RotateZ(localPos, ag.tintParam.w);
        localN   = RotateZ(localN, ag.tintParam.w);
    }

    // Track live GPU terrain height — and walk cleanly ON TOP of frozen Cryo-Lock water instead of sinking to seabed!
    vec3 basePos = ag.posYaw.xyz;
    vec2 simUv = clamp((basePos.xz + vec2(uFluidGrid.y * 0.5)) / max(uFluidGrid.y, 1.0), vec2(0.002), vec2(0.998));
    float groundY = texture(uBedrockH, simUv).r + texture(uSandH, simUv).r;
    float wH = texture(uWaterH, simUv).r;
    if (animState <= 3) {
        bool frozenWalk = (uFluidTsunamiWave.y > 0.10) && (wH > 0.04);
        basePos.y = frozenWalk ? (groundY + wH + 0.04) : max(groundY, uFluidGrid.w - 0.15);
    } else if (animState == 4) {
        basePos.y = max(groundY + wH, uGroundAmbient.w) + 0.05;
    }

    mat3 rY = RotY(ag.posYaw.w);
    vec3 worldPos = basePos + rY * (localPos * scale);
    vWorldPos    = worldPos;
    vWorldNormal = normalize(rY * localN);

    // Color & emissive encoding for gbuffer_mesh.frag (vMatMode == 4u)
    vec3 outCol = aColorData.rgb;
    float emissiveAmt = 0.0;
    if (animState <= 3) {
        if (partId == 0) outCol = ag.tintParam.rgb; // Tunic in tribe/totem color
        if (partId == 6) {
            if (ag.scaleAnim.w > 0.1) {
                outCol = vec3(1.0, 0.56, 0.12);
                emissiveAmt = 7.5 * ag.scaleAnim.w; // Glowing HDR Shaman Torch!
            } else {
                // Hide torch flame on non-torch villagers
                worldPos = basePos;
                vWorldPos = worldPos;
            }
        }
    } else if (animState == 6) {
        outCol = ag.tintParam.rgb;
        emissiveAmt = 5.5 * ag.scaleAnim.w;
    }

    vColorData  = vec4(outCol, emissiveAmt);
    vEntityId   = 50u + agentIdx;
    vMatMode    = 4u;
    gl_Position = uViewProj * vec4(worldPos, 1.0);
}
