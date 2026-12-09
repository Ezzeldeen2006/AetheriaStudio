#version 460 core

#include "common/types.glsl"

in vec3 vWorldPos;
in vec3 vLocalPos;
in vec3 vWorldNormal;

out vec4 oHdrColor;

void main() {
    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCameraPosNear.xyz - vWorldPos);
    // Reject back-hemisphere overdraw so the swirling plasma core stays crisp and readable
    float ndv = dot(N, V);
    if (ndv <= 0.0) discard;
    float t = uViewportFarTime.w;

    float fresnel = pow(max(1.0 - ndv, 1e-6), 2.4);
    float swirl = sin(vLocalPos.x * 6.0 + t * 4.5) * cos(vLocalPos.z * 6.0 - t * 3.8)
                + sin(vLocalPos.y * 8.0 - t * 5.2) * 0.6;
    float plasma = clamp(0.5 + 0.5 * swirl, 0.0, 1.0);

    vec3 coreCol = uBaseColorRough.rgb;
    vec3 rimCol  = uEmissiveMetal.rgb;
    vec3 hdr = mix(coreCol * (0.65 + plasma * 1.45), rimCol * (1.8 + fresnel * 2.6), fresnel);

    oHdrColor = vec4(hdr, 0.96);
}
