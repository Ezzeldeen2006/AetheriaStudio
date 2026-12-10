#version 460 core

#include "common/types.glsl"
#include "common/pbr.glsl"

layout(binding = TEX_BEDROCK_H)      uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)         uniform sampler2D uSandH;
layout(binding = TEX_LAVA_HT)        uniform sampler2D uLavaHT;
layout(binding = TEX_LAVA_VEL)       uniform sampler2D uLavaVel;
layout(binding = TEX_PREFILTER_CUBE) uniform samplerCube uPrefilterCube;

in vec3 vWorldPos;
in vec2 vSimUv;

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

// Voronoi broken basalt crust plates floating on molten magma
float VoronoiEdge(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    float d1 = 8.0, d2 = 8.0;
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

// Physically inspired incandescent blackbody magma emission (550C -> 1250C): rich volcanic crimson -> blazing orange-gold (never nuclear white!)
vec3 BlackbodyLava(float tempC) {
    float t = clamp((tempC - 520.0) / 720.0, 0.0, 1.0);
    vec3 darkRed    = vec3(0.32, 0.01, 0.001);
    vec3 crimson    = vec3(1.95, 0.10, 0.008);
    vec3 moltenOrg  = vec3(4.20, 0.72, 0.040);
    vec3 hotGold    = vec3(6.40, 2.15, 0.240);

    if (t < 0.35) return mix(darkRed, crimson, t / 0.35);
    if (t < 0.74) return mix(crimson, moltenOrg, (t - 0.35) / 0.39);
    return mix(moltenOrg, hotGold, (t - 0.74) / 0.26);
}

float SampleTotalH(vec2 uv) {
    return texture(uBedrockH, uv).r + texture(uSandH, uv).r + texture(uLavaHT, uv).r;
}

void main() {
    vec2 lt = texture(uLavaHT, vSimUv).rg;
    float lavaH = lt.r;
    float tempC = lt.g;
    vec2 vel = texture(uLavaVel, vSimUv).rg;
    float t = uViewportFarTime.w;

    // Evaluate derivatives BEFORE discard so helper lanes in 2x2 quads stay valid!
    vec3 dpdx = dFdx(vWorldPos);
    vec3 dpdy = dFdy(vWorldPos);
    float p0 = fract(t * 0.14);
    float p1 = fract(t * 0.14 + 0.5);
    float blend = abs(2.0 * p0 - 1.0);
    vec2 uv0 = vWorldPos.xz * 0.42 - vel * p0 * 2.2;
    vec2 uv1 = vWorldPos.xz * 0.42 - vel * p1 * 2.2;

    float vEdge0 = VoronoiEdge(uv0 + vec2(ValueNoise(uv0 * 0.7) * 0.45));
    float vEdge1 = VoronoiEdge(uv1 + vec2(ValueNoise(uv1 * 0.7) * 0.45));
    float crustCell = mix(vEdge0, vEdge1, blend);

    float ropy0 = ValueNoise(uv0 * 2.1);
    float ropy1 = ValueNoise(uv1 * 2.1);
    float ropy  = mix(ropy0, ropy1, blend);

    float crustRelief = crustCell * 0.65 + ropy * 0.35;
    float dReliefDx = dFdx(crustRelief);
    float dReliefDy = dFdy(crustRelief);

    if (lavaH < 0.014) discard;

    // Wet-only geometric normal from displaced lava surface (dry gorge walls don't tilt lava normals)
    vec2 texel = 1.0 / vec2(max(uFluidGrid.x, 1.0));
    float cell = max(uFluidGrid.z, 0.5);
    float hC   = SampleTotalH(vSimUv);
    vec2 uvL = clamp(vSimUv - vec2(texel.x, 0.0), vec2(0.0), vec2(1.0));
    vec2 uvR = clamp(vSimUv + vec2(texel.x, 0.0), vec2(0.0), vec2(1.0));
    vec2 uvD = clamp(vSimUv - vec2(0.0, texel.y), vec2(0.0), vec2(1.0));
    vec2 uvU = clamp(vSimUv + vec2(0.0, texel.y), vec2(0.0), vec2(1.0));
    float hL = (texture(uLavaHT, uvL).r > 0.008) ? SampleTotalH(uvL) : hC;
    float hR = (texture(uLavaHT, uvR).r > 0.008) ? SampleTotalH(uvR) : hC;
    float hD = (texture(uLavaHT, uvD).r > 0.008) ? SampleTotalH(uvD) : hC;
    float hU = (texture(uLavaHT, uvU).r > 0.008) ? SampleTotalH(uvU) : hC;
    vec3 N = SafeNormalize(vec3(-(hR - hL) / (2.0 * cell), 1.0, -(hU - hD) / (2.0 * cell)), vec3(0.0, 1.0, 0.0));

    // Preserve dramatic dark fractured basalt crust islands floating over glowing braided molten channels!
    float heatNorm = clamp((tempC - 540.0) / 660.0, 0.0, 1.0);
    float speedBoost = clamp(length(vel) * 0.16, 0.0, 0.28);
    float crackWidth = mix(0.05, 0.23, clamp(heatNorm * 0.85 + speedBoost, 0.0, 1.0));
    float moltenMask = 1.0 - smoothstep(crackWidth * 0.35, crackWidth * 1.45, crustCell);
    // Secondary braided lava veins slicing across thicker crust plates (dual-phase blended — zero 7.1s snap!)
    float fineEdge0 = VoronoiEdge(uv0 * 2.1 + vec2(ropy0 * 0.6));
    float fineEdge1 = VoronoiEdge(uv1 * 2.1 + vec2(ropy1 * 0.6));
    float fineCrack = 1.0 - smoothstep(0.02, 0.11, mix(fineEdge0, fineEdge1, blend));
    moltenMask = clamp(max(moltenMask, fineCrack * heatNorm * 0.78), 0.0, 1.0);

    // Derivative-based crust normal beveling for crisp fractured basalt plates
    vec3 r1 = cross(dpdy, N);
    vec3 r2 = cross(N, dpdx);
    float det = dot(dpdx, r1);
    vec3 surfGrad = (abs(det) > 1e-6) ? (sign(det) * (dReliefDx * r1 + dReliefDy * r2) / max(abs(det), 1e-4)) : vec3(0.0);
    float dist = length(vWorldPos - uCameraPosNear.xyz);
    float bumpFade = 1.0 - smoothstep(90.0, 380.0, dist);
    vec3 bumpN = SafeNormalize(N - clamp(surfGrad, vec3(-1.5), vec3(1.5)) * 0.55 * bumpFade, N);
    vec3 V = SafeNormalize(uCameraPosNear.xyz - vWorldPos, vec3(0.0, 1.0, 0.0));
    vec3 L = SafeNormalize(uSunDirIntensity.xyz, vec3(0.0, 1.0, 0.0));
    vec3 H = SafeNormalize(V + L, bumpN);

    // Dark glossy basaltic cooling crust shading (Cook-Torrance + IBL)
    vec3 crustAlbedo = mix(vec3(0.024, 0.022, 0.026), vec3(0.072, 0.062, 0.058), ropy);
    float NdotV = max(dot(bumpN, V), 0.001);
    float NdotL = max(dot(bumpN, L), 0.0);
    float rough = 0.38;
    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), vec3(0.05));
    float spec = (DistributionGGX(bumpN, H, rough) * GeometrySmith(bumpN, V, L, rough)) / max(4.0 * NdotV * max(NdotL, 0.001), 1e-4);
    float sunAbove = smoothstep(-0.08, 0.14, L.y);
    vec3 crustLit = (crustAlbedo / PI + spec * F) * uSunColor.rgb * uSunDirIntensity.w * sunAbove * NdotL
                  + crustAlbedo * 0.16;
    if (uFeatureFlags.x > 0.5) {
        crustLit += textureLod(uPrefilterCube, reflect(-V, bumpN), rough * 4.0).rgb * 0.10;
    }

    // Incandescent blackbody molten magma core (rich crimson-orange rivers feeding subtle Jimenez Bloom!)
    float pulse = 0.90 + 0.10 * sin(t * 4.2 + ropy * 8.0);
    vec3 magmaEmissive = BlackbodyLava(tempC - 90.0 + moltenMask * 165.0 + ropy * 55.0) * pulse;
    vec3 crustUnderGlow = BlackbodyLava(tempC - 260.0) * 0.10 * heatNorm;

    vec3 color = mix(crustLit + crustUnderGlow, magmaEmissive, moltenMask);

    // Distance aerial perspective (matches seamless horizon sky without sun-disc smear)
    float fogFactor = 1.0 - exp(-pow(max(dist - 420.0, 0.0) * 0.00058, 1.55));
    vec3 rayDir = SafeNormalize(vWorldPos - uCameraPosNear.xyz, vec3(0.0, 0.0, 1.0));
    vec3 fogColor = EvaluateFogSky(vec3(rayDir.x, max(rayDir.y, 0.015), rayDir.z), L,
                                   uSkyZenith.rgb, uSkyHorizon.rgb, uGroundAmbient.rgb);
    color = mix(color, fogColor, clamp(fogFactor, 0.0, 1.0));

    float alpha = smoothstep(0.014, 0.055, lavaH);
    oHdrColor = vec4(max(color, vec3(0.0)), alpha);
}
