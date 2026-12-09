#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColorSize;
layout(location = 2) in vec2 aUv;

out vec4 vColorSize;
out vec2 vUv;

void main() {
    vColorSize = aColorSize;
    vUv = aUv;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
