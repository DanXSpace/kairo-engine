#define _POSIX_C_SOURCE 200809L
#include <GLES3/gl3.h>
#include <stdint.h>
#include <png.h>
#include <turbojpeg.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <limits.h>

static GLuint program, buffers[3], vao, texture;
static GLuint mat_tex[3]; // 0=albedo, 1=normal, 2=orm
static GLuint shadow_program, shadow_fbo, shadow_tex;
static GLuint ui_program, ui_vbo, ui_vao;
static GLuint ssao_program, bloom_extract_program, bloom_blur_program, composite_program, post_vao;
static GLuint hdr_fbo, hdr_color, hdr_depth, hdr_surface;
static float scene_vp[16], scene_inverse[16];
static GLuint ssao_fbo, ssao_tex;
static GLuint bloom_fbo[2], bloom_tex[2];
static int hdr_w, hdr_h, hdr_ready, in_hdr_pass, has_mat_tex;

static GLint city_blocks, city_count;
static GLint model, vp, light_vp_loc, color, mode, lights, light_count, instanced_loc, shadow_enabled_loc;
static GLint cam_time_loc, has_mat_tex_loc;
static GLint shadow_light_vp_loc, shadow_model_loc, shadow_instanced_loc, ui_screen;
static GLint ssao_inv_loc, blur_dir_loc, comp_inv_loc, comp_enabled_loc;
static float *ui_scratch, *inst_scratch;
static size_t indices, ui_cap, inst_cap;
static int in_shadow_pass, has_shadow;

// One GPU texture per compressed image. Blood assigns IDs, resolves references,
// selects the four maps per draw and owns the image/scene lifetime.
static GLuint images[65], tangent_vbo, environment[3];
static size_t vertex_count;

static int decode_image(const uint8_t *src,size_t len,uint8_t **out,int *w,int *h) {
    if (len<8 || len>33554432) return 0;
    if (!png_sig_cmp(src,0,8)) {
        png_image img={0};
        img.version=PNG_IMAGE_VERSION;
        if (!png_image_begin_read_from_memory(&img,src,len)) { png_image_free(&img); return 0; }
        img.format=PNG_FORMAT_RGBA;
        int ok=img.width<=4096 && img.height<=4096;
        if (ok) {
            *w=(int)img.width; *h=(int)img.height;
            *out=malloc(PNG_IMAGE_SIZE(img));
            ok=*out && png_image_finish_read(&img,NULL,*out,0,NULL);
        }
        png_image_free(&img);
        return ok;
    }
    tjhandle decoder=tjInitDecompress();
    if (!decoder) return 0;
    int subsamp,space;
    int ok=tjDecompressHeader3(decoder,src,len,w,h,&subsamp,&space)==0 &&
           *w>0 && *h>0 && *w<=4096 && *h<=4096;
    if (ok) {
        *out=malloc((size_t)*w * *h * 4);
        ok=*out && tjDecompress2(decoder,src,len,*out,*w,0,*h,TJPF_RGBA,TJFLAG_STOPONWARNING)==0;
    }
    tjDestroy(decoder);
    return ok;
}

int32_t kairo_image(int32_t id,const uint8_t *src,size_t len) {
    if (id<1 || id>64 || !src) return 0;
    uint8_t *pixels=NULL;
    int w,h;
    if (!decode_image(src,len,&pixels,&w,&h)) { free(pixels); return 0; }
    glActiveTexture(GL_TEXTURE0);
    if (!images[id]) glGenTextures(1,&images[id]);
    glBindTexture(GL_TEXTURE_2D,images[id]);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    free(pixels);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glBindTexture(GL_TEXTURE_2D,texture);
    return glGetError()==GL_NO_ERROR;
}

