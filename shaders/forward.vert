#version 300 es
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 tint;
layout(location=3) in vec4 inst_m0;
layout(location=4) in vec4 inst_m1;
layout(location=5) in vec4 inst_m2;
layout(location=6) in vec4 inst_m3;
layout(location=7) in vec4 inst_cm;
layout(location=8) in vec4 tangent;
out vec4 frameT;
uniform mat4 model, vp, lightVp;
uniform vec3 color;
uniform highp int mode, instanced;
out vec3 albedo, world, surface, local, v_color;
out vec4 v_shadow;
flat out highp int v_mode;
uniform mat4 palette[13];
void main() {
    mat4 M = instanced != 0 ? mat4(inst_m0, inst_m1, inst_m2, inst_m3) : model;
    highp int m = instanced != 0 ? int(inst_cm.w + 0.5) : mode;
    v_color = instanced != 0 ? inst_cm.rgb : color;
    if (instanced != 0 && (inst_cm.w == 24.0 || inst_cm.w == 25.0)) {
        int binding = int(tint.z);
        int a = (binding >> 4) & 15, b = binding & 15;
        M *= palette[a] + (palette[b] - palette[a]) * fract(tint.z);
        int role = binding >> 8;
        if (role < 4) v_color = palette[12][role].rgb;
        if (m == 25) m = 3;
    }
    v_mode = m;
    frameT = vec4(mat3(M)*tangent.xyz,tangent.w);
    albedo = tint;
    local = position;
    world = (M * vec4(position, 1.0)).xyz;
    v_shadow = lightVp * vec4(world, 1.0);
    surface = vec3(0.0, 1.0, 0.0);
    if (m == 0) {
        gl_Position = vec4(position, 1.0);
    } else {
        surface = transpose(inverse(mat3(M))) * normal;
        gl_Position = vp * vec4(world, 1.0);
    }
}
