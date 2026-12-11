#pragma once

// mc::data::RasterDataset — read access to a georeferenced raster via GDAL.
//
// GDAL concepts:
//   Dataset        one raster source (file, URL, ...): size, CRS, geotransform
//   Band           one 2D layer of values (a DEM has one, RGB imagery three)
//   GeoTransform   affine pixel -> georeferenced coordinate mapping:
//                    X = c[0] + col * c[1] + row * c[2]
//                    Y = c[3] + col * c[4] + row * c[5]
//                  For north-up rasters c[2] = c[4] = 0, and c[5] is negative
//                  (rows go south). (col, row) = (0, 0) is the top-left
//                  *corner* of the top-left pixel.
//   CRS            the coordinate reference system the geotransform refers to
//                  (e.g. EPSG:4326 = WGS84 longitude/latitude in degrees).
//   NoData         a sentinel value marking missing pixels.
//
// GDAL types stay in the .cpp; this header is GDAL-free.

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

class GDALDataset;   // from gdal_priv.h

namespace mc::data {

// Registers all GDAL drivers. Call once at startup, before opening datasets.
void initGdal();

// Length of one degree of longitude (x) and latitude (y) in meters at the
// given latitude, on the WGS84 ellipsoid. A degree of longitude shrinks with
// cos(latitude); a degree of latitude is slightly longer toward the poles.
struct MetersPerDegree
{
    double longitude;
    double latitude;
};
MetersPerDegree metersPerDegree(double latitudeDegrees);

struct GeoBounds
{
    double minX = 0.0, minY = 0.0, maxX = 0.0, maxY = 0.0;
};

// One band, converted to float. Missing values (NoData) are NaN.
struct FloatRaster
{
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<float> values;   // row-major, row 0 = top (north)
    float minValue = 0.0f;       // over valid (non-NaN) values
    float maxValue = 0.0f;
};

class RasterDataset
{
public:
    // Throws std::runtime_error if GDAL can't open the file.
    explicit RasterDataset(const std::filesystem::path& path);
    ~RasterDataset();

    RasterDataset(RasterDataset&&) noexcept;
    RasterDataset& operator=(RasterDataset&&) noexcept;

    uint32_t width() const;
    uint32_t height() const;
    int bandCount() const;

    std::array<double, 6> geoTransform() const;
    GeoBounds bounds() const;    // in CRS units, from the geotransform (north-up only)
    std::string crsName() const; // e.g. "WGS 84"

    // Geographic CRS: coordinates are angles (degrees of longitude/latitude),
    // not distances. Pixel sizes then have to be converted to meters
    // (see metersPerDegree) before mixing them with heights in meters.
    bool isGeographic() const;

    // Reads band `index` (1-based, as in GDAL) completely as float.
    FloatRaster readBand(int index) const;

    // Logs size, bands, CRS, geotransform and NoData (like a mini gdalinfo).
    void logInfo() const;

private:
    struct Closer
    {
        void operator()(GDALDataset* dataset) const;
    };
    std::unique_ptr<GDALDataset, Closer> m_dataset;
};

} // namespace mc::data
