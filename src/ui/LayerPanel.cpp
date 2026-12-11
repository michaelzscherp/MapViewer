#include "ui/LayerPanel.h"

#include "layers/LayerStack.h"
#include "render/BlendMode.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include <cmath>

namespace mc::ui {

namespace {

using Kind = render::LayerDraw::Kind;
using ElevationMode = render::ElevationStyle::Mode;

// Modes offered per layer kind. Imagery: Multiply2x is left out — it ignores
// alpha, so the opacity slider would do nothing.
constexpr render::BlendMode kImageryBlendModes[] = {render::BlendMode::Normal, render::BlendMode::Additive};
constexpr ElevationMode kElevationModes[] = {ElevationMode::Colored, ElevationMode::HillshadeOnly};

QString displayName(render::BlendMode mode)
{
    switch (mode) {
    case render::BlendMode::Normal:     return QObject::tr("Normal");
    case render::BlendMode::Additive:   return QObject::tr("Additive (light)");
    case render::BlendMode::Multiply2x: return QObject::tr("Multiply");
    }
    return {};
}

QString displayName(ElevationMode mode)
{
    switch (mode) {
    case ElevationMode::Colored:       return QObject::tr("Colored relief");
    case ElevationMode::HillshadeOnly: return QObject::tr("Shading only");
    }
    return {};
}

} // namespace

LayerPanel::LayerPanel(layers::LayerStack& layers, QWidget* parent)
    : QDockWidget(tr("Layers"), parent)
{
    setObjectName("LayerPanel");
    setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

    auto* content = new QWidget(this);
    auto* column = new QVBoxLayout(content);
    // Top of the stack first: what you see on top is listed on top.
    for (std::size_t i = layers.size(); i-- > 0;) {
        if (i + 1 < layers.size()) {
            auto* line = new QFrame(content);
            line->setFrameShape(QFrame::HLine);
            line->setFrameShadow(QFrame::Sunken);
            column->addWidget(line);
        }
        column->addWidget(createRow(layers.layer(i)));
    }
    column->addStretch();
    setWidget(content);

    connect(&layers, &layers::LayerStack::changed, this, &LayerPanel::refresh);
    refresh();
}

QWidget* LayerPanel::createRow(layers::TileLayer& layer)
{
    auto* box = new QWidget(this);
    auto* form = new QFormLayout(box);
    form->setContentsMargins(0, 0, 0, 0);

    Row row{
        .layer = &layer,
        .visible = new QCheckBox(layer.source().name, box),
        .opacity = new QSlider(Qt::Horizontal, box),
        .mode = new QComboBox(box),
    };
    QFont bold = row.visible->font();
    bold.setBold(true);
    row.visible->setFont(bold);
    row.opacity->setRange(0, 100);

    form->addRow(row.visible);
    form->addRow(tr("Opacity"), row.opacity);
    form->addRow(layer.kind() == Kind::Elevation ? tr("Style") : tr("Blend"), row.mode);

    connect(row.visible, &QCheckBox::toggled, &layer, &layers::TileLayer::setVisible);
    connect(row.opacity, &QSlider::valueChanged, &layer,
            [&layer](int value) { layer.setOpacity(static_cast<float>(value) / 100.0f); });

    if (layer.kind() == Kind::Elevation) {
        for (ElevationMode mode : kElevationModes)
            row.mode->addItem(displayName(mode), static_cast<int>(mode));
        connect(row.mode, &QComboBox::activated, &layer, [&layer, combo = row.mode](int index) {
            render::ElevationStyle style = layer.elevationStyle();
            style.mode = static_cast<ElevationMode>(combo->itemData(index).toInt());
            layer.setElevationStyle(style);
        });
    } else {
        for (render::BlendMode mode : kImageryBlendModes)
            row.mode->addItem(displayName(mode), static_cast<int>(mode));
        connect(row.mode, &QComboBox::activated, &layer, [&layer, combo = row.mode](int index) {
            render::ImageryStyle style = layer.imageryStyle();
            style.blend = static_cast<render::BlendMode>(combo->itemData(index).toInt());
            layer.setImageryStyle(style);
        });
    }

    m_rows.push_back(row);
    return box;
}

void LayerPanel::refresh()
{
    for (const Row& row : m_rows) {
        // Blockers: setting a widget's value must not echo back as an edit.
        const QSignalBlocker b1(row.visible), b2(row.opacity), b3(row.mode);
        const layers::TileLayer& layer = *row.layer;
        row.visible->setChecked(layer.visible());
        row.opacity->setValue(static_cast<int>(std::lround(layer.opacity() * 100.0f)));
        const int mode = layer.kind() == Kind::Elevation ? static_cast<int>(layer.elevationStyle().mode)
                                                         : static_cast<int>(layer.imageryStyle().blend);
        row.mode->setCurrentIndex(row.mode->findData(mode));
        row.opacity->setEnabled(layer.visible());
        row.mode->setEnabled(layer.visible());
    }
}

} // namespace mc::ui
