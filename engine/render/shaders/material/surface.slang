struct MaterialGpu
{
    float4 baseColorFactor;
    float3 emissiveFactor;
    float metallicFactor;
    float roughnessFactor;
    float normalScale;
    float occlusionStrength;
    uint flags;
    float alphaCutoff;
    uint3 padding;
};

[[vk::binding(2, 0)]] StructuredBuffer<MaterialGpu> currentMaterial;
[[vk::binding(0, 1)]] Sampler2D<float4> baseColorTex;
[[vk::binding(1, 1)]] Sampler2D<float4> metallicRoughnessTex;
[[vk::binding(2, 1)]] Sampler2D<float4> normalTex;
[[vk::binding(3, 1)]] Sampler2D<float4> occlusionTex;
[[vk::binding(4, 1)]] Sampler2D<float4> emissiveTex;

struct SurfaceInput
{
    float3 worldPosition;
    float3 normal;
    float4 tangent;
    float2 uv;
    float4 color;
};

struct SurfaceData
{
    float4 baseColor;
    float3 normal;
    float3 emissive;
    float metallic;
    float roughness;
    float occlusion;
};

SurfaceData EvaluateMaterial(SurfaceInput input)
{
    MaterialGpu m = currentMaterial[0];
    SurfaceData s;

    // glTF Metallic-Roughness Material. RGB decoded by the sRGB image format.
    // https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L2665-L2779
    s.baseColor = baseColorTex.Sample(input.uv) * m.baseColorFactor * input.color;

    // glTF Alpha Coverage (MASK mode).
    // https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L2899-L2936
    if ((m.flags & 2u) != 0 && s.baseColor.a < m.alphaCutoff)
        discard;

    float4 mr = metallicRoughnessTex.Sample(input.uv);
    s.roughness = mr.g * m.roughnessFactor;
    s.metallic = mr.b * m.metallicFactor;

    // glTF Emissive. A missing map samples white. Default factor is zero.
    // https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L2780-L2820
    s.emissive = emissiveTex.Sample(input.uv).rgb * m.emissiveFactor;

    // glTF Occlusion. Red channel affects indirect lighting only.
    // https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L2878-L2898
    s.occlusion = lerp(1.0, occlusionTex.Sample(input.uv).r, m.occlusionStrength);

    // glTF mesh tangent handedness and normal texture scale.
    // https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L1811-L1832
    // https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L2855-L2877
    // Spark applies sign(det(model3x3)) once to tangent.w for mirrored transforms.

    s.normal = safeUnit(input.normal);
    float3 t = input.tangent.xyz - s.normal * dot(s.normal, input.tangent.xyz);
    if ((m.flags & 1u) != 0 && dot(t, t) > 1e-20)
    {
        t = normalize(t);
        float3 b = cross(s.normal, t) * (input.tangent.w < 0.0 ? -1.0 : 1.0);
        float3 ts = normalTex.Sample(input.uv).xyz * 2.0 - 1.0;
        ts.xy *= m.normalScale;
        if (dot(ts, ts) > 1e-20)
            s.normal = safeUnit(t * ts.x + b * ts.y + s.normal * ts.z);
    }
    return s;
}
