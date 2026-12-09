#version 460 core

#include "common/types.glsl"

layout(binding = TEX_G_DEPTH) uniform sampler2D uDepthCopy;

in vec2 vQuadUv;
in vec3 vColor;
in float vLifeFrac;
in float vKind;
in float vSeed;
in float vEyeDepth;

layout(location = 0) out vec4 oHdrColor;

float LinearizeReversedZ(float ndcDepth) {
    float n = uCameraPosNear.w;
    float f = uViewportFarTime.z;
    return (f * n) / max(n + ndcDepth * (f - n), 1e-6);
}

void main() {
    float r2 = dot(vQuadUv, vQuadUv);
    if (r2 >= 1.0) discard;

    // Soft depth fade against opaque scene geometry (eliminates harsh billboard clipping lines!)
    vec2 screenUv = gl_FragCoord.xy / max(uViewportFarTime.xy, vec2(1.0));
    float sceneNdc = texture(uDepthCopy, screenUv).r;
    float softFade = 1.0;
    if (sceneNdc > 1e-6) {
        float sceneEye = LinearizeReversedZ(sceneNdc);
        float dz = sceneEye - vEyeDepth;
        if (dz <= 0.0) discard;
        softFade = clamp(dz / 2.2, 0.0, 1.0);
    }

    float envFade = smoothstep(0.0, 0.12, vLifeFrac) * (1.0 - smoothstep(0.45, 1.0, vLifeFrac));
    float r = sqrt(r2);

    // Premultiplied alpha blending (GL_ONE, GL_ONE_MINUS_SRC_ALPHA):
    //   - Alpha-blended clouds output vec4(rgb * alpha, alpha)
    //   - Additive fiery embers/sparks/flames output vec4(hdrRgb * alpha, 0.0)
    if (vKind < 0.5) {
        // Billowing volumetric-feel Steam / Volcanic Plume cloud puff
        float puffNoise = 0.80 + 0.20 * sin(vQuadUv.x * 5.0 + vSeed * 12.0) * cos(vQuadUv.y * 5.0 - vSeed * 9.0);
        float alpha = pow(max(1.0 - r, 1e-6), 1.65) * puffNoise * envFade * softFade * 0.44;
        vec3 sunDir = normalize(uSunDirIntensity.xyz);
        float sunAbove = smoothstep(-0.08, 0.16, sunDir.y);

        // Directional top-lit sun shading + warm volcanic under-lighting ONLY for volcanic ash/steam (not green Oasis or icy Petrify mist!)
        float topShade = clamp(vQuadUv.y * 0.45 + 0.55, 0.20, 1.0);
        vec3 skyAmb = mix(uSkyHorizon.rgb, uSkyZenith.rgb, 0.45) * 0.35 + vec3(0.03, 0.04, 0.06);
        vec3 sunLit = uSunColor.rgb * uSunDirIntensity.w * sunAbove * 0.28 * topShade;
        float volcanicMask = smoothstep(0.0, 0.15, vColor.r - max(vColor.g, vColor.b) + 0.06) * (1.0 - step(1.1, vColor.g));
        vec3 lavaUnder = vec3(1.15, 0.36, 0.06) * clamp(-vQuadUv.y * 0.6 + 0.4, 0.0, 1.0) * (1.0 - vLifeFrac) * 0.65 * volcanicMask;
        vec3 col = vColor * (skyAmb + sunLit) + lavaUnder;
        oHdrColor = vec4(col * alpha, alpha);
    } else if (vKind < 1.5 || vKind > 3.5) {
        // Glowing HDR Embers (kind=1) or Wildfire Flame (kind=4) -> PURE ADDITIVE!
        float core = exp(-r2 * 4.8);
        float halo = pow(max(1.0 - r, 1e-6), 2.2) * 0.45;
        float intensity = (core + halo) * envFade * softFade;
        oHdrColor = vec4(vColor * intensity, 0.0);
    } else if (vKind > 2.5) {
        // Elemental Breath Vortex Particles (kind=3) -> Premultiplied rich tinted alpha (zero white blowout!)
        float core = exp(-r2 * 3.8);
        float halo = pow(max(1.0 - r, 1e-6), 2.0) * 0.42;
        float a = clamp((core * 0.82 + halo * 0.45) * envFade * softFade * 0.72, 0.0, 0.85);
        oHdrColor = vec4(vColor * a, a * 0.68);
    } else {
        // Breaking Tsunami Whitewater Mist (kind=2) — crisp sunlit sea spray arcing off breaking crests!
        float alpha = pow(max(1.0 - r, 1e-6), 1.85) * envFade * softFade * 0.38;
        float sunAbove = smoothstep(-0.08, 0.16, normalize(uSunDirIntensity.xyz).y);
        vec3 col = vColor * (0.34 + 0.72 * sunAbove * uSunColor.rgb * uSunDirIntensity.w * 0.28);
        oHdrColor = vec4(col * alpha, alpha);
    }
}
