#include "../../engine/render/shaders/lighting/brdf.slang"
#include "../../engine/render/shaders/postprocess/tonemapping.slang"

[shader("vertex")]
float4 VSMain([[vk::location(0)]] float2 position : POSITION) : SV_Position
{
    return float4(position, 0.0, 1.0);
}

// Encode one scalar into 24 RGB bits for precise readback through an RGBA8 target.
[shader("fragment")]
float4 PSMain(float4 pixel : SV_Position) : SV_Target0
{
    uint x = uint(pixel.x) / 4u;
    float value = 0.0;
    if (x < 9u)
    {
        float metallic = float(x / 3u) * 0.5;
        float3 N = float3(0.0, 0.0, 1.0);
        value = EvaluateBRDF(N, N, N, float3(0.8, 0.4, 0.2), metallic, 1.0)[x % 3u];
    }
    else if (x == 9u)
        value = V_SmithGGXCorrelated(0.5, 0.5, 0.25);
    else if (x < 13u)
        value = KhronosPBRNeutral(float3(3.0, 0.4, 0.1))[x - 10u];
    else if (x < 16u)
        value = KhronosPBRNeutral(float3(0.1, 0.05, 0.03))[x - 13u];
    uint bits = uint(round(saturate(value) * 16777215.0));
    return float4(float3(bits >> 16u, (bits >> 8u) & 255u, bits & 255u) / 255.0, 1.0);
}
