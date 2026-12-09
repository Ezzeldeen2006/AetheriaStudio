#version 460 core

#include "common/types.glsl"
#include "common/agx.glsl"
#include "common/pbr.glsl"

layout(binding = TEX_HDR_COLOR)   uniform sampler2D uHdrColor;
layout(binding = TEX_BLOOM)       uniform sampler2D uBloomTex;
layout(binding = TEX_VOLUMETRIC)  uniform sampler2D uVolumetricTex;
layout(binding = TEX_G_ALBEDO)    uniform sampler2D uGAlbedo;
layout(binding = TEX_G_NORMAL)    uniform sampler2D uGNormal;
layout(binding = TEX_G_DEPTH)     uniform sampler2D uGDepth;
layout(binding = TEX_G_ENTITY_ID) uniform usampler2D uGEntityId;
layout(binding = TEX_CSM_ARRAY)   uniform sampler2DArrayShadow uCsmArray;
layout(binding = TEX_BEDROCK_H)   uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)      uniform sampler2D uSandH;
layout(binding = TEX_OBSIDIAN)    uniform sampler2D uObsidian;
layout(binding = TEX_WATER_H)     uniform sampler2D uWaterH;
layout(binding = TEX_WATER_FLUX)  uniform sampler2D uWaterFlux;
layout(binding = TEX_WATER_VEL)   uniform sampler2D uWaterVel;
layout(binding = TEX_LAVA_HT)     uniform sampler2D uLavaHT;
layout(binding = TEX_VEG_FIRE_WET) uniform sampler2D uVegFireWet;
layout(binding = TEX_GTAO)        uniform sampler2D uGtaoTex;

in vec2 vUv;
layout(location = 0) out vec4 oLdrColor;

vec3 HashEntityColor(uint id) {
    if (id == 0u) return vec3(0.06, 0.07, 0.09);
    uint h = id * 747796405u + 2891336453u;
    h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
    h = (h >> 22u) ^ h;
    return vec3(
        float((h) & 255u) / 255.0,
        float((h >> 8u) & 255u) / 255.0,
        float((h >> 16u) & 255u) / 255.0
    ) * 0.85 + 0.15;
}

float LinearizeReversedZ(float ndcDepth) {
    float n = uPostNearFarBloom.x;
    float f = uPostNearFarBloom.y;
    return (f * n) / max(n + ndcDepth * (f - n), 1e-6);
}

vec3 SampleFinalLit(vec2 uv) {
    vec3 hdr = texture(uHdrColor, uv).rgb;
    if (uFeatureFlags.z > 0.5) {
        hdr += texture(uVolumetricTex, uv).rgb;
    }
    if (uPostNearFarBloom.z > 0.5) {
        vec3 bloom = texture(uBloomTex, uv).rgb;
        hdr += bloom * clamp(uPostNearFarBloom.w * 5.2, 0.0, 0.55);
    }
    hdr *= uPostParams.x;
    if (uPostParams.y > 0.5) {
        return AgxTonemapSrgb(hdr);
    }
    return LinearToSrgb(clamp(hdr, 0.0, 1.0));
}

vec3 SampleCsmDebug(vec2 uv) {
    float d = texture(uGDepth, uv).r;
    if (d <= 1e-6) return vec3(0.05, 0.07, 0.10);

    vec4 clipPos = vec4(uv * 2.0 - 1.0, d, 1.0);
    vec4 wp = uInvViewProj * clipPos;
    vec3 worldPos = wp.xyz / wp.w;
    vec3 N = normalize(texture(uGNormal, uv).rgb);
    float viewDepth = -(uView * vec4(worldPos, 1.0)).z;
    int cIdx = 0;
    float vis = SampleCsmVisibility(
        uCsmArray, worldPos, N, normalize(uSunDirIntensity.xyz), viewDepth,
        uLightSpaceMatrices, uCascadeSplits, uSkyZenith.w, uSkyHorizon.w, cIdx);

    const vec3 tints[4] = vec3[4](
        vec3(0.22, 0.88, 0.38),
        vec3(0.95, 0.82, 0.18),
        vec3(0.96, 0.45, 0.16),
        vec3(0.84, 0.24, 0.86)
    );
    return tints[clamp(cIdx, 0, 3)] * (0.28 + 0.72 * vis);
}

