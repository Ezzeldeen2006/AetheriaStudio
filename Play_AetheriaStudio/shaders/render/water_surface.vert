#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData;

layout(binding = TEX_BEDROCK_H) uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)    uniform sampler2D uSandH;
layout(binding = TEX_WATER_H)   uniform sampler2D uWaterH;
layout(binding = TEX_WATER_VEL) uniform sampler2D uWaterVel;

out vec3 vWorldPos;
out vec2 vSimUv;
out float vIsSkirt;
out float vWaveElev;
out float vCrestFactor;
out float vFrontMask;

struct WetSample {
    float h;       // wet-only water surface elevation (b + w), NEVER contaminated by dry cliffs!
    float w;       // bilinear water depth
    float maxW;    // max wet depth in 2x2 texel footprint
    float b;       // bilinear ground height
    bool  hasWet;
};

// Exact texelFetch 2x2 wet-only water surface evaluator:
// Never mixes hardware-filtered dry cliff b with wet ocean w (the classic cause of shoreline shark-fins!).
WetSample FetchWetSurface(vec2 uv, int res) {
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

    float sumH  = 0.0;
    float sumWt = 0.0;
    float sumW  = 0.0;
    float sumB  = 0.0;
    float maxW  = 0.0;

    for (int i = 0; i < 4; ++i) {
        float bi = texelFetch(uBedrockH, coords[i], 0).r + texelFetch(uSandH, coords[i], 0).r;
        float wi = texelFetch(uWaterH, coords[i], 0).r;
        sumB += bi * bWts[i];
        sumW += wi * bWts[i];
        if (wi > 0.015) {
            float hi = bi + wi;
            // Weight by depth reliability so a thin 3cm cliff splash NEVER pulls an adjacent deep wave vertex upward
            float depthTrust = smoothstep(0.015, 0.40, wi);
            float wt = (bWts[i] + 0.06) * (0.03 + 0.97 * depthTrust);
            sumH  += hi * wt;
            sumWt += wt;
            maxW   = max(maxW, wi);
        }
    }

    WetSample s;
    s.b = sumB;
    s.w = sumW;
    s.maxW = maxW;
    s.hasWet = (sumWt > 1e-4 && maxW > 0.015);
    s.h = s.hasWet ? (sumH / sumWt) : (sumB - 0.35);
    return s;
}

