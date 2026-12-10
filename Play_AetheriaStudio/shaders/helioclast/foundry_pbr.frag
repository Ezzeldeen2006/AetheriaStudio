#version 460 core

#include "common/types.glsl"

in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec2 vUv;

out vec4 oHdrColor;

struct HelioBeamGPU {
    vec4 startEndXZ; // xy = startXZ, zw = endXZ
    vec4 colorPower; // rgb = color, w = power
};

struct HelioReactionGPU {
    vec4 posKindPower; // xy = posXZ, z = kind, w = power
};

layout(std430, binding = SSBO_HELIO_BEAMS) readonly buffer HelioBeamsBuffer {
    uint uBeamCount;
    uint uReactCount;
    uint uPad0;
    uint uPad1;
    HelioBeamGPU uBeams[96];
    HelioReactionGPU uReactions[24];
};

float Hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

vec2 ClosestPointOnSeg2DSq(vec2 p, vec2 a, vec2 b, out float outDistSq) {
    vec2 ab = b - a;
    float l2 = dot(ab, ab);
    if (l2 < 1e-5) {
        vec2 d = p - a;
        outDistSq = dot(d, d);
        return a;
    }
    float t = clamp(dot(p - a, ab) / l2, 0.0, 1.0);
    vec2 q = a + ab * t;
    vec2 d = p - q;
    outDistSq = dot(d, d);
    return q;
}

