#version 460 core

#include "common/types.glsl"

struct Particle {
    vec4 posLife;     // xyz = worldPos, w = life remaining
    vec4 velMaxLife;  // xyz = velocity, w = maxLife
    vec4 colorSize;   // rgb = color/emission, w = baseSize
    vec4 typeDrag;    // x = kind(0=steam,1=ember,2=spray,3=breath,4=fire), y = drag, z = gravity, w = seed
};

layout(std430, binding = SSBO_PARTICLES) readonly buffer ParticleBuffer {
    Particle uParticles[];
};

out vec2 vQuadUv;
out vec3 vColor;
out float vLifeFrac;
out float vKind;
out float vSeed;
out float vEyeDepth;

const vec2 kQuadPos[4] = vec2[4](
    vec2(-1.0, -1.0),
    vec2( 1.0, -1.0),
    vec2(-1.0,  1.0),
    vec2( 1.0,  1.0)
);

void main() {
    Particle p = uParticles[gl_InstanceID];
    float life = p.posLife.w;
    if (!(life > 0.001)) {
        // Cull dead particles cleanly outside clip volume
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        vQuadUv = vec2(0.0);
        vColor = vec3(0.0);
        vLifeFrac = 0.0;
        vKind = 0.0;
        vSeed = 0.0;
        vEyeDepth = 1.0;
        return;
    }

    float maxLife  = max(p.velMaxLife.w, 0.05);
    float ageFrac  = clamp(1.0 - life / maxLife, 0.0, 1.0);
    float kind     = p.typeDrag.x;
    float baseSize = p.colorSize.w;

    // Steam & ash billows grow dramatically as they rise; embers shrink; spray puffs lightly
    float size = baseSize;
    if (kind < 0.5) {
        size = baseSize * (0.55 + ageFrac * 2.15);
    } else if (kind < 1.5) {
        size = baseSize * (1.0 - ageFrac * 0.65);
    } else if (kind < 2.5) {
        size = baseSize * (0.75 + ageFrac * 1.10);
    } else {
        size = baseSize * (0.65 + ageFrac * 0.95);
    }

    vec2 corner = kQuadPos[gl_VertexID];
    float rot = p.typeDrag.w * 6.2831 + ageFrac * ((kind < 0.5) ? 1.4 : 0.2);
    float cr = cos(rot), sr = sin(rot);
    vec2 rCorner = vec2(corner.x * cr - corner.y * sr, corner.x * sr + corner.y * cr);

    vec3 camRight = vec3(uView[0][0], uView[1][0], uView[2][0]);
    vec3 camUp    = vec3(uView[0][1], uView[1][1], uView[2][1]);
    vec3 worldPos = p.posLife.xyz + (camRight * rCorner.x + camUp * rCorner.y) * size;

    vec4 viewPos = uView * vec4(worldPos, 1.0);
    vEyeDepth    = -viewPos.z;
    vQuadUv      = corner;
    vColor       = p.colorSize.rgb;
    vLifeFrac    = ageFrac;
    vKind        = kind;
    vSeed        = p.typeDrag.w;
    gl_Position  = uProj * viewPos;
}
