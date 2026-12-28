#include <GLES3/gl3.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static GLuint program, buffers[3], vao, texture;
static GLuint shadow_program, shadow_fbo, shadow_tex;
static GLuint ui_program, ui_vbo, ui_vao;
static GLint model, vp, light_vp_loc, color, mode, lights, light_count, instanced_loc, shadow_enabled_loc;
static GLint shadow_light_vp_loc, shadow_model_loc, shadow_instanced_loc, ui_screen;
static float *ui_scratch, *inst_scratch;
static size_t indices, ui_cap, inst_cap;
static int in_shadow_pass, has_shadow;

static GLuint shader(GLenum type, const char *path) {
    FILE *file=fopen(path,"rb");
    if (!file) { perror(path); return 0; }
    char source[32768], log[2048];
    size_t n=fread(source,1,sizeof source,file);
    int ok=feof(file) && !ferror(file);
    fclose(file);
    if (!ok) { fprintf(stderr,"Shader unreadable or too large: %s\n",path); return 0; }
    GLuint s=glCreateShader(type);
    const char *p=source;
    glShaderSource(s,1,&p,(GLint[]){(GLint)n});
    glCompileShader(s);
    glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if (ok) return s;
    glGetShaderInfoLog(s,sizeof log,NULL,log);
    fprintf(stderr,"%s: %s\n",path,log);
    glDeleteShader(s);
    return 0;
}

static GLuint link_program(const char *vert_path, const char *frag_path, const char *label) {
    GLuint vs=shader(GL_VERTEX_SHADER,vert_path);
    GLuint fs=shader(GL_FRAGMENT_SHADER,frag_path);
    GLuint prog=glCreateProgram();
    if (vs) { glAttachShader(prog,vs); glDeleteShader(vs); }
    if (fs) { glAttachShader(prog,fs); glDeleteShader(fs); }
    if (!vs || !fs) { glDeleteProgram(prog); return 0; }
    glLinkProgram(prog);
    GLint ok;
    glGetProgramiv(prog,GL_LINK_STATUS,&ok);
    if (ok) return prog;
    char log[2048];
    glGetProgramInfoLog(prog,sizeof log,NULL,log);
    fprintf(stderr,"%s link error: %s\n",label,log);
    glDeleteProgram(prog);
    return 0;
}