void main() {
    float nLen = length(vWorldNormal);
    vec3 N = (nLen > 1e-5) ? (vWorldNormal / nLen) : vec3(0.0, 1.0, 0.0);
    vec3 viewVec = uCameraPosNear.xyz - vWorldPos;
    float vLen = length(viewVec);
    vec3 V = (vLen > 1e-5) ? (viewVec / vLen) : vec3(0.0, 1.0, 0.0);
    float t = uViewportFarTime.w;
    uint mode = uEntityFlags.y; // 0=obsidian deck, 1=brass/construct, 2=enemy carapace, 3=crystal/glass, 4=lane conduit, 6=hologram, 7=no-build hazard

    vec3 albedo = uBaseColorRough.rgb;
    float rough = clamp(uBaseColorRough.w, 0.05, 0.96);
    float metal = clamp(uEmissiveMetal.w, 0.0, 1.0);
    vec3 emissive = uEmissiveMetal.rgb;

    if (mode == 6u) {
        // Holographic placement preview with animated horizontal scanlines
        float fresnel = pow(max(1.0 - max(dot(N, V), 0.0), 1e-6), 2.2);
        float scan = 0.55 + 0.45 * sin(vWorldPos.y * 16.0 - t * 9.0);
        vec3 holo = albedo * (0.65 + 1.35 * fresnel) * scan + emissive * 0.85;
        oHdrColor = vec4(holo, 0.58);
        return;
    }

    if (mode == 7u) {
        // Pulsing crimson-orange diagonal NO-BUILD hazard stripes over enemy corridors
        float stripe = step(0.45, fract((vWorldPos.x + vWorldPos.z) * 0.30 - t * 0.85));
        float pulse = 0.72 + 0.28 * sin(t * 5.0);
        vec3 haz = mix(vec3(0.45, 0.06, 0.05), vec3(1.0, 0.24, 0.14), stripe) * pulse;
        oHdrColor = vec4(haz * 1.45, mix(0.22, 0.50, stripe));
        return;
    }

    if (mode == 4u) {
        // High-contrast, kid-readable Enemy Road: carved crimson-stone roadbed + glowing gold dashes scrolling FORWARD toward Heart!
        float edge = smoothstep(0.36, 0.49, abs(vUv.x - 0.5));
        float centerLine = smoothstep(0.08, 0.02, abs(vUv.x - 0.5));
        float dash = step(0.42, fract(vUv.y * 6.0 + t * 1.1));
        float chev = pow(max(0.5 + 0.5 * sin(vUv.y * 18.0 + t * 5.0 - abs(vUv.x - 0.5) * 16.0), 1e-6), 4.0);
        albedo = mix(vec3(0.24, 0.09, 0.10), vec3(0.36, 0.14, 0.12), edge);
        rough = 0.35;
        metal = 0.18;
        emissive = vec3(0.38, 0.12, 0.08) * (0.55 + 0.45 * edge)
                 + vec3(1.15, 0.62, 0.20) * chev * 0.45
                 + vec3(1.35, 0.92, 0.35) * centerLine * dash * 0.95;
    }

    if (mode == 0u) {
        // Themed Foundry Deck (respects pal.deckCol in uBaseColorRough.rgb & pal.ring1Col in uEmissiveMetal.rgb!)
        float r = length(vWorldPos.xz);
        float ang = atan(vWorldPos.z, vWorldPos.x);

        vec3 baseDeck = max(uBaseColorRough.rgb, vec3(0.012));
        vec3 grooveCol = (length(uEmissiveMetal.rgb) > 0.01) ? uEmissiveMetal.rgb : vec3(0.56, 0.42, 0.18);
        vec2 tileId = floor(vWorldPos.xz * 0.16);
        float var = Hash21(tileId);
        vec2 tileUv = fract(vWorldPos.xz * 0.16);
        float seam = max(smoothstep(0.03, 0.0, tileUv.x), smoothstep(0.03, 0.0, tileUv.y));
        albedo = mix(baseDeck * 0.78, baseDeck * 1.24, var);
        albedo = mix(albedo, baseDeck * 0.34, seam * 0.55);
        rough = mix(0.09, 0.16, var);
        metal = clamp(uEmissiveMetal.w, 0.25, 0.55);
        emissive = vec3(0.0);

        // Themed astrolabe rings & 12 radial spokes
        float ring0 = smoothstep(0.26, 0.0, abs(r - 14.0));
        float ring1 = smoothstep(0.24, 0.0, abs(r - 32.0));
        float ring2 = smoothstep(0.24, 0.0, abs(r - 54.0));
        float ring3 = smoothstep(0.48, 0.0, abs(r - 79.5));
        float spoke = smoothstep(0.016, 0.0, abs(sin(ang * 6.0))) * smoothstep(12.0, 16.0, r) * smoothstep(80.5, 78.0, r);
        float brassGroove = max(max(max(ring0 * 0.48, ring1 * 0.38), max(ring2 * 0.38, ring3)), spoke * 0.24);
        albedo = mix(albedo, grooveCol * 0.85, brassGroove * 0.48);
        emissive += grooveCol * brassGroove * 0.30;
    }

    if (mode == 1u) {
        // Gilded bronze & obsidian turret chassis with subtle brushed-metal variation
        float brush = 0.92 + 0.08 * sin(vWorldPos.y * 28.0 + vWorldPos.x * 6.0);
        albedo *= brush;
    }

    if (mode == 2u) {
        // Sculpted enemy armored warship hull: brushed gunmetal plates + recessed glowing weakness seams
        vec2 pGrid = vWorldPos.xz * 1.35 + vec2(vWorldPos.y * 0.75);
        float pVar = Hash21(floor(pGrid));
        vec2 pUv = fract(pGrid);
        float seam = max(smoothstep(0.07, 0.0, pUv.x), smoothstep(0.07, 0.0, pUv.y));
        float hexA = abs(sin(vWorldPos.x * 4.2 + vWorldPos.z * 2.4));
        float hexB = abs(sin(vWorldPos.z * 4.2 - vWorldPos.y * 2.8));
        float conduit = smoothstep(0.11, 0.015, min(hexA, hexB));
        albedo = mix(albedo * 0.72, albedo * 1.32, pVar);
        albedo = mix(albedo, albedo * 0.28, seam * 0.72);
        rough = mix(0.16, 0.34, pVar);
        // Concentrate glow strictly along armor conduits so plates stay crisp metallic PBR!
        vec3 weakCol = emissive;
        emissive = weakCol * (0.14 + 1.45 * conduit);
    }

    if (mode == 8u) {
        // ECLIPSE SOVEREIGN — Heavy Armored Stealth-Obsidian Dreadnought PBR + Recessed Chromatic Plasma Vents!
        vec3 pLocal = vWorldPos * 0.55;
        vec2 panelId = floor(pLocal.xz + vec2(pLocal.y * 0.5));
        float plateVar = Hash21(panelId);
        vec2 panelUv = fract(pLocal.xz + vec2(pLocal.y * 0.5));
        float panelSeam = max(smoothstep(0.055, 0.0, panelUv.x), smoothstep(0.055, 0.0, panelUv.y));
        float subSeam = smoothstep(0.03, 0.0, abs(fract(vWorldPos.y * 1.15) - 0.5));
        float brush = 0.90 + 0.10 * sin(vWorldPos.x * 22.0 + vWorldPos.z * 18.0);

        // Dark brushed gunmetal & titanium armor plating (NEVER flat cyan!)
        vec3 armorBase = mix(vec3(0.06, 0.07, 0.10), vec3(0.17, 0.19, 0.25), plateVar) * brush;
        armorBase = mix(armorBase, vec3(0.018, 0.020, 0.028), max(panelSeam * 0.80, subSeam * 0.55));
        // Subtle bevel edge highlight on hard surface armor slopes
        float slopeEdge = smoothstep(0.55, 0.92, abs(N.x) + abs(N.z) - abs(N.y) * 0.5);
        albedo = mix(armorBase, vec3(0.28, 0.31, 0.39), slopeEdge * 0.22);
        rough = mix(0.14, 0.32, plateVar);
        metal = 0.92;

        // Recessed plasma vents & pulsing hexagonal chromatic energy shield traces tinted to boss weakness!
        vec3 weakCol = emissive;
        float ventStripe = smoothstep(0.055, 0.01, abs(fract(vWorldPos.y * 0.72 + 0.25) - 0.5)) * smoothstep(0.35, 0.85, 1.0 - abs(N.y));
        float hexTrace = smoothstep(0.06, 0.008, abs(sin(vWorldPos.x * 2.4 + vWorldPos.z * 1.6)) * abs(sin(vWorldPos.z * 2.4 - vWorldPos.y * 1.8)));
        float shieldFres = pow(max(1.0 - max(dot(N, V), 0.0), 1e-6), 3.4);
        float pulse = 0.78 + 0.22 * sin(t * 4.2);
        emissive = weakCol * (ventStripe * 1.25 + hexTrace * 0.42 * pulse + shieldFres * 0.68);
    }

    if (mode == 3u) {
        // Iridescent optical crystal / mirror glass with dispersion Fresnel & internal sparkle
        float fresnel = pow(max(1.0 - max(dot(N, V), 0.0), 1e-6), 2.4);
        vec3 prismShift = 0.5 + 0.5 * cos(vec3(0.0, 2.1, 4.2) + fresnel * 4.5 + t * 1.4);
        emissive += prismShift * fresnel * 1.15;
        rough = 0.04;
    }

    float lsLen = length(uSunDirIntensity.xyz);
    vec3 Lsun = (lsLen > 1e-5) ? (uSunDirIntensity.xyz / lsLen) : vec3(0.0, 1.0, 0.0);
    vec3 hsVec = Lsun + V;
    float hsLen = length(hsVec);
    vec3 Hsun = (hsLen > 1e-5) ? (hsVec / hsLen) : N;
    float NdotL = max(dot(N, Lsun), 0.0);
    float NdotH = max(dot(N, Hsun), 0.0);

    vec3 F0 = mix(vec3(0.04), albedo, metal);
    vec3 F = F0 + (1.0 - F0) * pow(max(1.0 - max(dot(Hsun, V), 0.0), 1e-6), 5.0);
    float rClamped = max(rough, 0.09);
    float a2 = pow(rClamped * rClamped, 2.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    float D = min(a2 / max(3.14159265 * denom * denom, 1e-4), 32.0);
    vec3 spec = (D * 0.25) * F;

    vec3 ambient = mix(vec3(0.05, 0.06, 0.11), vec3(0.16, 0.22, 0.35), N.y * 0.5 + 0.5) * albedo;
    float rimFresnel = pow(max(1.0 - max(dot(N, V), 0.0), 1e-6), 3.2);
    vec3 rimGlow = (mode == 2u || mode == 3u)
        ? (emissive * rimFresnel * 0.65)
        : ((mode == 8u) ? (vec3(0.45, 0.55, 0.75) * rimFresnel * 0.55 + emissive * rimFresnel * 0.45)
                        : (vec3(0.18, 0.26, 0.42) * rimFresnel * 0.35 * metal));
    vec3 color = ambient + (albedo * (1.0 - metal) * 0.90 + spec) * uSunColor.rgb * NdotL * 1.25 + emissive + rimGlow;

    // Central Solar Heart warm radial illumination
    vec3 toHeart = vec3(0.0, 3.2, 0.0) - vWorldPos;
    float dHeart = length(toHeart);
    vec3 Lh = toHeart / max(dHeart, 0.1);
    float heartAtt = 1.0 / (1.0 + 0.012 * dHeart * dHeart);
    color += vec3(1.0, 0.72, 0.34) * 5.2 * heartAtt * max(dot(N, Lh), 0.18) * (albedo + 0.22);

    // Real-time analytical specular laser reflections across the polished obsidian floor (with fast AABB + distSq culling!)
    int qTier = int(uFeatureFlags.w + 0.5);
    uint maxBeams = (qTier == 0) ? 32u : 96u;
    float maxRange = (qTier == 0) ? 16.0 : 20.0;
    float maxRangeSq = maxRange * maxRange;
    uint nb = min(uBeamCount, maxBeams);
    vec3 beamLight = vec3(0.0);
    for (uint i = 0u; i < nb; ++i) {
        vec4 se = uBeams[i].startEndXZ;
        // Fast AABB reject skips ~80% of beams before segment projection
        if (vWorldPos.x < min(se.x, se.z) - maxRange || vWorldPos.x > max(se.x, se.z) + maxRange ||
            vWorldPos.z < min(se.y, se.w) - maxRange || vWorldPos.z > max(se.y, se.w) + maxRange) {
            continue;
        }
        float distSq = 0.0;
        vec2 closest = ClosestPointOnSeg2DSq(vWorldPos.xz, se.xy, se.zw, distSq);
        if (distSq > maxRangeSq) continue;

        vec4 cp = uBeams[i].colorPower;
        vec3 bPos = vec3(closest.x, 1.55, closest.y);
        vec3 toB = bPos - vWorldPos;
        float d3Sq = dot(toB, toB);
        float d3 = sqrt(max(d3Sq, 1e-4));
        vec3 Lb = toB / max(d3, 0.05);
        float att = 1.0 / (1.0 + 0.22 * d3Sq);
        float diff = max(dot(N, Lb), 0.10);

        vec3 hbVec = Lb + V;
        float hbLen = length(hbVec);
        vec3 Hb = (hbLen > 1e-5) ? (hbVec / hbLen) : N;
        float bNdotH = max(dot(N, Hb), 0.0);
        float bSpec = pow(max(bNdotH, 1e-6), mix(140.0, 14.0, rough)) * (1.85 - rough);

        float pScale = clamp(cp.w * 0.075, 0.35, 2.8);
        beamLight += cp.rgb * pScale * att * (diff * albedo * 1.35 + bSpec * 1.15);
    }
    color += beamLight;

    // Localized glowing reaction nodes on the deck
    uint nr = min(uReactCount, 24u);
    for (uint i = 0u; i < nr; ++i) {
        vec4 rx = uReactions[i].posKindPower;
        float d = length(vWorldPos.xz - rx.xy);
        if (d < 12.0) {
            float pulse = 0.78 + 0.22 * sin(t * 7.5 + float(i));
            vec3 rCol = (rx.z < 0.5) ? vec3(1.0, 0.32, 0.92) : ((rx.z < 1.5) ? vec3(1.0, 0.65, 0.15) : vec3(0.25, 0.95, 1.0));
            color += rCol * exp(-d * 0.42) * 1.55 * pulse;
        }
    }

    // Distant cosmic haze fade
    float camDist = length(vWorldPos - uCameraPosNear.xyz);
    float fog = smoothstep(160.0, 460.0, camDist);
    color = mix(color, vec3(0.012, 0.018, 0.042), fog);

    oHdrColor = vec4(max(color, vec3(0.0)), 1.0);
}
