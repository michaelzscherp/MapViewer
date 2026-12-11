#pragma once

// Decoding "terrarium" elevation tiles (Mapzen / AWS Terrain Tiles).
//
// The tiles are ordinary RGB PNGs; the color channels pack a height in meters
// with 1/256 m precision:
//
//   height = R * 256 + G + B / 256 - 32768
//
// (R, G = integer meters offset by 32768, B = fraction). PNG is lossless, so
// this survives the image format; it would *not* survive JPEG or texture
// filtering of the RGB image — hence decoding to float before uploading.
//
// Pure byte crunching: the PNG itself is decoded by the caller (QImage, GDAL...).

#include "data/RasterDataset.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace mc::data {

// `pixels`: height rows of `bytesPerRow` bytes, each pixel 4 bytes (R, G, B, X).
FloatRaster decodeTerrarium(std::span<const uint8_t> pixels, uint32_t width, uint32_t height,
                            std::size_t bytesPerRow);

} // namespace mc::data
