#pragma once

// mc::layers::LayerStack — the map's layers, ordered bottom to top, and what
// the renderer gets from them each frame.
//
// Owns the layers; the UI (layer panel, menu actions) edits them through
// layer(i), the render window asks for the frame's draws via update().
// Drawing order = stack order: layer 0 first, each later layer blended over
// what is below it with its blend mode and opacity.

#include "layers/TileLayer.h"
#include "render/Camera2D.h"
#include "render/LayerDraw.h"

#include <QObject>
#include <QString>

#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace mc::render {
class Renderer;
}

namespace mc::layers {

class LayerStack : public QObject
{
    Q_OBJECT

public:
    explicit LayerStack(QObject* parent = nullptr);
    ~LayerStack() override;

    // Adds on top. Returns the layer, for setting its initial style.
    TileLayer& add(std::unique_ptr<TileLayer> layer);

    std::size_t size() const { return m_layers.size(); }
    TileLayer& layer(std::size_t index) { return *m_layers.at(index); }
    const TileLayer& layer(std::size_t index) const { return *m_layers.at(index); }

    void setRenderer(render::Renderer* renderer);

    // Updates every visible layer (tile selection, loading, LRU) and returns
    // their draws, bottom to top. Valid until the next call.
    std::span<const render::LayerDraw> update(const render::Camera2D& camera);

    // Credits of the visible layers, one line ("A · B · C").
    QString attribution() const;

    // Short summary of tile activity over all layers, for the status bar.
    QString statusText() const;

signals:
    // Some layer's visibility, opacity or style changed.
    void changed();

private:
    std::vector<std::unique_ptr<TileLayer>> m_layers;   // bottom -> top
    std::vector<render::LayerDraw> m_draws;
};

} // namespace mc::layers
