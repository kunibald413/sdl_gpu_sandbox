
#include <SDL3/SDL.h>
#include "example_base.h"
#include "shaders.h"

typedef enum RenderMode {
    MODE_RECT = 0,
    MODE_CIRCLE = 1,
    MODE_TRIANGLE = 2,
    MODE_DIAMOND = 3,
    MODE_DIAMOND_HOLLOW = 4,
    MODE_RING = 5,
    MODE_GLOW = 6,
    MODE_SPRITE = 7,
} RenderMode;
#define NUM_MODES (MODE_SPRITE + 1)

typedef struct RenderInstance {
    // screen position (center)
    float x, y;  
    // half size in pixels
    float half_w, half_h; 
    // radians
    float rotation;  
    // enum
    uint32_t mode; 
    // packed atlas rect: u0 (8b), v0 (8b), u1 (8b), v1 (8b)
    uint32_t uv_packed; 
    // packed rgba8
    uint32_t color; 
} RenderInstance;



typedef struct ShapesAndSpritesCtx {
    SDL_FColor ClearColor;
    SDL_GPUBuffer  *StorageBuffer;
    SDL_GPUTransferBuffer *DataTransferBuffer;
    SDL_GPUGraphicsPipeline *GraphicsPipeline;
    SDL_GPUTexture *AtlasTexture;
    SDL_GPUSampler *AtlasSampler;
    RenderInstance *Instances;
    Uint32 VisibleCount;
    int RequestedReroll;
} ShapesAndSpritesCtx;

const double LOD_SPRITE_ZOOM = 0.25;
#define MAX_INSTANCES (1 << 20)
#define QUAD_INDICIES (6)
#define TAUf (6.2831853f)

// todo + zoom lod test, switch between sprite and shape plain shape modes
// cam2d (cpu)
//    double x,y (its world pos)
//    double zoom (px per world unit)
//    

// todo load real sprite atlas

static inline uint32_t PackRGBA8(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return ((uint32_t)r) | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static inline uint32_t PackUV8(uint8_t u0, uint8_t v0, uint8_t u1, uint8_t v1) {
    return ((uint32_t)u0) | ((uint32_t)v0 << 8) | ((uint32_t)u1 << 16) | ((uint32_t)v1 << 24);
}

static void RollInstanceData(RenderInstance *arr, Uint32 count, Uint16 width, Uint16 height) {
    if (count > MAX_INSTANCES) {
        count = (Uint32)MAX_INSTANCES;
    }
    const Sint8 MIN_COLOR = 33;
    const Sint32 MAX_COLOR = 255;

    const float size_max = 25.0;
    const float size_min = 2.0;

    for (Uint32 i = 0; i < count; i++) {
        float half = size_min + SDL_randf() * (size_max - size_min);

        arr[i].x = half + SDL_randf() * ((float)width - half * 2.0f);
        arr[i].y = half + SDL_randf() * ((float)height - half * 2.0f);
        arr[i].half_w = half;
        arr[i].half_h = half;
        arr[i].rotation  = SDL_randf() * TAUf;

        arr[i].mode = i % NUM_MODES; // cylce all modes
        arr[i].uv_packed = PackUV8(0, 0, 255, 255); // full span

        arr[i].color = PackRGBA8(
            (uint8_t)(MIN_COLOR + SDL_rand(MAX_COLOR - MIN_COLOR)),
            (uint8_t)(MIN_COLOR + SDL_rand(MAX_COLOR - MIN_COLOR)),
            (uint8_t)(MIN_COLOR + SDL_rand(MAX_COLOR - MIN_COLOR)),
            255
        );
    }
}

static SDL_GPUTexture* CreateWhiteFallbackTexture(SDL_GPUDevice *device) {
    SDL_GPUTexture *tex = SDL_CreateGPUTexture(device, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = 1,
        .height = 1,
        .layer_count_or_depth = 1,
        .num_levels = 1
    });
    if (!tex) return NULL;

    SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer(device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size  = 4
    });
    if (!tb) {
        SDL_ReleaseGPUTexture(device, tex);
        return NULL;
    }

    uint32_t *px = (uint32_t*)SDL_MapGPUTransferBuffer(device, tb, false);
    *px = 0xFFFFFFFF; // single white pixel, 4 bytes of magnificence
    SDL_UnmapGPUTransferBuffer(device, tb);

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(device);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    SDL_UploadToGPUTexture(
        copy,
        &(SDL_GPUTextureTransferInfo){ .transfer_buffer = tb, .offset = 0 },
        &(SDL_GPUTextureRegion){ .texture = tex, .w = 1, .h = 1, .d = 1 },
        false
    );
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(device, tb);

    return tex;
}

