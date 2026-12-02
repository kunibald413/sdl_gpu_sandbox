struct RenderInstance {
    float2 pos;
    float2 half_size;
    float  rotation;
    uint   mode;
    uint   uv_packed;
    uint   color;
};

StructuredBuffer<RenderInstance> Instances : register(t0, space0);

cbuffer ViewUniforms : register(b0, space1) {
    float2 screen_size;
};

struct VSOutput {
    float4 pos   : SV_Position;
    float2 local : TEXCOORD0; // [-1, 1] across quad
    float2 uv    : TEXCOORD1; // atlas uvs
    float4 col   : COLOR0;
    nointerpolation uint mode : TEXCOORD2;
};

static const float2 QUAD_CORNERS[6] = {
    float2(-1, -1), float2( 1, -1), float2(-1,  1),
    float2(-1,  1), float2( 1, -1), float2( 1,  1)
};

VSOutput main(uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID) {
    RenderInstance inst = Instances[instance_id];
    float2 local = QUAD_CORNERS[vertex_id];

    // rotate around center
    float s = sin(inst.rotation);
    float c = cos(inst.rotation);
    float2 scaled = local * inst.half_size;
    float2 rotated = float2(scaled.x * c - scaled.y * s, scaled.x * s + scaled.y * c);

    // screen pixels to ndc
    float2 ndc = ((inst.pos + rotated) / screen_size) * 2.0f - 1.0f;
    ndc.y = -ndc.y;

    // unpakc atlas uv bounds [0..1]
    float4 uv_rect = float4(
        (inst.uv_packed & 0xFF) / 255.0f,
        ((inst.uv_packed >> 8) & 0xFF) / 255.0f,
        ((inst.uv_packed >> 16) & 0xFF) / 255.0f,
        ((inst.uv_packed >> 24) & 0xFF) / 255.0f
    );
    float2 t = local * 0.5f + 0.5f;
    float2 uv = lerp(uv_rect.xy, uv_rect.zw, t);

    // unlock rgba8 color
    float4 col = float4(
        (inst.color & 0xFF) / 255.0f,
        ((inst.color >> 8) & 0xFF) / 255.0f,
        ((inst.color >> 16) & 0xFF) / 255.0f,
        ((inst.color >> 24) & 0xFF) / 255.0f
    );

    VSOutput output;
    output.pos   = float4(ndc, 0.0f, 1.0f);
    output.local = local;
    output.uv    = uv;
    output.col   = col;
    output.mode  = inst.mode;
    return output;
}
