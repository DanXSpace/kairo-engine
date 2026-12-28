#version 300 es
precision highp float;
in vec2 v_uv;
uniform sampler2D hdrMap;
out vec4 fragColor;

void main() {
    vec3 c = texture(hdrMap, v_uv).rgb;
    float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    // Soft knee bloom extraction for HDR emissive lights, monitors, and specular glints.
    float threshold = 1.08;
    float knee = 0.35;
    float soft = clamp(luma - threshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee + 0.0001);
    float contrib = max(soft, luma - threshold) / max(luma, 0.0001);
    vec3 bright = c * max(contrib, 0.0);
    fragColor = vec4(min(bright, vec3(4.0)), 1.0);
}
