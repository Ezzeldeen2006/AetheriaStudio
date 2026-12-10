// Cook-Torrance GGX PBR + Procedural Atmospheric Sky + 4-Cascade CSM PCF

const float PI = 3.14159265359;

vec3 SafeNormalize(vec3 v, vec3 fallback) {
    float len2 = dot(v, v);
    return (len2 > 1e-10) ? (v * inversesqrt(len2)) : fallback;
}

float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 1e-6);
}

float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 1e-6);
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return GeometrySchlickGGX(max(dot(N, V), 0.0), roughness) *
           GeometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

vec3 FresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(max(clamp(1.0 - cosTheta, 0.0, 1.0), 1e-6), 5.0);
}

float SkyHash31(vec3 p) {
    p = fract(p * vec3(443.897, 441.423, 437.195));
    p += dot(p, p.yzx + 19.19);
    return fract((p.x + p.y) * p.z);
}

float SkyNoise21(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = fract(sin(dot(i, vec2(127.1, 311.7))) * 43758.5453);
    float b = fract(sin(dot(i + vec2(1.0, 0.0), vec2(127.1, 311.7))) * 43758.5453);
    float c = fract(sin(dot(i + vec2(0.0, 1.0), vec2(127.1, 311.7))) * 43758.5453);
    float d = fract(sin(dot(i + vec2(1.0, 1.0), vec2(127.1, 311.7))) * 43758.5453);
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float SkyCloudFbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += a * SkyNoise21(p);
        p = rot * p * 2.06 + vec2(11.3, 19.7);
        a *= 0.5;
    }
    return v;
}

// Fast analytical sky gradient + Mie sun glow WITHOUT hard sun disc (for aerial fog / ocean horizon)
vec3 EvaluateFogSky(vec3 dir, vec3 sunDir, vec3 zenith, vec3 horizon, vec3 ground) {
    float h = clamp(dir.y, -1.0, 1.0);
    vec3 sky = (h >= 0.0)
        ? mix(horizon, zenith, pow(max(h, 1e-6), 0.55))
        : mix(horizon * 0.55, ground, clamp(-h * 3.0, 0.0, 1.0));

    float sunCos = max(dot(dir, sunDir), 0.0);
    float sunHeight = smoothstep(-0.1, 0.25, sunDir.y);
    vec3 sunTint = mix(vec3(1.0, 0.38, 0.14), vec3(1.0, 0.95, 0.86), sunHeight);

    float sunGlow = pow(max(sunCos, 1e-6), 14.0) * 0.42 + pow(max(sunCos, 1e-6), 64.0) * 0.48;
    sky += sunTint * sunGlow * max(sunHeight, 0.12);
    return sky;
}

// Fast analytical sky gradient + sun glow + sun disc
vec3 EvaluateSkyGradient(vec3 dir, vec3 sunDir, vec3 zenith, vec3 horizon, vec3 ground) {
    float h = clamp(dir.y, -1.0, 1.0);
    vec3 sky = (h >= 0.0)
        ? mix(horizon, zenith, pow(max(h, 1e-6), 0.55))
        : mix(horizon * 0.55, ground, clamp(-h * 3.0, 0.0, 1.0));

    float sunCos = max(dot(dir, sunDir), 0.0);
    float sunHeight = smoothstep(-0.1, 0.25, sunDir.y);
    vec3 sunTint = mix(vec3(1.0, 0.38, 0.14), vec3(1.0, 0.95, 0.86), sunHeight);

    float sunGlow = pow(max(sunCos, 1e-6), 16.0) * 0.45 + pow(max(sunCos, 1e-6), 128.0) * 1.4;
    float sunDisc = smoothstep(0.9988, 0.9996, sunCos) * 18.0;
    sky += sunTint * (sunGlow + sunDisc) * max(sunHeight, 0.12);
    return sky;
}

