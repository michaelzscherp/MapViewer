// Color imagery tile (R8G8B8A8_SRGB: sampling returns linear color).
// The pipeline's blend mode decides how it combines with the layers below;
// alpha carries the layer opacity.
import tile;

// Push constants (std430), must match ImageryPushConstants in
// src/render/ImageryTilePass.cpp (offsets 0/24/32/40).
struct ImageryPushConstants
{
    TileGeometry geometry;   // 24 bytes
    float2 uvOffset;         // texture sub-rectangle (fallback ancestor)
    float2 uvScale;
    float opacity;
};
[[vk::push_constant]]
ConstantBuffer<ImageryPushConstants> push;

[[vk::binding(0, 0)]] Sampler2D image;   // push descriptor

struct VertexOutput
{
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
VertexOutput vertexMain(uint vertexId : SV_VertexID)
{
    VertexOutput out;
    let uv = tileUv(vertexId);
    out.position = tileClipPosition(push.geometry, uv);
    out.uv = push.uvOffset + uv * push.uvScale;
    return out;
}

[shader("fragment")]
float4 fragmentMain(VertexOutput in) : SV_Target
{
    let texel = image.Sample(in.uv);
    return float4(texel.rgb, texel.a * push.opacity);
}
