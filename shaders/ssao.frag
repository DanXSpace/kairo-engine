#version 300 es
precision highp float;
in vec2 v_uv;
uniform sampler2D depthMap;
uniform vec2 invSize;
out vec4 fragColor;

float ign(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

void main() {
    float d0 = texture(depthMap, v_uv).r;
    if (d0 >= 0.99995) {
        fragColor = vec4(1.0);
        return;
    }

    float angle = ign(gl_FragCoord.xy) * 6.2831853;
    float ca = cos(angle);
    float sa = sin(angle);
    mat2 rot = mat2(ca, -sa, sa, ca);

    // 8 symmetric direction pairs (16 samples total) cancel flat-surface depth slope automatically,
    // darkening only true concave corners and crevices without banding on flat planes or distant floors.
    const vec2 dirs[8] = vec2[8](
        vec2( 1.000,  0.000), vec2( 0.707,  0.707),
        vec2( 0.000,  1.000), vec2(-0.707,  0.707),
        vec2( 0.924,  0.383), vec2( 0.383,  0.924),
        vec2(-0.383,  0.924), vec2(-0.924,  0.383)
    );

    float occ = 0.0;
    float bias = 0.00035;
    float range = max(0.0018, (1.0 - d0) * 0.022);
    for (int i = 0; i < 8; i++) {
        float r = (i < 4) ? 5.5 : 10.5;
        vec2 off = (rot * dirs[i]) * r * invSize;
        float dp = texture(depthMap, clamp(v_uv + off, vec2(0.001), vec2(0.999))).r;
        float dm = texture(depthMap, clamp(v_uv - off, vec2(0.001), vec2(0.999))).r;
        // Concavity test: average of symmetric opposite taps sits closer to camera than center.
        float avg = 0.5 * (dp + dm);
        float delta = d0 - avg;
        if (delta > bias && delta < range) {
            float weight = 1.0 - smoothstep(range * 0.35, range, delta);
            occ += weight;
        }
    }
    float ao = clamp(1.0 - (occ / 8.0) * 0.90, 0.30, 1.0);
    fragColor = vec4(ao, ao, ao, 1.0);
}