static int Init(Context *c) {
    int windowW, windowH;
    if (!SDL_GetWindowSize(c->Window, &windowW, &windowH)) {
        SDL_Log("Failed to get window size: %s", SDL_GetError());
        return 1;
    }

    ShapesAndSpritesCtx *data = SDL_calloc(1, sizeof(ShapesAndSpritesCtx));
    if (!data) return 1;

    SDL_GPUShader *vert = LoadShader(c->Device, "BatchedShapesAndSprites.vert", 0, 1, 1, 0);
    if (!vert) {
        SDL_Log("Failed to create vert shader: %s", SDL_GetError());
        return 1;
    }
    SDL_GPUShader *frag = LoadShader(c->Device, "BatchedShapesAndSprites.frag", 1, 0, 0, 0);
    if (!frag) {
        SDL_Log("Failed to create frag shader: %s", SDL_GetError());
        return 1;
    }

    // storage
    Uint32 buffer_bytes = MAX_INSTANCES * sizeof(RenderInstance);
    SDL_GPUBuffer *storage_buff = SDL_CreateGPUBuffer(c->Device, &(SDL_GPUBufferCreateInfo){
        .size = buffer_bytes,
        .usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ
    });
    if (!storage_buff) {
        SDL_Log("Failed to create storage buffer: %s", SDL_GetError());
        return 1;
    }

    // transfer
    SDL_GPUTransferBuffer *transfer_buff = SDL_CreateGPUTransferBuffer(c->Device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = buffer_bytes
    });
    if (!transfer_buff) {
        SDL_Log("Failed to create transfer buffer: %s", SDL_GetError());
        return 1;
    }

    // alpha blending enabled for sdf shapes + sprites
    SDL_GPUColorTargetBlendState blend_state = {
        .enable_blend  = true,
        .src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA,
        .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        .color_blend_op = SDL_GPU_BLENDOP_ADD,
        .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
        .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
        .color_write_mask = SDL_GPU_COLORCOMPONENT_R 
                            | SDL_GPU_COLORCOMPONENT_G 
                            | SDL_GPU_COLORCOMPONENT_B 
                            | SDL_GPU_COLORCOMPONENT_A
    };

    SDL_GPUGraphicsPipelineCreateInfo pipe_info = {
        .primitive_type  = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .vertex_shader   = vert,
        .fragment_shader = frag,
        .target_info = {
            .num_color_targets = 1,
            .color_target_descriptions = (SDL_GPUColorTargetDescription[]){{
                .format = SDL_GetGPUSwapchainTextureFormat(c->Device, c->Window),
                .blend_state = blend_state
            }}
        }
    };

    SDL_GPUGraphicsPipeline *pipe = SDL_CreateGPUGraphicsPipeline(c->Device, &pipe_info);
    SDL_ReleaseGPUShader(c->Device, vert);
    SDL_ReleaseGPUShader(c->Device, frag);
    if (!pipe) {
        SDL_Log("Failed to create graphics pipeline: %s", SDL_GetError());
        return 1;
    }

    // 1x1 white texture + sampler so sprite mode works before loading a real sprite sheet
    SDL_GPUTexture *atlas_tex = CreateWhiteFallbackTexture(c->Device);
    SDL_GPUSampler *atlas_sampler = SDL_CreateGPUSampler(c->Device, &(SDL_GPUSamplerCreateInfo){
        .min_filter = SDL_GPU_FILTER_LINEAR,
        .mag_filter = SDL_GPU_FILTER_LINEAR,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE
    });
    if (!atlas_tex || !atlas_sampler) {
        SDL_Log("Failed to create fallback texture/sampler: %s", SDL_GetError());
        return 1;
    }

    RenderInstance *instances = SDL_calloc(MAX_INSTANCES, sizeof(RenderInstance));
    if (!instances) {
        SDL_Log("Failed to allocate instance array: %s", SDL_GetError());
        return 1;
    }

    data->StorageBuffer = storage_buff;
    data->DataTransferBuffer = transfer_buff;
    data->GraphicsPipeline = pipe;
    data->AtlasTexture = atlas_tex;
    data->AtlasSampler = atlas_sampler;
    data->Instances = instances;
    data->VisibleCount = NUM_MODES;
    data->RequestedReroll = 0;
    data->ClearColor = (SDL_FColor){ 0.015f, 0.015f, 0.025f, 1.0f };

    c->ExampleData = data;

    RollInstanceData(instances, data->VisibleCount, (Uint16)windowW, (Uint16)windowH);
    return 0;
}

