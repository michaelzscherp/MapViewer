#pragma once

// mc::geo::TileGrid — a quadtree tile pyramid over a square world ("XYZ" /
// "slippy map" scheme, as used by OpenStreetMap, Mapbox, AWS Terrain Tiles...).
//
//   zoom 0:  1 tile covers the whole world
//   zoom z:  2^z x 2^z tiles; each tile has 4 children at zoom z+1
//
// Every tile has the same pixel size (256), so a deeper zoom level means
// smaller tiles = higher resolution. Tile (x, y): x grows east, y grows
// *south* (row 0 is the northern edge) — the image convention, opposite to
// our world y axis.
//
// The grid only knows world coordinates, not the projection: the XYZ web
// scheme is this grid over WebMercator::worldBounds().

#include "base/Geometry.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace mc::geo {

struct TileId
{
    uint32_t z = 0;
    uint32_t x = 0;
    uint32_t y = 0;

    bool operator==(const TileId&) const = default;

    // The tile one level up that contains this one. Precondition: z > 0.
    TileId parent() const { return {z - 1, x / 2, y / 2}; }

    std::string toString() const;   // "z/x/y", the usual URL order
};

class TileGrid
{
public:
    // worldBounds must be square.
    TileGrid(Rect2d worldBounds, uint32_t tileSizePixels, uint32_t maxZoom);

    // The XYZ web map grid: Web Mercator world, 256 px tiles.
    static TileGrid webMercator(uint32_t maxZoom);

    uint32_t tileSizePixels() const { return m_tileSizePixels; }
    uint32_t maxZoom() const { return m_maxZoom; }
    const Rect2d& worldBounds() const { return m_worldBounds; }

    Rect2d tileBounds(TileId tile) const;

    // World units covered by one tile texel at zoom z.
    double texelSize(uint32_t z) const;

    // The zoom level whose texels are closest to `worldUnitsPerPixel` on
    // screen (texel:pixel ratio between ~0.7 and ~1.4), clamped to [0, maxZoom].
    uint32_t zoomForResolution(double worldUnitsPerPixel) const;

    // All tiles of level z overlapping `rect`, row by row from the north-west.
    std::vector<TileId> tilesInRect(const Rect2d& rect, uint32_t z) const;

private:
    Rect2d m_worldBounds;
    uint32_t m_tileSizePixels;
    uint32_t m_maxZoom;
};

} // namespace mc::geo

// Hash, so TileId can key unordered containers (tile caches).
template<>
struct std::hash<mc::geo::TileId>
{
    std::size_t operator()(const mc::geo::TileId& t) const noexcept
    {
        // z < 32 and x, y < 2^z fit into 64 bits without collisions for z <= 29.
        const uint64_t key = (uint64_t{t.z} << 58) ^ (uint64_t{t.x} << 29) ^ uint64_t{t.y};
        return std::hash<uint64_t>{}(key);
    }
};
