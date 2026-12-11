// Slang module: shared helpers, imported with `import colors;`
module colors;

// Converts an sRGB-encoded color to linear space (exact piecewise formula).
public float3 srgbToLinear(float3 c)
{
    let lo = c / 12.92;
    let hi = pow((c + 0.055) / 1.055, 2.4);
    return select(c <= 0.04045, lo, hi);
}
