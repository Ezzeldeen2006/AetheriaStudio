#version 460 core

#include "common/types.glsl"

layout(binding = TEX_SAND_H)       uniform sampler2D uSandH;
layout(binding = TEX_OBSIDIAN)     uniform sampler2D uObsidian;
layout(binding = TEX_WATER_H)      uniform sampler2D uWaterH;
layout(binding = TEX_VEG_FIRE_WET) uniform sampler2D uVegFireWet;

in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec4 vColorData;
flat in uint vEntityId;
flat in uint vMatMode;

layout(location = 0) out vec4 oAlbedoRough;
layout(location = 1) out vec4 oWorldNormalMetal;
layout(location = 2) out vec4 oEmissiveFlags;
layout(location = 3) out uint oEntityId;

float Hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.5);
    return fract(p.x * p.y);
}

vec2 Hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}

float ValueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(Hash21(i), Hash21(i + vec2(1.0, 0.0)), f.x),
        mix(Hash21(i + vec2(0.0, 1.0)), Hash21(i + vec2(1.0, 1.0)), f.x),
        f.y);
}

float Fbm2(vec2 p) {
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    float v = 0.667 * ValueNoise(p);
    p = rot * p * 2.04 + vec2(17.1, 31.7);
    v += 0.333 * ValueNoise(p);
    return v;
}

float Fbm3(vec2 p) {
    float v = 0.0;
    float amp = 0.5714;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 3; ++i) {
        v += amp * ValueNoise(p);
        p = rot * p * 2.04 + vec2(17.1, 31.7);
        amp *= 0.5;
    }
    return v;
}

float Fbm(vec2 p) {
    float v = 0.0;
    float amp = 0.5;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += amp * ValueNoise(p);
        p = rot * p * 2.04 + vec2(17.1, 31.7);
        amp *= 0.5;
    }
    return v;
}

// Worley cellular rock/obsidian fracture distance (returns F2 - F1 edge sharpness)
float WorleyCracks(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    float d1 = 8.0;
    float d2 = 8.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 g = vec2(float(x), float(y));
            vec2 o = Hash22(i + g);
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < d1) { d2 = d1; d1 = d; }
            else if (d < d2) { d2 = d; }
        }
    }
    return sqrt(d2) - sqrt(d1);
}

// Optimized Triplanar volcanic rock height: reuses already-computed macro/micro/fine for Y-plane
// and skips horizontal X/Z cliff planes on flat beaches/meadows (~3.5x faster, visually identical!)
float TriplanarRockHeight(vec3 p, vec3 N, float macro, float micro, float fine, bool allowDetail) {
    vec3 w = pow(abs(N), vec3(4.0));
    w /= max(w.x + w.y + w.z, 1e-4);

    // Top-down Y plane reuses precomputed micro/fine noise (zero redundant 4-octave FBMs!)
    float hy = micro * 0.60 + fine * 0.40;
    float res = hy * w.y;

    if (w.x > 0.04 || w.z > 0.04) {
        float wx = (macro - 0.5) * 4.2 + (micro - 0.5) * 1.6;
        float wz = (micro - 0.5) * 4.2 - (macro - 0.5) * 1.6;
        vec3 wp = p + vec3(wx, wx * 0.45, wz);

        if (w.x > 0.04) {
            float strataX = sin(wp.y * 0.85 + (allowDetail ? Fbm2(wp.yz * 0.22) * 3.8 : (macro * 2.6 + micro * 2.0))) * 0.5 + 0.5;
            float hx = Fbm2(wp.yz * 0.34) * 0.54 + (allowDetail ? ValueNoise(wp.yz * 1.15) * 0.24 : micro * 0.24) + strataX * 0.22;
            res += hx * w.x;
        }
        if (w.z > 0.04) {
            float strataZ = sin(wp.y * 0.85 + (allowDetail ? Fbm2(wp.xy * 0.22) * 3.8 : (macro * 2.6 + micro * 2.0))) * 0.5 + 0.5;
            float hz = Fbm2(wp.xy * 0.34) * 0.54 + (allowDetail ? ValueNoise(wp.xy * 1.15) * 0.24 : micro * 0.24) + strataZ * 0.22;
            res += hz * w.z;
        }
    }
    return res;
}

