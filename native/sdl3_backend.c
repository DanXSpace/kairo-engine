#define _POSIX_C_SOURCE 200809L
#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SHADOW_SIZE 2048u
#define CONTACT_SIZE 256u
#define MAX_DIM 8192
#define MAX_FLOAT_COUNT ((size_t)(UINT32_MAX / sizeof(float)))
#define MAX_U32_COUNT ((size_t)(UINT32_MAX / sizeof(uint32_t)))

typedef struct {
    float model[16];
    float vp[16];
    float light_vp[16];
    float color[4];
    int32_t mode;
    int32_t instanced;
    int32_t pad0;
    int32_t pad1;
} ForwardVertUBO;

typedef struct {
    float lights[32];
    int32_t light_count;
    int32_t shadow_enabled;
    int32_t pad0;
    int32_t pad1;
} ForwardFragUBO;

typedef struct {
    float light_vp[16];
    float model[16];
    int32_t instanced;
    int32_t pad0;
    int32_t pad1;
    int32_t pad2;
} ShadowVertUBO;

typedef struct {
    float screen_w;
    float screen_h;
    float pad0;
    float pad1;
} UiVertUBO;

typedef enum {
    DRAW_SHADOW = 1,
    DRAW_MAIN = 2,
    DRAW_UI = 3,
    DRAW_CLEAR_DEPTH = 4,
} DrawKind;

typedef struct {
    DrawKind kind;
    union {
        struct {
            ShadowVertUBO ubo;
            uint32_t first;
            uint32_t count;
            uint32_t instance_count;
            uint32_t data_offset;
            int instanced;
        } shadow;
        struct {
            ForwardVertUBO vert_ubo;
            ForwardFragUBO frag_ubo;
            SDL_GPUViewport vp;
            uint32_t first;
            uint32_t count;
            uint32_t instance_count;
            uint32_t data_offset;
            int depth_enabled;
            int instanced;
        } main;
        struct {
            uint32_t vertex_count;
            uint32_t data_offset;
        } ui;
    } u;
} QueuedDraw;

/* Platform / window / input state */
static int sdl_ready;
static int offscreen_hint_set;
static int window_claimed;
static int is_offscreen;
static SDL_Window *window;
static SDL_GPUDevice *device;
static int width, height;
static int held[32], pressed[32];
static int mx, my, dx, dy, scroll;

static const SDL_Keycode key_map[32] = {
    SDLK_ESCAPE, SDLK_W, SDLK_S, SDLK_A, SDLK_D, SDLK_Q, SDLK_E,
    SDLK_LEFT, SDLK_RIGHT, SDLK_UP, SDLK_DOWN, SDLK_LSHIFT, SDLK_SPACE, SDLK_PERIOD,
    SDLK_MINUS, SDLK_EQUALS, SDLK_R, SDLK_TAB, SDLK_O, SDLK_N, SDLK_DELETE, SDLK_B,
    0, 0, SDLK_V, SDLK_F, SDLK_K, SDLK_L,
    SDLK_1, SDLK_2, SDLK_3, SDLK_P
};

/* Render targets & readback */
static SDL_GPUTextureFormat depth_format;
static SDL_GPUTextureFormat shadow_format;
static SDL_GPUTexture *color_target;
static SDL_GPUTexture *depth_target;
static SDL_GPUTransferBuffer *download_buf;
static uint32_t download_size;

/* Pipelines & uploaded scene resources */
static SDL_GPUGraphicsPipeline *pipe_forward_3d;
static SDL_GPUGraphicsPipeline *pipe_forward_2d;
static SDL_GPUGraphicsPipeline *pipe_shadow;
static SDL_GPUGraphicsPipeline *pipe_ui;
static SDL_GPUSampler *contact_sampler;
static SDL_GPUSampler *shadow_sampler;
static SDL_GPUTexture *contact_tex;
static SDL_GPUTexture *shadow_tex;
static SDL_GPUBuffer *vbuf;
static SDL_GPUBuffer *ibuf;
static SDL_GPUBuffer *dummy_inst_buf;
static uint32_t vbuf_size;
static uint32_t ibuf_size;
static size_t index_count;

/* Dynamic streaming buffers & per-pass draw queue */
static SDL_GPUBuffer *inst_buf;
static SDL_GPUTransferBuffer *inst_xfer;
static uint32_t inst_gpu_cap;
static float *inst_scratch;
static size_t inst_scratch_len;
static size_t inst_scratch_cap;

static SDL_GPUBuffer *ui_buf;
static SDL_GPUTransferBuffer *ui_xfer;
static uint32_t ui_gpu_cap;
static float *ui_scratch;
static size_t ui_scratch_len;
static size_t ui_scratch_cap;

static QueuedDraw *draw_queue;
static size_t draw_queue_len;
static size_t draw_queue_cap;

/* Per-frame command & pass state */
static SDL_GPUCommandBuffer *cmd;
static SDL_GPURenderPass *pass;
static int pass_kind; /* 0 = none, 1 = shadow, 2 = main */
static int in_shadow_pass;
static int has_shadow;
static int shadow_needs_clear;
static int main_needs_clear;
static int depth_needs_clear;
static int main_depth_enabled;
static float clear_r, clear_g, clear_b;
static SDL_GPUViewport cur_vp;

static ForwardVertUBO vert_ubo;
static ForwardFragUBO frag_ubo;
static ShadowVertUBO shadow_ubo;

static void set_identity(float m[16]) {
    memset(m, 0, 16 * sizeof(float));
    m[0] = 1.0f;
    m[5] = 1.0f;
    m[10] = 1.0f;
    m[15] = 1.0f;
}

static void button_event(int i, int down) {
    if (down && !held[i]) pressed[i] = 1;
    held[i] = down;
}

static int scale_coord(float v, double scale) {
    double s = (double)v * scale;
    return (int)(s >= 0.0 ? (s + 0.5) : (s - 0.5));
}

static void window_to_pixel_coords(float wx, float wy, int *px, int *py) {
    double sx = 1.0, sy = 1.0;
    int lw = 0, lh = 0;
    if (window && SDL_GetWindowSize(window, &lw, &lh) && lw > 0 && lh > 0) {
        sx = (double)width / (double)lw;
        sy = (double)height / (double)lh;
    } else if (window) {
        float density = SDL_GetWindowPixelDensity(window);
        if (density > 0.0f) {
            sx = (double)density;
            sy = (double)density;
        }
    }
    *px = scale_coord(wx, sx);
    *py = scale_coord(wy, sy);
}

static void reset_pending_draws(void) {
    draw_queue_len = 0;
    inst_scratch_len = 0;
    ui_scratch_len = 0;
}

static int append_floats(float **buf, size_t *len, size_t *cap,
                         const double *src, size_t n, uint32_t *out_offset_bytes) {
    if (n > MAX_FLOAT_COUNT || *len > MAX_FLOAT_COUNT - n) return 0;
    size_t needed = *len + n;
    if (needed > *cap) {
        size_t next = *cap ? *cap : 1024u;
        while (next < needed) {
            if (next > SIZE_MAX / 2u) { next = needed; break; }
            next *= 2u;
        }
        if (next > SIZE_MAX / sizeof(float)) return 0;
        float *grown = realloc(*buf, next * sizeof(float));
        if (!grown) return 0;
        *buf = grown;
        *cap = next;
    }
    *out_offset_bytes = (uint32_t)(*len * sizeof(float));
    float *dst = *buf + *len;
    for (size_t i = 0; i < n; i++) dst[i] = (float)src[i];
    *len = needed;
    return 1;
}

static int push_draw(const QueuedDraw *item) {
    if (draw_queue_len == draw_queue_cap) {
        size_t next = draw_queue_cap ? draw_queue_cap * 2u : 64u;
        if (next < draw_queue_len + 1u || next > SIZE_MAX / sizeof(QueuedDraw)) return 0;
        QueuedDraw *grown = realloc(draw_queue, next * sizeof(QueuedDraw));
        if (!grown) return 0;
        draw_queue = grown;
        draw_queue_cap = next;
    }
    draw_queue[draw_queue_len++] = *item;
    return 1;
}

static SDL_GPUTextureFormat pick_depth_format(SDL_GPUTextureUsageFlags usage) {
    static const SDL_GPUTextureFormat candidates[] = {
        SDL_GPU_TEXTUREFORMAT_D24_UNORM,
        SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
        SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT,
        SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT,
        SDL_GPU_TEXTUREFORMAT_D16_UNORM,
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        if (SDL_GPUTextureSupportsFormat(device, candidates[i], SDL_GPU_TEXTURETYPE_2D, usage)) {
            return candidates[i];
        }
    }
    return SDL_GPU_TEXTUREFORMAT_INVALID;
}

