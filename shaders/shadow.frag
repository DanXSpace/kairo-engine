#version 300 es
precision highp float;
in vec2 uv;
uniform sampler2D baseMap;
uniform vec4 baseFactor;
uniform float cutoff;
uniform bool imported, colorMapped;
void main() {
    if (imported && cutoff >= 0.0 && baseFactor.a * (colorMapped ? texture(baseMap,uv).a : 1.0) < cutoff) discard;
}
