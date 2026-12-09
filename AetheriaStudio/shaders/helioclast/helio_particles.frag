#version 460 core

in vec4 vColorSize;
in vec2 vUv;
out vec4 oHdrColor;

void main() {
    float r2 = dot(vUv, vUv);
    if (r2 >= 1.0) discard;
    float glow = exp(-r2 * 4.2) * (1.0 - r2);
    oHdrColor = vec4(vColorSize.rgb * (2.6 * glow), vColorSize.a * glow);
}
