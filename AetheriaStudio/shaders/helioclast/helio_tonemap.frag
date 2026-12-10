#version 460 core

#include "common/types.glsl"
#include "common/agx.glsl"

layout(binding = TEX_HDR_COLOR) uniform sampler2D uHdrColor;
layout(binding = TEX_BLOOM)     uniform sampler2D uBloomTex;

in vec2 vUv;
layout(location = 0) out vec4 oLdrColor;

void main() {
    float glitch = clamp(uPostCinematicFx.y, 0.0, 1.0);
    vec3 hdr;
    if (glitch > 0.005) {
        float shift = glitch * 0.010;
        hdr.r = texture(uHdrColor, clamp(vUv + vec2(shift, 0.0), vec2(0.0), vec2(1.0))).r;
        hdr.g = texture(uHdrColor, vUv).g;
        hdr.b = texture(uHdrColor, clamp(vUv - vec2(shift, 0.0), vec2(0.0), vec2(1.0))).b;
    } else {
        hdr = texture(uHdrColor, vUv).rgb;
    }
    if (uPostNearFarBloom.z > 0.5) {
        vec3 bloom = texture(uBloomTex, vUv).rgb;
        hdr += bloom * uPostNearFarBloom.w;
    }

    // Sanitize NaN/Inf from any HDR pass so bloom/tonemap never produces black/white pixels
    if (any(isnan(hdr)) || any(isinf(hdr))) {
        hdr = vec3(0.0);
    }
    hdr = max(hdr, vec3(0.0));

    // Subtle electric flash kick on Boss / Storm surge
    float flash = clamp(uPostCinematicFx.z, 0.0, 1.0);
    hdr += vec3(0.14, 0.20, 0.34) * flash * 0.45;

    hdr *= uPostParams.x;
    vec3 ldr = (uPostParams.y > 0.5)
        ? AgxTonemapSrgb(hdr)
        : pow(clamp(hdr / (1.0 + hdr), 0.0, 1.0), vec3(1.0 / 2.2));

    float visorOpen = clamp(uPostCinematicFx.x, 0.0, 1.0);
    if (visorOpen < 0.995) {
        vec2 c = vUv - vec2(0.5);
        float curveY = abs(c.y) + c.x * c.x * 0.42;
        float halfAperture = mix(0.004, 0.78, smoothstep(0.0, 1.0, visorOpen));
        float soft = mix(0.015, 0.095, visorOpen);
        float mask = 1.0 - smoothstep(halfAperture - soft, halfAperture + soft, curveY);
        float rim  = smoothstep(halfAperture - soft * 1.4, halfAperture, curveY)
                   * (1.0 - smoothstep(halfAperture, halfAperture + soft * 1.1, curveY));
        ldr = ldr * mask + vec3(0.28, 0.84, 1.0) * rim * (1.0 - visorOpen) * 0.85;
    }
    oLdrColor = vec4(clamp(ldr, 0.0, 1.0), 1.0);
}
