#version 460 core

#include "common/types.glsl"
#include "common/pbr.glsl"

layout(binding = TEX_BEDROCK_H)      uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)         uniform sampler2D uSandH;
layout(binding = TEX_WATER_H)        uniform sampler2D uWaterH;
layout(binding = TEX_WATER_VEL)      uniform sampler2D uWaterVel;
layout(binding = TEX_CSM_ARRAY)      uniform sampler2DArrayShadow uCsmArray;
layout(binding = TEX_SCENE_COPY)     uniform sampler2D uSceneCopy;
layout(binding = TEX_G_DEPTH)        uniform sampler2D uGDepth;
layout(binding = TEX_PREFILTER_CUBE) uniform samplerCube uPrefilterCube;

in vec3 vWorldPos;
in vec2 vSimUv;
in float vIsSkirt;
in float vWaveElev;
in float vCrestFactor;
in float vFrontMask;

layout(location = 0) out vec4 oHdrColor;

vec2 Hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}

float Hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.5);
    return fract(p.x * p.y);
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

// Animated Voronoi refractive caustics pattern projected onto shallow sandy seabed
float VoronoiCaustic(vec2 p, float t) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    float d1 = 8.0;
    float d2 = 8.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 g = vec2(float(x), float(y));
            vec2 o = Hash22(i + g);
            o = 0.5 + 0.42 * sin(t * 1.45 + 6.2831 * o);
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < d1) { d2 = d1; d1 = d; }
            else if (d < d2) { d2 = d; }
        }
    }
    float edge = sqrt(max(d2, 0.0)) - sqrt(max(d1, 0.0));
    return pow(max(1.0 - clamp(edge * 2.2, 0.0, 1.0), 1e-6), 3.0);
}

// Dual-phase flow-map multi-directional ocean/river ripple height with distance octave AA
float WaveHeightField(vec2 p, float t, float detailAtten) {
    float w = 0.0;
    w += sin(dot(p, vec2(0.45, 0.32)) + t * 1.65) * 0.28;
    w += sin(dot(p, vec2(-0.38, 0.52)) + t * 2.05) * 0.22;
    w += ValueNoise(p * 0.36 + vec2(t * 0.55, t * 0.38)) * 0.30 * mix(0.45, 1.0, detailAtten);
    w += ValueNoise(p * 0.92 - vec2(t * 0.42, -t * 0.68)) * 0.20 * detailAtten;
    return w;
}

vec3 SampleFlowWaveNormal(vec2 worldXZ, vec2 vel, float t, float detailAtten) {
    float phase0 = fract(t * 0.22);
    float phase1 = fract(t * 0.22 + 0.5);
    float blend  = abs(2.0 * phase0 - 1.0);
    vec2 p0 = worldXZ - vel * phase0 * 2.4;
    vec2 p1 = worldXZ - vel * phase1 * 2.4;

    const float e = 0.38;
    float h0  = mix(WaveHeightField(p0, t, detailAtten), WaveHeightField(p1, t, detailAtten), blend);
    float hx  = mix(WaveHeightField(p0 + vec2(e, 0.0), t, detailAtten), WaveHeightField(p1 + vec2(e, 0.0), t, detailAtten), blend);
    float hz  = mix(WaveHeightField(p0 + vec2(0.0, e), t, detailAtten), WaveHeightField(p1 + vec2(0.0, e), t, detailAtten), blend);
    float strength = mix(0.24, 0.50, detailAtten);
    return normalize(vec3((h0 - hx) * strength, 1.0, (h0 - hz) * strength));
}

float SampleGround(vec2 uv) {
    return texture(uBedrockH, uv).r + texture(uSandH, uv).r;
}

float SampleFastWaterSurface(vec2 uv) {
    return texture(uBedrockH, uv).r + texture(uSandH, uv).r + texture(uWaterH, uv).r;
}

