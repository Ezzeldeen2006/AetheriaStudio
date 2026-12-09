#version 460 core

#include "common/types.glsl"

layout(binding = TEX_BEDROCK_H) uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)    uniform sampler2D uSandH;
layout(binding = TEX_WATER_H)   uniform sampler2D uWaterH;
layout(binding = TEX_LAVA_HT)   uniform sampler2D uLavaHT;

out vec2 vRingUv;

const int kSegments = 48;
const float kTwoPi = 6.28318530718;

void main() {
    // Procedural triangle strip ring (2 * (kSegments + 1) vertices, zero VBO needed!)
    int seg = gl_VertexID / 2;
    int edge = gl_VertexID & 1; // 0 = inner, 1 = outer

    float ang = (float(seg) / float(kSegments)) * kTwoPi;
    float radius = max(uBrushPosRad.z, 2.0);
    float innerR = max(radius - 1.15, radius * 0.84);
    float r = (edge == 0) ? innerR : (radius + 0.35);

    vec2 worldXZ = uBrushPosRad.xy + vec2(cos(ang), sin(ang)) * r;
    float worldSize = uFluidGrid.y;
    vec2 uv = clamp((worldXZ + vec2(worldSize * 0.5)) / max(worldSize, 1.0), vec2(0.0), vec2(1.0));

    float g = texture(uBedrockH, uv).r + texture(uSandH, uv).r;
    float w = texture(uWaterH, uv).r;
    float l = texture(uLavaHT, uv).r;
    float y = g + max(w, l) + 0.32;

    vRingUv = vec2(float(seg) / float(kSegments), float(edge));
    gl_Position = uViewProj * vec4(worldXZ.x, y, worldXZ.y, 1.0);
}