static void destroy_render_targets(void) {
    if (!device) return;
    if (color_target) { SDL_ReleaseGPUTexture(device, color_target); color_target = NULL; }
    if (depth_target) { SDL_ReleaseGPUTexture(device, depth_target); depth_target = NULL; }
    if (download_buf) { SDL_ReleaseGPUTransferBuffer(device, download_buf); download_buf = NULL; download_size = 0; }
}

static int create_render_targets(int w, int h) {
    destroy_render_targets();
    if (!device || w <= 0 || h <= 0 || w > MAX_DIM || h > MAX_DIM) return 0;
    color_target = SDL_CreateGPUTexture(device, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = (Uint32)w,
        .height = (Uint32)h,
        .layer_count_or_depth = 1,
        .num_levels = 1,
    });
    depth_target = SDL_CreateGPUTexture(device, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = depth_format,
        .usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET,
        .width = (Uint32)w,
        .height = (Uint32)h,
        .layer_count_or_depth = 1,
        .num_levels = 1,
    });
    if (!color_target || !depth_target) {
        fprintf(stderr, "SDL3 render target creation failed: %s\n", SDL_GetError());
        destroy_render_targets();
        return 0;
    }
    return 1;
}

static void end_pass(void) {
    if (pass) {
        SDL_EndGPURenderPass(pass);
        pass = NULL;
        pass_kind = 0;
    }
}

static int ensure_cmd(void) {
    if (cmd) return 1;
    if (!device) return 0;
    cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!cmd) {
        fprintf(stderr, "SDL_AcquireGPUCommandBuffer failed: %s\n", SDL_GetError());
        return 0;
    }
    return 1;
}

static int ensure_shadow_pass(void) {
    if (pass && pass_kind == 1) return 1;
    end_pass();
    if (!ensure_cmd() || !shadow_tex) return 0;
    bool clear_shadow = (shadow_needs_clear != 0);
    SDL_GPUDepthStencilTargetInfo ds = {
        .texture = shadow_tex,
        .clear_depth = 1.0f,
        .load_op = clear_shadow ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD,
        .store_op = SDL_GPU_STOREOP_STORE,
        .stencil_load_op = SDL_GPU_LOADOP_DONT_CARE,
        .stencil_store_op = SDL_GPU_STOREOP_DONT_CARE,
        .cycle = clear_shadow,
    };
    pass = SDL_BeginGPURenderPass(cmd, NULL, 0, &ds);
    if (!pass) {
        fprintf(stderr, "SDL_BeginGPURenderPass(shadow) failed: %s\n", SDL_GetError());
        return 0;
    }
    shadow_needs_clear = 0;
    pass_kind = 1;
    return 1;
}

static int ensure_main_pass(void) {
    if (pass && pass_kind == 2) return 1;
    end_pass();
    if (!ensure_cmd() || !color_target || !depth_target) return 0;
    bool clear_color = (main_needs_clear != 0);
    bool clear_depth = (main_needs_clear != 0 || depth_needs_clear != 0);
    SDL_GPUColorTargetInfo color_info = {
        .texture = color_target,
        .clear_color = { clear_r, clear_g, clear_b, 1.0f },
        .load_op = clear_color ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD,
        .store_op = SDL_GPU_STOREOP_STORE,
        .cycle = clear_color,
    };
    SDL_GPUDepthStencilTargetInfo depth_info = {
        .texture = depth_target,
        .clear_depth = 1.0f,
        .load_op = clear_depth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD,
        .store_op = SDL_GPU_STOREOP_STORE,
        .stencil_load_op = SDL_GPU_LOADOP_DONT_CARE,
        .stencil_store_op = SDL_GPU_STOREOP_DONT_CARE,
        .cycle = clear_depth,
    };
    pass = SDL_BeginGPURenderPass(cmd, &color_info, 1, &depth_info);
    if (!pass) {
        fprintf(stderr, "SDL_BeginGPURenderPass(main) failed: %s\n", SDL_GetError());
        return 0;
    }
    main_needs_clear = 0;
    depth_needs_clear = 0;
    pass_kind = 2;
    return 1;
}

static int ensure_stream_buffers(SDL_GPUBuffer **buf, SDL_GPUTransferBuffer **xfer,
                                 uint32_t *cap, uint32_t needed) {
    if (*buf && *xfer && needed <= *cap) return 1;
    uint32_t next = *cap ? *cap : 65536u;
    while (next < needed) {
        if (next > UINT32_MAX / 2u) { next = needed; break; }
        next *= 2u;
    }
    SDL_GPUBuffer *new_buf = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_VERTEX,
        .size = next,
    });
    SDL_GPUTransferBuffer *new_xfer = SDL_CreateGPUTransferBuffer(device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = next,
    });
    if (!new_buf || !new_xfer) {
        fprintf(stderr, "Failed to grow streaming GPU buffer (%u bytes): %s\n", next, SDL_GetError());
        if (new_buf) SDL_ReleaseGPUBuffer(device, new_buf);
        if (new_xfer) SDL_ReleaseGPUTransferBuffer(device, new_xfer);
        return 0;
    }
    if (*buf) SDL_ReleaseGPUBuffer(device, *buf);
    if (*xfer) SDL_ReleaseGPUTransferBuffer(device, *xfer);
    *buf = new_buf;
    *xfer = new_xfer;
    *cap = next;
    return 1;
}

static int upload_pending_streams(void) {
    uint32_t inst_bytes = (uint32_t)(inst_scratch_len * sizeof(float));
    uint32_t ui_bytes = (uint32_t)(ui_scratch_len * sizeof(float));
    if (inst_bytes == 0 && ui_bytes == 0) return 1;

    if (inst_bytes > 0) {
        if (!ensure_stream_buffers(&inst_buf, &inst_xfer, &inst_gpu_cap, inst_bytes)) return 0;
        void *dst = SDL_MapGPUTransferBuffer(device, inst_xfer, true);
        if (!dst) return 0;
        memcpy(dst, inst_scratch, inst_bytes);
        SDL_UnmapGPUTransferBuffer(device, inst_xfer);
    }
    if (ui_bytes > 0) {
        if (!ensure_stream_buffers(&ui_buf, &ui_xfer, &ui_gpu_cap, ui_bytes)) return 0;
        void *dst = SDL_MapGPUTransferBuffer(device, ui_xfer, true);
        if (!dst) return 0;
        memcpy(dst, ui_scratch, ui_bytes);
        SDL_UnmapGPUTransferBuffer(device, ui_xfer);
    }

    end_pass();
    if (!ensure_cmd()) return 0;
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) return 0;
    if (inst_bytes > 0) {
        SDL_UploadToGPUBuffer(copy,
            &(SDL_GPUTransferBufferLocation){ .transfer_buffer = inst_xfer, .offset = 0 },
            &(SDL_GPUBufferRegion){ .buffer = inst_buf, .offset = 0, .size = inst_bytes },
            true);
    }
    if (ui_bytes > 0) {
        SDL_UploadToGPUBuffer(copy,
            &(SDL_GPUTransferBufferLocation){ .transfer_buffer = ui_xfer, .offset = 0 },
            &(SDL_GPUBufferRegion){ .buffer = ui_buf, .offset = 0, .size = ui_bytes },
            true);
    }
    SDL_EndGPUCopyPass(copy);
    return 1;
}

