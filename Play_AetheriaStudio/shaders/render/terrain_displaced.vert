#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData;

layout(binding = TEX_BEDROCK_H) uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)    uniform sampler2D uSandH;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec4 vColorData;
flat out uint vEntityId;
flat out uint vMatMode;

float SampleTotalH(vec2 uv) {
    return texture(uBedrockH, uv).r + texture(uSandH, uv).r;
}

void main() {
    float worldSize = uFluidGrid.y;
    float halfSize  = worldSize * 0.5;
    vec2 uv = (aPosition.xz + vec2(halfSize)) / max(worldSize, 1.0);

    float h = SampleTotalH(uv);
    vec2 texel = 1.0 / vec2(uFluidGrid.x);
    float cell = uFluidGrid.z;

    float hL = SampleTotalH(clamp(uv - vec2(texel.x, 0.0), vec2(0.0), vec2(1.0)));
    float hR = SampleTotalH(clamp(uv + vec2(texel.x, 0.0), vec2(0.0), vec2(1.0)));
    float hD = SampleTotalH(clamp(uv - vec2(0.0, texel.y), vec2(0.0), vec2(1.0)));
    float hU = SampleTotalH(clamp(uv + vec2(0.0, texel.y), vec2(0.0), vec2(1.0)));

    vec3 worldPos = vec3(aPosition.x, h, aPosition.z);
    vWorldPos    = worldPos;
    vWorldNormal = normalize(vec3(-(hR - hL) / (2.0 * cell), 1.0, -(hU - hD) / (2.0 * cell)));
    vColorData   = vec4(uv, 0.0, 0.0); // xy = simUv for terrain PBR shader
    vEntityId    = uEntityFlags.x;
    vMatMode     = 1u;
    gl_Position  = uViewProj * vec4(worldPos, 1.0);
}
