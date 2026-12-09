#version 460 core

#include "common/types.glsl"

layout(binding = TEX_HDR_COLOR) uniform sampler2D uSrcTex;

in vec2 vUv;
layout(location = 0) out vec3 oDownsampled;

float Luma(vec3 c) {
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

float KarisWeight(vec3 c) {
    return 1.0 / (1.0 + max(Luma(c), 0.0));
}

vec3 SafeSample(vec2 uv) {
    vec3 c = texture(uSrcTex, clamp(uv, vec2(0.0), vec2(1.0))).rgb;
    if (any(isnan(c)) || any(isinf(c))) return vec3(0.0);
    return max(c, vec3(0.0));
}

void main() {
    vec2 texel = 1.0 / vec2(textureSize(uSrcTex, 0));
    float x = texel.x;
    float y = texel.y;

    // Jorge Jimenez 13-tap Call of Duty downsample pattern
    vec3 a = SafeSample(vUv + vec2(-2.0 * x,  2.0 * y));
    vec3 b = SafeSample(vUv + vec2( 0.0,      2.0 * y));
    vec3 c = SafeSample(vUv + vec2( 2.0 * x,  2.0 * y));
    vec3 d = SafeSample(vUv + vec2(-2.0 * x,  0.0));
    vec3 e = SafeSample(vUv);
    vec3 f = SafeSample(vUv + vec2( 2.0 * x,  0.0));
    vec3 g = SafeSample(vUv + vec2(-2.0 * x, -2.0 * y));
    vec3 h = SafeSample(vUv + vec2( 0.0,     -2.0 * y));
    vec3 i = SafeSample(vUv + vec2( 2.0 * x, -2.0 * y));
    vec3 j = SafeSample(vUv + vec2(-x,  y));
    vec3 k = SafeSample(vUv + vec2( x,  y));
    vec3 l = SafeSample(vUv + vec2(-x, -y));
    vec3 m = SafeSample(vUv + vec2( x, -y));

    bool isMip0 = (uPostParams.w < 0.5);
    if (isMip0) {
        // Karis average on mip 0 suppresses sub-pixel specular fireflies + soft HDR threshold
        vec3 g0 = (a + b + d + e) * 0.25;
        vec3 g1 = (b + c + e + f) * 0.25;
        vec3 g2 = (d + e + g + h) * 0.25;
        vec3 g3 = (e + f + h + i) * 0.25;
        vec3 g4 = (j + k + l + m) * 0.25;

        float w0 = KarisWeight(g0) * 0.125;
        float w1 = KarisWeight(g1) * 0.125;
        float w2 = KarisWeight(g2) * 0.125;
        float w3 = KarisWeight(g3) * 0.125;
        float w4 = KarisWeight(g4) * 0.5;
        vec3 col = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / max(w0 + w1 + w2 + w3 + w4, 1e-4);

        // Smooth soft-knee highlight extraction so lava, embers & lasers bloom cleanly without milky daytime sky haze
        float br = max(max(col.r, col.g), col.b);
        const float threshold = 1.10;
        const float knee = 0.45;
        float rq = clamp(br - threshold + knee, 0.0, 2.0 * knee);
        rq = (rq * rq) / max(4.0 * knee, 1e-4);
        float contrib = max(rq, br - threshold) / max(br, 1e-4);
        oDownsampled = max(col * clamp(contrib, 0.0, 1.0), vec3(0.0));
    } else {
        vec3 col = e * 0.125
                 + (a + c + g + i) * 0.03125
                 + (b + d + f + h) * 0.0625
                 + (j + k + l + m) * 0.125;
        oDownsampled = max(col, vec3(0.0));
    }
}
