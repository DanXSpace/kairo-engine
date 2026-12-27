#version 300 es
layout(location=0) in vec2 pos;
layout(location=1) in vec4 rgba;
uniform vec2 screen;
out vec4 v_color;
void main() {
    vec2 ndc = vec2(pos.x / screen.x * 2.0 - 1.0, 1.0 - pos.y / screen.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_color = rgba;
}
