#version 460 core

#include "common/types.glsl"

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColorPower; // rgb = color, a = power
layout(location = 2) in vec2 aUv;

out vec4 vColorPower;
out vec2 vUv;

void main() {
    vColorPower = aColorPower;
    vUv = aUv;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
