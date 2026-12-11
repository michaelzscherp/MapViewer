#pragma once

// mc::app::RenderWindow — the QWindow we render into.
//
// Qt's part: the native window, its VkSurfaceKHR, input and resize events.
// Our part: everything Vulkan, created once the window is first exposed (the
// surface only exists after the native window does).
//
// Frame loop: requestUpdate() asks Qt for an UpdateRequest event, which Qt
// delivers in sync with the display (on Wayland via frame callbacks). Each
// UpdateRequest draws one frame and requests the next.
//
// Lifetime: the surface belongs to Qt and is destroyed together with the
// native window — on close/quit, possibly long before this object. Qt announces
// that with QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed, where we release
// all Vulkan objects (releaseVulkan). A later expose re-initializes them.

#include "geo/Projection.h"
#include "layers/LayerStack.h"
#include "render/Camera2D.h"
#include "render/Renderer.h"
#include "vk/Device.h"

#include <QElapsedTimer>
#include <QPointF>
#include <QString>
#include <QWindow>

#include <memory>

class QVulkanInstance;

namespace mc::app {

class RenderWindow : public QWindow
{
    Q_OBJECT

public:
    // Draws `layers` (owned by the caller, must outlive this window's
    // Vulkan objects — they hold the renderer's tile textures).
    RenderWindow(QVulkanInstance& vulkanInstance, layers::LayerStack& layers);
    ~RenderWindow() override;

signals:
    // Human-readable view state (cursor position, zoom level, ...), emitted
    // when it changes — e.g. for a status bar.
    void statusChanged(const QString& status);

protected:
    bool event(QEvent* event) override;
    void exposeEvent(QExposeEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void initVulkan();
    void releaseVulkan();
    void renderFrame();
    void updateStatus();
    VkExtent2D framebufferExtent() const;   // window size in physical pixels

    VkSurfaceKHR m_surface = VK_NULL_HANDLE;   // owned by Qt
    std::unique_ptr<vk::Device> m_device;
    std::unique_ptr<render::Renderer> m_renderer;

    // View state lives here (not in the renderer): it survives renderer
    // re-creation and is driven by Qt input. The renderer just draws it.
    render::Camera2D m_camera;
    QPointF m_lastMousePos;   // logical pixels, for drag deltas
    QPointF m_cursorPos;      // physical pixels, for the status display

    // The map: world plane = Web Mercator, tiled as the XYZ pyramid.
    geo::WebMercator m_projection;
    layers::LayerStack& m_layers;
    QString m_status;

    // Simple frame rate log, to see the frame pacing.
    QElapsedTimer m_fpsTimer;
    int m_fpsFrames = 0;
};

} // namespace mc::app
