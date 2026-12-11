// Debug view of the tile pyramid: every visible tile is drawn as a
// checkerboard tinted by its zoom level, with a 1-pixel outline. Shows which
// tiles the selection picks before any data is loaded.
//
// Drawn for tiles that have no data (yet).

import tile;

// Push constants (std430), must match DebugPushConstants in
// src/render/TileDebugPass.cpp (offsets 0/24).
struct DebugPushConstants
{
    TileGeometry geometry;   // 24 bytes
    uint zoom;               // tile zoom level (for the tint)
};
[[vk::push_constant]]
ConstantBuffer<DebugPushConstants> push;

struct VertexOutput
{
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
VertexOutput vertexMain(uint vertexId : SV_VertexID)
{
    VertexOutput out;
    out.uv = tileUv(vertexId);
    out.position = tileClipPosition(push.geometry, out.uv);
    return out;
}

float3 hueToRgb(float hue)
{
    let rgb = saturate(abs(frac(hue + float3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0);
    return rgb;
}

[shader("fragment")]
float4 fragmentMain(VertexOutput in) : SV_Target
{
    // Distinct hue per zoom level (golden-ratio steps never repeat closely).
    let tint = hueToRgb(frac(float(push.zoom) * 0.618034));

    // 8x8 checkerboard inside the tile.
    let cell = uint2(floor(in.uv * 8.0));
    let checker = ((cell.x + cell.y) & 1) == 0 ? 0.30 : 0.18;
    var color = tint * checker;

    // Outline: distance to the nearest edge in pixels. fwidth = how much uv
    // changes per pixel (screen-space derivative), so this is resolution-independent.
    let edgeUv = min(in.uv, 1.0 - in.uv);
    let edgePixels = edgeUv / fwidth(in.uv);
    if (min(edgePixels.x, edgePixels.y) < 1.0)
        color = float3(0.9, 0.9, 0.9);

    return float4(color, 1.0);
}
