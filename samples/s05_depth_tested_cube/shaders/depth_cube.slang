struct CubeTransform
{
    float4 columns[4];
};
[[vk::push_constant]] ConstantBuffer<CubeTransform> transform;

struct VertexInput
{
    [[vk::location(0)]] float3 position : POSITION;
    [[vk::location(1)]] float3 color : COLOR0;
};

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float3 color : COLOR0;
};

[shader("vertex")]
Varyings VSMain(VertexInput v)
{
    Varyings output;
    output.position = transform.columns[0] * v.position.x
                    + transform.columns[1] * v.position.y
                    + transform.columns[2] * v.position.z
                    + transform.columns[3];
    output.color = v.color;
    return output;
}

[shader("fragment")]
float4 PSMain(Varyings input) : SV_Target0
{
    return float4(input.color, 1.0);
}
