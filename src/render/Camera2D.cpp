#include "render/Camera2D.h"

#include <algorithm>

namespace mc::render {

namespace {

// Zoom limits keep the math well-conditioned (no division by ~0, no overflow).
constexpr double kMinPixelsPerUnit = 1e-9;
constexpr double kMaxPixelsPerUnit = 1e9;

} // namespace

void Camera2D::setViewportSize(double width, double height)
{
    m_viewportWidth = std::max(width, 1.0);
    m_viewportHeight = std::max(height, 1.0);
}

void Camera2D::setPixelsPerUnit(double pixelsPerUnit)
{
    m_pixelsPerUnit = std::clamp(pixelsPerUnit, kMinPixelsPerUnit, kMaxPixelsPerUnit);
}

void Camera2D::panByPixels(double dx, double dy)
{
    // Dragging right moves the content right = the center moves left.
    // Screen y is flipped relative to world y.
    m_center.x -= dx / m_pixelsPerUnit;
    m_center.y += dy / m_pixelsPerUnit;
}

void Camera2D::zoomAt(double pixelX, double pixelY, double factor)
{
    const Vec2d before = screenToWorld(pixelX, pixelY);
    setPixelsPerUnit(m_pixelsPerUnit * factor);
    const Vec2d after = screenToWorld(pixelX, pixelY);

    // Shift the center so the world point under the cursor stays put.
    m_center.x += before.x - after.x;
    m_center.y += before.y - after.y;
}

Vec2d Camera2D::screenToWorld(double pixelX, double pixelY) const
{
    return Vec2d{
        m_center.x + (pixelX - 0.5 * m_viewportWidth) / m_pixelsPerUnit,
        m_center.y - (pixelY - 0.5 * m_viewportHeight) / m_pixelsPerUnit,
    };
}

Rect2d Camera2D::visibleRect() const
{
    const double halfWidth = 0.5 * m_viewportWidth / m_pixelsPerUnit;
    const double halfHeight = 0.5 * m_viewportHeight / m_pixelsPerUnit;
    return Rect2d{{m_center.x - halfWidth, m_center.y - halfHeight},
                  {m_center.x + halfWidth, m_center.y + halfHeight}};
}

void Camera2D::fitBounds(const Rect2d& bounds, double margin)
{
    m_center = bounds.center();
    const double width = std::max(bounds.width(), 1e-12);
    const double height = std::max(bounds.height(), 1e-12);
    const double usable = 1.0 - 2.0 * margin;
    setPixelsPerUnit(usable * std::min(m_viewportWidth / width, m_viewportHeight / height));
}

ClipTransform Camera2D::clipTransform() const
{
    // Clip space spans [-1, 1] across the viewport, i.e. 2 units per
    // viewport size; +y down in Vulkan, so y is negated (world +y = up).
    //   clip.x =  (world.x - center.x) * 2 * ppu / width
    //   clip.y = -(world.y - center.y) * 2 * ppu / height
    const double sx = 2.0 * m_pixelsPerUnit / m_viewportWidth;
    const double sy = -2.0 * m_pixelsPerUnit / m_viewportHeight;

    // Precision note: the GPU computes world * scale + offset in float. With
    // large world coordinates both terms get big and nearly cancel: in Web
    // Mercator (|x| up to 2e7 m) a float resolves ~2 m steps, so at street
    // level the map would jitter. Map tiles therefore use relativeClipScale().
    return ClipTransform{
        .scale = {static_cast<float>(sx), static_cast<float>(sy)},
        .offset = {static_cast<float>(-m_center.x * sx), static_cast<float>(-m_center.y * sy)},
    };
}

} // namespace mc::render

namespace mc::render {

std::array<float, 2> Camera2D::relativeClipScale() const
{
    // Same scale as clipTransform(); the offset is zero because the input is
    // already relative to the center.
    return {static_cast<float>(2.0 * m_pixelsPerUnit / m_viewportWidth),
            static_cast<float>(-2.0 * m_pixelsPerUnit / m_viewportHeight)};
}

} // namespace mc::render
