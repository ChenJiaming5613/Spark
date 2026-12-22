// Matches upstream imgui_impl_vulkan.cpp glsl_shader.frag interface, decoding
// sRGB vertex colors to linear before writing into *_SRGB attachments.
[[vk::binding(0, 0)]] Texture2D<float4> _Texture;
[[vk::binding(0, 1)]] SamplerState _Sampler;

struct FragmentInput
{
    [[vk::location(0)]] float4 color : COLOR0;
    [[vk::location(1)]] float2 uv : TEXCOORD0;
};

float3 SrgbToLinear(float3 c)
{
    float3 lo = c / 12.92;
    float3 hi = pow((c + 0.055) / 1.055, 2.4);
    return select(c > 0.04045, hi, lo);
}

[shader("fragment")]
float4 main(FragmentInput input) : SV_Target0
{
    float4 tex = _Texture.Sample(_Sampler, input.uv);
    return float4(SrgbToLinear(input.color.rgb) * tex.rgb, input.color.a * tex.a);
}
