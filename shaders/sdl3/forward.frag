#version 450

layout(location = 0) in vec3 albedo;
layout(location = 1) in vec3 world;
layout(location = 2) in vec3 surface;
layout(location = 3) in vec3 local;
layout(location = 4) in vec3 v_color;
layout(location = 5) in vec4 v_shadow;
layout(location = 6) flat in int v_mode;

layout(set = 2, binding = 0) uniform sampler2D contactMap;
layout(set = 2, binding = 1) uniform sampler2D shadowMap;

layout(std140, set = 3, binding = 0) uniform ForwardFragUBO {
    vec4 lights[8];
    ivec4 flags; // x = lightCount, y = shadowEnabled
} ubo;

layout(location = 0) out vec4 pixel;

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

vec3 skyline(vec2 uv) {
    vec3 sky = mix(vec3(1.0, 0.73, 0.48), vec3(0.37, 0.53, 0.71), uv.y);
    for (int k = 0; k < 3; ++k) {
        float layer = float(k);
        vec2 p = uv * vec2(19.0 - 4.0 * layer, 1.0);
        float height = 0.19 + 0.54 * hash(vec2(floor(p.x), layer + 1.0)) - 0.085 * layer;
        vec3 building = mix(vec3(0.55, 0.53, 0.58), vec3(0.13, 0.22, 0.3), layer * 0.5);
        vec2 unit = vec2(fract(p.x) * 5.0, p.y * 21.0);
        if (p.y < height && fract(p.x) > 0.08) {
            sky = building;
            if (all(lessThan(fract(unit), vec2(0.56, 0.42))) && hash(floor(unit) + floor(p.x)) > 0.62) {
                sky = vec3(1.0, 0.81, 0.53);
            }
        }
    }
    return sky;
}

float lineGrid(vec2 p) {
    vec2 line = abs(fract(p - 0.5) - 0.5) / max(fwidth(p), vec2(0.001));
    return 1.0 - smoothstep(0.05, 0.9, min(line.x, line.y));
}

float shadowFactor(vec3 n, vec3 sunDir) {
    if (ubo.flags.y == 0) return 1.0;
    vec3 ndc = v_shadow.xyz / v_shadow.w;
    // SDL3 GPU render targets have top-left UV origin while clip-space Y is up.
    vec3 proj = vec3(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5, ndc.z * 0.5 + 0.5);
    if (proj.x < 0.01 || proj.x > 0.99 || proj.y < 0.01 || proj.y > 0.99 || proj.z > 0.998) return 1.0;
    float bias = max(0.003 * (1.0 - max(dot(n, sunDir), 0.0)), 0.0012);
    float lit = 0.0;
    vec2 texel = vec2(1.0 / 2048.0);
    for (int dx = -1; dx <= 1; dx++) {
        for (int dy = -1; dy <= 1; dy++) {
            float d = texture(shadowMap, proj.xy + vec2(dx, dy) * texel).r;
            lit += (proj.z - bias <= d) ? 1.0 : 0.0;
        }
    }
    return lit / 9.0;
}

