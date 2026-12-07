struct VertexInput
{
    float2 position : TEXCOORD0;
    float3 color    : TEXCOORD1;
};

struct VertexOutput
{
    float4 position : SV_Position;
    float3 color    : TEXCOORD0;
};

[shader("vertex")]
VertexOutput VSMain(VertexInput input)
{
    VertexOutput output;
    output.position = float4(input.position, 0.0, 1.0);
    output.color    = input.color;
    return output;
}

struct FragmentInput
{
    float3 color : TEXCOORD0;
};

[shader("fragment")]
float4 PSMain(FragmentInput input) : SV_Target
{
    return float4(input.color, 1.0);
}
