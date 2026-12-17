struct DirectionalLightGpu
{
    float4 direction;
    float4 radiance;
};

[[vk::binding(1, 0)]] StructuredBuffer<DirectionalLightGpu> directionalLights;

float3 EvaluateLighting(SurfaceData s, float3 worldPosition)
{
    float3 N = s.normal;
    float3 toCamera = view.cameraPosition.xyz - worldPosition;
    if (dot(toCamera, toCamera) <= 1e-20)
        return s.emissive;
    float3 V = normalize(toCamera);

    // Direct reflection cosine term, pbrt 4e, SampleLd.
    // https://pbr-book.org/4ed/Light_Transport_I_Surface_Reflection/A_Better_Path_Tracer
    // glTF Appendix B, BRDF definition.
    // https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L3978-L4015
    // Spark uses constant directional radiance, no distance attenuation or IBL.
    // L points toward the light. Apply the cosine exactly once per light.
    float3 direct = float3(0.0);
    for (uint i = 0; i < view.directionalLightCount; ++i)
    {
        DirectionalLightGpu light = directionalLights[i];
        float3 L = -light.direction.xyz;
        float NoL = saturate(dot(N, L));
        direct += EvaluateBRDF(N, V, L, s.baseColor.rgb, s.metallic, s.roughness)
                * light.radiance.rgb * NoL;
    }

    return direct + s.emissive;
}
