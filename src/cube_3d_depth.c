

#include <SDL3/SDL.h>
#include "example_base.h"
#include "shaders.h"

typedef struct Cube3DContext {
    SDL_GPUGraphicsPipeline *Pipeline;
    SDL_GPUBuffer *VertexBuffer;
    SDL_GPUBuffer *IndexBuffer;
    SDL_GPUTexture *DepthTexture;

    Uint32 ScreenW;
    Uint32 ScreenH;
    float Angle;
    float CubeScale;
} Cube3DContext;

#define MAX(x, y) ((x > y)? x : y)
#define MIN(x, y) ((x < y)? x : y)

typedef struct Cube3DUniform {
    float MVP[4*4]; // row major
} Cube3DUniform;

typedef struct Cube3DVert {
    float x,y,z;
    float r,g,b;
} Cube3DVert;

// index buffer
// vertex buffer
// graphics pipe with depth
// calc mvp
// push uniforms
// bind vert and index buffers
// draw indexed

static SDL_GPUTexture *Create_Depth_Texture(SDL_GPUDevice *device, int w, int h){
    SDL_GPUTextureCreateInfo tex_info = {0};
    tex_info.type = SDL_GPU_TEXTURETYPE_2D;
    tex_info.format = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
    tex_info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    tex_info.layer_count_or_depth = 1;
    tex_info.num_levels = 1;
    tex_info.width = w;
    tex_info.height = h;
    SDL_GPUTexture *texture = SDL_CreateGPUTexture(device, &tex_info);
    if (!texture) {SDL_Log("Failed to create depth texture %s", SDL_GetError()); return 0;}
    return texture;
}

static SDL_GPUDepthStencilTargetInfo Create_Depth_Target_Info(SDL_GPUTexture *tex) {
    SDL_GPUDepthStencilTargetInfo depth_target = {0};
    depth_target.texture = tex;
    depth_target.load_op = SDL_GPU_LOADOP_CLEAR;
    depth_target.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth_target.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth_target.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth_target.clear_depth = 1.0f;
    return depth_target;
}