int32_t kairo_tangents(const double *data,size_t n) {
    if (!n || n%4 || n>vertex_count*4) return 0;
    float *f=calloc(vertex_count*4,sizeof(float));
    if (!f) return 0;
    for (size_t i=0;i<n;i++) f[i]=(float)data[i];
    glBindVertexArray(vao);
    if (!tangent_vbo) glGenBuffers(1,&tangent_vbo);
    glBindBuffer(GL_ARRAY_BUFFER,tangent_vbo);
    glBufferData(GL_ARRAY_BUFFER,vertex_count*4*sizeof(float),f,GL_STATIC_DRAW);
    free(f);
    glVertexAttribPointer(8,4,GL_FLOAT,GL_FALSE,0,NULL);
    glEnableVertexAttribArray(8);
    return glGetError()==GL_NO_ERROR;
}

void kairo_surface(const int32_t *ids,size_t count,const double *params,size_t n) {
    GLuint prog=in_shadow_pass ? shadow_program : program;
    GLint active=glGetUniformLocation(prog,"imported");
    if (count!=6 || n!=12) {
        glUniform1i(active,0);
        if (!in_shadow_pass) {
            glEnable(GL_CULL_FACE);
            glDisable(GL_BLEND);
            glDepthMask(GL_TRUE);
            glUniform1i(glGetUniformLocation(prog,"alphaBlended"),0);
            glUniform3f(glGetUniformLocation(prog,"emissiveFactor"),0.0f,0.0f,0.0f);
        }
        return;
    }
    for (int i=0;i<4;i++) {
        if (ids[i]<0 || ids[i]>64) return;
        glActiveTexture(GL_TEXTURE5+i);
        glBindTexture(GL_TEXTURE_2D,images[ids[i]]);
    }
    glActiveTexture(GL_TEXTURE0);
    if (!in_shadow_pass) {
        if (ids[4]) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
        if (ids[5]) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
        } else {
            glDisable(GL_BLEND);
            glDepthMask(GL_TRUE);
        }
        glUniform4i(glGetUniformLocation(prog,"maps"),ids[0],ids[1],ids[2],ids[3]);
        glUniform4f(glGetUniformLocation(prog,"factors"),(float)params[4],(float)params[5],(float)params[6],(float)params[7]);
        glUniform3f(glGetUniformLocation(prog,"emissiveFactor"),(float)params[9],(float)params[10],(float)params[11]);
        glUniform1i(glGetUniformLocation(prog,"alphaBlended"),ids[5]!=0);
    }
    glUniform1i(active,1);
    glUniform4f(glGetUniformLocation(prog,"baseFactor"),(float)params[0],(float)params[1],(float)params[2],(float)params[3]);
    glUniform1f(glGetUniformLocation(prog,"cutoff"),(float)params[8]);
    glUniform1i(glGetUniformLocation(prog,"colorMapped"),ids[0]!=0);
}