vec3 finish(vec3 n) {
    if (v_mode == 11) return skyline(local.xy + 0.5);
    if (v_mode == 16) {
        vec2 p = local.xy;
        vec3 paint = v_color;
        if (length((p - vec2(0.22, 0.16)) * vec2(2.0, 1.0)) < 0.18) paint = vec3(0.84, 0.34, 0.18);
        if (p.y < 0.11 * cos(p.x * 8.0 + 0.5) - 0.05) paint = vec3(0.48, 0.58, 0.51);
        if (p.y < 0.1 * sin(p.x * 10.0) - 0.21) paint = vec3(0.16, 0.27, 0.26);
        return paint;
    }
    if (v_mode == 10 || v_mode == 15) return v_color * (0.92 + 0.16 * local.y);
    if (v_mode == 14) return v_color * (1.12 + 0.04 * sin(local.y * 95.0));
    vec3 base = v_color;
    vec2 uv = world.xz;
    if (v_mode == 7 || v_mode == 9) {
        vec2 board = vec2(world.x * 0.57, world.z * 4.7);
        board.x += hash(vec2(floor(board.y), 1.0));
        float grain = sin(world.z * 124.0 + world.y * 170.0 + sin(world.x * 3.0 + world.z * 5.0) * 1.7);
        base *= 0.98 + 0.035 * grain;
        if (v_mode == 7) {
            base *= 0.94 + 0.12 * hash(floor(board));
            base *= 1.0 - 0.18 * lineGrid(board);
        }
    }
    if (v_mode == 13) base *= 1.0 - 0.21 * lineGrid(uv * 2.0);
    if (v_mode == 12) {
        float trim = max(abs(local.x), abs(local.z));
        if (trim > 0.44 && trim < 0.47) base *= vec3(0.64, 0.62, 0.54);
        base *= 0.94 + 0.10 * hash(floor(uv * 110.0));
    }
    vec3 sunDir = normalize(vec3(-0.45, 1.0, 0.46));
    float sf = mix(0.55, 1.0, shadowFactor(n, sunDir));
    vec3 light = vec3(0.62, 0.60, 0.59) + vec3(0.48, 0.44, 0.38) * max(dot(n, sunDir), 0.0) * sf;
    light += vec3(0.16, 0.16, 0.17) * max(dot(n, vec3(1.0, 0.0, 0.0)), 0.0);
    vec3 warm = vec3(0.98, 0.64, 0.29);
    int lightCount = ubo.flags.x;
    for (int i = 0; i < lightCount; i++) {
        vec3 d = ubo.lights[i].xyz - world;
        light += warm * ubo.lights[i].w / (0.52 + dot(d, d));
    }
    float dim = texture(contactMap, uv / 16.0 + 0.5).r;
    if (v_mode == 7 || v_mode == 12 || v_mode == 13) {
        light *= dim;
        light *= 0.94 + 0.09 * smoothstep(0.0, 1.6, min(5.8 - abs(world.x), 3.6 - abs(world.z)));
    } else {
        light *= mix(dim, 1.0, smoothstep(0.0, 0.3, world.y));
        light *= 0.91 + 0.09 * smoothstep(-0.5, -0.15, local.y);
    }
    vec3 lit = base * light;
    vec3 bright = max(lit - 0.78, vec3(0.0));
    return min(lit, vec3(0.78)) + 0.22 * bright / (bright + 0.22);
}

void main() {
    if (v_mode == 0) {
        pixel = vec4(albedo, 1.0);
        return;
    }
    vec3 n = normalize(surface);
    if (v_mode == 3) {
        pixel = vec4(n * 0.5 + 0.5, 1.0);
        return;
    }
    if (v_mode >= 7) {
        pixel = vec4(finish(n), 1.0);
        return;
    }
    vec3 key = normalize(vec3(-0.45, 0.9, 0.55));
    float sf = mix(0.68, 1.0, shadowFactor(n, key));
    vec3 lamp = vec3(3.0, 3.0, 2.0) - world;
    vec3 light = vec3(0.49, 0.57, 0.7) + vec3(0.62, 0.57, 0.44) * max(dot(n, key), 0.0) * sf;
    light += vec3(1.0, 0.6, 0.35) * max(dot(n, normalize(lamp)), 0.0) / (2.0 + dot(lamp, lamp) * 0.22);
    vec3 rgb = v_color * light;
    if (v_mode == 2) {
        vec2 cell = abs(fract(world.xz - 0.5) - 0.5) / max(fwidth(world.xz), vec2(0.0001));
        float grid = 1.0 - smoothstep(0.25, 1.0, min(cell.x, cell.y));
        rgb *= (1.0 - 0.135 * grid) * texture(contactMap, world.xz / 16.0 + 0.5).r;
        rgb = mix(rgb, vec3(0.72, 0.8, 0.88), smoothstep(4.0, 19.0, length(world.xz)));
    } else {
        rgb *= 0.86 + 0.14 * smoothstep(-0.5, -0.15, local.y);
    }
    if (v_mode == 6) rgb = mix(rgb, vec3(1.0, 0.8, 0.04), 0.65);
    if (v_mode == 4) {
        vec3 edge = smoothstep(vec3(0.465), vec3(0.485), abs(local));
        rgb = mix(rgb, vec3(1.0, 0.84, 0.16), 0.17 + 0.83 * step(1.5, edge.x + edge.y + edge.z));
    }
    pixel = vec4(rgb, 1.0);
}
