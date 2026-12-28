#version 450

layout(location = 0) in vec3 position;
layout(location = 3) in vec4 inst_m0;
layout(location = 4) in vec4 inst_m1;
layout(location = 5) in vec4 inst_m2;
layout(location = 6) in vec4 inst_m3;

layout(std140, set = 1, binding = 0) uniform ShadowVertUBO {
    mat4 lightVp;
    mat4 model;
    ivec4 flags; // x = instanced
} ubo;

void main() {
    mat4 M = ubo.flags.x != 0 ? mat4(inst_m0, inst_m1, inst_m2, inst_m3) : ubo.model;
    vec4 clip = ubo.lightVp * M * vec4(position, 1.0);
    clip.z = clip.z * 0.5 + clip.w * 0.5;
    gl_Position = clip;
}
