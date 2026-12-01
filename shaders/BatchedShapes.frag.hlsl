struct PSInput
{
    float4 Pos   : SV_Position;
    float2 UV    : TEXCOORD0;
    float4 Color : TEXCOORD1;
};

float4 main(PSInput input) : SV_Target
{
    // bruh..
    // keep UV alive so DXIL matches VS output signature
    if (dot(input.UV, input.UV) > 99.0f) discard; // 99.0f = rect, 1.0f = circle
    return input.Color;
}