#include "layers/TileSource.h"

namespace mc::layers::sources {

TileSource terrarium()
{
    return {
        .id = "terrarium",
        .name = QStringLiteral("Terrain (AWS Terrain Tiles)"),
        .urlTemplate = QStringLiteral("https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png"),
        .maxZoom = 15,
        .content = TileContent::TerrariumElevation,
        .fileExtension = "png",
        .attribution = QStringLiteral("Terrain: Mapzen / AWS Terrain Tiles"),
        .maxDiskCacheBytes = std::uintmax_t{1} << 30,
    };
}

TileSource sentinel2Cloudless()
{
    // License: CC BY-NC-SA 4.0 (non-commercial use with attribution).
    return {
        .id = "s2cloudless-2020",
        .name = QStringLiteral("Satellite (Sentinel-2 cloudless 2020)"),
        .urlTemplate = QStringLiteral(
            "https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless-2020_3857/default/g/{z}/{y}/{x}.jpg"),
        // Sentinel-2 has 10 m pixels ~ zoom 14; deeper levels are only upscaled.
        .maxZoom = 14,
        .content = TileContent::ColorImagery,
        .fileExtension = "jpg",
        .attribution = QStringLiteral("Sentinel-2 cloudless by EOX IT Services GmbH "
                                      "(contains modified Copernicus Sentinel data 2020)"),
        .maxDiskCacheBytes = std::uintmax_t{1} << 30,
    };
}

TileSource blueMarble()
{
    return {
        .id = "gibs-bluemarble",
        .name = QStringLiteral("Blue Marble (NASA)"),
        .urlTemplate = QStringLiteral("https://gibs.earthdata.nasa.gov/wmts/epsg3857/best/"
                                      "BlueMarble_ShadedRelief_Bathymetry/default/"
                                      "GoogleMapsCompatible_Level8/{z}/{y}/{x}.jpeg"),
        .maxZoom = 8,
        .content = TileContent::ColorImagery,
        .fileExtension = "jpg",
        .attribution = QStringLiteral("Blue Marble: NASA GIBS"),
    };
}

TileSource nightLights()
{
    return {
        .id = "gibs-blackmarble-2016",
        .name = QStringLiteral("Night lights (NASA Black Marble 2016)"),
        .urlTemplate = QStringLiteral("https://gibs.earthdata.nasa.gov/wmts/epsg3857/best/"
                                      "VIIRS_Black_Marble/default/2016-01-01/"
                                      "GoogleMapsCompatible_Level8/{z}/{y}/{x}.png"),
        .maxZoom = 8,
        .content = TileContent::ColorImagery,
        .fileExtension = "png",
        .attribution = QStringLiteral("Night lights: NASA GIBS / VIIRS Black Marble"),
    };
}

} // namespace mc::layers::sources
