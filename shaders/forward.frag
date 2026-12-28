#version 300 es
precision highp float;
in vec3 albedo, world, surface, local, v_color;
in vec4 v_shadow;
flat in highp int v_mode;
uniform sampler2D contactMap;
uniform sampler2D shadowMap;
uniform sampler2D texAlbedo;
uniform sampler2D texNormal;
uniform sampler2D texOrm;
uniform highp int lightCount, shadowEnabled, hasMaterialTex;
uniform vec4 lights[8];
uniform vec4 camTime; // xyz = camera world eye, w = elapsed time
in vec4 frameT;
uniform sampler2D baseMap, normalMap, mrMap, aoMap, woodColor, woodNormal, woodOrm, cityMap;
uniform highp samplerCube envSpec, envDiffuse;
uniform highp sampler2D brdfMap;
uniform vec4 baseFactor, factors;
uniform float cutoff;
uniform highp ivec4 maps;
uniform bool imported, colorMapped, hasEnvironment;
layout(location=0) out vec4 pixel;
layout(location=1) out vec4 surfaceData;

const float PI = 3.14159265359;

vec3 toLinear(vec3 srgb) {
    return pow(max(srgb, vec3(0.0)), vec3(2.2));
}

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = hash(i);
    float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0));
    float d = hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float fbm(vec2 p) {
    float s = 0.0;
    float amp = 0.5;
    for (int i = 0; i < 4; i++) {
        s += amp * valueNoise(p);
        p = p * 2.03 + vec2(17.1, 31.7);
        amp *= 0.5;
    }
    return s;
}