static int Init(Context *c) {
    (void)c;

    Cube3DContext *data = (Cube3DContext *)SDL_calloc(1, sizeof(Cube3DContext));

    SDL_GPUShader *vert = LoadShader(c->Device, "Cube3D.vert", 0, 1, 0, 0);
    if (!vert) {SDL_Log("Failed to load vert shader %s", SDL_GetError()); return 1;}

    SDL_GPUShader *frag = LoadShader(c->Device, "ColorPassthrough.frag", 0, 0, 0, 0);
    if (!frag) {SDL_Log("Failed to load frag shader %s", SDL_GetError()); return 1;}

    // VERT & INDEX BUFFERS
    const float CUBE_HALF = 0.5;

    #define COLOR_PEACH      0.8549f, 0.5882f, 0.5176f // #DA9684
    #define COLOR_PERIWINKLE 0.4235f, 0.4627f, 0.7333f // #6C76BB
    #define COLOR_FOREST     0.0588f, 0.3020f, 0.0627f // #0F4D10
    #define COLOR_RUST       0.7412f, 0.2431f, 0.0980f // #BD3E19
    #define COLOR_MAGENTA    0.8510f, 0.2196f, 0.5176f // #D93884
    #define COLOR_TEAL       0.1412f, 0.5451f, 0.4745f // #248B79

    Cube3DVert verticies[4*6] = {
        // front face
        {-CUBE_HALF,  CUBE_HALF,  CUBE_HALF, COLOR_PEACH}, // 0
        { CUBE_HALF,  CUBE_HALF,  CUBE_HALF, COLOR_PEACH},
        { CUBE_HALF, -CUBE_HALF,  CUBE_HALF, COLOR_PEACH},
        {-CUBE_HALF, -CUBE_HALF,  CUBE_HALF, COLOR_PEACH},

        // back 
        {-CUBE_HALF,  CUBE_HALF, -CUBE_HALF, COLOR_PERIWINKLE}, // 4
        { CUBE_HALF,  CUBE_HALF, -CUBE_HALF, COLOR_PERIWINKLE},
        { CUBE_HALF, -CUBE_HALF, -CUBE_HALF, COLOR_PERIWINKLE},
        {-CUBE_HALF, -CUBE_HALF, -CUBE_HALF, COLOR_PERIWINKLE},

        // top
        {-CUBE_HALF,  CUBE_HALF,  CUBE_HALF, COLOR_FOREST}, // 8
        {-CUBE_HALF,  CUBE_HALF, -CUBE_HALF, COLOR_FOREST},
        { CUBE_HALF,  CUBE_HALF, -CUBE_HALF, COLOR_FOREST},
        { CUBE_HALF,  CUBE_HALF,  CUBE_HALF, COLOR_FOREST},

        // bottom
        {-CUBE_HALF, -CUBE_HALF,  CUBE_HALF, COLOR_RUST}, // 12
        {-CUBE_HALF, -CUBE_HALF, -CUBE_HALF, COLOR_RUST},
        { CUBE_HALF, -CUBE_HALF, -CUBE_HALF, COLOR_RUST},
        { CUBE_HALF, -CUBE_HALF,  CUBE_HALF, COLOR_RUST},

        // left
        {-CUBE_HALF,  CUBE_HALF,  CUBE_HALF, COLOR_MAGENTA}, // 16
        {-CUBE_HALF, -CUBE_HALF,  CUBE_HALF, COLOR_MAGENTA},
        {-CUBE_HALF, -CUBE_HALF, -CUBE_HALF, COLOR_MAGENTA},
        {-CUBE_HALF,  CUBE_HALF, -CUBE_HALF, COLOR_MAGENTA},

        // right
        {CUBE_HALF,  CUBE_HALF,  CUBE_HALF, COLOR_TEAL}, // 20
        {CUBE_HALF, -CUBE_HALF,  CUBE_HALF, COLOR_TEAL},
        {CUBE_HALF, -CUBE_HALF, -CUBE_HALF, COLOR_TEAL},
        {CUBE_HALF,  CUBE_HALF, -CUBE_HALF, COLOR_TEAL},
    };

    const SDL_GPUFrontFace FRONT_FACE = SDL_GPU_FRONTFACE_CLOCKWISE; // lord have mercy
    // 6 faces, each 2 triangles, each 3 corners
    Uint32 indicies[6 * 2 * 3] = {
        0,  3,  2,  2,  1,  0, // front
        4,  5,  6,  6,  7,  4, // back
        8, 11, 10, 10,  9,  8, // top
        12, 13, 14, 14, 15, 12, // bottom
        16, 19, 18, 18, 17, 16, // left
        20, 21, 22, 22, 23, 20, // right
    };

    // vert + idx buffers
    SDL_GPUBufferCreateInfo vert_buff_info = {
        .usage = SDL_GPU_BUFFERUSAGE_VERTEX,
        .size = sizeof(verticies)
    };
    SDL_GPUBuffer *vert_buffer = SDL_CreateGPUBuffer(c->Device, &vert_buff_info);
    if (!vert_buffer) {SDL_Log("Failed to create vert buffer %s", SDL_GetError()); return 1;}
    
    SDL_GPUBufferCreateInfo idx_buff_info = {
        .usage = SDL_GPU_BUFFERUSAGE_INDEX,
        .size = sizeof(indicies)
    };
    SDL_GPUBuffer *idx_buffer = SDL_CreateGPUBuffer(c->Device, &idx_buff_info);
    if (!idx_buffer) {SDL_Log("Failed to create idx buffer %s", SDL_GetError()); return 1;}

    // transfer buffer
    SDL_GPUTransferBufferCreateInfo tfbi = {
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = sizeof(verticies) + sizeof(indicies)
    };
    SDL_GPUTransferBuffer *transfer_buff = SDL_CreateGPUTransferBuffer(c->Device, &tfbi);
    if (!transfer_buff) {SDL_Log("Failed to create transfer buffer %s", SDL_GetError()); return 1;}

    char *transfer_map = SDL_MapGPUTransferBuffer(c->Device, transfer_buff, false);
        SDL_memcpy(transfer_map, verticies, sizeof(verticies));
        SDL_memcpy(transfer_map + sizeof(verticies), indicies, sizeof(indicies));
    SDL_UnmapGPUTransferBuffer(c->Device, transfer_buff);
    
    // upload
    SDL_GPUCommandBuffer* upload_cmd = SDL_AcquireGPUCommandBuffer(c->Device);
	SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(upload_cmd);
    
    SDL_UploadToGPUBuffer(copy_pass, 
        &(SDL_GPUTransferBufferLocation) {.offset= 0, .transfer_buffer = transfer_buff}, // from
        &(SDL_GPUBufferRegion) {.offset = 0, .buffer = vert_buffer, .size = sizeof(verticies)},   // to
        false
    );
    SDL_UploadToGPUBuffer(copy_pass, 
        &(SDL_GPUTransferBufferLocation) {.offset = sizeof(verticies), .transfer_buffer = transfer_buff}, // from
        &(SDL_GPUBufferRegion) {.offset = 0, .buffer = idx_buffer, .size = sizeof(indicies)},                     // to
        false
    );

    SDL_EndGPUCopyPass(copy_pass);
    SDL_SubmitGPUCommandBuffer(upload_cmd);

    SDL_ReleaseGPUTransferBuffer(c->Device, transfer_buff);

    

    // PIPELINE
    SDL_GPUGraphicsPipelineCreateInfo pi = {0};

    pi.vertex_shader = vert;
    pi.fragment_shader = frag;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_LINELIST;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;


    // vert input 
    SDL_GPUVertexInputState vert_inp = {0};
    // vert input buffer desc
    SDL_GPUVertexBufferDescription vert_inp_buff_desc = {0};
    vert_inp_buff_desc.slot = 0;
    vert_inp_buff_desc.pitch = sizeof(Cube3DVert);
    vert_inp_buff_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vert_inp_buff_desc.instance_step_rate = 0;

    vert_inp.vertex_buffer_descriptions = (SDL_GPUVertexBufferDescription[]) {vert_inp_buff_desc};
    vert_inp.num_vertex_buffers = 1;

    // vert input attributes
    SDL_GPUVertexAttribute vert_attributes[2] = {
        // pos
        {.location = 0, .offset = offsetof(Cube3DVert, x), .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .buffer_slot = 0},
        // color
        {.location = 1, .offset = offsetof(Cube3DVert, r), .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .buffer_slot = 0},
    };
    vert_inp.vertex_attributes = vert_attributes;
    vert_inp.num_vertex_attributes = 2;
    pi.vertex_input_state = vert_inp;

    // rasterizer
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;

    // target
    SDL_GPUGraphicsPipelineTargetInfo target_info = {0};
    SDL_GPUColorTargetDescription target_desc[1] = {
        {.format = SDL_GetGPUSwapchainTextureFormat(c->Device, c->Window)}
    };
    target_info.color_target_descriptions = target_desc;
    target_info.num_color_targets = 1;

    // depth shizzle, requirest texture
    target_info.has_depth_stencil_target = true;
    target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
    pi.depth_stencil_state.enable_depth_test = true;
    pi.depth_stencil_state.enable_depth_write = true;
    pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    pi.rasterizer_state.cull_mode  = SDL_GPU_CULLMODE_BACK;
    pi.rasterizer_state.front_face = FRONT_FACE; // important!
    // pi.rasterizer_state.enable_depth_clip = true;
    
    pi.target_info = target_info;

    SDL_GPUGraphicsPipeline *pipe = SDL_CreateGPUGraphicsPipeline(c->Device, &pi);

    SDL_ReleaseGPUShader(c->Device, frag);
    SDL_ReleaseGPUShader(c->Device, vert);

    if (!pipe) {SDL_Log("Failed create pipeline %s", SDL_GetError()); return 1;}

    // depth texture
    int w, h;
    if (!SDL_GetWindowSizeInPixels(c->Window, &w, &h)) {
        SDL_Log("Failed to get window size %s", SDL_GetError()); return 1;
    }
    SDL_Log("create depth texture");
    SDL_GPUTexture *texture = Create_Depth_Texture(c->Device, w, h);
    if (!texture) {SDL_Log("Failed to create depth texture %s", SDL_GetError()); return 1;}


    // wire

    data->DepthTexture = texture;
    data->ScreenW = w;
    data->ScreenH = h;
    data->Pipeline = pipe;
    data->VertexBuffer = vert_buffer;
    data->IndexBuffer = idx_buffer;

    data->Angle = 3.14f / 4.0f;
    data->CubeScale = 0.5;

    c->ExampleData = data;

    return 0;
}

