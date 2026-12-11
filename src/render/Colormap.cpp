#include "render/Colormap.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace mc::render {

std::vector<std::array<uint8_t, 4>> bakeColormap(const std::vector<ColorStop>& stops, uint32_t size)
{
    if (stops.size() < 2 || stops.front().position != 0.0f || stops.back().position != 1.0f)
        throw std::invalid_argument("bakeColormap: stops must start at 0 and end at 1");

    std::vector<std::array<uint8_t, 4>> lut(size);
    for (uint32_t i = 0; i < size; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(size - 1);

        // First stop at or after t (upper end of the interval).
        auto upper = std::ranges::lower_bound(stops, t, {}, &ColorStop::position);
        if (upper == stops.begin())
            ++upper;
        const ColorStop& a = *(upper - 1);
        const ColorStop& b = *upper;
        const float f = (t - a.position) / (b.position - a.position);

        // Interpolated in sRGB space — simple; perceptually not perfect, but
        // fine for hand-picked stops.
        for (int c = 0; c < 3; ++c)
            lut[i][c] = static_cast<uint8_t>(std::lround(a.color[c] + f * (b.color[c] - a.color[c])));
        lut[i][3] = 255;
    }
    return lut;
}

std::vector<ColorStop> terrainColormap()
{
    return {
        {0.00f, {52, 105, 62}},    // lowland green
        {0.15f, {110, 150, 80}},
        {0.35f, {200, 190, 125}},  // tan
        {0.55f, {150, 110, 75}},   // brown
        {0.75f, {135, 130, 125}},  // rock
        {0.90f, {220, 220, 220}},
        {1.00f, {255, 255, 255}},  // snow
    };
}

std::vector<ColorStop> elevationColormap(float minMeters, float maxMeters)
{
    if (!(minMeters < 0.0f && maxMeters > 0.0f))
        throw std::invalid_argument("elevationColormap: range must contain sea level");

    const struct
    {
        float meters;
        std::array<uint8_t, 3> color;
    } stops[] = {
        {minMeters, {8, 20, 60}},      // deep sea
        {-4000.0f, {20, 60, 130}},
        {-200.0f, {60, 120, 190}},     // continental shelf
        {-1.0f, {140, 190, 225}},      // shallow water
        {0.0f, {60, 110, 65}},         // coastline: hard step blue -> green
        {300.0f, {110, 150, 80}},
        {1000.0f, {200, 190, 125}},    // tan
        {2000.0f, {150, 110, 75}},     // brown
        {3500.0f, {135, 130, 125}},    // rock
        {5000.0f, {225, 225, 225}},
        {maxMeters, {255, 255, 255}},  // snow
    };

    std::vector<ColorStop> result;
    for (const auto& stop : stops) {
        if (stop.meters < minMeters || stop.meters > maxMeters)
            continue;
        result.push_back({(stop.meters - minMeters) / (maxMeters - minMeters), stop.color});
    }
    result.front().position = 0.0f;   // exact ends, despite float rounding
    result.back().position = 1.0f;
    return result;
}

} // namespace mc::render
