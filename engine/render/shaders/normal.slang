struct MatrixColumns
{
    float4 columns[4];
};

[[vk::binding(0, 0)]] ConstantBuffer<MatrixColumns> camera;
[[vk::push_constant]] ConstantBuffer<MatrixColumns> object;

float4 applyColumns(MatrixColumns matrix, float4 point)
{
    return matrix.columns[0] * point.x + matrix.columns[1] * point.y
         + matrix.columns[2] * point.z + matrix.columns[3] * point.w;
}
float3 safeUnit(float3 v)
{
    float len2 = dot(v, v);
    if (!(len2 > 1e-24)) return float3(0, 1, 0);
    return v * rsqrt(len2);
}

float3 worldNormal(float3 n)
{
    float3 a = object.columns[0].xyz;
    float3 b = object.columns[1].xyz;
    float3 c = object.columns[2].xyz;
    float3 bounds = max(abs(a), max(abs(b), abs(c)));
    float scale = max(bounds.x, max(bounds.y, bounds.z));
    if (!(scale > 1e-30)) return float3(0, 1, 0);
    a /= scale;
    b /= scale;
    c /= scale;

    // Cofactors give det(A) * inverseTranspose(A). Keep the sign for mirrors.
    float3 bc = cross(b, c);
    float det = dot(a, bc);
    if (abs(det) <= 1e-10) return float3(0, 1, 0);
    float3 q = bc * n.x + cross(c, a) * n.y + cross(a, b) * n.z;
    return safeUnit(det < 0 ? -q : q);
}


struct Attributes
{
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(1)]] float3 normal : NORMAL;
};

struct Varyings
{
    float4 position : SV_Position;
    [[vk::location(0)]] float3 normal : NORMAL;
};

[shader("vertex")]
Varyings VSMain(Attributes input)
{
    Varyings output;
    output.position = applyColumns(camera, applyColumns(object, float4(input.position, 1.0)));
    output.normal = worldNormal(input.normal);
    return output;
}

[shader("fragment")]
float4 PSMain(Varyings input) : SV_Target0
{
    return float4(0.5 * safeUnit(input.normal) + 0.5, 1.0);
}
