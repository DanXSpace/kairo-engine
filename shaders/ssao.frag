#version 300 es
precision highp float;
in vec2 v_uv;
uniform highp sampler2D depthMap;
uniform vec2 invSize;
out vec4 fragColor;

float ign(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

uniform highp sampler2D sceneColor, sceneSurface;
uniform mat4 vp, invVp;
uniform vec4 rect;

vec3 unproject(vec2 uv, float d) {
    vec2 ndc = ((uv/invSize-rect.xy)/rect.zw)*2.0-1.0;
    vec4 p = invVp*vec4(ndc,d*2.0-1.0,1.0);
    return p.xyz/p.w;
}

// Trace in world metres. Compare against the reconstructed surface along the
// camera ray so the same thickness works with perspective and ortho cameras.
bool trace(vec3 p, vec3 dir, vec3 viewRay, bool contact, out vec2 hit) {
    float prev = 0.0;
    int steps = contact ? 8 : 24;
    for (int i=1;i<=24;++i) {
        if (i>steps) break;
        float t = float(i);
        float dist = contact ? t*0.019 : t*(0.027+0.006*t);
        vec3 samplePoint = p+dir*dist;
        vec4 clip = vp*vec4(samplePoint,1.0);
        if (clip.w<=0.0 || abs(clip.z)>clip.w) break;
        vec2 q = clip.xy/clip.w*0.5+0.5;
        if (any(lessThan(q,vec2(0.0))) || any(greaterThanEqual(q,vec2(1.0)))) break;
        vec2 uv = (rect.xy+q*rect.zw)*invSize;
        float depth = textureLod(depthMap,uv,0.0).r;
        float delta = dot(samplePoint-unproject(uv,depth),viewRay);
        if (delta>0.003 && delta<(contact ? 0.038 : 0.06+dist*0.055) && prev<=0.003) {
            hit = uv;
            return true;
        }
        prev = delta;
    }
    return false;
}

void main() {
    float d0 = texture(depthMap, v_uv).r;
    if (d0 >= 0.99995) {
        fragColor = vec4(1.0,0.0,0.0,0.0);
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
    vec4 surface = texture(sceneSurface,v_uv);
    vec3 reflection = vec3(0.0);
    if (dot(surface.rgb,surface.rgb)>0.01) {
        vec3 N = normalize(surface.rgb*2.0-1.0);
        vec3 p = unproject(v_uv,d0);
        vec3 incident = normalize(p-unproject(v_uv,0.0));
        vec3 sun = normalize(vec3(-0.45,1.0,0.46));
        vec2 hit;
        if (dot(N,sun)>0.1 && trace(p+N*0.009,sun,incident,true,hit)) ao *= 0.56;
        if (surface.a>0.01 && trace(p+N*0.018,reflect(incident,N),incident,false,hit)) {
            vec2 q = (hit/invSize-rect.xy)/rect.zw;
            vec2 edge = min(q,1.0-q);
            float fade = smoothstep(0.0,0.09,min(edge.x,edge.y));
            float f = 0.08+0.5*pow(1.0-clamp(dot(-incident,N),0.0,1.0),5.0);
            reflection = textureLod(sceneColor,hit,0.0).rgb*surface.a*fade*f;
        }
    }
    fragColor = vec4(ao,reflection);
}