static int flush_pending(int force_clear) {
    if (!device) {
        reset_pending_draws();
        return 0;
    }

    int ok = 1;
    if (in_shadow_pass) {
        if (draw_queue_len == 0 && !(force_clear && shadow_needs_clear)) return 1;
        if (!upload_pending_streams()) {
            reset_pending_draws();
            return 0;
        }
        if (!ensure_shadow_pass()) {
            reset_pending_draws();
            return 0;
        }
        SDL_GPUViewport svp = { 0.0f, 0.0f, (float)SHADOW_SIZE, (float)SHADOW_SIZE, 0.0f, 1.0f };
        SDL_SetGPUViewport(pass, &svp);
        if (draw_queue_len > 0) {
            SDL_BindGPUGraphicsPipeline(pass, pipe_shadow);
            SDL_GPUBufferBinding ib = { .buffer = ibuf, .offset = 0 };
            SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            for (size_t i = 0; i < draw_queue_len; i++) {
                const QueuedDraw *d = &draw_queue[i];
                if (d->kind != DRAW_SHADOW) continue;
                SDL_GPUBufferBinding vbs[2] = {
                    { .buffer = vbuf, .offset = 0 },
                    {
                        .buffer = d->u.shadow.instanced ? inst_buf : dummy_inst_buf,
                        .offset = d->u.shadow.instanced ? d->u.shadow.data_offset : 0u,
                    },
                };
                SDL_BindGPUVertexBuffers(pass, 0, vbs, 2);
                SDL_PushGPUVertexUniformData(cmd, 0, &d->u.shadow.ubo, sizeof(d->u.shadow.ubo));
                SDL_DrawGPUIndexedPrimitives(pass, d->u.shadow.count, d->u.shadow.instance_count,
                                             d->u.shadow.first, 0, 0);
            }
        }
        end_pass();
        reset_pending_draws();
        return 1;
    }

    if (draw_queue_len == 0 && !(force_clear && main_needs_clear)) return 1;
    if (!upload_pending_streams()) {
        reset_pending_draws();
        return 0;
    }

    SDL_GPUTextureSamplerBinding samplers[2] = {
        { .texture = contact_tex, .sampler = contact_sampler },
        { .texture = shadow_tex, .sampler = shadow_sampler },
    };
    SDL_GPUBufferBinding ib = { .buffer = ibuf, .offset = 0 };

    for (size_t i = 0; i < draw_queue_len; i++) {
        const QueuedDraw *d = &draw_queue[i];
        if (d->kind == DRAW_CLEAR_DEPTH) {
            end_pass();
            depth_needs_clear = 1;
            continue;
        }
        if (d->kind == DRAW_MAIN) {
            if (d->u.main.vp.w <= 0.0f || d->u.main.vp.h <= 0.0f) continue;
            if (!pass && !ensure_main_pass()) { ok = 0; break; }
            SDL_GPUGraphicsPipeline *pipe = d->u.main.depth_enabled ? pipe_forward_3d : pipe_forward_2d;
            SDL_BindGPUGraphicsPipeline(pass, pipe);
            SDL_SetGPUViewport(pass, &d->u.main.vp);
            SDL_GPUBufferBinding vbs[2] = {
                { .buffer = vbuf, .offset = 0 },
                {
                    .buffer = d->u.main.instanced ? inst_buf : dummy_inst_buf,
                    .offset = d->u.main.instanced ? d->u.main.data_offset : 0u,
                },
            };
            SDL_BindGPUVertexBuffers(pass, 0, vbs, 2);
            SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            SDL_BindGPUFragmentSamplers(pass, 0, samplers, 2);
            SDL_PushGPUVertexUniformData(cmd, 0, &d->u.main.vert_ubo, sizeof(d->u.main.vert_ubo));
            SDL_PushGPUFragmentUniformData(cmd, 0, &d->u.main.frag_ubo, sizeof(d->u.main.frag_ubo));
            SDL_DrawGPUIndexedPrimitives(pass, d->u.main.count, d->u.main.instance_count,
                                         d->u.main.first, 0, 0);
        } else if (d->kind == DRAW_UI) {
            if (width <= 0 || height <= 0) continue;
            if (!pass && !ensure_main_pass()) { ok = 0; break; }
            SDL_GPUViewport full_vp = { 0.0f, 0.0f, (float)width, (float)height, 0.0f, 1.0f };
            SDL_SetGPUViewport(pass, &full_vp);
            SDL_BindGPUGraphicsPipeline(pass, pipe_ui);
            UiVertUBO ui_ubo = { (float)width, (float)height, 0.0f, 0.0f };
            SDL_PushGPUVertexUniformData(cmd, 0, &ui_ubo, sizeof(ui_ubo));
            SDL_BindGPUVertexBuffers(pass, 0,
                &(SDL_GPUBufferBinding){ .buffer = ui_buf, .offset = d->u.ui.data_offset }, 1);
            SDL_DrawGPUPrimitives(pass, d->u.ui.vertex_count, 1, 0, 0);
        }
    }

    if (ok && force_clear && main_needs_clear) {
        if (!ensure_main_pass()) ok = 0;
    }
    end_pass();
    reset_pending_draws();
    return ok;
}

static int resolve_sdl3_shader_path(const char *rel, char *out, size_t cap) {
    const char *env = getenv("KAIRO_ROOT");
    if (env && *env) {
        size_t len = strlen(env);
        while (len > 1 && env[len - 1] == '/') len--;
        const char *sep = (len == 1 && env[0] == '/') ? "" : "/";
        int w = snprintf(out, cap, "%.*s%s%s", (int)len, env, sep, rel);
        return w > 0 && (size_t)w < cap;
    }
    SDL_PathInfo info;
    if (SDL_GetPathInfo(rel, &info)) {
        int w = snprintf(out, cap, "%s", rel);
        return w > 0 && (size_t)w < cap;
    }
    const char *base = SDL_GetBasePath();
    if (base && *base) {
        char dir[4096];
        size_t len = strlen(base);
        if (len < sizeof dir) {
            memcpy(dir, base, len + 1);
            for (int depth = 0; depth < 6; depth++) {
                while (len > 1 && (dir[len - 1] == '/' || dir[len - 1] == '\\')) dir[--len] = '\0';
                const char *sep = (len == 1 && (dir[0] == '/' || dir[0] == '\\')) ? "" : "/";
                int w = snprintf(out, cap, "%s%s%s", dir, sep, rel);
                if (w > 0 && (size_t)w < cap && SDL_GetPathInfo(out, &info)) return 1;
                w = snprintf(out, cap, "%s%sshare/kairo/%s", dir, sep, rel);
                if (w > 0 && (size_t)w < cap && SDL_GetPathInfo(out, &info)) return 1;
                char *slash = strrchr(dir, '/');
                char *bslash = strrchr(dir, '\\');
                if (bslash && (!slash || bslash > slash)) slash = bslash;
                if (!slash) break;
                if (slash == dir) { dir[1] = '\0'; len = 1; }
                else { *slash = '\0'; len = (size_t)(slash - dir); }
                if (len == 1 && dir[0] == '/') break;
            }
        }
    }
    int w = snprintf(out, cap, "%s", rel);
    return w > 0 && (size_t)w < cap;
}

static SDL_GPUShader *load_shader(const char *path, SDL_GPUShaderStage stage,
                                  Uint32 num_samplers, Uint32 num_uniforms) {
    char resolved[4096];
    if (!resolve_sdl3_shader_path(path, resolved, sizeof resolved)) {
        fprintf(stderr, "Shader path too long: %s\n", path);
        return NULL;
    }
    size_t size = 0;
    void *code = SDL_LoadFile(resolved, &size);
    if (!code) {
        fprintf(stderr, "Failed to read shader %s: %s\n", resolved, SDL_GetError());
        return NULL;
    }
    SDL_GPUShaderCreateInfo info = {
        .code = (const Uint8 *)code,
        .code_size = size,
        .entrypoint = "main",
        .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .stage = stage,
        .num_samplers = num_samplers,
        .num_storage_textures = 0,
        .num_storage_buffers = 0,
        .num_uniform_buffers = num_uniforms,
    };
    SDL_GPUShader *shader = SDL_CreateGPUShader(device, &info);
    SDL_free(code);
    if (!shader) {
        fprintf(stderr, "SDL_CreateGPUShader(%s) failed: %s\n", resolved, SDL_GetError());
    }
    return shader;
}

