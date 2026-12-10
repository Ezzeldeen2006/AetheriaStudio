#version 460 core

#include "common/types.glsl"
#include "common/pbr.glsl"

layout(binding = TEX_G_ALBEDO)        uniform sampler2D uGAlbedo;
layout(binding = TEX_G_NORMAL)        uniform sampler2D uGNormal;
layout(binding = TEX_G_EMISSIVE)      uniform sampler2D uGEmissive;
layout(binding = TEX_G_DEPTH)         uniform sampler2D uGDepth;
layout(binding = TEX_CSM_ARRAY)       uniform sampler2DArrayShadow uCsmArray;
layout(binding = TEX_IRRADIANCE_CUBE) uniform samplerCube uIrradianceCube;
layout(binding = TEX_PREFILTER_CUBE)  uniform samplerCube uPrefilterCube;
layout(binding = TEX_BRDF_LUT)        uniform sampler2D uBrdfLut;
layout(binding = TEX_GTAO)            uniform sampler2D uGtaoTex;
layout(binding = TEX_LAVA_HT)         uniform sampler2D uLavaHT;
layout(binding = TEX_OBSIDIAN)        uniform sampler2D uObsidian;

in vec2 vUv;
layout(location = 0) out vec4 oHdrColor;

vec3 ReconstructWorldPos(vec2 uv, float ndcDepth) {
    vec4 clipPos = vec4(uv * 2.0 - 1.0, ndcDepth, 1.0);
    vec4 worldPos = uInvViewProj * clipPos;
    return worldPos.xyz / worldPos.w;
}

vec3 FresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness) {
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(max(clamp(1.0 - cosTheta, 0.0, 1.0), 1e-6), 5.0);
}

// Wide-radius lava & magma thermal bounce light illuminating surrounding cliffs, huts, and night valleys!
vec3 EvaluateLavaBounceLight(vec3 worldPos, vec3 N) {
    float worldSize = uFluidGrid.y;
    vec2 uv = (worldPos.xz + vec2(worldSize * 0.5)) / max(worldSize, 1.0);
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) return vec3(0.0);

    const vec2 ring[8] = vec2[8](
        vec2( 1.0,  0.0), vec2(-1.0,  0.0), vec2( 0.0,  1.0), vec2( 0.0, -1.0),
        vec2( 0.7,  0.7), vec2(-0.7,  0.7), vec2( 0.7, -0.7), vec2(-0.7, -0.7)
    );
    int tapCount = (uFeatureFlags.w < 1.5) ? 4 : 8;
    float tapNorm = (tapCount == 4) ? 2.0 : 1.0;
    float radUv = 14.0 / max(worldSize, 1.0);
    // Attenuate vertical bounce gently on towering peaks far above low lava flows
    float elevAtten = 1.0 - smoothstep(42.0, 88.0, worldPos.y - uGroundAmbient.w) * 0.55;
    vec3 bounce = vec3(0.0);
    for (int i = 0; i < tapCount; ++i) {
        vec2 suv = clamp(uv + ring[i] * radUv, vec2(0.0), vec2(1.0));
        vec2 lt = texture(uLavaHT, suv).rg;
        vec2 ob = texture(uObsidian, suv).rg;
        float glow = clamp(smoothstep(0.02, 0.6, lt.r) * clamp((lt.g - 500.0) / 700.0, 0.0, 1.0) + ob.r * ob.g * 0.45, 0.0, 1.5);
        if (glow > 0.01) {
            vec3 dirToLava = SafeNormalize(vec3(ring[i].x, 0.12, ring[i].y), vec3(0.0, 1.0, 0.0));
            float ndl = max(dot(N, dirToLava), 0.18);
            bounce += vec3(1.0, 0.32, 0.05) * glow * ndl;
        }
    }
    return bounce * 0.48 * tapNorm * elevAtten;
}

