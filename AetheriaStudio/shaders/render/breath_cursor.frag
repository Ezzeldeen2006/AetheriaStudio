#version 460 core

#include "common/types.glsl"

in vec2 vRingUv;
layout(location = 0) out vec4 oHdrColor;

void main() {
    float t = uViewportFarTime.w;
    int mode = int(uBrushPosRad.w + 0.5);
    int mat  = int(uBrushMatAmt.x + 0.5);

    vec3 col = vec3(0.45, 0.92, 1.0) * 2.2; // Ready air-cyan
    if (mat == 1)      col = vec3(1.0, 0.78, 0.28) * 2.6; // Golden sand
    else if (mat == 2) col = vec3(0.20, 0.88, 1.0) * 2.8; // Ocean turquoise
    else if (mat == 3) col = vec3(1.0, 0.36, 0.06) * 3.4; // Molten lava
    else if (mat == 4) col = vec3(0.35, 0.92, 0.42) * 2.6; // Fertile soil
    else if (mat == 10) col = vec3(0.42, 0.78, 1.0) * 3.4; // Armed [1] Petrify
    else if (mat == 11) col = vec3(0.25, 0.95, 0.65) * 3.2; // Armed [2] Rainstorm
    else if (mat == 12) col = vec3(1.0, 0.78, 0.22) * 3.4; // Armed [3] Uplift Wall
    else if (mat == 14) col = vec3(1.0, 0.28, 0.12) * 4.0; // Armed [5] Meteor Blast

    // Animated dashed energy ring rotating faster while actively inhaling/exhaling or armed
    float spin = (mode == 1) ? -t * 2.4 : ((mode == 2) ? t * 2.4 : ((mat >= 10) ? t * 1.8 : t * 0.6));
    float dash = 0.55 + 0.45 * sin((vRingUv.x * 16.0 + spin) * 6.2831);
    float edgeFade = sin(vRingUv.y * 3.14159265);
    float alpha = edgeFade * (0.45 + 0.55 * dash) * ((mode > 0 || mat >= 10) ? 0.95 : 0.62);

    oHdrColor = vec4(col * alpha, alpha * 0.35);
}
