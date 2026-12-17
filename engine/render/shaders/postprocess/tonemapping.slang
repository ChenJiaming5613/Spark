// Khronos PBR Neutral Tone Mapper, authored by Khronos contributors.
// Ported from GLSL under Apache-2.0. See ToneMapping-LICENSE.md.
// https://github.com/KhronosGroup/ToneMapping/blob/main/PBR_Neutral/pbrNeutral.glsl
// Input is exposed linear RGB, and output is linear RGB in [0,1].
float3 KhronosPBRNeutral(float3 color)
{
    const float startCompression = 0.76;
    const float desaturation = 0.15;
    float lowest = min(color.r, min(color.g, color.b));
    float offset = lowest < 0.08 ? lowest * (1.0 - 6.25 * lowest) : 0.04;
    color -= offset;
    float peak = max(color.r, max(color.g, color.b));
    if (peak < startCompression)
        return color;
    float d = 1.0 - startCompression;
    float newPeak = 1.0 - d * d / (peak + d - startCompression);
    color *= newPeak / peak;
    float blend = 1.0 - rcp(1.0 + desaturation * (peak - newPeak));
    return lerp(color, float3(newPeak), blend);
}

// IEC sRGB output transfer curve.
// https://www.color.org/chardata/rgb/srgb.xalter
float3 LinearToSrgb(float3 color)
{
    color = saturate(color);
    return lerp(color * 12.92, 1.055 * pow(color, float3(1.0 / 2.4)) - 0.055,
                step(float3(0.0031308), color));
}
