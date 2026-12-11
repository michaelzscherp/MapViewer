#pragma once

// mc::ui::LayerPanel — dock widget listing the map's layers, top of the stack
// first (as in GIS apps): per layer a visibility checkbox, an opacity slider
// and how it is combined with the layers below (blend mode for imagery,
// colored/shading-only for terrain).
//
// A thin view: edits go straight to the TileLayer; when a layer changes from
// elsewhere (e.g. a menu shortcut) the panel re-reads it.

#include <QDockWidget>

#include <vector>

class QCheckBox;
class QComboBox;
class QSlider;

namespace mc::layers {
class LayerStack;
class TileLayer;
}

namespace mc::ui {

class LayerPanel : public QDockWidget
{
    Q_OBJECT

public:
    explicit LayerPanel(layers::LayerStack& layers, QWidget* parent = nullptr);

private:
    struct Row
    {
        layers::TileLayer* layer;
        QCheckBox* visible;
        QSlider* opacity;
        QComboBox* mode;
    };

    QWidget* createRow(layers::TileLayer& layer);
    void refresh();   // widgets <- layers

    std::vector<Row> m_rows;
};

} // namespace mc::ui
