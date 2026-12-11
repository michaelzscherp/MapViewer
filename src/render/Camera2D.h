#pragma once

// mc::render::Camera2D — pan/zoom camera for a 2D map view.
//
// State: the world point at the viewport center + zoom (pixels per world
// unit). World +Y points up (north); screen +Y points down. All math is in
// double: map coordinates get large (Web Mercator meters reach ~2e7), and
// float would visibly jitter when zoomed in.
//
// The GPU only receives the resulting affine transform (ClipTransform).

#include "base/Geometry.h"

#include <array>
#include <cstddef>

namespace mc::render {

// clip = world * scale + offset (per axis). Matches shaders/lib/camera.slang.
struct ClipTransform
{
    std::array<float, 2> scale;
    std::array<float, 2> offset;
};
// The shader sees this struct with std430 layout: float2 at offsets 0 and 8.
static_assert(sizeof(ClipTransform) == 16);
static_assert(offsetof(ClipTransform, offset) == 8);

class Camera2D
{
public:
    // Viewport size in physical pixels (framebuffer size).
    void setViewportSize(double width, double height);

    void setCenter(Vec2d center) { m_center = center; }
    void setPixelsPerUnit(double pixelsPerUnit);

    Vec2d center() const { return m_center; }
    double pixelsPerUnit() const { return m_pixelsPerUnit; }
    double worldUnitsPerPixel() const { return 1.0 / m_pixelsPerUnit; }

    // The world rectangle currently covered by the viewport.
    Rect2d visibleRect() const;

    // Moves the view so the content follows a mouse drag of (dx, dy) pixels.
    void panByPixels(double dx, double dy);

    // Zooms by `factor` (>1 = zoom in), keeping the world point under the
    // given pixel position fixed — the usual "zoom to cursor" behavior.
    void zoomAt(double pixelX, double pixelY, double factor);

    Vec2d screenToWorld(double pixelX, double pixelY) const;

    // Centers the view on the rectangle and zooms so it fits, leaving
    // `margin` (fraction of the viewport) free around it.
    void fitBounds(const Rect2d& bounds, double margin = 0.05);

    // world -> clip for absolute world coordinates. Fine for small worlds;
    // loses precision with large coordinates (see clipTransform()).
    ClipTransform clipTransform() const;

    // world -> clip for coordinates *relative to center()* ("relative to
    // center" rendering): clip = (world - center) * scale. The subtraction is
    // done by the caller in double, so the GPU only sees small numbers.
    std::array<float, 2> relativeClipScale() const;

private:
    Vec2d m_center;
    double m_pixelsPerUnit = 300.0;
    double m_viewportWidth = 1.0;
    double m_viewportHeight = 1.0;
};

} // namespace mc::render
