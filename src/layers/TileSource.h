#pragma once

// mc::layers::TileSource — where a tiled layer's data comes from and what it
// contains. Plain description; TileLoader does the fetching and decoding.
//
// All sources here are XYZ tiles in Web Mercator (the map's projection), so
// no reprojection is needed. Placeholders: {z}, {x} (column), {y} (row from
// the north). WMTS services (NASA GIBS, EOX) order them z/y/x in the URL.

#include <QString>

#include <cstdint>
#include <string>

namespace mc::layers {

enum class TileContent
{
    TerrariumElevation,   // RGB-packed heights (see data/Terrarium.h) -> float texture
    ColorImagery,         // ordinary RGB(A) images -> sRGB texture
};

struct TileSource
{
    std::string id;              // stable, file-system safe: disk cache folder
    QString name;                // shown in the UI
    QString urlTemplate;
    uint32_t maxZoom = 0;        // deepest level the server provides
    TileContent content = TileContent::ColorImagery;
    std::string fileExtension;   // of the cached files ("png", "jpg")
    QString attribution;         // required by most licenses; shown on the map
    std::uintmax_t maxDiskCacheBytes = std::uintmax_t{512} << 20;
};

// Built-in sources (all free, no API key).
namespace sources {

TileSource terrarium();            // AWS Terrain Tiles, elevation z0-15
TileSource sentinel2Cloudless();   // EOX Sentinel-2 cloudless 2020, ~10 m, z0-14
TileSource blueMarble();           // NASA Blue Marble (shaded relief + bathymetry), z0-8
TileSource nightLights();          // NASA VIIRS Black Marble 2016, z0-8

} // namespace sources

} // namespace mc::layers
