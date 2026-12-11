#pragma once

// Where a tile goes on screen, as push constants — the C++ side of
// shaders/lib/tile.slang (TileGeometry). Shared by all tile passes.

#include "base/Geometry.h"
#include "render/Camera2D.h"

#include <array>
#include <cstddef>

namespace mc::render {

struct TileGeometry
{
    std::array<float, 2> clipScale;   // offset 0
    std::array<float, 2> origin;      // offset 8: north-west corner relative to the camera center
    std::array<float, 2> size;        // offset 16
};
static_assert(sizeof(TileGeometry) == 24);
static_assert(offsetof(TileGeometry, origin) == 8);
static_assert(offsetof(TileGeometry, size) == 16);

// The key step of relative-to-center rendering: subtract the camera center
// in double, *then* convert to float. Visible tiles match the view's zoom
// level, so their corners are within a few screen widths of the center:
// small values, precise in float. (Caveat for later: drawing a coarse parent
// tile as a fallback must use a clipped quad, not its huge full extent.)
inline TileGeometry tileGeometry(const Camera2D& camera, const Rect2d& bounds)
{
    const Vec2d center = camera.center();
    return TileGeometry{
        .clipScale = camera.relativeClipScale(),
        .origin = {static_cast<float>(bounds.min.x - center.x), static_cast<float>(bounds.max.y - center.y)},
        .size = {static_cast<float>(bounds.width()), static_cast<float>(bounds.height())},
    };
}

} // namespace mc::render
