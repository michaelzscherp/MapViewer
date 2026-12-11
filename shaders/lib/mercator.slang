// Slang module: Web Mercator (EPSG:3857) helpers, imported with `import mercator;`
// Must match mc::geo::WebMercator (src/geo/Projection.h).
module mercator;

public static const float kEarthRadius = 6378137.0;   // meters (WGS84 a)

// Ground meters covered by one world unit at world y: Mercator stretches
// both axes by 1/cos(lat), and cos(lat) = 1 / cosh(y / a).
public float groundMetersPerUnit(float worldY)
{
    return 1.0 / cosh(worldY / kEarthRadius);
}
