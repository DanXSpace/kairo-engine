#version 300 es
precision highp float;
in vec2 v_uv;
uniform sampler2D hdrMap;
uniform highp sampler2D depthMap;
uniform bool useAgX;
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

// Compact AgX approximation. Compress the primaries, fit the log exposure
// range to the display sigmoid, then expand back to the display gamut.
vec3 agx(vec3 rgb) {
    const mat3 inset = mat3(
        0.842479, 0.042328, 0.042375,
        0.078434, 0.878469, 0.078434,
        0.079224, 0.079166, 0.879142);
    vec3 x = clamp((log2(max(inset*rgb,vec3(0.00001)))+12.47393)/16.5,0.0,1.0);
    vec3 x2 = x*x, x4 = x2*x2;
    vec3 y = 15.5*x4*x2-40.14*x4*x+31.96*x4-6.868*x2*x+0.4298*x2+0.1191*x-0.00232;
    y = (y-0.42)*1.22+0.42;
    return clamp(inverse(inset)*y,0.0,1.0);
}

vec3 toneMap(vec3 hdr) {
    if (useAgX) return agx(hdr*1.19);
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
    vec4 indirect = texture(ssaoMap,uv);
    float wsum = 1.0;
    const vec2 offs[4] = vec2[4](vec2(1.0, 0.0), vec2(-1.0, 0.0), vec2(0.0, 1.0), vec2(0.0, -1.0));
    for (int i = 0; i < 4; i++) {
        vec2 suv = clamp(uv + offs[i] * invSize * 1.5, vec2(0.001), vec2(0.999));
        float sd = texture(depthMap, suv).r;
        float w = (abs(sd - d) < 0.0025) ? 0.75 : 0.0;
        indirect += texture(ssaoMap,suv)*w;
        wsum += w;
    }
    indirect /= wsum;
    vec3 lit = (hdr+indirect.gba) * mix(1.0, indirect.r, 0.72) + bloom * 0.30;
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
