#include "layers/TileLoader.h"

#include "base/Log.h"
#include "data/Terrarium.h"

#include <QImage>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QThread>
#include <QUrl>

#include <algorithm>
#include <cstring>
#include <exception>
#include <format>
#include <span>
#include <stdexcept>

namespace mc::layers {

namespace {

// Worker thread: image file bytes -> texels. QImage (unlike QPixmap) may be
// used outside the GUI thread. Throws on invalid data.
DecodedTile decodeTile(std::span<const std::byte> bytes, TileContent content)
{
    QImage image;
    // No format hint: Qt detects PNG/JPEG from the data itself.
    if (!image.loadFromData(reinterpret_cast<const uchar*>(bytes.data()), static_cast<int>(bytes.size())))
        throw std::runtime_error("not a valid image");

    // Normalize to 4 bytes per pixel in R, G, B, A byte order, whatever the
    // file's own format was (RGB, palette, grayscale, ...).
    image = image.convertToFormat(QImage::Format_RGBA8888);
    const auto width = static_cast<uint32_t>(image.width());
    const auto height = static_cast<uint32_t>(image.height());
    const auto bytesPerLine = static_cast<std::size_t>(image.bytesPerLine());
    const std::span<const uint8_t> pixels(image.constBits(), static_cast<std::size_t>(image.sizeInBytes()));

    DecodedTile tile{.width = width, .height = height};
    switch (content) {
    case TileContent::TerrariumElevation: {
        const data::FloatRaster heights = data::decodeTerrarium(pixels, width, height, bytesPerLine);
        tile.format = render::TileTextureFormat::Float32;
        const auto texels = std::as_bytes(std::span(heights.values));
        tile.texels.assign(texels.begin(), texels.end());
        break;
    }
    case TileContent::ColorImagery:
        // The texture is sRGB: the bytes go in unchanged, the sampler
        // decodes them to linear. Rows are copied tightly packed (QImage
        // pads lines to 4 bytes — a no-op for RGBA, but not in general).
        tile.format = render::TileTextureFormat::Rgba8Srgb;
        tile.texels.resize(std::size_t{width} * height * 4);
        for (uint32_t row = 0; row < height; ++row)
            std::memcpy(tile.texels.data() + std::size_t{row} * width * 4, pixels.data() + row * bytesPerLine,
                        std::size_t{width} * 4);
        break;
    }
    return tile;
}

} // namespace

TileLoader::TileLoader(TileSource source, const std::filesystem::path& cacheRoot, QObject* parent)
    : QObject(parent)
    , m_source(std::move(source))
    , m_cache(std::make_shared<const data::TileDiskCache>(cacheRoot / m_source.id, m_source.fileExtension))
{
    const std::uintmax_t maxCacheBytes = m_source.maxDiskCacheBytes;
    // Give up on stalled transfers instead of waiting forever.
    m_network.setTransferTimeout(15000);

    // One pool per source: several sources decode in parallel, and each
    // loader's tasks end with its own pool (simple lifetimes). Few threads
    // each, so that several layers don't oversubscribe the CPU.
    m_workers.setMaxThreadCount(std::clamp(QThread::idealThreadCount() / 3, 2, 4));
    log::info("Tile cache: {} (max {} MiB), {} worker threads", m_cache->root().string(),
              maxCacheBytes >> 20, m_workers.maxThreadCount());

    // Trim the cache in the background; concurrent reads of a file being
    // deleted just become cache misses.
    m_workers.start([cache = m_cache, maxCacheBytes] {
        const auto r = cache->prune(maxCacheBytes);
        log::info("Tile cache holds {:.1f} MiB{}", r.bytesAfter / 1048576.0,
                  r.filesRemoved ? std::format(" (pruned {} files)", r.filesRemoved) : std::string());
    });
}

TileLoader::~TileLoader()
{
    // Stop everything that could still call back into this object:
    // replies (owned by m_network) and queued/running worker tasks.
    for (auto& [tile, job] : m_jobs) {
        *job.cancelled = true;
        if (job.reply)
            job.reply->disconnect(this);
    }
    m_workers.clear();        // drop tasks not started yet
    m_workers.waitForDone();  // wait for running ones (they see the flags)
}

void TileLoader::request(const geo::TileId& tile)
{
    if (m_jobs.contains(tile))
        return;
    const Job& job = m_jobs[tile];

    // Copies for the worker: it must not touch `m_jobs` (main-thread state).
    m_workers.start([this, tile, cancelled = job.cancelled, cache = m_cache, content = m_source.content] {
        if (*cancelled)
            return;   // cancelled while queued: skip the work entirely
        Result result;
        try {
            if (const auto bytes = cache->read(tile))
                result.decoded = std::make_shared<const DecodedTile>(decodeTile(*bytes, content));
            else
                result.cacheMiss = true;
        } catch (const std::exception& e) {
            result.error = QString::fromUtf8(e.what());
        }
        // Back to the main thread: queued into its event loop. `this` as the
        // context object: if it is destroyed meanwhile, Qt drops the call.
        QMetaObject::invokeMethod(this, [this, tile, cancelled, result] {
            if (*cancelled)
                return;
            onWorkerResult(tile, result);
        }, Qt::QueuedConnection);
    });
}

void TileLoader::cancel(const geo::TileId& tile)
{
    const auto it = m_jobs.find(tile);
    if (it == m_jobs.end())
        return;
    *it->second.cancelled = true;
    QNetworkReply* reply = it->second.reply;
    // Erase *before* abort(): abort emits finished() right away, and the
    // handler must already see the job as gone.
    m_jobs.erase(it);
    ++m_stats.cancelled;
    if (reply)
        reply->abort();
}

void TileLoader::onWorkerResult(const geo::TileId& tile, const Result& result)
{
    const auto it = m_jobs.find(tile);
    if (it == m_jobs.end())
        return;

    if (result.cacheMiss) {
        startDownload(tile);
        return;
    }

    m_jobs.erase(it);
    if (result.decoded) {
        if (!result.downloaded)
            ++m_stats.diskHits;
        emit tileLoaded(tile, *result.decoded);
    }
    else
        emit tileFailed(tile, result.error);
}

void TileLoader::startDownload(const geo::TileId& tile)
{
    QString url = m_source.urlTemplate;
    url.replace("{z}", QString::number(tile.z))
       .replace("{x}", QString::number(tile.x))
       .replace("{y}", QString::number(tile.y));

    QNetworkRequest request{QUrl(url)};
    // Tile servers ask clients to identify themselves; a generic name, no
    // personal data.
    request.setHeader(QNetworkRequest::UserAgentHeader, "MapCreator/0.1 (Qt; learning project)");

    QNetworkReply* reply = m_network.get(request);
    m_jobs.at(tile).reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, tile, reply] { onDownloadFinished(tile, reply); });
}

