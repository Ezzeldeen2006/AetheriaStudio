#version 460 core

#include "common/types.glsl"

in vec2 vUv;
out vec4 oHdrColor;

float Hash31(vec3 p) {
    p = fract(p * vec3(443.897, 441.423, 437.195));
    p += dot(p, p.yzx + 19.19);
    return fract((p.x + p.y) * p.z);
}

float ValueNoise(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);

    float n000 = Hash31(i + vec3(0, 0, 0));
    float n100 = Hash31(i + vec3(1, 0, 0));
    float n010 = Hash31(i + vec3(0, 1, 0));
    float n110 = Hash31(i + vec3(1, 1, 0));
    float n001 = Hash31(i + vec3(0, 0, 1));
    float n101 = Hash31(i + vec3(1, 0, 1));
    float n011 = Hash31(i + vec3(0, 1, 1));
    float n111 = Hash31(i + vec3(1, 1, 1));

    float nx00 = mix(n000, n100, f.x);
    float nx10 = mix(n010, n110, f.x);
    float nx01 = mix(n001, n101, f.x);
    float nx11 = mix(n011, n111, f.x);
    float nxy0 = mix(nx00, nx10, f.y);
    float nxy1 = mix(nx01, nx11, f.y);
    return mix(nxy0, nxy1, f.z);
}

float Fbm2(vec3 p) {
    float v = 0.667 * ValueNoise(p);
    p = p * 2.04 + vec3(1.7, 9.2, 4.1);
    v += 0.333 * ValueNoise(p);
    return v;
}

float Fbm(vec3 p) {
    float v = 0.0;
    float a = 0.5714;
    for (int i = 0; i < 3; ++i) {
        v += a * ValueNoise(p);
        p = p * 2.04 + vec3(1.7, 9.2, 4.1);
        a *= 0.5;
    }
    return v;
}