// Sub-texel bilinear wet-only water surface height (eliminates 1m x 1m blocky shoreline normal tiles!)
float SampleSmoothWetHeight(vec2 uv, int res, float fallbackH) {
    vec2 fpos = clamp(uv, vec2(0.0), vec2(1.0)) * float(res - 1);
    ivec2 p0  = ivec2(floor(fpos));
    vec2  fr  = clamp(fpos - vec2(p0), vec2(0.0), vec2(1.0));
    ivec2 p1  = min(p0 + ivec2(1), ivec2(res - 1));

    ivec2 coords[4] = ivec2[4](p0, ivec2(p1.x, p0.y), ivec2(p0.x, p1.y), p1);
    float bWts[4]   = float[4](
        (1.0 - fr.x) * (1.0 - fr.y),
        fr.x * (1.0 - fr.y),
        (1.0 - fr.x) * fr.y,
        fr.x * fr.y
    );

    float sumH = 0.0;
    float sumW = 0.0;
    for (int i = 0; i < 4; ++i) {
        float wi = texelFetch(uWaterH, coords[i], 0).r;
        if (wi > 0.015) {
            float hi = texelFetch(uBedrockH, coords[i], 0).r + texelFetch(uSandH, coords[i], 0).r + wi;
            float depthTrust = smoothstep(0.015, 0.35, wi);
            float wt = (bWts[i] + 0.015) * (0.04 + 0.96 * depthTrust);
            sumH += hi * wt;
            sumW += wt;
        }
    }
    return (sumW > 1e-4) ? (sumH / sumW) : fallbackH;
}

float LinearizeReversedZ(float z) {
    float n = uCameraPosNear.w;
    float f = max(uViewportFarTime.z, n + 1.0);
    return (f * n) / max(n + z * (f - n), 1e-5);
}