static int upload_buffer_pair(const double *v, size_t nv, const uint32_t *ix, size_t ni,
                              const uint8_t *pixels, size_t length, int init_shadow) {
    if (nv > MAX_FLOAT_COUNT || ni > MAX_U32_COUNT) return 0;
    uint32_t vbytes = (uint32_t)(nv * sizeof(float));
    uint32_t ibytes = (uint32_t)(ni * sizeof(uint32_t));
    uint32_t dummy_bytes = init_shadow ? 80u : 0u;
    uint32_t tex_bytes = (pixels || init_shadow) ? (CONTACT_SIZE * CONTACT_SIZE) : 0u;
    if ((uint64_t)vbytes + ibytes + dummy_bytes + tex_bytes > UINT32_MAX) return 0;
    uint32_t total = vbytes + ibytes + dummy_bytes + tex_bytes;

    SDL_GPUBuffer *new_vbuf = NULL;
    SDL_GPUBuffer *new_ibuf = NULL;
    SDL_GPUBuffer *new_dummy = NULL;
    SDL_GPUTransferBuffer *xfer = NULL;

    if (!vbuf || vbytes > vbuf_size) {
        new_vbuf = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
            .usage = SDL_GPU_BUFFERUSAGE_VERTEX,
            .size = vbytes,
        });
        if (!new_vbuf) goto fail;
    }
    if (!ibuf || ibytes > ibuf_size) {
        new_ibuf = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
            .usage = SDL_GPU_BUFFERUSAGE_INDEX,
            .size = ibytes,
        });
        if (!new_ibuf) goto fail;
    }
    if (init_shadow && !dummy_inst_buf) {
        new_dummy = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
            .usage = SDL_GPU_BUFFERUSAGE_VERTEX,
            .size = 80u,
        });
        if (!new_dummy) goto fail;
    }

    xfer = SDL_CreateGPUTransferBuffer(device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = total,
    });
    if (!xfer) goto fail;

    uint8_t *dst = SDL_MapGPUTransferBuffer(device, xfer, false);
    if (!dst) goto fail;
    float *fv = (float *)dst;
    for (size_t i = 0; i < nv; i++) fv[i] = (float)v[i];
    memcpy(dst + vbytes, ix, ibytes);
    if (dummy_bytes) memset(dst + vbytes + ibytes, 0, dummy_bytes);
    if (tex_bytes) {
        uint8_t *tex_dst = dst + vbytes + ibytes + dummy_bytes;
        if (pixels && length == CONTACT_SIZE * CONTACT_SIZE) {
            memcpy(tex_dst, pixels, tex_bytes);
        } else {
            memset(tex_dst, 255, tex_bytes);
        }
    }
    SDL_UnmapGPUTransferBuffer(device, xfer);

    if (!init_shadow && !flush_pending(0)) goto fail;
    end_pass();
    int owned_cmd = (cmd == NULL);
    if (!ensure_cmd()) goto fail;

    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) {
        if (owned_cmd) {
            SDL_CancelGPUCommandBuffer(cmd);
            cmd = NULL;
        }
        goto fail;
    }

    SDL_GPUBuffer *dst_vbuf = new_vbuf ? new_vbuf : vbuf;
    SDL_GPUBuffer *dst_ibuf = new_ibuf ? new_ibuf : ibuf;
    SDL_GPUBuffer *dst_dummy = new_dummy ? new_dummy : dummy_inst_buf;

    SDL_UploadToGPUBuffer(copy,
        &(SDL_GPUTransferBufferLocation){ .transfer_buffer = xfer, .offset = 0 },
        &(SDL_GPUBufferRegion){ .buffer = dst_vbuf, .offset = 0, .size = vbytes },
        (new_vbuf == NULL && !init_shadow));
    SDL_UploadToGPUBuffer(copy,
        &(SDL_GPUTransferBufferLocation){ .transfer_buffer = xfer, .offset = vbytes },
        &(SDL_GPUBufferRegion){ .buffer = dst_ibuf, .offset = 0, .size = ibytes },
        (new_ibuf == NULL && !init_shadow));
    if (dummy_bytes) {
        SDL_UploadToGPUBuffer(copy,
            &(SDL_GPUTransferBufferLocation){ .transfer_buffer = xfer, .offset = vbytes + ibytes },
            &(SDL_GPUBufferRegion){ .buffer = dst_dummy, .offset = 0, .size = dummy_bytes },
            false);
    }
    if (tex_bytes) {
        SDL_UploadToGPUTexture(copy,
            &(SDL_GPUTextureTransferInfo){
                .transfer_buffer = xfer,
                .offset = vbytes + ibytes + dummy_bytes,
                .pixels_per_row = CONTACT_SIZE,
                .rows_per_layer = CONTACT_SIZE,
            },
            &(SDL_GPUTextureRegion){
                .texture = contact_tex,
                .w = CONTACT_SIZE,
                .h = CONTACT_SIZE,
                .d = 1,
            },
            false);
    }
    SDL_EndGPUCopyPass(copy);

    if (init_shadow && shadow_tex) {
        /* Clear shadow map once so it is initialized even if a scene skips shadow passes. */
        SDL_GPUDepthStencilTargetInfo ds = {
            .texture = shadow_tex,
            .clear_depth = 1.0f,
            .load_op = SDL_GPU_LOADOP_CLEAR,
            .store_op = SDL_GPU_STOREOP_STORE,
            .stencil_load_op = SDL_GPU_LOADOP_DONT_CARE,
            .stencil_store_op = SDL_GPU_STOREOP_DONT_CARE,
            .cycle = false,
        };
        SDL_GPURenderPass *init_pass = SDL_BeginGPURenderPass(cmd, NULL, 0, &ds);
        if (init_pass) SDL_EndGPURenderPass(init_pass);
    }

    int ok = 1;
    if (owned_cmd) {
        ok = SDL_SubmitGPUCommandBuffer(cmd) ? 1 : 0;
        cmd = NULL;
    }
    if (!ok) goto fail;

    SDL_ReleaseGPUTransferBuffer(device, xfer);
    if (new_vbuf) {
        if (vbuf) SDL_ReleaseGPUBuffer(device, vbuf);
        vbuf = new_vbuf;
        vbuf_size = vbytes;
    }
    if (new_ibuf) {
        if (ibuf) SDL_ReleaseGPUBuffer(device, ibuf);
        ibuf = new_ibuf;
        ibuf_size = ibytes;
    }
    if (new_dummy) {
        dummy_inst_buf = new_dummy;
    }
    index_count = ni;
    return 1;

fail:
    if (xfer) SDL_ReleaseGPUTransferBuffer(device, xfer);
    if (new_vbuf) SDL_ReleaseGPUBuffer(device, new_vbuf);
    if (new_ibuf) SDL_ReleaseGPUBuffer(device, new_ibuf);
    if (new_dummy) SDL_ReleaseGPUBuffer(device, new_dummy);
    return 0;
}

/* ---------------- Public Kairo C ABI ---------------- */

void kairo_release(void);
void kairo_close(void);

double kairo_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

int32_t kairo_option(int32_t i) {
    static const char *names[] = {
        "KAIRO_DEMO", "KAIRO_FRAMES", "KAIRO_OFFSCREEN",
        "KAIRO_HEADLESS", "KAIRO_CAPTURE", "KAIRO_FIXED",
        "KAIRO_WIDTH", "KAIRO_HEIGHT", "KAIRO_ENTITIES",
        "KAIRO_PICK", "KAIRO_NORMALS"
    };
    if ((unsigned)i >= sizeof(names) / sizeof(*names)) return -1;
    const char *s = getenv(names[i]);
    if (!s) return 0;
    if (i == 4) return *s != 0;
    char *end = NULL;
    long value = strtol(s, &end, 10);
    if (end == s || *end || value < 0 || value > 10000000) {
        fprintf(stderr, "Invalid %s\n", names[i]);
        return -1;
    }
    return (int32_t)value;
}

