[[vk::binding(0, 0)]] Sampler2D<float4> sceneTexture;

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv : TEXCOORD0;
};

[shader("vertex")]
Varyings VSMain(uint id : SV_VulkanVertexID)
{
    static const float2 uv[6] = {
        float2(0, 0), float2(1, 0), float2(1, 1),
        float2(0, 0), float2(1, 1), float2(0, 1)
    };
    Varyings output;
    output.uv = uv[id];
    output.position = float4(output.uv * 1.5 - 0.75, 0, 1);
    return output;
}

[shader("fragment")]
float4 PSMain(Varyings input) : SV_Target0
{
    return sceneTexture.Sample(input.uv);
}
