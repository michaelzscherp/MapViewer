#pragma once

// mc::geo::Projection — maps geographic coordinates (longitude/latitude on
// the WGS84 ellipsoid) onto the flat "world" plane the map is drawn in.
//
// The rest of the app only works in world coordinates (camera, tiles, layers);
// the projection is the one place that knows how the plane relates to the
// earth. Swapping it later (e.g. polar stereographic for weather data) means
// providing another implementation of this interface plus data in that CRS.

#include "base/Geometry.h"

#include <string_view>

namespace mc::geo {

struct LonLat
{
    double lonDeg = 0.0;   // east positive, [-180, 180]
    double latDeg = 0.0;   // north positive, [-90, 90]
};

class Projection
{
public:
    virtual ~Projection() = default;

    // Short identifier, e.g. "EPSG:3857".
    virtual std::string_view name() const = 0;

    virtual Vec2d forward(LonLat lonLat) const = 0;
    virtual LonLat inverse(Vec2d world) const = 0;

    // The part of the world plane that holds the (displayable) earth.
    virtual Rect2d worldBounds() const = 0;

    // Ground meters covered by one world unit at a world position. Projections
    // distort distances; slopes (hillshading) need true meters.
    virtual double groundMetersPerUnit(Vec2d world) const = 0;
};

// Web Mercator (EPSG:3857), the projection of practically all web map tiles.
//
// A spherical Mercator: the WGS84 ellipsoid's lon/lat are projected *as if*
// the earth were a sphere of radius a = 6378137 m (the ellipsoid's equatorial
// radius). Not conformal on the ellipsoid, but simple and the de-facto standard.
//
//   x = a * lon
//   y = a * ln(tan(pi/4 + lat/2))        (lon, lat in radians)
//
// y grows without bound toward the poles, so the map is cut off at
// |lat| = 85.0511°, the latitude where y = pi * a: the world becomes a square
// of 2 * pi * a ≈ 40075 km side length, which divides neatly into tiles.
//
// Scale: Mercator stretches both axes by 1/cos(lat), so one world meter
// covers cos(lat) ground meters (about 0.68 m in Innsbruck, 0.5 m at 60°).
class WebMercator final : public Projection
{
public:
    static constexpr double kEarthRadius = 6378137.0;           // meters (WGS84 a)
    static constexpr double kMaxLatitude = 85.05112877980659;   // degrees
    static constexpr double kHalfExtent = 20037508.342789244;   // pi * a

    std::string_view name() const override { return "EPSG:3857"; }
    Vec2d forward(LonLat lonLat) const override;
    LonLat inverse(Vec2d world) const override;
    Rect2d worldBounds() const override;
    double groundMetersPerUnit(Vec2d world) const override;
};

} // namespace mc::geo