void main() {
    vec2 ndc = vUv * 2.0 - 1.0;
    vec4 wpFar  = uInvViewProj * vec4(ndc, 0.01, 1.0);
    vec4 wpNear = uInvViewProj * vec4(ndc, 0.90, 1.0);
    vec3 pFar  = wpFar.xyz / max(abs(wpFar.w), 1e-5);
    vec3 pNear = wpNear.xyz / max(abs(wpNear.w), 1e-5);
    vec3 dir = normalize(pFar - pNear);

    float t = uViewportFarTime.w;

    // Deep cosmic gradient
    float horizon = smoothstep(-0.35, 0.55, dir.y);
    vec3 col = mix(vec3(0.014, 0.018, 0.042), vec3(0.008, 0.010, 0.026), horizon);

    // Subtle cosmic nebula clouds (adaptive 3D FBM octaves by quality tier)
    int qTier = int(uFeatureFlags.w + 0.5);
    float neb1 = (qTier >= 1) ? Fbm(dir * 2.8 + vec3(t * 0.005, 0.0, 0.0))
                              : Fbm2(dir * 2.8 + vec3(t * 0.005, 0.0, 0.0));
    float neb2 = (qTier >= 2) ? Fbm(dir * 4.5 + vec3(2.4, 1.1, -t * 0.004))
                              : Fbm2(dir * 4.5 + vec3(2.4, 1.1, -t * 0.004));
    vec3 nebCol = mix(vec3(0.06, 0.14, 0.28), vec3(0.24, 0.07, 0.32), neb2);
    col += nebCol * smoothstep(0.38, 0.85, neb1) * 0.55;

    // Crisp pinpoint multi-layer procedural starfield
    vec3 sg1 = dir * 480.0;
    vec3 id1 = floor(sg1);
    float s1 = Hash31(id1);
    if (s1 > 0.986) {
        float d = length(fract(sg1) - 0.5);
        float pt = smoothstep(0.42, 0.04, d);
        float twinkle = 0.65 + 0.35 * sin(t * 2.8 + s1 * 120.0);
        vec3 sCol = mix(vec3(0.65, 0.82, 1.0), vec3(1.0, 0.88, 0.68), fract(s1 * 73.1));
        col += sCol * pt * twinkle * 1.65;
    }
    vec3 sg2 = dir * 820.0;
    float s2 = Hash31(floor(sg2));
    if (s2 > 0.988) {
        float d2 = length(fract(sg2) - 0.5);
        col += vec3(0.75, 0.84, 0.98) * smoothstep(0.42, 0.06, d2) * 0.75;
    }

    // Radiant Solar Corona aligned with orbital Sun Dial
    vec3 sunDir = normalize(uSunDirIntensity.xyz);
    float sunDot = max(dot(dir, sunDir), 0.0);
    col += vec3(1.0, 0.72, 0.28) * pow(sunDot, 22.0) * 1.25;
    col += vec3(1.0, 0.92, 0.72) * pow(sunDot, 240.0) * 4.5;

    // PLANET VERIDIA — Looming Volcanic Ocean World visible right behind the Orbital Prism Foundry horizon!
    // Analytical ray-sphere intersection in deep space (links PRIMORDIA & HELIOCLAST visually in real time!)
    vec3 planetCenter = vec3(-0.52, -0.04, -0.85) * 3.15;
    float planetR = 1.18;
    float bDot = dot(-planetCenter, dir);
    float cVal = dot(planetCenter, planetCenter) - planetR * planetR;
    float disc = bDot * bDot - cVal;
    if (disc > 0.0) {
        float hitT = -bDot - sqrt(disc);
        if (hitT > 0.0) {
            vec3 hitP = dir * hitT;
            vec3 pN = normalize(hitP - planetCenter);
            // Slow planetary spin
            float rot = t * 0.018;
            float cr = cos(rot), sr = sin(rot);
            vec3 spinN = vec3(pN.x * cr - pN.z * sr, pN.y, pN.x * sr + pN.z * cr);

            float cont = Fbm(spinN * 3.2 + vec3(1.4, -0.8, 2.2));
            float landMask = smoothstep(0.49, 0.56, cont);
            vec3 oceanCol = mix(vec3(0.018, 0.085, 0.19), vec3(0.032, 0.19, 0.28), smoothstep(0.32, 0.50, cont));
            vec3 landCol  = mix(vec3(0.07, 0.20, 0.09), vec3(0.24, 0.19, 0.14), smoothstep(0.56, 0.74, cont));
            vec3 surfCol  = mix(oceanCol, landCol, landMask);

            // Swirling atmospheric clouds over Veridia
            float clouds = smoothstep(0.46, 0.72, Fbm(spinN * 5.2 + vec3(t * 0.012, 3.1, -1.5)));
            surfCol = mix(surfCol, vec3(0.86, 0.90, 0.96), clouds * 0.58);

            // Solar day/night terminator lighting
            float pNdotL = dot(pN, sunDir);
            float dayLit = smoothstep(-0.12, 0.32, pNdotL);
            float nightSide = 1.0 - smoothstep(-0.22, 0.14, pNdotL);
            vec3 litPlanet = surfCol * (0.045 + 1.12 * dayLit * max(pNdotL, 0.0));

            // Glowing orange volcanic calderas & magma fissures pulsing on Veridia's continents!
            float volcSpot = smoothstep(0.66, 0.78, Fbm(spinN * 9.5 + vec3(4.2))) * landMask;
            float magmaPulse = 0.72 + 0.28 * sin(t * 2.4 + spinN.x * 12.0);
            litPlanet += vec3(1.35, 0.42, 0.06) * volcSpot * (0.45 + 1.35 * nightSide) * magmaPulse;

            // Luminous turquoise-cyan atmospheric Rayleigh Fresnel rim glow
            float limb = pow(1.0 - max(dot(pN, -dir), 0.0), 3.4);
            litPlanet += vec3(0.18, 0.68, 1.05) * limb * (0.35 + 1.15 * dayLit);
            col = litPlanet;
        }
    } else {
        // Subtle outer atmospheric halo just outside planet silhouette
        float closestDist = length(planetCenter - dir * max(dot(planetCenter, dir), 0.0));
        float halo = exp(-max(closestDist - planetR, 0.0) * 14.0) * smoothstep(0.0, 0.4, dot(normalize(planetCenter), dir));
        col += vec3(0.10, 0.44, 0.78) * halo * 0.48;
    }

    oHdrColor = vec4(max(col, vec3(0.0)), 1.0);
}
