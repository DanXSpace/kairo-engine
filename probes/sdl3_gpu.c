#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    float x, y, z;
    float r, g, b;
} Vertex;

static SDL_GPUShader *load_spirv(SDL_GPUDevice *device, const char *path, SDL_GPUShaderStage stage) {
    size_t size = 0;
    void *code = SDL_LoadFile(path, &size);
    if (!code) {
        fprintf(stderr, "Failed to read shader %s: %s\n", path, SDL_GetError());
        return NULL;
    }
    SDL_GPUShaderCreateInfo info = {
        .code = (const Uint8 *)code,
        .code_size = size,
        .entrypoint = "main",
        .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .stage = stage,
    };
    SDL_GPUShader *shader = SDL_CreateGPUShader(device, &info);
    SDL_free(code);
    if (!shader) {
        fprintf(stderr, "SDL_CreateGPUShader(%s) failed: %s\n", path, SDL_GetError());
    }
    return shader;
}

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "usage: %s <vert.spv> <frag.spv> <out.ppm>\n", argv[0]);
        return 2;
    }
    const uint32_t width = 960;
    const uint32_t height = 540;
    int status = 0;
    SDL_GPUDevice *device = NULL;
    SDL_GPUShader *vert = NULL;
    SDL_GPUShader *frag = NULL;
    SDL_GPUGraphicsPipeline *pipeline = NULL;
    SDL_GPUBuffer *vbuf = NULL;
    SDL_GPUBuffer *ibuf = NULL;
    SDL_GPUTransferBuffer *upload = NULL;
    SDL_GPUTexture *target = NULL;
    SDL_GPUTransferBuffer *download = NULL;
    SDL_GPUFence *fence = NULL;
    FILE *out = NULL;
    int download_mapped = 0;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 3;
    }
    device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, true, NULL);
    if (!device) {
        fprintf(stderr, "SDL_CreateGPUDevice failed: %s\n", SDL_GetError());
        status = 3;
        goto cleanup;
    }
    printf("SDL3 GPU driver: %s\n", SDL_GetGPUDeviceDriver(device));

    vert = load_spirv(device, argv[1], SDL_GPU_SHADERSTAGE_VERTEX);
    frag = load_spirv(device, argv[2], SDL_GPU_SHADERSTAGE_FRAGMENT);
    if (!vert || !frag) {
        status = 4;
        goto cleanup;
    }

    SDL_GPUVertexBufferDescription vb_desc = {
        .slot = 0,
        .pitch = sizeof(Vertex),
        .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX,
    };
    SDL_GPUVertexAttribute attrs[2] = {
        { .location = 0, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 0 },
        { .location = 1, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 12 },
    };
    SDL_GPUColorTargetDescription target_desc = {
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
    };
    SDL_GPUGraphicsPipelineCreateInfo pipe_info = {
        .vertex_shader = vert,
        .fragment_shader = frag,
        .vertex_input_state = {
            .vertex_buffer_descriptions = &vb_desc,
            .num_vertex_buffers = 1,
            .vertex_attributes = attrs,
            .num_vertex_attributes = 2,
        },
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .rasterizer_state = {
            .fill_mode = SDL_GPU_FILLMODE_FILL,
            .cull_mode = SDL_GPU_CULLMODE_NONE,
            .front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE,
        },
        .target_info = {
            .color_target_descriptions = &target_desc,
            .num_color_targets = 1,
        },
    };
    pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipe_info);
    SDL_ReleaseGPUShader(device, vert); vert = NULL;
    SDL_ReleaseGPUShader(device, frag); frag = NULL;
    if (!pipeline) {
        fprintf(stderr, "SDL_CreateGPUGraphicsPipeline failed: %s\n", SDL_GetError());
        status = 4;
        goto cleanup;
    }

    const Vertex verts[3] = {
        { -0.4f, -0.62f, 0.0f, 0.24f, 0.32f, 1.00f },
        {  0.4f, -0.62f, 0.0f, 0.06f, 1.00f, 0.83f },
        {  0.0f,  0.65f, 0.0f, 1.00f, 0.24f, 0.34f },
    };
    const uint32_t indices[3] = { 0, 1, 2 };

    vbuf = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_VERTEX,
        .size = sizeof(verts),
    });
    ibuf = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_INDEX,
        .size = sizeof(indices),
    });
    upload = SDL_CreateGPUTransferBuffer(device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = sizeof(verts) + sizeof(indices),
    });
    target = SDL_CreateGPUTexture(device, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = width,
        .height = height,
        .layer_count_or_depth = 1,
        .num_levels = 1,
    });
    download = SDL_CreateGPUTransferBuffer(device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,
        .size = width * height * 4,
    });
    if (!vbuf || !ibuf || !upload || !target || !download) {
        fprintf(stderr, "Failed to allocate GPU resources: %s\n", SDL_GetError());
        status = 4;
        goto cleanup;
    }

    uint8_t *mapped = SDL_MapGPUTransferBuffer(device, upload, false);
    if (!mapped) {
        fprintf(stderr, "SDL_MapGPUTransferBuffer(upload) failed: %s\n", SDL_GetError());
        status = 4;
        goto cleanup;
    }
    SDL_memcpy(mapped, verts, sizeof(verts));
    SDL_memcpy(mapped + sizeof(verts), indices, sizeof(indices));
    SDL_UnmapGPUTransferBuffer(device, upload);

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!cmd) {
        fprintf(stderr, "SDL_AcquireGPUCommandBuffer failed: %s\n", SDL_GetError());
        status = 5;
        goto cleanup;
    }
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) {
        fprintf(stderr, "SDL_BeginGPUCopyPass(upload) failed: %s\n", SDL_GetError());
        status = 5;
        goto cleanup;
    }
    SDL_UploadToGPUBuffer(copy,
        &(SDL_GPUTransferBufferLocation){ .transfer_buffer = upload, .offset = 0 },
        &(SDL_GPUBufferRegion){ .buffer = vbuf, .offset = 0, .size = sizeof(verts) },
        false);
    SDL_UploadToGPUBuffer(copy,
        &(SDL_GPUTransferBufferLocation){ .transfer_buffer = upload, .offset = sizeof(verts) },
        &(SDL_GPUBufferRegion){ .buffer = ibuf, .offset = 0, .size = sizeof(indices) },
        false);
    SDL_EndGPUCopyPass(copy);

    SDL_GPUColorTargetInfo color_target = {
        .texture = target,
        .clear_color = { 0.039f, 0.055f, 0.098f, 1.0f },
        .load_op = SDL_GPU_LOADOP_CLEAR,
        .store_op = SDL_GPU_STOREOP_STORE,
    };
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &color_target, 1, NULL);
    if (!pass) {
        fprintf(stderr, "SDL_BeginGPURenderPass failed: %s\n", SDL_GetError());
        status = 5;
        goto cleanup;
    }
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUVertexBuffers(pass, 0, &(SDL_GPUBufferBinding){ .buffer = vbuf, .offset = 0 }, 1);
    SDL_BindGPUIndexBuffer(pass, &(SDL_GPUBufferBinding){ .buffer = ibuf, .offset = 0 }, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    SDL_DrawGPUIndexedPrimitives(pass, 3, 1, 0, 0, 0);
    SDL_EndGPURenderPass(pass);

    SDL_GPUCopyPass *readback = SDL_BeginGPUCopyPass(cmd);
    if (!readback) {
        fprintf(stderr, "SDL_BeginGPUCopyPass(download) failed: %s\n", SDL_GetError());
        status = 5;
        goto cleanup;
    }
    SDL_DownloadFromGPUTexture(readback,
        &(SDL_GPUTextureRegion){ .texture = target, .w = width, .h = height, .d = 1 },
        &(SDL_GPUTextureTransferInfo){ .transfer_buffer = download, .offset = 0, .pixels_per_row = width, .rows_per_layer = height });
    SDL_EndGPUCopyPass(readback);

    fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!fence || !SDL_WaitForGPUFences(device, true, &fence, 1)) {
        fprintf(stderr, "GPU submit/wait failed: %s\n", SDL_GetError());
        status = 5;
        goto cleanup;
    }

    const uint8_t *rgba = SDL_MapGPUTransferBuffer(device, download, false);
    if (!rgba) {
        fprintf(stderr, "SDL_MapGPUTransferBuffer(download) failed: %s\n", SDL_GetError());
        status = 6;
        goto cleanup;
    }
    download_mapped = 1;

    out = fopen(argv[3], "wb");
    if (!out) {
        fprintf(stderr, "Failed to open %s\n", argv[3]);
        status = 6;
        goto cleanup;
    }
    if (fprintf(out, "P6\n%u %u\n255\n", width, height) < 0) {
        status = 6;
        goto cleanup;
    }
    for (uint32_t i = 0; i < width * height; i++) {
        if (fwrite(rgba + i * 4, 1, 3, out) != 3) {
            status = 6;
            goto cleanup;
        }
    }
    if (fclose(out) != 0) {
        out = NULL;
        status = 6;
        goto cleanup;
    }
    out = NULL;

cleanup:
    if (out) fclose(out);
    if (download_mapped && device && download) SDL_UnmapGPUTransferBuffer(device, download);
    if (fence && device) SDL_ReleaseGPUFence(device, fence);
    if (download && device) SDL_ReleaseGPUTransferBuffer(device, download);
    if (upload && device) SDL_ReleaseGPUTransferBuffer(device, upload);
    if (target && device) SDL_ReleaseGPUTexture(device, target);
    if (ibuf && device) SDL_ReleaseGPUBuffer(device, ibuf);
    if (vbuf && device) SDL_ReleaseGPUBuffer(device, vbuf);
    if (pipeline && device) SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    if (vert && device) SDL_ReleaseGPUShader(device, vert);
    if (frag && device) SDL_ReleaseGPUShader(device, frag);
    if (device) SDL_DestroyGPUDevice(device);
    SDL_Quit();
    return status;
}
