#include "data/RasterDataset.h"

#include "base/Log.h"

#include <gdal_priv.h>
#include <ogr_spatialref.h>

#include <cmath>
#include <format>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace mc::data {

void initGdal()
{
    GDALAllRegister();
}

MetersPerDegree metersPerDegree(double latitudeDegrees)
{
    // Series expansion of the WGS84 meridian and parallel arc lengths
    // (accurate to centimeters, standard formula from geodesy references).
    const double phi = latitudeDegrees * std::numbers::pi / 180.0;
    return MetersPerDegree{
        .longitude = 111412.84 * std::cos(phi) - 93.5 * std::cos(3.0 * phi) + 0.118 * std::cos(5.0 * phi),
        .latitude = 111132.92 - 559.82 * std::cos(2.0 * phi) + 1.175 * std::cos(4.0 * phi)
                    - 0.0023 * std::cos(6.0 * phi),
    };
}

void RasterDataset::Closer::operator()(GDALDataset* dataset) const
{
    GDALClose(GDALDataset::ToHandle(dataset));
}

RasterDataset::RasterDataset(const std::filesystem::path& path)
{
    // GDAL_OF_RASTER: only raster drivers; GDAL_OF_READONLY: no write access;
    // GDAL_OF_VERBOSE_ERROR: set an error message on failure (silent otherwise).
    GDALDataset* dataset = GDALDataset::Open(path.string().c_str(),
                                             GDAL_OF_RASTER | GDAL_OF_READONLY | GDAL_OF_VERBOSE_ERROR);
    if (!dataset) {
        // GDAL gives no message for a missing file. Explain it here — but only
        // after a failed open: GDAL also opens non-file paths (/vsicurl/...),
        // so checking existence up front would reject valid inputs.
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            throw std::runtime_error(std::format(
                "Raster file not found: {} (resolved to {}, working directory {})", path.string(),
                std::filesystem::absolute(path, ec).string(), std::filesystem::current_path(ec).string()));
        }
        throw std::runtime_error(std::format("GDAL cannot open {}: {}", path.string(), CPLGetLastErrorMsg()));
    }
    m_dataset.reset(dataset);
}

RasterDataset::~RasterDataset() = default;
RasterDataset::RasterDataset(RasterDataset&&) noexcept = default;
RasterDataset& RasterDataset::operator=(RasterDataset&&) noexcept = default;

uint32_t RasterDataset::width() const
{
    return static_cast<uint32_t>(m_dataset->GetRasterXSize());
}

uint32_t RasterDataset::height() const
{
    return static_cast<uint32_t>(m_dataset->GetRasterYSize());
}

int RasterDataset::bandCount() const
{
    return m_dataset->GetRasterCount();
}

std::array<double, 6> RasterDataset::geoTransform() const
{
    std::array<double, 6> transform{};
    if (m_dataset->GetGeoTransform(transform.data()) != CE_None)
        throw std::runtime_error("Raster has no geotransform (not georeferenced)");
    return transform;
}

GeoBounds RasterDataset::bounds() const
{
    const auto t = geoTransform();
    if (t[2] != 0.0 || t[4] != 0.0)
        throw std::runtime_error("Rotated/sheared rasters are not supported");

    // Corners: top-left (col 0, row 0) and bottom-right (col w, row h).
    const double x0 = t[0];
    const double y0 = t[3];
    const double x1 = t[0] + width() * t[1];
    const double y1 = t[3] + height() * t[5];
    return GeoBounds{std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1)};
}

std::string RasterDataset::crsName() const
{
    const OGRSpatialReference* srs = m_dataset->GetSpatialRef();
    return srs && srs->GetName() ? srs->GetName() : "(none)";
}

bool RasterDataset::isGeographic() const
{
    const OGRSpatialReference* srs = m_dataset->GetSpatialRef();
    return srs && srs->IsGeographic();
}

FloatRaster RasterDataset::readBand(int index) const
{
    GDALRasterBand* band = m_dataset->GetRasterBand(index);
    if (!band)
        throw std::runtime_error(std::format("Raster has no band {}", index));

    FloatRaster raster{.width = width(), .height = height()};
    raster.values.resize(size_t(raster.width) * raster.height);

    // RasterIO reads a window and converts to the requested type (here
    // float32) on the fly — whatever the file's storage type is.
    const CPLErr err = band->RasterIO(GF_Read, 0, 0, int(raster.width), int(raster.height),
                                      raster.values.data(), int(raster.width), int(raster.height),
                                      GDT_Float32, /*pixelSpace=*/0, /*lineSpace=*/0);
    if (err != CE_None)
        throw std::runtime_error(std::format("Reading band {} failed: {}", index, CPLGetLastErrorMsg()));

    // NoData -> NaN, so the GPU can recognize it without knowing the sentinel.
    int hasNoData = 0;
    const double noData = band->GetNoDataValue(&hasNoData);
    float minValue = std::numeric_limits<float>::max();
    float maxValue = std::numeric_limits<float>::lowest();
    for (float& v : raster.values) {
        if (hasNoData && v == static_cast<float>(noData))
            v = std::numeric_limits<float>::quiet_NaN();
        if (!std::isnan(v)) {
            minValue = std::min(minValue, v);
            maxValue = std::max(maxValue, v);
        }
    }
    raster.minValue = minValue <= maxValue ? minValue : 0.0f;
    raster.maxValue = minValue <= maxValue ? maxValue : 0.0f;
    return raster;
}

void RasterDataset::logInfo() const
{
    log::info("  size: {} x {} px, {} band(s), driver {}", width(), height(), bandCount(),
              m_dataset->GetDriverName());
    log::info("  CRS: {} ({})", crsName(), isGeographic() ? "geographic, degrees" : "projected");

    const auto t = geoTransform();
    log::info("  origin: ({}, {}), pixel size: ({}, {})", t[0], t[3], t[1], t[5]);

    const GeoBounds b = bounds();
    log::info("  bounds: x [{}, {}], y [{}, {}]", b.minX, b.maxX, b.minY, b.maxY);

    for (int i = 1; i <= bandCount(); ++i) {
        GDALRasterBand* band = m_dataset->GetRasterBand(i);
        int hasNoData = 0;
        const double noData = band->GetNoDataValue(&hasNoData);
        log::info("  band {}: {}, nodata {}", i, GDALGetDataTypeName(band->GetRasterDataType()),
                  hasNoData ? std::format("{}", noData) : std::string("none"));
    }
}

} // namespace mc::data