void main() {
    float waterH = 16.0;
    vec2 vel = vec2(0.0);
    vec3 geomN = vec3(0.0, 1.0, 0.0);
    float edgeDist = 0.0;

    int qTier     = int(uFeatureFlags.w + 0.5);
    float jellify = clamp(uFluidTsunamiWave.y, 0.0, 1.0);
    float tAnim   = uFluidBreachB.z; // Monotonic integrated water time (ZERO hyper-speed flicker on thaw!)
    float dist    = length(vWorldPos - uCameraPosNear.xyz);
    float detailAtten = 1.0 - smoothstep(140.0, 1400.0, dist);

    if (vIsSkirt < 0.5) {
        int res = max(int(uFluidGrid.x + 0.5), 2);
        waterH = texture(uWaterH, vSimUv).r;
        if (waterH < 0.015) discard;

        edgeDist = max(abs(vSimUv.x - 0.5), abs(vSimUv.y - 0.5)) * 2.0;
        vel = texture(uWaterVel, vSimUv).rg * (1.0 - smoothstep(0.84, 0.98, edgeDist));

        // Use wet-only 4-corner filter near shallow shorelines (<1.35m) to eliminate blocky shoreline normal tiles;
        // use hardware bilinear sampling in deep/far water (4x fewer texture fetches, identical smooth surface!)
        float cell = max(uFluidGrid.z, 0.5);
        float duv  = 1.0 / float(res);
        float hL, hR, hD, hU;
        if (waterH < 1.35 && dist < 340.0) {
            float hC = SampleSmoothWetHeight(vSimUv, res, vWorldPos.y);
            hL = SampleSmoothWetHeight(vSimUv - vec2(duv, 0.0), res, hC);
            hR = SampleSmoothWetHeight(vSimUv + vec2(duv, 0.0), res, hC);
            hD = SampleSmoothWetHeight(vSimUv - vec2(0.0, duv), res, hC);
            hU = SampleSmoothWetHeight(vSimUv + vec2(0.0, duv), res, hC);
        } else {
            hL = SampleFastWaterSurface(vSimUv - vec2(duv, 0.0));
            hR = SampleFastWaterSurface(vSimUv + vec2(duv, 0.0));
            hD = SampleFastWaterSurface(vSimUv - vec2(0.0, duv));
            hU = SampleFastWaterSurface(vSimUv + vec2(0.0, duv));
        }
        float dHdx = (hR - hL) / (2.0 * cell);
        float dHdz = (hU - hD) / (2.0 * cell);
        geomN = SafeNormalize(vec3(-dHdx, 1.0, -dHdz), vec3(0.0, 1.0, 0.0));
        geomN = SafeNormalize(mix(geomN, vec3(0.0, 1.0, 0.0), smoothstep(0.86, 0.98, edgeDist)), vec3(0.0, 1.0, 0.0));
    }

    // Reoriented tangent-space normal blend with sloped wave-face UVs (ZERO vertical wallpaper striping on steep walls!)
    float geomSteep = 1.0 - clamp(geomN.y, 0.0, 1.0);
    vec2 slopedPos = mix(vWorldPos.xz, vWorldPos.xz + vec2(vWorldPos.y * 0.62, -vWorldPos.y * 0.48), smoothstep(0.12, 0.55, geomSteep));
    vec3 rippleN = SampleFlowWaveNormal(slopedPos, vel, tAnim, detailAtten);
    vec3 T = SafeNormalize(cross(vec3(0.0, 0.0, 1.0), geomN), vec3(1.0, 0.0, 0.0));
    vec3 B = cross(geomN, T);
    float steepDamp = smoothstep(0.18, 0.72, geomN.y);
    float rippleScale = mix(0.44, 0.20, clamp(vCrestFactor * 0.6, 0.0, 0.6)) * steepDamp * (1.0 - jellify * 0.55);
    vec3 N = SafeNormalize(geomN + (T * rippleN.x + B * rippleN.z) * rippleScale, geomN);

    vec3 V = SafeNormalize(uCameraPosNear.xyz - vWorldPos, vec3(0.0, 1.0, 0.0));
    vec3 L = SafeNormalize(uSunDirIntensity.xyz, vec3(0.0, 1.0, 0.0));
    // Gently fold grazing steep wave normals toward view vector to prevent pitch-black wave backs
    float rawNdotV = dot(N, V);
    if (rawNdotV < 0.05) {
        N = SafeNormalize(N + V * (0.05 - rawNdotV), N);
    }
    vec3 H = SafeNormalize(V + L, N);

    float shadow = 1.0;
    if (uSunColor.w > 0.5 && (vIsSkirt < 0.5 || dist < 680.0)) {
        float viewDepth = -(uView * vec4(vWorldPos, 1.0)).z;
        int cIdx = 0;
        shadow = SampleCsmVisibility(
            uCsmArray, vWorldPos, N, L, viewDepth,
            uLightSpaceMatrices, uCascadeSplits, uSkyZenith.w, uSkyHorizon.w, cIdx);
    }

    // 1. Real Screen-Space Refraction (view-space normal offset + sky-bleed rejection + optical depth!)
    vec2 screenUv = gl_FragCoord.xy / max(uViewportFarTime.xy, vec2(1.0));
    float sunAbove = smoothstep(-0.08, 0.15, L.y);
    vec3 sunRad    = uSunColor.rgb * uSunDirIntensity.w * sunAbove;
    vec3 deepScatter = vec3(0.008, 0.054, 0.118) * (0.28 + 0.72 * sunAbove);
    float speed = length(vel);

    vec3 underwaterCol = deepScatter;
    float opticalDepth = waterH;
    if (vIsSkirt < 0.5) {
        vec3 viewN = mat3(uView) * N;
        float refractStrength = clamp(waterH * 0.007, 0.0, 0.020);
        vec2 refrUv = clamp(screenUv + viewN.xy * refractStrength, vec2(0.002), vec2(0.998));

        float refrSceneDepth = texture(uGDepth, refrUv).r;
        // Reversed-Z: closer objects have LARGER z; sky has z == 0.0
        if (refrSceneDepth > gl_FragCoord.z) {
            refrUv = screenUv;
            refrSceneDepth = texture(uGDepth, refrUv).r;
        }

        if (refrSceneDepth <= 1e-5) {
            // Behind a tall tsunami crest above the horizon: NEVER bleed bright sky through water!
            underwaterCol = deepScatter;
            opticalDepth = max(waterH, 12.0);
        } else {
            underwaterCol = texture(uSceneCopy, refrUv).rgb;
            float sceneEye = LinearizeReversedZ(refrSceneDepth);
            float fragEye  = LinearizeReversedZ(gl_FragCoord.z);
            opticalDepth   = max(waterH, max(sceneEye - fragEye, 0.0));
        }

        // Animated underwater refractive caustics on calm sunlit shallow beaches & coral bays
        if (waterH < 5.2 && refrSceneDepth > 1e-5 && dist < 240.0) {
            float c1 = VoronoiCaustic(vWorldPos.xz * 0.24 + vec2(tAnim * 0.12, -tAnim * 0.08), tAnim);
            float c2 = (qTier >= 2 && dist < 130.0)
                ? VoronoiCaustic(vWorldPos.xz * 0.39 - vec2(tAnim * 0.09, tAnim * 0.14), tAnim * 1.2)
                : c1 * 0.72;
            float calmMask = 1.0 - smoothstep(2.5, 8.0, speed);
            float causticMask = smoothstep(0.05, 0.45, waterH) * (1.0 - smoothstep(2.0, 5.2, waterH)) * calmMask
                              * (1.0 - smoothstep(160.0, 240.0, dist));
            underwaterCol += (c1 * 0.65 + c2 * 0.45) * sunRad * shadow * causticMask * vec3(0.32, 0.50, 0.48) * 0.55;
        }

        float deepFade = max(smoothstep(5.5, 11.5, opticalDepth), smoothstep(0.78, 0.96, edgeDist));
        underwaterCol = mix(underwaterCol, deepScatter, deepFade);
        opticalDepth  = mix(opticalDepth, 16.0, smoothstep(0.82, 0.96, edgeDist));
    }

    // 2. Two-way Beer-Lambert Optical Absorption + Dual-Term Emerald-Turquoise Tsunami SSS
    vec3 transmittance = exp(-vec3(0.52, 0.20, 0.14) * min(opticalDepth, 32.0));

    float NdotV = max(dot(N, V), 0.001);
    float NdotL = max(dot(N, L), 0.0);
    float crestThin = clamp(max(smoothstep(2.0, 10.5, vWaveElev), vCrestFactor), 0.0, 1.0);
    float backLit = pow(max(clamp(dot(V, -L + N * 0.38), 0.0, 1.0), 1e-6), 3.0);
    // Realistic deep Pacific emerald-teal subsurface scatter (never neon-cyan wall paint!)
    float wrapScatter = pow(max(1.0 - NdotV, 1e-6), 1.65) * (0.35 + 0.65 * max(dot(N, L) * 0.5 + 0.5, 0.0));
    float sssIntensity = (backLit * 0.62 + wrapScatter * (0.20 + 0.24 * vFrontMask)) * crestThin;
    vec3 waveSssCol = vec3(0.008, 0.088, 0.118) * (sunRad * 0.45 + vec3(0.02, 0.06, 0.09));
    vec3 refractedBody = underwaterCol * transmittance + deepScatter * (1.0 - transmittance)
                       + waveSssCol * sssIntensity * (0.35 + 0.65 * shadow);

    // 3. Schlick Fresnel + Clamped Upper-Hemisphere Sky Reflection + Linearized Binary-Refined SSR + Proper GGX
    float F = 0.02 + 0.98 * pow(max(1.0 - NdotV, 1e-6), 5.0);
    vec3 R = reflect(-V, N);
    float reflHorizonAtten = smoothstep(-0.25, 0.06, R.y);
    vec3 R_sky = SafeNormalize(vec3(R.x, max(R.y, 0.03), R.z), vec3(0.0, 1.0, 0.0));
    vec3 skyRefl = (uFeatureFlags.x > 0.5)
        ? textureLod(uPrefilterCube, R_sky, 0.35).rgb
        : EvaluateProceduralSky(R_sky, L, uSkyZenith.rgb, uSkyHorizon.rgb, uGroundAmbient.rgb);
    skyRefl = mix(deepScatter * 1.4, skyRefl, mix(0.45, 1.0, reflHorizonAtten));

    // Quality-scaled Screen-Space Reflection (SSR) with binary refinement (Low uses sky-IBL + Fresnel + GGX!)
    float maxSsrDist = (qTier >= 3) ? 850.0 : ((qTier == 2) ? 620.0 : 380.0);
    int ssrSteps     = (qTier >= 3) ? 12 : ((qTier == 2) ? 8 : 5);
    int ssrBinSteps  = (qTier >= 3) ? 3  : ((qTier == 2) ? 2 : 1);
    if (qTier >= 1 && R.y > -0.10 && dist < maxSsrDist) {
        vec3 ssrCol = vec3(0.0);
        float ssrWeight = 0.0;
        float stepSize = (qTier >= 2) ? 4.5 : 6.0;
        float rayDist = 2.0;
        float prevDist = 0.0;
        for (int s = 0; s < ssrSteps; ++s) {
            prevDist = rayDist;
            rayDist += stepSize;
            stepSize *= 1.28;
            vec3 sp = vWorldPos + R * rayDist;
            vec4 clip = uViewProj * vec4(sp, 1.0);
            if (clip.w <= 0.1) break;
            vec3 ndc = clip.xyz / clip.w;
            vec2 hitUv = ndc.xy * 0.5 + 0.5;
            if (hitUv.x < 0.02 || hitUv.x > 0.98 || hitUv.y < 0.02 || hitUv.y > 0.98) break;
            float sceneZ = texture(uGDepth, hitUv).r;
            if (sceneZ > 1e-5) {
                float sceneEye = LinearizeReversedZ(sceneZ);
                float rayEye   = LinearizeReversedZ(ndc.z);
                float thickness = clamp(stepSize * 0.85, 2.0, 18.0);
                if (rayEye > sceneEye && (rayEye - sceneEye) < thickness) {
                    float lo = prevDist, hi = rayDist;
                    vec2 bestUv = hitUv;
                    for (int b = 0; b < ssrBinSteps; ++b) {
                        float mid = 0.5 * (lo + hi);
                        vec4 mClip = uViewProj * vec4(vWorldPos + R * mid, 1.0);
                        vec3 mNdc = mClip.xyz / max(mClip.w, 1e-4);
                        vec2 mUv = clamp(mNdc.xy * 0.5 + 0.5, vec2(0.01), vec2(0.99));
                        float mSceneEye = LinearizeReversedZ(texture(uGDepth, mUv).r);
                        float mRayEye   = LinearizeReversedZ(mNdc.z);
                        if (mRayEye > mSceneEye) { hi = mid; bestUv = mUv; }
                        else { lo = mid; }
                    }
                    float edgeFade = smoothstep(0.02, 0.14, min(min(bestUv.x, 1.0 - bestUv.x), min(bestUv.y, 1.0 - bestUv.y)));
                    ssrCol = texture(uSceneCopy, bestUv).rgb;
                    ssrWeight = edgeFade * 0.70 * (1.0 - smoothstep(maxSsrDist * 0.55, maxSsrDist, dist));
                    break;
                }
            }
        }
        skyRefl = mix(skyRefl, ssrCol, ssrWeight);
    }

    // Proper Cook-Torrance GGX specular (with * NdotL and distance roughness AA!)
    float rough = mix(0.055, 0.30, smoothstep(80.0, 1800.0, dist));
    float NDF   = DistributionGGX(N, H, rough);
    float G     = GeometrySmith(N, V, L, rough);
    float spec  = (NDF * G) / max(4.0 * NdotV * max(NdotL, 0.001), 1e-4);
    vec3 sunSpec = sunRad * spec * F * NdotL * shadow * 1.15;

    // Storm lightning reflection & wave glint across the ocean surface
    float lFlash = clamp(uPostCinematicFx.z, 0.0, 1.5);
    vec3 lightningGlint = vec3(0.0);
    if (lFlash > 0.005) {
        vec3 boltDir = normalize(vec3(cos(uPostCinematicFx.w), 0.72, sin(uPostCinematicFx.w)));
        vec3 Hbolt = normalize(V + boltDir);
        float boltSpec = pow(max(dot(N, Hbolt), 0.0), 42.0) * 1.85 + max(dot(N, boltDir), 0.0) * 0.25;
        lightningGlint = vec3(0.68, 0.86, 1.25) * lFlash * boltSpec * (0.35 + 0.65 * F);
    }

    vec3 color = mix(refractedBody, skyRefl, clamp(F * 0.90, 0.04, 0.92)) + sunSpec + lightningGlint;

    // 4. 3-Tier Organic Turbulent Sea-Foam (skipped completely on distant open-ocean skirt!)
    if (vIsSkirt < 0.5) {
        vec2 vDir = (speed > 0.25) ? (vel / speed) : vec2(1.0, 0.0);
        vec2 vPerp = vec2(-vDir.y, vDir.x);
        vec2 alignedPos = vec2(dot(vWorldPos.xz, vDir), dot(vWorldPos.xz, vPerp));

        // Dual-phase flow-mapped foam UVs using sloped wave-face coords (ZERO vertical foam streaking on tall crests!)
        float fPhase0 = fract(tAnim * 0.18);
        float fPhase1 = fract(tAnim * 0.18 + 0.5);
        float fBlend  = abs(2.0 * fPhase0 - 1.0);
        vec2 fUv0 = (slopedPos - vel * fPhase0 * 1.8) * 0.34;
        vec2 fUv1 = (slopedPos - vel * fPhase1 * 1.8) * 0.34;

        float f1 = mix(ValueNoise(fUv0 + vec2(tAnim * 0.22, -tAnim * 0.16)), ValueNoise(fUv1 + vec2(tAnim * 0.22, -tAnim * 0.16)), fBlend);
        float f2 = mix(ValueNoise(fUv0 * 2.5 - vec2(tAnim * 0.38, tAnim * 0.28)), ValueNoise(fUv1 * 2.5 - vec2(tAnim * 0.38, tAnim * 0.28)), fBlend);
        float f3 = (dist < 260.0) ? ValueNoise(vWorldPos.xz * 1.8 + vec2(-tAnim * 0.55, tAnim * 0.45)) : f2;
        float froth = clamp(f1 * 0.46 + f2 * 0.34 + f3 * 0.20, 0.0, 1.0);

        // Velocity-aligned streaky wake ribbons trailing down wave backs
        vec2 streakUv0 = vec2(alignedPos.x * 0.14 - speed * fPhase0 * 0.35, alignedPos.y * 0.58);
        vec2 streakUv1 = vec2(alignedPos.x * 0.14 - speed * fPhase1 * 0.35, alignedPos.y * 0.58);
        float streaky = mix(ValueNoise(streakUv0), ValueNoise(streakUv1), fBlend);
        float lacy = clamp(froth * 0.68 + streaky * 0.42, 0.0, 1.0);

        // Tier A: Gentle pulsing shoreline swash foam
        float swashRing = 0.72 + 0.28 * sin(waterH * 8.5 - tAnim * 2.6 + f1 * 4.0);
        float shoreFoam = (1.0 - smoothstep(0.04, 0.65, waterH)) * smoothstep(0.015, 0.10, waterH) * smoothstep(0.30, 0.74, lacy) * swashRing;

        // Tier B: Organic turbulent breaking whitewater lip (lacy noise modulation -> ZERO ruler-straight white bar!)
        float waveSteep = 1.0 - geomN.y;
        float innerMask = 1.0 - smoothstep(0.72, 0.90, edgeDist);
        float crestNoise = clamp(f1 * 0.50 + f2 * 0.34 + streaky * 0.28, 0.0, 1.0);
        float breakingCrest = max(
            smoothstep(3.8, 10.5, vWaveElev) * smoothstep(0.065, 0.26, waveSteep),
            vCrestFactor * (0.30 + 0.70 * vFrontMask) * smoothstep(0.055, 0.22, waveSteep)
        ) * innerMask;
        float waveCrestFoam = breakingCrest * smoothstep(0.42, 0.80, crestNoise) * 0.82;

        // Tier C: Velocity-aligned turbulent whitewater wake ribbons across surging floodwaters
        float rapidFoam = smoothstep(7.0, 18.0, speed) * smoothstep(0.50, 0.84, lacy) * 0.38 * innerMask;

        // Tier D: Highland canyon waterfall cascade foam — strictly gated so 99% of ocean pixels skip waterfall noise!
        float waterfallFoam = 0.0;
        if (waterH < 2.65 && waveSteep > 0.20) {
            float groundElev = SampleGround(vSimUv);
            float wfZone = smoothstep(uFluidGrid.w + 8.0, uFluidGrid.w + 15.0, groundElev)
                         * smoothstep(0.06, 0.35, waterH)
                         * (1.0 - smoothstep(1.2, 2.6, waterH));
            if (wfZone > 0.01) {
                vec2 wfUv = vWorldPos.xz * 0.45 - vel * 0.20 + vec2(0.0, vWorldPos.y * 0.65 + tAnim * 2.6);
                float wfStreak = ValueNoise(wfUv) * 0.6 + ValueNoise(wfUv * 2.5 - vec2(0.0, tAnim * 4.2)) * 0.4;
                waterfallFoam = wfZone * smoothstep(0.24, 0.58, waveSteep) * smoothstep(0.32, 0.76, wfStreak) * 0.90;
                color += vec3(0.008, 0.045, 0.060) * wfZone * smoothstep(0.22, 0.55, waveSteep) * max(sunAbove, 0.35);
            }
        }

        float foam = clamp(max(max(shoreFoam * 0.82, waterfallFoam), max(waveCrestFoam, rapidFoam)), 0.0, 0.94);
        vec3 foamLit = vec3(0.93, 0.97, 1.0) * (0.36 + 0.68 * shadow * max(NdotL, 0.22) * max(sunAbove, 0.26));
        color = mix(color, foamLit, foam);
    }

    // [4] CRYO-LOCK: sculpted crystalline translucent aquamarine cryo-ice with preserved ocean depth & specular sheen!
    if (jellify > 0.02) {
        float radialNorm = length(vWorldPos.xz) / max(uFluidGrid.y * 0.56, 1.0);
        float jellMask = jellify * (1.0 - smoothstep(0.82, 1.25, radialNorm));
        if (jellMask > 0.005) {
            float crystal = ValueNoise(vWorldPos.xz * 0.42) * 0.6 + ValueNoise(vWorldPos.xz * 1.35) * 0.4;
            float cryoFresnel = pow(max(1.0 - NdotV, 1e-6), 2.2);
            vec3 cryoTint = mix(vec3(0.02, 0.22, 0.30), vec3(0.24, 0.88, 0.94), cryoFresnel * 0.65 + crystal * 0.28) * (0.42 + 0.58 * sunAbove);
            vec3 cryoGlint = vec3(0.75, 0.98, 1.0) * pow(max(dot(N, H), 0.0), 64.0) * sunAbove * 0.95;
            color = mix(color, cryoTint + sunSpec * 0.9 + cryoGlint, jellMask * 0.46) + vec3(0.08, 0.46, 0.52) * cryoFresnel * jellMask * 0.45;
        }
    }

    // Seamless Distance Aerial Haze + Horizon Sky Blend (ZERO 4200m rim cutoff, NO sun-disc smear!)
    float fogFactor = 1.0 - exp(-pow(max(dist - 420.0, 0.0) * 0.00058, 1.55));
    float horizonBlend = smoothstep(2600.0, 4050.0, dist);
    float finalFog = clamp(max(fogFactor, horizonBlend), 0.0, 1.0);
    vec3 rayDir = SafeNormalize(vWorldPos - uCameraPosNear.xyz, vec3(0.0, 0.0, 1.0));
    vec3 fogColor = EvaluateFogSky(vec3(rayDir.x, max(rayDir.y, 0.015), rayDir.z), L,
                                   uSkyZenith.rgb, uSkyHorizon.rgb, uGroundAmbient.rgb);
    color = mix(color, fogColor, finalFog);

    float alpha = (vIsSkirt > 0.5) ? 1.0 : smoothstep(0.015, 0.11, waterH);
    oHdrColor = vec4(max(color, vec3(0.0)), alpha);
}