vec3 EvaluateProceduralSky(vec3 dir, vec3 sunDir, vec3 zenith, vec3 horizon, vec3 ground) {
    vec3 sky = EvaluateSkyGradient(dir, sunDir, zenith, horizon, ground);

    float sunCos = max(dot(dir, sunDir), 0.0);
    float sunHeight = smoothstep(-0.1, 0.25, sunDir.y);
    float nightFactor = smoothstep(0.06, -0.10, sunDir.y);

    // 1. Crisp Night Starfield + Warm Galactic Milky Way Band
    if (nightFactor > 0.01 && dir.y > 0.02) {
        vec3 starCell = floor(dir * 260.0);
        float rnd = SkyHash31(starCell);
        if (rnd > 0.992) {
            float bright = pow((rnd - 0.992) / 0.008, 2.0);
            vec3 starCol = mix(vec3(0.75, 0.85, 1.0), vec3(1.0, 0.88, 0.70), fract(rnd * 97.0));
            sky += starCol * bright * 2.4 * nightFactor * smoothstep(0.02, 0.16, dir.y);
        }
        float mwBand = exp(-pow((dir.y * 0.65 - dir.x * 0.45 - 0.12) * 3.8, 2.0));
        float mwCloud = SkyCloudFbm(dir.xz * 4.5 + vec2(3.1));
        sky += vec3(0.055, 0.070, 0.125) * mwBand * mwCloud * nightFactor;
    }

    // 1b. Orbital Prism Foundry Megastructure Ring arcing high across Veridia's sky (connects PRIMORDIA <-> HELIOCLAST!)
    if (dir.y > 0.04) {
        vec3 ringAxis = normalize(vec3(0.28, 0.90, -0.34));
        float planeDist = abs(dot(dir, ringAxis) - 0.18);
        float ringCore  = smoothstep(0.0115, 0.0022, planeDist);
        float ringGlow  = smoothstep(0.042, 0.004, planeDist) * 0.28;
        float ringMask  = (ringCore + ringGlow) * smoothstep(0.04, 0.22, dir.y);
        if (ringMask > 0.002) {
            float segAng = atan(dir.z, dir.x);
            float pylon = smoothstep(0.94, 0.995, abs(sin(segAng * 18.0)));
            vec3 ringCol = mix(vec3(0.26, 0.78, 0.96), vec3(1.0, 0.84, 0.48), 0.35 + 0.65 * pylon);
            float vis = mix(0.28, 1.05, nightFactor) + 0.22 * pow(sunCos, 6.0);
            sky += ringCol * ringMask * vis;
        }
    }

    // 2. Sunlit 3D-Projected Volumetric Cumulus Cloud Deck (reflected in Water & IBL!)
    if (dir.y > 0.025) {
        vec2 cloudUv = dir.xz / (dir.y + 0.14) * 1.15;
        float warp = SkyCloudFbm(cloudUv * 0.55 + vec2(4.2, -1.8));
        float dens = SkyCloudFbm(cloudUv + vec2(warp * 0.85));
        float cloudAlpha = smoothstep(0.47, 0.78, dens) * smoothstep(0.025, 0.18, dir.y) * (1.0 - nightFactor * 0.72);
        if (cloudAlpha > 0.005) {
            vec2 sunStep = normalize(sunDir.xz + vec2(1e-4)) * 0.18;
            float densSun = SkyCloudFbm(cloudUv + sunStep + vec2(warp * 0.85));
            float selfShade = clamp(1.0 - (densSun - dens) * 3.8, 0.25, 1.0);
            float silverLining = pow(sunCos, 10.0) * 0.85 * sunHeight;
            vec3 cloudDark = mix(horizon * 0.55, vec3(0.16, 0.20, 0.30), 0.45);
            vec3 cloudLit  = mix(vec3(1.0, 0.55, 0.28), vec3(1.0, 0.98, 0.94), sunHeight) * (0.65 + 0.65 * selfShade + silverLining);
            vec3 cloudCol  = mix(cloudDark, cloudLit, selfShade);
            sky = mix(sky, cloudCol, cloudAlpha * 0.82);
        }
    }

    return sky;
}

int SelectCascadeIndex(float viewDepth, vec4 cascadeSplits) {
    if (viewDepth < cascadeSplits.x) return 0;
    if (viewDepth < cascadeSplits.y) return 1;
    if (viewDepth < cascadeSplits.z) return 2;
    return 3;
}

float SampleCsmVisibility(
    sampler2DArrayShadow csmArray,
    vec3 worldPos,
    vec3 normal,
    vec3 sunDir,
    float viewDepth,
    mat4 lightSpaceMatrices[CSM_CASCADE_COUNT],
    vec4 cascadeSplits,
    float biasBase,
    float slopeBias,
    out int outCascade) {
    outCascade = SelectCascadeIndex(viewDepth, cascadeSplits);

    // Normal offset reduces shadow acne on curved volcanic slopes
    float cascadeScale = 1.0 + float(outCascade) * 0.9;
    vec3 biasedWorld = worldPos + normal * (0.08 * cascadeScale);
    vec4 lightClip = lightSpaceMatrices[outCascade] * vec4(biasedWorld, 1.0);
    vec3 proj = lightClip.xyz / lightClip.w;

    // XY in [-1, 1] -> [0, 1]; Z is already in [0, 1] under glm::orthoRH_ZO
    vec2 uv = proj.xy * 0.5 + 0.5;
    float currentDepth = proj.z;

    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || currentDepth < 0.0 || currentDepth > 1.0) {
        return 1.0;
    }

    float NdotL = max(dot(normal, sunDir), 0.0);
    // Keep Z-bias tight on 32F depth to avoid peter-panning on far cascades (normal offset handles acne)
    float depthScale = 1.0 + float(outCascade) * 0.35;
    float bias = max(slopeBias * (1.0 - NdotL), biasBase) * depthScale;
    float compareDepth = currentDepth - bias;

    vec2 texelSize = 1.0 / vec2(textureSize(csmArray, 0).xy);
    // Quality-adaptive hardware PCF: 3x3 (9-tap) on High/Ultra, crisp 2x2 (4-tap) on Low/Medium (2.25x faster!)
    if (uFeatureFlags.w < 1.5) {
        vec2 h = texelSize * 0.65;
        float visibility = 0.0;
        visibility += texture(csmArray, vec4(uv + vec2(-h.x, -h.y), float(outCascade), compareDepth));
        visibility += texture(csmArray, vec4(uv + vec2( h.x, -h.y), float(outCascade), compareDepth));
        visibility += texture(csmArray, vec4(uv + vec2(-h.x,  h.y), float(outCascade), compareDepth));
        visibility += texture(csmArray, vec4(uv + vec2( h.x,  h.y), float(outCascade), compareDepth));
        return visibility * 0.25;
    }
    float visibility = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 offset = vec2(float(x), float(y)) * texelSize;
            visibility += texture(csmArray, vec4(uv + offset, float(outCascade), compareDepth));
        }
    }
    return visibility / 9.0;
}
