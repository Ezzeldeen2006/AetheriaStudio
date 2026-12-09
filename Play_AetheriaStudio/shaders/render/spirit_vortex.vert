#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData; // x = u [0..1], y = v [0..1]

out vec2 vUv;
out vec3 vWorldPos;
out float vHeightFrac;

void main() {
    float t = uViewportFarTime.w;
    float u = aColorData.x;
    float v = aColorData.y;

    // uEntityFlags.z: 1 = Inhale Swirling Vortex Funnel, 2 = Exhale Pouring Column
    uint mode = uEntityFlags.z;
    vec3 p = aPosition;

    if (mode == 1u) {
        // Helical twist tightening upward from ground footprint into Spirit Orb
        float twist = v * 9.5 - t * 8.5;
        float c = cos(twist), s = sin(twist);
        p.xz = mat2(c, -s, s, c) * p.xz;
        float pulse = 1.0 + 0.12 * sin(v * 14.0 - t * 11.0);
        p.xz *= pulse;
    } else if (mode == 2u) {
        // Thick cascading pouring column flaring slightly near ground impact
        float radius = mix(0.45, 0.24, v) + 0.06 * sin(v * 16.0 + t * 14.0);
        vec2 dir = normalize(p.xz + vec2(1e-5));
        p.xz = dir * radius;
    }

    vec4 wp = uModel * vec4(p, 1.0);
    vWorldPos = wp.xyz;
    vUv = vec2(u, v);
    vHeightFrac = v;
    gl_Position = uViewProj * wp;
}