int32_t kairo_open(int32_t w, int32_t h, int32_t offscreen) {
    if (w <= 0 || h <= 0 || w > MAX_DIM || h > MAX_DIM) return 0;
    if (device || window) kairo_close();

    width = w;
    height = h;
    is_offscreen = offscreen != 0;
    memset(held, 0, sizeof(held));
    memset(pressed, 0, sizeof(pressed));
    mx = my = dx = dy = scroll = 0;

    if (is_offscreen) {
        const char *drv1 = getenv("SDL_VIDEO_DRIVER");
        const char *drv2 = getenv("SDL_VIDEODRIVER");
        if ((!drv1 || !*drv1) && (!drv2 || !*drv2)) {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
            offscreen_hint_set = 1;
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        goto fail;
    }
    sdl_ready = 1;

    const char *dbg = getenv("KAIRO_GPU_DEBUG");
    bool debug_mode = (dbg && strcmp(dbg, "1") == 0);
    device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, debug_mode, NULL);
    if (!device) {
        fprintf(stderr, "SDL_CreateGPUDevice failed: %s\n", SDL_GetError());
        goto fail;
    }

    if (!is_offscreen) {
        window = SDL_CreateWindow("Kairo Engine", w, h, SDL_WINDOW_RESIZABLE);
        if (!window) {
            fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
            goto fail;
        }
        if (!SDL_ClaimWindowForGPUDevice(device, window)) {
            fprintf(stderr, "SDL_ClaimWindowForGPUDevice failed: %s\n", SDL_GetError());
            goto fail;
        }
        window_claimed = 1;
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(window, &pw, &ph);
        if (pw > 0 && ph > 0 && pw <= MAX_DIM && ph <= MAX_DIM) {
            width = pw;
            height = ph;
        }
    }

    depth_format = pick_depth_format(SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    shadow_format = pick_depth_format(SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    if (depth_format == SDL_GPU_TEXTUREFORMAT_INVALID || shadow_format == SDL_GPU_TEXTUREFORMAT_INVALID) {
        fprintf(stderr, "SDL3 GPU does not support required depth texture formats\n");
        goto fail;
    }

    if (!create_render_targets(width, height)) goto fail;

    cur_vp = (SDL_GPUViewport){ 0.0f, 0.0f, (float)width, (float)height, 0.0f, 1.0f };
    return 1;

fail:
    kairo_close();
    return 0;
}

void kairo_release(void) {
    if (device) {
        end_pass();
        if (cmd) {
            SDL_SubmitGPUCommandBuffer(cmd);
            cmd = NULL;
        }
        SDL_WaitForGPUIdle(device);
        if (pipe_forward_3d) { SDL_ReleaseGPUGraphicsPipeline(device, pipe_forward_3d); pipe_forward_3d = NULL; }
        if (pipe_forward_2d) { SDL_ReleaseGPUGraphicsPipeline(device, pipe_forward_2d); pipe_forward_2d = NULL; }
        if (pipe_shadow) { SDL_ReleaseGPUGraphicsPipeline(device, pipe_shadow); pipe_shadow = NULL; }
        if (pipe_ui) { SDL_ReleaseGPUGraphicsPipeline(device, pipe_ui); pipe_ui = NULL; }
        if (contact_sampler) { SDL_ReleaseGPUSampler(device, contact_sampler); contact_sampler = NULL; }
        if (shadow_sampler) { SDL_ReleaseGPUSampler(device, shadow_sampler); shadow_sampler = NULL; }
        if (contact_tex) { SDL_ReleaseGPUTexture(device, contact_tex); contact_tex = NULL; }
        if (shadow_tex) { SDL_ReleaseGPUTexture(device, shadow_tex); shadow_tex = NULL; }
        if (vbuf) { SDL_ReleaseGPUBuffer(device, vbuf); vbuf = NULL; }
        if (ibuf) { SDL_ReleaseGPUBuffer(device, ibuf); ibuf = NULL; }
        if (dummy_inst_buf) { SDL_ReleaseGPUBuffer(device, dummy_inst_buf); dummy_inst_buf = NULL; }
        if (inst_buf) { SDL_ReleaseGPUBuffer(device, inst_buf); inst_buf = NULL; }
        if (inst_xfer) { SDL_ReleaseGPUTransferBuffer(device, inst_xfer); inst_xfer = NULL; }
        if (ui_buf) { SDL_ReleaseGPUBuffer(device, ui_buf); ui_buf = NULL; }
        if (ui_xfer) { SDL_ReleaseGPUTransferBuffer(device, ui_xfer); ui_xfer = NULL; }
    }
    free(inst_scratch);
    free(ui_scratch);
    free(draw_queue);
    inst_scratch = NULL;
    ui_scratch = NULL;
    draw_queue = NULL;
    inst_scratch_len = 0;
    inst_scratch_cap = 0;
    ui_scratch_len = 0;
    ui_scratch_cap = 0;
    draw_queue_len = 0;
    draw_queue_cap = 0;
    inst_gpu_cap = 0;
    ui_gpu_cap = 0;
    vbuf_size = 0;
    ibuf_size = 0;
    index_count = 0;
    in_shadow_pass = 0;
    has_shadow = 0;
    shadow_needs_clear = 0;
    main_needs_clear = 0;
    depth_needs_clear = 0;
}

void kairo_close(void) {
    kairo_release();
    if (device) {
        destroy_render_targets();
        if (window) {
            if (window_claimed) {
                SDL_ReleaseWindowFromGPUDevice(device, window);
                window_claimed = 0;
            }
            SDL_DestroyWindow(window);
            window = NULL;
        }
        SDL_DestroyGPUDevice(device);
        device = NULL;
    } else if (window) {
        SDL_DestroyWindow(window);
        window = NULL;
    }
    window_claimed = 0;
    if (sdl_ready) {
        SDL_Quit();
        sdl_ready = 0;
    }
    if (offscreen_hint_set) {
        SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
        offscreen_hint_set = 0;
    }
    width = 0;
    height = 0;
    is_offscreen = 0;
}

int32_t kairo_poll(void) {
    int old_w = width, old_h = height;
    memset(pressed, 0, sizeof(pressed));
    dx = dy = scroll = 0;

    if (window) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                return 0;
            case SDL_EVENT_WINDOW_RESIZED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
                int pw = 0, ph = 0;
                SDL_GetWindowSizeInPixels(window, &pw, &ph);
                if (pw > 0 && ph > 0) {
                    width = pw;
                    height = ph;
                }
                break;
            }
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                memset(held, 0, sizeof(held));
                break;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP: {
                if (e.type == SDL_EVENT_KEY_DOWN && e.key.repeat) break;
                int down = (e.type == SDL_EVENT_KEY_DOWN);
                for (unsigned i = 0; i < 32; i++) {
                    if (key_map[i] && e.key.key == key_map[i]) {
                        button_event((int)i, down);
                    }
                }
                break;
            }
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP: {
                int down = (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
                window_to_pixel_coords(e.button.x, e.button.y, &mx, &my);
                if (e.button.button == SDL_BUTTON_LEFT) button_event(22, down);
                if (e.button.button == SDL_BUTTON_RIGHT) button_event(23, down);
                break;
            }
            case SDL_EVENT_MOUSE_WHEEL:
                scroll += (e.wheel.y > 0.0f) - (e.wheel.y < 0.0f);
                break;
            case SDL_EVENT_MOUSE_MOTION: {
                int nx = 0, ny = 0;
                window_to_pixel_coords(e.motion.x, e.motion.y, &nx, &ny);
                if (held[23]) {
                    dx += nx - mx;
                    dy += ny - my;
                }
                mx = nx;
                my = ny;
                break;
            }
            default:
                break;
            }
        }
    }

    if (width != old_w || height != old_h) {
        if (width > MAX_DIM || height > MAX_DIM) return -1;
        reset_pending_draws();
        end_pass();
        if (cmd) {
            SDL_SubmitGPUCommandBuffer(cmd);
            cmd = NULL;
        }
        if (device) SDL_WaitForGPUIdle(device);
        if (!create_render_targets(width, height)) return -1;
        cur_vp = (SDL_GPUViewport){ 0.0f, 0.0f, (float)width, (float)height, 0.0f, 1.0f };
    }
    return !pressed[0] && !held[0];
}

int32_t kairo_key(int32_t k) {
    if ((unsigned)k < 32u) return held[k];
    if ((unsigned)k < 64u) return pressed[k - 32];
    return 0;
}

double kairo_axis(int32_t k) {
    const int values[7] = { width, height, mx, my, dx, dy, scroll };
    return (unsigned)k < 7u ? (double)values[k] : 0.0;
}

