struct Attributes
{
    float2 position : TEXCOORD0;
    float3 color : TEXCOORD1;
};

struct Varyings
{
    float4 position : SV_Position;
    float3 color : TEXCOORD0;
};

[shader("vertex")]
Varyings VSMain(Attributes IN)
{
    Varyings OUT;
    OUT.position = float4(IN.position, 0.0, 1.0);
    OUT.color    = IN.color;
    return OUT;
}

[shader("fragment")]
float4 PSMain(Varyings IN)
    : SV_Target
{
    return float4(IN.color, 1.0);
}
