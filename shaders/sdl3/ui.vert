#version 450

layout(location = 0) in vec2 pos;
layout(location = 1) in vec4 rgba;

layout(std140, set = 1, binding = 0) uniform UiVertUBO {
    vec4 screen; // xy = width, height
} ubo;

layout(location = 0) out vec4 v_color;

void main() {
    vec2 ndc = vec2(pos.x / ubo.screen.x * 2.0 - 1.0, 1.0 - pos.y / ubo.screen.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_color = rgba;
}
