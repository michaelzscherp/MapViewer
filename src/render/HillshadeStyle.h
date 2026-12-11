#pragma once

// How terrain is shaded — view state, not data. Changing it costs nothing:
// it ends up in push constants, re-recorded every frame.

namespace mc::render {

struct HillshadeStyle
{
    bool enabled = true;
    float strength = 0.8f;   // 0 = flat colors, 1 = full shading

    // Sun position. Cartographic convention: light from the northwest (315°,
    // clockwise from north) at 45° above the horizon. Light from the "top" of
    // the map makes the eye read relief correctly (from the south, valleys
    // look like ridges — the "relief inversion" illusion).
    float sunAzimuthDegrees = 315.0f;
    float sunAltitudeDegrees = 45.0f;

    // Multiplies slopes. 1 = physically correct. At small scales (a texel
    // spans kilometers) real slopes are tiny and the relief looks flat;
    // cartographers exaggerate there.
    float verticalExaggeration = 1.0f;
};

} // namespace mc::render
