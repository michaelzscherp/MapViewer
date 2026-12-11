// Elevation tile: heights (R32_SFLOAT, meters), two ways to draw them:
//   fragmentColored  colormap LUT x hillshading, alpha = layer opacity
//                    (pipeline blend: Normal)
//   fragmentShade    only the hillshading factor, for multiplying onto the
//                    layers below (pipeline blend: Multiply2x)
import tile;
import mercator;

// Push constants (std430), must match TerrainPushConstants in
// src/render/TerrainTilePass.cpp (offsets 0/24/32/40/48/60/64/68/72/76).
struct TerrainPushConstants
{
    TileGeometry geometry;     // 24 bytes
    float2 valueRange;         // heights mapped to the colormap's ends (meters)
    float2 uvOffset;           // texture sub-rectangle: uv = uvOffset + tileUv * uvScale
    float2 uvScale;            // (a parent tile standing in for a missing child)
    float3 sunDirection;       // unit vector (east, north, up) toward the sun
    float hillshadeStrength;   // 0 = flat colors, 1 = full shading
    float texelWorldSize;      // one texel of the *texture* in world units
    float northY;              // world y of the quad's north edge (absolute)
    float exaggeration;        // vertical exaggeration of slopes
    float opacity;             // layer opacity
};
[[vk::push_constant]]
ConstantBuffer<TerrainPushConstants> push;

// Set 0 is a *push descriptor* set: both bindings are written per draw with
// vkCmdPushDescriptorSet, so each tile can bind its own height texture.
[[vk::binding(0, 0)]] Sampler2D<float> heights;    // the tile's heights
[[vk::binding(1, 0)]] Sampler2D colormap;          // 256x1 LUT, sRGB

struct VertexOutput
{
    float4 position : SV_Position;
    float2 uv;        // texture coordinates
    float worldY;     // absolute world y (for the Mercator scale)
};

[shader("vertex")]
VertexOutput vertexMain(uint vertexId : SV_VertexID)
{
    VertexOutput out;
    let uv = tileUv(vertexId);
    out.position = tileClipPosition(push.geometry, uv);
    out.uv = push.uvOffset + uv * push.uvScale;
    // Large value in float: only ~2 m precise, plenty for cos(latitude).
    out.worldY = push.northY - uv.y * push.geometry.size.y;
    return out;
}

[shader("fragment")]
float4 fragmentColored(VertexOutput in) : SV_Target
{
    let height = heights.Sample(in.uv);
    let t = saturate((height - push.valueRange.x) / (push.valueRange.y - push.valueRange.x));

    // Map t in [0, 1] onto the LUT's texel *centers* (see Colormap.h).
    float lutWidth, lutHeight;
    colormap.GetDimensions(lutWidth, lutHeight);
    let u = (t * (lutWidth - 1.0) + 0.5) / lutWidth;
    let color = colormap.Sample(float2(u, 0.5)).rgb;

    return float4(color * hillshade(in.uv, in.worldY), push.opacity);
}

[shader("fragment")]
float4 fragmentShade(VertexOutput in) : SV_Target
{
    // Opacity fades the shading toward "no change" (factor 1).
    let shade = lerp(1.0, hillshade(in.uv, in.worldY), push.opacity);

    // The pipeline blends dst * 2 * src: writing shade / 2 multiplies the
    // layers below by `shade` — darker in shadow, brighter facing the sun.
    return float4(0.5 * shade.xxx, 1.0);
}

// Height difference per texel along `step` (one texel in uv), at uv.
//
// Central differences where both neighbors lie inside the texture; at the
// edge one-sided ones. Plain central differences would read the clamped
// border there and see half the slope — a bright/dark line along every tile
// edge. The one-sided slope is close to what the neighbor tile computes on
// its side, so the seam mostly disappears. (Exact: a 1-texel border copied
// from neighbor tiles.)
//
// SampleLevel, not Sample: inside non-uniform branches, the implicit
// derivatives Sample uses for mip selection are undefined.
float heightDelta(float2 uv, float2 step, float2 lo, float2 hi)
{
    let plus = uv + step;
    let minus = uv - step;
    let hasPlus = all(plus <= hi + 1e-6);
    let hasMinus = all(minus >= lo - 1e-6);
    if (hasPlus && hasMinus)
        return 0.5 * (heights.SampleLevel(plus, 0.0) - heights.SampleLevel(minus, 0.0));
    if (hasPlus)
        return heights.SampleLevel(plus, 0.0) - heights.SampleLevel(uv, 0.0);
    return heights.SampleLevel(uv, 0.0) - heights.SampleLevel(minus, 0.0);
}

// Brightness factor from the terrain's orientation toward the sun.
// 1 = flat ground, < 1 = facing away, > 1 = facing the sun.
float hillshade(float2 uv, float worldY)
{
    if (push.hillshadeStrength <= 0.0)
        return 1.0;

    float width, height;
    heights.GetDimensions(width, height);
    let texel = float2(1.0 / width, 1.0 / height);

    // Texel centers span [texel/2, 1 - texel/2]; outside, the sampler clamps.
    let lo = 0.5 * texel;
    let hi = 1.0 - 0.5 * texel;
    let p = clamp(uv, lo, hi);

    // Size of one texel on the ground. Mercator cells are square in world
    // units and shrink to cos(lat) on the ground — at 60° N half as long.
    let cellMeters = push.texelWorldSize * groundMetersPerUnit(worldY);

    // Slopes (meters per meter). Texture v grows toward the *south*.
    let dzdEast = heightDelta(p, float2(texel.x, 0.0), lo, hi) / cellMeters;
    let dzdNorth = -heightDelta(p, float2(0.0, texel.y), lo, hi) / cellMeters;

    // Normal of the surface z = h(east, north), slopes exaggerated.
    let normal = normalize(float3(-dzdEast * push.exaggeration, -dzdNorth * push.exaggeration, 1.0));

    // Lambert term, normalized so flat ground gives exactly 1: the colormap
    // keeps its colors on flat land, slopes get darker/brighter.
    var light = max(dot(normal, push.sunDirection), 0.0) / push.sunDirection.z;
    if (isnan(light))
        light = 1.0;

    return lerp(1.0, light, push.hillshadeStrength);
}