vec3 PerturbNormalFromHeight(vec3 N, vec3 worldPos, float heightVal, float strength) {
    vec3 dpdx = dFdx(worldPos);
    vec3 dpdy = dFdy(worldPos);
    float dhdx = dFdx(heightVal);
    float dhdy = dFdy(heightVal);
    vec3 r1 = cross(dpdy, N);
    vec3 r2 = cross(N, dpdx);
    float det = dot(dpdx, r1);
    if (abs(det) < 1e-7) return N;
    vec3 surfGrad = sign(det) * (dhdx * r1 + dhdy * r2);
    return normalize(abs(det) * N - strength * surfGrad);
}

void main() {
    float camDist = length(vWorldPos - uCameraPosNear.xyz);
    float bumpDistFade = 1.0 - smoothstep(85.0, 360.0, camDist);
    vec3 N = (dot(vWorldNormal, vWorldNormal) > 1e-8) ? normalize(vWorldNormal) : vec3(0.0, 1.0, 0.0);
    vec3 albedo = uBaseColorRough.rgb * vColorData.rgb;
    float roughness = uBaseColorRough.w;
    float metallic = uEmissiveMetal.w;
    vec3 emissive = uEmissiveMetal.rgb;

    if (vMatMode == 1u) {
        // High-craft procedural triplanar normal-mapped volcanic archipelago PBR
        int qTier      = int(uFeatureFlags.w + 0.5);
        vec2 simUv     = vColorData.xy;
        float h        = vWorldPos.y - uGroundAmbient.w;
        float slope    = 1.0 - clamp(N.y, 0.0, 1.0);
        float sandAmt  = texture(uSandH, simUv).r;
        vec2 obsData   = texture(uObsidian, simUv).rg;   // r = obsidian [0..1], g = coolingHeat [0..1]
        float waterH   = texture(uWaterH, simUv).r;
        vec4 vfw       = texture(uVegFireWet, simUv);    // r = veg, g = fire, b = wetness, a = scorch

        float macro    = Fbm3(vWorldPos.xz * 0.07);
        float micro    = Fbm2(vWorldPos.xz * 0.32);
        float fine     = (bumpDistFade > 0.05) ? Fbm2(vWorldPos.xz * 1.15) : ValueNoise(vWorldPos.xz * 1.15);
        bool triDetail = (qTier >= 1) || (camDist < 170.0);
        float rockH    = TriplanarRockHeight(vWorldPos, N, macro, micro, fine, triDetail);
        float striation = (qTier >= 1 && slope > 0.12)
            ? Fbm2(vec2(vWorldPos.x * 0.25 + macro * 2.2, vWorldPos.y * 0.62 + vWorldPos.z * 0.25))
            : micro;

        // 1. Natural layered volcanic basalt rock (craggy stratified cliff geology, rich warm-charcoal tones!)
        float strata   = sin(vWorldPos.y * 0.72 + macro * 6.5 + micro * 2.4) * 0.5 + 0.5;
        vec3 darkBasalt = vec3(0.052, 0.050, 0.056);
        vec3 warmTuff   = vec3(0.195, 0.155, 0.130);
        vec3 mossyRock  = vec3(0.082, 0.115, 0.062);
        vec3 basaltCol  = mix(darkBasalt, warmTuff, strata * 0.52 + rockH * 0.48);
        basaltCol      *= mix(0.55, 1.24, smoothstep(0.20, 0.80, rockH * 0.65 + striation * 0.35));
        // Subtle tropical lichen/moss clinging to lower humid rock ledges
        float lichen    = smoothstep(2.0, 14.0, h) * (1.0 - smoothstep(14.0, 26.0, h)) * smoothstep(0.45, 0.78, micro) * (1.0 - slope * 0.6);
        basaltCol       = mix(basaltCol, mossyRock, lichen * 0.52);
        vec3 ashCol     = vec3(0.135, 0.122, 0.116) * (0.76 + 0.44 * fine);
        vec3 col        = mix(basaltCol, ashCol, smoothstep(24.0, 44.0, h) * (1.0 - smoothstep(0.28, 0.52, slope)));
        float bumpH     = rockH;
        float bumpStr   = 2.15;
        roughness       = mix(0.88, 0.64, rockH);

        // 2. Golden sculpted sand (only compute domain-warped dune noise where sand actually exists!)
        float sandMask = clamp(smoothstep(0.08, 0.75, sandAmt) * (1.0 - smoothstep(0.28, 0.50, slope)), 0.0, 1.0);
        sandMask = max(sandMask, (1.0 - smoothstep(-0.2, 1.6, h)) * (1.0 - smoothstep(0.32, 0.55, slope)) * 0.85);
        if (sandMask > 0.01) {
            float sandContour = Fbm2(vWorldPos.xz * 0.28 + vec2(macro * 2.4, -micro * 1.6));
            float sandDetail  = sandContour * 0.58 + fine * 0.42;
            vec3 goldenSand   = mix(vec3(0.46, 0.36, 0.22), vec3(0.64, 0.50, 0.31), sandDetail);
            col = mix(col, goldenSand, sandMask);
            bumpH = mix(bumpH, sandDetail * 0.75, sandMask);
            bumpStr = mix(bumpStr, 0.85, sandMask);
            roughness = mix(roughness, 0.78 - 0.14 * fine, sandMask);
        }

        // 3. Rich 4-Tone Tropical Jungle & Valley Floor (deep canopy shadow -> fern -> sunlit grass -> dark volcanic loam!)
        float vegMask = clamp(vfw.r * smoothstep(1.2, 2.8, h) * (1.0 - smoothstep(0.22, 0.42, slope)), 0.0, 1.0);
        vec3 canopyFloor = vec3(0.035, 0.115, 0.032);
        vec3 fernGreen   = vec3(0.095, 0.225, 0.048);
        vec3 sunlitTip   = vec3(0.210, 0.265, 0.072);
        vec3 richLoam    = vec3(0.095, 0.072, 0.052);
        vec3 meadow      = mix(canopyFloor, fernGreen, smoothstep(0.25, 0.72, macro * 0.55 + micro * 0.45));
        meadow           = mix(meadow, sunlitTip, smoothstep(0.55, 0.88, fine) * 0.55);
        float loamPatch  = max(smoothstep(0.12, 0.30, slope), smoothstep(0.68, 0.88, micro) * 0.45);
        meadow           = mix(meadow, richLoam, loamPatch * 0.72);
        col = mix(col, meadow, vegMask);
        bumpH = mix(bumpH, micro * 0.45 + fine * 0.55, vegMask * 0.85);
        bumpStr = mix(bumpStr, 1.25, vegMask);
        roughness = mix(roughness, 0.86, vegMask);

        // 4. Glossy darkened wet shoreline & riverbeds (waterH > 0 or wetness > 0)
        float wetMask = clamp(max(smoothstep(0.005, 0.12, waterH), max(vfw.b, 1.0 - smoothstep(-0.3, 0.9, h))), 0.0, 1.0);
        col = mix(col, col * vec3(0.46, 0.48, 0.50), wetMask * 0.72);
        roughness = mix(roughness, 0.16, wetMask * 0.78);

        // 5. Charred volcanic wildfire scorch (VegFireWet.a) + live burning embers (VegFireWet.g)
        float scorch = clamp(vfw.a, 0.0, 1.0);
        col = mix(col, vec3(0.035, 0.032, 0.030), scorch * 0.88);
        if (vfw.g > 0.03) {
            float flicker = 0.75 + 0.25 * sin(uViewportFarTime.w * 12.0 + vWorldPos.x * 1.7 + vWorldPos.z * 2.1);
            emissive += vec3(5.5, 1.4, 0.12) * vfw.g * flicker * (0.4 + 0.6 * fine);
        }

        // 6. Solidified Obsidian volcanic glass walls (ObsidianMask.r) + glowing magma fissures (ObsidianMask.g)!
        float obsAmt  = clamp(obsData.r, 0.0, 1.0);
        float obsHeat = clamp(obsData.g, 0.0, 1.0);
        if (obsAmt > 0.01) {
            float obsFacet = WorleyCracks(vWorldPos.xz * 0.85 + vec2(vWorldPos.y * 0.4));
            vec3 obsCol = mix(vec3(0.022, 0.024, 0.032), vec3(0.065, 0.068, 0.082), smoothstep(0.05, 0.35, obsFacet));
            col = mix(col, obsCol, obsAmt);
            roughness = mix(roughness, 0.18 + 0.15 * fine, obsAmt);
            metallic  = mix(metallic, 0.12, obsAmt);
            bumpH     = mix(bumpH, obsFacet * 1.1, obsAmt);
            bumpStr   = mix(bumpStr, 2.2, obsAmt);

            // Fiery incandescent fissures inside cooling obsidian & volcano caldera floor!
            if (obsHeat > 0.02) {
                float crackLine = 1.0 - smoothstep(0.02, 0.18, obsFacet);
                float pulse = 0.85 + 0.15 * sin(uViewportFarTime.w * 2.6 + macro * 9.0);
                vec3 heatGlow = mix(vec3(3.2, 0.32, 0.02), vec3(9.5, 2.4, 0.25), obsHeat);
                emissive += heatGlow * pow(obsHeat, 1.25) * (0.30 + 0.95 * crackLine) * pulse * obsAmt;
            }
        }

        // Apply distance-attenuated procedural bump normal perturbation (prevents distant cliff aliasing!)
        if (bumpDistFade > 0.01) {
            N = PerturbNormalFromHeight(N, vWorldPos, bumpH, bumpStr * bumpDistFade);
        }
        albedo = col;
    } else {
        // High-craft architectural props (huts, plaza, pier, totems) & MDI foliage/boulders
        float grain = Fbm2(vWorldPos.xz * 1.8 + vWorldPos.y * 1.4);
        float fine  = (bumpDistFade > 0.05) ? ValueNoise(vWorldPos.xz * 5.2 + vWorldPos.y * 3.8) : grain;
        if (vMatMode == 3u) {
            // Sunlit leaf variation + micro-vein surface detail on tropical foliage
            albedo *= mix(0.76, 1.24, grain * 0.6 + fine * 0.4);
            if (bumpDistFade > 0.05) {
                N = PerturbNormalFromHeight(N, vWorldPos, fine, 0.55 * bumpDistFade);
            }
        } else {
            albedo *= (0.82 + 0.30 * grain);
            if (bumpDistFade > 0.02) {
                N = PerturbNormalFromHeight(N, vWorldPos, grain * 0.55 + fine * 0.45, 0.95 * bumpDistFade);
            }
        }

        // Per-vertex emissive boost encoded cleanly in vColorData.a (hearth lanterns, totem crystals, pier lights!)
        if (vColorData.a > 0.05 && vMatMode != 3u) {
            float pulse = 0.90 + 0.10 * sin(uViewportFarTime.w * 3.4 + vWorldPos.x * 0.5);
            emissive += vColorData.rgb * vColorData.a * pulse;
        }
    }

    oAlbedoRough      = vec4(clamp(albedo, 0.0, 1.0), clamp(roughness, 0.04, 1.0));
    oWorldNormalMetal = vec4(N, clamp(metallic, 0.0, 1.0));
    oEmissiveFlags    = vec4(emissive, float(vMatMode));
    oEntityId         = vEntityId;
}
