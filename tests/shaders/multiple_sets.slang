struct Params { float4 value; };
struct Item   { float4 value; };

[[vk::binding(0, 0)]] ConstantBuffer<Params> frameData;
[[vk::binding(0, 1)]] ConstantBuffer<Params> materialData;
[[vk::binding(0, 2)]] StructuredBuffer<Item> objectData;

[shader("vertex")]
float4 VSMain(uint vertexID : SV_VulkanVertexID) : SV_Position
{
    const float2 positions[3] = {float2(-1, -1), float2(3, -1), float2(-1, 3)};
    return float4(positions[vertexID], 0, 1);
}

[shader("fragment")]
float4 PSMain() : SV_Target0
{
    return float4(frameData.value.r, materialData.value.g, objectData[0].value.b, 1.0);
}
