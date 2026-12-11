#include "geo/Projection.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mc::geo {

namespace {

constexpr double kDegToRad = std::numbers::pi / 180.0;
constexpr double kRadToDeg = 180.0 / std::numbers::pi;

} // namespace

Vec2d WebMercator::forward(LonLat lonLat) const
{
    // Clamp instead of producing ±infinity at the poles.
    const double lat = std::clamp(lonLat.latDeg, -kMaxLatitude, kMaxLatitude) * kDegToRad;
    return Vec2d{
        kEarthRadius * lonLat.lonDeg * kDegToRad,
        kEarthRadius * std::log(std::tan(std::numbers::pi / 4.0 + lat / 2.0)),
    };
}

LonLat WebMercator::inverse(Vec2d world) const
{
    // Inverse of y = a * ln(tan(pi/4 + lat/2)) is the Gudermannian function:
    // lat = atan(sinh(y / a)).
    return LonLat{
        .lonDeg = world.x / kEarthRadius * kRadToDeg,
        .latDeg = std::atan(std::sinh(world.y / kEarthRadius)) * kRadToDeg,
    };
}

Rect2d WebMercator::worldBounds() const
{
    return Rect2d{{-kHalfExtent, -kHalfExtent}, {kHalfExtent, kHalfExtent}};
}

double WebMercator::groundMetersPerUnit(Vec2d world) const
{
    // cos(lat) = 1 / cosh(y / a)  (another Gudermannian identity, no trig of lat needed).
    return 1.0 / std::cosh(world.y / kEarthRadius);
}

} // namespace mc::geo