static void clamp_sampler(GLenum target,GLint filter) {
    glTexParameteri(target,GL_TEXTURE_MIN_FILTER,filter);
    glTexParameteri(target,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(target,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(target,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}

int32_t kairo_environment(const uint8_t *data,size_t len,int32_t floor_id) {
    if (len!=6u*6u*(21845+32*32)+128u*128u*4 || floor_id<1 || floor_id>61) return 0;
    glUseProgram(program);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    if (!environment[0]) glGenTextures(3,environment);
    for (int cube=0;cube<2;cube++) {
        glActiveTexture(GL_TEXTURE9+cube);
        glBindTexture(GL_TEXTURE_CUBE_MAP,environment[cube]);
        clamp_sampler(GL_TEXTURE_CUBE_MAP,cube?GL_LINEAR:GL_LINEAR_MIPMAP_LINEAR);
        for (int i=0,side=cube?32:128;i<(cube?1:8);i++,side/=2) {
            for (int face=0;face<6;face++) {
                glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X+face,i,GL_RGB16F,side,side,0,GL_RGB,GL_HALF_FLOAT,data);
                data+=side*side*6;
            }
        }
    }
    glActiveTexture(GL_TEXTURE11);
    glBindTexture(GL_TEXTURE_2D,environment[2]);
    clamp_sampler(GL_TEXTURE_2D,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RG16F,128,128,0,GL_RG,GL_HALF_FLOAT,data);
    for (int i=0;i<4;i++) {
        glActiveTexture(GL_TEXTURE12+i);
        glBindTexture(GL_TEXTURE_2D,images[floor_id+i]);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT,4);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(program,"hasEnvironment"),1);
    return glGetError()==GL_NO_ERROR;
}

static int resolve_shader_root(char *out, size_t cap) {
    out[0] = '\0';
    const char *env = getenv("KAIRO_ROOT");
    if (env && *env) {
        size_t len = strlen(env);
        while (len > 1 && env[len - 1] == '/') len--;
        if (len >= cap) {
            fprintf(stderr, "KAIRO_ROOT path too long\n");
            return 0;
        }
        memcpy(out, env, len);
        out[len] = '\0';
        return 1;
    }
    if (access("shaders/forward.vert", R_OK) == 0) return 1;
    char exe[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) return 1;
    exe[n] = '\0';
    char probe[PATH_MAX];
    for (int depth = 0; depth < 6; depth++) {
        char *slash = strrchr(exe, '/');
        if (!slash) break;
        if (slash == exe) exe[1] = '\0';
        else *slash = '\0';
        const char *sep = (exe[0] == '/' && exe[1] == '\0') ? "" : "/";
        int w = snprintf(probe, sizeof probe, "%s%sshaders/forward.vert", exe, sep);
        if (w > 0 && (size_t)w < sizeof probe && access(probe, R_OK) == 0) {
            if (strlen(exe) >= cap) return 0;
            strcpy(out, exe);
            return 1;
        }
        w = snprintf(probe, sizeof probe, "%s%sshare/kairo/shaders/forward.vert", exe, sep);
        if (w > 0 && (size_t)w < sizeof probe && access(probe, R_OK) == 0) {
            int rw = snprintf(out, cap, "%s%sshare/kairo", exe, sep);
            return rw > 0 && (size_t)rw < cap;
        }
        if (exe[0] == '/' && exe[1] == '\0') break;
    }
    return 1;
}

static int read_shader(const char *path, char *source, size_t capacity) {
    char root[PATH_MAX], full[PATH_MAX];
    if (!resolve_shader_root(root, sizeof root)) return 0;
    const char *target = path;
    if (root[0]) {
        const char *sep = (root[0] == '/' && root[1] == '\0') ? "" : "/";
        int w = snprintf(full, sizeof full, "%s%s%s", root, sep, path);
        if (w <= 0 || (size_t)w >= sizeof full) {
            fprintf(stderr, "Shader path too long: %s/%s\n", root, path);
            return 0;
        }
        target = full;
    }
    FILE *file=fopen(target,"rb");
    if (!file) { perror(target); return 0; }
    size_t n=fread(source,1,capacity,file);
    int ok=n<capacity && feof(file) && !ferror(file);
    fclose(file);
    if (!ok) { fprintf(stderr,"Shader unreadable or too large: %s\n",target); return 0; }
    source[n]='\0';
    return 1;
}

static GLuint shader(GLenum type, const char *path) {
    char source[32768], skinning[4096], log[2048];
    if (!read_shader(path,source,sizeof source)) return 0;
    // GLES accepts multiple source strings but has no standard #include.
    static const char marker[]="#include \"skinning.glsl\"";
    const char *parts[]={source,NULL,NULL};
    char *include=strstr(source,marker);
    if (include) {
        if (!read_shader("shaders/skinning.glsl",skinning,sizeof skinning)) return 0;
        *include='\0';
        parts[1]=skinning;
        parts[2]=include+sizeof marker-1;
    }
    GLuint s=glCreateShader(type);
    glShaderSource(s,include?3:1,parts,NULL);
    GLint ok;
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

static void destroy_hdr_targets(void) {
    if (hdr_fbo) glDeleteFramebuffers(1,&hdr_fbo);
    if (hdr_color) glDeleteTextures(1,&hdr_color);
    if (hdr_surface) glDeleteTextures(1,&hdr_surface);
    hdr_surface=0;
    if (hdr_depth) glDeleteTextures(1,&hdr_depth);
    if (ssao_fbo) glDeleteFramebuffers(1,&ssao_fbo);
    if (ssao_tex) glDeleteTextures(1,&ssao_tex);
    if (bloom_fbo[0] || bloom_fbo[1]) glDeleteFramebuffers(2,bloom_fbo);
    if (bloom_tex[0] || bloom_tex[1]) glDeleteTextures(2,bloom_tex);
    hdr_fbo=hdr_color=hdr_depth=ssao_fbo=ssao_tex=0;
    bloom_fbo[0]=bloom_fbo[1]=bloom_tex[0]=bloom_tex[1]=0;
    hdr_w=hdr_h=hdr_ready=in_hdr_pass=0;
}

static int create_color_fbo(GLuint *fbo, GLuint *tex, GLenum internal_fmt, GLenum fmt, GLenum type, int w, int h) {
    glGenTextures(1,tex);
    glBindTexture(GL_TEXTURE_2D,*tex);
    glTexImage2D(GL_TEXTURE_2D,0,(GLint)internal_fmt,w,h,0,fmt,type,NULL);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1,fbo);
    glBindFramebuffer(GL_FRAMEBUFFER,*fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,*tex,0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
}

static void ensure_hdr_targets(int w, int h) {
    if (w<=0 || h<=0) return;
    if (hdr_ready && hdr_w==w && hdr_h==h) return;
    destroy_hdr_targets();
    // Main HDR scene color + sampled depth FBO (try RGBA16F first, fallback to RGBA8).
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1,&hdr_color);
    glBindTexture(GL_TEXTURE_2D,hdr_color);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,w,h,0,GL_RGBA,GL_HALF_FLOAT,NULL);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);

    glGenTextures(1,&hdr_depth);
    glBindTexture(GL_TEXTURE_2D,hdr_depth);
    glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,w,h,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,NULL);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);

    glGenFramebuffers(1,&hdr_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER,hdr_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,hdr_color,0);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,hdr_depth,0);
    glGenTextures(1,&hdr_surface);
    glBindTexture(GL_TEXTURE_2D,hdr_surface);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT1,GL_TEXTURE_2D,hdr_surface,0);
    const GLenum targets[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2,targets);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) {
        glBindTexture(GL_TEXTURE_2D,hdr_color);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) {
            glBindFramebuffer(GL_FRAMEBUFFER,0);
            destroy_hdr_targets();
            return;
        }
    }

    int bw=w>1 ? w/2 : 1, bh=h>1 ? h/2 : 1;
    if (!create_color_fbo(&ssao_fbo,&ssao_tex,GL_RGBA8,GL_RGBA,GL_UNSIGNED_BYTE,w,h)) {
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        destroy_hdr_targets();
        return;
    }
    GLenum b_ifmt=GL_RGBA16F, b_type=GL_HALF_FLOAT;
    if (!create_color_fbo(&bloom_fbo[0],&bloom_tex[0],b_ifmt,GL_RGBA,b_type,bw,bh)) {
        glDeleteFramebuffers(1,&bloom_fbo[0]); bloom_fbo[0]=0;
        glDeleteTextures(1,&bloom_tex[0]); bloom_tex[0]=0;
        b_ifmt=GL_RGBA8; b_type=GL_UNSIGNED_BYTE;
        if (!create_color_fbo(&bloom_fbo[0],&bloom_tex[0],b_ifmt,GL_RGBA,b_type,bw,bh)) {
            glBindFramebuffer(GL_FRAMEBUFFER,0);
            destroy_hdr_targets();
            return;
        }
    }
    if (!create_color_fbo(&bloom_fbo[1],&bloom_tex[1],b_ifmt,GL_RGBA,b_type,bw,bh)) {
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        destroy_hdr_targets();
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glBindTexture(GL_TEXTURE_2D,texture);
    hdr_w=w; hdr_h=h; hdr_ready=1;
    // Drain any fallback probe GL error cleanly.
    while (glGetError()!=GL_NO_ERROR) {}
}