void TileLoader::onDownloadFinished(const geo::TileId& tile, QNetworkReply* reply)
{
    // The reply is ours to delete; deleteLater because we are inside its signal.
    reply->deleteLater();

    const auto it = m_jobs.find(tile);
    if (it == m_jobs.end() || it->second.reply != reply)
        return;   // cancelled
    it->second.reply = nullptr;

    if (reply->error() != QNetworkReply::NoError) {
        m_jobs.erase(it);
        emit tileFailed(tile, reply->errorString());
        return;
    }
    ++m_stats.downloads;

    // QByteArray is implicitly shared with an atomic reference count, so
    // passing it to another thread by value is cheap and safe.
    const QByteArray bytes = reply->readAll();
    m_workers.start([this, tile, bytes, cancelled = it->second.cancelled, cache = m_cache,
                     content = m_source.content] {
        if (*cancelled)
            return;
        const auto span = std::as_bytes(std::span(bytes.constData(), static_cast<std::size_t>(bytes.size())));
        Result result{.downloaded = true};
        try {
            result.decoded = std::make_shared<const DecodedTile>(decodeTile(span, content));
            // Only cache what decoded fine — never persist garbage.
            try {
                cache->write(tile, span);
            } catch (const std::exception& e) {
                log::warning("Tile cache write failed: {}", e.what());   // not fatal
            }
        } catch (const std::exception& e) {
            result.error = QString::fromUtf8(e.what());
        }
        QMetaObject::invokeMethod(this, [this, tile, cancelled, result] {
            if (*cancelled)
                return;
            onWorkerResult(tile, result);
        }, Qt::QueuedConnection);
    });
}

} // namespace mc::layers