int32_t kairo_upload(const double *v,size_t nv,const uint32_t *ix,size_t ni,const uint8_t *pixels,size_t length) {
    printf("Renderer %s, %s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION));
    if (!nv || nv%9 || !ni || nv>10000000 || ni>10000000) return 0;
    for (size_t i=0;i<ni;i++) if (ix[i]>=nv/9) return 0;
    program=link_program("shaders/forward.vert","shaders/forward.frag","Forward");
    shadow_program=link_program("shaders/shadow.vert","shaders/shadow.frag","Shadow");
    ui_program=link_program("shaders/ui.vert","shaders/ui.frag","UI");
    if (!program || !shadow_program || !ui_program) return 0;

    glUseProgram(program);
    if (length && length!=256*256) return 0;
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1,&texture);
    glBindTexture(GL_TEXTURE_2D,texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    uint8_t white=255;
    int side=length ? 256 : 1;
    glTexImage2D(GL_TEXTURE_2D,0,GL_R8,side,side,0,GL_RED,GL_UNSIGNED_BYTE,length ? pixels : &white);
    glUniform1i(glGetUniformLocation(program,"contactMap"),0);
    glUniform1i(glGetUniformLocation(program,"shadowMap"),1);

    // 2048x2048 directional shadow depth map
    glActiveTexture(GL_TEXTURE1);
    glGenTextures(1,&shadow_tex);
    glBindTexture(GL_TEXTURE_2D,shadow_tex);
    glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,2048,2048,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,NULL);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1,&shadow_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER,shadow_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,shadow_tex,0);
    GLenum none=GL_NONE;
    glDrawBuffers(1,&none);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr,"Shadow framebuffer incomplete\n");
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        return 0;
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glActiveTexture(GL_TEXTURE0);

    vp=glGetUniformLocation(program,"vp");
    light_vp_loc=glGetUniformLocation(program,"lightVp");
    lights=glGetUniformLocation(program,"lights[0]");
    light_count=glGetUniformLocation(program,"lightCount");
    model=glGetUniformLocation(program,"model");
    color=glGetUniformLocation(program,"color");
    mode=glGetUniformLocation(program,"mode");
    instanced_loc=glGetUniformLocation(program,"instanced");
    shadow_enabled_loc=glGetUniformLocation(program,"shadowEnabled");
    shadow_light_vp_loc=glGetUniformLocation(shadow_program,"lightVp");
    shadow_model_loc=glGetUniformLocation(shadow_program,"model");
    shadow_instanced_loc=glGetUniformLocation(shadow_program,"instanced");
    ui_screen=glGetUniformLocation(ui_program,"screen");

    float *data=malloc(nv*sizeof(float));
    if (!data) return 0;
    for (size_t i=0;i<nv;i++) data[i]=(float)v[i];
    glGenVertexArrays(1,&vao);
    glBindVertexArray(vao);
    glGenBuffers(3,buffers);
    glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);
    glBufferData(GL_ARRAY_BUFFER,nv*sizeof(float),data,GL_STATIC_DRAW);
    free(data);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,buffers[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,ni*sizeof(*ix),ix,GL_STATIC_DRAW);
    indices=ni;
    for (uintptr_t i=0;i<3;i++) {
        glEnableVertexAttribArray((GLuint)i);
        glVertexAttribPointer((GLuint)i,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(i*3*sizeof(float)));
    }
    // Instance buffer (VBO 2): 4x vec4 model columns + 1x vec4(rgb, mode) = 20 floats.
    // Leave attributes 3..7 disabled by default so non-instanced kairo_draw never reads a 0-byte VBO.
    glBindBuffer(GL_ARRAY_BUFFER,buffers[2]);
    glBufferData(GL_ARRAY_BUFFER,0,NULL,GL_STREAM_DRAW);
    for (uintptr_t i=0;i<5;i++) {
        glVertexAttribPointer((GLuint)(3+i),4,GL_FLOAT,GL_FALSE,20*sizeof(float),(void*)(i*4*sizeof(float)));
        glVertexAttribDivisor((GLuint)(3+i),1);
        glDisableVertexAttribArray((GLuint)(3+i));
    }

    glGenVertexArrays(1,&ui_vao);
    glBindVertexArray(ui_vao);
    glGenBuffers(1,&ui_vbo);
    glBindBuffer(GL_ARRAY_BUFFER,ui_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,6*sizeof(float),(void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,6*sizeof(float),(void*)(2*sizeof(float)));
    glBindVertexArray(vao);
    glUseProgram(program);
    in_shadow_pass=0;
    has_shadow=0;
    return glGetError()==GL_NO_ERROR;
}

int32_t kairo_reupload(const double *v,size_t nv,const uint32_t *ix,size_t ni) {
    if (!vao || !nv || nv%9 || !ni || nv>10000000 || ni>10000000) return 0;
    for (size_t i=0;i<ni;i++) if (ix[i]>=nv/9) return 0;
    float *data=malloc(nv*sizeof(float));
    if (!data) return 0;
    for (size_t i=0;i<nv;i++) data[i]=(float)v[i];
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);
    glBufferData(GL_ARRAY_BUFFER,nv*sizeof(float),data,GL_STATIC_DRAW);
    free(data);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,buffers[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,ni*sizeof(*ix),ix,GL_STATIC_DRAW);
    indices=ni;
    return glGetError()==GL_NO_ERROR;
}