static void init_default_mat_tex(int slot, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    uint8_t px[4]={r,g,b,a};
    glActiveTexture((GLenum)(GL_TEXTURE2+slot));
    glGenTextures(1,&mat_tex[slot]);
    glBindTexture(GL_TEXTURE_2D,mat_tex[slot]);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,px);
}

int32_t kairo_upload(const double *v,size_t nv,const uint32_t *ix,size_t ni,const uint8_t *pixels,size_t length) {
    printf("Renderer %s, %s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION));
    if (!nv || nv%9 || !ni || nv>10000000 || ni>10000000) return 0;
    for (size_t i=0;i<ni;i++) if (ix[i]>=nv/9) return 0;
    program=link_program("shaders/forward.vert","shaders/forward.frag","Forward");
    shadow_program=link_program("shaders/shadow.vert","shaders/shadow.frag","Shadow");
    ui_program=link_program("shaders/ui.vert","shaders/ui.frag","UI");
    ssao_program=link_program("shaders/post.vert","shaders/ssao.frag","SSAO");
    bloom_extract_program=link_program("shaders/post.vert","shaders/bloom_extract.frag","BloomExtract");
    bloom_blur_program=link_program("shaders/post.vert","shaders/bloom_blur.frag","BloomBlur");
    composite_program=link_program("shaders/post.vert","shaders/composite.frag","Composite");
    if (!program || !shadow_program || !ui_program || !ssao_program ||
        !bloom_extract_program || !bloom_blur_program || !composite_program) return 0;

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
    glUniform1i(glGetUniformLocation(program,"texAlbedo"),2);
    glUniform1i(glGetUniformLocation(program,"texNormal"),3);
    glUniform1i(glGetUniformLocation(program,"texOrm"),4);

    const char *names[]={"baseMap","normalMap","mrMap","aoMap","envSpec","envDiffuse","brdfMap","woodColor","woodNormal","woodOrm","cityMap"};
    for (int i=0;i<11;i++) glUniform1i(glGetUniformLocation(program,names[i]),5+i);
    glUseProgram(shadow_program);
    glUniform1i(glGetUniformLocation(shadow_program,"baseMap"),5);
    glUseProgram(program);

    // Default 1x1 PBR material maps (white albedo, flat normal, full AO / 0.5 roughness / 0 metallic).
    init_default_mat_tex(0,255,255,255,255);
    init_default_mat_tex(1,128,128,255,255);
    init_default_mat_tex(2,255,140,0,255);
    has_mat_tex=0;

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
    city_blocks=glGetUniformLocation(program,"cityBlocks[0]");
    city_count=glGetUniformLocation(program,"cityCount");
    lights=glGetUniformLocation(program,"lights[0]");
    light_count=glGetUniformLocation(program,"lightCount");
    model=glGetUniformLocation(program,"model");
    color=glGetUniformLocation(program,"color");
    mode=glGetUniformLocation(program,"mode");
    instanced_loc=glGetUniformLocation(program,"instanced");
    shadow_enabled_loc=glGetUniformLocation(program,"shadowEnabled");
    cam_time_loc=glGetUniformLocation(program,"camTime");
    has_mat_tex_loc=glGetUniformLocation(program,"hasMaterialTex");
    glUniform4f(cam_time_loc,0.0f,4.0f,6.0f,0.0f);
    glUniform1i(has_mat_tex_loc,0);

    shadow_light_vp_loc=glGetUniformLocation(shadow_program,"lightVp");
    shadow_model_loc=glGetUniformLocation(shadow_program,"model");
    shadow_instanced_loc=glGetUniformLocation(shadow_program,"instanced");
    ui_screen=glGetUniformLocation(ui_program,"screen");

    glUseProgram(ssao_program);
    glUniform1i(glGetUniformLocation(ssao_program,"depthMap"),0);
    glUniform1i(glGetUniformLocation(ssao_program,"sceneColor"),1);
    glUniform1i(glGetUniformLocation(ssao_program,"sceneSurface"),2);
    ssao_inv_loc=glGetUniformLocation(ssao_program,"invSize");

    glUseProgram(bloom_extract_program);
    glUniform1i(glGetUniformLocation(bloom_extract_program,"hdrMap"),0);

    glUseProgram(bloom_blur_program);
    glUniform1i(glGetUniformLocation(bloom_blur_program,"srcMap"),0);
    blur_dir_loc=glGetUniformLocation(bloom_blur_program,"texelDir");

    glUseProgram(composite_program);
    glUniform1i(glGetUniformLocation(composite_program,"hdrMap"),0);
    glUniform1i(glGetUniformLocation(composite_program,"depthMap"),1);
    glUniform1i(glGetUniformLocation(composite_program,"ssaoMap"),2);
    glUniform1i(glGetUniformLocation(composite_program,"bloomMap"),3);
    comp_inv_loc=glGetUniformLocation(composite_program,"invSize");
    comp_enabled_loc=glGetUniformLocation(composite_program,"postEnabled");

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
    indices=ni; vertex_count=nv/9;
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

    glGenVertexArrays(1,&post_vao);
    glBindVertexArray(vao);
    glUseProgram(program);
    in_shadow_pass=0;
    has_shadow=0;
    in_hdr_pass=0;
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
    indices=ni; vertex_count=nv/9;
    return glGetError()==GL_NO_ERROR;
}

int32_t kairo_material_texture(int32_t slot,int32_t w,int32_t h,const uint8_t *rgba,size_t len) {
    if (slot<0 || slot>=3 || w<=0 || h<=0 || w>2048 || h>2048 || !rgba) return 0;
    if (len!=(size_t)w*(size_t)h*4u || !mat_tex[slot]) return 0;
    glActiveTexture((GLenum)(GL_TEXTURE2+slot));
    glBindTexture(GL_TEXTURE_2D,mat_tex[slot]);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glActiveTexture(GL_TEXTURE0);
    has_mat_tex=1;
    if (program) {
        glUseProgram(program);
        glUniform1i(has_mat_tex_loc,1);
    }
    return glGetError()==GL_NO_ERROR;
}

void kairo_release(void) {
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    destroy_hdr_targets();
    glDeleteVertexArrays(1,&vao);
    glDeleteVertexArrays(1,&post_vao);
    glDeleteBuffers(3,buffers);
    glDeleteBuffers(1,&tangent_vbo);
    tangent_vbo=0;
    glDeleteTextures(65,images);
    glDeleteTextures(3,environment);
    memset(images,0,sizeof images);
    memset(environment,0,sizeof environment);
    glDeleteTextures(1,&texture);
    glDeleteTextures(3,mat_tex);
    glDeleteTextures(1,&shadow_tex);
    glDeleteFramebuffers(1,&shadow_fbo);
    glDeleteProgram(program);
    glDeleteProgram(shadow_program);
    glDeleteProgram(ssao_program);
    glDeleteProgram(bloom_extract_program);
    glDeleteProgram(bloom_blur_program);
    glDeleteProgram(composite_program);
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
    mat_tex[0]=mat_tex[1]=mat_tex[2]=0;
    vao=post_vao=program=shadow_program=buffers[0]=buffers[1]=buffers[2]=0;
    ssao_program=bloom_extract_program=bloom_blur_program=composite_program=0;
    ui_vao=ui_vbo=ui_program=0;
    in_shadow_pass=has_shadow=in_hdr_pass=has_mat_tex=0;
}

void kairo_viewport(int32_t x,int32_t y,int32_t w,int32_t h) {
    glViewport(x,y,w,h);
}

void kairo_clear_depth(void) {
    glClear(GL_DEPTH_BUFFER_BIT);
}

void kairo_camera(const double *eye_time,size_t n) {
    if (!eye_time || n<4 || !program) return;
    glUseProgram(program);
    glUniform4f(cam_time_loc,(float)eye_time[0],(float)eye_time[1],(float)eye_time[2],(float)eye_time[3]);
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
    glDepthMask(GL_TRUE);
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

void kairo_post(int32_t enabled) {
    if (!in_hdr_pass || !hdr_ready) return;
    in_hdr_pass=0;
    int w=hdr_w, h=hdr_h;
    int bw=w>1 ? w/2 : 1, bh=h>1 ? h/2 : 1;

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(post_vao);

    if (enabled) {
        // Preserve the editor's sub-viewport for world position reconstruction.
        GLint rect[4];
        glGetIntegerv(GL_VIEWPORT,rect);
        glBindFramebuffer(GL_FRAMEBUFFER,ssao_fbo);
        glViewport(0,0,w,h);
        glUseProgram(ssao_program);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,hdr_depth);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D,hdr_color);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D,hdr_surface);
        glUniformMatrix4fv(glGetUniformLocation(ssao_program,"vp"),1,GL_FALSE,scene_vp);
        glUniformMatrix4fv(glGetUniformLocation(ssao_program,"invVp"),1,GL_FALSE,scene_inverse);
        glUniform4f(glGetUniformLocation(ssao_program,"rect"),rect[0],rect[1],rect[2],rect[3]);
        glUniform2f(ssao_inv_loc,1.0f/(float)w,1.0f/(float)h);
        glDrawArrays(GL_TRIANGLES,0,3);

        // 2. Half-res Bloom bright-pass extraction
        glBindFramebuffer(GL_FRAMEBUFFER,bloom_fbo[0]);
        glViewport(0,0,bw,bh);
        glUseProgram(bloom_extract_program);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,hdr_color);
        glDrawArrays(GL_TRIANGLES,0,3);

        // 3. Separable Gaussian blur (H then V)
        glUseProgram(bloom_blur_program);
        glBindFramebuffer(GL_FRAMEBUFFER,bloom_fbo[1]);
        glBindTexture(GL_TEXTURE_2D,bloom_tex[0]);
        glUniform2f(blur_dir_loc,1.0f/(float)bw,0.0f);
        glDrawArrays(GL_TRIANGLES,0,3);

        glBindFramebuffer(GL_FRAMEBUFFER,bloom_fbo[0]);
        glBindTexture(GL_TEXTURE_2D,bloom_tex[1]);
        glUniform2f(blur_dir_loc,0.0f,1.0f/(float)bh);
        glDrawArrays(GL_TRIANGLES,0,3);
    }

    // 4. Composite HDR + screen-space effects + bloom + tone mapping + FXAA to FBO 0
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glViewport(0,0,w,h);
    glUseProgram(composite_program);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,hdr_color);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D,hdr_depth);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D,ssao_tex);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D,bloom_tex[0]);
    glUniform2f(comp_inv_loc,1.0f/(float)w,1.0f/(float)h);
    glUniform1i(glGetUniformLocation(composite_program,"useAgX"),environment[0]!=0);
    glUniform1i(comp_enabled_loc,enabled ? 1 : 0);
    glDrawArrays(GL_TRIANGLES,0,3);

    // Restore forward 3D bindings cleanly.
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D,mat_tex[2]);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D,mat_tex[1]);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D,mat_tex[0]);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D,shadow_tex);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,texture);
    glBindVertexArray(vao);
    glUseProgram(program);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
}

