#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec4 vColorData;
flat out uint vEntityId;
flat out uint vMatMode;

void main() {
    vec4 worldPos = uModel * vec4(aPosition, 1.0);
    vWorldPos    = worldPos.xyz;
    vWorldNormal = normalize(mat3(transpose(inverse(uModel))) * aNormal);
    vColorData   = aColorData;
    vEntityId    = uEntityFlags.x;
    vMatMode     = uEntityFlags.y;
    gl_Position  = uViewProj * worldPos;
}