float ign(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

vec3 skyline(vec2 uv) {
    vec3 sky = mix(toLinear(vec3(1.0, 0.72, 0.45)), toLinear(vec3(0.32, 0.49, 0.70)), uv.y);
    for (int k = 0; k < 3; ++k) {
        float layer = float(k);
        vec2 p = uv * vec2(19.0 - 4.0 * layer, 1.0);
        float height = 0.19 + 0.54 * hash(vec2(floor(p.x), layer + 1.0)) - 0.085 * layer;
        vec3 building = toLinear(mix(vec3(0.50, 0.48, 0.54), vec3(0.11, 0.19, 0.28), layer * 0.5));
        vec2 unit = vec2(fract(p.x) * 5.0, p.y * 21.0);
        if (p.y < height && fract(p.x) > 0.08) {
            sky = building;
            if (all(lessThan(fract(unit), vec2(0.56, 0.42))) && hash(floor(unit) + floor(p.x)) > 0.62)
                sky = toLinear(vec3(1.0, 0.82, 0.52)) * 1.65; // HDR glowing apartment windows
        }
    }
    return sky;
}

// Physical outdoor sky dome with Rayleigh/Mie horizon glow, sun disk and soft clouds.
vec3 physicalSky(vec3 dir, float time) {
    vec3 d = normalize(dir);
    float h = clamp((d.y + 0.08) / 0.72, 0.0, 1.0);
    vec3 zenith = toLinear(vec3(0.16, 0.42, 0.80));
    vec3 horizon = toLinear(vec3(0.56, 0.75, 0.90));
    vec3 col = mix(horizon, zenith, pow(h, 0.62));
    vec3 sunDir = normalize(vec3(-0.45, 0.68, 0.46));
    float sunDot = max(dot(d, sunDir), 0.0);
    col += toLinear(vec3(1.0, 0.90, 0.72)) * pow(sunDot, 12.0) * 0.28;
    col += toLinear(vec3(1.0, 0.96, 0.86)) * smoothstep(0.996, 0.9994, sunDot) * 1.8;
    if (d.y > -0.04) {
        vec2 cuv = d.xz / (max(d.y, 0.0) + 0.24) * 0.95 + vec2(time * 0.008, -time * 0.004);
        float c = smoothstep(0.48, 0.74, fbm(cuv));
        col = mix(col, toLinear(vec3(0.94, 0.96, 0.99)), c * smoothstep(-0.04, 0.16, d.y) * 0.48);
    }
    return col;
}

float lineGrid(vec2 p) {
    vec2 line = abs(fract(p - 0.5) - 0.5) / max(fwidth(p), vec2(0.001));
    return 1.0 - smoothstep(0.05, 0.9, min(line.x, line.y));
}

// 16-tap screen-space rotated Poisson-disk PCF soft shadow filter.
float shadowFactor(vec3 n, vec3 sunDir) {
    if (shadowEnabled == 0) return 1.0;
    vec3 proj = v_shadow.xyz / v_shadow.w * 0.5 + 0.5;
    if (proj.x < 0.01 || proj.x > 0.99 || proj.y < 0.01 || proj.y > 0.99 || proj.z > 0.998) return 1.0;
    float bias = max(0.0008 * (1.0 - max(dot(n, sunDir), 0.0)), 0.00025);
    float angle = ign(gl_FragCoord.xy) * 6.2831853;
    float ca = cos(angle);
    float sa = sin(angle);
    mat2 rot = mat2(ca, -sa, sa, ca);
    const vec2 poisson[16] = vec2[16](
        vec2(-0.94201624, -0.39906216), vec2( 0.94558609, -0.76890725),
        vec2(-0.09418410, -0.92938870), vec2( 0.34495938,  0.29387760),
        vec2(-0.91588581,  0.45771432), vec2(-0.81544232, -0.87912464),
        vec2(-0.38277543,  0.27676845), vec2( 0.97484398,  0.75648379),
        vec2( 0.44323325, -0.97511554), vec2( 0.53742981, -0.47373420),
        vec2(-0.26496911, -0.41893023), vec2( 0.79197514,  0.19090188),
        vec2(-0.24188840,  0.99706507), vec2(-0.81409955,  0.91437590),
        vec2( 0.19984126,  0.78641367), vec2( 0.14383161, -0.14100790)
    );
    // Directional PCSS. Orthographic shadow depth spans 47 world units.
    float gap = 0.0, blockers = 0.0;
    for (int i=0; i<8; ++i) {
        float d = texture(shadowMap,proj.xy + rot*poisson[i]*(5.0/2048.0)).r;
        if (d < proj.z-bias) {
            gap += proj.z-d;
            blockers += 1.0;
        }
    }
    float separation = 47.0*gap/max(blockers,1.0);
    vec2 spread = vec2(clamp(1.05+separation*3.4,1.05,8.0)/2048.0);
    float lit = 0.0;
    for (int i = 0; i < 16; i++) {
        vec2 off = rot * poisson[i] * spread;
        float d = texture(shadowMap, proj.xy + off).r;
        lit += (proj.z - bias <= d) ? 1.0 : 0.0;
    }
    return lit / 16.0;
}

// Cook-Torrance GGX PBR BRDF.
float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * denom * denom, 0.0001);
}

float geometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

