#include "data/Terrarium.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace mc::data {

FloatRaster decodeTerrarium(std::span<const uint8_t> pixels, uint32_t width, uint32_t height,
                            std::size_t bytesPerRow)
{
    if (bytesPerRow < std::size_t{width} * 4 || pixels.size() < bytesPerRow * height)
        throw std::invalid_argument("decodeTerrarium: pixel buffer too small");

    FloatRaster raster{
        .width = width,
        .height = height,
        .values = std::vector<float>(std::size_t{width} * height),
        .minValue = std::numeric_limits<float>::max(),
        .maxValue = std::numeric_limits<float>::lowest(),
    };

    for (uint32_t row = 0; row < height; ++row) {
        const uint8_t* src = pixels.data() + row * bytesPerRow;
        float* dst = raster.values.data() + std::size_t{row} * width;
        for (uint32_t col = 0; col < width; ++col, src += 4) {
            const float h = src[0] * 256.0f + src[1] + src[2] / 256.0f - 32768.0f;
            dst[col] = h;
            raster.minValue = std::min(raster.minValue, h);
            raster.maxValue = std::max(raster.maxValue, h);
        }
    }
    return raster;
}

} // namespace mc::data