// Procedural branching sky lightning bolt + sheet cloud illumination during storms!
vec3 EvaluateStormLightningSky(vec3 rayDir, float flash, float boltAz) {
    if (flash <= 0.01 || rayDir.y < 0.02) return vec3(0.0);
    float az = atan(rayDir.z, rayDir.x);
    float dAz = atan(sin(az - boltAz), cos(az - boltAz));
    float elev = clamp(rayDir.y, 0.02, 0.95);

    // Multi-frequency jagged lightning zigzag displacement
    float zig = sin(elev * 36.0 + boltAz * 7.0) * 0.018
              + sin(elev * 94.0 - boltAz * 13.0) * 0.0085
              + sin(elev * 210.0 + boltAz * 23.0) * 0.0035;
    float distMain = abs(dAz - zig);
    float boltCore = exp(-distMain * 260.0) * smoothstep(0.03, 0.14, elev) * (1.0 - smoothstep(0.55, 0.82, elev));
    float boltHalo = exp(-distMain * 28.0) * smoothstep(0.02, 0.18, elev) * (1.0 - smoothstep(0.50, 0.88, elev));

    // Forked secondary branch splitting off mid-sky
    float forkZig = zig + (0.42 - elev) * 0.16 + sin(elev * 130.0) * 0.007;
    float distFork = abs(dAz - forkZig);
    float forkBolt = exp(-distFork * 300.0) * smoothstep(0.14, 0.24, elev) * (1.0 - smoothstep(0.38, 0.46, elev));

    // Wide cloud-sheet scatter behind the bolt
    float cloudSheet = exp(-dAz * dAz * 2.4) * smoothstep(0.04, 0.45, elev) * 0.65;
    vec3 boltCol = vec3(0.76, 0.88, 1.35) * (boltCore * 7.5 + forkBolt * 4.5 + boltHalo * 1.15 + cloudSheet);
    return boltCol * flash;
}