void kairo_begin(int32_t depth,double r,double g,double b) {
    extern double kairo_axis(int32_t);
    int w=(int)kairo_axis(0), h=(int)kairo_axis(1);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glCullFace(GL_BACK);
    // depth == 1: render 3D into HDR FBO for screen-space effects + bloom + tone mapping + FXAA.
    // depth == 0 (2D triangle) or depth == 2 (raw normals debug): render directly to FBO 0.
    if (depth==1) {
        ensure_hdr_targets(w,h);
        if (hdr_ready) {
            glBindFramebuffer(GL_FRAMEBUFFER,hdr_fbo);
            in_hdr_pass=1;
        } else {
            glBindFramebuffer(GL_FRAMEBUFFER,0);
            in_hdr_pass=0;
        }
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        in_hdr_pass=0;
    }
    glViewport(0,0,w,h);
    glClearColor((float)r,(float)g,(float)b,1.0f);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glUseProgram(program);
    glBindVertexArray(vao);
    in_shadow_pass=0;
    glUniform1i(shadow_enabled_loc,has_shadow);
    glUniform1i(has_mat_tex_loc,has_mat_tex);
    has_shadow=0;
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D,mat_tex[2]);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D,mat_tex[1]);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D,mat_tex[0]);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D,shadow_tex);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,texture);
    if (depth) { glEnable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE); }
    else { glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); }
}

