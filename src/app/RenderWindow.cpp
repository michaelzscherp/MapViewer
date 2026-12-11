#include "app/RenderWindow.h"

#include "base/Log.h"
#include "render/RenderRequirements.h"

#include <QCoreApplication>
#include <QEvent>
#include <QMouseEvent>
#include <QPlatformSurfaceEvent>
#include <QVulkanInstance>
#include <QWheelEvent>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>

namespace mc::app {

RenderWindow::RenderWindow(QVulkanInstance& vulkanInstance, layers::LayerStack& layers)
    : m_layers(layers)
{
    setSurfaceType(QSurface::VulkanSurface);
    setVulkanInstance(&vulkanInstance);
    setTitle("MapCreator");
}

RenderWindow::~RenderWindow()
{
    releaseVulkan();
}

bool RenderWindow::event(QEvent* event)
{
    switch (event->type()) {
    case QEvent::UpdateRequest:
        renderFrame();
        return true;

    case QEvent::PlatformSurface:
        // Qt destroys the native window — and with it our VkSurfaceKHR — when
        // the window is closed or the app quits, long before this object dies.
        // The swapchain must be destroyed before its surface.
        if (static_cast<QPlatformSurfaceEvent*>(event)->surfaceEventType()
            == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed) {
            releaseVulkan();
        }
        break;

    default:
        break;
    }
    return QWindow::event(event);
}

void RenderWindow::exposeEvent(QExposeEvent* /*event*/)
{
    if (!isExposed())
        return;
    if (!m_device)
        initVulkan();
    requestUpdate();
}

void RenderWindow::resizeEvent(QResizeEvent* /*event*/)
{
    const VkExtent2D extent = framebufferExtent();
    m_camera.setViewportSize(extent.width, extent.height);
    if (m_renderer)
        m_renderer->setFramebufferExtent(extent);
}

// --- Mouse input: left drag pans, wheel zooms at the cursor ------------------
// Qt reports positions in logical (device-independent) pixels; the camera works
// in physical framebuffer pixels, hence the devicePixelRatio() scaling.

void RenderWindow::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
        m_lastMousePos = event->position();
}

void RenderWindow::mouseMoveEvent(QMouseEvent* event)
{
    // QWindow gets move events without a pressed button too (unlike QWidget,
    // there is no "mouse tracking" switch).
    m_cursorPos = event->position() * devicePixelRatio();
    if (!(event->buttons() & Qt::LeftButton))
        return;
    const QPointF delta = (event->position() - m_lastMousePos) * devicePixelRatio();
    m_lastMousePos = event->position();
    m_camera.panByPixels(delta.x(), delta.y());
}

void RenderWindow::wheelEvent(QWheelEvent* event)
{
    // angleDelta: 120 units = one notch of a standard mouse wheel.
    // Touchpads send smaller steps, which become proportionally smaller zooms.
    const double notches = event->angleDelta().y() / 120.0;
    const QPointF pos = event->position() * devicePixelRatio();
    m_camera.zoomAt(pos.x(), pos.y(), std::pow(1.2, notches));
}

void RenderWindow::releaseVulkan()
{
    // Order matters: the renderer (waits for the GPU, destroys the swapchain)
    // before the device it was created from.
    m_layers.setRenderer(nullptr);   // its textures die with the renderer
    m_renderer.reset();
    m_device.reset();
    m_surface = VK_NULL_HANDLE;
}

VkExtent2D RenderWindow::framebufferExtent() const
{
    // size() is in device-independent pixels; HiDPI screens need the scale factor.
    const qreal dpr = devicePixelRatio();
    return VkExtent2D{
        static_cast<uint32_t>(std::lround(width() * dpr)),
        static_cast<uint32_t>(std::lround(height() * dpr)),
    };
}

void RenderWindow::initVulkan()
{
    // Exceptions must not propagate through Qt's event loop, so this is the
    // boundary where Vulkan errors are turned into an application exit.
    try {
        m_surface = QVulkanInstance::surfaceForWindow(this);
        if (m_surface == VK_NULL_HANDLE)
            throw std::runtime_error("Failed to get a Vulkan surface for the window");

        const vk::DeviceRequirements requirements = render::deviceRequirements(m_surface);
        const vk::PhysicalDevice physicalDevice =
            vk::selectPhysicalDevice(vulkanInstance()->vkInstance(), requirements);

        m_device = std::make_unique<vk::Device>(physicalDevice, requirements);
        // Compiled shaders are placed next to the executable (see shaders/CMakeLists.txt).
        const std::filesystem::path shaderDir =
            QCoreApplication::applicationDirPath().toStdString() + "/shaders";
        m_renderer = std::make_unique<render::Renderer>(*m_device, m_surface, framebufferExtent(),
                                                        shaderDir);
        m_layers.setRenderer(m_renderer.get());

        // Start with the whole world in view.
        const VkExtent2D extent = framebufferExtent();
        m_camera.setViewportSize(extent.width, extent.height);
        m_camera.fitBounds(m_projection.worldBounds(), 0.02);
        m_fpsTimer.start();
    } catch (const std::exception& e) {
        log::error("Vulkan initialization failed: {}", e.what());
        QCoreApplication::exit(EXIT_FAILURE);
    }
}

void RenderWindow::renderFrame()
{
    if (!m_renderer || !isExposed())
        return;   // stop the loop; the next expose event restarts it

    try {
        m_renderer->drawFrame(m_camera, m_layers.update(m_camera));
    } catch (const std::exception& e) {
        log::error("Rendering failed: {}", e.what());
        QCoreApplication::exit(EXIT_FAILURE);
        return;
    }

    updateStatus();

    ++m_fpsFrames;
    if (m_fpsTimer.elapsed() >= 2000) {
        log::debug("{:.1f} fps", m_fpsFrames * 1000.0 / m_fpsTimer.restart());
        m_fpsFrames = 0;
    }

    requestUpdate();   // render continuously, paced by the display
}

void RenderWindow::updateStatus()
{
    const Vec2d world = m_camera.screenToWorld(m_cursorPos.x(), m_cursorPos.y());
    const Rect2d bounds = m_projection.worldBounds();
    const bool onMap = world.x >= bounds.min.x && world.x <= bounds.max.x
                    && world.y >= bounds.min.y && world.y <= bounds.max.y;

    QString position = QStringLiteral("—");
    if (onMap) {
        const geo::LonLat ll = m_projection.inverse(world);
        position = QStringLiteral("%1° %2, %3° %4")
                       .arg(std::abs(ll.latDeg), 0, 'f', 4).arg(ll.latDeg >= 0 ? 'N' : 'S')
                       .arg(std::abs(ll.lonDeg), 0, 'f', 4).arg(ll.lonDeg >= 0 ? 'E' : 'W');
    }

    // Ground resolution at the view center: world units per pixel times the
    // projection's scale (Mercator: 1 world meter = cos(lat) ground meters).
    const double metersPerPixel =
        m_camera.worldUnitsPerPixel() * m_projection.groundMetersPerUnit(m_camera.center());

    const QString status = QStringLiteral("%1   ·   %2 m/px   ·   %3   ·   %4")
                               .arg(position).arg(metersPerPixel, 0, 'g', 3)
                               .arg(QString::fromUtf8(m_projection.name()))
                               .arg(m_layers.statusText());
    if (status != m_status) {
        m_status = status;
        emit statusChanged(m_status);
    }
}

} // namespace mc::app