void main() {
    float ndcDepth = texture(uGDepth, vUv).r;
    vec3 sunDir = normalize(uSunDirIntensity.xyz);
    float sunIntensity = uSunDirIntensity.w;
    float stormFlash = clamp(uPostCinematicFx.z, 0.0, 1.0);
    float stormAz    = uPostCinematicFx.w;

    // Sky background where Reversed-Z depth equals clear value 0.0
    if (ndcDepth <= 1e-6) {
        vec3 farWorld = ReconstructWorldPos(vUv, 0.0005);
        vec3 rayDir = normalize(farWorld - uCameraPosNear.xyz);
        vec3 sky = EvaluateProceduralSky(rayDir, sunDir, uSkyZenith.rgb, uSkyHorizon.rgb, uGroundAmbient.rgb);
        sky += EvaluateStormLightningSky(rayDir, stormFlash, stormAz);
        oHdrColor = vec4(sky, 1.0);
        return;
    }

    vec4 albedoRough   = texture(uGAlbedo, vUv);
    vec4 normalMetal   = texture(uGNormal, vUv);
    vec4 emissiveFlags = texture(uGEmissive, vUv);

    vec3 albedo     = albedoRough.rgb;
    float roughness = clamp(albedoRough.a, 0.04, 1.0);
    vec3 N          = SafeNormalize(normalMetal.rgb, vec3(0.0, 1.0, 0.0));
    float metallic  = clamp(normalMetal.a, 0.0, 1.0);
    vec3 emissive   = emissiveFlags.rgb;

    vec3 worldPos = ReconstructWorldPos(vUv, ndcDepth);
    vec3 V = SafeNormalize(uCameraPosNear.xyz - worldPos, vec3(0.0, 1.0, 0.0));
    vec3 L = sunDir;
    vec3 H = SafeNormalize(V + L, N);

    float viewDepth = -(uView * vec4(worldPos, 1.0)).z;
    int cascadeIdx = 0;
    float shadow = 1.0;
    if (uSunColor.w > 0.5) {
        shadow = SampleCsmVisibility(
            uCsmArray, worldPos, N, L, viewDepth,
            uLightSpaceMatrices, uCascadeSplits, uSkyZenith.w, uSkyHorizon.w, cascadeIdx);
    }

    // Cook-Torrance GGX Direct Sun Light
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float NdotV = max(dot(N, V), 0.001);
    float NdotL = max(dot(N, L), 0.0);

    float NDF = DistributionGGX(N, H, roughness);
    float G   = GeometrySmith(N, V, L, roughness);
    vec3 F    = FresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 specular = (NDF * G * F) / max(4.0 * NdotV * NdotL, 1e-5);

    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    float sunAbove = smoothstep(-0.08, 0.14, L.y);
    vec3 sunRad = uSunColor.rgb * sunIntensity * sunAbove * 1.10;
    vec3 directLo = (kD * albedo / PI + specular) * sunRad * NdotL * shadow;

    // Split-Sum Compute IBL + Crisp Screen-Space GTAO contact occlusion
    float ao = (uFeatureFlags.y > 0.5) ? pow(clamp(texture(uGtaoTex, vUv).r, 0.05, 1.0), 1.35) : 1.0;
    vec3 ambient = vec3(0.0);
    if (uFeatureFlags.x > 0.5) {
        vec3 F_ibl = FresnelSchlickRoughness(NdotV, F0, roughness);
        vec3 kD_ibl = (1.0 - F_ibl) * (1.0 - metallic);
        vec3 irradiance = texture(uIrradianceCube, N).rgb;
        vec3 diffuseIbl = irradiance * albedo;

        vec3 R = reflect(-V, N);
        vec3 prefiltered = textureLod(uPrefilterCube, R, roughness * 4.0).rgb;
        vec2 brdf = texture(uBrdfLut, vec2(NdotV, roughness)).rg;
        vec3 specIbl = prefiltered * (F_ibl * brdf.x + brdf.y);

        ambient = (kD_ibl * diffuseIbl * 0.38 + specIbl * 0.68) * ao;
    } else {
        vec3 hemi = mix(uGroundAmbient.rgb, mix(uSkyHorizon.rgb, uSkyZenith.rgb, 0.45), N.y * 0.5 + 0.5);
        ambient = (1.0 - metallic) * albedo * hemi * 0.46 * ao;
    }

    // Dynamic molten lava environmental glow (skip beyond 520m fog distance!)
    float dist = length(worldPos - uCameraPosNear.xyz);
    vec3 lavaGlow = (dist < 520.0) ? (EvaluateLavaBounceLight(worldPos, N) * albedo) : vec3(0.0);

    // Real-time directional storm lightning illumination across terrain & wet volcanic cliffs
    vec3 lightningLo = vec3(0.0);
    if (stormFlash > 0.01) {
        vec3 boltDir = normalize(vec3(cos(stormAz), 0.72, sin(stormAz)));
        float bNdl = max(dot(N, boltDir), 0.14);
        vec3 bH = SafeNormalize(V + boltDir, N);
        float bSpec = DistributionGGX(N, bH, max(roughness, 0.16)) * 0.16;
        lightningLo = vec3(0.55, 0.74, 1.15) * stormFlash * ((albedo / PI) * 1.45 + vec3(bSpec)) * bNdl;
    }

    vec3 color = directLo + ambient + lavaGlow + lightningLo + emissive;

    // Smooth horizon aerial perspective (matches water horizon seamlessly without sun-disc smear)
    float fogFactor = 1.0 - exp(-pow(max(dist - 420.0, 0.0) * 0.00058, 1.55));
    vec3 rayDir = SafeNormalize(worldPos - uCameraPosNear.xyz, vec3(0.0, 0.0, 1.0));
    vec3 fogColor = EvaluateFogSky(vec3(rayDir.x, max(rayDir.y, 0.015), rayDir.z), L,
                                   uSkyZenith.rgb, uSkyHorizon.rgb, uGroundAmbient.rgb);
    color = mix(color, fogColor, clamp(fogFactor, 0.0, 1.0));

    oHdrColor = vec4(max(color, vec3(0.0)), 1.0);
}
