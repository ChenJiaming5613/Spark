struct MatrixColumns
{
    float4 columns[4];
};

[[vk::binding(0, 0)]] ConstantBuffer<MatrixColumns> camera;
float4 applyColumns(MatrixColumns matrix, float4 point)
{
    return matrix.columns[0] * point.x + matrix.columns[1] * point.y
         + matrix.columns[2] * point.z + matrix.columns[3] * point.w;
}

struct Attributes
{
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(1)]] float4 color : COLOR0;
    [[vk::location(2)]] float2 uv : TEXCOORD1;
};

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float4 color : COLOR0;
    [[vk::location(1)]] float2 uv : TEXCOORD1;
};

#if defined(SPARK_VERTEX)
[[vk::push_constant]] ConstantBuffer<MatrixColumns> model;

[shader("vertex")]
Varyings VSMain(Attributes input)
{
    Varyings output;
    output.position = applyColumns(camera, applyColumns(model, float4(input.position, 1.0)));
    output.color = input.color;
    output.uv = input.uv;
    return output;
}
#else
struct Material
{
    [[vk::offset(64)]] float4 baseColorFactor;
};
[[vk::push_constant]] ConstantBuffer<Material> material;
[[vk::binding(0, 1)]] Sampler2D<float4> baseColorTexture;

#if defined(SPARK_ENCODE_SRGB)
float3 LinearToSrgb(float3 linearColor)
{
    linearColor = saturate(linearColor);
    float3 low  = linearColor * 12.92;
    float3 high = 1.055 * pow(linearColor, float3(1.0 / 2.4)) - 0.055;
    return lerp(low, high, step(float3(0.0031308), linearColor));
}
#endif

[shader("fragment")]
float4 PSMain(Varyings input) : SV_Target0
{
    float4 color = baseColorTexture.Sample(input.uv) * material.baseColorFactor * input.color;
#if defined(SPARK_ENCODE_SRGB)
    color.rgb = LinearToSrgb(color.rgb);
#endif
    return float4(color.rgb, 1.0);
}
#endif
