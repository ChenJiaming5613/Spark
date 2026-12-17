static const float PI = 3.14159265358979323846;

// glTF Appendix B, Specular BRDF, Trowbridge-Reitz / GGX distribution.
// https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L4131-L4155
// alpha = perceptualRoughness^2. d below is algebraically rearranged.
float D_GGX(float NoH, float alpha)
{
    float a2 = alpha * alpha;
    float h2 = NoH * NoH;
    float d = (1.0 - h2) + h2 * a2;
    return a2 / (PI * d * d);
}

// glTF Appendix B, height-correlated Smith visibility, nu = G/(4 NoV NoL).
// https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L4157-L4208
// Cross-check V_SmithGGXCorrelated in https://google.github.io/filament/main/filament.html
// Caller rejects back-facing light/view. 1e-6 is a Spark numerical guard.
float V_SmithGGXCorrelated(float NoV, float NoL, float alpha)
{
    float a2 = alpha * alpha;
    float x = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float y = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / max(x + y, 1e-6);
}

// glTF Appendix B, Schlick Fresnel, F90 = 1.
// https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L4241-L4279
float3 F_Schlick(float3 f0, float VoH)
{
    float t = 1.0 - saturate(VoH);
    float t2 = t * t;
    return f0 + (1.0 - f0) * (t2 * t2 * t);
}

// glTF Appendix B, Metal BRDF and Dielectric BRDF.
// https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L4280-L4317
// Lambert diffuse: https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L4213-L4240
// The roughness floor is a Spark choice for finite evaluation at zero.
// https://github.com/KhronosGroup/glTF/blob/5fee79829eb718a9a62c5913de82ef0b02f81f05/specification/2.0/Specification.adoc#L4202-L4212
float3 EvaluateBRDF(float3 N, float3 V, float3 L,
                    float3 C, float metallic, float roughness)
{
    float NoV = saturate(dot(N, V));
    float NoL = saturate(dot(N, L));
    float3 sum = V + L;
    if (NoV <= 0.0 || NoL <= 0.0 || dot(sum, sum) < 1e-12)
        return float3(0.0);
    float3 H = normalize(sum);
    float NoH = saturate(dot(N, H));
    float VoH = saturate(dot(V, H));
    float r = max(roughness, 0.045);
    float alpha = r * r;
    float spec = D_GGX(NoH, alpha) * V_SmithGGXCorrelated(NoV, NoL, alpha);
    float3 fd = F_Schlick(float3(0.04), VoH);
    float3 dielectric = (1.0 - fd) * (C / PI) + fd * spec;
    float3 metal = F_Schlick(C, VoH) * spec;
    return lerp(dielectric, metal, metallic);
}
