#pragma once

// Small 2D geometry types in double precision, shared by all layers.
//
// Double because map coordinates are large: Web Mercator meters reach ~2e7,
// where a float can only resolve steps of ~2 m. Everything on the CPU stays
// double; only small, camera-relative values are converted to float for the GPU.

#include <algorithm>

namespace mc {

struct Vec2d
{
    double x = 0.0;
    double y = 0.0;
};

// Axis-aligned rectangle; min = bottom-left, max = top-right (y up).
struct Rect2d
{
    Vec2d min;
    Vec2d max;

    double width() const { return max.x - min.x; }
    double height() const { return max.y - min.y; }
    Vec2d center() const { return {0.5 * (min.x + max.x), 0.5 * (min.y + max.y)}; }

    bool intersects(const Rect2d& other) const
    {
        return min.x < other.max.x && other.min.x < max.x
            && min.y < other.max.y && other.min.y < max.y;
    }

    Rect2d intersection(const Rect2d& other) const
    {
        return {{std::max(min.x, other.min.x), std::max(min.y, other.min.y)},
                {std::min(max.x, other.max.x), std::min(max.y, other.max.y)}};
    }
};

} // namespace mc