bool ToSquareSimUv(vec2 uv, out vec2 simUv) {
    float aspect = uViewportFarTime.x / max(uViewportFarTime.y, 1.0);
    vec2 centered = uv - vec2(0.5);
    if (aspect >= 1.0) centered.x *= aspect;
    else centered.y /= aspect;
    simUv = centered + vec2(0.5);
    return (simUv.x >= 0.0 && simUv.x <= 1.0 && simUv.y >= 0.0 && simUv.y <= 1.0);
}

vec3 EvaluateSimView(int mode, vec2 uv) {
    vec2 simUv;
    if (!ToSquareSimUv(uv, simUv)) return vec3(0.05, 0.06, 0.08);
    vec2 s = vec2(simUv.x, 1.0 - simUv.y);
    float b = texture(uBedrockH, s).r + texture(uSandH, s).r;
    float w = texture(uWaterH, s).r;

    if (mode == 7) {
        float landShade = clamp((b + 10.0) / 56.0, 0.0, 1.0) * 0.35;
        vec3 landCol = vec3(landShade * 1.1, landShade * 1.0, landShade * 0.9);
        vec3 waterCol = mix(vec3(0.10, 0.92, 0.98), vec3(0.04, 0.16, 0.72), pow(clamp(w / 8.0, 0.0, 1.0), 0.55));
        return mix(landCol, waterCol, smoothstep(0.015, 0.08, w));
    } else if (mode == 8) {
        vec2 vel = texture(uWaterVel, s).rg;
        vec3 dirCol = vec3(clamp(vel.x * 0.25 + 0.5, 0.0, 1.0), clamp(vel.y * 0.25 + 0.5, 0.0, 1.0), clamp(length(vel) * 0.25, 0.0, 1.0));
        return mix(vec3(0.07, 0.08, 0.10), dirCol, smoothstep(0.015, 0.08, w));
    } else if (mode == 9) {
        vec4 f = texture(uWaterFlux, s);
        return clamp(sqrt(max(vec3(f.x + f.y, f.z + f.w, length(f)) * 0.22, vec3(0.0))), 0.0, 1.0);
    } else if (mode == 10) {
        vec3 col = (b < 0.0)
            ? mix(vec3(0.04, 0.12, 0.28), vec3(0.14, 0.38, 0.48), clamp((b + 11.0) / 11.0, 0.0, 1.0))
            : mix(vec3(0.20, 0.48, 0.20), vec3(0.86, 0.38, 0.14), clamp(b / 46.0, 0.0, 1.0));
        float contour = abs(fract(b * 0.25) - 0.5);
        return col * mix(0.62, 1.0, smoothstep(0.02, 0.08, contour));
    } else if (mode == 11) {
        vec2 lt = texture(uLavaHT, s).rg;
        float tNorm = clamp((lt.g - 400.0) / 800.0, 0.0, 1.0);
        vec3 lavaCol = mix(vec3(0.4, 0.02, 0.0), vec3(1.0, 0.92, 0.28), tNorm);
        return mix(vec3(clamp((b + 10.0) / 60.0, 0.0, 1.0) * 0.22), lavaCol, smoothstep(0.01, 0.08, lt.r));
    } else if (mode == 12) {
        vec2 ob = texture(uObsidian, s).rg;
        vec3 col = vec3(clamp((b + 10.0) / 60.0, 0.0, 1.0) * 0.22);
        return mix(col, mix(vec3(0.45, 0.22, 0.85), vec3(1.0, 0.45, 0.12), ob.g), clamp(ob.r, 0.0, 1.0));
    } else if (mode == 13) {
        vec4 vfw = texture(uVegFireWet, s);
        return clamp(vec3(vfw.g * 1.4, vfw.r * 0.9, vfw.b * 0.95) * (1.0 - vfw.a * 0.6), 0.0, 1.0);
    }
    return vec3(0.0);
}

