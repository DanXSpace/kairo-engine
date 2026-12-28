#version 300 es
precision highp float;
in vec2 v_uv;
uniform sampler2D hdrMap;
uniform sampler2D depthMap;
uniform sampler2D ssaoMap;
uniform sampler2D bloomMap;
uniform vec2 invSize;
uniform highp int postEnabled;
out vec4 fragColor;

vec3 acesFilmic(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 toneMap(vec3 hdr) {
    // Calibrated exposure so ACES preserves Kairo's warm palette while adding rich highlight rolloff.
    vec3 mapped = acesFilmic(hdr * 1.05);
    return pow(mapped, vec3(1.0 / 2.2));
}

float luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

vec3 sampleProcessed(vec2 uv) {
    float d = texture(depthMap, uv).r;
    vec3 hdr = texture(hdrMap, uv).rgb;
    vec3 bloom = texture(bloomMap, uv).rgb;
    if (d >= 0.99995) {
        // Preserve untouched backdrop clear color exactly (e.g. apartment border), adding only soft bloom halo.
        return clamp(hdr + bloom * 0.20, 0.0, 1.0);
    }
    // Depth-aware 5-tap SSAO smooth filter.
    float ao = texture(ssaoMap, uv).r;
    float wsum = 1.0;
    const vec2 offs[4] = vec2[4](vec2(1.0, 0.0), vec2(-1.0, 0.0), vec2(0.0, 1.0), vec2(0.0, -1.0));
    for (int i = 0; i < 4; i++) {
        vec2 suv = clamp(uv + offs[i] * invSize * 1.5, vec2(0.001), vec2(0.999));
        float sd = texture(depthMap, suv).r;
        float w = (abs(sd - d) < 0.0025) ? 0.75 : 0.0;
        ao += texture(ssaoMap, suv).r * w;
        wsum += w;
    }
    ao /= wsum;
    vec3 lit = hdr * mix(1.0, ao, 0.52) + bloom * 0.30;
    return toneMap(lit);
}

void main() {
    if (postEnabled == 0) {
        fragColor = vec4(texture(hdrMap, v_uv).rgb, 1.0);
        return;
    }
    float d0 = texture(depthMap, v_uv).r;
    vec3 cM = sampleProcessed(v_uv);
    if (d0 >= 0.99995) {
        fragColor = vec4(cM, 1.0);
        return;
    }
    // Lightweight FXAA anti-aliasing on high-contrast geometry edges.
    vec3 cNW = sampleProcessed(v_uv + vec2(-1.0, -1.0) * invSize);
    vec3 cNE = sampleProcessed(v_uv + vec2( 1.0, -1.0) * invSize);
    vec3 cSW = sampleProcessed(v_uv + vec2(-1.0,  1.0) * invSize);
    vec3 cSE = sampleProcessed(v_uv + vec2( 1.0,  1.0) * invSize);

    float lM  = luma(cM);
    float lNW = luma(cNW);
    float lNE = luma(cNE);
    float lSW = luma(cSW);
    float lSE = luma(cSE);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    float contrast = lMax - lMin;
    if (contrast < max(0.06, lMax * 0.14)) {
        fragColor = vec4(cM, 1.0);
        return;
    }
    vec2 dir = vec2(
        -((lNW + lNE) - (lSW + lSE)),
         ((lNW + lSW) - (lNE + lSE))
    );
    float dirReduce = max((lNW + lNE + lSW + lSE) * 0.03125, 0.0078125);
    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, vec2(-4.0), vec2(4.0)) * invSize;
    vec3 cA = 0.5 * (sampleProcessed(v_uv + dir * (1.0 / 3.0 - 0.5)) + sampleProcessed(v_uv + dir * (2.0 / 3.0 - 0.5)));
    vec3 cB = cA * 0.5 + 0.25 * (sampleProcessed(v_uv + dir * -0.5) + sampleProcessed(v_uv + dir * 0.5));
    float lB = luma(cB);
    vec3 finalRgb = (lB < lMin || lB > lMax) ? cA : cB;
    fragColor = vec4(finalRgb, 1.0);
}