int32_t kairo_upload(const double *v, size_t nv, const uint32_t *ix, size_t ni,
                     const uint8_t *pixels, size_t length) {
    if (!device) return 0;
    kairo_release();

    const char *driver = SDL_GetGPUDeviceDriver(device);
    SDL_PropertiesID props = SDL_GetGPUDeviceProperties(device);
    const char *dev_name = props ? SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_NAME_STRING, NULL) : NULL;
    const char *drv_info = props ? SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_DRIVER_INFO_STRING, NULL) : NULL;
    printf("Renderer SDL3 GPU (%s)%s%s%s%s\n",
           driver ? driver : "unknown",
           dev_name ? " " : "", dev_name ? dev_name : "",
           drv_info ? ", " : "", drv_info ? drv_info : "");

    if (!v || !ix || !nv || nv % 9 || !ni ||
        nv > 10000000 || ni > 10000000 ||
        nv > MAX_FLOAT_COUNT || ni > MAX_U32_COUNT) {
        goto fail;
    }
    for (size_t i = 0; i < ni; i++) {
        if (ix[i] >= nv / 9) goto fail;
    }
    if (length && (!pixels || length != CONTACT_SIZE * CONTACT_SIZE)) goto fail;

    SDL_GPUShader *fwd_vs = load_shader("build/sdl3/forward.vert.spv", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    SDL_GPUShader *fwd_fs = load_shader("build/sdl3/forward.frag.spv", SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 1);
    SDL_GPUShader *shd_vs = load_shader("build/sdl3/shadow.vert.spv", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    SDL_GPUShader *shd_fs = load_shader("build/sdl3/shadow.frag.spv", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader *ui_vs  = load_shader("build/sdl3/ui.vert.spv", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    SDL_GPUShader *ui_fs  = load_shader("build/sdl3/ui.frag.spv", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    if (!fwd_vs || !fwd_fs || !shd_vs || !shd_fs || !ui_vs || !ui_fs) {
        if (fwd_vs) SDL_ReleaseGPUShader(device, fwd_vs);
        if (fwd_fs) SDL_ReleaseGPUShader(device, fwd_fs);
        if (shd_vs) SDL_ReleaseGPUShader(device, shd_vs);
        if (shd_fs) SDL_ReleaseGPUShader(device, shd_fs);
        if (ui_vs)  SDL_ReleaseGPUShader(device, ui_vs);
        if (ui_fs)  SDL_ReleaseGPUShader(device, ui_fs);
        goto fail;
    }

    SDL_GPUVertexBufferDescription fwd_vbs[2] = {
        { .slot = 0, .pitch = 9u * sizeof(float),  .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX },
        { .slot = 1, .pitch = 20u * sizeof(float), .input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE },
    };
    SDL_GPUVertexAttribute fwd_attrs[8] = {
        { .location = 0, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 0u },
        { .location = 1, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 12u },
        { .location = 2, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 24u },
        { .location = 3, .buffer_slot = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 0u },
        { .location = 4, .buffer_slot = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 16u },
        { .location = 5, .buffer_slot = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 32u },
        { .location = 6, .buffer_slot = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 48u },
        { .location = 7, .buffer_slot = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 64u },
    };
    SDL_GPUColorTargetDescription color_desc_opaque = {
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
    };

    SDL_GPUGraphicsPipelineCreateInfo fwd_3d_info = {
        .vertex_shader = fwd_vs,
        .fragment_shader = fwd_fs,
        .vertex_input_state = {
            .vertex_buffer_descriptions = fwd_vbs,
            .num_vertex_buffers = 2,
            .vertex_attributes = fwd_attrs,
            .num_vertex_attributes = 8,
        },
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .rasterizer_state = {
            .fill_mode = SDL_GPU_FILLMODE_FILL,
            .cull_mode = SDL_GPU_CULLMODE_BACK,
            .front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE,
            .enable_depth_clip = true,
        },
        .depth_stencil_state = {
            .compare_op = SDL_GPU_COMPAREOP_LESS,
            .enable_depth_test = true,
            .enable_depth_write = true,
        },
        .target_info = {
            .color_target_descriptions = &color_desc_opaque,
            .num_color_targets = 1,
            .depth_stencil_format = depth_format,
            .has_depth_stencil_target = true,
        },
    };
    pipe_forward_3d = SDL_CreateGPUGraphicsPipeline(device, &fwd_3d_info);

    SDL_GPUGraphicsPipelineCreateInfo fwd_2d_info = fwd_3d_info;
    fwd_2d_info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    fwd_2d_info.depth_stencil_state.enable_depth_test = false;
    fwd_2d_info.depth_stencil_state.enable_depth_write = false;
    pipe_forward_2d = SDL_CreateGPUGraphicsPipeline(device, &fwd_2d_info);

    SDL_GPUVertexAttribute shd_attrs[5] = {
        { .location = 0, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 0u },
        { .location = 3, .buffer_slot = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 0u },
        { .location = 4, .buffer_slot = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 16u },
        { .location = 5, .buffer_slot = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 32u },
        { .location = 6, .buffer_slot = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 48u },
    };
    SDL_GPUGraphicsPipelineCreateInfo shd_info = {
        .vertex_shader = shd_vs,
        .fragment_shader = shd_fs,
        .vertex_input_state = {
            .vertex_buffer_descriptions = fwd_vbs,
            .num_vertex_buffers = 2,
            .vertex_attributes = shd_attrs,
            .num_vertex_attributes = 5,
        },
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .rasterizer_state = {
            .fill_mode = SDL_GPU_FILLMODE_FILL,
            .cull_mode = SDL_GPU_CULLMODE_FRONT,
            .front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE,
            .enable_depth_clip = true,
        },
        .depth_stencil_state = {
            .compare_op = SDL_GPU_COMPAREOP_LESS,
            .enable_depth_test = true,
            .enable_depth_write = true,
        },
        .target_info = {
            .color_target_descriptions = NULL,
            .num_color_targets = 0,
            .depth_stencil_format = shadow_format,
            .has_depth_stencil_target = true,
        },
    };
    pipe_shadow = SDL_CreateGPUGraphicsPipeline(device, &shd_info);

    SDL_GPUVertexBufferDescription ui_vb = {
        .slot = 0,
        .pitch = 6u * sizeof(float),
        .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX,
    };
    SDL_GPUVertexAttribute ui_attrs[2] = {
        { .location = 0, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, .offset = 0u },
        { .location = 1, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 8u },
    };
    SDL_GPUColorTargetDescription color_desc_blend = {
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .blend_state = {
            .src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA,
            .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .color_blend_op = SDL_GPU_BLENDOP_ADD,
            .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA,
            .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
            .enable_blend = true,
        },
    };
    SDL_GPUGraphicsPipelineCreateInfo ui_info = {
        .vertex_shader = ui_vs,
        .fragment_shader = ui_fs,
        .vertex_input_state = {
            .vertex_buffer_descriptions = &ui_vb,
            .num_vertex_buffers = 1,
            .vertex_attributes = ui_attrs,
            .num_vertex_attributes = 2,
        },
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .rasterizer_state = {
            .fill_mode = SDL_GPU_FILLMODE_FILL,
            .cull_mode = SDL_GPU_CULLMODE_NONE,
            .front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE,
            .enable_depth_clip = true,
        },
        .depth_stencil_state = {
            .compare_op = SDL_GPU_COMPAREOP_ALWAYS,
            .enable_depth_test = false,
            .enable_depth_write = false,
        },
        .target_info = {
            .color_target_descriptions = &color_desc_blend,
            .num_color_targets = 1,
            .depth_stencil_format = depth_format,
            .has_depth_stencil_target = true,
        },
    };
    pipe_ui = SDL_CreateGPUGraphicsPipeline(device, &ui_info);

    SDL_ReleaseGPUShader(device, fwd_vs);
    SDL_ReleaseGPUShader(device, fwd_fs);
    SDL_ReleaseGPUShader(device, shd_vs);
    SDL_ReleaseGPUShader(device, shd_fs);
    SDL_ReleaseGPUShader(device, ui_vs);
    SDL_ReleaseGPUShader(device, ui_fs);

    if (!pipe_forward_3d || !pipe_forward_2d || !pipe_shadow || !pipe_ui) {
        fprintf(stderr, "SDL_CreateGPUGraphicsPipeline failed: %s\n", SDL_GetError());
        goto fail;
    }

    contact_sampler = SDL_CreateGPUSampler(device, &(SDL_GPUSamplerCreateInfo){
        .min_filter = SDL_GPU_FILTER_LINEAR,
        .mag_filter = SDL_GPU_FILTER_LINEAR,
        .mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
    });
    shadow_sampler = SDL_CreateGPUSampler(device, &(SDL_GPUSamplerCreateInfo){
        .min_filter = SDL_GPU_FILTER_NEAREST,
        .mag_filter = SDL_GPU_FILTER_NEAREST,
        .mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
    });
    contact_tex = SDL_CreateGPUTexture(device, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_R8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = CONTACT_SIZE,
        .height = CONTACT_SIZE,
        .layer_count_or_depth = 1,
        .num_levels = 1,
    });
    shadow_tex = SDL_CreateGPUTexture(device, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = shadow_format,
        .usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = SHADOW_SIZE,
        .height = SHADOW_SIZE,
        .layer_count_or_depth = 1,
        .num_levels = 1,
    });
    if (!contact_sampler || !shadow_sampler || !contact_tex || !shadow_tex) {
        fprintf(stderr, "Failed to create SDL3 samplers/textures: %s\n", SDL_GetError());
        goto fail;
    }

    memset(&vert_ubo, 0, sizeof(vert_ubo));
    memset(&frag_ubo, 0, sizeof(frag_ubo));
    memset(&shadow_ubo, 0, sizeof(shadow_ubo));
    set_identity(vert_ubo.model);
    set_identity(vert_ubo.vp);
    set_identity(vert_ubo.light_vp);
    vert_ubo.color[0] = 1.0f;
    vert_ubo.color[1] = 1.0f;
    vert_ubo.color[2] = 1.0f;
    vert_ubo.color[3] = 1.0f;
    set_identity(shadow_ubo.model);
    set_identity(shadow_ubo.light_vp);

    if (!upload_buffer_pair(v, nv, ix, ni, pixels, length, 1)) goto fail;

    in_shadow_pass = 0;
    has_shadow = 0;
    shadow_needs_clear = 0;
    main_needs_clear = 0;
    depth_needs_clear = 0;
    return 1;

fail:
    kairo_release();
    return 0;
}

int32_t kairo_reupload(const double *v, size_t nv, const uint32_t *ix, size_t ni) {
    if (!device || !vbuf || !v || !ix || !nv || nv % 9 || !ni ||
        nv > 10000000 || ni > 10000000 ||
        nv > MAX_FLOAT_COUNT || ni > MAX_U32_COUNT) {
        return 0;
    }
    for (size_t i = 0; i < ni; i++) {
        if (ix[i] >= nv / 9) return 0;
    }
    return upload_buffer_pair(v, nv, ix, ni, NULL, 0, 0);
}

void kairo_texture(const uint8_t *pixels, size_t length) {
    if (!device || !contact_tex || !pixels || length != CONTACT_SIZE * CONTACT_SIZE) return;
    if (!flush_pending(0)) return;
    SDL_GPUTransferBuffer *xfer = SDL_CreateGPUTransferBuffer(device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = CONTACT_SIZE * CONTACT_SIZE,
    });
    if (!xfer) return;
    void *dst = SDL_MapGPUTransferBuffer(device, xfer, false);
    if (!dst) {
        SDL_ReleaseGPUTransferBuffer(device, xfer);
        return;
    }
    memcpy(dst, pixels, CONTACT_SIZE * CONTACT_SIZE);
    SDL_UnmapGPUTransferBuffer(device, xfer);

    end_pass();
    int owned_cmd = (cmd == NULL);
    if (!ensure_cmd()) {
        SDL_ReleaseGPUTransferBuffer(device, xfer);
        return;
    }
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) {
        if (owned_cmd) {
            SDL_CancelGPUCommandBuffer(cmd);
            cmd = NULL;
        }
        SDL_ReleaseGPUTransferBuffer(device, xfer);
        return;
    }
    SDL_UploadToGPUTexture(copy,
        &(SDL_GPUTextureTransferInfo){
            .transfer_buffer = xfer,
            .offset = 0,
            .pixels_per_row = CONTACT_SIZE,
            .rows_per_layer = CONTACT_SIZE,
        },
        &(SDL_GPUTextureRegion){
            .texture = contact_tex,
            .w = CONTACT_SIZE,
            .h = CONTACT_SIZE,
            .d = 1,
        },
        true);
    SDL_EndGPUCopyPass(copy);
    if (owned_cmd) {
        SDL_SubmitGPUCommandBuffer(cmd);
        cmd = NULL;
    }
    SDL_ReleaseGPUTransferBuffer(device, xfer);
}

