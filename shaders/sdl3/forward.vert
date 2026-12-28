#version 450

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec3 tint;
layout(location = 3) in vec4 inst_m0;
layout(location = 4) in vec4 inst_m1;
layout(location = 5) in vec4 inst_m2;
layout(location = 6) in vec4 inst_m3;
layout(location = 7) in vec4 inst_cm;

layout(std140, set = 1, binding = 0) uniform ForwardVertUBO {
    mat4 model;
    mat4 vp;
    mat4 lightVp;
    vec4 color;
    ivec4 flags; // x = mode, y = instanced
} ubo;

layout(location = 0) out vec3 albedo;
layout(location = 1) out vec3 world;
layout(location = 2) out vec3 surface;
layout(location = 3) out vec3 local;
layout(location = 4) out vec3 v_color;
layout(location = 5) out vec4 v_shadow;
layout(location = 6) flat out int v_mode;

void main() {
    mat4 M = ubo.flags.y != 0 ? mat4(inst_m0, inst_m1, inst_m2, inst_m3) : ubo.model;
    int m = ubo.flags.y != 0 ? int(inst_cm.w + 0.5) : ubo.flags.x;
    v_color = ubo.flags.y != 0 ? inst_cm.rgb : ubo.color.rgb;
    v_mode = m;
    albedo = tint;
    local = position;
    world = (M * vec4(position, 1.0)).xyz;
    v_shadow = ubo.lightVp * vec4(world, 1.0);
    surface = vec3(0.0, 1.0, 0.0);
    if (m == 0) {
        gl_Position = vec4(position.xy, position.z * 0.5 + 0.5, 1.0);
    } else {
        surface = transpose(inverse(mat3(M))) * normal;
        vec4 clip = ubo.vp * vec4(world, 1.0);
        // Remap OpenGL [-w, +w] clip depth to SDL3 GPU [0, +w] clip depth.
        clip.z = clip.z * 0.5 + clip.w * 0.5;
        gl_Position = clip;
    }
}