void kairo_release(void) {
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glDeleteVertexArrays(1,&vao);
    glDeleteBuffers(3,buffers);
    glDeleteTextures(1,&texture);
    glDeleteTextures(1,&shadow_tex);
    glDeleteFramebuffers(1,&shadow_fbo);
    glDeleteProgram(program);
    glDeleteProgram(shadow_program);
    glDeleteVertexArrays(1,&ui_vao);
    glDeleteBuffers(1,&ui_vbo);
    glDeleteProgram(ui_program);
    free(ui_scratch);
    free(inst_scratch);
    ui_scratch=NULL;
    inst_scratch=NULL;
    ui_cap=0;
    inst_cap=0;
    texture=shadow_tex=shadow_fbo=0;
    vao=program=shadow_program=buffers[0]=buffers[1]=buffers[2]=0;
    ui_vao=ui_vbo=ui_program=0;
    in_shadow_pass=has_shadow=0;
}

void kairo_viewport(int32_t x,int32_t y,int32_t w,int32_t h) {
    glViewport(x,y,w,h);
}

void kairo_clear_depth(void) {
    glClear(GL_DEPTH_BUFFER_BIT);
}

void kairo_shadow_begin(const double *light_vp,size_t n) {
    if (n!=16 || !shadow_fbo) return;
    float f[16];
    for (int i=0;i<16;i++) f[i]=(float)light_vp[i];
    glUseProgram(program);
    glUniformMatrix4fv(light_vp_loc,1,GL_FALSE,f);
    glBindFramebuffer(GL_FRAMEBUFFER,shadow_fbo);
    glViewport(0,0,2048,2048);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f,2.0f);
    glClear(GL_DEPTH_BUFFER_BIT);
    glUseProgram(shadow_program);
    glUniformMatrix4fv(shadow_light_vp_loc,1,GL_FALSE,f);
    glBindVertexArray(vao);
    in_shadow_pass=1;
}

void kairo_shadow_end(void) {
    if (!in_shadow_pass) return;
    glDisable(GL_POLYGON_OFFSET_FILL);
    glCullFace(GL_BACK);
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glUseProgram(program);
    glBindVertexArray(vao);
    in_shadow_pass=0;
    has_shadow=1;
    glUniform1i(shadow_enabled_loc,1);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D,shadow_tex);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,texture);
}

void kairo_begin(int32_t depth,double r,double g,double b) {
    extern double kairo_axis(int32_t);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glCullFace(GL_BACK);
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glViewport(0,0,kairo_axis(0),kairo_axis(1));
    glClearColor(r,g,b,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glUseProgram(program);
    glBindVertexArray(vao);
    in_shadow_pass=0;
    glUniform1i(shadow_enabled_loc,has_shadow);
    has_shadow=0;
    if (depth) { glEnable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE); }
    else { glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); }
}

int32_t kairo_ui(const double *verts,size_t n) {
    extern double kairo_axis(int32_t);
    if (!n) return 1;
    if (n%18) return 0;
    int w=(int)kairo_axis(0), h=(int)kairo_axis(1);
    if (w<=0 || h<=0) return 1;
    if (n>ui_cap) {
        float *grown=realloc(ui_scratch,n*sizeof(float));
        if (!grown) return 0;
        ui_scratch=grown;
        ui_cap=n;
    }
    for (size_t i=0;i<n;i++) ui_scratch[i]=(float)verts[i];
    glViewport(0,0,w,h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(ui_program);
    glUniform2f(ui_screen,(float)w,(float)h);
    glBindVertexArray(ui_vao);
    glBindBuffer(GL_ARRAY_BUFFER,ui_vbo);
    glBufferData(GL_ARRAY_BUFFER,n*sizeof(float),ui_scratch,GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES,0,(GLsizei)(n/6));
    glDisable(GL_BLEND);
    glBindVertexArray(vao);
    glUseProgram(program);
    GLenum err=glGetError();
    if (err) fprintf(stderr,"GL ui draw error 0x%x\n",err);
    return !err;
}

void kairo_matrix(int32_t slot,const double *m,size_t n) {
    if (n!=16) return;
    float f[16];
    for (int i=0;i<16;i++) f[i]=(float)m[i];
    if (in_shadow_pass) {
        if (slot) glUniformMatrix4fv(shadow_model_loc,1,GL_FALSE,f);
        return;
    }
    glUniformMatrix4fv(slot ? model : vp,1,GL_FALSE,f);
}

int32_t kairo_draw(uint32_t first,uint32_t count,int32_t kind,double r,double g,double b) {
    if ((uint64_t)first+count>indices) return 0;
    if (in_shadow_pass) {
        glUniform1i(shadow_instanced_loc,0);
    } else {
        glUniform1i(instanced_loc,0);
        glUniform3f(color,r,g,b);
        glUniform1i(mode,kind);
    }
    glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_INT,(void*)((uintptr_t)first*4));
    GLenum err=glGetError();
    if (err) fprintf(stderr,"GL draw error 0x%x\n",err);
    return !err;
}

