struct ShapeData
{
    float2 Pos;
    float HalfExtent;
    uint Color;
};

StructuredBuffer<ShapeData> Instances : register(t0, space0);

cbuffer UniformBuffer : register(b0, space1) 
{
    float2 ScreenSize;
};

// [-1, 1] local quad (-y is top)
static const float2 QUAD_ARR[6] = {
    float2(-1.0f, -1.0f), // top left
    float2( 1.0f, -1.0f), // top right
    float2(-1.0f,  1.0f), // bottom left
    float2(-1.0f,  1.0f), // bottom left
    float2( 1.0f,  1.0f), // bottom right
    float2( 1.0f, -1.0f)  // top right
};


struct VertOutput
{
    float4 Pos    : SV_Position;
    float2 UV     : TEXCOORD0;
    float4 Color  : TEXCOORD1;
};

VertOutput main(uint vert_id : SV_VertexID, uint inst_id : SV_InstanceID)
{
    ShapeData inst = Instances[inst_id];

    float2 local_offset = QUAD_ARR[vert_id];

    // screen to ndc
    float2 screen_pos = inst.Pos + local_offset * inst.HalfExtent;
    float2 ndc = (screen_pos / ScreenSize) * 2.0f - 1.0f; // [-1 .. 1]
    ndc.y = -ndc.y; // screen y down is ndc y up

    // unpack color
    float4 color = float4(
        (inst.Color         & 0xFF) / 255.0f,
        ((inst.Color >> 8)  & 0xFF) / 255.0f,
        ((inst.Color >> 16) & 0xFF) / 255.0f,
        ((inst.Color >> 24) & 0xFF) / 255.0f
    );

    VertOutput output;
    output.Pos = float4(ndc, 0.0f, 1.0f);
    output.UV = local_offset;
    output.Color = color;
    return output;
}