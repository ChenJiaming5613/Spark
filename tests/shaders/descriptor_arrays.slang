struct ObjectData
{
    float4 color;
};

[[vk::binding(2, 0)]] ConstantBuffer<ObjectData> objects[3];
[[vk::binding(3, 0)]] Sampler2D<float4> textures[3];

[shader("vertex")]
float4 VSMain(uint vertexID : SV_VulkanVertexID) : SV_Position
{
    const float2 positions[3] = {float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0)};
    return float4(positions[vertexID], 0.0, 1.0);
}

[shader("fragment")]
float4 PSMain(float4 position : SV_Position) : SV_Target
{
    const float2 uv = float2(0.5, 0.5);
    if (position.x < 32.0)
        return float4(objects[0].color.r, textures[0].SampleLevel(uv, 0.0).g, 0.0, 1.0);
    if (position.x < 64.0)
        return float4(objects[1].color.r, textures[1].SampleLevel(uv, 0.0).g, 0.0, 1.0);
    return float4(objects[2].color.r, textures[2].SampleLevel(uv, 0.0).g, 0.0, 1.0);
}