static int Update(Context *c) {
    (void)c;
    return 0;
}

static void OnAppEvent(Context *c, SDL_Event *event) {
    (void)c;
    (void)event;
    Cube3DContext *ctx = (Cube3DContext *)c->ExampleData;
    if (event->type == SDL_EVENT_MOUSE_MOTION) {
        if (ctx->ScreenW > 0) {
            float y_norm = event->motion.y / (float)ctx->ScreenH;
            ctx->CubeScale = MAX(0.05f, MIN(1.0f, y_norm));
        }
    }
}

typedef struct Mat4 {
    float m00, m01, m02, m03;
    float m10, m11, m12, m13;
    float m20, m21, m22, m23;
    float m30, m31, m32, m33;
} Mat4;

static Mat4 MatIdentity() {
    return (Mat4) {
        1.0, 0.0, 0.0, 0.0,
        0.0, 1.0, 0.0, 0.0,
        0.0, 0.0, 1.0, 0.0,
        0.0, 0.0, 0.0, 1.0,
    };
}

static Mat4 MatMul(Mat4 a, Mat4 b) {
    // row of a by column of b
    Mat4 res = {0};
    // row 0
    res.m00 = a.m00*b.m00 + a.m01*b.m10 + a.m02*b.m20 + a.m03*b.m30;
    res.m01 = a.m00*b.m01 + a.m01*b.m11 + a.m02*b.m21 + a.m03*b.m31;
    res.m02 = a.m00*b.m02 + a.m01*b.m12 + a.m02*b.m22 + a.m03*b.m32;
    res.m03 = a.m00*b.m03 + a.m01*b.m13 + a.m02*b.m23 + a.m03*b.m33;
    // row 1
    res.m10 = a.m10*b.m00 + a.m11*b.m10 + a.m12*b.m20 + a.m13*b.m30;
    res.m11 = a.m10*b.m01 + a.m11*b.m11 + a.m12*b.m21 + a.m13*b.m31;
    res.m12 = a.m10*b.m02 + a.m11*b.m12 + a.m12*b.m22 + a.m13*b.m32;
    res.m13 = a.m10*b.m03 + a.m11*b.m13 + a.m12*b.m23 + a.m13*b.m33;
    // row 2
    res.m20 = a.m20*b.m00 + a.m21*b.m10 + a.m22*b.m20 + a.m23*b.m30;
    res.m21 = a.m20*b.m01 + a.m21*b.m11 + a.m22*b.m21 + a.m23*b.m31;
    res.m22 = a.m20*b.m02 + a.m21*b.m12 + a.m22*b.m22 + a.m23*b.m32;
    res.m23 = a.m20*b.m03 + a.m21*b.m13 + a.m22*b.m23 + a.m23*b.m33;
    // row 3
    res.m30 = a.m30*b.m00 + a.m31*b.m10 + a.m32*b.m20 + a.m33*b.m30;
    res.m31 = a.m30*b.m01 + a.m31*b.m11 + a.m32*b.m21 + a.m33*b.m31;
    res.m32 = a.m30*b.m02 + a.m31*b.m12 + a.m32*b.m22 + a.m33*b.m32;
    res.m33 = a.m30*b.m03 + a.m31*b.m13 + a.m32*b.m23 + a.m33*b.m33;
    return res;
}



