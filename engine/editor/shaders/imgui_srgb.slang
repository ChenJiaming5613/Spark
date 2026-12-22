// Matches upstream imgui_impl_vulkan.cpp pipeline layout with paired VS/FS
// SPIR-V interfaces, decoding sRGB vertex colors to linear for *_SRGB targets.
#ifdef SPARK_VERTEX
struct VertexInput
{
    [[vk::location(0)]] float2 pos : POSITION;
    [[vk::location(1)]] float2 uv : TEXCOORD0;
    [[vk::location(2)]] float4 color : COLOR0;
};

struct VertexOutput
{
    float4 position : SV_Position;
    [[vk::location(0)]] float4 color : COLOR0;
    [[vk::location(1)]] float2 uv : TEXCOORD0;
};

struct PushConstants
{
    float2 scale;
    float2 translate;
};

[[vk::push_constant]] PushConstants pc;

[shader("vertex")]
VertexOutput main(VertexInput input)
{
    VertexOutput output;
    output.position = float4(input.pos * pc.scale + pc.translate, 0.0, 1.0);
    output.color    = input.color;
    output.uv       = input.uv;
    return output;
}
#else
[[vk::binding(0, 0)]] Texture2D<float4> _Texture;
[[vk::binding(0, 1)]] SamplerState _Sampler;

struct FragmentInput
{
    [[vk::location(0)]] float4 color : COLOR0;
    [[vk::location(1)]] float2 uv : TEXCOORD0;
};

float3 SrgbToLinear(float3 c)
{
    float3 clamped = max(c, 0.0);
    float3 lo      = clamped / 12.92;
    float3 hi      = pow((clamped + 0.055) / 1.055, 2.4);
    return select(clamped > 0.04045, hi, lo);
}

[shader("fragment")]
float4 main(FragmentInput input) : SV_Target0
{
    float4 tex = _Texture.Sample(_Sampler, input.uv);
    return float4(SrgbToLinear(input.color.rgb) * tex.rgb, input.color.a * tex.a);
}
#endif
