#pragma once

// mc::layers::TileLayer — one map layer backed by a tile source: what is
// shown (visibility, opacity, style) and the machinery to show it.
//
// Per frame (update(), only while visible):
//
//   1. select:   the zoom level for the view, and its visible tiles
//   2. load:     cancel pending tiles no longer needed, request missing ones
//                (center first, bounded number in flight)
//   3. draw:     a loaded tile is drawn as is; a missing one by its closest
//                loaded ancestor, cut to the right sub-rectangle (fallback,
//                so zooming in shows a blurry map instead of holes)
//   4. budget:   at most maxGpuTiles textures; the tile drawn least recently
//                is evicted (LRU). Tiles in use this frame never are.
//
// Owns the loader (network, disk cache) and the per-tile state; the textures
// themselves live in the renderer, referenced by TileTextureId.

#include "geo/TileGrid.h"
#include "layers/TileLoader.h"
#include "layers/TileSource.h"
#include "render/Camera2D.h"
#include "render/LayerDraw.h"
#include "render/Renderer.h"

#include <QObject>
#include <QString>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <unordered_map>
#include <vector>

namespace mc::layers {

// Outside the class: a nested struct with default member initializers can't
// be a default argument of its enclosing class's members (the class is
// still incomplete there).
struct TileLayerLimits
{
    // 256 px tiles are 256 KiB on the GPU (RGBA8 or R32F): 256 tiles = 64 MiB
    // per layer. A full-screen view needs ~50-80; the rest keeps recently
    // seen areas instant.
    std::size_t maxGpuTiles = 256;
    // Few enough that a quick zoom doesn't queue up tiles that are out of
    // view by the time they arrive (Qt opens <= 6 connections per host anyway).
    int maxRequestsInFlight = 16;
};

class TileLayer : public QObject
{
    Q_OBJECT

public:
    using Limits = TileLayerLimits;

    TileLayer(TileSource source, const std::filesystem::path& cacheRoot, Limits limits = {},
              QObject* parent = nullptr);

    const TileSource& source() const { return m_source; }
    render::LayerDraw::Kind kind() const;

    // --- What is shown (UI) -------------------------------------------------
    bool visible() const { return m_visible; }
    void setVisible(bool visible);
    float opacity() const { return m_opacity; }
    void setOpacity(float opacity);
    const render::ElevationStyle& elevationStyle() const { return m_elevation; }
    void setElevationStyle(const render::ElevationStyle& style);
    const render::ImageryStyle& imageryStyle() const { return m_imagery; }
    void setImageryStyle(const render::ImageryStyle& style);

    // --- How it is shown (per frame) -------------------------------------
    // Where loaded tiles are uploaded. nullptr (before the renderer is
    // destroyed) forgets all textures; they are reloaded on demand.
    void setRenderer(render::Renderer* renderer);

    // Steps 1-4 for this frame; the result's tiles stay valid until the next call.
    render::LayerDraw update(const render::Camera2D& camera);

    struct Status
    {
        uint32_t zoom = 0;
        std::size_t visible = 0;     // tiles of the current level in view
        std::size_t fallbacks = 0;   // ... drawn by an ancestor
        std::size_t resident = 0;    // tiles on the GPU
        int loading = 0;
        TileLoader::Stats loader;
        std::size_t evicted = 0;
    };
    Status status() const;

signals:
    // Visibility, opacity or style changed (e.g. to refresh the UI).
    void changed();

private:
    struct TileState
    {
        enum class Status { Pending, Loaded, Failed };
        Status status = Status::Pending;
        std::optional<render::TileTextureId> texture;   // set when Loaded
        uint64_t lastUsedFrame = 0;                     // for LRU eviction
    };

    void cancelUnneeded(const render::Camera2D& camera, uint32_t zoom);
    void cancelAllPending();
    void requestMissing(const std::vector<geo::TileId>& visible);
    render::TileDraw drawFor(const geo::TileId& tile);
    // Evicts least recently drawn tiles (never this frame's) while more than `limit` are resident.
    void evictDownTo(std::size_t limit);
    void onTileLoaded(const geo::TileId& tile, const DecodedTile& decoded);
    void onTileFailed(const geo::TileId& tile, const QString& error);

    TileSource m_source;
    geo::TileGrid m_grid;
    Limits m_limits;

    bool m_visible = true;
    float m_opacity = 1.0f;
    render::ElevationStyle m_elevation;
    render::ImageryStyle m_imagery;

    render::Renderer* m_renderer = nullptr;
    std::unordered_map<geo::TileId, TileState> m_tiles;
    std::size_t m_resident = 0;
    std::size_t m_evicted = 0;
    uint64_t m_frame = 0;

    uint32_t m_zoom = 0;
    std::size_t m_fallbacks = 0;
    std::vector<render::TileDraw> m_draws;

    TileLoader m_loader;
};

} // namespace mc::layers