int32_t kairo_draw_instanced(uint32_t first,uint32_t count,const double *instances,size_t n) {
    if (!n) return 1;
    if ((uint64_t)first+count>indices || n%20) return 0;
    if (n>inst_cap) {
        float *grown=realloc(inst_scratch,n*sizeof(float));
        if (!grown) return 0;
        inst_scratch=grown;
        inst_cap=n;
    }
    for (size_t i=0;i<n;i++) inst_scratch[i]=(float)instances[i];
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER,buffers[2]);
    glBufferData(GL_ARRAY_BUFFER,n*sizeof(float),inst_scratch,GL_STREAM_DRAW);
    for (GLuint a=3;a<8;a++) glEnableVertexAttribArray(a);
    glUniform1i(in_shadow_pass ? shadow_instanced_loc : instanced_loc,1);
    glDrawElementsInstanced(GL_TRIANGLES,count,GL_UNSIGNED_INT,(void*)((uintptr_t)first*4),(GLsizei)(n/20));
    glUniform1i(in_shadow_pass ? shadow_instanced_loc : instanced_loc,0);
    for (GLuint a=3;a<8;a++) glDisableVertexAttribArray(a);
    GLenum err=glGetError();
    if (err) fprintf(stderr,"GL instanced draw error 0x%x\n",err);
    return !err;
}

int32_t kairo_capture(void) {
    extern double kairo_axis(int32_t);
    int w=(int)kairo_axis(0), h=(int)kairo_axis(1);
    const char *path=getenv("KAIRO_CAPTURE");
    if (w<=0 || h<=0 || !path || !*path) return 0;
    glViewport(0,0,w,h);
    unsigned char *pixels=malloc((size_t)w*h*4);
    if (!pixels) return 0;
    glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    FILE *f=fopen(path,"wb");
    if (!f) { perror("Screenshot"); free(pixels); return 0; }
    fprintf(f,"P6\n%d %d\n255\n",w,h);
    for (int y=h-1;y>=0;y--) {
        unsigned char *row=pixels+(size_t)y*w*4;
        for (int x=0;x<w;x++)
            for (int c=0;c<3;c++) row[x*3+c]=row[x*4+c];
        if (fwrite(row,3,w,f)!=(size_t)w) { free(pixels); fclose(f); return 0; }
    }
    free(pixels);
    return fclose(f)==0 && glGetError()==GL_NO_ERROR;
}

void kairo_texture(const uint8_t *pixels,size_t length) {
    if (length==256*256) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,256,256,GL_RED,GL_UNSIGNED_BYTE,pixels);
    }
}

void kairo_lights(const double *data,size_t n) {
    if (n>32 || n%4) return;
    float packed[32];
    for (size_t i=0;i<n;i++) packed[i]=(float)data[i];
    glUniform1i(light_count,(GLint)(n/4));
    if (n) glUniform4fv(lights,(GLsizei)(n/4),packed);
}
