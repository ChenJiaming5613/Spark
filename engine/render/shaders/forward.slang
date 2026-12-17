#include "common/transform.slang"

struct ViewUniform
{
    MatrixColumns viewProjection;
    float4 cameraPosition;
    uint directionalLightCount;
    float exposure;
    uint2 padding;
};

[[vk::binding(0, 0)]] ConstantBuffer<ViewUniform> view;

struct Attributes
{
    [[vk::location(0)]] float3 position : POSITION;
    [[vk::location(1)]] float3 normal : NORMAL;
    [[vk::location(2)]] float4 tangent : TANGENT;
    [[vk::location(3)]] float2 uv : TEXCOORD0;
    [[vk::location(4)]] float4 color : COLOR0;
};

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition : TEXCOORD0;
    [[vk::location(1)]] float3 normal : NORMAL;
    [[vk::location(2)]] float4 tangent : TANGENT;
    [[vk::location(3)]] float2 uv : TEXCOORD1;
    [[vk::location(4)]] float4 color : COLOR0;
};

#if defined(SPARK_VERTEX)
[shader("vertex")]
Varyings VSMain(Attributes input)
{
    Varyings output;
    float4 world = applyColumns(object, float4(input.position, 1.0));
    output.position = applyColumns(view.viewProjection, world);
    output.worldPosition = world.xyz;
    output.normal = worldNormal(input.normal);
    float3 a = object.columns[0].xyz;
    float3 b = object.columns[1].xyz;
    float3 c = object.columns[2].xyz;
    float orientation = dot(a, cross(b, c)) < 0.0 ? -1.0 : 1.0;
    output.tangent = float4(applyColumns(object, float4(input.tangent.xyz, 0.0)).xyz,
                            input.tangent.w * orientation);
    output.uv = input.uv;
    output.color = input.color;
    return output;
}
#else
#include "material/surface.slang"
#include "lighting/brdf.slang"
#include "lighting/lighting.slang"
#include "postprocess/tonemapping.slang"

[shader("fragment")]
float4 PSMain(Varyings input) : SV_Target0
{
    SurfaceInput surfaceInput = {input.worldPosition, input.normal, input.tangent, input.uv, input.color};
    SurfaceData surface = EvaluateMaterial(surfaceInput);
    float3 hdr = EvaluateLighting(surface, input.worldPosition);
    // Khronos PBR Neutral, applied to exposed linear HDR.
    // https://github.com/KhronosGroup/ToneMapping/blob/main/PBR_Neutral/pbrNeutral.glsl
    float3 color = KhronosPBRNeutral(max(hdr * view.exposure, float3(0.0)));
#if defined(SPARK_ENCODE_SRGB)
    color = LinearToSrgb(color);
#endif
    return float4(color, 1.0);
}
#endif
