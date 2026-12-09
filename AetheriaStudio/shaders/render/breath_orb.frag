#version 460 core

#include "common/types.glsl"

in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec3 vLocalPos;

layout(location = 0) out vec4 oHdrColor;

void main() {
    float t = uViewportFarTime.w;
    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCameraPosNear.xyz - vWorldPos);
    float ndotv = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = pow(1.0 - ndotv, 2.6);

    // uBaseColorRough.rgb = primary element color, .w = fill fraction [0..1]
    // uEmissiveMetal.rgb  = secondary swirl glow, .w = materialId (0=empty,1=sand,2=water,3=lava)
    float fill = clamp(uBaseColorRough.w, 0.0, 1.0);
    int mat    = int(uEmissiveMetal.w + 0.5);

    float swirl = sin(vLocalPos.x * 7.0 + t * 3.2) * cos(vLocalPos.y * 6.0 - t * 2.6) * sin(vLocalPos.z * 7.0 + t * 2.1);
    float bands = 0.5 + 0.5 * swirl;

    vec3 coreCol = uBaseColorRough.rgb;
    vec3 rimCol  = uEmissiveMetal.rgb;

    vec3 L = normalize(uSunDirIntensity.xyz);
    float ndl = max(dot(N, L), 0.0);
    float shadowHem = 0.26 + 0.86 * ndl;
    float grain = sin(vLocalPos.x * 18.0 + vLocalPos.z * 14.0) * cos(vLocalPos.y * 16.0 - t * 2.0) * 0.5 + 0.5;

    vec3 col;
    float alpha;
    if (mat == 0 || fill < 0.02) {
        // Sleek dark-titanium sci-fi Geo-Core chassis with blazing HDR neon Fresnel rim & energy veins!
        vec3 H = normalize(V + L);
        float spec = pow(max(dot(N, H), 0.0), 40.0) * 1.65;
        vec3 obsidianArmor = vec3(0.035, 0.045, 0.065) * (0.45 + 0.95 * ndl) + coreCol * 0.22 * (0.35 + 0.65 * ndl);
        float vein = smoothstep(0.58, 0.88, bands);
        col = obsidianArmor + coreCol * vein * 1.25 + rimCol * pow(fresnel, 1.35) * 1.95 + (rimCol + vec3(0.4)) * spec * 0.75;
        alpha = clamp(0.84 + fresnel * 0.16, 0.84, 0.99);
    } else if (mat == 1) {
        // Sculpted 3D swirling golden desert sand globe (clear sunlit vs shadowed hemisphere!)
        vec3 baseSand = mix(vec3(0.44, 0.31, 0.14), vec3(0.76, 0.58, 0.26), bands * 0.65 + grain * 0.35);
        col = baseSand * shadowHem + vec3(0.88, 0.66, 0.28) * fresnel * 0.75;
        alpha = 0.96;
    } else if (mat == 2) {
        // Glossy deep sapphire-turquoise water globe with crisp specular highlight
        vec3 H = normalize(V + L);
        float spec = pow(max(dot(N, H), 0.0), 48.0) * 1.4;
        col = mix(vec3(0.02, 0.18, 0.38), vec3(0.10, 0.62, 0.85), bands * 0.55 + fresnel * 0.75) * shadowHem;
        col += vec3(0.38, 1.15, 1.45) * pow(fresnel, 1.8) + vec3(1.2) * spec;
        alpha = clamp(0.74 + fresnel * 0.24, 0.72, 0.96);
    } else if (mat == 4) {
        // Rich mossy Fertile Soil sphere with emerald life veins
        float moss = smoothstep(0.35, 0.72, bands);
        col = mix(vec3(0.16, 0.11, 0.06), vec3(0.14, 0.46, 0.15), moss) * shadowHem + vec3(0.35, 0.95, 0.38) * fresnel * 0.65;
        alpha = 0.96;
    } else {
        // Dark volcanic rock crust with blazing molten magma veins!
        float crust = smoothstep(0.34, 0.74, bands);
        col = mix(vec3(0.07, 0.04, 0.04) * shadowHem, vec3(3.4, 0.85, 0.08), crust) + vec3(2.4, 0.55, 0.05) * fresnel * 0.6;
        alpha = 0.98;
    }

    oHdrColor = vec4(col, alpha);
}
