#pragma once

// mc::layers::TileLoader — gets a source's tiles from the disk cache or over
// HTTP, and decodes them into texels, without blocking the UI thread.
//
// Pipeline per tile (each arrow = handover between threads):
//
//   main: request()
//     -> worker: read disk cache ── hit ──> decode ─────────────> main: tileLoaded
//                    │ miss
//     -> main:   HTTP GET (Qt Network, async)
//     -> worker: write disk cache + decode ──────────────────────> main: tileLoaded
//
// Threads:
//   - Main thread: owns all state (the job table) and the network manager —
//     QNetworkAccessManager is thread-affine and already asynchronous.
//   - Worker threads (own QThreadPool): blocking file I/O and PNG decoding,
//     the CPU-heavy part. Workers touch *no* shared mutable state except a
//     per-job atomic "cancelled" flag; results travel back as queued calls
//     (QMetaObject::invokeMethod), which run in the main thread's event loop.
//     So no mutexes are needed.
//
// Cancellation: cancel() aborts a running download; a job queued or running
// on a worker sees its flag and drops its result. No signal is emitted for
// cancelled tiles.

#include "data/TileDiskCache.h"
#include "geo/TileGrid.h"
#include "layers/TileSource.h"
#include "render/TileTextureStore.h"

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QThreadPool>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <unordered_map>
#include <vector>

class QNetworkReply;

namespace mc::layers {

// A decoded tile, ready for upload: tightly packed texels.
struct DecodedTile
{
    uint32_t width = 0;
    uint32_t height = 0;
    render::TileTextureFormat format = render::TileTextureFormat::Rgba8Srgb;
    std::vector<std::byte> texels;
};

class TileLoader : public QObject
{
    Q_OBJECT

public:
    // cacheRoot/<source.id> holds this source's tiles; the cache is pruned
    // to source.maxDiskCacheBytes in the background.
    TileLoader(TileSource source, const std::filesystem::path& cacheRoot, QObject* parent = nullptr);
    ~TileLoader() override;

    // Starts loading a tile (no-op if already loading). Exactly one of
    // tileLoaded/tileFailed follows — unless it is cancelled.
    void request(const geo::TileId& tile);
    void cancel(const geo::TileId& tile);

    int inFlight() const { return static_cast<int>(m_jobs.size()); }

    struct Stats
    {
        int diskHits = 0;
        int downloads = 0;
        int cancelled = 0;
    };
    const Stats& stats() const { return m_stats; }

signals:
    void tileLoaded(const mc::geo::TileId& tile, const mc::layers::DecodedTile& decoded);
    void tileFailed(const mc::geo::TileId& tile, const QString& error);

private:
    struct Job
    {
        // Shared with the worker thread: the only cross-thread state.
        std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>>(false);
        QNetworkReply* reply = nullptr;   // while downloading
    };

    // Result of a worker task, delivered on the main thread.
    struct Result
    {
        bool cacheMiss = false;          // -> download
        bool downloaded = false;         // heights came from the network (not the cache)
        std::shared_ptr<const DecodedTile> decoded;
        QString error;
    };

    void startDownload(const geo::TileId& tile);
    void onDownloadFinished(const geo::TileId& tile, QNetworkReply* reply);
    void onWorkerResult(const geo::TileId& tile, const Result& result);

    TileSource m_source;
    // shared_ptr: worker tasks keep it alive independent of this object.
    std::shared_ptr<const data::TileDiskCache> m_cache;
    QNetworkAccessManager m_network;
    std::unordered_map<geo::TileId, Job> m_jobs;
    Stats m_stats;

    // Declared last = destroyed first: the destructor waits for running
    // tasks, before the members they might use are gone.
    QThreadPool m_workers;
};

} // namespace mc::layers
