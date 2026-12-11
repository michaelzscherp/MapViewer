#include "layers/LayerStack.h"

#include <QStringList>

#include <algorithm>

namespace mc::layers {

LayerStack::LayerStack(QObject* parent)
    : QObject(parent)
{
}

LayerStack::~LayerStack() = default;

TileLayer& LayerStack::add(std::unique_ptr<TileLayer> layer)
{
    TileLayer& added = *layer;
    connect(&added, &TileLayer::changed, this, &LayerStack::changed);
    m_layers.push_back(std::move(layer));
    emit changed();
    return added;
}

void LayerStack::setRenderer(render::Renderer* renderer)
{
    for (const auto& layer : m_layers)
        layer->setRenderer(renderer);
}

std::span<const render::LayerDraw> LayerStack::update(const render::Camera2D& camera)
{
    m_draws.clear();
    for (const auto& layer : m_layers) {
        // Hidden layers are skipped completely: no loading, no drawing. Their
        // GPU tiles stay (and count against their own budget), so toggling a
        // layer back on is instant for the area seen before.
        if (!layer->visible())
            continue;
        render::LayerDraw draw = layer->update(camera);
        // Where nothing is loaded yet, the lowest layer shows the debug
        // checkerboard (instead of the clear color): "still loading" stays
        // visible. Layers above leave gaps transparent.
        draw.drawMissingTiles = m_draws.empty();
        m_draws.push_back(draw);
    }
    return m_draws;
}

QString LayerStack::attribution() const
{
    QStringList credits;
    for (const auto& layer : m_layers) {
        if (layer->visible() && !layer->source().attribution.isEmpty())
            credits.append(layer->source().attribution);
    }
    return credits.join(QStringLiteral("  ·  "));
}

QString LayerStack::statusText() const
{
    std::size_t resident = 0;
    int loading = 0;
    int downloads = 0;
    int diskHits = 0;
    uint32_t zoom = 0;
    for (const auto& layer : m_layers) {
        const TileLayer::Status s = layer->status();
        resident += s.resident;
        if (!layer->visible())
            continue;
        loading += s.loading;
        downloads += s.loader.downloads;
        diskHits += s.loader.diskHits;
        zoom = std::max(zoom, s.zoom);
    }
    return QStringLiteral("zoom %1   ·   GPU tiles %2   ·   loading %3   ·   disk %4, net %5")
        .arg(zoom).arg(resident).arg(loading).arg(diskHits).arg(downloads);
}

} // namespace mc::layers
