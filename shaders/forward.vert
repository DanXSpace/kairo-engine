#version 300 es
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 tint;
uniform mat4 model, vp;
uniform highp int mode;
out vec3 albedo, world, surface, local;
void main() {
    albedo=tint;
    local=position;
    world=(model*vec4(position,1.)).xyz;
    surface=vec3(0.,1.,0.);
    if (mode==0) {
        gl_Position=vec4(position,1.);
    } else {
        surface=transpose(inverse(mat3(model)))*normal;
        gl_Position=vp*vec4(world,1.);
    }
}
