#include "app/MainWindow.h"

#include "app/RenderWindow.h"
#include "layers/TileSource.h"
#include "ui/LayerPanel.h"

#include <QAction>
#include <QKeySequence>
#include <QLabel>
#include <QMenuBar>
#include <QStandardPaths>
#include <QStatusBar>

#include <algorithm>
#include <filesystem>
#include <memory>

namespace mc::app {

namespace {

std::filesystem::path tileCacheRoot()
{
    // Linux: ~/.cache/MapCreator/tiles/<source id> (from the application name).
    return std::filesystem::path(QStandardPaths::writableLocation(QStandardPaths::CacheLocation).toStdString())
         / "tiles";
}

} // namespace

MainWindow::MainWindow(QVulkanInstance& vulkanInstance)
{
    setWindowTitle("MapCreator");
    createLayers();

    m_renderWindow = new RenderWindow(vulkanInstance, m_layers);
    // createWindowContainer() takes ownership of the render window; the
    // container is owned by this main window (central widget).
    QWidget* container = QWidget::createWindowContainer(m_renderWindow, this);
    setCentralWidget(container);

    addDockWidget(Qt::LeftDockWidgetArea, new ui::LayerPanel(m_layers, this));

    // Data credits must stay visible while the data is shown (a condition
    // of most free tile services): a permanent label at the right.
    m_attribution = new QLabel(this);
    statusBar()->addPermanentWidget(m_attribution);
    const auto updateAttribution = [this] { m_attribution->setText(m_layers.attribution()); };
    connect(&m_layers, &layers::LayerStack::changed, this, updateAttribution);
    updateAttribution();

    connect(m_renderWindow, &RenderWindow::statusChanged, this,
            [this](const QString& status) { statusBar()->showMessage(status); });

    createActions();
    resize(1440, 900);
}

MainWindow::~MainWindow()
{
    // Child widgets are deleted by ~QObject, i.e. *after* our members. The
    // render window (its renderer holds the layers' textures) must go
    // first, while m_layers still exists.
    delete takeCentralWidget();
}

void MainWindow::createLayers()
{
    const std::filesystem::path cacheRoot = tileCacheRoot();
    const auto add = [&](layers::TileSource source) -> layers::TileLayer& {
        return m_layers.add(std::make_unique<layers::TileLayer>(std::move(source), cacheRoot));
    };

    // Bottom -> top. The default view: satellite imagery with terrain
    // shading on top — relief makes flat imagery look three-dimensional.
    add(layers::sources::sentinel2Cloudless());

    add(layers::sources::blueMarble()).setVisible(false);

    layers::TileLayer& terrain = add(layers::sources::terrarium());
    render::ElevationStyle relief;
    relief.mode = render::ElevationStyle::Mode::HillshadeOnly;
    terrain.setElevationStyle(relief);

    layers::TileLayer& lights = add(layers::sources::nightLights());
    lights.setImageryStyle({.blend = render::BlendMode::Additive});
    lights.setOpacity(0.8f);
    lights.setVisible(false);
}

void MainWindow::editHillshade(const std::function<void(render::HillshadeStyle&)>& edit)
{
    for (std::size_t i = 0; i < m_layers.size(); ++i) {
        layers::TileLayer& layer = m_layers.layer(i);
        if (layer.kind() != render::LayerDraw::Kind::Elevation)
            continue;
        render::ElevationStyle style = layer.elevationStyle();
        edit(style.hillshade);
        layer.setElevationStyle(style);
    }
}

void MainWindow::createActions()
{
    QMenu* view = menuBar()->addMenu(tr("&View"));

    // ApplicationShortcut: triggers whatever window/widget has focus — also
    // on X11, where the embedded render window *can* become the focus window
    // and the main window's own (WindowShortcut) shortcuts would not fire.
    const auto addAction = [&](const QString& text, const QKeySequence& key) {
        QAction* action = view->addAction(text);
        action->setShortcut(key);
        action->setShortcutContext(Qt::ApplicationShortcut);
        return action;
    };

    QAction* hillshade = addAction(tr("&Hillshading"), QKeySequence(Qt::Key_H));
    hillshade->setCheckable(true);
    hillshade->setChecked(true);
    connect(hillshade, &QAction::toggled, this,
            [this](bool on) { editHillshade([on](render::HillshadeStyle& s) { s.enabled = on; }); });

    const auto scaleExaggeration = [this](float factor) {
        editHillshade([factor](render::HillshadeStyle& s) {
            s.verticalExaggeration = std::clamp(s.verticalExaggeration * factor, 1.0f, 256.0f);
        });
    };
    connect(addAction(tr("&More Exaggeration"), QKeySequence(Qt::Key_BracketRight)), &QAction::triggered,
            this, [scaleExaggeration] { scaleExaggeration(2.0f); });
    connect(addAction(tr("&Less Exaggeration"), QKeySequence(Qt::Key_BracketLeft)), &QAction::triggered,
            this, [scaleExaggeration] { scaleExaggeration(0.5f); });
}

} // namespace mc::app
