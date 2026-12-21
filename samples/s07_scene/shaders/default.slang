struct MatrixColumns
{
    float4 columns[4];
};

[[vk::binding(0, 0)]] ConstantBuffer<MatrixColumns> camera;
[[vk::push_constant]] ConstantBuffer<MatrixColumns> object;

float4 applyColumns(MatrixColumns matrix, float4 point)
{
    return matrix.columns[0] * point.x + matrix.columns[1] * point.y
         + matrix.columns[2] * point.z + matrix.columns[3] * point.w;
}

struct Attributes
{
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(1)]] float4 color : COLOR0;
};

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float4 color : COLOR0;
};

[shader("vertex")]
Varyings VSMain(Attributes input)
{
    Varyings output;
    output.position = applyColumns(camera, applyColumns(object, float4(input.position, 1.0)));
    output.color = input.color;
    return output;
}

[shader("fragment")]
float4 PSMain(Varyings input) : SV_Target0
{
    return input.color;
}
