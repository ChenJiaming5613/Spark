struct Attributes
{
    [[vk::location(0)]] float2 position : TEXCOORD0;
    [[vk::location(1)]] float2 uv : TEXCOORD1;
};

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv : TEXCOORD0;
};

// vk::binding(binding, set)
[[vk::binding(0, 0)]] Sampler2D<float4> quadTexture;

[shader("vertex")]
Varyings VSMain(Attributes input)
{
    Varyings output;
    output.position = float4(input.position, 0.0, 1.0);
    output.uv = input.uv;
    return output;
}

[shader("fragment")]
float4 PSMain(Varyings input) : SV_Target0
{
    return quadTexture.Sample(input.uv);
}