static int Draw(Context *c) {
    (void)c;

    Cube3DContext *ctx = (Cube3DContext *)c->ExampleData;

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(c->Device);

    SDL_GPUTexture *swap_tex;
    Uint32 width;
    Uint32 height;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, c->Window, &swap_tex, &width, &height)){
        return -1;
    }

    if (ctx->ScreenW != width || ctx->ScreenH != height) {
        SDL_ReleaseGPUTexture(c->Device, ctx->DepthTexture);
        ctx->DepthTexture = Create_Depth_Texture(c->Device, width, height);
        if (!ctx->DepthTexture) return -1;
    }

    ctx->ScreenW = width;
    ctx->ScreenH = height;

    if (swap_tex) {
        SDL_GPUColorTargetInfo ct = {
            .clear_color = (SDL_FColor) {0.00, 0.0, 0.00, 1.0},
            .texture = swap_tex,
            .load_op = SDL_GPU_LOADOP_CLEAR,
            .store_op = SDL_GPU_STOREOP_STORE
        };
        SDL_GPUDepthStencilTargetInfo depth_target = Create_Depth_Target_Info(ctx->DepthTexture);
        SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &ct, 1, &depth_target);

        float t = (float)SDL_GetTicks()  / 1000.0;

        float sin_t = SDL_sinf(t);
        float cos_t = SDL_cosf(t);

        //float rad = 3.14 / 1.0;
        //rad = cos_t * rad;

        float Rad = ctx->Angle;
        cos_t = SDL_cosf(Rad);
        sin_t = SDL_sinf(Rad);

        static const float TAU = 6.283185f;
        ctx->Angle += 0.0033;
        if (ctx->Angle >= TAU) {
            ctx->Angle -= TAU;
        }

        float scale = ctx->CubeScale;
        Mat4 matScale = MatIdentity();
        matScale.m00 = scale;
        matScale.m11 = scale;
        matScale.m22 = scale;

        // x axis rotation, x is fixed
        Mat4 rotX = MatIdentity();
        rotX.m11 = cos_t;  rotX.m12 = -sin_t;
        rotX.m21 = sin_t;  rotX.m22 = cos_t;

        // y axis rotation, y is fixed
        Mat4 rotY = MatIdentity();
        rotY.m00 = cos_t;  rotY.m02 = sin_t;
        rotY.m20 = -sin_t; rotY.m22 = cos_t;

        Mat4 mvp = MatMul(rotY, MatMul(rotX, matScale));

        SDL_BindGPUGraphicsPipeline(pass, ctx->Pipeline);
        SDL_PushGPUVertexUniformData(cmd, 0, &mvp, sizeof(mvp));

        SDL_BindGPUVertexBuffers(pass, 0, &(SDL_GPUBufferBinding) {.buffer = ctx->VertexBuffer, .offset = 0}, 1);
        SDL_BindGPUIndexBuffer(pass, &(SDL_GPUBufferBinding) {.buffer = ctx->IndexBuffer, .offset = 0}, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_DrawGPUIndexedPrimitives(pass, 36, 1, 0, 0, 0);

        SDL_EndGPURenderPass(pass);

    }

    SDL_SubmitGPUCommandBuffer(cmd);
    return 0;
}

static void Quit (Context *c) {
    Cube3DContext* data = (Cube3DContext*)c->ExampleData;

    SDL_ReleaseGPUGraphicsPipeline(c->Device, data->Pipeline);
    data->Pipeline = NULL;

    SDL_ReleaseGPUBuffer(c->Device, data->VertexBuffer);
    data->VertexBuffer = NULL;

    SDL_ReleaseGPUBuffer(c->Device, data->IndexBuffer);
    data->IndexBuffer = NULL;

    SDL_ReleaseGPUTexture(c->Device, data->DepthTexture);
    data->DepthTexture = NULL;


    SDL_free(data);
    c->ExampleData = NULL;
}



Example Cube3D_Depth_Example = {
    "Cube3D_Depth", Init, Update, Draw, Quit, OnAppEvent
};