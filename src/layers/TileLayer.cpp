#include "layers/TileLayer.h"

#include "base/Log.h"

#include <QCoreApplication>

#include <algorithm>
#include <cstdlib>
#include <exception>

namespace mc::layers {

TileLayer::TileLayer(TileSource source, const std::filesystem::path& cacheRoot, Limits limits, QObject* parent)
    : QObject(parent)
    , m_source(std::move(source))
    , m_grid(geo::TileGrid::webMercator(m_source.maxZoom))
    , m_limits(limits)
    , m_loader(m_source, cacheRoot)
{
    connect(&m_loader, &TileLoader::tileLoaded, this, &TileLayer::onTileLoaded);
    connect(&m_loader, &TileLoader::tileFailed, this, &TileLayer::onTileFailed);
}

render::LayerDraw::Kind TileLayer::kind() const
{
    return m_source.content == TileContent::TerrariumElevation ? render::LayerDraw::Kind::Elevation
                                                                : render::LayerDraw::Kind::Imagery;
}

void TileLayer::setVisible(bool visible)
{
    if (visible == m_visible)
        return;
    m_visible = visible;
    if (!visible)
        cancelAllPending();   // hidden layers load nothing (their GPU tiles stay cached)
    emit changed();
}

void TileLayer::setOpacity(float opacity)
{
    m_opacity = std::clamp(opacity, 0.0f, 1.0f);
    emit changed();
}

void TileLayer::setElevationStyle(const render::ElevationStyle& style)
{
    m_elevation = style;
    emit changed();
}

void TileLayer::setImageryStyle(const render::ImageryStyle& style)
{
    m_imagery = style;
    emit changed();
}

void TileLayer::cancelAllPending()
{
    std::erase_if(m_tiles, [&](const auto& entry) {
        if (entry.second.status != TileState::Status::Pending)
            return false;
        m_loader.cancel(entry.first);
        return true;
    });
}

void TileLayer::setRenderer(render::Renderer* renderer)
{
    if (!renderer) {
        // The textures die with the renderer; keep only requests still
        // running (their results go to the next renderer, if any).
        std::erase_if(m_tiles, [](const auto& entry) {
            return entry.second.status != TileState::Status::Pending;
        });
        m_resident = 0;
    }
    m_renderer = renderer;
}

render::LayerDraw TileLayer::update(const render::Camera2D& camera)
{
    ++m_frame;

    // 1. Level of detail: the zoom level whose texels are about one screen
    //    pixel, then every tile of that level overlapping the view.
    const uint32_t zoom = m_grid.zoomForResolution(camera.worldUnitsPerPixel());
    std::vector<geo::TileId> visible = m_grid.tilesInRect(camera.visibleRect(), zoom);

    // Closest to the view center first: that's where the user looks.
    const Vec2d center = camera.center();
    const auto distance = [&](const geo::TileId& id) {
        const Vec2d c = m_grid.tileBounds(id).center();
        return (c.x - center.x) * (c.x - center.x) + (c.y - center.y) * (c.y - center.y);
    };
    std::ranges::sort(visible, {}, distance);

    m_zoom = zoom;

    // 2. Loading.
    cancelUnneeded(camera, zoom);
    requestMissing(visible);

    // 3. Drawing.
    m_draws.clear();
    m_fallbacks = 0;
    for (const geo::TileId& id : visible)
        m_draws.push_back(drawFor(id));

    // 4. Budget: tiles protected while they were in use may have pushed us
    //    over it; trim back now that this frame's use is stamped.
    evictDownTo(m_limits.maxGpuTiles);

    return render::LayerDraw{
        .kind = kind(),
        .opacity = m_opacity,
        .elevation = m_elevation,
        .imagery = m_imagery,
        .tiles = m_draws,
    };
}

render::TileDraw TileLayer::drawFor(const geo::TileId& tile)
{
    render::TileDraw draw{.bounds = m_grid.tileBounds(tile), .zoom = tile.z};

    // A visible tile is "used" even while its upload is still running —
    // otherwise it would look least recently used and get evicted before
    // its first frame (evict -> reload -> evict ... thrashing).
    if (const auto it = m_tiles.find(tile); it != m_tiles.end() && it->second.texture)
        it->second.lastUsedFrame = m_frame;

    // Walk up the pyramid until a loaded tile is found: the tile itself,
    // its parent, grandparent, ... up to zoom 0.
    geo::TileId source = tile;
    while (true) {
        const auto it = m_tiles.find(source);
        // Loaded and uploaded: a texture still on its way to the GPU counts
        // as missing (its ancestor stands in).
        if (it != m_tiles.end() && it->second.texture && m_renderer->tileTextureReady(*it->second.texture)) {
            it->second.lastUsedFrame = m_frame;   // protects it from eviction
            draw.texture = it->second.texture;
            break;
        }
        if (source.z == 0)
            return draw;   // nothing loaded: debug checkerboard
        source = source.parent();
    }

    if (source.z < tile.z) {
        // The ancestor covers 2^d x 2^d tiles of our level; we are the one at
        // (tile.x - source.x * 2^d, tile.y - source.y * 2^d) inside it. Both
        // tile rows and texture v count from the north, so no flip is needed.
        // Note: the quad stays our tile's (small) bounds — drawing the
        // ancestor's full extent would break relative-to-center precision.
        const uint32_t n = 1u << (tile.z - source.z);
        const float scale = 1.0f / static_cast<float>(n);
        draw.uvScale = {scale, scale};
        draw.uvOffset = {static_cast<float>(tile.x - source.x * n) * scale,
                         static_cast<float>(tile.y - source.y * n) * scale};
        ++m_fallbacks;
    }
    return draw;
}

void TileLayer::cancelUnneeded(const render::Camera2D& camera, uint32_t zoom)
{
    // Keep loading what is visible or just outside (half a view in each
    // direction), so small pans don't cancel and re-request the border tiles.
    Rect2d keep = camera.visibleRect();
    const double marginX = 0.5 * keep.width();
    const double marginY = 0.5 * keep.height();
    keep.min = {keep.min.x - marginX, keep.min.y - marginY};
    keep.max = {keep.max.x + marginX, keep.max.y + marginY};

    std::erase_if(m_tiles, [&](const auto& entry) {
        const auto& [id, state] = entry;
        if (state.status != TileState::Status::Pending)
            return false;
        if (id.z == zoom && m_grid.tileBounds(id).intersects(keep))
            return false;
        m_loader.cancel(id);
        return true;   // forgotten: requested again if it becomes visible
    });
}

void TileLayer::requestMissing(const std::vector<geo::TileId>& visible)
{
    for (const geo::TileId& id : visible) {
        if (m_loader.inFlight() >= m_limits.maxRequestsInFlight)
            return;   // try again next frame, with the then-visible tiles
        if (m_tiles.contains(id))
            continue;   // pending, loaded or failed
        m_tiles.emplace(id, TileState{});
        m_loader.request(id);
    }
}

void TileLayer::evictDownTo(std::size_t limit)
{
    while (m_resident > limit) {
        // Least recently drawn loaded tile. A linear scan over a few hundred
        // entries per upload is cheap; a linked-list LRU would be O(1) but
        // needs more bookkeeping.
        auto victim = m_tiles.end();
        for (auto it = m_tiles.begin(); it != m_tiles.end(); ++it) {
            if (it->second.texture
                && (victim == m_tiles.end() || it->second.lastUsedFrame < victim->second.lastUsedFrame))
                victim = it;
        }
        // Everything resident was drawn in the last frame: the budget is too
        // small for the view. Go over budget rather than evicting visible tiles.
        if (victim == m_tiles.end() || victim->second.lastUsedFrame >= m_frame)
            return;

        m_renderer->releaseTileTexture(*victim->second.texture);
        m_tiles.erase(victim);
        --m_resident;
        ++m_evicted;
    }
}

void TileLayer::onTileLoaded(const geo::TileId& tile, const DecodedTile& decoded)
{
    const auto it = m_tiles.find(tile);
    if (it == m_tiles.end())
        return;
    if (!m_renderer) {
        m_tiles.erase(it);   // no GPU right now: forget it, re-request when visible
        return;
    }

    try {
        // Make room first: the new tile must not be its own victim. (Erasing
        // other elements doesn't invalidate `it` in an unordered_map.)
        if (m_limits.maxGpuTiles > 0)
            evictDownTo(m_limits.maxGpuTiles - 1);
        it->second.texture =
            m_renderer->uploadTileTexture(decoded.width, decoded.height, decoded.format, decoded.texels);
        it->second.status = TileState::Status::Loaded;
        it->second.lastUsedFrame = m_frame;
        ++m_resident;
    } catch (const std::exception& e) {
        log::error("Tile upload failed: {}", e.what());
        QCoreApplication::exit(EXIT_FAILURE);
    }
}

void TileLayer::onTileFailed(const geo::TileId& tile, const QString& error)
{
    // Stays Failed (drawn by an ancestor or as checkerboard) for this
    // session: no retry storm.
    if (const auto it = m_tiles.find(tile); it != m_tiles.end())
        it->second.status = TileState::Status::Failed;
    log::warning("{}: tile {} failed: {}", m_source.id, tile.toString(), error.toStdString());
}

TileLayer::Status TileLayer::status() const
{
    return Status{
        .zoom = m_zoom,
        .visible = m_draws.size(),
        .fallbacks = m_fallbacks,
        .resident = m_resident,
        .loading = m_loader.inFlight(),
        .loader = m_loader.stats(),
        .evicted = m_evicted,
    };
}

} // namespace mc::layers
