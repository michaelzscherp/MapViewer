#pragma once

// Colormaps: value in [0, 1] -> color, baked into a small lookup table (LUT)
// that is uploaded as a 256x1 texture. The shader then maps a value to a color
// with one texture fetch, and swapping colormaps = swapping a texture.

#include <array>
#include <cstdint>
#include <vector>

namespace mc::render {

struct ColorStop
{
    float position;                  // 0..1
    std::array<uint8_t, 3> color;    // sRGB
};

// Linearly interpolates between stops into `size` RGBA8 (sRGB) entries.
// Stops must be sorted by position and cover 0 and 1.
std::vector<std::array<uint8_t, 4>> bakeColormap(const std::vector<ColorStop>& stops, uint32_t size = 256);

// Hypsometric tints for elevation: lowland green -> tan -> brown -> rock -> snow.
std::vector<ColorStop> terrainColormap();

// Global elevation incl. bathymetry for the value range [minMeters, maxMeters]
// (min < 0 < max): ocean blues below sea level, a hard coastline at 0 m, land
// tints above. Stops are defined in meters and normalized to the range.
std::vector<ColorStop> elevationColormap(float minMeters, float maxMeters);

} // namespace mc::render
