#version 460 core

#include "common/types.glsl"

in vec4 vColorPower;
in vec2 vUv;

out vec4 oHdrColor;

void main() {
    float t = uViewportFarTime.w;
    // vUv.y in [-1, 1] across beam ribbon width; vUv.x in [0, 1] along beam
    float radial = abs(vUv.y);
    float edgeFade = smoothstep(1.0, 0.72, radial);
    float core = exp(-radial * radial * 14.0);
    float halo = exp(-radial * radial * 2.8) * edgeFade;
    float pulse = 0.88 + 0.12 * sin(vUv.x * 26.0 - t * 14.0);

    vec3 col = vColorPower.rgb;
    float p = clamp(vColorPower.a * 0.09, 0.7, 3.8);
    vec3 hdr = col * (halo * 2.8 * p) + mix(col, vec3(1.0), 0.38) * (core * 4.2 * p);
    hdr *= pulse;

    float alpha = clamp((halo * 0.92 + core) * edgeFade, 0.0, 1.0);
    oHdrColor = vec4(hdr, alpha);
}
