struct MatrixColumns
{
    float4 columns[4];
};

[[vk::binding(0, 0)]] ConstantBuffer<MatrixColumns> camera;
[[vk::push_constant]] ConstantBuffer<MatrixColumns> object;

float4 applyColumns(float4 a, float4 b, float4 c, float4 d, float4 p)
{
    return a * p.x + b * p.y + c * p.z + d * p.w;
}

struct Attributes
{
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(1)]] float2 uv : TEXCOORD1;
};

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv : TEXCOORD0;
};

// vk::binding(binding, set)
[[vk::binding(1, 0)]] Sampler2D<float4> cubeTexture;

[shader("vertex")]
Varyings VSMain(Attributes input)
{
    Varyings output;
    float4 world = applyColumns(object.columns[0], object.columns[1], object.columns[2], object.columns[3], float4(input.position, 1.0));
    output.position = applyColumns(camera.columns[0], camera.columns[1], camera.columns[2], camera.columns[3], world);
    output.uv = input.uv;
    return output;
}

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
    float4 color = cubeTexture.Sample(input.uv);
#if defined(SPARK_ENCODE_SRGB)
    color.rgb = LinearToSrgb(color.rgb);
#endif
    return color;
}
