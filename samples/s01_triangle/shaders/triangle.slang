static const float2 kPositions[3] = {
    float2(0.0, -0.5),
    float2(0.5, 0.5),
    float2(-0.5, 0.5),
};

static const float3 kColors[3] = {
    float3(1.0, 0.0, 0.0),
    float3(0.0, 1.0, 0.0),
    float3(0.0, 0.0, 1.0),
};

struct Varyings
{
    float4 position : SV_Position;
    float3 color : TEXCOORD0;
};

[shader("vertex")]
Varyings VSMain(uint vertexID: SV_VulkanVertexID)
{
    Varyings OUT;
    OUT.position = float4(kPositions[vertexID], 0.0, 1.0);
    OUT.color    = kColors[vertexID];
    return OUT;
}

[shader("fragment")]
float4 PSMain(Varyings IN)
    : SV_Target
{
    return float4(IN.color, 1.0);
}