float geometrySmith(float NdotV, float NdotL, float roughness) {
    return geometrySchlickGGX(NdotV, roughness) * geometrySchlickGGX(NdotL, roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 pbrDirect(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 baseLin, float roughness, float metallic) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);
    vec3 H = normalize(V + L);
    float NdotV = max(dot(N, V), 0.001);
    vec3 F0 = mix(vec3(0.04), baseLin, metallic);
    float D = distributionGGX(N, H, roughness);
    float G = geometrySmith(NdotV, NdotL, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 spec = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    return (kD * baseLin / PI + spec) * radiance * NdotL;
}

// Perturb surface normal analytically from a procedural height scalar via screen derivatives.
vec3 perturbNormal(vec3 N, float heightVal, float strength) {
    vec3 dpdx = dFdx(world);
    vec3 dpdy = dFdy(world);
    float dhdx = dFdx(heightVal);
    float dhdy = dFdy(heightVal);
    vec3 r1 = cross(dpdy, N);
    vec3 r2 = cross(N, dpdx);
    float det = dot(dpdx, r1);
    if (abs(det) < 1e-8) return N;
    vec3 grad = (r1 * dhdx + r2 * dhdy) / det;
    return normalize(N - grad * strength);
}

// Hemisphere diffuse + reflection IBL approximation for realistic metals, glass and warm interiors.
vec3 pbrAmbient(vec3 N, vec3 V, vec3 baseLin, float roughness, float metallic, vec3 skyTint, vec3 groundTint) {
    float NdotV = max(dot(N, V), 0.001);
    vec3 F0 = mix(vec3(0.04), baseLin, metallic);
    vec3 F = F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(1.0 - NdotV, 5.0);
    vec3 kD = (1.0 - F) * (1.0 - metallic);
    vec3 hemi = mix(groundTint, skyTint, N.y * 0.5 + 0.5);
    vec3 R = reflect(-V, N);
    if (hasEnvironment) {
        vec3 irradiance = texture(envDiffuse,N).rgb;
        if (v_mode == 24 || (v_mode == 22 && !colorMapped)) irradiance = hemi*1.20+vec3(0.05,0.035,0.025);
        vec3 radiance = textureLod(envSpec,R,roughness*7.0).rgb;
        // Limit isolated bright windows in the low-resolution probe.
        radiance /= 1.0+max(max(radiance.r,radiance.g),radiance.b)/16.0;
        if (v_mode == 24 || (v_mode == 22 && !colorMapped)) radiance = mix(hemi,min(radiance,vec3(1.25)),0.35);
        vec2 lut = texture(brdfMap,vec2(NdotV,roughness)).rg;
        vec3 whiteBalance = vec3(0.87,0.80,0.65);
        return (kD*baseLin*irradiance + radiance*(F0*lut.x+lut.y))*whiteBalance;
    }
    vec3 envRefl = mix(groundTint * 0.85, skyTint * 1.45, smoothstep(-0.2, 0.85, R.y));
    vec3 sunDir = normalize(vec3(-0.45, 1.0, 0.46));
    envRefl += vec3(1.1, 0.98, 0.82) * pow(max(dot(R, sunDir), 0.0), mix(48.0, 4.0, roughness)) * (1.0 - roughness);
    vec3 specIBL = envRefl * F * (1.0 - roughness) * (1.0 - roughness) * 0.75;
    return kD * baseLin * hemi + specIBL;
}

// Window rays use metres in a frame facing out of the apartment. Intersect
// near roofs and facades first, then fall back to the distant Bund panorama.
uniform mat4 vp;
void cityBlock(vec3 p, vec3 ray, vec3 center, vec3 halfSize, float seed,
               inout float nearest, inout vec3 city) {
    vec3 inv = 1.0 / mix(ray,vec3(1e-6),lessThan(abs(ray),vec3(1e-6)));
    vec3 a = (center-halfSize-p)*inv, b = (center+halfSize-p)*inv;
    vec3 lo = min(a,b), hi = max(a,b);
    float t = max(max(lo.x,lo.y),lo.z);
    if (t <= 0.0 || t >= nearest || t > min(min(hi.x,hi.y),hi.z)) return;
    nearest = t;
    vec3 q = p+ray*t-center;
    vec3 concrete = mix(vec3(0.038,0.045,0.078),vec3(0.112,0.104,0.141),seed);
    vec3 wall;
    if (lo.y >= max(lo.x,lo.z)) {
        vec2 edge = halfSize.xz-abs(q.xz);
        vec2 seam = abs(fract(q.xz*0.38)-0.5);
        float rim = 1.0-smoothstep(0.18,0.32,min(edge.x,edge.y));
        wall = concrete*(0.75+0.18*valueNoise(q.xz)+rim-0.18*step(0.48,max(seam.x,seam.y)));
    } else {
        bool side = lo.x>lo.z;
        vec2 bay = vec2(side ? q.z : q.x,q.y-halfSize.y) / vec2(2.45,3.35);
        vec2 id = floor(bay)+seed*153.0;
        vec2 uv = fract(bay);
        float rnd = hash(id);
        vec2 inset = min(uv,1.0-uv);
        float pane = smoothstep(0.065,0.10,inset.x)*smoothstep(0.13,0.18,inset.y);
        float blinds = smoothstep(0.04,0.055,abs(uv.x-0.5));
        float lit = smoothstep(0.72,0.79,rnd);
        vec3 glass = mix(vec3(0.016,0.022,0.039),vec3(0.08,0.115,0.20),uv.y);
        vec3 light = mix(vec3(1.45,0.79,0.35),vec3(0.49,0.68,0.98),hash(id.yx+7.0));
        glass += light*lit*(0.24+0.76*uv.y)*mix(0.28,1.0,step(hash(id+4.0)*0.65,uv.x));
        wall = mix(concrete*(0.66+0.43*uv.y),glass,pane*blinds);
        wall *= side ? 0.73 : 1.0;
    }
    city = mix(wall,vec3(0.28,0.28,0.46),1.0-exp(-0.0034*t));
}

vec3 windowView(vec3 V, vec3 N) {
    vec3 ray = -V;
    // A cutaway has parallel rays. Frame the distant view across the glass.
    if (vp[0].w == 0.0 && vp[1].w == 0.0 && vp[2].w == 0.0) {
        ray = normalize(vec3(local.x*0.81,local.y*0.31-0.018,sign(vp[2].z)));
    }
    float facing = ray.z < 0.0 ? -1.0 : 1.0;
    vec3 p = vec3(world.x*facing,world.y,abs(world.z));
    ray.xz *= facing;
    vec2 st = vec2((facing > 0.0 ? 0.386 : 0.608)+atan(ray.x,ray.z)*0.244,0.437-asin(clamp(ray.y,-1.0,1.0))*0.34);
    // Reflect the skyline in the river below the horizon.
    float water = max(0.0,st.y-0.496);
    st.y -= water*1.81;
    st.x += min(water*0.4,0.008)*(valueNoise(st*vec2(285.0,2300.0))-0.5);
    vec3 city = toLinear(textureLod(cityMap,st,0.0).rgb)*exp(-water*13.0);
    float t = 1e4;
    cityBlock(p,ray,vec3(-35,-18,39),vec3(13,24,11),0.19,t,city);
    cityBlock(p,ray,vec3(-33,7,41),vec3(7,1,6),0.27,t,city);
    cityBlock(p,ray,vec3(62,-18,48),vec3(12,25,13),0.63,t,city);
    cityBlock(p,ray,vec3(63,8,47),vec3(8,1,8),0.45,t,city);
    cityBlock(p,ray,vec3(3,-23,28),vec3(9,14,8),0.78,t,city);
    cityBlock(p,ray,vec3(7,-8,30),vec3(3,1,3),0.39,t,city);
    cityBlock(p,ray,vec3(-16,-24,19),vec3(8,14,6),0.43,t,city);
    float fres = 0.035+0.58*pow(1.0-clamp(dot(V,N),0.0,1.0),5.0);
    vec3 reflection = min(textureLod(envSpec,reflect(-V,N),1.6).rgb,vec3(3.0));
    return mix(city*vec3(0.88,0.94,1.0),reflection,fres);
}

vec3 finishPBR(vec3 nIn, vec3 V) {
    if (v_mode == 20) {
        vec3 sky = physicalSky(-V,camTime.w);
        if (!hasEnvironment) return sky;
        // Plaza sightlines continue past the low perimeter wall.
        vec3 city = sky;
        float t = 1e4;
        for (int i=0; i<12; ++i) {
            float a = float(i)*PI/6.0;
            float seed = hash(vec2(float(i),1.7));
            vec3 center = vec3(cos(a)*49.0,-14.0,sin(a)*49.0);
            cityBlock(camTime.xyz,-V,center,vec3(10.0,19.0+seed*22.0,10.0),seed,t,city);
        }
        return mix(city,sky,0.34);
    }
    if (v_mode == 11) {
        if (hasEnvironment) return windowView(V,nIn);
        vec3 sky = skyline(local.xy + 0.5);
        float fres = pow(1.0 - max(dot(nIn, V), 0.0), 4.0);
        return sky + toLinear(vec3(0.65, 0.78, 0.92)) * fres * 0.28;
    }
    if (v_mode == 16) {
        vec2 p = local.xy;
        vec3 paint = v_color;
        if (length((p - vec2(0.22, 0.16)) * vec2(2.0, 1.0)) < 0.18) paint = vec3(0.84, 0.34, 0.18);
        if (p.y < 0.11 * cos(p.x * 8.0 + 0.5) - 0.05) paint = vec3(0.48, 0.58, 0.51);
        if (p.y < 0.10 * sin(p.x * 10.0) - 0.21) paint = vec3(0.16, 0.27, 0.26);
        return toLinear(paint) * 1.05;
    }
    if (v_mode == 10) {
        // Glossy monitor/TV screen with subtle HDR emission and Fresnel glass sheen.
        vec3 baseLin = toLinear(v_color) * (0.94 + 0.14 * local.y);
        float fres = pow(1.0 - max(dot(nIn, V), 0.0), 3.0);
        return baseLin * 1.25 + vec3(0.35, 0.45, 0.60) * fres * 0.30;
    }
    if (v_mode == 15) {
        // Emissive LED strips / fountain glow / kitchen strip (HDR > 1.3 for Bloom).
        return toLinear(v_color) * (1.55 + 0.22 * local.y);
    }
    if (v_mode == 14) {
        // Warm paper lantern with pleated subsurface glow (HDR > 1.35 for soft Bloom halo).
        return toLinear(v_color) * (1.42 + 0.08 * sin(local.y * 95.0));
    }

    vec3 baseSrgb = v_color;
    vec3 N = nIn;
    float roughness = 0.62;
    float metallic = 0.0;
    float matAo = 1.0;
    vec2 uv = world.xz;

    vec3 linearBase = vec3(1.0);
    if (imported) {
        vec2 st = albedo.xy;
        linearBase = baseFactor.rgb;
        if (colorMapped) linearBase *= toLinear(texture(baseMap,st).rgb);
        if (v_mode == 24) linearBase *= v_color;
        if (v_mode == 22 && !colorMapped) {
            float weave = hash(floor(local.xz * 430.0));
            linearBase *= 0.91+0.12*weave;
        }
        vec2 mr = maps.z > 0 ? texture(mrMap,st).bg : vec2(1.0);
        metallic = clamp(factors.x*mr.x,0.0,1.0);
        roughness = clamp(factors.y*mr.y,0.06,1.0);
        if (maps.w > 0) matAo = mix(1.0,texture(aoMap,st).r,factors.w);
        vec3 T = frameT.xyz-N*dot(N,frameT.xyz);
        if (maps.y > 0 && dot(T,T)>1e-10) {
            T = normalize(T);
            vec3 B = cross(N,T)*frameT.w;
            vec3 tn = texture(normalMap,st).rgb*2.0-1.0;
            tn.xy *= factors.z;
            N = normalize(mat3(T,B,N)*tn);
        }
    } else if (v_mode == 7 && hasEnvironment && N.y > 0.9) {
        vec2 st = world.xz*vec2(1.0,-1.0)/3.4;
        baseSrgb = texture(woodColor,st).rgb;
        vec3 packedOrm = texture(woodOrm,st).rgb;
        matAo = packedOrm.r;
        roughness = clamp(packedOrm.g,0.22,0.85);
        metallic = packedOrm.b;
        vec3 tn = texture(woodNormal,st).rgb*2.0-1.0;
        N = normalize(vec3(tn.x,tn.z,-tn.y));
    } else if (v_mode == 19 && hasMaterialTex != 0) {
        // Real 2D PBR texture pipeline (albedo + tangent normal + ORM).
        vec2 tuv = (abs(albedo.x - 1.0) > 0.0001 || abs(albedo.y - 1.0) > 0.0001) ? albedo.xy : (local.xy + 0.5);
        vec3 texCol = texture(texAlbedo, tuv).rgb;
        baseSrgb *= texCol;
        vec3 orm = texture(texOrm, tuv).rgb;
        matAo = orm.r;
        roughness = clamp(orm.g, 0.08, 0.96);
        metallic = clamp(orm.b, 0.0, 1.0);
        vec3 tn = texture(texNormal, tuv).xyz * 2.0 - 1.0;
        N = perturbNormal(N, tn.x * 0.5 + tn.y * 0.5, 0.04);
    } else if (v_mode == 7 || v_mode == 9) {
        // Varnished oak planks (7) and warm timber furniture (9) with smooth wood grain & plank bevel normals.
        vec2 board = vec2(world.x * 0.57, world.z * 4.7);
        board.x += hash(vec2(floor(board.y), 1.0));
        float fine = fbm(world.xz * vec2(10.0, 2.4) + vec2(0.0, world.y * 4.0));
        float grain = sin((world.z * 28.0 + world.x * 6.0) + fine * 5.0);
        baseSrgb *= 0.97 + 0.025 * grain + (fine - 0.5) * 0.06;
        roughness = 0.32 + 0.14 * fine;
        float bumpH = grain * 0.05 + fine * 0.22;
        if (v_mode == 7) {
            float seam = lineGrid(board);
            baseSrgb *= 0.94 + 0.12 * hash(floor(board));
            baseSrgb *= 1.0 - 0.18 * seam;
            roughness = mix(roughness, 0.80, seam);
            bumpH -= seam * 1.2;
            N = perturbNormal(N, bumpH, 0.022);
        } else {
            N = perturbNormal(N, bumpH, 0.002);
        }
    } else if (v_mode == 26) {
        vec2 tile = world.xy*vec2(4.0,9.0);
        tile.x += 0.5*mod(floor(tile.y),2.0);
        float grout = lineGrid(tile);
        float glaze = valueNoise(world.xy*36.0);
        baseSrgb = mix(baseSrgb*(0.92+0.13*hash(floor(tile))),vec3(0.84),grout);
        roughness = mix(0.23+0.09*glaze,0.80,grout);
        N = perturbNormal(N,glaze-grout,0.0018);
    } else if (v_mode == 13) {
        // Satin stone/ceramic tile with recessed matte grout normals.
        float grout = lineGrid(uv * 2.0);
        float stone = fbm(uv * 9.0);
        baseSrgb *= (0.96 + 0.08 * stone) * (1.0 - 0.20 * grout);
        roughness = mix(0.30 + 0.14 * stone, 0.86, grout);
        N = perturbNormal(N, stone * 0.3 - grout * 1.6, 0.035);
    } else if (v_mode == 12) {
        // Woven fabric / rug with micro-weave normals and soft velvet sheen.
        float trim = max(abs(local.x), abs(local.z));
        if (trim > 0.44 && trim < 0.47) baseSrgb *= vec3(0.64, 0.62, 0.54);
        float weave = hash(floor(uv * 110.0));
        baseSrgb *= 0.84 + 0.09 * weave;
        roughness = 0.88;
        N = perturbNormal(N, weave, 0.0009);
    } else if (v_mode == 17) {
        // Anisotropic brushed metal (faucets, copper espresso machine, stove trim, frames).
        float streak = sin(world.x * 110.0 + world.z * 110.0 + fbm(world.xz * 5.0) * 3.5) * 0.5 + 0.5;
        baseSrgb *= 0.96 + 0.06 * streak;
        metallic = 0.78;
        roughness = 0.26 + 0.08 * streak;
        N = perturbNormal(N, streak, 0.005);
    } else if (v_mode == 18 || v_mode == 21) {
        // Water: mode 18 = animated flowing fountain water, mode 21 = serene still glossy bath water.
        if (v_mode == 21 && hasEnvironment) {
            vec2 rim = pow(abs(local.xz)*2.0,vec2(4.7));
            if (rim.x+rim.y > 1.0) discard;
        }
        float t = (v_mode == 18) ? camTime.w : 0.0;
        float w1 = sin(world.x * 16.0 + t * 2.4) * cos(world.z * 14.0 - t * 1.9);
        float w2 = fbm(world.xz * 7.5 + vec2(t * 0.35, -t * 0.28));
        roughness = 0.07;
        metallic = 0.05;
        N = perturbNormal(N, w1 * 0.45 + w2 * 0.8, v_mode == 21 ? 0.009 : 0.055);
    } else {
        // Mode 8: painted walls, porcelain, cushions, foliage with subtle micro-detail.
        float micro = fbm(world.xz * 14.0 + world.y * 11.0);
        baseSrgb *= 0.97 + 0.05 * micro;
        roughness = 0.62 + 0.12 * micro;
        N = perturbNormal(N, micro, 0.00065);
    }

    vec3 baseLin = imported ? linearBase : toLinear(clamp(baseSrgb, 0.0, 1.0));
    float coat = (v_mode == 7 || v_mode == 9 || v_mode == 19) ? 0.32 : 0.0;
    float gloss = max(1.0-smoothstep(0.12,0.56,roughness),coat);
    surfaceData = vec4(N*0.5+0.5,gloss);
    vec3 sunDir = normalize(vec3(-0.45, 1.0, 0.46));
    float sf = shadowFactor(N, sunDir);
    vec3 sunRad = toLinear(vec3(1.0, 0.95, 0.86)) * 2.15 * mix(0.22, 1.0, sf);
    vec3 fillDir = normalize(vec3(0.85, 0.35, -0.35));
    vec3 fillRad = toLinear(vec3(0.70, 0.78, 0.92)) * 0.42;

    vec3 color = pbrDirect(N, V, sunDir, sunRad, baseLin, roughness, metallic);
    color += pbrDirect(N, V, fillDir, fillRad, baseLin, roughness, metallic);

    // Nearest 8 warm local lights with full Cook-Torrance specular + diffuse.
    vec3 warmCol = toLinear(vec3(1.0, 0.72, 0.38)) * 3.2;
    for (int i = 0; i < lightCount; i++) {
        vec3 d = lights[i].xyz - world;
        float dist2 = dot(d, d);
        vec3 L = d / max(sqrt(dist2), 0.001);
        float atten = lights[i].w / (0.48 + dist2 * 1.05);
        color += pbrDirect(N, V, L, warmCol * atten, baseLin, roughness, metallic);
    }

    vec3 skyAmb = toLinear(vec3(0.74, 0.78, 0.84)) * 0.68;
    vec3 grdAmb = toLinear(vec3(0.58, 0.50, 0.42)) * 0.55;
    vec3 amb = pbrAmbient(N, V, baseLin, roughness, metallic, skyAmb, grdAmb);

    float dim = texture(contactMap, uv / 16.0 + 0.5).r;
    float dimLin = dim * dim;
    float ao = matAo;
    if (v_mode == 7 || v_mode == 12 || v_mode == 13) {
        ao *= dimLin;
        ao *= 0.94 + 0.08 * smoothstep(0.0, 1.6, min(5.8 - abs(world.x), 3.6 - abs(world.z)));
    } else {
        ao *= mix(dimLin, 1.0, smoothstep(0.0, 0.3, world.y));
        ao *= 0.92 + 0.08 * smoothstep(-0.5, -0.15, local.y);
    }
    vec3 result = color + amb * ao;
    float nv = clamp(dot(N,V),0.001,1.0);
    if (coat > 0.0) {
        float fresnel = 0.04+0.96*pow(1.0-nv,5.0);
        vec3 layer = pbrDirect(N,V,sunDir,sunRad,vec3(0.0),0.19,0.0);
        if (hasEnvironment) layer += min(textureLod(envSpec,reflect(-V,N),1.35).rgb,vec3(12.0))*fresnel*ao;
        result = result*(1.0-coat*fresnel)+coat*layer;
    }
    if (v_mode == 12 || (imported && v_mode == 22)) {
        // Charlie microfiber distribution with the Ashikhmin visibility approximation.
        float nh = clamp(dot(normalize(V+sunDir),N),0.0,1.0);
        float nl = max(dot(N,sunDir),0.0);
        float invR = 1.0/max(roughness,0.25);
        float D = (2.0+invR)*pow(max(1.0-nh*nh,0.0),0.5*invR)/(2.0*PI);
        result += 0.22*sqrt(baseLin)*sunRad*D*nl/(4.0*(nl+nv-nl*nv));
    }
    if (v_mode == 7 || v_mode == 12 || v_mode == 13) result *= mix(0.52,1.0,dimLin);
    return result;
}

void main() {
    surfaceData = vec4(0.0);
    if (imported && cutoff >= 0.0 && baseFactor.a*(colorMapped ? texture(baseMap,albedo.xy).a : 1.0) < cutoff) discard;
    if (v_mode == 0) {
        pixel = vec4(albedo, 1.0);
        return;
    }
    vec3 n = normalize(surface);
    if (imported && !gl_FrontFacing) n = -n;
    if (v_mode == 3) {
        pixel = vec4(n * 0.5 + 0.5, 1.0);
        return;
    }
    vec3 V = normalize(camTime.xyz - world);
    if (v_mode >= 7) {
        pixel = vec4(finishPBR(n, V), 1.0);
        return;
    }
    // Demo 0/2/4/Gizmos: linear PBR with key sun, warm point light, and selection highlight.
    vec3 baseLin = toLinear(clamp(v_color, 0.0, 1.0));
    float roughness = (v_mode == 2) ? 0.58 : 0.46;
    float metallic = 0.0;
    vec3 key = normalize(vec3(-0.45, 0.9, 0.55));
    float sf = shadowFactor(n, key);
    vec3 col = pbrDirect(n, V, key, toLinear(vec3(1.0, 0.95, 0.84)) * 2.35 * mix(0.32, 1.0, sf), baseLin, roughness, metallic);
    vec3 lamp = vec3(3.0, 3.0, 2.0) - world;
    float ld2 = dot(lamp, lamp);
    col += pbrDirect(n, V, lamp / max(sqrt(ld2), 0.001), toLinear(vec3(1.0, 0.68, 0.40)) * (2.2 / (2.0 + ld2 * 0.22)), baseLin, roughness, metallic);
    vec3 amb = pbrAmbient(n, V, baseLin, roughness, metallic, toLinear(vec3(0.62, 0.72, 0.86)) * 0.82, toLinear(vec3(0.45, 0.48, 0.52)) * 0.65);

    if (v_mode == 2) {
        vec2 cell = abs(fract(world.xz - 0.5) - 0.5) / max(fwidth(world.xz), vec2(0.0001));
        float grid = 1.0 - smoothstep(0.25, 1.0, min(cell.x, cell.y));
        float cdim = texture(contactMap, world.xz / 16.0 + 0.5).r;
        col = (col + amb) * 0.82 * (1.0 - 0.22 * grid) * pow(cdim, 2.4);
        col = mix(col, toLinear(vec3(0.72, 0.80, 0.88)), smoothstep(4.0, 19.0, length(world.xz)));
    } else {
        col = (col + amb) * (0.70 + 0.30 * smoothstep(-0.5, -0.15, local.y));
    }
    if (v_mode == 6) col = mix(col, toLinear(vec3(1.0, 0.80, 0.04)) * 1.35, 0.55);
    if (v_mode == 4) {
        vec3 edge = smoothstep(vec3(0.465), vec3(0.485), abs(local));
        float isEdge = step(1.5, edge.x + edge.y + edge.z);
        col = mix(col, toLinear(vec3(1.0, 0.84, 0.16)) * 1.40, 0.03 + 0.90 * isEdge);
    }
    pixel = vec4(col, 1.0);
}
