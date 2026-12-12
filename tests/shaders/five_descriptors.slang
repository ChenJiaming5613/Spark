struct Params { float4 value; };
struct Item   { float4 value; };

[[vk::binding(0, 0)]] ConstantBuffer<Params> params[2];
[[vk::binding(1, 0)]] StructuredBuffer<Item> tables[2];
[[vk::binding(2, 0)]] Sampler2D<float4> maps[2];
[[vk::binding(3, 0)]] Texture2D<float4> images[2];
[[vk::binding(4, 0)]] SamplerState states[2];

[shader("vertex")]
float4 VSMain(uint vertexID : SV_VulkanVertexID) : SV_Position
{
    const float2 positions[3] = {float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0)};
    return float4(positions[vertexID], 0.0, 1.0);
}

[shader("fragment")]
float4 PSMain(float4 position : SV_Position) : SV_Target0
{
    const float2 uv = float2(0.5, 0.5);
    if (position.x < 48.0)
        return float4(params[0].value.r, tables[0][0].value.g,
                      maps[0].SampleLevel(uv, 0.0).b,
                      images[0].SampleLevel(states[1], uv, 0.0).r);
    return float4(params[1].value.r, tables[1][0].value.g,
                  maps[1].SampleLevel(uv, 0.0).b,
                  images[1].SampleLevel(states[0], uv, 0.0).r);
}
