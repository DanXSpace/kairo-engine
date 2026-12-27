#include <GLES3/gl3.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static GLuint program, buffers[2], vao, texture;
static GLuint ui_program, ui_vbo, ui_vao;
static GLint model, vp, color, mode, lights, light_count, ui_screen;
static float *ui_scratch;
static size_t indices, ui_cap;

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

int32_t kairo_upload(const double *v,size_t nv,const uint32_t *ix,size_t ni,const uint8_t *pixels,size_t length) {
    printf("Renderer %s, %s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION));
    if (!nv || nv%9 || !ni || nv>10000000 || ni>10000000) return 0;
    for (size_t i=0;i<ni;i++) if (ix[i]>=nv/9) return 0;
    GLuint vs=shader(GL_VERTEX_SHADER,"shaders/forward.vert");
    GLuint fs=shader(GL_FRAGMENT_SHADER,"shaders/forward.frag");
    program=glCreateProgram();
    if (vs) { glAttachShader(program,vs); glDeleteShader(vs); }
    if (fs) { glAttachShader(program,fs); glDeleteShader(fs); }
    if (!vs || !fs) return 0;
    glLinkProgram(program);
    GLint ok;
    glGetProgramiv(program,GL_LINK_STATUS,&ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(program,sizeof log,NULL,log);
        fprintf(stderr,"Link error: %s\n",log);
        return 0;
    }
    glUseProgram(program);
    if (length && length!=256*256) return 0;
    glGenTextures(1,&texture);
    glBindTexture(GL_TEXTURE_2D,texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    uint8_t white=255;
    int side=length ? 256 : 1;
    glTexImage2D(GL_TEXTURE_2D,0,GL_R8,side,side,0,GL_RED,GL_UNSIGNED_BYTE,length ? pixels : &white);
    vp=glGetUniformLocation(program,"vp");
    lights=glGetUniformLocation(program,"lights[0]");
    light_count=glGetUniformLocation(program,"lightCount");
    model=glGetUniformLocation(program,"model");
    color=glGetUniformLocation(program,"color");
    mode=glGetUniformLocation(program,"mode");
    float *data=malloc(nv*sizeof(float));
    if (!data) return 0;
    for (size_t i=0;i<nv;i++) data[i]=(float)v[i];
    glGenVertexArrays(1,&vao);
    glBindVertexArray(vao);
    glGenBuffers(2,buffers);
    glBindBuffer(GL_ARRAY_BUFFER,buffers[0]);
    glBufferData(GL_ARRAY_BUFFER,nv*sizeof(float),data,GL_STATIC_DRAW);
    free(data);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,buffers[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,ni*sizeof(*ix),ix,GL_STATIC_DRAW);
    indices=ni;
    for (uintptr_t i=0;i<3;i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i,3,GL_FLOAT,GL_FALSE,9*sizeof(float),(void*)(i*3*sizeof(float)));
    }
    GLuint uvs=shader(GL_VERTEX_SHADER,"shaders/ui.vert");
    GLuint ufs=shader(GL_FRAGMENT_SHADER,"shaders/ui.frag");
    ui_program=glCreateProgram();
    if (uvs) { glAttachShader(ui_program,uvs); glDeleteShader(uvs); }
    if (ufs) { glAttachShader(ui_program,ufs); glDeleteShader(ufs); }
    if (!uvs || !ufs) return 0;
    glLinkProgram(ui_program);
    glGetProgramiv(ui_program,GL_LINK_STATUS,&ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(ui_program,sizeof log,NULL,log);
        fprintf(stderr,"UI link error: %s\n",log);
        return 0;
    }
    ui_screen=glGetUniformLocation(ui_program,"screen");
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
    return glGetError()==GL_NO_ERROR;
}

void kairo_release(void) {
    glUseProgram(0);
    glDeleteVertexArrays(1,&vao);
    glDeleteBuffers(2,buffers);
    glDeleteTextures(1,&texture);
    texture=0;
    glDeleteProgram(program);
    glDeleteVertexArrays(1,&ui_vao);
    glDeleteBuffers(1,&ui_vbo);
    glDeleteProgram(ui_program);
    free(ui_scratch);
    ui_scratch=NULL;
    ui_cap=0;
    vao=program=buffers[0]=buffers[1]=0;
    ui_vao=ui_vbo=ui_program=0;
}

void kairo_viewport(int32_t x,int32_t y,int32_t w,int32_t h) {
    glViewport(x,y,w,h);
}

void kairo_clear_depth(void) {
    glClear(GL_DEPTH_BUFFER_BIT);
}

void kairo_begin(int32_t depth,double r,double g,double b) {
    extern double kairo_axis(int32_t);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glViewport(0,0,kairo_axis(0),kairo_axis(1));
    glClearColor(r,g,b,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glUseProgram(program);
    glBindVertexArray(vao);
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
    glUniformMatrix4fv(slot ? model : vp,1,GL_FALSE,f);
}

int32_t kairo_draw(uint32_t first,uint32_t count,int32_t kind,double r,double g,double b) {
    if ((uint64_t)first+count>indices) return 0;
    glUniform3f(color,r,g,b);
    glUniform1i(mode,kind);
    glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_INT,(void*)((uintptr_t)first*4));
    GLenum err=glGetError();
    if (err) fprintf(stderr,"GL draw error 0x%x\n",err);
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
    if (length==256*256)
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,256,256,GL_RED,GL_UNSIGNED_BYTE,pixels);
}

void kairo_lights(const double *data,size_t n) {
    if (n>32 || n%4) return;
    float packed[32];
    for (size_t i=0;i<n;i++) packed[i]=(float)data[i];
    glUniform1i(light_count,(GLint)(n/4));
    if (n) glUniform4fv(lights,(GLsizei)(n/4),packed);
}
