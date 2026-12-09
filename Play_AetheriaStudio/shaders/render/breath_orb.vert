#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec3 vLocalPos;

void main() {
    float t = uViewportFarTime.w;
    // Dramatic churning displacement on organic Plasma Orb; crisp pulsing facets on geometric Geo-Core chassis
    float rigid = clamp(aColorData.a, 0.0, 1.0);
    float w1 = sin(aPosition.x * 5.2 + t * 5.4) * cos(aPosition.y * 4.8 - t * 4.2) * sin(aPosition.z * 5.0 + t * 3.7);
    float w2 = sin(aPosition.y * 9.0 - t * 6.8 + aPosition.x * 4.0) * 0.35;
    float ripple = 1.0 + mix(0.14, 0.02, rigid) * (w1 + w2);
    vec3 grad = vec3(
        cos(aPosition.x * 5.2 + t * 5.4) * 0.72 + cos(aPosition.y * 9.0 - t * 6.8 + aPosition.x * 4.0) * 0.20,
        -sin(aPosition.y * 4.8 - t * 4.2) * 0.65 + cos(aPosition.y * 9.0 - t * 6.8 + aPosition.x * 4.0) * 0.44,
        cos(aPosition.z * 5.0 + t * 3.7) * 0.70
    ) * mix(0.22, 0.03, rigid);
    vec4 wp = uModel * vec4(aPosition * ripple, 1.0);
    vWorldPos = wp.xyz;
    vWorldNormal = normalize(mat3(uModel) * normalize(aNormal - grad));
    vLocalPos = normalize(aPosition);
    gl_Position = uViewProj * wp;
}
