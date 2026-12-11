// Slang module: placing a map tile on screen, imported with `import tile;`
// Must match mc::render::TileGeometry (src/render/TileGeometry.h).
//
// A tile is drawn as a 4-vertex triangle strip without vertex buffer: the
// corners come from SV_VertexID. Positions are "relative to center": the CPU
// subtracts the camera center in double, so the GPU only sees small floats.
module tile;

public struct TileGeometry
{
    public float2 clipScale;   // camera: clip = relative * clipScale
    public float2 origin;      // tile's north-west corner, relative to the camera center
    public float2 size;        // tile width/height in world units
};

// Strip order 0:(0,0) 1:(1,0) 2:(0,1) 3:(1,1) -> two triangles.
// uv (0,0) = north-west corner, v grows south (image convention: row 0 = north).
public float2 tileUv(uint vertexId)
{
    return float2(float(vertexId & 1), float(vertexId >> 1));
}

public float4 tileClipPosition(TileGeometry tile, float2 uv)
{
    // World y points north, v points south, hence the minus.
    let relative = tile.origin + float2(uv.x * tile.size.x, -uv.y * tile.size.y);
    return float4(relative * tile.clipScale, 0.0, 1.0);
}
