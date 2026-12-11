#pragma once

// What the renderer draws per frame: the visible layers, bottom to top, each
// with its style and the tiles selected for the current view. Plain data,
// rebuilt every frame by the layer model (layers::LayerStack); the renderer
// doesn't know where tiles come from.

#include "render/BlendMode.h"
#include "render/HillshadeStyle.h"
#include "render/TileDraw.h"

#include <span>

namespace mc::render {

// Elevation data (heights in meters).
struct ElevationStyle
{
    enum class Mode
    {
        Colored,         // hypsometric colors (colormap) x hillshading, opaque base
        HillshadeOnly,   // only the shading, multiplied onto the layers below
    };
    Mode mode = Mode::Colored;
    HillshadeStyle hillshade;
};

// Color imagery (satellite images, ...).
struct ImageryStyle
{
    BlendMode blend = BlendMode::Normal;
};

struct LayerDraw
{
    enum class Kind { Elevation, Imagery };
    Kind kind = Kind::Imagery;
    float opacity = 1.0f;
    ElevationStyle elevation;   // Kind::Elevation
    ImageryStyle imagery;       // Kind::Imagery

    std::span<const TileDraw> tiles;   // valid until the layer's next update
    bool drawMissingTiles = false;     // tiles without data as debug checkerboards
};

} // namespace mc::render