int32_t kairo_ui(const double *verts,size_t n) {
    extern double kairo_axis(int32_t);
    if (in_hdr_pass) kairo_post(1);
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
    if (slot==3 && n==13*16) {
        float palette[13*16];
        for (size_t i=0;i<n;i++) palette[i]=(float)m[i];
        GLuint prog=in_shadow_pass ? shadow_program : program;
        glUniformMatrix4fv(glGetUniformLocation(prog,"palette"),13,GL_FALSE,palette);
        return;
    }
    if (n!=16) return;
    float f[16];
    for (int i=0;i<16;i++) f[i]=(float)m[i];
    if (in_shadow_pass) {
        if (slot) glUniformMatrix4fv(shadow_model_loc,1,GL_FALSE,f);
        return;
    }
    if (slot==2) { memcpy(scene_inverse,f,sizeof f); return; }
    if (!slot) memcpy(scene_vp,f,sizeof f);
    glUniformMatrix4fv(slot ? model : vp,1,GL_FALSE,f);
}

int32_t kairo_draw(uint32_t first,uint32_t count,int32_t kind,double r,double g,double b) {
    if ((uint64_t)first+count>indices) return 0;
    if (in_shadow_pass) {
        glUniform1i(shadow_instanced_loc,0);
    } else {
        glUniform1i(instanced_loc,0);
        glUniform3f(color,(float)r,(float)g,(float)b);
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
    if (in_hdr_pass) kairo_post(1);
    int w=(int)kairo_axis(0), h=(int)kairo_axis(1);
    const char *path=getenv("KAIRO_CAPTURE");
    if (w<=0 || h<=0 || !path || !*path) return 0;
    glBindFramebuffer(GL_FRAMEBUFFER,0);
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

// Count records for the shader, but upload all vec4s in each record.
static void upload_records(GLint values, GLint count, const double *data, size_t n,
                           size_t capacity, size_t vectors_per_record) {
    float packed[24*4]; // largest uniform array is cityBlocks[24]
    size_t stride=4*vectors_per_record;
    if ((n && !data) || n>sizeof packed/sizeof packed[0] || n%stride || n/stride>capacity) return;
    for (size_t i=0;i<n;i++) packed[i]=(float)data[i];
    glUniform1i(count,(GLint)(n/stride));
    if (n) glUniform4fv(values,(GLsizei)(n/4),packed);
}

void kairo_skyline(const double *data,size_t n) {
    upload_records(city_blocks,city_count,data,n,12,2);
}

void kairo_lights(const double *data,size_t n) {
    upload_records(lights,light_count,data,n,8,1);
}

int32_t kairo_scene_maps(void) { return 1; }
