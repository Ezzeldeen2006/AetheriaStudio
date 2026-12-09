#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData;

struct InstanceData {
    mat4 model;
    vec4 boundsSphere;
    vec4 colorParams;
    uvec4 meta;
};

layout(std430, binding = SSBO_INSTANCES) readonly buffer InstanceBuffer {
    InstanceData uInstances[];
};

layout(std430, binding = SSBO_VISIBLE_INDICES) readonly buffer VisibleBuffer {
    uint uVisibleIndices[];
};

layout(binding = TEX_BEDROCK_H)    uniform sampler2D uBedrockH;
layout(binding = TEX_SAND_H)       uniform sampler2D uSandH;
layout(binding = TEX_VEG_FIRE_WET) uniform sampler2D uVegFireWet;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec4 vColorData;
flat out uint vEntityId;
flat out uint vMatMode;

void main() {
    uint instIdx = uVisibleIndices[gl_BaseInstance + gl_InstanceID];
    InstanceData inst = uInstances[instIdx];

    vec3 localPos = aPosition;
    float t = uViewportFarTime.w;

    // Gentle tropical island breeze sway on palm fronds and bushes (aColorData.a > 0.5)
    if (inst.meta.z == 1u && aColorData.a > 0.5) {
        float phase = inst.boundsSphere.x * 0.17 + inst.boundsSphere.z * 0.23 + t * 2.1;
        float sway = sin(phase) * 0.22 * clamp(localPos.y * 0.18, 0.0, 1.0);
        localPos.x += sway;
        localPos.z += cos(phase * 0.8) * 0.14 * clamp(localPos.y * 0.18, 0.0, 1.0);
    }

    // Track live GPU terrain height (Bedrock + Sand) so trees/rocks follow sculpted dunes & obsidian!
    vec2 baseXZ = inst.model[3].xz;
    vec2 simUv = (baseXZ + vec2(uFluidGrid.y * 0.5)) / max(uFluidGrid.y, 1.0);
    float liveGroundY = texture(uBedrockH, simUv).r + texture(uSandH, simUv).r;
    vec4 vegState = texture(uVegFireWet, simUv);

    // Wither / scorch foliage gracefully when wildfire burns nearby, and hide foliage submerged under seaLevel
    vec3 tint = aColorData.rgb * inst.colorParams.rgb;
    float scaleMod = 1.0;
    if (inst.meta.z == 1u) {
        float scorch = clamp(vegState.a, 0.0, 1.0);
        tint = mix(tint, vec3(0.08, 0.06, 0.05), scorch * 0.85);
        scaleMod = mix(1.0, 0.65, scorch * 0.5);
        float dryMask = smoothstep(uFluidGrid.w - 0.05, uFluidGrid.w + 0.45, liveGroundY);
        scaleMod *= dryMask;
    }

    mat4 model = inst.model;
    model[3].y = liveGroundY - ((inst.meta.x == 2u) ? 0.55 : 0.16);

    vec4 worldPos = model * vec4(localPos * scaleMod, 1.0);
    vWorldPos = worldPos.xyz;
    vWorldNormal = normalize(mat3(model) * aNormal);
    vColorData = vec4(tint, 0.0); // foliage is non-emissive
    vEntityId = inst.meta.y;
    vMatMode = 3u; // MDI prop shading mode
    gl_Position = uViewProj * worldPos;
}
