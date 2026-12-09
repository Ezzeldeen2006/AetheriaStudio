#version 460 core

#include "common/types.glsl"

layout(binding = TEX_HDR_COLOR) uniform sampler2D uSrcTex;

in vec2 vUv;
layout(location = 0) out vec3 oUpsampled;

void main() {
    vec2 texel = 1.0 / vec2(textureSize(uSrcTex, 0));
    float x = texel.x * 1.15;
    float y = texel.y * 1.15;

    // 3x3 tent filter additive upsample
    vec3 a = texture(uSrcTex, vUv + vec2(-x,  y)).rgb;
    vec3 b = texture(uSrcTex, vUv + vec2( 0,  y)).rgb;
    vec3 c = texture(uSrcTex, vUv + vec2( x,  y)).rgb;
    vec3 d = texture(uSrcTex, vUv + vec2(-x,  0)).rgb;
    vec3 e = texture(uSrcTex, vUv).rgb;
    vec3 f = texture(uSrcTex, vUv + vec2( x,  0)).rgb;
    vec3 g = texture(uSrcTex, vUv + vec2(-x, -y)).rgb;
    vec3 h = texture(uSrcTex, vUv + vec2( 0, -y)).rgb;
    vec3 i = texture(uSrcTex, vUv + vec2( x, -y)).rgb;

    vec3 tent = e * 4.0 + (b + d + f + h) * 2.0 + (a + c + g + i);
    oUpsampled = max(tent * (1.0 / 16.0), vec3(0.0));
}
