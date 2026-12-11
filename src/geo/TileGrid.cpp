#include "geo/TileGrid.h"

#include "geo/Projection.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>

namespace mc::geo {

std::string TileId::toString() const
{
    return std::format("{}/{}/{}", z, x, y);
}

TileGrid::TileGrid(Rect2d worldBounds, uint32_t tileSizePixels, uint32_t maxZoom)
    : m_worldBounds(worldBounds)
    , m_tileSizePixels(tileSizePixels)
    , m_maxZoom(maxZoom)
{
    if (std::abs(worldBounds.width() - worldBounds.height()) > 1e-6 * worldBounds.width())
        throw std::invalid_argument("TileGrid: world bounds must be square");
    if (maxZoom > 29)
        throw std::invalid_argument("TileGrid: maxZoom > 29 not supported");
}

TileGrid TileGrid::webMercator(uint32_t maxZoom)
{
    return TileGrid(WebMercator().worldBounds(), 256, maxZoom);
}

Rect2d TileGrid::tileBounds(TileId tile) const
{
    const double size = m_worldBounds.width() / static_cast<double>(1u << tile.z);
    // Tile rows count from the north (max y) downward.
    const double minX = m_worldBounds.min.x + tile.x * size;
    const double maxY = m_worldBounds.max.y - tile.y * size;
    return Rect2d{{minX, maxY - size}, {minX + size, maxY}};
}

double TileGrid::texelSize(uint32_t z) const
{
    return m_worldBounds.width() / (static_cast<double>(1u << z) * m_tileSizePixels);
}

uint32_t TileGrid::zoomForResolution(double worldUnitsPerPixel) const
{
    // texelSize(z) = worldWidth / (2^z * tileSize) = worldUnitsPerPixel
    //   => z = log2(worldWidth / (tileSize * worldUnitsPerPixel))
    // Rounding (not ceil) keeps the texel:pixel ratio within [1/sqrt2, sqrt2]:
    // slightly blurry at worst, but up to 4x fewer tiles than always rounding up.
    const double z = std::log2(m_worldBounds.width() / (m_tileSizePixels * worldUnitsPerPixel));
    return static_cast<uint32_t>(std::clamp(std::round(z), 0.0, static_cast<double>(m_maxZoom)));
}

std::vector<TileId> TileGrid::tilesInRect(const Rect2d& rect, uint32_t z) const
{
    std::vector<TileId> tiles;
    if (!rect.intersects(m_worldBounds))
        return tiles;

    // Clip to the world (no horizontal wrap-around yet), then convert to
    // tile column/row ranges. Rows count from the north, hence max.y -> first row.
    const Rect2d r = rect.intersection(m_worldBounds);
    const uint32_t count = 1u << z;
    const double size = m_worldBounds.width() / count;
    const auto index = [&](double offset) {
        return static_cast<uint32_t>(std::clamp(std::floor(offset / size), 0.0, count - 1.0));
    };
    const uint32_t x0 = index(r.min.x - m_worldBounds.min.x);
    const uint32_t x1 = index(r.max.x - m_worldBounds.min.x);
    const uint32_t y0 = index(m_worldBounds.max.y - r.max.y);
    const uint32_t y1 = index(m_worldBounds.max.y - r.min.y);

    tiles.reserve(std::size_t{x1 - x0 + 1} * (y1 - y0 + 1));
    for (uint32_t y = y0; y <= y1; ++y)
        for (uint32_t x = x0; x <= x1; ++x)
            tiles.push_back({z, x, y});
    return tiles;
}

} // namespace mc::geo