static void OnAppEvent(Context *c, SDL_Event *event) {
    ShapesAndSpritesCtx *ctx = (ShapesAndSpritesCtx *)c->ExampleData;
    if (event->type == SDL_EVENT_KEY_DOWN) {
        const int step = 8;
        if (event->key.key == SDLK_UP && ctx->VisibleCount < MAX_INSTANCES) {
            ctx->VisibleCount += step;
            if (ctx->VisibleCount > MAX_INSTANCES) ctx->VisibleCount = MAX_INSTANCES;
            ctx->RequestedReroll++;
        }
        if (event->key.key == SDLK_DOWN && ctx->VisibleCount > step) {
            ctx->VisibleCount -= step;
        }
        if (event->key.key == SDLK_R) {
            ctx->RequestedReroll++;
        }
    }
}


static int Update(Context *c) {
    ShapesAndSpritesCtx *data = (ShapesAndSpritesCtx *)c->ExampleData;

    int windowW, windowH;
    if (data->RequestedReroll && data->VisibleCount > 0 && SDL_GetWindowSize(c->Window, &windowW, &windowH)) {
        data->RequestedReroll = 0;
        RollInstanceData(data->Instances, data->VisibleCount, (Uint16)windowW, (Uint16)windowH);
    }

    // rotate shapes slowly to test directional triangles & sprites
    for (Uint32 i = 0; i < data->VisibleCount; i++) {
        data->Instances[i].rotation += 0.01f;
    }
    return 0;
}

static int Draw(Context *c) {
    ShapesAndSpritesCtx *data = (ShapesAndSpritesCtx *)c->ExampleData;
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(c->Device);
    SDL_GPUTexture *swapchain = NULL;
    Uint32 width, height;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, c->Window, &swapchain, &width, &height)) {
        return -1;
    }

    if (swapchain && width && height) {
        Uint32 count = data->VisibleCount;
        if (count > MAX_INSTANCES) count = (Uint32)MAX_INSTANCES;

        if (count > 0) {
            RenderInstance *dst = SDL_MapGPUTransferBuffer(c->Device, data->DataTransferBuffer, true);
            SDL_memcpy(dst, data->Instances, sizeof(RenderInstance) * count);
            SDL_UnmapGPUTransferBuffer(c->Device, data->DataTransferBuffer);
            SDL_GPUCopyPass *copyPass = SDL_BeginGPUCopyPass(cmd);
            
            // macro candidate
            SDL_UploadToGPUBuffer(
                copyPass,
                &(SDL_GPUTransferBufferLocation){
                    .transfer_buffer = data->DataTransferBuffer,
                    .offset = 0
                },
                &(SDL_GPUBufferRegion){ 
                    .buffer = data->StorageBuffer, 
                    .offset = 0, 
                    .size = count * sizeof(RenderInstance) 
                },
                true
            );
            SDL_EndGPUCopyPass(copyPass);
        }

        SDL_GPUColorTargetInfo cti = {
            .texture     = swapchain,
            .clear_color = data->ClearColor,
            .load_op     = SDL_GPU_LOADOP_CLEAR,
            .store_op    = SDL_GPU_STOREOP_STORE
        };
        SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &cti, 1, NULL);
        if (count > 0) {
            SDL_BindGPUGraphicsPipeline(pass, data->GraphicsPipeline);
            SDL_BindGPUVertexStorageBuffers(pass, 0, &data->StorageBuffer, 1);
            SDL_GPUTextureSamplerBinding tex_binding = {
                .texture = data->AtlasTexture,
                .sampler = data->AtlasSampler
            };
            SDL_BindGPUFragmentSamplers(pass, 0, &tex_binding, 1);
            float screen_size[2] = { (float)width, (float)height };
            SDL_PushGPUVertexUniformData(cmd, 0, screen_size, sizeof(screen_size));
            SDL_DrawGPUPrimitives(pass, QUAD_INDICIES, count, 0, 0);
        }
        SDL_EndGPURenderPass(pass);
    }
    SDL_SubmitGPUCommandBuffer(cmd);
    return 0;
}

static void Quit(Context *c) {
    ShapesAndSpritesCtx *data = c->ExampleData;
    if (!data) return;
    if (data->StorageBuffer) SDL_ReleaseGPUBuffer(c->Device, data->StorageBuffer);
    if (data->DataTransferBuffer) SDL_ReleaseGPUTransferBuffer(c->Device, data->DataTransferBuffer);
    if (data->GraphicsPipeline) SDL_ReleaseGPUGraphicsPipeline(c->Device, data->GraphicsPipeline);
    if (data->AtlasTexture) SDL_ReleaseGPUTexture(c->Device, data->AtlasTexture);
    if (data->AtlasSampler) SDL_ReleaseGPUSampler(c->Device, data->AtlasSampler);
    if (data->Instances) SDL_free(data->Instances);
    SDL_free(data);
    c->ExampleData = NULL;
}

Example BatchedShapesAndSprites_Example = {
    "BatchedShapesAndSprites", Init, Update, Draw, Quit, OnAppEvent
};