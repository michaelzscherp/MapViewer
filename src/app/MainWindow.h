#pragma once

// mc::app::MainWindow — the decorated top-level window: menus, layer panel,
// status bar, and the Vulkan RenderWindow as its central widget.
//
// Why the render window is embedded: on Wayland, Qt can only draw window
// decorations (title bar, resize borders) for raster/OpenGL windows, not into
// a Vulkan swapchain — a bare Vulkan QWindow would be frameless. The
// container makes it a child surface of a normal top-level window.
//
// Keyboard input: the embedded window is a *sub-surface* and never gets
// keyboard focus of its own (on Wayland the compositor focuses top-levels
// only; Qt's container doesn't forward key events). So all keyboard commands
// are QActions with application-wide shortcuts, here in the main window —
// focus-independent, and discoverable in the menu.
//
// Owns the map's layers: the render window draws them, the panel edits them.

#include "layers/LayerStack.h"

#include <QMainWindow>

#include <functional>

class QLabel;
class QVulkanInstance;

namespace mc::render {
struct HillshadeStyle;
}

namespace mc::app {

class RenderWindow;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QVulkanInstance& vulkanInstance);
    ~MainWindow() override;

private:
    void createLayers();
    void createActions();
    // Applies `edit` to the hillshading of every terrain layer.
    void editHillshade(const std::function<void(render::HillshadeStyle&)>& edit);

    // Declared before anything that refers to it.
    layers::LayerStack m_layers;
    RenderWindow* m_renderWindow;   // owned by its container widget
    QLabel* m_attribution;          // owned by the status bar
};

} // namespace mc::app
