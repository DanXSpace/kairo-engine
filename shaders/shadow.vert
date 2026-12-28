#version 300 es
layout(location=0) in vec3 position;
layout(location=3) in vec4 inst_m0;
layout(location=4) in vec4 inst_m1;
layout(location=5) in vec4 inst_m2;
layout(location=6) in vec4 inst_m3;
uniform mat4 lightVp, model;
layout(location=2) in vec3 tint;
out vec2 uv;
uniform int instanced;
layout(location=7) in vec4 inst_cm;
#include "skinning.glsl"
void main() {
    mat4 M = instanced != 0 ? mat4(inst_m0, inst_m1, inst_m2, inst_m3) : model;
    int role;
    applySkin(M, role);
    uv = tint.xy;
    gl_Position = lightVp * M * vec4(position, 1.0);
}
