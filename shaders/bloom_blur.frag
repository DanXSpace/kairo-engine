#version 300 es
precision highp float;
in vec2 v_uv;
uniform sampler2D srcMap;
uniform vec2 texelDir;
out vec4 fragColor;

void main() {
    const float w[5] = float[5](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    vec3 sum = texture(srcMap, v_uv).rgb * w[0];
    for (int i = 1; i < 5; i++) {
        vec2 off = texelDir * float(i) * 1.4;
        sum += texture(srcMap, clamp(v_uv + off, vec2(0.001), vec2(0.999))).rgb * w[i];
        sum += texture(srcMap, clamp(v_uv - off, vec2(0.001), vec2(0.999))).rgb * w[i];
    }
    fragColor = vec4(sum, 1.0);
}
