// Slang module: 2D map camera, imported with `import camera;`
// Must match mc::render::ClipTransform (src/render/Camera2D.h).
module camera;

// clip = world * scale + offset (per axis)
public struct ClipTransform
{
    public float2 scale;
    public float2 offset;
};

public float4 worldToClip(ClipTransform camera, float2 world)
{
    return float4(world * camera.scale + camera.offset, 0.0, 1.0);
}