void kairo_viewport(int32_t x, int32_t y, int32_t w, int32_t h) {
    float top_y = (float)(height - (y + h));
    cur_vp = (SDL_GPUViewport){
        .x = (float)x,
        .y = top_y,
        .w = (float)w,
        .h = (float)h,
        .min_depth = 0.0f,
        .max_depth = 1.0f,
    };
}

void kairo_clear_depth(void) {
    if (in_shadow_pass) return;
    if (draw_queue_len == 0) {
        depth_needs_clear = 1;
        return;
    }
    if (draw_queue[draw_queue_len - 1].kind == DRAW_CLEAR_DEPTH) return;
    QueuedDraw d;
    memset(&d, 0, sizeof(d));
    d.kind = DRAW_CLEAR_DEPTH;
    (void)push_draw(&d);
}

void kairo_shadow_begin(const double *light_vp, size_t n) {
    if (!light_vp || n != 16 || !shadow_tex || !device) return;
    flush_pending(0);
    end_pass();
    if (!ensure_cmd()) return;
    for (int i = 0; i < 16; i++) {
        float val = (float)light_vp[i];
        vert_ubo.light_vp[i] = val;
        shadow_ubo.light_vp[i] = val;
    }
    in_shadow_pass = 1;
    shadow_needs_clear = 1;
}

void kairo_shadow_end(void) {
    if (!in_shadow_pass) return;
    flush_pending(1);
    in_shadow_pass = 0;
    has_shadow = 1;
    frag_ubo.shadow_enabled = 1;
}

void kairo_begin(int32_t depth, double r, double g, double b) {
    if (!device) return;
    flush_pending(0);
    end_pass();
    if (!ensure_cmd()) return;
    in_shadow_pass = 0;
    main_depth_enabled = (depth != 0);
    clear_r = (float)r;
    clear_g = (float)g;
    clear_b = (float)b;
    main_needs_clear = 1;
    depth_needs_clear = 0;
    frag_ubo.shadow_enabled = has_shadow;
    has_shadow = 0;
    cur_vp = (SDL_GPUViewport){ 0.0f, 0.0f, (float)width, (float)height, 0.0f, 1.0f };
}

// The SDL3 probe uses the simple sky and has no environment maps.
void kairo_skyline(const double *data, size_t n) { (void)data; (void)n; }

void kairo_lights(const double *data, size_t n) {
    if ((n > 0 && !data) || n > 32 || n % 4) return;
    frag_ubo.light_count = (int32_t)(n / 4);
    for (size_t i = 0; i < n; i++) frag_ubo.lights[i] = (float)data[i];
}

void kairo_matrix(int32_t slot, const double *m, size_t n) {
    if (!m || n != 16) return;
    if (in_shadow_pass) {
        if (slot) {
            for (int i = 0; i < 16; i++) shadow_ubo.model[i] = (float)m[i];
        }
        return;
    }
    float *dst = slot ? vert_ubo.model : vert_ubo.vp;
    for (int i = 0; i < 16; i++) dst[i] = (float)m[i];
}

int32_t kairo_draw(uint32_t first, uint32_t count, int32_t kind, double r, double g, double b) {
    if (count == 0) return 1;
    if (!device || !vbuf || !ibuf || !dummy_inst_buf || (uint64_t)first + count > index_count) return 0;

    QueuedDraw d;
    memset(&d, 0, sizeof(d));
    if (in_shadow_pass) {
        if (!pipe_shadow || !shadow_tex) return 0;
        d.kind = DRAW_SHADOW;
        d.u.shadow.ubo = shadow_ubo;
        d.u.shadow.ubo.instanced = 0;
        d.u.shadow.first = first;
        d.u.shadow.count = count;
        d.u.shadow.instance_count = 1u;
        d.u.shadow.data_offset = 0u;
        d.u.shadow.instanced = 0;
    } else {
        SDL_GPUGraphicsPipeline *pipe = main_depth_enabled ? pipe_forward_3d : pipe_forward_2d;
        if (!pipe || !contact_tex || !contact_sampler || !shadow_tex || !shadow_sampler) return 0;
        if (cur_vp.w <= 0.0f || cur_vp.h <= 0.0f) return 1;
        vert_ubo.color[0] = (float)r;
        vert_ubo.color[1] = (float)g;
        vert_ubo.color[2] = (float)b;
        vert_ubo.color[3] = 1.0f;
        vert_ubo.mode = kind;
        d.kind = DRAW_MAIN;
        d.u.main.vert_ubo = vert_ubo;
        d.u.main.vert_ubo.instanced = 0;
        d.u.main.frag_ubo = frag_ubo;
        d.u.main.vp = cur_vp;
        d.u.main.first = first;
        d.u.main.count = count;
        d.u.main.instance_count = 1u;
        d.u.main.data_offset = 0u;
        d.u.main.depth_enabled = main_depth_enabled;
        d.u.main.instanced = 0;
    }
    return push_draw(&d);
}

