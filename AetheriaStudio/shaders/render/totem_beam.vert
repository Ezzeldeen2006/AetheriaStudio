#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColorData;

out vec3 vLocalPos;
out vec3 vWorldPos;
out vec3 vWorldNormal;

void main() {
    vLocalPos    = aPosition;
    vec4 wp      = uModel * vec4(aPosition, 1.0);
    vWorldPos    = wp.xyz;
    vWorldNormal = normalize(mat3(uModel) * aNormal);
    gl_Position  = uViewProj * wp;
}
