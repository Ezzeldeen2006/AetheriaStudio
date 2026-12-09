#version 460 core

#include "common/types.glsl"

in vec2 vUv;
in vec3 vWorldPos;
in float vHeightFrac;

layout(location = 0) out vec4 oHdrColor;

void main() {
    float t = uViewportFarTime.w;
    uint mode = uEntityFlags.z;

    if (mode == 3u) {
        // Continuous 3D Spirit Ribbon Tail
        float edge = 1.0 - abs(vUv.x * 2.0 - 1.0);
        float along = (1.0 - vHeightFrac);
        float wave = 0.72 + 0.28 * sin(vHeightFrac * 18.0 - t * 8.0);
        vec3 col = mix(uBaseColorRough.rgb, uEmissiveMetal.rgb, edge * 0.65);
        float alpha = clamp(pow(edge, 1.35) * along * wave * 0.72, 0.0, 0.78);
        oHdrColor = vec4(col, alpha);
        return;
    }

    // Mode 1 = Inhale Funnel, Mode 2 = Exhale Pouring Column
    float dirSign = (mode == 1u) ? -1.0 : 1.0;
    float s1 = sin(vUv.x * 25.1327 + vHeightFrac * 16.0 + dirSign * t * 11.0);
    float s2 = cos(vUv.x * 12.5663 - vHeightFrac * 10.0 + dirSign * t * 7.5);
    float streaks = smoothstep(-0.15, 0.85, 0.55 * s1 + 0.45 * s2);

    float endFade = smoothstep(0.0, 0.12, vHeightFrac) * (1.0 - smoothstep(0.86, 1.0, vHeightFrac));
    vec3 darkBody = uBaseColorRough.rgb * 0.55;
    vec3 brightRibbon = mix(uBaseColorRough.rgb, uEmissiveMetal.rgb, 0.65);
    vec3 col = mix(darkBody, brightRibbon, streaks);
    float alpha = (mode == 1u)
        ? clamp((0.18 + 0.52 * streaks) * endFade, 0.0, 0.70)
        : clamp((0.35 + 0.50 * streaks) * endFade, 0.0, 0.84);
    oHdrColor = vec4(col, alpha);
}
