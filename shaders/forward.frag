#version 300 es
precision highp float;
in vec3 albedo, world, surface, local, v_color;
in vec4 v_shadow;
flat in highp int v_mode;
uniform sampler2D contactMap;
uniform sampler2D shadowMap;
uniform highp int lightCount, shadowEnabled;
uniform vec4 lights[8];
out vec4 pixel;
float hash(vec2 p) {
    vec3 q=fract(vec3(p.xyx)*vec3(.1031,.1030,.0973));
    q+=dot(q,q.yzx+33.33);
    return fract((q.x+q.y)*q.z);
}

vec3 skyline(vec2 uv) {
    vec3 sky=mix(vec3(1.,.73,.48),vec3(.37,.53,.71),uv.y);
    for(int k=0;k<3;++k) {
        float layer=float(k);
        vec2 p=uv*vec2(19.-4.*layer,1.);
        float height=.19+.54*hash(vec2(floor(p.x),layer+1.))-.085*layer;
        vec3 building=mix(vec3(.55,.53,.58),vec3(.13,.22,.3),layer*.5);
        vec2 unit=vec2(fract(p.x)*5.,p.y*21.);
        if(p.y<height && fract(p.x)>.08) {
            sky=building;
            if(all(lessThan(fract(unit),vec2(.56,.42))) && hash(floor(unit)+floor(p.x))>.62)
                sky=vec3(1.,.81,.53);
        }
    }
    return sky;
}

float lineGrid(vec2 p) {
    vec2 line=abs(fract(p-.5)-.5)/max(fwidth(p),vec2(.001));
    return 1.-smoothstep(.05,.9,min(line.x,line.y));
}

float shadowFactor(vec3 n, vec3 sunDir) {
    if (shadowEnabled == 0) return 1.0;
    vec3 proj = v_shadow.xyz / v_shadow.w * 0.5 + 0.5;
    if (proj.x < 0.01 || proj.x > 0.99 || proj.y < 0.01 || proj.y > 0.99 || proj.z > 0.998) return 1.0;
    float bias = max(0.0008 * (1.0 - max(dot(n, sunDir), 0.0)), 0.00025);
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
    if(v_mode==11) return skyline(local.xy+.5);
    if(v_mode==16) {
        vec2 p=local.xy;
        vec3 paint=v_color;
        if(length((p-vec2(.22,.16))*vec2(2.,1.))<.18) paint=vec3(.84,.34,.18);
        if(p.y<.11*cos(p.x*8.+.5)-.05) paint=vec3(.48,.58,.51);
        if(p.y<.1*sin(p.x*10.)-.21) paint=vec3(.16,.27,.26);
        return paint;
    }
    if(v_mode==10 || v_mode==15) return v_color*(.92+.16*local.y);
    if(v_mode==14) return v_color*(1.12+.04*sin(local.y*95.));
    vec3 base=v_color;
    vec2 uv=world.xz;
    if(v_mode==7 || v_mode==9) {
        vec2 board=vec2(world.x*.57,world.z*4.7);
        board.x+=hash(vec2(floor(board.y),1.));
        float grain=sin(world.z*124.+world.y*170.+sin(world.x*3.+world.z*5.)*1.7);
        base*=.98+.035*grain;
        if(v_mode==7) {
            base*=.94+.12*hash(floor(board));
            base*=1.-.18*lineGrid(board);
        }
    }
    if(v_mode==13) base*=1.-.21*lineGrid(uv*2.);
    if(v_mode==12) {
        float trim=max(abs(local.x),abs(local.z));
        if(trim>.44 && trim<.47) base*=vec3(.64,.62,.54);
        base*=.94+.10*hash(floor(uv*110.));
    }
    vec3 sunDir = normalize(vec3(-.45,1.,.46));
    float sf = mix(0.55, 1.0, shadowFactor(n, sunDir));
    vec3 light=vec3(.62,.60,.59)+vec3(.48,.44,.38)*max(dot(n,sunDir),0.)*sf;
    light+=vec3(.16,.16,.17)*max(dot(n,vec3(1.,0.,0.)),0.);
    vec3 warm=vec3(.98,.64,.29);
    for(int i=0;i<lightCount;i++) {
        vec3 d=lights[i].xyz-world;
        light+=warm*lights[i].w/(.52+dot(d,d));
    }
    float dim=texture(contactMap,uv/16.+.5).r;
    if(v_mode==7 || v_mode==12 || v_mode==13) {
        light*=dim;
        light*=.94+.09*smoothstep(.0,1.6,min(5.8-abs(world.x),3.6-abs(world.z)));
    } else {
        light*=mix(dim,1.,smoothstep(0.,.3,world.y));
        light*=.91+.09*smoothstep(-.5,-.15,local.y);
    }
    vec3 lit=base*light;
    vec3 bright=max(lit-.78,vec3(0.));
    return min(lit,vec3(.78))+.22*bright/(bright+.22);
}

void main() {
    if (v_mode==0) { pixel=vec4(albedo,1.); return; }
    vec3 n=normalize(surface);
    if (v_mode==3) { pixel=vec4(n*0.5+0.5,1.); return; }
    if (v_mode>=7) { pixel=vec4(finish(n),1.); return; }
    vec3 key=normalize(vec3(-0.45,0.9,0.55));
    float sf = mix(0.68, 1.0, shadowFactor(n, key));
    vec3 lamp=vec3(3.,3.,2.)-world;
    vec3 light=vec3(.49,.57,.7)+vec3(.62,.57,.44)*max(dot(n,key),0.)*sf;
    light+=vec3(1.,.6,.35)*max(dot(n,normalize(lamp)),0.)/(2.+dot(lamp,lamp)*.22);
    vec3 rgb=v_color*light;
    if (v_mode==2) {
        vec2 cell=abs(fract(world.xz-0.5)-0.5)/max(fwidth(world.xz),vec2(.0001));
        float grid=1.-smoothstep(.25,1.,min(cell.x,cell.y));
        rgb*=(1.-.135*grid)*texture(contactMap,world.xz/16.+.5).r;
        rgb=mix(rgb,vec3(.72,.8,.88),smoothstep(4.,19.,length(world.xz)));
    } else {
        rgb*=.86+.14*smoothstep(-.5,-.15,local.y);
    }
    if (v_mode==6) rgb=mix(rgb,vec3(1.,.8,.04),.65);
    if (v_mode==4) {
        vec3 edge=smoothstep(vec3(.465),vec3(.485),abs(local));
        rgb=mix(rgb,vec3(1.,.84,.16),.17+.83*step(1.5,edge.x+edge.y+edge.z));
    }
    pixel=vec4(rgb,1.);
}