void main() {
    int   res       = max(int(uFluidGrid.x + 0.5), 2);
    float worldSize = uFluidGrid.y;
    float halfSize  = worldSize * 0.5;
    float cellSize  = max(uFluidGrid.z, 0.5);
    float seaLevel  = uFluidGrid.w;
    bool  isSkirt   = (uEntityFlags.z == 1u);
    float jellify   = clamp(uFluidTsunamiWave.y, 0.0, 1.0);
    float animScale = 1.0 - jellify * 0.92;
    float tAnim     = uFluidBreachB.z; // Monotonic integrated water time (ZERO hyper-speed flicker on thaw!)

    vec3 pos = (uModel * vec4(aPosition, 1.0)).xyz;
    vec2 uv  = (pos.xz + vec2(halfSize)) / max(worldSize, 1.0);
    float waveElev    = 0.0;
    float crestFactor = 0.0;
    float frontMask   = 0.0;

    if (!isSkirt) {
        WetSample cS = FetchWetSurface(uv, res);
        // 8-neighbor Gaussian stencil (cardinal + diagonal) eliminates 45-degree diagonal shoreline staircasing!
        vec2 stepUv = vec2(2.0 / float(res));

        const vec2 offs[8] = vec2[8](
            vec2(-stepUv.x, 0.0), vec2(stepUv.x, 0.0),
            vec2(0.0, -stepUv.y), vec2(0.0, stepUv.y),
            vec2(-stepUv.x, -stepUv.y), vec2(stepUv.x, -stepUv.y),
            vec2(-stepUv.x,  stepUv.y), vec2(stepUv.x,  stepUv.y)
        );
        const float kWts[8] = float[8](0.14, 0.14, 0.14, 0.14, 0.09, 0.09, 0.09, 0.09);

        WetSample nS[8];
        for (int i = 0; i < 8; ++i) {
            nS[i] = FetchWetSurface(clamp(uv + offs[i], vec2(0.0), vec2(1.0)), res);
        }

        if (cS.hasWet) {
            // Depth-trust weighted 3x3 Gaussian smoothing across wet neighbors:
            // Deep ocean/wave neighbors dominate thin cliff splash films, eliminating vertical shoreline teeth,
            // while elevated highland rivers & waterfalls (with uniform local depth) stay crisp!
            float cTrust = 0.06 + 0.94 * smoothstep(0.03, 0.75, cS.maxW);
            float sumH   = cS.h * (0.34 * cTrust);
            float sumWt  = 0.34 * cTrust;
            float deepMaxW = cS.maxW;
            float deepMinH = cS.h;

            for (int i = 0; i < 8; ++i) {
                if (nS[i].hasWet) {
                    float nTrust = 0.06 + 0.94 * smoothstep(0.03, 0.75, nS[i].maxW);
                    float jump = abs(nS[i].h - cS.h);
                    float contMask = (cS.maxW < 0.65 && nS[i].maxW > 1.0)
                        ? 1.0
                        : mix(0.25, 1.0, 1.0 - smoothstep(2.2, 6.5, jump));
                    float wt = kWts[i] * nTrust * contMask;
                    sumH  += nS[i].h * wt;
                    sumWt += wt;
                    if (nS[i].maxW > deepMaxW) {
                        deepMaxW = nS[i].maxW;
                        deepMinH = nS[i].h;
                    }
                }
            }

            float smoothSurfY = sumH / max(sumWt, 1e-4);
            // Pull thin wave runup sheets on steep cliffs cleanly down toward adjacent deep water
            if (cS.maxW < 0.55 && deepMaxW > 1.2 && smoothSurfY > deepMinH + 0.40) {
                smoothSurfY = mix(deepMinH, smoothSurfY, smoothstep(0.06, 0.55, cS.maxW));
            }
            float rawSurfY = (cS.w < 0.08 && deepMaxW < 0.5) ? mix(cS.b - 0.04, smoothSurfY, cS.w / 0.08) : smoothSurfY;

            // Seamlessly feather outer 7% border into seaLevel so the sim grid meets the ocean skirt with ZERO seam
            float edgeDist   = max(abs(uv.x - 0.5), abs(uv.y - 0.5)) * 2.0;
            float skirtBlend = (uFluidTsunami.w < 0.5) ? smoothstep(0.88, 0.992, edgeDist) : 0.0;
            pos.y    = mix(rawSurfY, seaLevel, skirtBlend);
            waveElev = pos.y - seaLevel;

            // Sculpted, fold-free trochoidal tsunami crest lean & directional breaking wave profile
            // Gate strictly to open deep water (all 8 neighbors wet & deep) so narrow canyon walls never stretch!
            float allWetOpen = 1.0;
            for (int i = 0; i < 8; ++i) {
                allWetOpen *= smoothstep(0.35, 1.8, nS[i].maxW);
            }
            float elevMask = smoothstep(0.9, 8.5, waveElev) * smoothstep(0.45, 1.8, cS.w) * allWetOpen * (1.0 - skirtBlend);
            if (elevMask > 0.001) {
                vec2 vel = texture(uWaterVel, uv).rg;
                float speed = length(vel);
                float speedMask = smoothstep(0.5, 4.5, speed);
                vec2 vDir = (speed > 1e-3) ? (vel / speed) : vec2(1.0, 0.0);

                // Wet-only surface gradient along travel direction detects the steep leading front of the wave
                float hL = nS[0].hasWet ? nS[0].h : cS.h;
                float hR = nS[1].hasWet ? nS[1].h : cS.h;
                float hD = nS[2].hasWet ? nS[2].h : cS.h;
                float hU = nS[3].hasWet ? nS[3].h : cS.h;
                vec2 gradH = vec2(hR - hL, hU - hD) / (4.0 * cellSize);

                float slopeAlong = -dot(gradH, vDir);
                frontMask   = clamp(smoothstep(-0.02, 0.22, slopeAlong), 0.0, 1.0);
                crestFactor = elevMask * mix(0.35, 1.0, speedMask);

                // Smooth trochoidal forward lean damped gracefully by Cryo-Lock (zero 1-frame snap)
                float leanAmt = crestFactor * speedMask * (1.0 - jellify * 0.75) * (0.45 + 0.55 * frontMask) * 1.60;
                pos.xz += vDir * leanAmt;

                // Travel-aligned breaking swell ribs using monotonic tAnim (never strobes on thaw!)
                float along = dot(pos.xz, vDir);
                float across = dot(pos.xz, vec2(-vDir.y, vDir.x));
                float swellWave = sin(along * 0.14 - tAnim * 2.6) * 0.22
                                + sin(across * 0.085 + tAnim * 1.4) * 0.16;
                pos.y += (0.36 * frontMask + swellWave) * crestFactor * (0.35 + 0.65 * animScale);
                waveElev = pos.y - seaLevel;
            }
        } else {
            // Dry vertex next to water: snap smoothly down to adjacent wet surface height so the
            // terrain depth buffer cleanly slices the organic shoreline with ZERO triangular spikes.
            float sumSurf = 0.0;
            float sumWt   = 0.0;
            for (int i = 0; i < 8; ++i) {
                if (nS[i].hasWet) {
                    float wt = kWts[i] * (0.1 + smoothstep(0.02, 0.55, nS[i].maxW));
                    sumSurf += nS[i].h * wt;
                    sumWt   += wt;
                }
            }
            if (sumWt > 0.02) {
                float avgSurf = sumSurf / sumWt;
                pos.y = avgSurf - 0.02;
            } else {
                pos.y = cS.b - 0.40;
            }
        }
    } else {
        // Gentle open-ocean swell on distant horizon skirt using monotonic tAnim (ZERO thaw strobe!)
        float distFromEdge = max(max(abs(pos.x), abs(pos.z)) - halfSize, 0.0);
        float swellFade = smoothstep(4.0, 55.0, distFromEdge) * animScale;
        float swell = (sin(pos.x * 0.036 + tAnim * 1.05) * cos(pos.z * 0.031 - tAnim * 0.82) * 0.12
                     + sin((pos.x + pos.z) * 0.022 + tAnim * 0.7) * 0.06) * swellFade;
        pos.y = seaLevel + swell;
    }

    vWorldPos    = pos;
    vSimUv       = uv;
    vIsSkirt     = isSkirt ? 1.0 : 0.0;
    vWaveElev    = waveElev;
    vCrestFactor = crestFactor;
    vFrontMask   = frontMask;
    gl_Position  = uViewProj * vec4(pos, 1.0);
}
