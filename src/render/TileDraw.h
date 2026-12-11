#pragma once

// What the renderer needs to know about a tile to draw it. Filled by the app
// from the tile selection (geo::TileGrid); the renderer stays unaware of the
// tile scheme and the projection.

#include "base/Geometry.h"

#include <array>
#include <cstdint>
#include <optional>

namespace mc::render {

// Opaque handle to a tile texture owned by the renderer (see
// Renderer::uploadTileTexture). Only valid for the renderer that created it.
struct TileTextureId
{
    uint32_t index = 0;
};

struct TileDraw
{
    Rect2d bounds;                          // world coordinates
    uint32_t zoom = 0;                      // level in the pyramid (debug tint)
    std::optional<TileTextureId> texture;   // none: drawn as debug checkerboard

    // Part of the texture covering `bounds`: uv = uvOffset + tileUv * uvScale.
    // The whole texture by default; a sub-rectangle when a coarser ancestor
    // tile stands in for a tile that isn't loaded yet.
    std::array<float, 2> uvOffset{0.0f, 0.0f};
    std::array<float, 2> uvScale{1.0f, 1.0f};
};

} // namespace mc::render
