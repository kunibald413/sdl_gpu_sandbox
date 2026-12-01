
#include <SDL3/SDL.h>
#include "example_base.h"
#include "shaders.h"

typedef struct BatchedShapesCtx {
    SDL_FColor Color;
    SDL_GPUBuffer *StorageBuffer;
    SDL_GPUTransferBuffer *DataTransferBuffer;
    SDL_GPUGraphicsPipeline *GraphicsPipeline;
} BatchedShapesCtx;

// shapedata
//    float x,y screen pos
//    float half_extent (radius)
//    u32 packed rgb color

typedef struct ShapeData {
    float X, Y; // screen pos
    float HalfExtent; // or radius
    uint32_t Color; // packed rbg
} ShapeData;

#define MAX_SHAPES (1 << 20)

// cam2d (cpu)
//    double x,y (its world pos)
//    double zoom (px per world unit)
//    

// vert shadder
//      index data by instance_d from strucuted buffer
//      fixed quad positions (6)
//      unpacks color to 4 floats

// frag 
//   output color

static int Init(Context *c) {
    BatchedShapesCtx* data = SDL_calloc(1, sizeof(BatchedShapesCtx));
    if (!data) return 1;
    data->Color = (SDL_FColor) {0.01, 0.02, 0.05, 1.0};
    c->ExampleData = data;
    // shaders
    SDL_GPUShader *vert = LoadShader(c->Device, "BatchedShapes.vert", 0, 1, 1, 0);
    if (!vert) {SDL_Log("Failed create vert shader %s", SDL_GetError()); return 1; }
    
    SDL_GPUShader *frag = LoadShader(c->Device, "BatchedShapes.frag", 0, 0, 0, 0);
    if (!frag) {SDL_Log("Failed create frag shader %s", SDL_GetError()); return 1; }

    // storage buffer
    SDL_GPUBufferCreateInfo store_buff_info = {
        .size = MAX_SHAPES * sizeof(ShapeData),
        .usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ
    };
    SDL_GPUBuffer *storage_buff = SDL_CreateGPUBuffer(c->Device, &store_buff_info);
    if (!storage_buff) {SDL_Log("Failed create storage buffer %s", SDL_GetError()); return 1; }

    SDL_Log("max shapes: %d, storage buffer size: %u kb", MAX_SHAPES, store_buff_info.size / 1024);

    // transfer buffer
    SDL_GPUTransferBufferCreateInfo transfer_buff_info = {
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = store_buff_info.size
    };
    SDL_GPUTransferBuffer *transfer_buff = SDL_CreateGPUTransferBuffer(c->Device, &transfer_buff_info);
    if (!transfer_buff) {SDL_Log("Failed create transfer buffer %s", SDL_GetError()); return 1; }
    
    // graphics pipe
    
    SDL_GPUGraphicsPipelineCreateInfo pipe_info = {0};
    pipe_info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe_info.vertex_shader = vert;
    pipe_info.fragment_shader = frag;

    pipe_info.target_info = (SDL_GPUGraphicsPipelineTargetInfo) {
        .num_color_targets = 1,
        .color_target_descriptions = (SDL_GPUColorTargetDescription[]){{
            .format = SDL_GetGPUSwapchainTextureFormat(c->Device, c->Window)
        }}
    };

    SDL_GPUGraphicsPipeline *pipe = SDL_CreateGPUGraphicsPipeline(c->Device, &pipe_info);
    
    SDL_ReleaseGPUShader(c->Device, vert);
    SDL_ReleaseGPUShader(c->Device, frag);
    if (!pipe) {SDL_Log("Failed create graphics pipeline %s", SDL_GetError()); return 1; }

    data->StorageBuffer = storage_buff;
    data->DataTransferBuffer = transfer_buff;
    data->GraphicsPipeline = pipe;
    c->ExampleData = data;

    return 0;
}

static int Update(Context *c) {
    (void)c;
    return 0;
}

static int Draw(Context *c) {
    BatchedShapesCtx* data = (BatchedShapesCtx *)c->ExampleData;

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(c->Device);

    SDL_GPUTexture *swapchain = NULL;
    Uint32 width;
    Uint32 height;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, c->Window, &swapchain, &width, &height)) {
        return -1;
    }

    if (swapchain) {
        SDL_GPUColorTargetInfo cti = {0};
        cti.texture     = swapchain;
        cti.clear_color = data->Color;
        cti.load_op     = SDL_GPU_LOADOP_CLEAR;
        cti.store_op    = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &cti, 1, NULL);

        // bind pipe
        // bind storage buffer
        // push screen size uniform
        // draw primitives (6 verts, )

        SDL_EndGPURenderPass(pass);
    }
    SDL_SubmitGPUCommandBuffer(cmd);

    return 0;
}

static void Quit(Context *c) {
    BatchedShapesCtx* data = c->ExampleData;

    if (data->StorageBuffer) SDL_ReleaseGPUBuffer(c->Device, data->StorageBuffer);
    data->StorageBuffer = NULL;

    if (data->DataTransferBuffer) SDL_ReleaseGPUTransferBuffer(c->Device, data->DataTransferBuffer);
    data->DataTransferBuffer = NULL;

    if (data->GraphicsPipeline) SDL_ReleaseGPUGraphicsPipeline(c->Device, data->GraphicsPipeline);
    data->GraphicsPipeline = NULL;

    SDL_free(data);
    c->ExampleData = NULL;
}

Example BatchedShapes_Example = {
    "BatchedShapes", Init, Update, Draw, Quit
};