vec3 EvaluateView(int mode, vec2 uv) {
    if (mode == 0) return SampleFinalLit(uv);
    if (mode == 1) return LinearToSrgb(texture(uGAlbedo, uv).rgb);
    if (mode == 2) {
        float d = texture(uGDepth, uv).r;
        if (d <= 1e-6) return vec3(0.05, 0.06, 0.08);
        return normalize(texture(uGNormal, uv).rgb) * 0.5 + 0.5;
    }
    if (mode == 3) {
        float d = texture(uGDepth, uv).r;
        if (d <= 1e-6) return vec3(0.0);
        float lin = LinearizeReversedZ(d);
        return vec3(1.0 - clamp(log(1.0 + lin) / log(1.0 + uPostNearFarBloom.y), 0.0, 1.0));
    }
    if (mode == 4) return HashEntityColor(texture(uGEntityId, uv).r);
    if (mode == 5) return SampleCsmDebug(uv);
    if (mode >= 7 && mode <= 13) return EvaluateSimView(mode, uv);
    if (mode == 14) return vec3(texture(uGtaoTex, uv).r);
    return SampleFinalLit(uv);
}

void main() {
    int mode = int(uPostParams.z + 0.5);
    vec3 outCol;
    if (mode == 6) {
        vec2 q = fract(vUv * 2.0);
        bool right = (vUv.x >= 0.5);
        bool top   = (vUv.y >= 0.5);
        if (!right && top)       outCol = EvaluateView(0, q);  // Final Lit
        else if (right && top)   outCol = EvaluateView(7, q);  // Water Depth
        else if (!right && !top) outCol = EvaluateView(14, q); // GTAO AO
        else                     outCol = EvaluateView(2, q);  // World Normals

        vec2 edge = abs(vUv - vec2(0.5));
        if (edge.x < 0.0015 || edge.y < 0.0022) outCol = vec3(0.15, 0.85, 0.95);
    } else {
        // Optional subtle RGB chromatic glitch during Visor Awakening / A.E.G.I.S. interference
        float glitch = clamp(uPostCinematicFx.y, 0.0, 1.0);
        if (mode == 0 && glitch > 0.005) {
            float t = uViewportFarTime.w;
            float scan = sin(vUv.y * 420.0 + t * 24.0) * 0.5 + 0.5;
            float shift = glitch * 0.012 * (0.6 + 0.4 * sin(vUv.y * 28.0 + t * 18.0));
            float r = EvaluateView(0, clamp(vUv + vec2(shift, 0.0), vec2(0.0), vec2(1.0))).r;
            float g = EvaluateView(0, vUv).g;
            float b = EvaluateView(0, clamp(vUv - vec2(shift, 0.0), vec2(0.0), vec2(1.0))).b;
            outCol = vec3(r, g, b) * (1.0 - glitch * 0.14 * scan);
        } else {
            outCol = EvaluateView(mode, vUv);
        }
    }

    // Visor / Optical Eyelid Awakening Shutter (visorOpen: 0.0 = shut -> 1.0 = full open, zero corner pop!)
    float visorOpen = clamp(uPostCinematicFx.x, 0.0, 1.0);
    if (visorOpen < 0.995) {
        vec2 c = vUv - vec2(0.5);
        float curveY = abs(c.y) + c.x * c.x * 0.42;
        float halfAperture = mix(0.004, 0.78, smoothstep(0.0, 1.0, visorOpen));
        float soft = mix(0.015, 0.095, visorOpen);
        float mask = 1.0 - smoothstep(halfAperture - soft, halfAperture + soft, curveY);
        float rim  = smoothstep(halfAperture - soft * 1.4, halfAperture, curveY)
                   * (1.0 - smoothstep(halfAperture, halfAperture + soft * 1.1, curveY));
        vec3 visorGlow = vec3(0.24, 0.88, 0.72) * rim * (1.0 - visorOpen) * 0.85;
        float scanLine = 0.94 + 0.06 * sin(vUv.y * 540.0);
        outCol = outCol * mask * mix(scanLine, 1.0, visorOpen) + visorGlow;
    }

    oLdrColor = vec4(clamp(outCol, 0.0, 1.0), 1.0);
}
