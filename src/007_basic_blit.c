
#include <SDL3/SDL.h>
#include "example_base.h"

typedef struct BasicBlitData {
    SDL_GPUTransferBuffer *TransferBuffer;
    SDL_GPUTexture *GpuTexture;
    Uint32 TextureWidth;
    Uint32 TextureHeight;
} BasicBlitData;

static int Init(Context *c) {
    BasicBlitData* data = SDL_calloc(1, sizeof(BasicBlitData));
    if (!data) return 1;


    c->ExampleData = data;
    return 0;
}

static void OnAppEvent(Context *c, SDL_Event *event) {
    BasicBlitData *ctx = (BasicBlitData *)c->ExampleData;
    (void)ctx;
}

static int Update(Context *c) {
    (void)c;
    return 0;
}

static int Draw(Context *c) {
    BasicBlitData* data = (BasicBlitData *)c->ExampleData;

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(c->Device);

    SDL_GPUTexture *swapchain = NULL;
    Uint32 width;
    Uint32 height;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, c->Window, &swapchain, &width, &height)) {
        return -1;
    }

    if (swapchain && width > 0 && height > 0) {

        // renew texture and transferbuffer with updated dimensions
        if (data->TextureWidth != width || data->TextureHeight != height) {
            // release both
            if (data->TransferBuffer) SDL_ReleaseGPUTransferBuffer(c->Device, data->TransferBuffer);
            if (data->GpuTexture) SDL_ReleaseGPUTexture(c->Device, data->GpuTexture);

            SDL_GPUTextureCreateInfo tci = {0};
            tci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
            tci.type = SDL_GPU_TEXTURETYPE_2D;
            tci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM; // 4 channels each 8 bits
            tci.width = width;
            tci.height = height;
            tci.num_levels = 1;
            tci.layer_count_or_depth = 1;

            data->GpuTexture = SDL_CreateGPUTexture(c->Device, &tci);
            if (!data->GpuTexture) {
                SDL_Log("Failed to create texture: %s", SDL_GetError());
                SDL_SubmitGPUCommandBuffer(cmd);
                return 1;
            }

            SDL_GPUTransferBufferCreateInfo tbci = {0};
            tbci.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            tbci.size = width * height * 4;

            data->TransferBuffer = SDL_CreateGPUTransferBuffer(c->Device, &tbci);
            if (!data->TransferBuffer) {
                SDL_Log("Failed to create transfer buffer: %s", SDL_GetError());
                SDL_SubmitGPUCommandBuffer(cmd);
                return 1;
            }

            data->TextureWidth = width;
            data->TextureHeight = height;
        }

        Uint32 *pixels = SDL_MapGPUTransferBuffer(c->Device, data->TransferBuffer, true);
        if (pixels) {
            // write pixels here
            Uint32 *row = pixels;
            for (int y = 0; y < data->TextureHeight; y++) {
                Uint32 *pixel = row;
                for (int x = 0; x < data->TextureWidth; x++) {
                    Uint8 r = 78;
                    Uint8 g = 33;
                    Uint8 b = 23;
                    Uint8 a = 255;
                    // pixel[x] = (r << 24) | (g << 16) | (b << 8) | (a);
                    // pack as ABGR because little endian shizzle
                    pixel[x] = ((Uint32)a << 24) | (b << 16) | (g << 8) | (r);
                }
                row += data->TextureWidth;
            }

            SDL_UnmapGPUTransferBuffer(c->Device, data->TransferBuffer);
        }


        SDL_GPUCopyPass *copy_pass = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureTransferInfo src = { .transfer_buffer = data->TransferBuffer };
        SDL_GPUTextureRegion dst = { .texture = data->GpuTexture, .w = width, .h = height, .d = 1 };
        SDL_UploadToGPUTexture(copy_pass, &src, &dst, true);
        SDL_EndGPUCopyPass(copy_pass);


        SDL_GPUBlitInfo blit = {0};
        blit.source.texture = data->GpuTexture;
        blit.source.w = width;
        blit.source.h = height;
        blit.destination.texture = swapchain;
        blit.destination.w = width;
        blit.destination.h = height;
        SDL_BlitGPUTexture(cmd, &blit);
    }

    SDL_SubmitGPUCommandBuffer(cmd);

    return 0;
}

static void Quit(Context *c) {
    BasicBlitData* data = c->ExampleData;
    if (data->TransferBuffer) SDL_ReleaseGPUTransferBuffer(c->Device, data->TransferBuffer);
    if (data->GpuTexture) SDL_ReleaseGPUTexture(c->Device, data->GpuTexture);
    SDL_free(data);
    c->ExampleData = NULL;
}

Example BasicBlit_Example = {
    "BasicBlit", Init, Update, Draw, Quit
};