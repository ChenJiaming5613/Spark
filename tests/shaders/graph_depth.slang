// Match S04's interpolated color while writing only depth.
[shader("fragment")]
void PSMain([[vk::location(0)]] float3 color : TEXCOORD0)
{
    if (color.r < 0.0)
        discard;
}
