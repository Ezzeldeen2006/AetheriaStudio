#version 460 core

#include "common/types.glsl"

in vec3 vLocalPos;
in vec3 vWorldPos;
in vec3 vWorldNormal;

layout(location = 0) out vec4 oHdrColor;

void main() {
    float t = uViewportFarTime.w;
    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCameraPosNear.xyz - vWorldPos);
    float edgeFade = pow(abs(dot(N, V)), 1.65);

    float hNorm = clamp(vLocalPos.y / 82.0, 0.0, 1.0);
    float vertFade = smoothstep(0.0, 0.06, hNorm) * pow(1.0 - hNorm, 1.45);
    float rings = 0.65 + 0.35 * sin(vLocalPos.y * 0.45 - t * 4.5);
    float pulse = 0.85 + 0.15 * sin(t * 2.8);

    vec3 col = uBaseColorRough.rgb * (2.6 * rings * pulse);
    float alpha = clamp(edgeFade * vertFade * 0.42, 0.0, 0.55);
    oHdrColor = vec4(col * alpha, alpha);
}
