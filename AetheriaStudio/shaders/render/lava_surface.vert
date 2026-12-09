#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData;

layout(binding = TEX_BEDROCK_H) uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)    uniform sampler2D uSandH;
layout(binding = TEX_LAVA_HT)   uniform sampler2D uLavaHT;

out vec3 vWorldPos;
out vec2 vSimUv;

float SampleGround(vec2 uv) {
    return texture(uBedrockH, uv).r + texture(uSandH, uv).r;
}

void main() {
    float worldSize = uFluidGrid.y;
    float halfSize  = worldSize * 0.5;
    vec3 pos = aPosition;
    vec2 uv  = (pos.xz + vec2(halfSize)) / max(worldSize, 1.0);

    float b = SampleGround(uv);
    float lavaH = texture(uLavaHT, uv).r;

    if (lavaH > 0.005) {
        pos.y = b + lavaH + 0.03;
    } else {
        vec2 stepUv = 1.0 / vec2(uFluidGrid.x);
        float maxSurf = -1e6;
        bool hasLavaNeighbor = false;
        const vec2 offs[4] = vec2[4](
            vec2(-stepUv.x, 0.0), vec2(stepUv.x, 0.0),
            vec2(0.0, -stepUv.y), vec2(0.0, stepUv.y)
        );
        for (int i = 0; i < 4; ++i) {
            vec2 nuv = clamp(uv + offs[i], vec2(0.0), vec2(1.0));
            float nh = texture(uLavaHT, nuv).r;
            if (nh > 0.01) {
                maxSurf = max(maxSurf, SampleGround(nuv) + nh);
                hasLavaNeighbor = true;
            }
        }
        pos.y = hasLavaNeighbor ? min(maxSurf, b + 0.02) : (b - 0.35);
    }

    vWorldPos = pos;
    vSimUv    = uv;
    gl_Position = uViewProj * vec4(pos, 1.0);
}