int32_t kairo_draw_instanced(uint32_t first, uint32_t count, const double *instances, size_t n) {
    if (!n || !count) return 1;
    if (!instances || n > MAX_FLOAT_COUNT) return 0;
    if (!device || !vbuf || !ibuf || (uint64_t)first + count > index_count || n % 20) return 0;

    if (in_shadow_pass) {
        if (!pipe_shadow || !shadow_tex) return 0;
    } else {
        SDL_GPUGraphicsPipeline *pipe = main_depth_enabled ? pipe_forward_3d : pipe_forward_2d;
        if (!pipe || !contact_tex || !contact_sampler || !shadow_tex || !shadow_sampler) return 0;
        if (cur_vp.w <= 0.0f || cur_vp.h <= 0.0f) return 1;
    }

    uint32_t offset_bytes = 0;
    if (!append_floats(&inst_scratch, &inst_scratch_len, &inst_scratch_cap,
                       instances, n, &offset_bytes)) {
        return 0;
    }

    QueuedDraw d;
    memset(&d, 0, sizeof(d));
    if (in_shadow_pass) {
        d.kind = DRAW_SHADOW;
        d.u.shadow.ubo = shadow_ubo;
        d.u.shadow.ubo.instanced = 1;
        d.u.shadow.first = first;
        d.u.shadow.count = count;
        d.u.shadow.instance_count = (uint32_t)(n / 20);
        d.u.shadow.data_offset = offset_bytes;
        d.u.shadow.instanced = 1;
    } else {
        d.kind = DRAW_MAIN;
        d.u.main.vert_ubo = vert_ubo;
        d.u.main.vert_ubo.instanced = 1;
        d.u.main.frag_ubo = frag_ubo;
        d.u.main.vp = cur_vp;
        d.u.main.first = first;
        d.u.main.count = count;
        d.u.main.instance_count = (uint32_t)(n / 20);
        d.u.main.data_offset = offset_bytes;
        d.u.main.depth_enabled = main_depth_enabled;
        d.u.main.instanced = 1;
    }
    if (!push_draw(&d)) {
        inst_scratch_len -= n;
        return 0;
    }
    return 1;
}

int32_t kairo_ui(const double *verts, size_t n) {
    if (!n) return 1;
    if (!verts || n > MAX_FLOAT_COUNT) return 0;
    if (!device || !pipe_ui || in_shadow_pass || n % 18) return 0;
    if (width <= 0 || height <= 0) return 1;

    uint32_t offset_bytes = 0;
    if (!append_floats(&ui_scratch, &ui_scratch_len, &ui_scratch_cap,
                       verts, n, &offset_bytes)) {
        return 0;
    }

    QueuedDraw d;
    memset(&d, 0, sizeof(d));
    d.kind = DRAW_UI;
    d.u.ui.vertex_count = (uint32_t)(n / 6);
    d.u.ui.data_offset = offset_bytes;
    if (!push_draw(&d)) {
        ui_scratch_len -= n;
        return 0;
    }
    return 1;
}

int32_t kairo_capture(void) {
    const char *path = getenv("KAIRO_CAPTURE");
    if (!device || !color_target || width <= 0 || height <= 0 || !path || !*path) return 0;

    if (!flush_pending(1)) return 0;
    end_pass();
    if (!ensure_cmd()) return 0;

    uint32_t needed = (uint32_t)width * (uint32_t)height * 4u;
    if (!download_buf || download_size < needed) {
        if (download_buf) SDL_ReleaseGPUTransferBuffer(device, download_buf);
        download_buf = SDL_CreateGPUTransferBuffer(device, &(SDL_GPUTransferBufferCreateInfo){
            .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,
            .size = needed,
        });
        if (!download_buf) {
            download_size = 0;
            return 0;
        }
        download_size = needed;
    }

    SDL_GPUCopyPass *readback = SDL_BeginGPUCopyPass(cmd);
    if (!readback) return 0;
    SDL_DownloadFromGPUTexture(readback,
        &(SDL_GPUTextureRegion){
            .texture = color_target,
            .w = (Uint32)width,
            .h = (Uint32)height,
            .d = 1,
        },
        &(SDL_GPUTextureTransferInfo){
            .transfer_buffer = download_buf,
            .offset = 0,
            .pixels_per_row = (Uint32)width,
            .rows_per_layer = (Uint32)height,
        });
    SDL_EndGPUCopyPass(readback);

    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    cmd = NULL;
    if (!fence) return 0;
    bool waited = SDL_WaitForGPUFences(device, true, &fence, 1);
    SDL_ReleaseGPUFence(device, fence);
    if (!waited) return 0;

    const uint8_t *rgba = SDL_MapGPUTransferBuffer(device, download_buf, false);
    if (!rgba) return 0;

    uint8_t *row = malloc((size_t)width * 3u);
    FILE *f = row ? fopen(path, "wb") : NULL;
    if (!f) {
        if (row) perror("Screenshot");
        free(row);
        SDL_UnmapGPUTransferBuffer(device, download_buf);
        return 0;
    }

    int ok = fprintf(f, "P6\n%d %d\n255\n", width, height) > 0;
    for (int y = 0; ok && y < height; y++) {
        const uint8_t *src = rgba + (size_t)y * (size_t)width * 4u;
        for (int x = 0; x < width; x++) {
            row[x * 3 + 0] = src[x * 4 + 0];
            row[x * 3 + 1] = src[x * 4 + 1];
            row[x * 3 + 2] = src[x * 4 + 2];
        }
        if (fwrite(row, 3, (size_t)width, f) != (size_t)width) ok = 0;
    }
    free(row);
    SDL_UnmapGPUTransferBuffer(device, download_buf);
    if (fclose(f) != 0) ok = 0;
    return ok;
}

int32_t kairo_swap(void) {
    if (!device) return 0;
    if (!flush_pending(1)) return 0;
    end_pass();

    if (!is_offscreen && window) {
        if (!ensure_cmd()) return 0;
        SDL_GPUTexture *swap_tex = NULL;
        Uint32 sw = 0, sh = 0;
        if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window, &swap_tex, &sw, &sh)) {
            fprintf(stderr, "SDL_WaitAndAcquireGPUSwapchainTexture failed: %s\n", SDL_GetError());
            SDL_SubmitGPUCommandBuffer(cmd);
            cmd = NULL;
            return 0;
        }
        if (swap_tex && sw > 0 && sh > 0 && color_target) {
            SDL_BlitGPUTexture(cmd, &(SDL_GPUBlitInfo){
                .source = {
                    .texture = color_target,
                    .x = 0, .y = 0,
                    .w = (Uint32)width, .h = (Uint32)height,
                },
                .destination = {
                    .texture = swap_tex,
                    .x = 0, .y = 0,
                    .w = sw, .h = sh,
                },
                .load_op = SDL_GPU_LOADOP_DONT_CARE,
                .flip_mode = SDL_FLIP_NONE,
                .filter = SDL_GPU_FILTER_LINEAR,
                .cycle = false,
            });
        }
    }

    if (cmd) {
        bool ok = SDL_SubmitGPUCommandBuffer(cmd);
        cmd = NULL;
        return ok ? 1 : 0;
    }
    return 1;
}

void kairo_camera(const double *eye_time, size_t n) {
    (void)eye_time;
    (void)n;
}

int32_t kairo_material_texture(int32_t slot, int32_t w, int32_t h, const uint8_t *rgba, size_t len) {
    if (slot < 0 || slot >= 3 || w <= 0 || h <= 0 || !rgba || len != (size_t)w * (size_t)h * 4u) return 0;
    return 1;
}

void kairo_post(int32_t enabled) {
    (void)enabled;
}

void kairo_stats(int32_t frames, double elapsed, double update, double simulation,
                 int32_t draws, int32_t triangles, int32_t active) {
    char line[256];
    double fps = (elapsed > 0.0) ? ((double)frames / elapsed) : 0.0;
    double ms = (frames > 0) ? (elapsed * 1000.0 / (double)frames) : 0.0;
    double upd_ms = (frames > 0) ? (update * 1000.0 / (double)frames) : 0.0;
    snprintf(line, sizeof(line),
             "Kairo | %d frames | %.2f fps | %.3f ms | update %.4f ms | sim %.3f s | %d draws | %d triangles | %d active",
             frames, fps, ms, upd_ms, simulation, draws, triangles, active);
    puts(line);
    if (window) SDL_SetWindowTitle(window, line);
}

// The SDL3 probe is a basic forward path. Keep the ABI linkable while
// advertising no support for the GLES scene material pipeline.
int32_t kairo_image(int32_t id,const uint8_t *src,size_t len) {
    (void)id; (void)src; (void)len; return 0;
}
int32_t kairo_environment(const uint8_t *data,size_t len,int32_t floor_id) {
    (void)data; (void)len; (void)floor_id; return 0;
}
int32_t kairo_tangents(const double *data,size_t n) {
    (void)data; (void)n; return 0;
}
void kairo_surface(const int32_t *ids,size_t count,const double *params,size_t n) {
    (void)ids; (void)count; (void)params; (void)n;
}
int32_t kairo_scene_maps(void) { return 0; }
